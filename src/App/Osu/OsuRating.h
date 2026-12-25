//================ Copyright (c) 2026, gOsu, All rights reserved. ================//
//
// Purpose:		skill ratings of beatmaps
//
// $NoKeywords: $osurating
//===============================================================================//

// NOTE: this file must not depend on the engine, tools/rating uses it too
// Everything here is described in docs/RATING_DESIGN.md
//
// The idea (rating = the skill needed to reach a score on this map) comes from Etterna's MSD.
// This is our own implementation, no Etterna code is used.

#ifndef OSURATING_H
#define OSURATING_H

#include "OsuLazerDifficulty.h"

#include <map>
#include <string>

namespace OsuRating
{
// increase this after every change which affects ratings (here or in OsuGWife.h). all saved ratings are then calculated again
static const int VERSION = 1;

enum Skill
{
	JUMP,
	FLOW,
	SPEED,
	STAMINA,
	READING,
	NUM_SKILLS // Tech needs its own formula and is added later
};

inline const char *skillName(int skill)
{
	static const char *names[NUM_SKILLS] = {"Jump", "Flow", "Speed", "Stamina", "Reading"};
	return names[skill];
}

// the numbers the game uses. tools/rating can try others, see its rating.cfg
struct Config
{
	std::map<std::string, double> values;

	Config()
	{
		values["map_goal"] = 0.93;
		values["score_goal_cap"] = 0.99;
		values["point_loss_power"] = 1.7;

		values["scale"] = 6.77;
		values["scale_jump"] = 1.30;
		values["scale_flow"] = 1.45;
		values["scale_speed"] = 5.07;
		values["scale_stamina"] = 1.0;
		values["scale_reading"] = 3.91;

		values["stamina_effort"] = 0.70;
		values["stamina_seconds"] = 60.0;
		values["stamina_recovery_seconds"] = 20.0;
		values["stamina_max_tax"] = 0.12;
		values["stamina_low"] = 0.80;
		values["stamina_high"] = 1.05;

		values["overall_power"] = 4.0;
		values["full_combo_bonus"] = 0.02;

		// limits for scores
		values["rating_cap"] = 80.0;
		values["low_score"] = 0.60;
		values["low_score_power"] = 1.0;
		values["short_map_seconds"] = 60.0;
		values["short_map_factor"] = 0.80;
	}

