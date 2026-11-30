#pragma once

// Shared by the Godot build (WorldJson) and the standalone compat layer.

// Godot's built_in_strtod (core/string/ustring.cpp, from Tcl's strtod), which
// String::to_float and the JSON parser use. It is NOT correctly rounded
// (it keeps 18 mantissa digits and scales by a product of 10^2^i powers), so
// standalone parsing must use it to produce the same doubles as Godot.
// Reconstructed from the Godot source; checked bit-for-bit against Godot
// 4.7.1 over every game/data/world/**/*.json.gz (README, "Data loading").

namespace barsteak {

template <typename C>
double godot_strtod(const C *string, const C **end_ptr = nullptr) {
	static const int max_exponent = 511;
	static const double powers_of_10[] = { 10., 100., 1.0e4, 1.0e8, 1.0e16, 1.0e32, 1.0e64, 1.0e128, 1.0e256 };
	auto digit = [](int c) { return c >= '0' && c <= '9'; };
	bool sign, exp_sign = false;
	double fraction, dbl_exp;
	const double *d;
	const C *p;
	int c;
	int exp = 0;
	int frac_exp = 0;
	int mant_size;
	int dec_pt;
	const C *p_exp;

	p = string;
	while (*p == ' ' || *p == '\t' || *p == '\n') p += 1;
	if (*p == '-') {
		sign = true;
		p += 1;
	} else {
		if (*p == '+') p += 1;
		sign = false;
	}

	dec_pt = -1;
	for (mant_size = 0;; mant_size += 1) {
		c = int(*p);
		if (!digit(c)) {
			if ((c != '.') || (dec_pt >= 0)) break;
			dec_pt = mant_size;
		}
		p += 1;
	}

	p_exp = p;
	p -= mant_size;
	if (dec_pt < 0) dec_pt = mant_size;
	else mant_size -= 1;
	if (mant_size > 18) {
		frac_exp = dec_pt - 18;
		mant_size = 18;
	} else {
		frac_exp = dec_pt - mant_size;
	}
	if (mant_size == 0) {
		fraction = 0.0;
		p = string;
		goto done;
	} else {
		int frac1 = 0, frac2 = 0;
		for (; mant_size > 9; mant_size -= 1) {
			c = int(*p);
			p += 1;
			if (c == '.') {
				c = int(*p);
				p += 1;
			}
			frac1 = 10 * frac1 + (c - '0');
		}
		for (; mant_size > 0; mant_size -= 1) {
			c = int(*p);
			p += 1;
			if (c == '.') {
				c = int(*p);
				p += 1;
			}
			frac2 = 10 * frac2 + (c - '0');
		}
		fraction = (1.0e9 * frac1) + frac2;
	}

	p = p_exp;
	if ((*p == 'E') || (*p == 'e')) {
		p += 1;
		if (*p == '-') {
			exp_sign = true;
			p += 1;
		} else {
			if (*p == '+') p += 1;
			exp_sign = false;
		}
		if (!digit(int(*p))) {
			p = p_exp;
			goto done;
		}
		while (digit(int(*p))) {
			exp = exp * 10 + (int(*p) - '0');
			p += 1;
		}
	}
	if (exp_sign) exp = frac_exp - exp;
	else exp = frac_exp + exp;

	if (exp < 0) {
		exp_sign = true;
		exp = -exp;
	} else {
		exp_sign = false;
	}
	if (exp > max_exponent) exp = max_exponent;
	dbl_exp = 1.0;
	for (d = powers_of_10; exp != 0; exp >>= 1, ++d)
		if (exp & 01) dbl_exp *= *d;
	if (exp_sign) fraction /= dbl_exp;
	else fraction *= dbl_exp;

done:
	if (end_ptr != nullptr) *end_ptr = p;
	return sign ? -fraction : fraction;
}

} // namespace barsteak
