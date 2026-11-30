#pragma once

// Godot 4.7.1's random numbers, bit for bit (core/math/random_pcg.h,
// thirdparty/misc/pcg.cpp, core/math/random_number_generator.h): PCG32 (XSH
// RR) with Godot's seeding, its float/double construction from the raw bits,
// Box-Muller randfn, bounded ints and rand_weighted. RandomNumberGenerator
// works in real_t (float in the official builds); the global functions
// (UtilityFunctions::randf_range, randfn) in double, as Godot's Math does.
// MEASURED against Godot by tools/godot_rng_probe.gd (standalone rng_selftest).

#include "core.hpp"

#include <cmath>
#include <cstdint>

namespace bs::compat {

struct RandomPCG {
	static constexpr uint64_t DEFAULT_SEED = 12047754176567800795ULL;
	static constexpr uint64_t DEFAULT_INC = 1442695040888963407ULL; // PCG_DEFAULT_INC_64
	uint64_t state = 0, inc = 0;
	uint64_t current_seed = 0, current_inc = DEFAULT_INC;

	explicit RandomPCG(uint64_t p_seed = DEFAULT_SEED, uint64_t p_inc = DEFAULT_INC) :
			current_inc(p_inc) { seed(p_seed); }

	uint32_t rand() {
		const uint64_t old = state;
		state = old * 6364136223846793005ULL + (inc | 1);
		const uint32_t xorshifted = uint32_t(((old >> 18u) ^ old) >> 27u);
		const uint32_t rot = uint32_t(old >> 59u);
		return (xorshifted >> rot) | (xorshifted << ((-rot) & 31));
	}
	// pcg32_srandom_r
	void seed(uint64_t p_seed) {
		current_seed = p_seed;
		state = 0U;
		inc = (current_inc << 1u) | 1u;
		rand();
		state += p_seed;
		rand();
	}
	// pcg32_boundedrand_r
	uint32_t rand(uint32_t p_bound) {
		if (p_bound == 0) return 0;
		const uint32_t threshold = (-p_bound) % p_bound;
		for (;;) {
			const uint32_t r = rand();
			if (r >= threshold) return r % p_bound;
		}
	}
	double randd() {
		const uint32_t proto_exp_offset = rand();
		if (proto_exp_offset == 0) return 0;
		const uint64_t significand = (uint64_t(rand()) << 32) | rand() | 0x8000000000000001ULL;
		return std::ldexp(double(significand), -64 - __builtin_clz(proto_exp_offset));
	}
	float randf() {
		const uint32_t proto_exp_offset = rand();
		if (proto_exp_offset == 0) return 0;
		return std::ldexp(float(rand() | 0x80000001), -32 - __builtin_clz(proto_exp_offset));
	}
	double randfn(double p_mean, double p_deviation) {
		double temp = randd();
		if (temp < 0.00001) temp += 0.00001; // CMP_EPSILON
		return p_mean + p_deviation * (std::sqrt(-2.0 * std::log(temp)) * std::cos(6.28318530717958647692 * randd()));
	}
	float randfn(float p_mean, float p_deviation) {
		float temp = randf();
		if (temp < 0.00001) temp += float(0.00001);
		return float(p_mean + p_deviation * (std::sqrt(-2.0 * double(std::log(temp))) * std::cos(float(6.28318530717958647692) * randf())));
	}
	double random(double p_from, double p_to) { return randd() * (p_to - p_from) + p_from; }
	float random(float p_from, float p_to) { return randf() * (p_to - p_from) + p_from; }
	int32_t random(int32_t p_from, int32_t p_to) {
		if (p_from == p_to) return p_from;
		const int64_t lo = p_from < p_to ? p_from : p_to;
		const int64_t hi = p_from < p_to ? p_to : p_from;
		const uint32_t diff = uint32_t(hi - lo);
		if (diff == UINT32_MAX) return int32_t(int64_t(rand()) + lo);
		return int32_t(int64_t(rand(diff + 1)) + lo);
	}
	int64_t rand_weighted(const float *p_weights, int64_t p_size) {
		if (p_size <= 0) return -1;
		float sum = 0.0f;
		for (int64_t i = 0; i < p_size; ++i) sum += p_weights[i];
		float remaining = randf() * sum;
		for (int64_t i = 0; i < p_size; ++i) {
			remaining -= p_weights[i];
			if (remaining < 0) return i;
		}
		for (int64_t i = p_size - 1; i >= 0; --i)
			if (p_weights[i] > 0) return i;
		return -1;
	}
	// RandomPCG::randomize: time and ticks (not reproducible, as in Godot)
	void randomize();
};

// Godot's Math::default_rand (the global randi/randf/seed/randomize)
RandomPCG &global_rand();

} // namespace bs::compat