	double operator [] (const char *key) const {return values.at(key);}
};

inline const Config &getConfig()
{
	static const Config config;
	return config;
}

// per object difficulty of one skill, on the common scale
typedef std::vector<double> Difficulties;

struct MapDifficulty
{
	Difficulties skill[NUM_SKILLS]; // STAMINA stays empty, it is derived from SPEED
	std::vector<double> seconds; // time since the previous object
	std::vector<int> index; // which object of the beatmap this is (spinners and the very first object are not in here)
};

inline MapDifficulty calculate(const std::vector<OsuLazer::Object> &objects, const OsuLazer::Mods &mods, const Config &cfg)
{
	using namespace OsuLazer;
	using namespace OsuLazer::Difficulty;

	const double scale = cfg["scale"];
	const double scaleJump = scale*cfg["scale_jump"], scaleFlow = scale*cfg["scale_flow"], scaleSpeed = scale*cfg["scale_speed"], scaleReading = scale*cfg["scale_reading"];

	// strain to rating curves have the same shape as lazer's
	const auto aimCurve = [](double strain) {return 0.02275*std::pow(10*strain, 0.63);};
	const auto tapCurve = [](double strain) {return 0.0675*std::sqrt(strain);};

	MapDifficulty result;
	double jump = 0, flowing = 0, speed = 0, read = 0;
	for (size_t i=0; i<objects.size(); i++)
	{
		const Object &o = objects[i];

		// aim, same as AimSkill::strainAt(), but jumps and flow are kept apart
		{
			const double decay = std::pow(0.2, o.AdjustedDeltaTime/1000);
			const double s = snap(objects, o, true)*70.9, a = agility(o, previous(objects, o))*2.35, f = flow(objects, o, true)*242;
			const double combined = norm(1.2, s, a);
			const double ratio = f/combined;
			const double pJump = ratio == 0 ? 0 : (std::isnan(ratio) ? 1 : 1/(1 + std::exp(-7.27*std::log(ratio))));
			jump = jump*decay + combined*pJump*1.12*(1 - decay);
			flowing = flowing*decay + f*(1 - pJump)*1.12*(1 - decay);
		}

		// tapping, without the rhythm bonus (that belongs to Tech)
		{
			const double decay = std::pow(0.3, o.AdjustedDeltaTime/1000);
			speed = speed*decay + speedValue(objects, o)*1.16*(1 - decay);
		}

		// reading
		{
			const double decay = std::pow(0.8, o.DeltaTime/1000);
			read = read*decay + OsuLazer::Difficulty::reading(objects, o, mods.Hidden)*2.5*(1 - decay);
		}

		if (o.Type == ObjectType::Spinner) continue; // not scored

		result.skill[JUMP].push_back(scaleJump*aimCurve(jump));
		result.skill[FLOW].push_back(scaleFlow*aimCurve(flowing));
		result.skill[SPEED].push_back(scaleSpeed*tapCurve(speed));
		result.skill[READING].push_back(scaleReading*tapCurve(read));
		result.seconds.push_back(o.DeltaTime/1000);
		result.index.push_back(o.Index + 1); // lazer does not count the first object
	}

	// skills which the game takes over
	if (mods.Relax)
		result.skill[SPEED].clear();
	if (mods.Autopilot)
	{
		result.skill[JUMP].clear();
		result.skill[FLOW].clear();
	}

	return result;
}

// the same map, but cut off after some objects. used while playing
inline MapDifficulty upTo(const MapDifficulty &map, size_t numObjects)
{
	const size_t count = std::lower_bound(map.index.begin(), map.index.end(), (int)numObjects) - map.index.begin();

	MapDifficulty result;
	for (int i=0; i<NUM_SKILLS; i++)
	{
		if (!map.skill[i].empty()) result.skill[i].assign(map.skill[i].begin(), map.skill[i].begin() + count);
	}
	result.seconds.assign(map.seconds.begin(), map.seconds.begin() + count);
	result.index.assign(map.index.begin(), map.index.begin() + count);
	return result;
}

// Smallest skill x for which the average of min(1, (x/d)^power) reaches the goal.
// Sorting the objects makes this exact: between two neighbouring difficulties, only the
// harder objects lose points, so x can be calculated directly.
class Solver
{
public:
	Solver(Difficulties difficulties, double power) : m_d(std::move(difficulties)), m_power(power)
	{
		// strain left over from long ago is tiny, but not zero: the negative power below would overflow
		for (double &d : m_d) if (!(d > 1e-6)) d = 0;

		std::sort(m_d.begin(), m_d.end());
		m_harder.assign(m_d.size() + 1, 0.0);
		for (size_t i=m_d.size(); i>0; i--)
			m_harder[i-1] = m_harder[i] + (m_d[i-1] > 0 ? std::pow(m_d[i-1], -m_power) : 0.0);
	}

	double solve(double goal) const
	{
		if (m_d.empty()) return 0;
		const double required = goal*m_d.size();

		// first object which the player does not have to master completely
		size_t low = 0, high = m_d.size();
		while (low < high)
		{
			const size_t mid = (low + high)/2;
			if (points(mid) >= required) high = mid;
			else low = mid + 1;
		}
		if (low >= m_d.size()) return m_d.back();
		if (m_d[low] <= 0) return 0; // the easy objects alone reach the goal, or the skill is not used at all
		return std::pow(std::max(0.0, required - low)/m_harder[low], 1/m_power);
	}

private:
	// points with a skill of exactly m_d[index]
	double points(size_t index) const {return index + std::pow(m_d[index], m_power)*m_harder[index];}

	std::vector<double> m_d;
	std::vector<double> m_harder;
	double m_power;
};

// tapping again, but the player gets tired: difficulty rises while working hard
// compared to their own skill, and falls back when it gets easy
inline double solveTired(const MapDifficulty &map, double goal, const Config &cfg)
{
	const Difficulties &d = map.skill[SPEED];
	if (d.empty()) return 0;

	const double power = cfg["point_loss_power"], effort = cfg["stamina_effort"], tax = cfg["stamina_max_tax"];
	const double tireSeconds = cfg["stamina_seconds"], restSeconds = cfg["stamina_recovery_seconds"];

	const auto points = [&](double x)
	{
		double tired = 0, sum = 0;
		for (size_t i=0; i<d.size(); i++)
		{
			const double work = (d[i]/x - effort)/(1 - effort);

			// pauses longer than half a second are rest
			const double active = std::min(0.5, map.seconds[i]);
			tired += work > 0 ? active*std::min(work, 2.0)/tireSeconds : active*work/restSeconds;
			tired -= (map.seconds[i] - active)/restSeconds;
			tired = clamp(tired, 0.0, 1.0);

			const double tiredDifficulty = d[i]*(1 + tax*tired);
			sum += tiredDifficulty > x ? std::pow(x/tiredDifficulty, power) : 1;
		}
		return sum/d.size();
	};

	double low = 0, high = *std::max_element(d.begin(), d.end())*(1 + tax);
	if (high <= 0) return 0;
	for (int i=0; i<24; i++)
	{
		const double mid = (low + high)/2;
		if (points(mid) >= goal) high = mid;
		else low = mid;
	}
	return high;
}

struct Ratings
{
	double skill[NUM_SKILLS];
	double overall;

