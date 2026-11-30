#pragma once

#include <cstdint>
#include <cstdlib>

// The client's integer math, as game/scripts/client_math.gd (GDScript ints are
// 64-bit; `/` truncates toward zero and `>>` is arithmetic, as here).
namespace client_math {

inline int64_t cdiv(int64_t a, int64_t b) {
	int64_t q = std::llabs(a) / std::llabs(b);
	return (a >= 0) == (b >= 0) ? q : -q;
}

// C remainder (sign of the dividend).
inline int64_t crem(int64_t a, int64_t b) {
	return a - cdiv(a, b) * b;
}

// trigint_sin16: `a` is 1/16384 of a turn.
inline int64_t sin16(int64_t a) {
	static const int64_t TABLE[17] = {
		0x0000, 0x0c8c, 0x18f9, 0x2528, 0x30fb, 0x3c56, 0x471c, 0x5133, 0x5a82,
		0x62f1, 0x6a6d, 0x70e2, 0x7641, 0x7a7c, 0x7d89, 0x7f61, 0x7fff,
	};
	a &= 0x3fff;
	int64_t i = (a & 0xf00) >> 8;
	int64_t s;
	if ((a & 0x1000) == 0) {
		s = (((TABLE[i + 1] - TABLE[i]) * (a & 0xff)) >> 8) + TABLE[i];
	} else {
		i = (0xf - i) & 0xff;
		s = TABLE[i + 1] - (((TABLE[i + 1] - TABLE[i]) * (a & 0xff)) >> 8);
	}
	return (a & 0x2000) ? -s : s;
}

inline int64_t cos16(int64_t a) {
	return sin16((a + 0x1000) & 0x3fff);
}

} // namespace client_math
