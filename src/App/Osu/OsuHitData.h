//================ Copyright (c) 2026, gOsu, All rights reserved. ================//
//
// Purpose:		per object hit data of a play, and the file it is stored in
//
// $NoKeywords: $osuhitdata
//===============================================================================//

// NOTE: this file must not depend on the engine, tools/rating uses it too

#ifndef OSUHITDATA_H
#define OSUHITDATA_H

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace OsuHitData
{
enum TYPE
{
	TYPE_CIRCLE = 0,
	TYPE_SLIDER = 1,
	TYPE_SPINNER = 2
};

// same values as OsuScore::HIT
enum RESULT
{
	RESULT_NONE = 0,
	RESULT_MISS = 1,
	RESULT_50 = 2,
	RESULT_100 = 3,
	RESULT_300 = 4
};

struct Object
{
	Object() : time(0), type(TYPE_CIRCLE), result(RESULT_NONE), headResult(RESULT_NONE), hasAim(false), endDropped(false), error(0), aimX(0), aimY(0), numParts(0), numPartsDropped(0) {;}

	int32_t time;			// start time in the map, in ms
	uint8_t type;
	uint8_t result;			// final judgement
	uint8_t headResult;		// circles and slider heads only, judged by timing
	bool hasAim;
	bool endDropped;		// sliders only
	int16_t error;			// ms of map time, negative = early. divide by the speed of the play to get real time. for misses, this is when it was missed
	int8_t aimX, aimY;		// cursor offset from the center of the circle on screen, 127 = circle radius
	uint8_t numParts;		// slider ticks and repeats, stops at 255
	uint8_t numPartsDropped;
};

struct Play
{
	Play() : timestamp(0), speed(1.0f) {;}

	// together, these two identify the score in scores.db
	std::string md5hash;
	uint64_t timestamp;

	float speed;
	std::vector<Object> objects; // same order as the objects in the map, sorted by time
};

// file format: plays one after another, new ones are only ever appended.
// a play which was cut off (crash, full disk) or damaged is skipped when reading, all others stay readable
//
// play:	magic, size of data, checksum of data, data
// data:	version (1 byte), md5hash (32 bytes), timestamp, speed, number of objects, objects (OBJECT_SIZE bytes each)

static const uint32_t MAGIC = 0x44484f67; // "gOHD"
static const uint8_t VERSION = 1;
static const size_t HEADER_SIZE = 12;
static const size_t PLAY_SIZE = 1 + 32 + 8 + 4 + 4;
static const size_t OBJECT_SIZE = 12;

template <typename T>
inline void put(std::string &out, T value)
{
	char bytes[sizeof(T)];
	memcpy(bytes, &value, sizeof(T));
	out.append(bytes, sizeof(T));
}

template <typename T>
inline T get(const char *&in)
{
	T value;
	memcpy(&value, in, sizeof(T));
	in += sizeof(T);
	return value;
}

// FNV-1a
inline uint32_t checksum(const char *data, size_t size)
{
	uint32_t hash = 2166136261u;
	for (size_t i=0; i<size; i++)
	{
		hash = (hash ^ (uint8_t)data[i]) * 16777619u;
	}
	return hash;
}

inline bool serialize(const Play &play, std::string &out)
{
	if (play.md5hash.length() != 32) return false;

	std::string data;
	data.reserve(PLAY_SIZE + play.objects.size()*OBJECT_SIZE);
	put<uint8_t>(data, VERSION);
	data.append(play.md5hash);
	put<uint64_t>(data, play.timestamp);
	put<float>(data, play.speed);
	put<uint32_t>(data, (uint32_t)play.objects.size());
	for (size_t i=0; i<play.objects.size(); i++)
	{
		const Object &o = play.objects[i];
		put<int32_t>(data, o.time);
		put<uint8_t>(data, (uint8_t)(o.type | (o.hasAim ? 4 : 0) | (o.endDropped ? 8 : 0)));
		put<uint8_t>(data, (uint8_t)(o.result | (o.headResult << 4)));
		put<int16_t>(data, o.error);
		put<int8_t>(data, o.aimX);
		put<int8_t>(data, o.aimY);
		put<uint8_t>(data, o.numParts);
		put<uint8_t>(data, o.numPartsDropped);
	}

	put<uint32_t>(out, MAGIC);
	put<uint32_t>(out, (uint32_t)data.size());
	put<uint32_t>(out, checksum(data.data(), data.size()));
	out.append(data);
	return true;
}

// reads the play which starts at the given position, and moves the position behind it. returns false if there is no valid play there
inline bool deserialize(const std::string &file, size_t &position, Play &play)
{
	if (file.size() < position + HEADER_SIZE) return false;

	const char *in = file.data() + position;
	if (get<uint32_t>(in) != MAGIC) return false;
	const uint32_t size = get<uint32_t>(in);
	const uint32_t expectedChecksum = get<uint32_t>(in);
	if (size < PLAY_SIZE || size > file.size() - position - HEADER_SIZE || checksum(in, size) != expectedChecksum) return false;

	if (get<uint8_t>(in) != VERSION) return false;
	play.md5hash.assign(in, 32);
	in += 32;
	play.timestamp = get<uint64_t>(in);
	play.speed = get<float>(in);
	const uint32_t numObjects = get<uint32_t>(in);
	if (numObjects != (size - PLAY_SIZE)/OBJECT_SIZE || (size - PLAY_SIZE) % OBJECT_SIZE != 0) return false;

	play.objects.assign(numObjects, Object());
	for (size_t i=0; i<play.objects.size(); i++)
	{
		Object &o = play.objects[i];
		o.time = get<int32_t>(in);
		const uint8_t flags = get<uint8_t>(in);
		o.type = flags & 3;
		o.hasAim = (flags & 4) != 0;
		o.endDropped = (flags & 8) != 0;
		const uint8_t results = get<uint8_t>(in);
		o.result = results & 15;
		o.headResult = results >> 4;
		o.error = get<int16_t>(in);
		o.aimX = get<int8_t>(in);
		o.aimY = get<int8_t>(in);
		o.numParts = get<uint8_t>(in);
		o.numPartsDropped = get<uint8_t>(in);
	}

	position += HEADER_SIZE + size;
	return true;
}

// all valid plays in the content of a file
inline std::vector<Play> readAll(const std::string &file)
{
	std::vector<Play> plays;
	size_t position = 0;
	while (position + HEADER_SIZE <= file.size())
	{
		Play play;
		if (deserialize(file, position, play))
			plays.push_back(play);
		else
			position++; // damaged, look for the next play
	}
	return plays;
}

inline bool readFile(const char *path, std::string &content)
{
	FILE *file = fopen(path, "rb");
	if (file == NULL) return false;

	content.clear();
	fseek(file, 0, SEEK_END);
	const long size = ftell(file);
	fseek(file, 0, SEEK_SET);
	if (size > 0)
	{
		content.resize((size_t)size);
		content.resize(fread(&content[0], 1, content.size(), file));
	}
	fclose(file);
	return true;
}

// looks for the play of one score
inline bool find(const char *path, const std::string &md5hash, uint64_t timestamp, Play &play)
{
	if (md5hash.length() != 32) return false;

	std::string content;
	if (!readFile(path, content)) return false;

	const size_t offset = HEADER_SIZE + 1; // of the md5hash
	for (size_t i=content.find(md5hash); i!=std::string::npos; i=content.find(md5hash, i + 1))
	{
		if (i < offset) continue;

		size_t position = i - offset;
		if (deserialize(content, position, play) && play.md5hash == md5hash && play.timestamp == timestamp) return true;
	}
	return false;
}

inline bool append(const char *path, const Play &play)
{
	std::string data;
	if (!serialize(play, data)) return false;

	FILE *file = fopen(path, "ab");
	if (file == NULL) return false;

	const bool written = (fwrite(data.data(), 1, data.size(), file) == data.size());
	return (fclose(file) == 0) && written;
}
}

#endif
