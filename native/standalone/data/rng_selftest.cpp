// Prints the same lines as tools/godot_rng_probe.gd does under Godot 4.7.1:
//   build/<platform>/rng_selftest > a.txt
//   Godot --headless --path game -s ../native/standalone/tools/godot_rng_probe.gd > b.txt
// and the two must be identical (floats as the bytes of their double).
#include <bs_compat/engine.hpp>
#include <godot_cpp/classes/random_number_generator.hpp>

#include <cstdio>
#include <cstring>
#include <string>

using namespace godot;

namespace {

std::string hex(double p_value) {
	unsigned char bytes[8];
	std::memcpy(bytes, &p_value, 8);
	char out[17];
	for (int i = 0; i < 8; ++i) std::snprintf(out + 2 * i, 3, "%02x", bytes[i]);
	return out;
}

void row(const char *p_label, const std::string &p_values) { std::printf("%s:%s\n", p_label, p_values.c_str()); }

} // namespace

int main() {
	const int64_t seeds[] = { 0, 1, 42, 202611220, -6398989897141750821LL, INT64_MAX, -1 };
	const int64_t ranges[][2] = { { 0, 9 }, { -5, 5 }, { 10, 3 }, { 7, 7 }, { INT32_MIN, INT32_MAX }, { 0, 1000000 }, { -2147483648LL, 0 } };
	for (int64_t s : seeds) {
		std::printf("seed %lld\n", (long long)s);
		Ref<RandomNumberGenerator> rng;
		rng.instantiate();
		rng->set_seed(uint64_t(s));
		std::string v;
		for (int i = 0; i < 6; ++i) v += " " + std::to_string(rng->randi());
		row("randi", v);
		v.clear();
		for (int i = 0; i < 6; ++i) v += " " + hex(rng->randf());
		row("randf", v);
		for (const auto &r : ranges) {
			v.clear();
			for (int i = 0; i < 5; ++i) v += " " + std::to_string(rng->randi_range(int32_t(r[0]), int32_t(r[1])));
			row(("randi_range " + std::to_string(r[0]) + " " + std::to_string(r[1])).c_str(), v);
		}
		v.clear();
		for (int i = 0; i < 5; ++i) v += " " + hex(rng->randf_range(-3.5f, 12.25f));
		row("randf_range", v);
		v.clear();
		for (int i = 0; i < 4; ++i) v += " " + hex(rng->randfn(0.0f, 1.0f)) + " " + hex(rng->randfn(10.0f, 2.5f));
		row("randfn", v);
		PackedFloat32Array weights;
		weights.push_back(1.0f);
		weights.push_back(2.5f);
		weights.push_back(0.0f);
		weights.push_back(3.0f);
		v.clear();
		for (int i = 0; i < 8; ++i) v += " " + std::to_string(rng->rand_weighted(weights));
		row("rand_weighted", v);
		v.clear();
		for (int i = 0; i < 500; ++i) v += " " + hex(rng->randfn(1.5f, 3.0f)) + " " + hex(rng->randf_range(-1000.0f, 0.25f));
		row("bulk", v);
		std::printf("state %lld\n", (long long)int64_t(rng->get_state()));
		rng->set_state(uint64_t(s) * 3 + 12345);
		v.clear();
		for (int i = 0; i < 3; ++i) v += " " + std::to_string(rng->randi());
		row("after set_state", v);
		std::printf("seed now %lld state %lld\n", (long long)int64_t(rng->get_seed()), (long long)int64_t(rng->get_state()));
		UtilityFunctions::seed(s);
		v.clear();
		for (int i = 0; i < 3; ++i) v += " " + std::to_string(UtilityFunctions::randi());
		for (int i = 0; i < 3; ++i) v += " " + hex(UtilityFunctions::randf());
		for (int i = 0; i < 3; ++i) v += " " + std::to_string(UtilityFunctions::randi_range(1, 6));
		for (int i = 0; i < 3; ++i) v += " " + hex(UtilityFunctions::randf_range(0.5, 2.0));
		for (int i = 0; i < 3; ++i) v += " " + hex(UtilityFunctions::randfn(1.0, 0.5));
		row("global", v);
		v.clear();
		for (int i = 0; i < 200; ++i) v += " " + hex(UtilityFunctions::randf());
		for (int i = 0; i < 300; ++i) v += " " + hex(UtilityFunctions::randfn(-2.0, 7.5)) + " " + std::to_string(UtilityFunctions::randi_range(-30, 1 << 30));
		row("global randf", v);
	}
	return 0;
}
