// Reads a .osu file into difficulty objects.
//
// Follows OsuDatabaseBeatmap::loadPrimitiveObjects(), calculateSliderTimesClicksTicks()
// and loadDifficultyHitObjects(), so that both see the same map.

#ifndef RATING_BEATMAPREADER_H
#define RATING_BEATMAPREADER_H

#include "GameTypes.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

struct Beatmap
{
	std::string artist, title, version;
	int fileVersion = 14;
	int mode = 0;
	float CS = 5.0f, AR = 5.0f, OD = 5.0f;
	float stackLeniency = 0.7f, sliderMultiplier = 1.0f, sliderTickRate = 1.0f;

	struct TimingPoint
	{
		long offset;
		float msPerBeat;
		bool timingChange;
	};
	std::vector<TimingPoint> timingPoints;

	struct RawObject
	{
		int kind; // 0 = circle, 1 = slider, 2 = spinner
		int x, y;
		long time, endTime;
		char curveType;
		int repeat;
		float pixelLength;
		std::vector<Vector2> points;
	};
	std::vector<RawObject> objects;

	std::string name() const {return artist + " - " + title + " [" + version + "]";}
};

namespace BeatmapReader
{
const float maxCoordinate = 65536/2;
const int maxRepeats = 9000;
const int maxTicks = 2048;
const size_t maxObjects = 40000;
const size_t maxScoringTimes = 32768;
const long sliderEndCheckOffset = 36;

inline std::vector<std::string> split(const std::string &s, char delimiter)
{
	std::vector<std::string> result;
	size_t start = 0;
	while (true)
	{
		const size_t end = s.find(delimiter, start);
		result.push_back(s.substr(start, end == std::string::npos ? std::string::npos : end - start));
		if (end == std::string::npos) return result;
		start = end + 1;
	}
}

inline bool keyValue(const std::string &line, const char *key, std::string &value)
{
	const size_t length = strlen(key);
	if (line.compare(0, length, key) != 0) return false;

	size_t i = length;
	while (i < line.size() && line[i] == ' ') i++;
	if (i >= line.size() || line[i] != ':') return false;

	i++;
	while (i < line.size() && line[i] == ' ') i++;
	value = line.substr(i);
	return true;
}

inline bool parse(const std::string &content, Beatmap &map)
{
	std::istringstream stream(content);
	std::string line, value;
	int block = -1;
	bool foundAR = false;

	while (std::getline(stream, line))
	{
		if (!line.empty() && line[line.size()-1] == '\r') line.erase(line.size()-1);
		if (line.compare(0, 2, "//") == 0) continue;

		if (line.find("[General]") != std::string::npos) block = 1;
		else if (line.find("[Metadata]") != std::string::npos) block = 7;
		else if (line.find("[Difficulty]") != std::string::npos) block = 2;
		else if (line.find("[Events]") != std::string::npos) block = 3;
		else if (line.find("[TimingPoints]") != std::string::npos) block = 4;
		else if (line.find("[Colours]") != std::string::npos) block = 5;
		else if (line.find("[HitObjects]") != std::string::npos) block = 6;

		const char *s = line.c_str();
		switch (block)
		{
		case -1:
			{
				const size_t at = line.find("osu file format v");
				if (at != std::string::npos) map.fileVersion = atoi(s + at + 17);
			}
			break;

		case 1:
			if (keyValue(line, "StackLeniency", value)) map.stackLeniency = strtof(value.c_str(), NULL);
			else if (keyValue(line, "Mode", value)) map.mode = atoi(value.c_str());
			break;

		case 7:
			if (keyValue(line, "Artist", value)) map.artist = value;
			else if (keyValue(line, "Title", value)) map.title = value;
			else if (keyValue(line, "Version", value)) map.version = value;
			break;

		case 2:
			if (keyValue(line, "CircleSize", value)) map.CS = strtof(value.c_str(), NULL);
			else if (keyValue(line, "ApproachRate", value)) {map.AR = strtof(value.c_str(), NULL); foundAR = true;}
			else if (keyValue(line, "OverallDifficulty", value)) map.OD = strtof(value.c_str(), NULL);
			else if (keyValue(line, "SliderMultiplier", value)) map.sliderMultiplier = strtof(value.c_str(), NULL);
			else if (keyValue(line, "SliderTickRate", value)) map.sliderTickRate = strtof(value.c_str(), NULL);
			break;

		case 4:
			{
				double offset;
				float msPerBeat;
				int meter, sampleType, sampleSet, volume, change;
				const int n = sscanf(s, " %lf , %f , %i , %i , %i , %i , %i", &offset, &msPerBeat, &meter, &sampleType, &sampleSet, &volume, &change);
				if (n == 7) map.timingPoints.push_back(Beatmap::TimingPoint{(long)std::round(offset), msPerBeat, change == 1});
				else if (n >= 2) map.timingPoints.push_back(Beatmap::TimingPoint{(long)std::round(offset), msPerBeat, true});
			}
			break;

		case 6:
			{
				int x, y, type, hitSound;
				long time;
				if (sscanf(s, " %i , %i , %li , %i , %i", &x, &y, &time, &type, &hitSound) != 5)
				{
					float fx, fy;
					if (sscanf(s, " %f , %f , %li , %i , %i", &fx, &fy, &time, &type, &hitSound) != 5) break;
					x = (int)fx;
					y = (int)fy;
				}

				Beatmap::RawObject o;
				o.x = x;
				o.y = y;
				o.time = o.endTime = time;
				o.curveType = 'L';
				o.repeat = 0;
				o.pixelLength = 0.0f;

				if (type & 0x1)
					o.kind = 0;
				else if (type & 0x2)
				{
					const std::vector<std::string> tokens = split(line, ',');
					if (tokens.size() < 8 || tokens[5].empty()) break;

					const std::vector<std::string> curve = split(tokens[5], '|');
					for (size_t i=1; i<curve.size(); i++)
					{
						const std::vector<std::string> xy = split(curve[i], ':');
						if (xy.size() != 2 || curve[i].find_first_of("eE") != std::string::npos) continue;
						o.points.push_back(Vector2((int)clamp<float>(strtof(xy[0].c_str(), NULL), -maxCoordinate, maxCoordinate), (int)clamp<float>(strtof(xy[1].c_str(), NULL), -maxCoordinate, maxCoordinate)));
					}

					const Vector2 start(clamp<float>(x, -maxCoordinate, maxCoordinate), clamp<float>(y, -maxCoordinate, maxCoordinate));
					if (o.points.empty() || o.points[0] != start) o.points.insert(o.points.begin(), start);
					if (curve.size() < 2) o.points.push_back(o.points[0]);

					o.kind = 1;
					o.curveType = curve[0].empty() ? 'L' : curve[0][0];
					o.repeat = clamp<int>((int)strtof(tokens[6].c_str(), NULL), 0, maxRepeats);
					o.pixelLength = clamp<float>(strtof(tokens[7].c_str(), NULL), -maxCoordinate, maxCoordinate);
				}
				else if (type & 0x8)
				{
					const std::vector<std::string> tokens = split(line, ',');
					if (tokens.size() < 6) break;
					o.kind = 2;
					o.endTime = (long)strtof(tokens[5].c_str(), NULL);
				}
				else
					break;

				map.objects.push_back(o);
			}
			break;
		}
	}

	if (!foundAR) map.AR = map.OD;

	// at the same time, uninherited timing points go first
	std::stable_sort(map.timingPoints.begin(), map.timingPoints.end(), [](const Beatmap::TimingPoint &a, const Beatmap::TimingPoint &b) {return a.offset < b.offset || (a.offset == b.offset && a.msPerBeat >= 0 && b.msPerBeat < 0);});

	return !map.objects.empty() && !map.timingPoints.empty() && map.objects.size() <= maxObjects;
}

struct Timing
{
	float beatLengthBase, beatLength;
	bool isNaN;
};

inline Timing timingAt(const std::vector<Beatmap::TimingPoint> &points, long time)
{
	size_t point = 0, samplePoint = 0;
	for (size_t i=0; i<points.size(); i++)
	{
		if ((unsigned long)points[i].offset > (unsigned long)time) continue; // unsigned, like the game
		if (points[i].timingChange) point = i;
		else samplePoint = i;
	}

	double multiplier = 1;
	if (samplePoint > point && points[samplePoint].msPerBeat < 0)
		multiplier = clamp<float>(-points[samplePoint].msPerBeat, 10.0f, 1000.0f) / 100.0f;

	Timing t;
	t.beatLengthBase = points[point].msPerBeat;
	t.beatLength = t.beatLengthBase * multiplier;
	t.isNaN = std::isnan(points[samplePoint].msPerBeat) || std::isnan(points[point].msPerBeat);
	return t;
}

inline void applyStacking(std::vector<OsuDifficultyHitObject> &objects, const Beatmap &map, float AR, float CS)
{
	typedef OsuDifficultyHitObject Hit;

	const float stackDistance = 3.0f;
	const float stackTime = OsuGameRules::getRawApproachTime(AR) * map.stackLeniency;

	if (map.fileVersion > 5)
	{
		for (int i=(int)objects.size()-1; i>=0; i--)
		{
			int n = i;
			Hit *objectI = &objects[i];
			if (objectI->stack != 0 || objectI->type == Hit::TYPE::SPINNER) continue;

			if (objectI->type == Hit::TYPE::CIRCLE)
			{
				while (--n >= 0)
				{
					Hit *objectN = &objects[n];
					if (objectN->type == Hit::TYPE::SPINNER) continue;
					if (objectI->time - stackTime > objectN->endTime) break;

					const Vector2 endN = objectN->getOriginalRawPosAt(objectN->endTime);
					if (objectN->getDuration() != 0 && (endN - objectI->getOriginalRawPosAt(objectI->time)).length() < stackDistance)
					{
						const int offset = objectI->stack - objectN->stack + 1;
						for (int j=n+1; j<=i; j++)
						{
							if ((endN - objects[j].getOriginalRawPosAt(objects[j].time)).length() < stackDistance)
								objects[j].stack -= offset;
						}
						break;
					}

					if ((objectN->getOriginalRawPosAt(objectN->time) - objectI->getOriginalRawPosAt(objectI->time)).length() < stackDistance)
					{
						objectN->stack = objectI->stack + 1;
						objectI = objectN;
					}
				}
			}
			else
			{
				while (--n >= 0)
				{
					Hit *objectN = &objects[n];
					if (objectN->type == Hit::TYPE::SPINNER) continue;
					if (objectI->time - stackTime > objectN->time) break;

					if ((objectN->getOriginalRawPosAt(objectN->endTime) - objectI->getOriginalRawPosAt(objectI->time)).length() < stackDistance)
					{
						objectN->stack = objectI->stack + 1;
						objectI = objectN;
					}
				}
			}
		}
	}
	else
	{
		for (size_t i=0; i<objects.size(); i++)
		{
			Hit &current = objects[i];
			const bool isSlider = (current.type == Hit::TYPE::SLIDER);
			if (current.stack != 0 && !isSlider) continue;

			long startTime = current.endTime;
			int sliderStack = 0;
			for (size_t j=i+1; j<objects.size(); j++)
			{
				Hit &other = objects[j];
				if (other.time - stackTime > startTime) break;

				const Vector2 start = current.getOriginalRawPosAt(current.time);
				const Vector2 end = isSlider ? current.getOriginalRawPosAt(current.endTime) : start;
				const Vector2 otherStart = other.getOriginalRawPosAt(other.time);
				if ((otherStart - start).length() < stackDistance)
				{
					current.stack++;
					startTime = other.endTime;
				}
				else if ((otherStart - end).length() < stackDistance)
				{
					sliderStack++;
					other.stack -= sliderStack;
					startTime = other.endTime;
				}
			}
		}
	}

	const float stackOffset = OsuGameRules::getRawHitCircleDiameter(CS) / 128.0f / OsuGameRules::broken_gamefield_rounding_allowance * 6.4f;
	for (size_t i=0; i<objects.size(); i++)
	{
		if (objects[i].stack != 0)
			objects[i].updateStackPosition(stackOffset);
	}
}

// returns an empty list if the map can not be used
inline std::vector<OsuDifficultyHitObject> build(const Beatmap &map, float AR, float CS, float speed)
{
	typedef OsuDifficultyHitObject Hit;
	typedef Hit::SLIDER_SCORING_TIME ScoringTime;

	std::vector<Hit> result;
	result.reserve(map.objects.size());

	size_t sliderCount = 0;
	for (size_t i=0; i<map.objects.size(); i++) sliderCount += (map.objects[i].kind == 1);
	const bool createCurvesNow = (sliderCount < 5000);

	// same order as the game for objects at the same time: circles, sliders, spinners
	unsigned long long sortHack = 0;
	for (int kind=0; kind<3; kind++)
	{
		for (size_t i=0; i<map.objects.size(); i++)
		{
			const Beatmap::RawObject &o = map.objects[i];
			if (o.kind != kind) continue;

			const Vector2 pos(o.x, o.y);
			if (kind != 1)
			{
				result.push_back(Hit(kind == 0 ? Hit::TYPE::CIRCLE : Hit::TYPE::SPINNER, pos, o.time, o.endTime, sortHack++));
				continue;
			}

			const Timing timing = timingAt(map.timingPoints, o.time);
			const float span = std::max(1.0f, timing.beatLength * (o.pixelLength / map.sliderMultiplier) / 100.0f);
			const float duration = span * o.repeat;

			// ticks
			std::vector<float> ticks;
			{
				const float tickDistance = (100.0f * map.sliderMultiplier) / map.sliderTickRate;
				const float velocity = tickDistance * map.sliderTickRate * (timing.beatLength > 0.0f ? 1000.0f / timing.beatLength : 1.0f);
				const float timingMultiplier = timing.beatLength / (timing.beatLengthBase == 0.0f ? 1.0f : timing.beatLengthBase);
				const float tickLength = map.fileVersion < 8 ? tickDistance : tickDistance / timingMultiplier;
				const float tickT = tickLength / (o.pixelLength == 0.0f ? 1.0f : o.pixelLength);
				const int tickCount = std::min((int)std::ceil(o.pixelLength / tickLength) - 1, maxTicks);
				if (tickCount > 0 && !timing.isNaN && !std::isnan(o.pixelLength) && !std::isnan(tickLength))
				{
					float toEnd = o.pixelLength;
					float t = tickT;
					for (int n=0; n<tickCount; n++, t+=tickT)
					{
						toEnd -= tickLength;
						if (toEnd <= 0.01f * velocity) break;
						ticks.push_back(t);
					}
				}
			}
			if ((size_t)o.repeat * ticks.size() > maxScoringTimes) return std::vector<Hit>();

			// every point in time where the cursor has to be on the slider
			std::vector<ScoringTime> times;
			unsigned long long timeSortHack = 0;
			for (int r=0; r<o.repeat-1; r++)
				times.push_back(ScoringTime{ScoringTime::TYPE::REPEAT, (float)o.time + span*(r+1), timeSortHack++});
			for (int r=0; r<o.repeat; r++)
			{
				for (size_t t=0; t<ticks.size(); t++)
					times.push_back(ScoringTime{ScoringTime::TYPE::TICK, (float)o.time + span*r + ((r+1) % 2 != 0 ? ticks[t] : 1.0f - ticks[t])*span, timeSortHack++});
			}
			times.push_back(ScoringTime{ScoringTime::TYPE::END, std::max((float)o.time + duration/2.0f, ((float)o.time + duration) - sliderEndCheckOffset), timeSortHack++});
			std::sort(times.begin(), times.end(), [](const ScoringTime &a, const ScoringTime &b) {return a.time == b.time ? a.sortHack < b.sortHack : a.time < b.time;});

			result.push_back(Hit(Hit::TYPE::SLIDER, pos, o.time, o.time + (long)duration, sortHack++));
			result.back().setSlider(o.curveType, o.points, o.pixelLength, span, o.repeat, std::move(times), createCurvesNow);
		}
	}

	std::sort(result.begin(), result.end(), [](const Hit &a, const Hit &b) {return a.time == b.time ? a.sortHack < b.sortHack : a.time < b.time;});

	applyStacking(result, map, AR, CS); // before the speed multiplier

	if (speed != 1.0f)
	{
		const double inverse = 1.0 / (double)speed;
		for (size_t i=0; i<result.size(); i++)
		{
			Hit &h = result[i];
			h.time = (long)((double)h.time * inverse);
			h.endTime = (long)((double)h.endTime * inverse);
			h.spanDuration = (double)h.spanDuration * inverse;
			for (size_t s=0; s<h.scoringTimes.size(); s++)
				h.scoringTimes[s].time = (double)h.scoringTimes[s].time * inverse;
		}
	}

	return result;
}
}

#endif
