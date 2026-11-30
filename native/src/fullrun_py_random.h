#pragma once

// CPython's `random.Random`, bit for bit, for the full-run port
// (research/docs/FULL_RUN_NATIVE_PORT.md). The reference simulator seeds its
// generators with ints and with strings and draws with uniform, choice,
// random, randint, sample, choices, randrange, shuffle, triangular and
// expovariate; each mirrors Lib/random.py (3.12, unchanged through 3.14) and
// Modules/_randommodule.c. Checked against Python's own output by
// tools/py_random_verify.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_float64_array.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace fullrun {

std::array<uint8_t, 32> sha256(const uint8_t *data, size_t size);
std::array<uint8_t, 64> sha512(const uint8_t *data, size_t size);

class PyRandom {
public:
	PyRandom() { seed_int(0); }
	explicit PyRandom(int64_t seed) { seed_int(seed); }

	// random.seed(int): abs(n) as little-endian 32-bit words (at least one).
	void seed_int(int64_t n);
	// random.seed(int) for an int given as its little-endian 32-bit words.
	void seed_words(const std::vector<uint32_t> &key);
	// random.seed(str) / seed(bytes), version 2: the bytes and their SHA-512,
	// read as one big-endian int.
	void seed_bytes(const std::string &bytes);

	uint32_t genrand_uint32();
	double random();
	// getrandbits(k) for k <= 64.
	uint64_t getrandbits(int k);
	// _randbelow(n), n > 0.
	uint64_t randbelow(uint64_t n);
	int64_t randrange(int64_t start, int64_t stop, int64_t step = 1);
	int64_t randrange(int64_t stop) { return (int64_t)randbelow((uint64_t)stop); }
	int64_t randint(int64_t a, int64_t b) { return randrange(a, b + 1); }
	double uniform(double a, double b) { return a + (b - a) * random(); }
	double triangular(double low, double high);
	double triangular(double low, double high, double mode);
	double expovariate(double lambd);
	// choice(seq): the index chosen in a sequence of `n`.
	int64_t choice_index(int64_t n) { return (int64_t)randbelow((uint64_t)n); }
	// shuffle(x) over indices 0..n-1, in place.
	void shuffle_indices(std::vector<int64_t> &x);
	template <typename T>
	void shuffle(std::vector<T> &x) {
		for (size_t i = x.size(); i-- > 1;) {
			size_t j = (size_t)randbelow((uint64_t)i + 1);
			std::swap(x[i], x[j]);
		}
	}
	// sample(range(n), k): the indices drawn, in order.
	std::vector<int64_t> sample_indices(int64_t n, int64_t k);
	// choices(range(n), k=k) with no weights.
	std::vector<int64_t> choices_indices(int64_t n, int64_t k);
	// choices(range(len(weights)), weights, k=k); `cum` true when they are
	// already cumulative (cum_weights=).
	std::vector<int64_t> choices_weighted(const std::vector<double> &weights, int64_t k, bool cum = false);

	// What the last call refused (Python raised ValueError there); the kernel
	// answers {ok: false} with it. Empty when nothing failed.
	std::string error;

private:
	static constexpr int N = 624;
	static constexpr int M = 397;
	uint32_t mt[N];
	int mti = N + 1;
	void init_genrand(uint32_t s);
};

} // namespace fullrun

// The checks' handle on PyRandom (tools/py_random_verify).
class PyRandomNative : public godot::RefCounted {
	GDCLASS(PyRandomNative, godot::RefCounted)

	fullrun::PyRandom rng;

protected:
	static void _bind_methods();

public:
	void seed_int(int64_t n) { rng.seed_int(n); }
	void seed_string(const godot::String &s);
	double random() { return rng.random(); }
	int64_t getrandbits(int64_t k) { return (int64_t)rng.getrandbits((int)k); }
	int64_t randrange(int64_t start, int64_t stop, int64_t step) { return rng.randrange(start, stop, step); }
	int64_t randint(int64_t a, int64_t b) { return rng.randint(a, b); }
	double uniform(double a, double b) { return rng.uniform(a, b); }
	double triangular(double low, double high, const godot::Variant &mode);
	double expovariate(double lambd) { return rng.expovariate(lambd); }
	int64_t choice(int64_t n) { return rng.choice_index(n); }
	godot::PackedInt64Array shuffle(int64_t n);
	godot::PackedInt64Array sample(int64_t n, int64_t k);
	godot::PackedInt64Array choices(int64_t n, int64_t k);
	godot::PackedInt64Array choices_weighted(const godot::PackedFloat64Array &weights, int64_t k);
	static godot::PackedByteArray sha256(const godot::PackedByteArray &data);
	// PBKDF2-HMAC-SHA256 (RFC 8018), 32 bytes: web multiplayer account
	// passwords (game/scripts/web_accounts.gd), hashed natively because the
	// web server relays every player's game on the thread that hashes.
	static godot::PackedByteArray pbkdf2_sha256(const godot::PackedByteArray &password, const godot::PackedByteArray &salt, int64_t iterations);
	static godot::PackedByteArray sha512(const godot::PackedByteArray &data);
};
