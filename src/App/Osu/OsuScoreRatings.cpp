//================ Copyright (c) 2026, gOsu, All rights reserved. ================//
//
// Purpose:		ratings of all saved scores (ratings.db), and of players
//
// $NoKeywords: $osusr
//===============================================================================//

#include "OsuScoreRatings.h"

#include "Engine.h"
#include "ConVar.h"
#include "ResourceManager.h"

#include "OsuDatabaseBeatmap.h"
#include "OsuDifficultyCalculator.h"
#include "OsuGameRules.h"
#include "OsuGWife.h"
#include "OsuReplay.h"

ConVar osu_show_pp("osu_show_pp", false, FCVAR_NONE, "show osu! pp in addition to the rating");

// file format: magic, OsuRating::VERSION, number of scores, scores, checksum of everything before it
// nothing in here is precious: if the file is missing, damaged or outdated, then all scores are simply rated again
static const uint32_t OSU_SCORE_RATINGS_MAGIC = 0x54524f67; // "gORT"
static const size_t OSU_SCORE_RATINGS_KEY_SIZE = 32 + sizeof(uint64_t);
static const size_t OSU_SCORE_RATINGS_ENTRY_SIZE = OSU_SCORE_RATINGS_KEY_SIZE + 1 + sizeof(float)*(2 + OsuRating::NUM_SKILLS);

UString OsuScoreRatings::Entry::getGWifeString() const
{
	return UString::format((isEstimated ? "~%.2f%%" : "%.2f%%"), gWife);
}

UString OsuScoreRatings::Entry::getOverallString() const
{
	return UString::format((isEstimated ? "~%.1f" : "%.1f"), rating.overall);
}

UString OsuScoreRatings::getSkillsString(const OsuRating::Ratings &rating)
{
	UString skillsString;
	for (int i=0; i<OsuRating::NUM_SKILLS; i++)
	{
		skillsString.append(UString::format((i > 0 ? " %s:%.1f" : "%s:%.1f"), OsuRating::skillName(i), rating.skill[i]));
	}
	return skillsString;
}

bool OsuScoreRatings::isPPShown()
{
	return osu_show_pp.getBool();
}

OsuRating::MapDifficulty OsuScoreRatings::calculateMap(const MapSettings &map, const std::atomic<bool> &dead, int *outNumCircles)
{
	OsuDatabaseBeatmap::LOAD_DIFFOBJ_RESULT diffres = OsuDatabaseBeatmap::loadDifficultyHitObjects(map.filePath, Osu::GAMEMODE::STD, map.AR, map.CS, map.speed, false, dead);
	if (diffres.errorCode != 0 || dead.load()) return OsuRating::MapDifficulty();

	if (outNumCircles != NULL)
	{
		*outNumCircles = 0;
		for (size_t i=0; i<diffres.diffobjects.size(); i++)
		{
			if (diffres.diffobjects[i].type == OsuDifficultyHitObject::TYPE::CIRCLE)
				(*outNumCircles)++;
		}
	}

	OsuDifficultyCalculator::BeatmapDiffcalcData beatmapData(diffres.diffobjects);
	beatmapData.CS = map.CS;
	beatmapData.AR = map.AR;
	beatmapData.OD = map.OD;
	beatmapData.HP = map.HP;
	beatmapData.hidden = (map.modsLegacy & OsuReplay::Mods::Hidden);
	beatmapData.relax = (map.modsLegacy & OsuReplay::Mods::Relax);
	beatmapData.autopilot = (map.modsLegacy & OsuReplay::Mods::Relax2);
	beatmapData.speedMultiplier = map.speed;
	return OsuDifficultyCalculator::calculateMapDifficulty(beatmapData, dead);
}

OsuRating::Ratings OsuScoreRatings::rate(const OsuRating::MapDifficulty &map, float gWife, int numMisses, int numSliderBreaks)
{
	const bool isFullCombo = (numMisses == 0 && numSliderBreaks == 0); // NOTE: allows dropped sliderends
	return OsuRating::rateScore(map, gWife/100.0, isFullCombo, OsuRating::getConfig());
}



