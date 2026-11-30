// Godot's random numbers, the not-reproducible half: randomize and the global
// generator (bs_compat/random.hpp has the rest).
#include <bs_compat/engine.hpp>

#include <chrono>

namespace bs::compat {

// RandomPCG::randomize: (unix time + ticks usec) * state + PCG_DEFAULT_INC_64
void RandomPCG::randomize() {
	const uint64_t unix_time = uint64_t(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
	seed((unix_time + godot::Time::get_singleton()->get_ticks_usec()) * state + DEFAULT_INC);
}

RandomPCG &global_rand() {
	// Godot randomizes Math's generator when the project starts
	static RandomPCG generator = [] {
		RandomPCG made;
		made.randomize();
		return made;
	}();
	return generator;
}

} // namespace bs::compat

// ---- Marshalls (base64) ----------------------------------------------------------
namespace godot {

Marshalls *Marshalls::get_singleton() {
	static Marshalls singleton;
	return &singleton;
}

String Marshalls::raw_to_base64(const PackedByteArray &p_array) const {
	static const char *alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	const auto &in = p_array.bs_vector();
	std::string out;
	out.reserve((in.size() + 2) / 3 * 4);
	for (size_t i = 0; i < in.size(); i += 3) {
		const uint32_t b0 = in[i], b1 = i + 1 < in.size() ? in[i + 1] : 0, b2 = i + 2 < in.size() ? in[i + 2] : 0;
		const uint32_t v = (b0 << 16) | (b1 << 8) | b2;
		out += alphabet[(v >> 18) & 63];
		out += alphabet[(v >> 12) & 63];
		out += i + 1 < in.size() ? alphabet[(v >> 6) & 63] : '=';
		out += i + 2 < in.size() ? alphabet[v & 63] : '=';
	}
	return String::bs_from_utf8(out);
}

PackedByteArray Marshalls::base64_to_raw(const String &p_base64_str) const {
	auto value = [](char c) -> int {
		if (c >= 'A' && c <= 'Z') return c - 'A';
		if (c >= 'a' && c <= 'z') return c - 'a' + 26;
		if (c >= '0' && c <= '9') return c - '0' + 52;
		if (c == '+') return 62;
		if (c == '/') return 63;
		return -1;
	};
	const std::string text = p_base64_str.bs_utf8();
	std::vector<uint8_t> out;
	if (text.size() % 4 != 0) return PackedByteArray();
	for (size_t i = 0; i < text.size(); i += 4) {
		int v[4];
		int pad = 0;
		for (int k = 0; k < 4; ++k) {
			const char c = text[i + k];
			if (c == '=' && i + 4 == text.size() && k >= 2) {
				v[k] = 0;
				++pad;
			} else {
				if (pad) return PackedByteArray(); // data after padding
				v[k] = value(c);
				if (v[k] < 0) return PackedByteArray();
			}
		}
		const uint32_t n = (uint32_t(v[0]) << 18) | (uint32_t(v[1]) << 12) | (uint32_t(v[2]) << 6) | uint32_t(v[3]);
		out.push_back(uint8_t(n >> 16));
		if (pad < 2) out.push_back(uint8_t(n >> 8));
		if (pad < 1) out.push_back(uint8_t(n));
	}
	return PackedByteArray(std::move(out));
}

} // namespace godot
