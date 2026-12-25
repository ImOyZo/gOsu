// The few game types that OsuLazerAdapter.h needs, without the rest of the game.
//
// These mirror OsuDifficultyHitObject, BeatmapDiffcalcData (OsuDifficultyCalculator.h/.cpp)
// and OsuGameRules.h. If those change, change these too. The star rating check described
// in README.md will show a mismatch.

#ifndef RATING_GAMETYPES_H
#define RATING_GAMETYPES_H

#include "cbase.h"
#include "ConVar.h"
#include "OsuSliderCurves.h"

static ConVar osu_stars_slider_curve_points_separation("osu_stars_slider_curve_points_separation", 1.0f);

struct OsuGameRules
{
	static constexpr const float broken_gamefield_rounding_allowance = 1.00041f;

	static float mapDifficultyRange(float value, float min, float mid, float max)
	{
		if (value > 5.0f) return mid + (max - mid)*(value - 5.0f)/5.0f;
		if (value < 5.0f) return mid - (mid - min)*(5.0f - value)/5.0f;
		return mid;
	}

	static float getRawApproachTime(float AR) {return mapDifficultyRange(AR, 1800.0f, 1200.0f, 450.0f);}

	static float getRawHitCircleScale(float CS)
	{
		return std::max(0.0f, ((1.0f - 0.7f * (CS - 5.0f) / 5.0f) / 2.0f) * broken_gamefield_rounding_allowance);
	}

	static float getRawHitCircleDiameter(float CS) {return getRawHitCircleScale(CS) * 128.0f;}
};

class OsuDifficultyHitObject
{
public:
	enum class TYPE : char
	{
		INVALID = 0,
		CIRCLE,
		SPINNER,
		SLIDER,
	};

	struct SLIDER_SCORING_TIME
	{
		enum class TYPE
		{
			TICK,
			REPEAT,
			END,
		};

		TYPE type;
		float time;

		unsigned long long sortHack;
	};

public:
	OsuDifficultyHitObject(TYPE type, Vector2 pos, long time, long endTime, unsigned long long sortHack) : type(type), pos(pos), time(time), baseTime(time), endTime(endTime), baseEndTime(endTime), originalPos(pos), sortHack(sortHack) {}
	~OsuDifficultyHitObject() {delete curve;}

	OsuDifficultyHitObject(const OsuDifficultyHitObject&) = delete;
	OsuDifficultyHitObject& operator = (const OsuDifficultyHitObject&) = delete;

	OsuDifficultyHitObject(OsuDifficultyHitObject &&o) : type(o.type), pos(o.pos), time(o.time), baseTime(o.baseTime), endTime(o.endTime), baseEndTime(o.baseEndTime), originalPos(o.originalPos), sortHack(o.sortHack) {moveSlider(o);}
	OsuDifficultyHitObject& operator = (OsuDifficultyHitObject &&o)
	{
		if (this == &o) return *this;

		type = o.type;
		pos = o.pos;
		time = o.time;
		baseTime = o.baseTime;
		endTime = o.endTime;
		baseEndTime = o.baseEndTime;
		originalPos = o.originalPos;
		sortHack = o.sortHack;

		delete curve;
		moveSlider(o);
		return *this;
	}

	void setSlider(char curveType, const std::vector<Vector2> &controlPoints, float pixelLength, float spanDuration, int repeats, std::vector<SLIDER_SCORING_TIME> scoringTimes, bool createCurveNow)
	{
		this->osuSliderCurveType = curveType;
		this->pixelLength = pixelLength;
		this->spanDuration = spanDuration;
		this->repeats = repeats;
		this->scoringTimes = std::move(scoringTimes);

		if (controlPoints.size() > 1)
		{
			if (createCurveNow)
				curve = OsuSliderCurve::createCurve(curveType, controlPoints, pixelLength, osu_stars_slider_curve_points_separation.getFloat());
			else
			{
				scheduledCurveAlloc = true;
				scheduledCurveAllocControlPoints = controlPoints;
			}
		}
	}

	void updateStackPosition(float stackOffset)
	{
		scheduledCurveAllocStackOffset = stackOffset;
		pos = originalPos - Vector2(stack * stackOffset, stack * stackOffset);
		updateCurveStackPosition(stackOffset);
	}

	void updateCurveStackPosition(float stackOffset)
	{
		if (curve != NULL)
			curve->updateStackPosition(stack * stackOffset, false);
	}

	Vector2 getOriginalRawPosAt(long at)
	{
		if (type != TYPE::SLIDER || curve == NULL)
			return originalPos;

		if (at <= time)
			return curve->originalPointAt(0.0f);
		else if (at >= endTime)
			return curve->originalPointAt(repeats % 2 == 0 ? 0.0f : 1.0f);

		const float t = (float)(at - time) / spanDuration;
		const float floorVal = std::floor(t);
		return curve->originalPointAt((int)floorVal % 2 == 0 ? t - floorVal : floorVal + 1 - t);
	}

	long getDuration() const {return endTime - time;}

public:
	TYPE type;
	Vector2 pos;
	long time;
	long baseTime; // not adjusted by clockrate
	long endTime;
	long baseEndTime; // not adjusted by clockrate

	float spanDuration = 0.0f;
	char osuSliderCurveType = '\0';
	float pixelLength = 0.0f;
	std::vector<SLIDER_SCORING_TIME> scoringTimes;
	int repeats = 0;

	OsuSliderCurve *curve = NULL;
	bool scheduledCurveAlloc = false;
	std::vector<Vector2> scheduledCurveAllocControlPoints;
	float scheduledCurveAllocStackOffset = 0.0f;

	int stack = 0;
	Vector2 originalPos;
	unsigned long long sortHack;

private:
	void moveSlider(OsuDifficultyHitObject &o)
	{
		spanDuration = o.spanDuration;
		osuSliderCurveType = o.osuSliderCurveType;
		pixelLength = o.pixelLength;
		scoringTimes = std::move(o.scoringTimes);
		repeats = o.repeats;
		curve = o.curve;
		scheduledCurveAlloc = o.scheduledCurveAlloc;
		scheduledCurveAllocControlPoints = std::move(o.scheduledCurveAllocControlPoints);
		scheduledCurveAllocStackOffset = o.scheduledCurveAllocStackOffset;
		stack = o.stack;

		o.curve = NULL;
		o.scheduledCurveAlloc = false;
	}
};

struct OsuDifficultyCalculator
{
	struct BeatmapDiffcalcData
	{
		std::vector<OsuDifficultyHitObject> &sortedHitObjects;
		float CS, AR, OD;
		float speedMultiplier;
	};
};

#endif
