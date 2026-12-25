// Command line prototype of the new rating system, see README.md.
// Only reads maps. It never writes to the osu! folder or to the game's files.

#include "GameTypes.h"

#include "OsuLazerAdapter.h"
#include "OsuLazerDifficulty.h"

#include "BeatmapReader.h"
#include "OsuRating.h"
#include "OsuGWife.h"

#include <windows.h>
#include <shellapi.h>
#include <ctime>

struct Options
{
	std::wstring songs, csv, config;
	std::vector<std::wstring> paths, find;
	std::string mods, sort = "overall";
	double score = -1; // < 0 = map rating
	bool fullCombo = false;
	int top = 50, sample = 1, threads = 0;
};

struct Row
{
	bool ok = false;
	std::string name, path;
	OsuLazer::Attributes stars;
	OsuRating::Ratings rating;
	int objects = 0;
	double seconds = 0;
};

static std::string toUtf8(const std::wstring &s)
{
	if (s.empty()) return "";
	std::string result(WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0, NULL, NULL), '\0');
	WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), &result[0], (int)result.size(), NULL, NULL);
	return result;
}

static std::wstring fromUtf8(const std::string &s)
{
	if (s.empty()) return L"";
	std::wstring result(MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &result[0], (int)result.size());
	return result;
}

static std::wstring lower(std::wstring s)
{
	if (!s.empty()) CharLowerBuffW(&s[0], (DWORD)s.size());
	return s;
}

static bool readFile(const std::wstring &path, std::string &out)
{
	const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
	if (file == INVALID_HANDLE_VALUE) return false;

	const DWORD size = GetFileSize(file, NULL);
	DWORD read = 0;
	bool ok = (size != INVALID_FILE_SIZE && size < 64*1024*1024);
	if (ok)
	{
		out.assign(size, '\0');
		ok = (size == 0 || (ReadFile(file, &out[0], size, &read, NULL) && read == size));
	}
	CloseHandle(file);
	return ok;
}

static void listMaps(const std::wstring &folder, int depth, std::vector<std::wstring> &out)
{
	WIN32_FIND_DATAW data;
	const HANDLE handle = FindFirstFileW((folder + L"\\*").c_str(), &data);
	if (handle == INVALID_HANDLE_VALUE) return;

	do
	{
		const std::wstring name = data.cFileName;
		if (name == L"." || name == L"..") continue;

		if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
		{
			if (depth > 0) listMaps(folder + L"\\" + name, depth - 1, out);
		}
		else if (name.size() > 4 && lower(name.substr(name.size() - 4)) == L".osu")
			out.push_back(folder + L"\\" + name);
	}
	while (FindNextFileW(handle, &data));
	FindClose(handle);
}

static std::wstring exeFolder()
{
	wchar_t path[MAX_PATH] = {0};
	GetModuleFileNameW(NULL, path, MAX_PATH);
	const std::wstring s = path;
	return s.substr(0, s.find_last_of(L'\\'));
}

// "key value" lines, # starts a comment
static bool readConfig(const std::wstring &path, OsuRating::Config &cfg)
{
	std::string content;
	if (!readFile(path, content)) return false;

	std::istringstream stream(content);
	std::string line;
	while (std::getline(stream, line))
	{
		line = line.substr(0, line.find('#'));
		std::istringstream words(line);
		std::string key;
		double value;
		if (!(words >> key)) continue;
		if (cfg.values.count(key) == 0 || !(words >> value))
		{
			fprintf(stderr, "Error in config file: \"%s\"\n", key.c_str());
			return false;
		}
		cfg.values[key] = value;
	}
	return true;
}

// the song folder the game uses, from its own settings
static std::wstring findSongsFolder()
{
	std::string content;
	if (!readFile(exeFolder() + L"\\..\\..\\build\\cfg\\osu.cfg", content)) return L"";

	std::istringstream stream(content);
	std::string line;
	while (std::getline(stream, line))
	{
		if (line.compare(0, 11, "osu_folder ") != 0) continue;
		std::wstring folder = fromUtf8(line.substr(11));
		while (!folder.empty() && (folder.back() == L'\r' || folder.back() == L' ' || folder.back() == L'\\' || folder.back() == L'/')) folder.pop_back();
		return folder + L"\\Songs";
	}
	return L"";
}

