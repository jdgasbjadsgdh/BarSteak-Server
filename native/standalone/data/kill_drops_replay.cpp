// Replays the KillDrops calls game/tools/kill_drops_record.tscn recorded under
// Godot 4.7.1, on the standalone build (the compat RandomNumberGenerator), and
// compares each result and the generator's state after it:
//   build/<platform>/kill_drops_replay <cases.jsonl>
// Prints KILL_DROPS_REPLAY PASS|FAIL <identical>/<calls>.
#include <bs_compat/engine.hpp>
#include <godot_cpp/classes/random_number_generator.hpp>
#include <kill_drops.h>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <string>

using namespace godot;

namespace {

Variant dec(const Variant &p_tagged) {
	const Array t = p_tagged;
	const String tag = t[0];
	if (tag == "n") return Variant();
	if (tag == "b") return bool(t[1]);
	if (tag == "i") return String(t[1]).to_int();
	if (tag == "f") {
		const CharString hex = String(t[1]).utf8();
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
	if (tag == "s") return String(t[1]);
	if (tag == "sn") return StringName(String(t[1]));
	if (tag == "a") {
		Array out;
		const Array items = t[1];
		for (int64_t i = 0; i < items.size(); ++i) out.append(dec(items[i]));
		return out;
	}
	if (tag == "d") {
		Dictionary out;
		const Array pairs = t[1];
		for (int64_t i = 0; i < pairs.size(); ++i) {
			const Array kv = pairs[i];
			out[dec(kv[0])] = dec(kv[1]);
		}
		return out;
	}
	return Variant();
}

Variant enc(const Variant &p_value) {
	switch (p_value.get_type()) {
		case Variant::NIL: return Array::make("n");
		case Variant::BOOL: return Array::make("b", p_value);
		case Variant::INT: return Array::make("i", String::num_int64(int64_t(p_value)));
		case Variant::FLOAT: {
			const double value = p_value;
			unsigned char bytes[8];
			std::memcpy(bytes, &value, 8);
			char hex[17];
			for (int i = 0; i < 8; ++i) std::snprintf(hex + 2 * i, 3, "%02x", bytes[i]);
			return Array::make("f", String(hex));
		}
		case Variant::STRING: return Array::make("s", p_value);
		case Variant::STRING_NAME: return Array::make("sn", String(p_value));
		case Variant::ARRAY: {
			Array out;
			const Array items = p_value;
			for (int64_t i = 0; i < items.size(); ++i) out.append(enc(items[i]));
			return Array::make("a", out);
		}
		case Variant::DICTIONARY: {
			Array pairs;
			const Dictionary d = p_value;
			const Array keys = d.keys();
			for (int64_t i = 0; i < keys.size(); ++i) pairs.append(Array::make(enc(keys[i]), enc(d[keys[i]])));
			return Array::make("d", pairs);
		}
		default: return Array::make("?", int64_t(p_value.get_type()));
	}
}

} // namespace

int main(int argc, char **argv) {
	if (argc < 2) {
		std::fprintf(stderr, "usage: kill_drops_replay <cases.jsonl>\n");
		return 2;
	}
	std::ifstream in(argv[1]);
	std::string line;
	std::map<std::string, int64_t> calls, same;
	int64_t total = 0, identical = 0, shown = 0;
	while (std::getline(in, line)) {
		if (line.empty()) continue;
		const Array c = JSON::parse_string(String::utf8(line.c_str()));
		const std::string fn = String(c[0]).utf8().get_data();
		Ref<RandomNumberGenerator> rng;
		rng.instantiate();
		rng->set_seed(uint64_t(String(c[1]).to_int()));
		const Array args = dec(c[2]);
		Variant result;
		if (fn == "roll_mission") result = KillDrops::roll_mission(args[0], rng, args[2], args[3]);
		else if (fn == "roll_gear_modifiers") result = KillDrops::roll_gear_modifiers(args[0], args[1], rng, args[3], args[4], args[5]);
		else if (fn == "shuffle_specs") {
			Array list = args[0];
			KillDrops::shuffle_specs(list, rng);
			result = list;
		} else if (fn == "roll_chest_keys") result = KillDrops::roll_chest_keys(args[0], args[1], rng, args[3]);
		const String ours = JSON::stringify(Array::make(enc(result), String::num_int64(int64_t(rng->get_state()))));
		const String theirs = JSON::stringify(Array::make(c[3], c[4]));
		++total;
		++calls[fn];
		if (ours == theirs) {
			++identical;
			++same[fn];
		} else if (shown++ < 3) {
			std::printf("DIFF %s seed %s\n  godot:      %s\n  standalone: %s\n", fn.c_str(), String(c[1]).utf8().get_data(),
					theirs.utf8().get_data(), ours.utf8().get_data());
		}
	}
	for (const auto &[fn, n] : calls) std::printf("%s: %lld/%lld identical\n", fn.c_str(), (long long)same[fn], (long long)n);
	std::printf("KILL_DROPS_REPLAY %s %lld/%lld\n", identical == total && total > 0 ? "PASS" : "FAIL", (long long)identical, (long long)total);
	return identical == total && total > 0 ? 0 : 1;
}
