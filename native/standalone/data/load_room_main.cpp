// load_room: the standalone side of the data-loader parity and timing check.
//
//   load_room --path=<game dir> --map=<room> [--map=...]   one or more rooms
//   load_room --path=<game dir> --all                     every room folder
//   --hash  print H| lines like tools/godot_world_corpus.gd for diffing
//
// Output lines: H|<room>/<file>.json.gz|<sha256 short>|<sha256 full>|<usec>
//               T|<room>|<files>|<usec>
//               TOTAL|<usec>|<rss bytes>|<peak rss bytes>
// "short"/"full" = sha256 of JSON.stringify(parsed, "", true, false/true),
// exactly as the Godot script computes them.

#include "world_data.hpp"

#include <bs_compat/engine.hpp>
#include <fullrun_py.h>

#include <chrono>
#include <cstdio>

using namespace godot;

int main(int argc, char **argv) {
	bs::compat::set_cmdline(argc, argv);
	std::vector<std::string> maps;
	bool all = false, hash = false;
	for (int i = 1; i < argc; ++i) {
		std::string a = argv[i];
		if (a.rfind("--path=", 0) == 0) bs::compat::set_project_dir(a.substr(7));
		else if (a.rfind("--map=", 0) == 0) maps.push_back(a.substr(6));
		else if (a == "--all") all = true;
		else if (a == "--hash") hash = true;
	}
	if (all) {
		maps.clear();
		for (const String &d : DirAccess::get_directories_at("res://data/world")) maps.push_back(d.bs_utf8());
	}
	if (maps.empty()) {
		std::fprintf(stderr, "usage: load_room --path=<game dir> (--map=<room>... | --all) [--hash]\n");
		return 2;
	}
	auto now = [] { return std::chrono::steady_clock::now(); };
	auto us = [](auto a, auto b) { return (long long)std::chrono::duration_cast<std::chrono::microseconds>(b - a).count(); };
	long long grand = 0;
	bs::data::LoadTiming total;
	for (const auto &map : maps) {
		auto t_room = now();
		int count = 0;
		for (const auto &file : bs::data::WorldData::files(String::bs_from_utf8(map))) {
			auto t0 = now();
			Variant parsed = bs::data::WorldData::load(String::bs_from_utf8(map), String::bs_from_utf8(file), &total);
			auto dt = us(t0, now());
			++count;
			if (hash) {
				std::string a = fullrun::py::sha256_hex(JSON::stringify(parsed, "", true, false).bs_utf8());
				std::string b = fullrun::py::sha256_hex(JSON::stringify(parsed, "", true, true).bs_utf8());
				std::printf("H|%s/%s.json.gz|%s|%s|%lld\n", map.c_str(), file.c_str(), a.c_str(), b.c_str(), dt);
			}
		}
		long long room_us = us(t_room, now());
		grand += room_us;
		std::printf("T|%s|%d|%lld\n", map.c_str(), count, room_us);
	}
	std::printf("PHASES|read_us=%.0f|inflate_us=%.0f|parse_us=%.0f|gz_bytes=%zu|json_bytes=%zu\n", total.read_us, total.inflate_us,
			total.parse_us, total.compressed_bytes, total.json_bytes);
	std::printf("TOTAL|%lld|%llu|%llu\n", grand, (unsigned long long)OS::get_singleton()->get_static_memory_usage(),
			(unsigned long long)OS::get_singleton()->get_static_memory_peak_usage());
	return 0;
}
