// Replays FullRunKernel requests recorded under Godot 4.7.1
// (tools/godot_kernel_record.gd) on the standalone build and compares each
// reply by the sha256 of JSON.stringify(reply, "", true, true):
//   build/<platform>/kernel_replay --path=<game dir> <requests.jsonl>
// Prints KERNEL_REPLAY PASS|FAIL <identical>/<requests>, and the time spent.
//   build/<platform>/kernel_replay --path=<game dir> --play <commands.jsonl>
// replays tools/godot_kernel_play_record.gd's transcript commands instead (a
// new kernel per transcript session, the recorded wall clock before each).
#include <bs_compat/engine.hpp>
#include <fullrun_kernel.h>
#include <fullrun_py_random.h>
#include <names.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <string>

using namespace godot;

namespace {
// String.sha256_text: the SHA-256 of the UTF-8 bytes, as lowercase hex
String sha256_text(const String &p_text) {
	const CharString bytes = p_text.utf8();
	const auto digest = fullrun::sha256(reinterpret_cast<const uint8_t *>(bytes.get_data()), size_t(bytes.length()));
	char hex[65];
	for (int i = 0; i < 32; ++i) std::snprintf(hex + 2 * i, 3, "%02x", digest[i]);
	return String(hex);
}
// godot_kernel_play_record.gd's norm: every `*tick*_ms` field is 0
Variant norm(const Variant &p_value) {
	if (p_value.get_type() == Variant::DICTIONARY) {
		const Dictionary in = p_value;
		Dictionary out;
		const Array keys = in.keys();
		for (int64_t i = 0; i < keys.size(); ++i) {
			const String key = Variant(keys[i]).stringify(); // str(k): ids are int keys
			// wall-clock fields (full_run_native_verify.gd _clocked)
			const bool clocked = (key.contains("tick") && key.ends_with("_ms")) || key == "remaining_seconds" || key == "collapse_age";
			out[keys[i]] = clocked ? Variant(int64_t(0)) : norm(in[keys[i]]);
		}
		return out;
	}
	if (p_value.get_type() == Variant::ARRAY) {
		const Array in = p_value;
		Array out;
		for (int64_t i = 0; i < in.size(); ++i) {
			// createloot: OS-seeded supply drops (SupplyDrops::os_random), left out
			if (in[i].get_type() == Variant::DICTIONARY && Dictionary(in[i]).get("kind", Variant()) == Variant("createloot")) continue;
			out.append(norm(in[i]));
		}
		return out;
	}
	return p_value;
}

double from_hex(const String &p_hex) {
	const CharString hex = p_hex.utf8();
	unsigned char bytes[8];
	for (int i = 0; i < 8; ++i) {
		unsigned value = 0;
		std::sscanf(hex.get_data() + 2 * i, "%2x", &value);
		bytes[i] = (unsigned char)value;
	}
	double out;
	std::memcpy(&out, bytes, 8);
	return out;
}

int play(const std::string &p_cases, const std::string &p_dump_dir) {
	std::ifstream in(p_cases);
	std::string line, current;
	Ref<FullRunKernel> kernel;
	std::map<std::string, std::pair<int64_t, int64_t>> per_file;
	int64_t total = 0, identical = 0, shown = 0;
	double ms = 0;
	while (std::getline(in, line)) {
		if (line.empty()) continue;
		const Array c = JSON::parse_string(String::utf8(line.c_str()));
		const std::string file = String(c[0]).utf8().get_data();
		const std::string session = file + "/" + String(c[1]).utf8().get_data();
		if (session != current) {
			kernel.instantiate();
			current = session;
		}
		FullRunKernel::py_probe("set_wall_clock", Array::make(from_hex(c[2])));
		const auto started = std::chrono::steady_clock::now();
		const Variant reply = kernel->request_text(c[3]);
		ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
		const String body = JSON::stringify(norm(reply), "", true, true);
		const bool same = sha256_text(body) == String(c[4]) && body.length() == int64_t(c[5]);
		++total;
		auto &f = per_file[file];
		++f.second;
		if (same) {
			++identical;
			++f.first;
		} else if (shown++ < 5) {
			if (!p_dump_dir.empty() && shown == 1) {
				const std::string name = p_dump_dir + "/standalone_first_diff.json";
				if (FILE *out = std::fopen(name.c_str(), "w")) {
					std::fputs(body.utf8().get_data(), out);
					std::fclose(out);
				}
			}
			std::printf("DIFF %s command %lld: %s\n  length %lld (godot %lld): %s\n", session.c_str(), (long long)f.second,
					String(c[3]).left(160).utf8().get_data(), (long long)body.length(), (long long)int64_t(c[5]), body.left(240).utf8().get_data());
		}
	}
	for (const auto &[file, n] : per_file) std::printf("%s: %lld/%lld identical\n", file.c_str(), (long long)n.first, (long long)n.second);
	std::printf("time: standalone %.0f ms\n", ms);
	std::printf("KERNEL_PLAY_REPLAY %s %lld/%lld\n", identical == total && total > 0 ? "PASS" : "FAIL", (long long)identical, (long long)total);
	return identical == total && total > 0 ? 0 : 1;
}

} // namespace