void OsuScoreRater::initAsync()
{
	m_bValid = false;
	m_entry = OsuScoreRatings::Entry();

	const OsuDatabase::Score &score = m_score;
	const int numHits = score.num300s + score.num100s + score.num50s;
	if (score.speedMultiplier > 0.0f && numHits + score.numMisses > 0)
	{
		OsuScoreRatings::MapSettings settings;
		settings.filePath = m_sFilePath;
		settings.modsLegacy = score.modsLegacy;
		settings.CS = score.CS;
		settings.AR = score.AR;
		settings.OD = score.OD;
		settings.HP = score.HP;
		settings.speed = score.speedMultiplier;

		int numCircles = -1;
		const OsuRating::MapDifficulty map = OsuScoreRatings::calculateMap(settings, m_bInterrupted, &numCircles);
		if (numCircles >= 0 && !m_bInterrupted.load())
		{
			const bool isRelax = (score.modsLegacy & OsuReplay::Mods::Relax);

			// imported osu! scores only have the number of 300s etc.
			const bool isImported = (score.isLegacyScore || score.isImportedLegacyScore);

			OsuHitData::Play play;
			if (!isImported && OsuHitData::find("hitdata.db", score.md5hash, score.unixTimestamp, play))
				m_entry.gWife = (float)OsuGWife::percent(play.objects, play.speed, isRelax);
			else
			{
				m_entry.isEstimated = true;

				double mean = 0.0;
				double deviation = 0.0;
				if (!isRelax)
				{
					if (!isImported && score.unstableRate > 0.0f)
					{
						deviation = score.unstableRate / 10.0;
						mean = OsuGWife::estimateMean(score.hitErrorAvgMin / score.speedMultiplier, score.hitErrorAvgMax / score.speedMultiplier, deviation);
					}
					else
					{
						// sliders are always worth a 300 if they are hit at all, so only circles say something about the timing
						const int numNon300s = score.num100s + score.num50s;
						const int numCirclesHit = std::max(numCircles - score.numMisses, numNon300s + 1);
						const double hitWindow300 = ((int)OsuGameRules::getRawHitWindow300(score.OD) - 0.5) / score.speedMultiplier;
						deviation = OsuGWife::estimateDeviation(numCirclesHit - numNon300s, numCirclesHit, hitWindow300);
					}
				}

				// a slider break is almost always a missed slider head
				const int numSliderBreaks = (isImported ? 0 : std::min(std::max(score.numSliderBreaks, 0), numHits));
				m_entry.gWife = (float)OsuGWife::estimatePercent(mean, deviation, numHits - numSliderBreaks, score.numMisses + numSliderBreaks);
			}

			// imported osu! scores have no slider breaks, so they have to be perfect to count as a full combo
			const int numSliderBreaks = (isImported ? (score.perfect ? 0 : 1) : score.numSliderBreaks);
			m_entry.rating = OsuScoreRatings::rate(map, m_entry.gWife, score.numMisses, numSliderBreaks);
			m_bValid = !m_bInterrupted.load();
		}
	}

	m_bAsyncReady = true;
}



OsuScoreRatings::OsuScoreRatings(OsuDatabase *db)
{
	m_db = db;

	m_iRevision = 0;
	m_bDidEntriesChangeForSave = false;
	m_bDidEntriesChangeForPlayer = false;

	m_rater = new OsuScoreRater();
	m_bRating = false;
	m_bScoresChanged = true;
	m_fNextPlayerUpdateTime = 0.0;

	m_bPlayerRatingOutdated = true;
}

OsuScoreRatings::~OsuScoreRatings()
{
	engine->getResourceManager()->destroyResource(m_rater);
}

bool OsuScoreRatings::update(const std::string &beatmapMD5Hash)
{
	// store finished score
	if (m_bRating && m_rater->isReady())
	{
		m_bRating = false;

		const OsuDatabase::Score &score = m_rater->getScore();
		if (m_rater->isValid())
			add(score.md5hash, score.unixTimestamp, m_rater->getEntry());
		else
			m_failed.insert(getKey(score.md5hash, score.unixTimestamp));
	}

	if (m_bScoresChanged)
	{
		m_bScoresChanged = false;
		m_bPlayerRatingOutdated = true;
		m_bDidEntriesChangeForPlayer = true;
		updateQueue();
	}

	// start next score, those which are visible right now first
	if (!m_bRating && m_queue.size() > 0)
	{
		size_t next = m_queue.size() - 1;
		for (size_t i=0; i<m_queue.size(); i++)
		{
			if (m_queue[i].score.md5hash == beatmapMD5Hash)
			{
				next = i;
				break;
			}
		}

		m_rater->release();
		m_rater->setScore(m_queue[next].score, m_queue[next].filePath);
		m_queue.erase(m_queue.begin() + next);
		m_bRating = true;

		engine->getResourceManager()->requestNextLoadAsync();
		engine->getResourceManager()->requestNextLoadUnmanaged(); // otherwise it would be added to the list of resources again for every score
		engine->getResourceManager()->loadResource(m_rater);
	}

	const bool isFinished = (getNumScoresLeft() < 1);
	if (isFinished)
		save();

	// not after every score, because that takes a few milliseconds
	if (m_bDidEntriesChangeForPlayer && (isFinished || engine->getTime() >= m_fNextPlayerUpdateTime))
	{
		m_bDidEntriesChangeForPlayer = false;
		m_fNextPlayerUpdateTime = engine->getTime() + 1.0;
		return true;
	}

	return false;
}

