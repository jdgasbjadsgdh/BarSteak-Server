#pragma once

// The Elite Frozen Blight's room generators (localserver/maps/efb_run), for
// the full-run port. See fullrun_efb_gen.cpp.

#include "fullrun_gen.h"

namespace fullrun {
namespace efb {

bool polygon_overlap(const Dictionary &p, double x, double y, double w, double h, std::string *error);
std::pair<double, bool> support_measure(const Dictionary &objects, double x, double y, double w, double h);
std::string geometry_sha(const Dictionary &objects);
std::string source_signature(const Dictionary &room);

// generator.EfbModuleGenerator (modules/pool.json)
class ModuleGenerator {
public:
	ModuleGenerator(Archive &archive, std::string *error);
	Dictionary data;
	Dictionary versions;
	Dictionary generate(const Dictionary &room, int64_t seed, std::string *error);
};

// sloped_generator.EfbSlopedGenerator (modules/sloped-pool.json)
class SlopedGenerator {
public:
	SlopedGenerator(Archive &archive, std::string *error);
	Dictionary data;
	Dictionary versions;
	Array contacts(const Variant &left, const Variant &right, const Variant &role) const;
	void visit(const Dictionary &rule, int64_t count, const Variant &signature, Array modules, Array joints, Array &result) const;
	Dictionary generate(const Dictionary &room, int64_t seed, std::string *error);
};

// tower_generator.EfbTowerGenerator (modules/tower-pool.json)
class TowerGenerator {
public:
	TowerGenerator(Archive &archive, std::string *error);
	Dictionary data;
	Dictionary versions;
	Dictionary generate(const Dictionary &room, int64_t seed, std::string *error);
};

} // namespace efb
} // namespace fullrun