static Row rateMap(const std::wstring &path, const Options &options, const OsuRating::Config &cfg)
{
	Row row;
	std::string content;
	Beatmap map;
	if (!readFile(path, content) || !BeatmapReader::parse(content, map) || map.mode != 0) return row;

	const auto has = [&](const char *mod) {
		for (size_t i=0; i+1<options.mods.size(); i+=2)
			if (options.mods.compare(i, 2, mod) == 0) return true;
		return false;
	};

	float speed = 1.0f;
	if (has("DT") || has("NC")) speed = 1.5f;
	else if (has("HT")) speed = 0.75f;
	if (has("HR"))
	{
		map.CS = std::min(map.CS*1.3f, 10.0f);
		map.AR = std::min(map.AR*1.4f, 10.0f);
		map.OD = std::min(map.OD*1.4f, 10.0f);
	}
	else if (has("EZ"))
	{
		map.CS *= 0.5f;
		map.AR *= 0.5f;
		map.OD *= 0.5f;
	}

	std::vector<OsuDifficultyHitObject> hits = BeatmapReader::build(map, map.AR, map.CS, speed);
	const std::atomic<bool> cancelled(false);
	const OsuDifficultyCalculator::BeatmapDiffcalcData data = {hits, map.CS, map.AR, map.OD, speed};
	const std::vector<OsuLazer::Object> objects = OsuLazer::preprocess(data, cancelled);
	if (objects.empty()) return row;

	OsuLazer::Mods mods;
	mods.Hidden = has("HD");
	row.stars = OsuLazer::Difficulty::calculate(objects, mods, cancelled).attributes;

	const OsuRating::MapDifficulty difficulty = OsuRating::calculate(objects, mods, cfg);
	const double goal = options.score < 0 ? cfg["map_goal"] : std::min(options.score, cfg["score_goal_cap"]);
	row.rating = OsuRating::rate(difficulty, goal, options.fullCombo, cfg);

	row.name = map.name();
	row.path = toUtf8(path);
	row.objects = (int)hits.size();
	row.seconds = (hits.back().endTime - hits.front().time)/1000.0;
	row.ok = true;
	return row;
}

struct Job
{
	const std::vector<std::wstring> *files;
	std::vector<Row> *rows;
	const Options *options;
	const OsuRating::Config *cfg;
	std::atomic<size_t> next;
};

static DWORD WINAPI worker(LPVOID argument)
{
	Job &job = *(Job*)argument;
	while (true)
	{
		const size_t i = job.next++;
		if (i >= job.files->size()) return 0;
		try
		{
			(*job.rows)[i] = rateMap((*job.files)[i], *job.options, *job.cfg);
		}
		catch (const std::exception &) {} // counted as unreadable
	}
}

static double sortValue(const Row &row, const std::string &key)
{
	if (key == "stars") return row.stars.StarRating;
	for (int i=0; i<OsuRating::NUM_SKILLS; i++)
	{
		std::string name = OsuRating::skillName(i);
		name[0] = (char)tolower(name[0]);
		if (key == name) return row.rating.skill[i];
	}
	return row.rating.overall;
}

static std::string csvQuote(std::string s)
{
	for (size_t i=0; (i = s.find('"', i)) != std::string::npos; i+=2) s.insert(i, "\"");
	return "\"" + s + "\"";
}

// what the game saved about your plays. unstable rate and counts must match the results screen
static int printPlays(const std::wstring &path)
{
	std::string content;
	if (!readFile(path, content)) {fprintf(stderr, "Could not read %s\n", toUtf8(path).c_str()); return 1;}

	const std::vector<OsuHitData::Play> plays = OsuHitData::readAll(content);
	printf("Time (UTC)          Map        Speed Objects   300   100    50  Miss |  gWife%% Unstable  Early   Late | Parts lost  Ends lost\n");
	for (const OsuHitData::Play &play : plays)
	{
		int counts[5] = {0}, partsLost = 0, endsLost = 0, numEarly = 0, numLate = 0;
		double early = 0, late = 0, average = 0, variance = 0;
		std::vector<double> errors;
		for (const OsuHitData::Object &o : play.objects)
		{
			if (o.result < 5) counts[o.result]++;
			partsLost += o.numPartsDropped;
			endsLost += (o.type == OsuHitData::TYPE_SLIDER && o.endDropped);

			// like the game, which also counts a completed spinner as a perfect hit
			const bool spinner = (o.type == OsuHitData::TYPE_SPINNER);
			if ((spinner ? o.result : o.headResult) != OsuHitData::RESULT_MISS) errors.push_back(spinner ? 0 : o.error);
		}
		for (double e : errors)
		{
			average += e/errors.size();
			if (e <= 0) {early += e; numEarly++;}
			if (e >= 0) {late += e; numLate++;}
		}
		for (double e : errors) variance += (e - average)*(e - average)/errors.size();

		char date[32] = "?";
		const time_t timestamp = (time_t)play.timestamp;
		if (const tm *t = gmtime(&timestamp)) strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", t);
		printf("%-19s %.8s.. %5.2f %7u %5i %5i %5i %5i | %7.2f %8.2f %6.2f %6.2f | %10i %10i\n", date, play.md5hash.c_str(), play.speed, (unsigned)play.objects.size(), counts[OsuHitData::RESULT_300], counts[OsuHitData::RESULT_100], counts[OsuHitData::RESULT_50], counts[OsuHitData::RESULT_MISS],
			OsuGWife::percent(play.objects, play.speed), std::sqrt(variance)*10/play.speed, numEarly > 0 ? early/numEarly : 0, numLate > 0 ? late/numLate : 0, partsLost, endsLost);
	}
	printf("\n%u plays\n", (unsigned)plays.size());
	return 0;
}

