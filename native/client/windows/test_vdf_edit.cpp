// macOS test for vdf_edit.h on copies of real localconfig.vdf files.
//   c++ -std=c++17 -o /tmp/t test_vdf_edit.cpp && /tmp/t file.vdf...
#include "vdf_edit.h"
#include <cstdio>
#include <fstream>
#include <sstream>
int main(int argc, char **argv) {
	const std::string ours = "\"C:\\Users\\Player Name\\AppData\\Local\\BarSteak\\BarSteakLaunch.exe\" %command%";
	int failures = 0, edited = 0;
	for (int i = 1; i < argc; ++i) {
		std::ifstream in(argv[i], std::ios::binary); std::stringstream ss; ss << in.rdbuf();
		const std::string original = ss.str();
		std::string text = original, previous, second; bool existed = false, existed2 = false;
		if (!vdf::set_launch_options(text, "420790", ours, previous, existed)) { printf("%s: no apps/420790 (left unchanged)\n", argv[i]); continue; }
		++edited;
		std::string again = text;
		if (!vdf::set_launch_options(again, "420790", ours, second, existed2) || second != ours || again != text) { printf("FAIL %s: not idempotent\n", argv[i]); ++failures; }
		std::vector<vdf::Token> k;
		if (!vdf::tokenize(text, k)) { printf("FAIL %s: edited file does not tokenize\n", argv[i]); ++failures; }
		std::string restored = text;
		if (!vdf::restore_launch_options(restored, "420790", ours, previous, existed) || restored != original) { printf("FAIL %s: restore differs\n", argv[i]); ++failures; }
		// the only change is one line
		size_t a = 0; while (a < original.size() && original[a] == text[a]) ++a;
		size_t b = 0; while (b < original.size() && original[original.size() - 1 - b] == text[text.size() - 1 - b]) ++b;
		printf("%s: %s, previous=\"%s\", change: %s\n", argv[i], existed ? "replaced" : "added", previous.c_str(),
			text.substr(a, text.size() - b - a).c_str());
	}
	printf("%d edited, %d failure(s)\n", edited, failures);
	return failures != 0;
}