int main(int argc, char **argv) {
	// what register_types.cpp's module init does before any kernel runs
	Names::create();
	std::string cases, dump_dir;
	bool play_mode = false;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a.rfind("--path=", 0) == 0) bs::compat::set_project_dir(a.substr(7));
		else if (a.rfind("--dump=", 0) == 0) dump_dir = a.substr(7); // differing replies' JSON, one file each
		else if (a == "--play") play_mode = true;
		else cases = a;
	}
	if (play_mode) return play(cases, dump_dir);
	std::ifstream in(cases);
	std::string line;
	std::map<std::string, Ref<FullRunKernel>> kernels;
	std::map<std::string, std::pair<int64_t, int64_t>> per_map; // identical, total
	int64_t total = 0, identical = 0, shown = 0;
	double ours_ms = 0, theirs_ms = 0;
	while (std::getline(in, line)) {
		if (line.empty()) continue;
		const Array c = JSON::parse_string(String::utf8(line.c_str()));
		const String map = c[0];
		const std::string key = (map + String(":") + String(c[1])).utf8().get_data();
		const String text = c[2];
		// one kernel at a time, as the recorder's: the previous one is freed
		// first (kernels share an open archive while any of them holds it)
		if (text.contains("\"init_generation\"")) {
			kernels.clear();
			kernels[key].instantiate();
		}
		Ref<FullRunKernel> &kernel = kernels[key];
		const auto started = std::chrono::steady_clock::now();
		const Variant reply = kernel->request_json(text);
		ours_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
		theirs_ms += double(c[5]);
		const String body = JSON::stringify(reply, "", true, true);
		const bool same = sha256_text(body) == String(c[3]) && body.length() == int64_t(c[4]);
		++total;
		auto &m = per_map[map.utf8().get_data()];
		++m.second;
		if (same) {
			++identical;
			++m.first;
		} else if (!dump_dir.empty()) {
			const std::string name = dump_dir + "/" + key + "_" + std::to_string(total) + ".json";
			if (FILE *out = std::fopen(name.c_str(), "w")) {
				std::fputs(body.utf8().get_data(), out);
				std::fclose(out);
			}
		}
		if (!same && shown++ < 5) {
			std::printf("DIFF %s seed %s %s: length %lld (godot %lld)\n  %s\n", map.utf8().get_data(), String(c[1]).utf8().get_data(),
					text.utf8().get_data(), (long long)body.length(), (long long)int64_t(c[4]), body.left(300).utf8().get_data());
		}
	}
	for (const auto &[map, n] : per_map) std::printf("%s: %lld/%lld identical\n", map.c_str(), (long long)n.first, (long long)n.second);
	std::printf("time: standalone %.0f ms, godot %.0f ms\n", ours_ms, theirs_ms);
	std::printf("KERNEL_REPLAY %s %lld/%lld\n", identical == total && total > 0 ? "PASS" : "FAIL", (long long)identical, (long long)total);
	return identical == total && total > 0 ? 0 : 1;
}
