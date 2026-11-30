// Compact profile saves standalone vs Godot (tools/godot_save_probe.gd): each
// save read (compact::read_profile) must give Godot's JSON, and written back
// (compact::write_profile) the same bytes Godot writes.
//   build/<platform>/save_check --path=<game> <probe out dir> <save>...
#include <bs_compat/engine.hpp>
#include <compact_save.h>

#include <cstdio>
#include <string>
#include <vector>

using namespace godot;

int main(int argc, char **argv) {
	std::vector<std::string> args;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a.rfind("--path=", 0) == 0) bs::compat::set_project_dir(a.substr(7));
		else args.push_back(a);
	}
	if (args.size() < 2) {
		std::fprintf(stderr, "usage: save_check --path=<game> <probe out dir> <save>...\n");
		return 2;
	}
	const String out = String::bs_from_utf8(args[0]);
	int64_t reads = 0, writes = 0, total = 0;
	for (size_t i = 1; i < args.size(); ++i) {
		const int64_t n = int64_t(i - 1);
		const String path = String::bs_from_utf8(args[i]);
		const Dictionary read = compact::read_profile(path);
		const String ours = JSON::stringify(read, "", true, true);
		const String theirs = FileAccess::get_file_as_string(out + "/" + String::num_int64(n) + ".read.json");
		++total;
		const bool read_same = ours == theirs;
		bool write_same = !read.has("value");
		if (read.has("value")) {
			const String error = compact::write_profile(out + "/" + String::num_int64(n) + ".standalone.json", read["value"]);
			const PackedByteArray mine = FileAccess::get_file_as_bytes(out + "/" + String::num_int64(n) + ".standalone.sav");
			const PackedByteArray godot = FileAccess::get_file_as_bytes(out + "/" + String::num_int64(n) + ".godot.sav");
			write_same = error.is_empty() && !mine.is_empty() && mine.bs_vector() == godot.bs_vector();
		}
		reads += read_same;
		writes += write_same;
		if (!read_same || !write_same)
			std::printf("DIFF %s: read %s, write %s\n", args[i].c_str(), read_same ? "same" : "differs", write_same ? "same" : "differs");
	}
	std::printf("SAVE_CHECK %s reads %lld/%lld identical, writes %lld/%lld byte-identical\n", reads == total && writes == total ? "PASS" : "FAIL",
			(long long)reads, (long long)total, (long long)writes, (long long)total);
	return reads == total && writes == total ? 0 : 1;
}
