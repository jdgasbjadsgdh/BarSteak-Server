#pragma once

// The room generators' shared helpers (localserver/maps/eub_run/generator.py:
// digest, rect, overlaps, refs, relocate, supports, face; ice_boss/scene.py
// normalize), for the full-run port. Objects are Python dicts keyed by int
// ids; props are Python-shaped Dictionaries.

#include "fullrun_pb.h"
#include "fullrun_py.h"

#include <vector>

namespace fullrun {
namespace gen {

// sha256 of json.dumps(canonical(value), sort_keys=True, separators=(',', ':'))
std::string digest(const Variant &value);
// [xmp, ymp, wmp, hmp] (0 where absent), Python ints or floats
Array rect(const Dictionary &p);
bool overlaps(const Array &a, const Array &b);
// every objid a value refers to, in Python's walk order
std::vector<int64_t> refs(const Variant &value);
// relocate(props, dx, dy, mapping): absolute coordinates move, objids remap
Dictionary relocate(const Dictionary &props, int64_t dx, int64_t dy, const Dictionary &mapping, std::string *error);
// supports(objects, p, oid): the terrain ids under p's feet
std::vector<int64_t> supports(const Dictionary &objects, const Dictionary &p, const Variant &oid = Variant());
// ice_boss.scene.normalize(type, value): keys given the layout's '_' names
Variant normalize(const Layouts &layouts, const String &type_name, const Variant &value, std::string *error);
// {int(k): v} of a dict with string keys
Dictionary int_keys(const Dictionary &d);
// max(d) of an int-keyed dict
int64_t max_key(const Dictionary &d);
// hashlib.sha256(bytes).hexdigest()
std::string sha256_file(const Archive &archive, const std::string &path);

// a Python number's value
inline double num(const Variant &v) {
	switch (v.get_type()) {
		case Variant::INT: return (double)(int64_t)v;
		case Variant::FLOAT: return (double)v;
		case Variant::BOOL: return (bool)v ? 1.0 : 0.0;
		default: return 0.0;
	}
}

} // namespace gen
} // namespace fullrun
