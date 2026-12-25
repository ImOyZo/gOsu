//================ Copyright (c) 2026, gOsu, All rights reserved. ================//
//
// Purpose:		rating of the current play until now, calculated in the background
//
// $NoKeywords: $osulr
//===============================================================================//

#ifndef OSULIVERATING_H
#define OSULIVERATING_H

#include "Resource.h"

#include "OsuScoreRatings.h"

class ResourceManager;

// rates a play as if the beatmap ended at the last judged object.
// this is too slow for the main thread, long beatmaps take several milliseconds
class OsuLiveRater : public Resource
{
public:
	struct State
	{
		State() : numObjects(0), gWife(0.0f), numMisses(0), numSliderBreaks(0) {;}

		OsuScoreRatings::MapSettings map;

		size_t numObjects; // judged so far, including spinners
		float gWife;
		int numMisses;
		int numSliderBreaks;
	};

public:
	OsuLiveRater() : Resource() {;}

	void setState(const State &state) {m_state = state;}

	inline const State &getState() const {return m_state;}
	inline const OsuRating::Ratings &getRating() const {return m_rating;}

private:
	virtual void init() {m_bReady = true;}
	virtual void initAsync();
	virtual void destroy() {;}

	State m_state;
	OsuRating::Ratings m_rating;

	// kept, because only the score changes from one hit to the next
	OsuScoreRatings::MapSettings m_loadedMap;
	OsuRating::MapDifficulty m_mapDifficulty;
};

class OsuLiveRating
{
public:
	OsuLiveRating(ResourceManager *resourceManager);
	~OsuLiveRating();

	// call this every frame. only one state is calculated at a time, those in between are skipped.
	// returns true if there is a new rating
	bool update(const OsuLiveRater::State &state);

	inline const OsuRating::Ratings &getRating() const {return m_rating;}

private:
	ResourceManager *m_resourceManager;

	OsuLiveRater *m_rater;
	bool m_bRating;
	bool m_bHasRated;

	OsuRating::Ratings m_rating;
};

#endif
