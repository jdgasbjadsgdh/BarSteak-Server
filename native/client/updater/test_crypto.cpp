// Test driver for bs_crypto.h (research/tools/client_update/test_crypto.sh).
//   test_crypto sha256 <file>          -> hex
//   test_crypto sha512 <file>          -> hex
//   test_crypto verify <pubhex> <sighex> <file>   -> "ok" (exit 0) / "bad" (exit 1)
//   test_crypto constants              -> derived curve constants as hex
#include "bs_crypto.h"
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

static bool read_all(const char *path, std::vector<uint8_t> &out) {
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	uint8_t buffer[65536]; size_t n;
	while ((n = fread(buffer, 1, sizeof buffer, f)) > 0) out.insert(out.end(), buffer, buffer + n);
	fclose(f);
	return true;
}

int main(int argc, char **argv) {
	using namespace bs_crypto;
	std::string mode = argc > 1 ? argv[1] : "";
	if (mode == "sha256" && argc == 3) {
		std::vector<uint8_t> data; if (!read_all(argv[2], data)) return 2;
		Sha256 h; // feed in odd-sized pieces to exercise buffering
		size_t at = 0, step = 1;
		while (at < data.size()) { size_t n = std::min(step, data.size() - at); h.update(data.data() + at, n); at += n; step = step * 3 % 1000 + 1; }
		uint8_t out[32]; h.finish(out); printf("%s\n", hex(out, 32).c_str()); return 0;
	}
	if (mode == "sha512" && argc == 3) {
		std::vector<uint8_t> data; if (!read_all(argv[2], data)) return 2;
		Sha512 h;
		size_t at = 0, step = 1;
		while (at < data.size()) { size_t n = std::min(step, data.size() - at); h.update(data.data() + at, n); at += n; step = step * 7 % 1500 + 1; }
		uint8_t out[64]; h.finish(out); printf("%s\n", hex(out, 64).c_str()); return 0;
	}
	if (mode == "verify" && argc == 5) {
		uint8_t pk[32], sig[64];
		if (!unhex(argv[2], pk, 32) || !unhex(argv[3], sig, 64)) { printf("badhex\n"); return 2; }
		std::vector<uint8_t> data; if (!read_all(argv[4], data)) return 2;
		bool ok = ed25519_verify(sig, data.data(), data.size(), pk);
		printf("%s\n", ok ? "ok" : "bad");
		return ok ? 0 : 1;
	}
	if (mode == "constants") {
		using namespace ed25519_detail;
		const Constants &k = constants();
		uint8_t b[32];
		pack(b, k.d); printf("d  %s\n", hex(b, 32).c_str());
		pack(b, k.d2); printf("d2 %s\n", hex(b, 32).c_str());
		pack(b, k.i); printf("i  %s\n", hex(b, 32).c_str());
		pack(b, k.bx); printf("bx %s\n", hex(b, 32).c_str());
		pack(b, k.by); printf("by %s\n", hex(b, 32).c_str());
		printf("ok %d\n", int(k.ok));
		return k.ok ? 0 : 1;
	}
	fprintf(stderr, "usage: test_crypto sha256|sha512 <file> | verify <pub> <sig> <file> | constants\n");
	return 2;
}