static void usage()
{
	puts("Rates osu! maps with the new gOsu rating system (prototype).\n"
		"\n"
		"  rating.exe [options] [map.osu or folder ...]\n"
		"\n"
		"Without a map or folder, the game's song folder is used.\n"
		"\n"
		"  --find \"words\"    only maps whose folder or file name contains all words\n"
		"  --mods HDDT       HD, HR, EZ, DT, NC, HT\n"
		"  --score 97.5      rate a score with this score% instead of the map\n"
		"  --fc              the score is a full combo\n"
		"  --sort jump       overall, jump, flow, speed, stamina, reading, stars\n"
		"  --top 50          number of maps to show, 0 for all\n"
		"  --sample 10       only every 10th map\n"
		"  --csv file.csv    save all results as a table\n"
		"  --songs folder    use another song folder\n"
		"  --config file     use other settings than rating.cfg\n"
		"  --plays           show the hit data which the game saved for your plays\n"
		"  --threads 4       number of maps rated at the same time");
}

int main()
{
	SetConsoleOutputCP(CP_UTF8);

	Options options;
	int argc = 0;
	wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	for (int i=1; i<argc; i++)
	{
		const std::wstring arg = argv[i];
		if (arg == L"--help" || arg == L"-h" || arg == L"/?") {usage(); return 0;}
		if (arg == L"--fc") {options.fullCombo = true; continue;}
		if (arg == L"--plays") return printPlays(exeFolder() + L"\\..\\..\\build\\hitdata.db");
		if (arg.compare(0, 2, L"--") != 0) {options.paths.push_back(arg); continue;}

		if (i+1 >= argc) {fprintf(stderr, "Missing value for %s\n", toUtf8(arg).c_str()); return 1;}
		const std::wstring value = argv[++i];
		if (arg == L"--find")
		{
			std::wistringstream words(lower(value));
			std::wstring word;
			while (words >> word) options.find.push_back(word);
		}
		else if (arg == L"--mods")
		{
			options.mods = toUtf8(value);
			for (char &c : options.mods) c = (char)toupper(c);
			for (size_t m=0; m<options.mods.size(); m+=2)
			{
				const std::string mod = options.mods.substr(m, 2);
				if (mod != "HD" && mod != "HR" && mod != "EZ" && mod != "DT" && mod != "NC" && mod != "HT") {fprintf(stderr, "Unknown mod: %s\n", mod.c_str()); return 1;}
			}
		}
		else if (arg == L"--score") options.score = wcstod(value.c_str(), NULL)/100;
		else if (arg == L"--sort") options.sort = toUtf8(lower(value));
		else if (arg == L"--top") options.top = _wtoi(value.c_str());
		else if (arg == L"--sample") options.sample = std::max(1, _wtoi(value.c_str()));
		else if (arg == L"--csv") options.csv = value;
		else if (arg == L"--songs") options.songs = value;
		else if (arg == L"--config") options.config = value;
		else if (arg == L"--threads") options.threads = _wtoi(value.c_str());
		else {fprintf(stderr, "Unknown option: %s (--help shows all options)\n", toUtf8(arg).c_str()); return 1;}
	}
	LocalFree(argv);

	OsuRating::Config cfg;
	if (!readConfig(options.config.empty() ? exeFolder() + L"\\rating.cfg" : options.config, cfg))
	{
		fprintf(stderr, "Could not use the config file.\n");
		return 1;
	}

	// collect maps
	std::vector<std::wstring> found, files;
	if (options.paths.empty())
	{
		const std::wstring songs = options.songs.empty() ? findSongsFolder() : options.songs;
		if (songs.empty()) {fprintf(stderr, "Song folder not found, use --songs folder\n"); return 1;}
		listMaps(songs, 1, found);
	}
	for (const std::wstring &path : options.paths)
	{
		const DWORD attributes = GetFileAttributesW(path.c_str());
		if (attributes == INVALID_FILE_ATTRIBUTES) {fprintf(stderr, "Not found: %s\n", toUtf8(path).c_str()); return 1;}
		if (attributes & FILE_ATTRIBUTE_DIRECTORY) listMaps(path, 1, found);
		else found.push_back(path);
	}

	size_t matching = 0;
	for (const std::wstring &path : found)
	{
		// folder and file name only
		size_t start = path.find_last_of(L"\\/");
		start = (start == std::wstring::npos || start == 0) ? 0 : path.find_last_of(L"\\/", start - 1);
		const std::wstring name = lower(start == std::wstring::npos ? path : path.substr(start));

		bool matches = true;
		for (const std::wstring &word : options.find) matches = matches && name.find(word) != std::wstring::npos;
		if (matches && matching++ % options.sample == 0) files.push_back(path);
	}
	if (files.empty()) {fprintf(stderr, "No maps found.\n"); return 1;}

	// rate them
	std::vector<Row> rows(files.size());
	Job job;
	job.files = &files;
	job.rows = &rows;
	job.options = &options;
	job.cfg = &cfg;
	job.next = 0;

	SYSTEM_INFO system;
	GetSystemInfo(&system);
	const int threadCount = clamp<int>(options.threads > 0 ? options.threads : (int)system.dwNumberOfProcessors/2, 1, 32);
	std::vector<HANDLE> threads;
	for (int i=0; i<threadCount; i++) threads.push_back(CreateThread(NULL, 0, worker, &job, 0, NULL));
	for (HANDLE thread : threads)
	{
		WaitForSingleObject(thread, INFINITE);
		CloseHandle(thread);
	}

	const size_t total = rows.size();
	rows.erase(std::remove_if(rows.begin(), rows.end(), [](const Row &r) {return !r.ok;}), rows.end());
	std::stable_sort(rows.begin(), rows.end(), [&](const Row &a, const Row &b) {return sortValue(a, options.sort) > sortValue(b, options.sort);});

	// print
	printf("Overall   Jump   Flow  Speed Stamina Reading | Stars | Map\n");
	for (size_t i=0; i<rows.size() && (options.top <= 0 || i < (size_t)options.top); i++)
	{
		const Row &r = rows[i];
		printf("%7.2f %6.2f %6.2f %6.2f %7.2f %7.2f | %5.2f | %s\n", r.rating.overall, r.rating.skill[OsuRating::JUMP], r.rating.skill[OsuRating::FLOW], r.rating.skill[OsuRating::SPEED], r.rating.skill[OsuRating::STAMINA], r.rating.skill[OsuRating::READING], r.stars.StarRating, r.name.c_str());
	}
	printf("\n%u maps rated", (unsigned)rows.size());
	if (total > rows.size()) printf(", %u skipped (other game modes or unreadable)", (unsigned)(total - rows.size()));
	printf("\n");

	if (!options.csv.empty())
	{
		FILE *file = _wfopen(options.csv.c_str(), L"wb");
		if (file == NULL) {fprintf(stderr, "Could not write the csv file.\n"); return 1;}
		fprintf(file, "overall,jump,flow,speed,stamina,reading,stars,lazer_aim,lazer_speed,lazer_reading,objects,seconds,name,path\n");
		for (const Row &r : rows)
		{
			fprintf(file, "%.4f", r.rating.overall);
			for (int i=0; i<OsuRating::NUM_SKILLS; i++) fprintf(file, ",%.4f", r.rating.skill[i]);
			fprintf(file, ",%.4f,%.4f,%.4f,%.4f,%i,%.1f,%s,%s\n", r.stars.StarRating, r.stars.AimDifficulty, r.stars.SpeedDifficulty, r.stars.ReadingDifficulty, r.objects, r.seconds, csvQuote(r.name).c_str(), csvQuote(r.path).c_str());
		}
		fclose(file);
	}
	return 0;
}
