//================ Copyright (c) 2026, gOsu, All rights reserved. ================//
//
// Purpose:		rating of the current play until now, calculated in the background
//
// $NoKeywords: $osulr
//===============================================================================//

#include "OsuLiveRating.h"

#include "ResourceManager.h"

void OsuLiveRater::initAsync()
{
	if (!(m_state.map == m_loadedMap))
	{
		m_mapDifficulty = OsuScoreRatings::calculateMap(m_state.map, m_bInterrupted);
		m_loadedMap = m_state.map;
	}

	m_rating = OsuScoreRatings::rate(OsuRating::upTo(m_mapDifficulty, m_state.numObjects), m_state.gWife, m_state.numMisses, m_state.numSliderBreaks);

	m_bAsyncReady = true;
}



OsuLiveRating::OsuLiveRating(ResourceManager *resourceManager)
{
	m_resourceManager = resourceManager;

	m_rater = new OsuLiveRater();
	m_bRating = false;
	m_bHasRated = false;
}

OsuLiveRating::~OsuLiveRating()
{
	m_resourceManager->destroyResource(m_rater);
}

bool OsuLiveRating::update(const OsuLiveRater::State &state)
{
	bool isNew = false;
	if (m_bRating)
	{
		if (!m_rater->isReady()) return false;

		m_bRating = false;
		m_bHasRated = true;
		m_rating = m_rater->getRating();
		isNew = true;
	}

	const OsuLiveRater::State &last = m_rater->getState();
	const bool isUpToDate = (m_bHasRated && state.numObjects == last.numObjects && state.gWife == last.gWife
							 && state.numMisses == last.numMisses && state.numSliderBreaks == last.numSliderBreaks && state.map == last.map);
	if (!isUpToDate)
	{
		m_rater->release();
		m_rater->setState(state);
		m_bRating = true;

		m_resourceManager->requestNextLoadAsync();
		m_resourceManager->requestNextLoadUnmanaged(); // otherwise it would be added to the list of resources again every time
		m_resourceManager->loadResource(m_rater);
	}

	return isNew;
}
