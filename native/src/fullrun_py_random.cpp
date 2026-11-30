#include "fullrun_py_random.h"

#include <godot_cpp/core/class_db.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace godot;

namespace fullrun {

// --- SHA-2 (FIPS 180-4) ------------------------------------------------------------

namespace {

inline uint32_t ror32(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
inline uint64_t ror64(uint64_t x, int n) { return (x >> n) | (x << (64 - n)); }

const uint32_t K256[64] = {
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
	0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
	0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
	0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
	0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
	0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

const uint64_t K512[80] = {
	0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL,
	0x3956c25bf348b538ULL, 0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL,
	0xd807aa98a3030242ULL, 0x12835b0145706fbeULL, 0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL,
	0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL, 0xc19bf174cf692694ULL,
	0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL,
	0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL,
	0x983e5152ee66dfabULL, 0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL,
	0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL, 0x06ca6351e003826fULL, 0x142929670a0e6e70ULL,
	0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL, 0x53380d139d95b3dfULL,
	0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,
	0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL,
	0xd192e819d6ef5218ULL, 0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL,
	0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL, 0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL,
	0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL, 0x682e6ff3d6b2b8a3ULL,
	0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,
	0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL,
	0xca273eceea26619cULL, 0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL,
	0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL, 0x113f9804bef90daeULL, 0x1b710b35131c471bULL,
	0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL, 0x431d67c49c100d4cULL,
	0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL,
};

} // namespace

std::array<uint8_t, 32> sha256(const uint8_t *data, size_t size) {
	uint32_t h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
	std::vector<uint8_t> msg(data, data + size);
	uint64_t bits = (uint64_t)size * 8;
	msg.push_back(0x80);
	while (msg.size() % 64 != 56) {
		msg.push_back(0);
	}
	for (int i = 7; i >= 0; i--) {
		msg.push_back((uint8_t)(bits >> (i * 8)));
	}
	for (size_t off = 0; off < msg.size(); off += 64) {
		uint32_t w[64];
		for (int i = 0; i < 16; i++) {
			w[i] = (uint32_t)msg[off + i * 4] << 24 | (uint32_t)msg[off + i * 4 + 1] << 16
					| (uint32_t)msg[off + i * 4 + 2] << 8 | (uint32_t)msg[off + i * 4 + 3];
		}
		for (int i = 16; i < 64; i++) {
			uint32_t s0 = ror32(w[i - 15], 7) ^ ror32(w[i - 15], 18) ^ (w[i - 15] >> 3);
			uint32_t s1 = ror32(w[i - 2], 17) ^ ror32(w[i - 2], 19) ^ (w[i - 2] >> 10);
			w[i] = w[i - 16] + s0 + w[i - 7] + s1;
		}
		uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
		for (int i = 0; i < 64; i++) {
			uint32_t t1 = hh + (ror32(e, 6) ^ ror32(e, 11) ^ ror32(e, 25)) + ((e & f) ^ (~e & g)) + K256[i] + w[i];
			uint32_t t2 = (ror32(a, 2) ^ ror32(a, 13) ^ ror32(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
			hh = g;
			g = f;
			f = e;
			e = d + t1;
			d = c;
			c = b;
			b = a;
			a = t1 + t2;
		}
		h[0] += a;
		h[1] += b;
		h[2] += c;
		h[3] += d;
		h[4] += e;
		h[5] += f;
		h[6] += g;
		h[7] += hh;
	}
	std::array<uint8_t, 32> out;
	for (int i = 0; i < 8; i++) {
		for (int j = 0; j < 4; j++) {
			out[i * 4 + j] = (uint8_t)(h[i] >> (24 - j * 8));
		}
	}
	return out;
}

std::array<uint8_t, 64> sha512(const uint8_t *data, size_t size) {
	uint64_t h[8] = { 0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL, 0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,
		0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL, 0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL };
	std::vector<uint8_t> msg(data, data + size);
	uint64_t bits = (uint64_t)size * 8;
	msg.push_back(0x80);
	while (msg.size() % 128 != 112) {
		msg.push_back(0);
	}
	for (int i = 0; i < 8; i++) {
		msg.push_back(0); // the high 64 bits of the 128-bit length
	}
	for (int i = 7; i >= 0; i--) {
		msg.push_back((uint8_t)(bits >> (i * 8)));
	}
	for (size_t off = 0; off < msg.size(); off += 128) {
		uint64_t w[80];
		for (int i = 0; i < 16; i++) {
			uint64_t v = 0;
			for (int j = 0; j < 8; j++) {
				v = v << 8 | msg[off + i * 8 + j];
			}
			w[i] = v;
		}
		for (int i = 16; i < 80; i++) {
			uint64_t s0 = ror64(w[i - 15], 1) ^ ror64(w[i - 15], 8) ^ (w[i - 15] >> 7);
			uint64_t s1 = ror64(w[i - 2], 19) ^ ror64(w[i - 2], 61) ^ (w[i - 2] >> 6);
			w[i] = w[i - 16] + s0 + w[i - 7] + s1;
		}
		uint64_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
		for (int i = 0; i < 80; i++) {
			uint64_t t1 = hh + (ror64(e, 14) ^ ror64(e, 18) ^ ror64(e, 41)) + ((e & f) ^ (~e & g)) + K512[i] + w[i];
			uint64_t t2 = (ror64(a, 28) ^ ror64(a, 34) ^ ror64(a, 39)) + ((a & b) ^ (a & c) ^ (b & c));
			hh = g;
			g = f;
			f = e;
			e = d + t1;
			d = c;
			c = b;
			b = a;
			a = t1 + t2;
		}
		h[0] += a;
		h[1] += b;
		h[2] += c;
		h[3] += d;
		h[4] += e;
		h[5] += f;
		h[6] += g;
		h[7] += hh;
	}
	std::array<uint8_t, 64> out;
	for (int i = 0; i < 8; i++) {
		for (int j = 0; j < 8; j++) {
			out[i * 8 + j] = (uint8_t)(h[i] >> (56 - j * 8));
		}
	}
	return out;
}

// --- MT19937, as Modules/_randommodule.c -------------------------------------------

void PyRandom::init_genrand(uint32_t s) {
	mt[0] = s;
	for (mti = 1; mti < N; mti++) {
		mt[mti] = (1812433253U * (mt[mti - 1] ^ (mt[mti - 1] >> 30)) + (uint32_t)mti);
	}
}

// init_by_array
void PyRandom::seed_words(const std::vector<uint32_t> &key_in) {
	std::vector<uint32_t> key = key_in.empty() ? std::vector<uint32_t>{ 0 } : key_in;
	size_t key_length = key.size();
	init_genrand(19650218U);
	size_t i = 1, j = 0;
	size_t k = (N > key_length ? N : key_length);
	for (; k; k--) {
		mt[i] = (mt[i] ^ ((mt[i - 1] ^ (mt[i - 1] >> 30)) * 1664525U)) + key[j] + (uint32_t)j;
		i++;
		j++;
		if (i >= N) {
			mt[0] = mt[N - 1];
			i = 1;
		}
		if (j >= key_length) {
			j = 0;
		}
	}
	for (k = N - 1; k; k--) {
		mt[i] = (mt[i] ^ ((mt[i - 1] ^ (mt[i - 1] >> 30)) * 1566083941U)) - (uint32_t)i;
		i++;
		if (i >= N) {
			mt[0] = mt[N - 1];
			i = 1;
		}
	}
	mt[0] = 0x80000000U;
	mti = N;
}

void PyRandom::seed_int(int64_t n) {
	uint64_t a = n < 0 ? (uint64_t)0 - (uint64_t)n : (uint64_t)n;
	std::vector<uint32_t> key;
	while (a) {
		key.push_back((uint32_t)a);
		a >>= 32;
	}
	seed_words(key);
}

void PyRandom::seed_bytes(const std::string &bytes) {
	std::vector<uint8_t> all(bytes.begin(), bytes.end());
	auto digest = sha512(all.data(), all.size());
	all.insert(all.end(), digest.begin(), digest.end());
	// int.from_bytes(all, 'big'): its little-endian 32-bit words, without the
	// leading zero words (_PyLong_NumBits).
	std::vector<uint32_t> key;
	for (size_t end = all.size(); end > 0;) {
		size_t start = end >= 4 ? end - 4 : 0;
		uint32_t word = 0;
		for (size_t p = start; p < end; p++) {
			word = word << 8 | all[p];
		}
		key.push_back(word);
		end = start;
	}
	while (!key.empty() && key.back() == 0) {
		key.pop_back();
	}
	seed_words(key);
}

uint32_t PyRandom::genrand_uint32() {
	static const uint32_t mag01[2] = { 0x0U, 0x9908b0dfU };
	uint32_t y;
	if (mti >= N) {
		int kk;
		for (kk = 0; kk < N - M; kk++) {
			y = (mt[kk] & 0x80000000U) | (mt[kk + 1] & 0x7fffffffU);
			mt[kk] = mt[kk + M] ^ (y >> 1) ^ mag01[y & 0x1U];
		}
		for (; kk < N - 1; kk++) {
			y = (mt[kk] & 0x80000000U) | (mt[kk + 1] & 0x7fffffffU);
			mt[kk] = mt[kk + (M - N)] ^ (y >> 1) ^ mag01[y & 0x1U];
		}
		y = (mt[N - 1] & 0x80000000U) | (mt[0] & 0x7fffffffU);
		mt[N - 1] = mt[M - 1] ^ (y >> 1) ^ mag01[y & 0x1U];
		mti = 0;
	}
	y = mt[mti++];
	y ^= (y >> 11);
	y ^= (y << 7) & 0x9d2c5680U;
	y ^= (y << 15) & 0xefc60000U;
	y ^= (y >> 18);
	return y;
}

double PyRandom::random() {
	uint32_t a = genrand_uint32() >> 5, b = genrand_uint32() >> 6;
	return (a * 67108864.0 + b) * (1.0 / 9007199254740992.0);
}

uint64_t PyRandom::getrandbits(int k) {
	if (k <= 0) {
		return 0;
	}
	if (k <= 32) {
		return genrand_uint32() >> (32 - k);
	}
	// little-endian words, the last one cut to what is left
	uint64_t out = 0;
	int shift = 0;
	while (k > 0) {
		uint32_t r = genrand_uint32();
		if (k < 32) {
			r >>= (32 - k);
		}
		out |= (uint64_t)r << shift;
		shift += 32;
		k -= 32;
	}
	return out;
}

uint64_t PyRandom::randbelow(uint64_t n) {
	if (n == 0) {
		error = "randbelow(0)";
		return {};
	}
	int k = 0;
	for (uint64_t v = n; v; v >>= 1) {
		k++;
	}
	uint64_t r = getrandbits(k);
	while (r >= n) {
		r = getrandbits(k);
	}
	return r;
}

int64_t PyRandom::randrange(int64_t start, int64_t stop, int64_t step) {
	int64_t width = stop - start;
	if (step == 1) {
		if (width <= 0) {
			error = "empty range for randrange()";
		return {};
		}
		return start + (int64_t)randbelow((uint64_t)width);
	}
	int64_t n;
	if (step > 0) {
		n = width + step - 1;
		n = n / step - ((n % step != 0) && ((n < 0) != (step < 0)) ? 1 : 0); // floor division
	} else if (step < 0) {
		n = width + step + 1;
		n = n / step - ((n % step != 0) && ((n < 0) != (step < 0)) ? 1 : 0);
	} else {
		error = "zero step for randrange()";
		return {};
	}
	if (n <= 0) {
		error = "empty range for randrange()";
		return {};
	}
	return start + step * (int64_t)randbelow((uint64_t)n);
}

double PyRandom::triangular(double low, double high) {
	double u = random();
	double c = 0.5;
	if (u > c) {
		u = 1.0 - u;
		c = 1.0 - c;
		std::swap(low, high);
	}
	return low + (high - low) * std::sqrt(u * c);
}

double PyRandom::triangular(double low, double high, double mode) {
	double u = random();
	if (high - low == 0.0) {
		return low; // ZeroDivisionError
	}
	double c = (mode - low) / (high - low);
	if (u > c) {
		u = 1.0 - u;
		c = 1.0 - c;
		std::swap(low, high);
	}
	return low + (high - low) * std::sqrt(u * c);
}

double PyRandom::expovariate(double lambd) {
	return -std::log(1.0 - random()) / lambd;
}

void PyRandom::shuffle_indices(std::vector<int64_t> &x) {
	shuffle(x);
}

std::vector<int64_t> PyRandom::sample_indices(int64_t n, int64_t k) {
	if (k < 0 || k > n) {
		error = "Sample larger than population or is negative";
		return {};
	}
	std::vector<int64_t> result((size_t)k);
	int64_t setsize = 21;
	if (k > 5) {
		setsize += (int64_t)std::pow(4.0, std::ceil(std::log((double)(k * 3)) / std::log(4.0)));
	}
	if (n <= setsize) {
		std::vector<int64_t> pool((size_t)n);
		for (int64_t i = 0; i < n; i++) {
			pool[(size_t)i] = i;
		}
		for (int64_t i = 0; i < k; i++) {
			int64_t j = (int64_t)randbelow((uint64_t)(n - i));
			result[(size_t)i] = pool[(size_t)j];
			pool[(size_t)j] = pool[(size_t)(n - i - 1)];
		}
	} else {
		std::vector<int64_t> selected;
		for (int64_t i = 0; i < k; i++) {
			int64_t j = (int64_t)randbelow((uint64_t)n);
			while (std::find(selected.begin(), selected.end(), j) != selected.end()) {
				j = (int64_t)randbelow((uint64_t)n);
			}
			selected.push_back(j);
			result[(size_t)i] = j;
		}
	}
	return result;
}

std::vector<int64_t> PyRandom::choices_indices(int64_t n, int64_t k) {
	std::vector<int64_t> out;
	double nf = (double)n;
	for (int64_t i = 0; i < k; i++) {
		out.push_back((int64_t)std::floor(random() * nf));
	}
	return out;
}

std::vector<int64_t> PyRandom::choices_weighted(const std::vector<double> &weights, int64_t k, bool cum) {
	std::vector<double> cw;
	if (cum) {
		cw = weights;
	} else {
		double total = 0;
		for (double w : weights) {
			total += w;
			cw.push_back(total);
		}
	}
	if (cw.empty()) {
		error = "choices on an empty population";
		return {};
	}
	double total = cw.back() + 0.0;
	if (!(total > 0.0) || !std::isfinite(total)) {
		error = "Total of weights must be greater than zero and finite";
		return {};
	}
	std::vector<int64_t> out;
	size_t hi = cw.size() - 1;
	for (int64_t i = 0; i < k; i++) {
		double x = random() * total;
		// bisect_right(cw, x, 0, hi)
		size_t lo = 0, h = hi;
		while (lo < h) {
			size_t mid = (lo + h) / 2;
			if (x < cw[mid]) {
				h = mid;
			} else {
				lo = mid + 1;
			}
		}
		out.push_back((int64_t)lo);
	}
	return out;
}

} // namespace fullrun

// --- the checks' handle ------------------------------------------------------------

void PyRandomNative::_bind_methods() {
	ClassDB::bind_method(D_METHOD("seed_int", "n"), &PyRandomNative::seed_int);
	ClassDB::bind_method(D_METHOD("seed_string", "s"), &PyRandomNative::seed_string);
	ClassDB::bind_method(D_METHOD("random"), &PyRandomNative::random);
	ClassDB::bind_method(D_METHOD("getrandbits", "k"), &PyRandomNative::getrandbits);
	ClassDB::bind_method(D_METHOD("randrange", "start", "stop", "step"), &PyRandomNative::randrange);
	ClassDB::bind_method(D_METHOD("randint", "a", "b"), &PyRandomNative::randint);
	ClassDB::bind_method(D_METHOD("uniform", "a", "b"), &PyRandomNative::uniform);
	ClassDB::bind_method(D_METHOD("triangular", "low", "high", "mode"), &PyRandomNative::triangular);
	ClassDB::bind_method(D_METHOD("expovariate", "lambd"), &PyRandomNative::expovariate);
	ClassDB::bind_method(D_METHOD("choice", "n"), &PyRandomNative::choice);
	ClassDB::bind_method(D_METHOD("shuffle", "n"), &PyRandomNative::shuffle);
	ClassDB::bind_method(D_METHOD("sample", "n", "k"), &PyRandomNative::sample);
	ClassDB::bind_method(D_METHOD("choices", "n", "k"), &PyRandomNative::choices);
	ClassDB::bind_method(D_METHOD("choices_weighted", "weights", "k"), &PyRandomNative::choices_weighted);
	ClassDB::bind_static_method("PyRandomNative", D_METHOD("sha256", "data"), &PyRandomNative::sha256);
	ClassDB::bind_static_method("PyRandomNative", D_METHOD("pbkdf2_sha256", "password", "salt", "iterations"), &PyRandomNative::pbkdf2_sha256);
	ClassDB::bind_static_method("PyRandomNative", D_METHOD("sha512", "data"), &PyRandomNative::sha512);
}

void PyRandomNative::seed_string(const String &s) {
	CharString utf8 = s.utf8();
	rng.seed_bytes(std::string(utf8.get_data(), (size_t)utf8.length()));
}

double PyRandomNative::triangular(double low, double high, const Variant &mode) {
	if (mode.get_type() == Variant::NIL) {
		return rng.triangular(low, high);
	}
	return rng.triangular(low, high, (double)mode);
}

namespace {
PackedInt64Array pack(const std::vector<int64_t> &v) {
	PackedInt64Array out;
	out.resize((int64_t)v.size());
	for (size_t i = 0; i < v.size(); i++) {
		out[(int64_t)i] = v[i];
	}
	return out;
}
} // namespace

PackedInt64Array PyRandomNative::shuffle(int64_t n) {
	std::vector<int64_t> x((size_t)n);
	for (int64_t i = 0; i < n; i++) {
		x[(size_t)i] = i;
	}
	rng.shuffle_indices(x);
	return pack(x);
}

PackedInt64Array PyRandomNative::sample(int64_t n, int64_t k) {
	return pack(rng.sample_indices(n, k));
}

PackedInt64Array PyRandomNative::choices(int64_t n, int64_t k) {
	return pack(rng.choices_indices(n, k));
}

PackedInt64Array PyRandomNative::choices_weighted(const PackedFloat64Array &weights, int64_t k) {
	std::vector<double> w;
	for (int64_t i = 0; i < weights.size(); i++) {
		w.push_back(weights[i]);
	}
	return pack(rng.choices_weighted(w, k));
}

PackedByteArray PyRandomNative::sha256(const PackedByteArray &data) {
	auto d = fullrun::sha256(data.ptr(), (size_t)data.size());
	PackedByteArray out;
	out.resize(32);
	memcpy(out.ptrw(), d.data(), 32);
	return out;
}

// HMAC-SHA256 with a key already padded to the 64-byte block and XORed
// (ipad/opad), over `message`.
static std::array<uint8_t, 32> hmac_padded(const std::array<uint8_t, 64> &ipad, const std::array<uint8_t, 64> &opad,
		const uint8_t *message, size_t size) {
	std::vector<uint8_t> inner(ipad.begin(), ipad.end());
	inner.insert(inner.end(), message, message + size);
	auto inner_hash = fullrun::sha256(inner.data(), inner.size());
	std::vector<uint8_t> outer(opad.begin(), opad.end());
	outer.insert(outer.end(), inner_hash.begin(), inner_hash.end());
	return fullrun::sha256(outer.data(), outer.size());
}

PackedByteArray PyRandomNative::pbkdf2_sha256(const PackedByteArray &password, const PackedByteArray &salt, int64_t iterations) {
	std::array<uint8_t, 64> key{};
	if (password.size() > 64) {
		auto hashed = fullrun::sha256(password.ptr(), (size_t)password.size());
		memcpy(key.data(), hashed.data(), 32);
	} else if (password.size() > 0) {
		memcpy(key.data(), password.ptr(), (size_t)password.size());
	}
	std::array<uint8_t, 64> ipad, opad;
	for (int i = 0; i < 64; i++) {
		ipad[i] = key[i] ^ 0x36;
		opad[i] = key[i] ^ 0x5c;
	}
	// one block: dkLen 32 = the hash length
	std::vector<uint8_t> first(salt.ptr(), salt.ptr() + salt.size());
	first.push_back(0); first.push_back(0); first.push_back(0); first.push_back(1);
	auto u = hmac_padded(ipad, opad, first.data(), first.size());
	auto t = u;
	for (int64_t i = 1; i < iterations; i++) {
		u = hmac_padded(ipad, opad, u.data(), u.size());
		for (int j = 0; j < 32; j++) t[j] ^= u[j];
	}
	PackedByteArray out;
	out.resize(32);
	memcpy(out.ptrw(), t.data(), 32);
	return out;
}

PackedByteArray PyRandomNative::sha512(const PackedByteArray &data) {
	auto d = fullrun::sha512(data.ptr(), (size_t)data.size());
	PackedByteArray out;
	out.resize(64);
	memcpy(out.ptrw(), d.data(), 64);
	return out;
}
