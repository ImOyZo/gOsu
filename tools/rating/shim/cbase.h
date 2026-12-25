// Minimal stand-in for the engine's cbase.h, so that the game's slider and
// difficulty code can be compiled without the engine.
#ifndef RATING_SHIM_CBASE_H
#define RATING_SHIM_CBASE_H

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <stack>
#include <string>
#include <vector>

#include "Vectors.h"

#define SAFE_DELETE(p) { if(p) { delete (p); (p) = NULL; } }
#define PI 3.1415926535897932384626433832795

template <class T>
inline T clamp(T x, T a, T b)
{
	return x < a ? a : (x > b ? b : x);
}

template <class T>
inline T lerp(T x1, T x2, T percent)
{
	return x1*(1-percent) + x2*percent;
}

#endif
