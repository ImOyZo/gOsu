//================ Copyright (c) 2026, gOsu, All rights reserved. ================//
//
// Purpose:		smooth music position, runs on real time and slowly follows the audio
//
// $NoKeywords: $osumusicclock
//===============================================================================//

#ifndef OSUMUSICCLOCK_H
#define OSUMUSICCLOCK_H

#include <algorithm>
#include <cmath>

// the audio library only moves its position once per audio period (e.g. in steps of 10 ms).
// all corrections here depend on the elapsed time and not on the number of frames, so the result is the same at any framerate
class OsuMusicClock
{
public:
	OsuMusicClock() {reset(0.0, 0.0);}

	void reset(double audioPosMS, double realTime)
	{
		m_fPosMS = audioPosMS;
		m_fLastRealTime = realTime;
		m_fSyncStartTime = realTime;
	}

	// realTime in seconds, limitMultiplier for audio libraries with bigger steps
	double update(double audioPosMS, double realTime, double speed, double limitMultiplier = 1.0)
	{
		const double deltaTime = std::max(realTime - m_fLastRealTime, 0.0);
		const double advanceMS = deltaTime * 1000.0 * speed;
		const double limitMS = 20.0 * std::max(speed, 1.0) * limitMultiplier; // the steps of the audio position have to stay below this

		const double errorMS = audioPosMS - (m_fPosMS + advanceMS);

		// way off (or a huge lagspike), snap to the audio
		if (std::abs(errorMS) > limitMS*3.0 || deltaTime > 0.25)
		{
			reset(audioPosMS, realTime);
			return m_fPosMS;
		}

		// follow quickly while starting or off, then average over more and more steps
		if (std::abs(errorMS) > limitMS)
			m_fSyncStartTime = realTime;

		const double followTime = std::min(std::max(realTime - m_fSyncStartTime, 0.05), 1.0);
		const double correctionMS = errorMS * (1.0 - std::exp(-deltaTime / followTime));

		// always between half and double speed, never backwards
		m_fPosMS += advanceMS + std::min(std::max(correctionMS, -advanceMS*0.5), advanceMS);
		m_fLastRealTime = realTime;

		return m_fPosMS;
	}

private:
	double m_fPosMS;
	double m_fLastRealTime;
	double m_fSyncStartTime;
};

#endif
