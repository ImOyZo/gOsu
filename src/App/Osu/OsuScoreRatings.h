//================ Copyright (c) 2026, gOsu, All rights reserved. ================//
//
// Purpose:		ratings of all saved scores (ratings.db), and of players
//
// $NoKeywords: $osusr
//===============================================================================//

#ifndef OSUSCORERATINGS_H
#define OSUSCORERATINGS_H

#include "Resource.h"

#include "OsuDatabase.h"
#include "OsuRating.h"

class OsuScoreRater;

class OsuScoreRatings
{
public:
	struct Entry
	{
		Entry() : gWife(0.0f), isEstimated(false) {;}

		UString getGWifeString() const; // e.g. "97.53%", or "~97.53%" if estimated
		UString getOverallString() const;

		OsuRating::Ratings rating;
		float gWife; // in percent
		bool isEstimated; // the hits of this score were not saved
	};

	// everything about a beatmap and its mods which affects ratings
	struct MapSettings
	{
		MapSettings() : modsLegacy(0), CS(0.0f), AR(0.0f), OD(0.0f), HP(0.0f), speed(1.0f) {;}

		bool operator == (const MapSettings &o) const {return (modsLegacy == o.modsLegacy && CS == o.CS && AR == o.AR && OD == o.OD && HP == o.HP && speed == o.speed && filePath == o.filePath);}

		UString filePath;
		int modsLegacy;
		float CS, AR, OD, HP;
		float speed;
	};

public:
	static OsuRating::MapDifficulty calculateMap(const MapSettings &map, const std::atomic<bool> &dead, int *outNumCircles = NULL); // empty if the beatmap could not be loaded
	static OsuRating::Ratings rate(const OsuRating::MapDifficulty &map, float gWife, int numMisses, int numSliderBreaks);

	static UString getSkillsString(const OsuRating::Ratings &rating);

	static bool isPPShown(); // osu_show_pp, the rating is always shown

public:
	OsuScoreRatings(OsuDatabase *db);
	~OsuScoreRatings();

	// rates scores in the background, one after another, starting with those of the given beatmap.
	// returns true if the player rating should be updated
	bool update(const std::string &beatmapMD5Hash);

	void load(const char *path = "ratings.db");
	void save(const char *path = "ratings.db"); // only if something has changed

	void onScoresChanged() {m_bScoresChanged = true;}
	void onBeatmapsChanged() {m_failed.clear(); m_bScoresChanged = true;}

	void add(const std::string &md5hash, uint64_t unixTimestamp, const Entry &entry);
	const Entry *find(const std::string &md5hash, uint64_t unixTimestamp) const; // NULL if not rated (yet)

	const OsuRating::Ratings &getPlayerRating(const UString &playerName);
	std::vector<const OsuDatabase::Score*> getPlayerTopScores(const UString &playerName) const; // best score per beatmap, best first, scores without a rating last

	inline int getNumScoresLeft() const {return (int)m_queue.size() + (m_bRating ? 1 : 0);}
	inline int getRevision() const {return m_iRevision;} // changes with every new rating

private:
	struct Job
	{
		OsuDatabase::Score score;
		UString filePath;
	};

	static std::string getKey(const std::string &md5hash, uint64_t unixTimestamp);
	static bool isPlayerScore(const OsuDatabase::Score &score, const UString &playerName, bool includeRelaxAndAutopilot);

	void updateQueue();

	OsuDatabase *m_db;

	std::unordered_map<std::string, Entry> m_entries;
	int m_iRevision;
	bool m_bDidEntriesChangeForSave;
	bool m_bDidEntriesChangeForPlayer;

	// background
	OsuScoreRater *m_rater;
	bool m_bRating;
	bool m_bScoresChanged;
	std::vector<Job> m_queue;
	std::unordered_set<std::string> m_failed; // don't try these over and over again
	double m_fNextPlayerUpdateTime;

	// cache
	UString m_sPlayerName;
	OsuRating::Ratings m_playerRating;
	bool m_bPlayerRatingOutdated;
};

// rates one score
class OsuScoreRater : public Resource
{
public:
	OsuScoreRater() : Resource(), m_bValid(false) {;}

	void setScore(const OsuDatabase::Score &score, const UString &filePath) {m_score = score; m_sFilePath = filePath;}

	inline const OsuDatabase::Score &getScore() const {return m_score;}
	inline const OsuScoreRatings::Entry &getEntry() const {return m_entry;}
	inline bool isValid() const {return m_bValid;}

private:
	virtual void init() {m_bReady = true;}
	virtual void initAsync();
	virtual void destroy() {;}

	OsuDatabase::Score m_score;
	OsuScoreRatings::Entry m_entry;
	bool m_bValid;
};

#endif