	Ratings() : overall(0) {std::fill(skill, skill + NUM_SKILLS, 0.0);}
};

// Blend of all skills, never lower than the best one.
// Speed and Stamina are both about tapping, so only the higher one counts.
// Otherwise long streams would be rewarded twice.
inline double mapOverall(const double *skills, double power)
{
	const double best = *std::max_element(skills, skills + NUM_SKILLS);
	if (best <= 0) return 0;
	double sum = 0;
	for (int i=0; i<NUM_SKILLS; i++)
	{
		if (i == SPEED || i == STAMINA) continue;
		sum += std::pow(skills[i]/best, power);
	}
	sum += std::pow(std::max(skills[SPEED], skills[STAMINA])/best, power);
	return best*std::pow(sum, 1/power);
}

inline Ratings rate(const MapDifficulty &map, double goal, bool fullCombo, const Config &cfg)
{
	Ratings r;
	for (int i=0; i<NUM_SKILLS; i++)
		r.skill[i] = (i == STAMINA) ? 0 : Solver(map.skill[i], cfg["point_loss_power"]).solve(goal);

	// stamina = tired tapping, weighted by how much getting tired matters on this map
	// (always measured at the map goal, otherwise a better score could lower the rating)
	const double fresh = Solver(map.skill[SPEED], cfg["point_loss_power"]).solve(cfg["map_goal"]);
	if (fresh > 0)
	{
		const double share = OsuLazer::clamp((solveTired(map, cfg["map_goal"], cfg)/fresh - 1)/cfg["stamina_max_tax"], 0.0, 1.0);
		r.skill[STAMINA] = solveTired(map, goal, cfg)*cfg["scale_stamina"]*OsuLazer::lerp(cfg["stamina_low"], cfg["stamina_high"], share);
	}

	const double bonus = fullCombo ? 1 + cfg["full_combo_bonus"] : 1;
	for (int i=0; i<NUM_SKILLS; i++) r.skill[i] *= bonus;
	r.overall = mapOverall(r.skill, cfg["overall_power"]);
	return r;
}

// rating of a played score. gWife is 0 to 1
inline Ratings rateScore(const MapDifficulty &map, double gWife, bool fullCombo, const Config &cfg)
{
	if (gWife <= 0) return Ratings();

	Ratings r = rate(map, std::min(gWife, cfg["score_goal_cap"]), fullCombo, cfg);

	// a very low score on a very hard map says little about skill
	double factor = 1;
	if (gWife < cfg["low_score"])
		factor /= std::pow(1 + cfg["low_score"] - gWife, cfg["low_score_power"]);

	// very short maps are easier to get lucky on. pauses do not count
	double seconds = 0;
	for (size_t i=0; i<map.seconds.size(); i++) seconds += std::min(map.seconds[i], 1.0);
	factor *= cfg["short_map_factor"] + (1 - cfg["short_map_factor"])*std::min(seconds/cfg["short_map_seconds"], 1.0);

	// broken maps can be absurdly hard
	for (int i=0; i<NUM_SKILLS; i++) r.skill[i] = std::min(r.skill[i]*factor, cfg["rating_cap"]);
	r.overall = std::min(mapOverall(r.skill, cfg["overall_power"]), cfg["rating_cap"]);
	return r;
}

// one skill of a player, from the ratings of their scores in that skill (the best one of every map).
// it takes several good scores to prove a rating, and easy ones add nothing
inline double playerSkill(const std::vector<double> &scores)
{
	double low = 0, high = 100;
	for (int i=0; i<40; i++)
	{
		const double rating = (low + high)/2;
		double proof = 0;
		for (size_t s=0; s<scores.size(); s++)
		{
			if (scores[s] > 0) proof += std::max(0.0, 2/std::erfc(0.1*(scores[s] - rating)) - 2);
		}
		if (proof > std::pow(2.0, rating/10)) low = rating;
		else high = rating;
	}
	return low*1.05;
}

// every skill counts, the best ones most
inline double playerOverall(const double *skills)
{
	double sorted[NUM_SKILLS];
	std::copy(skills, skills + NUM_SKILLS, sorted);
	std::sort(sorted, sorted + NUM_SKILLS, std::greater<double>());

	double sum = 0, weights = 0, weight = 1;
	for (int i=0; i<NUM_SKILLS; i++, weight*=0.7)
	{
		sum += sorted[i]*weight;
		weights += weight;
	}
	return sum/weights;
}
}

#endif