void OsuScoreRatings::updateQueue()
{
	m_queue.clear();

	const std::string ratingKey = (m_bRating ? getKey(m_rater->getScore().md5hash, m_rater->getScore().unixTimestamp) : "");

	std::unordered_map<std::string, const OsuDatabaseBeatmap*> diffs;
	for (const OsuDatabaseBeatmap *beatmap : m_db->getDatabaseBeatmaps())
	{
		for (const OsuDatabaseBeatmap *diff : beatmap->getDifficulties())
		{
			diffs[diff->getMD5Hash()] = diff;
		}
	}

	for (const auto &kv : *m_db->getScores())
	{
		const auto diff = diffs.find(kv.first);
		if (diff == diffs.end()) continue;

		for (const OsuDatabase::Score &score : kv.second)
		{
			if (score.isLegacyScore) continue; // same as for pp, these have to be imported first

			const std::string key = getKey(kv.first, score.unixTimestamp);
			if (key == ratingKey || m_entries.count(key) > 0 || m_failed.count(key) > 0) continue;

			Job job;
			job.score = score;
			job.score.md5hash = kv.first;
			job.filePath = diff->second->getFilePath();
			m_queue.push_back(job);
		}
	}

	if (m_queue.size() > 0)
		debugLog("OsuScoreRatings: Rating %i scores ...\n", (int)m_queue.size());
}

void OsuScoreRatings::add(const std::string &md5hash, uint64_t unixTimestamp, const Entry &entry)
{
	if (md5hash.length() != 32) return;

	m_entries[getKey(md5hash, unixTimestamp)] = entry;
	m_iRevision++;

	m_bDidEntriesChangeForSave = true;
	m_bDidEntriesChangeForPlayer = true;
	m_bPlayerRatingOutdated = true;
}

const OsuScoreRatings::Entry *OsuScoreRatings::find(const std::string &md5hash, uint64_t unixTimestamp) const
{
	const auto it = m_entries.find(getKey(md5hash, unixTimestamp));
	return (it != m_entries.end() ? &it->second : NULL);
}

const OsuRating::Ratings &OsuScoreRatings::getPlayerRating(const UString &playerName)
{
	if (!m_bPlayerRatingOutdated && m_sPlayerName == playerName) return m_playerRating;

	const bool includeRelaxAndAutopilot = convar->getConVarByName("osu_user_include_relax_and_autopilot_for_stats")->getBool();

	// best rating per beatmap, separately for every skill
	std::vector<double> best[OsuRating::NUM_SKILLS];
	for (const auto &kv : *m_db->getScores())
	{
		OsuRating::Ratings beatmapBest;
		for (const OsuDatabase::Score &score : kv.second)
		{
			if (!isPlayerScore(score, playerName, includeRelaxAndAutopilot)) continue;

			const Entry *entry = find(kv.first, score.unixTimestamp);
			if (entry == NULL) continue;

			for (int i=0; i<OsuRating::NUM_SKILLS; i++)
			{
				beatmapBest.skill[i] = std::max(beatmapBest.skill[i], entry->rating.skill[i]);
			}
		}

		for (int i=0; i<OsuRating::NUM_SKILLS; i++)
		{
			if (beatmapBest.skill[i] > 0.0)
				best[i].push_back(beatmapBest.skill[i]);
		}
	}

	for (int i=0; i<OsuRating::NUM_SKILLS; i++)
	{
		m_playerRating.skill[i] = OsuRating::playerSkill(best[i]);
	}
	m_playerRating.overall = OsuRating::playerOverall(m_playerRating.skill);

	m_sPlayerName = playerName;
	m_bPlayerRatingOutdated = false;

	return m_playerRating;
}

std::vector<const OsuDatabase::Score*> OsuScoreRatings::getPlayerTopScores(const UString &playerName) const
{
	const bool includeRelaxAndAutopilot = convar->getConVarByName("osu_user_include_relax_and_autopilot_for_stats")->getBool();

	struct TopScore
	{
		const OsuDatabase::Score *score;
		double rating; // < 0 if there is none

		bool operator < (const TopScore &o) const
		{
			if (rating != o.rating) return rating > o.rating;
			if (score->score != o.score->score) return score->score > o.score->score;
			if (score->unixTimestamp != o.score->unixTimestamp) return score->unixTimestamp > o.score->unixTimestamp;
			return score < o.score; // strict weak ordering!
		}
	};

	std::vector<TopScore> topScores;
	for (const auto &kv : *m_db->getScores())
	{
		TopScore best;
		best.score = NULL;
		for (const OsuDatabase::Score &score : kv.second)
		{
			if (!isPlayerScore(score, playerName, includeRelaxAndAutopilot)) continue;

			const Entry *entry = find(kv.first, score.unixTimestamp);

			TopScore cur;
			cur.score = &score;
			cur.rating = (entry != NULL ? entry->rating.overall : -1.0);
			if (best.score == NULL || cur < best)
				best = cur;
		}

		if (best.score != NULL)
			topScores.push_back(best);
	}
	std::sort(topScores.begin(), topScores.end());

	std::vector<const OsuDatabase::Score*> scores;
	scores.reserve(topScores.size());
	for (const TopScore &topScore : topScores)
	{
		scores.push_back(topScore.score);
	}
	return scores;
}

