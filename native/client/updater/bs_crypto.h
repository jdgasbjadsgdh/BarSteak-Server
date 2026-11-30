// BarSteak client updater: SHA-256, SHA-512 and Ed25519 signature
// verification (research/docs/CLIENT_UPDATES.md). Header-only, no
// dependencies, so the Mac helper and the Windows launcher share it.
//
// Ed25519 follows TweetNaCl (Bernstein et al., public domain): 16 x 16-bit
// limbs for GF(2^255-19), extended twisted-Edwards coordinates, and its
// crypto_sign_open check  encode(S*B - h*A) == R  with h = SHA-512(R|A|M)
// mod L. Additions over TweetNaCl: S must be below L (RFC 8032 5.1.7), the
// curve constants are derived at start-up instead of typed in, and there is
// no signing code at all (signing happens on the build Mac with OpenSSL).
// Tested against OpenSSL 3 signatures: research/tools/client_update/test_crypto.sh.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>

namespace bs_crypto {

// ---- SHA-256 ---------------------------------------------------------------
class Sha256 {
public:
	Sha256() { reset(); }
	void reset() {
		static const uint32_t init[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
		memcpy(h_, init, sizeof h_);
		length_ = 0; used_ = 0;
	}
	void update(const void *data, size_t size) {
		const uint8_t *p = static_cast<const uint8_t *>(data);
		length_ += size;
		if (used_) {
			size_t take = 64 - used_ < size ? 64 - used_ : size;
			memcpy(block_ + used_, p, take); used_ += take; p += take; size -= take;
			if (used_ < 64) return;
			compress(block_); used_ = 0;
		}
		while (size >= 64) { compress(p); p += 64; size -= 64; }
		if (size) { memcpy(block_, p, size); used_ = size; }
	}
	void finish(uint8_t out[32]) {
		uint64_t bits = length_ * 8;
		uint8_t pad = 0x80;
		update(&pad, 1);
		uint8_t zero = 0;
		while (used_ != 56) update(&zero, 1);
		uint8_t len[8];
		for (int i = 0; i < 8; ++i) len[i] = uint8_t(bits >> (56 - 8 * i));
		update(len, 8);
		for (int i = 0; i < 8; ++i) for (int j = 0; j < 4; ++j) out[4 * i + j] = uint8_t(h_[i] >> (24 - 8 * j));
	}
private:
	static uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
	void compress(const uint8_t *b) {
		static const uint32_t k[64] = {
			0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
			0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
			0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
			0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
			0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
			0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
			0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
			0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
		uint32_t w[64];
		for (int i = 0; i < 16; ++i) w[i] = uint32_t(b[4 * i]) << 24 | uint32_t(b[4 * i + 1]) << 16 | uint32_t(b[4 * i + 2]) << 8 | b[4 * i + 3];
		for (int i = 16; i < 64; ++i) {
			uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
			uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
			w[i] = w[i - 16] + s0 + w[i - 7] + s1;
		}
		uint32_t a = h_[0], bb = h_[1], c = h_[2], d = h_[3], e = h_[4], f = h_[5], g = h_[6], h = h_[7];
		for (int i = 0; i < 64; ++i) {
			uint32_t t1 = h + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
			uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & bb) ^ (a & c) ^ (bb & c));
			h = g; g = f; f = e; e = d + t1; d = c; c = bb; bb = a; a = t1 + t2;
		}
		h_[0] += a; h_[1] += bb; h_[2] += c; h_[3] += d; h_[4] += e; h_[5] += f; h_[6] += g; h_[7] += h;
	}
	uint32_t h_[8];
	uint8_t block_[64];
	uint64_t length_;
	size_t used_;
};

// ---- SHA-512 ---------------------------------------------------------------
class Sha512 {
public:
	Sha512() { reset(); }
	void reset() {
		static const uint64_t init[8] = {0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL, 0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,
			0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL, 0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL};
		memcpy(h_, init, sizeof h_);
		length_ = 0; used_ = 0;
	}
	void update(const void *data, size_t size) {
		const uint8_t *p = static_cast<const uint8_t *>(data);
		length_ += size;
		if (used_) {
			size_t take = 128 - used_ < size ? 128 - used_ : size;
			memcpy(block_ + used_, p, take); used_ += take; p += take; size -= take;
			if (used_ < 128) return;
			compress(block_); used_ = 0;
		}
		while (size >= 128) { compress(p); p += 128; size -= 128; }
		if (size) { memcpy(block_, p, size); used_ = size; }
	}
	void finish(uint8_t out[64]) {
		uint64_t bits = length_ * 8; // messages here are far below 2^61 bytes
		uint8_t pad = 0x80;
		update(&pad, 1);
		uint8_t zero = 0;
		while (used_ != 112) update(&zero, 1);
		uint8_t len[16] = {};
		for (int i = 0; i < 8; ++i) len[8 + i] = uint8_t(bits >> (56 - 8 * i));
		update(len, 16);
		for (int i = 0; i < 8; ++i) for (int j = 0; j < 8; ++j) out[8 * i + j] = uint8_t(h_[i] >> (56 - 8 * j));
	}
private:
	static uint64_t rotr(uint64_t x, int n) { return (x >> n) | (x << (64 - n)); }
	void compress(const uint8_t *b) {
		static const uint64_t k[80] = {
			0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL, 0x3956c25bf348b538ULL,
			0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL, 0xd807aa98a3030242ULL, 0x12835b0145706fbeULL,
			0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL, 0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL,
			0xc19bf174cf692694ULL, 0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL,
			0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL, 0x983e5152ee66dfabULL,
			0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL, 0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL,
			0x06ca6351e003826fULL, 0x142929670a0e6e70ULL, 0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL,
			0x53380d139d95b3dfULL, 0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,
			0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL, 0xd192e819d6ef5218ULL,
			0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL, 0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL,
			0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL, 0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL,
			0x682e6ff3d6b2b8a3ULL, 0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,
			0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL, 0xca273eceea26619cULL,
			0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL, 0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL,
			0x113f9804bef90daeULL, 0x1b710b35131c471bULL, 0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL,
			0x431d67c49c100d4cULL, 0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL};
		uint64_t w[80];
		for (int i = 0; i < 16; ++i) { w[i] = 0; for (int j = 0; j < 8; ++j) w[i] = (w[i] << 8) | b[8 * i + j]; }
		for (int i = 16; i < 80; ++i) {
			uint64_t s0 = rotr(w[i - 15], 1) ^ rotr(w[i - 15], 8) ^ (w[i - 15] >> 7);
			uint64_t s1 = rotr(w[i - 2], 19) ^ rotr(w[i - 2], 61) ^ (w[i - 2] >> 6);
			w[i] = w[i - 16] + s0 + w[i - 7] + s1;
		}
		uint64_t a = h_[0], bb = h_[1], c = h_[2], d = h_[3], e = h_[4], f = h_[5], g = h_[6], h = h_[7];
		for (int i = 0; i < 80; ++i) {
			uint64_t t1 = h + (rotr(e, 14) ^ rotr(e, 18) ^ rotr(e, 41)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
			uint64_t t2 = (rotr(a, 28) ^ rotr(a, 34) ^ rotr(a, 39)) + ((a & bb) ^ (a & c) ^ (bb & c));
			h = g; g = f; f = e; e = d + t1; d = c; c = bb; bb = a; a = t1 + t2;
		}
		h_[0] += a; h_[1] += bb; h_[2] += c; h_[3] += d; h_[4] += e; h_[5] += f; h_[6] += g; h_[7] += h;
	}
	uint64_t h_[8];
	uint8_t block_[128];
	uint64_t length_;
	size_t used_;
};

inline std::string hex(const uint8_t *data, size_t size) {
	static const char digits[] = "0123456789abcdef";
	std::string out(size * 2, '0');
	for (size_t i = 0; i < size; ++i) { out[2 * i] = digits[data[i] >> 4]; out[2 * i + 1] = digits[data[i] & 15]; }
	return out;
}
// Lower- or upper-case hex of exactly 2*size digits.
inline bool unhex(const std::string &text, uint8_t *out, size_t size) {
	if (text.size() != size * 2) return false;
	for (size_t i = 0; i < size * 2; ++i) {
		char c = text[i];
		int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
		if (v < 0) return false;
		if (i % 2 == 0) out[i / 2] = uint8_t(v << 4); else out[i / 2] |= uint8_t(v);
	}
	return true;
}

// ---- Ed25519 verification ----------------------------------------------------
namespace ed25519_detail {
typedef int64_t gf[16];

inline void set(gf r, const gf a) { for (int i = 0; i < 16; ++i) r[i] = a[i]; }
inline void zero(gf r) { for (int i = 0; i < 16; ++i) r[i] = 0; }
inline void small(gf r, int64_t v) { zero(r); r[0] = v; }
// Carry: limbs back to 16 bits (the top limb's overflow folds in as 38 = 2*19).
inline void carry(gf o) {
	for (int i = 0; i < 16; ++i) {
		o[i] += int64_t(1) << 16;
		int64_t c = o[i] >> 16; // arithmetic shift (all supported compilers; defined in C++20)
		o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
		o[i] -= c * 65536;
	}
}
// Constant-time swap of p and q when b is 1.
inline void sel(gf p, gf q, int b) {
	int64_t c = ~(int64_t(b) - 1);
	for (int i = 0; i < 16; ++i) { int64_t t = c & (p[i] ^ q[i]); p[i] ^= t; q[i] ^= t; }
}
inline void pack(uint8_t o[32], const gf n) {
	gf m, t;
	set(t, n);
	carry(t); carry(t); carry(t);
	for (int j = 0; j < 2; ++j) {
		m[0] = t[0] - 0xffed;
		for (int i = 1; i < 15; ++i) { m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1); m[i - 1] &= 0xffff; }
		m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
		int b = int((m[15] >> 16) & 1);
		m[14] &= 0xffff;
		sel(t, m, 1 - b);
	}
	for (int i = 0; i < 16; ++i) { o[2 * i] = uint8_t(t[i] & 0xff); o[2 * i + 1] = uint8_t(t[i] >> 8); }
}
inline bool equal32(const uint8_t *a, const uint8_t *b) { unsigned d = 0; for (int i = 0; i < 32; ++i) d |= a[i] ^ b[i]; return d == 0; }
inline bool neq(const gf a, const gf b) { uint8_t c[32], d[32]; pack(c, a); pack(d, b); return !equal32(c, d); }
inline int parity(const gf a) { uint8_t d[32]; pack(d, a); return d[0] & 1; }
inline void unpack(gf o, const uint8_t *n) { for (int i = 0; i < 16; ++i) o[i] = n[2 * i] + (int64_t(n[2 * i + 1]) << 8); o[15] &= 0x7fff; }
inline void add(gf o, const gf a, const gf b) { for (int i = 0; i < 16; ++i) o[i] = a[i] + b[i]; }
inline void sub(gf o, const gf a, const gf b) { for (int i = 0; i < 16; ++i) o[i] = a[i] - b[i]; }
inline void mul(gf o, const gf a, const gf b) {
	int64_t t[31] = {};
	for (int i = 0; i < 16; ++i) for (int j = 0; j < 16; ++j) t[i + j] += a[i] * b[j];
	for (int i = 0; i < 15; ++i) t[i] += 38 * t[i + 16];
	for (int i = 0; i < 16; ++i) o[i] = t[i];
	carry(o); carry(o);
}
inline void sq(gf o, const gf a) { mul(o, a, a); }
// a^(p-2) = 1/a; p - 2 = 2^255 - 21: every bit set but bits 2 and 4.
inline void inv(gf o, const gf a) {
	gf c; set(c, a);
	for (int i = 253; i >= 0; --i) { sq(c, c); if (i != 2 && i != 4) mul(c, c, a); }
	set(o, c);
}
// a^((p-5)/8) = a^(2^252 - 3): every bit set but bit 1.
inline void pow2523(gf o, const gf a) {
	gf c; set(c, a);
	for (int i = 250; i >= 0; --i) { sq(c, c); if (i != 1) mul(c, c, a); }
	set(o, c);
}

struct Constants { gf d, d2, i, bx, by; bool ok; };
// d = -121665/121666, sqrt(-1) = 2^((p-1)/4), base point B = (x, 4/5) with x even.
inline const Constants &constants();

inline void point_add(gf p[4], gf q[4]) {
	const Constants &k = constants();
	gf a, b, c, d, t, e, f, g, h;
	sub(a, p[1], p[0]); sub(t, q[1], q[0]); mul(a, a, t);
	add(b, p[0], p[1]); add(t, q[0], q[1]); mul(b, b, t);
	mul(c, p[3], q[3]); mul(c, c, k.d2);
	mul(d, p[2], q[2]); add(d, d, d);
	sub(e, b, a); sub(f, d, c); add(g, d, c); add(h, b, a);
	mul(p[0], e, f); mul(p[1], h, g); mul(p[2], g, f); mul(p[3], e, h);
}
inline void cswap(gf p[4], gf q[4], int b) { for (int i = 0; i < 4; ++i) sel(p[i], q[i], b); }
inline void point_pack(uint8_t r[32], gf p[4]) {
	gf tx, ty, zi;
	inv(zi, p[2]); mul(tx, p[0], zi); mul(ty, p[1], zi);
	pack(r, ty);
	r[31] ^= uint8_t(parity(tx) << 7);
}
// p = s * q (s: 32 little-endian bytes). q is clobbered.
inline void scalarmult(gf p[4], gf q[4], const uint8_t *s) {
	small(p[0], 0); small(p[1], 1); small(p[2], 1); small(p[3], 0);
	for (int i = 255; i >= 0; --i) {
		int b = (s[i / 8] >> (i & 7)) & 1;
		cswap(p, q, b); point_add(q, p); point_add(p, p); cswap(p, q, b);
	}
}
inline void scalarbase(gf p[4], const uint8_t *s) {
	const Constants &k = constants();
	gf q[4];
	set(q[0], k.bx); set(q[1], k.by); small(q[2], 1); mul(q[3], k.bx, k.by);
	scalarmult(p, q, s);
}
// Decodes a point and negates it (TweetNaCl's unpackneg). False: not on the curve.
inline bool unpack_neg(gf r[4], const uint8_t p[32], const gf d, const gf sqrtm1) {
	gf t, chk, num, den, den2, den4, den6, one, zero_;
	small(one, 1); small(zero_, 0);
	small(r[2], 1);
	unpack(r[1], p);
	sq(num, r[1]); mul(den, num, d); sub(num, num, r[2]); add(den, r[2], den);
	sq(den2, den); sq(den4, den2); mul(den6, den4, den2); mul(t, den6, num); mul(t, t, den);
	pow2523(t, t); mul(t, t, num); mul(t, t, den); mul(t, t, den); mul(r[0], t, den);
	sq(chk, r[0]); mul(chk, chk, den);
	if (neq(chk, num)) mul(r[0], r[0], sqrtm1);
	sq(chk, r[0]); mul(chk, chk, den);
	if (neq(chk, num)) return false;
	if (parity(r[0]) == (p[31] >> 7)) sub(r[0], zero_, r[0]);
	mul(r[3], r[0], r[1]);
	return true;
}
inline const Constants &constants() {
	static Constants k = [] {
		Constants c{};
		gf a, b, t;
		// d = -121665 / 121666
		small(a, 121665); small(b, 0); sub(a, b, a);
		small(b, 121666); inv(t, b); mul(c.d, a, t);
		add(c.d2, c.d, c.d);
		// sqrt(-1) = 2^((p-1)/4) (2 is a non-residue, p = 5 mod 8);
		// (p-1)/4 = 2^253 - 5: bits 252..0 set but bit 2. Square-and-multiply.
		small(b, 2); set(t, b);
		for (int i = 251; i >= 0; --i) { sq(t, t); if (i != 2) mul(t, t, b); }
		set(c.i, t);
		// Base point: y = 4/5, encoded 0x58 0x66..0x66 (x even); unpack_neg gives -B.
		uint8_t enc[32]; memset(enc, 0x66, 32); enc[0] = 0x58;
		gf q[4];
		c.ok = unpack_neg(q, enc, c.d, c.i);
		small(b, 0); sub(c.bx, b, q[0]); set(c.by, q[1]);
		// Check: y == 4/5.
		small(a, 4); small(b, 5); inv(t, b); mul(t, a, t);
		c.ok = c.ok && !neq(t, c.by);
		return c;
	}();
	return k;
}
// h mod L (h: 64 little-endian bytes) -> r (32 bytes). TweetNaCl's modL/reduce.
inline void reduce(uint8_t r[32], const uint8_t h[64]) {
	static const int64_t L[32] = {0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10};
	int64_t x[64];
	for (int i = 0; i < 64; ++i) x[i] = h[i];
	for (int i = 63; i >= 32; --i) {
		int64_t c = 0; int j;
		for (j = i - 32; j < i - 12; ++j) {
			x[j] += c - 16 * x[i] * L[j - (i - 32)];
			c = (x[j] + 128) >> 8;
			x[j] -= c * 256;
		}
		x[j] += c;
		x[i] = 0;
	}
	int64_t c = 0;
	for (int j = 0; j < 32; ++j) { x[j] += c - (x[31] >> 4) * L[j]; c = x[j] >> 8; x[j] &= 255; }
	for (int j = 0; j < 32; ++j) x[j] -= c * L[j];
	for (int i = 0; i < 32; ++i) { x[i + 1] += x[i] >> 8; r[i] = uint8_t(x[i] & 255); }
}
// s < L (little-endian), for RFC 8032's canonical-S rule.
inline bool scalar_canonical(const uint8_t s[32]) {
	static const uint8_t L[32] = {0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10};
	for (int i = 31; i >= 0; --i) { if (s[i] < L[i]) return true; if (s[i] > L[i]) return false; }
	return false;
}
} // namespace ed25519_detail

// True when sig (64 bytes) is public_key's Ed25519 signature of message.
inline bool ed25519_verify(const uint8_t sig[64], const void *message, size_t size, const uint8_t public_key[32]) {
	using namespace ed25519_detail;
	const Constants &k = constants();
	if (!k.ok) return false;
	if (!scalar_canonical(sig + 32)) return false;
	gf p[4], q[4];
	if (!unpack_neg(q, public_key, k.d, k.i)) return false;
	uint8_t h[64], hr[32], t[32];
	Sha512 sha;
	sha.update(sig, 32); sha.update(public_key, 32); sha.update(message, size);
	sha.finish(h);
	reduce(hr, h);
	scalarmult(p, q, hr);       // p = h * (-A)
	scalarbase(q, sig + 32);    // q = S * B
	point_add(p, q);            // S*B - h*A
	point_pack(t, p);
	return equal32(sig, t);
}

} // namespace bs_crypto
