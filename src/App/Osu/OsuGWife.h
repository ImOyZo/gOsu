//================ Copyright (c) 2026, gOsu, All rights reserved. ================//
//
// Purpose:		gWife%, scores hits by how many ms they were off instead of 300/100/50
//
// $NoKeywords: $osugwife
//===============================================================================//

// NOTE: this file must not depend on the engine, tools/rating uses it too
// The shape of the curve is the one of Wife3 from Etterna, this is our own implementation. See docs/RATING_DESIGN.md

#ifndef OSUGWIFE_H
#define OSUGWIFE_H

#include <algorithm>
#include <cmath>

#include "OsuHitData.h"

namespace OsuGWife
{
// a perfect hit is worth 1
static const double MISS = -2.75;

// how much a slider loses. these two are first guesses, to be tuned
static const double DROPPED_PART = 1.0;	// per tick or repeat, breaks the combo
static const double DROPPED_END = 0.5;

// always the same strictness, no matter which OD was played (1.0 would be Judge 4 of Etterna)
static const double STRICTNESS = 0.5;

// what a hit is worth, for its error in ms of real time
inline double hit(double error)
{
	static const double scale = std::pow(STRICTNESS, 0.75);
	static const double perfect = 5.0*STRICTNESS;
	static const double zero = 65.0*scale; // error where a hit is worth nothing
	static const double deviation = 22.7*scale;
	static const double end = 180.0*STRICTNESS; // error where a hit is as bad as a miss

	error = std::abs(error);
	if (error <= perfect)
		return 1.0;
	else if (error <= zero)
		return std::erf((zero - error)/deviation);
	else if (error <= end)
		return MISS*(error - zero)/(end - zero);
	else
		return MISS;
}

inline bool isCounted(const OsuHitData::Object &object)
{
	return (object.type != OsuHitData::TYPE_SPINNER && object.headResult != OsuHitData::RESULT_NONE);
}

// ignoreTiming is for relax, where the game does the clicking
inline double object(const OsuHitData::Object &object, double speed, bool ignoreTiming = false)
{
	double points = (object.headResult == OsuHitData::RESULT_MISS ? MISS : (ignoreTiming ? 1.0 : hit(object.error/speed)));

	if (object.type == OsuHitData::TYPE_SLIDER)
	{
		points -= object.numPartsDropped*DROPPED_PART;
		if (object.endDropped)
			points -= DROPPED_END;
	}

	return std::max(points, MISS); // a slider is never worse than a miss
}

// average of all objects which were judged so far, 0 to 100
inline double percent(const std::vector<OsuHitData::Object> &objects, double speed, bool ignoreTiming = false)
{
	double points = 0;
	size_t num = 0;
	for (size_t i=0; i<objects.size(); i++)
	{
		if (!isCounted(objects[i])) continue;
		points += object(objects[i], speed, ignoreTiming);
		num++;
	}
	return (num > 0 ? std::max(points/(double)num, 0.0)*100.0 : 100.0);
}



// the rest is for scores which were played without saving the hits.
// what they are worth is estimated, for normally distributed errors. everything here is in ms of real time

// average worth of a hit
inline double expectedHit(double mean, double deviation)
{
	if (deviation <= 0.0) return hit(mean);

	double points = 0, weights = 0;
	for (int i=-80; i<=80; i++)
	{
		const double x = i*0.05;
		const double weight = std::exp(-0.5*x*x);
		points += weight*hit(mean + x*deviation);
		weights += weight;
	}
	return points/weights;
}

// how far off the player was on average, from the separate averages of early (< 0) and late (> 0) hits
inline double estimateMean(double early, double late, double deviation)
{
	if (deviation <= 0.0 || early > 0.0 || late < 0.0) return 0.0;

	double low = early, high = late;
	for (int i=0; i<40; i++)
	{
		const double mean = (low + high)/2;
		const double partLate = 0.5*std::erfc(-mean/(deviation*std::sqrt(2.0)));
		if (partLate*late + (1 - partLate)*early > mean) low = mean;
		else high = mean;
	}
	return (low + high)/2;
}

// spread of the errors, if only the number of 300s is known
inline double estimateDeviation(int num300s, int numHits, double hitWindow300)
{
	if (numHits < 1) return hitWindow300;

	// if (almost) everything is a 300, then the timing could still have been anything below some limit.
	// this uses the spread with a 10% chance of hitting only 300s
	const double part = std::max(0.05, std::min((double)num300s/numHits, std::pow(0.1, 1.0/numHits)));

	double low = 0, high = 6;
	for (int i=0; i<40; i++)
	{
		const double x = (low + high)/2;
		if (std::erf(x) < part) low = x;
		else high = x;
	}
	return hitWindow300/(high*std::sqrt(2.0));
}

inline double estimatePercent(double mean, double deviation, int numHits, int numMisses)
{
	if (numHits + numMisses < 1) return 0.0;
	return std::max((numHits*expectedHit(mean, deviation) + numMisses*MISS)/(numHits + numMisses), 0.0)*100.0;
}
}

#endif
