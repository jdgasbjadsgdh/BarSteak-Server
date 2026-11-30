// Which cached reference-archive documents does a run's kernel change in
// place? (Archive::json's documents are shared by every kernel while the
// archive is open; "a deep copy is the caller's to make".) Loads every JSON
// file under a prefix, runs one kernel's generation, and lists the documents
// whose JSON text changed:
//   build/<platform>/archive_mutation_probe --path=<game dir> <map> <seed> [prefix]
#include <bs_compat/engine.hpp>
#include <fullrun_kernel.h>
#include <fullrun_py.h>
#include <names.h>

#include <cstdio>
#include <map>
#include <string>

using namespace godot;

int main(int argc, char **argv) {
	Names::create();
	std::string map = "eff_run", prefix = "maps/";
	int64_t seed = 12345;
	int positional = 0;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a.rfind("--path=", 0) == 0) bs::compat::set_project_dir(a.substr(7));
		else if (positional == 0 && ++positional) map = a;
		else if (positional == 1 && ++positional) seed = std::stoll(a);
		else prefix = a;
	}
	std::shared_ptr<fullrun::Archive> archive = fullrun::Archive::open("reference.zip");
	std::map<std::string, String> before;
	for (const std::string &path : archive->list(prefix)) {
		if (path.size() < 5 || path.compare(path.size() - 5, 5, ".json") != 0) continue;
		before[path] = JSON::stringify(archive->json(path), "", true, true);
	}
	std::printf("%zu documents cached under %s\n", before.size(), prefix.c_str());
	Ref<FullRunKernel> kernel;
	kernel.instantiate();
	Dictionary command;
	command["op"] = "init_generation";
	command["map"] = String(map.c_str());
	command["seed"] = seed;
	command["role"] = "entry";
	command["retail_floors"] = true;
	const Dictionary reply = kernel->request_json(JSON::stringify(command));
	const Array roles = Dictionary(reply.get("descriptor", Dictionary())).get("roles", Array());
	for (int64_t i = 0; i < roles.size(); ++i) {
		Dictionary room;
		room["op"] = "generate_room";
		room["role"] = roles[i];
		kernel->request_json(JSON::stringify(room));
	}
	int changed = 0;
	for (const auto &[path, text] : before) {
		const String now = JSON::stringify(archive->json(path), "", true, true);
		if (now != text) {
			++changed;
			std::printf("CHANGED %s (%lld -> %lld chars)\n", path.c_str(), (long long)text.length(), (long long)now.length());
		}
	}
	std::printf("ARCHIVE_MUTATION %s %d changed after %s seed %lld (%lld rooms)\n", changed ? "FOUND" : "NONE", changed, map.c_str(),
			(long long)seed, (long long)roles.size());
	return 0;
}