void OsuScoreRatings::load(const char *path)
{
	m_entries.clear();
	m_iRevision++;
	m_bDidEntriesChangeForSave = false;
	m_bPlayerRatingOutdated = true;

	std::string content;
	if (!OsuHitData::readFile(path, content)) return;

	const size_t headerSize = 3*sizeof(uint32_t);
	if (content.size() < headerSize + sizeof(uint32_t)) return;

	const size_t size = content.size() - sizeof(uint32_t);
	const char *in = content.data();
	const char *end = in + size;
	const uint32_t magic = OsuHitData::get<uint32_t>(in);
	const uint32_t version = OsuHitData::get<uint32_t>(in);
	const uint32_t numEntries = OsuHitData::get<uint32_t>(in);
	const bool isValid = (magic == OSU_SCORE_RATINGS_MAGIC && OsuHitData::get<uint32_t>(end) == OsuHitData::checksum(content.data(), size)
						  && (size - headerSize) % OSU_SCORE_RATINGS_ENTRY_SIZE == 0 && (size - headerSize) / OSU_SCORE_RATINGS_ENTRY_SIZE == numEntries);
	if (!isValid || version != (uint32_t)OsuRating::VERSION)
	{
		debugLog("OsuScoreRatings: %s is %s, rating all scores again.\n", path, (isValid ? "outdated" : "damaged"));
		return;
	}

	for (uint32_t i=0; i<numEntries; i++)
	{
		const std::string key(in, OSU_SCORE_RATINGS_KEY_SIZE);
		in += OSU_SCORE_RATINGS_KEY_SIZE;

		Entry &entry = m_entries[key];
		entry.isEstimated = (OsuHitData::get<uint8_t>(in) != 0);
		entry.gWife = OsuHitData::get<float>(in);
		entry.rating.overall = OsuHitData::get<float>(in);
		for (int s=0; s<OsuRating::NUM_SKILLS; s++)
		{
			entry.rating.skill[s] = OsuHitData::get<float>(in);
		}
	}
}

void OsuScoreRatings::save(const char *path)
{
	if (!m_bDidEntriesChangeForSave) return;
	m_bDidEntriesChangeForSave = false;

	std::string content;
	content.reserve(4*sizeof(uint32_t) + m_entries.size()*OSU_SCORE_RATINGS_ENTRY_SIZE);
	OsuHitData::put<uint32_t>(content, OSU_SCORE_RATINGS_MAGIC);
	OsuHitData::put<uint32_t>(content, (uint32_t)OsuRating::VERSION);
	OsuHitData::put<uint32_t>(content, (uint32_t)m_entries.size());
	for (const auto &kv : m_entries)
	{
		content.append(kv.first);
		OsuHitData::put<uint8_t>(content, kv.second.isEstimated ? 1 : 0);
		OsuHitData::put<float>(content, kv.second.gWife);
		OsuHitData::put<float>(content, (float)kv.second.rating.overall);
		for (int s=0; s<OsuRating::NUM_SKILLS; s++)
		{
			OsuHitData::put<float>(content, (float)kv.second.rating.skill[s]);
		}
	}
	OsuHitData::put<uint32_t>(content, OsuHitData::checksum(content.data(), content.size()));

	FILE *file = fopen(path, "wb");
	bool success = (file != NULL);
	if (file != NULL)
	{
		success = (fwrite(content.data(), 1, content.size(), file) == content.size());
		success &= (fclose(file) == 0);
	}
	if (!success)
		debugLog("ERROR: OsuScoreRatings couldn't write %s!\n", path);
}

bool OsuScoreRatings::isPlayerScore(const OsuDatabase::Score &score, const UString &playerName, bool includeRelaxAndAutopilot)
{
	if (score.isLegacyScore || score.playerName != playerName) return false;

	return (includeRelaxAndAutopilot || !(score.modsLegacy & (OsuReplay::Mods::Relax | OsuReplay::Mods::Relax2)));
}

std::string OsuScoreRatings::getKey(const std::string &md5hash, uint64_t unixTimestamp)
{
	std::string key = md5hash;
	OsuHitData::put<uint64_t>(key, unixTimestamp);
	return key;
}
