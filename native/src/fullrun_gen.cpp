#include "fullrun_gen.h"

#include "fullrun_py_random.h"

#include <algorithm>

using namespace godot;

namespace fullrun {
namespace gen {

namespace {

// digest's canonical(): dict keys as str(k), tuples as lists
Variant canonical(const Variant &item) {
	if (item.get_type() == Variant::DICTIONARY) {
		Dictionary in = item, out;
		Array keys = in.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			out[py::to_str(keys[i])] = canonical(in[keys[i]]);
		}
		return out;
	}
	if (item.get_type() == Variant::ARRAY) {
		Array in = item, out;
		for (int64_t i = 0; i < in.size(); i++) {
			out.push_back(canonical(in[i]));
		}
		return out;
	}
	return item;
}

inline Variant pget(const Dictionary &p, const char *key, const Variant &fallback = (int64_t)0) {
	return p.has(key) ? p[key] : fallback;
}

} // namespace

std::string digest(const Variant &value) {
	return py::sha256_hex(py::json_dumps(canonical(value), true, true));
}

Array rect(const Dictionary &p) {
	Array out;
	for (const char *k : { "xmp", "ymp", "wmp", "hmp" }) {
		out.push_back(pget(p, k));
	}
	return out;
}

bool overlaps(const Array &a, const Array &b) {
	return num(a[0]) < num(b[0]) + num(b[2]) && num(a[0]) + num(a[2]) > num(b[0]) && num(a[1]) < num(b[1]) + num(b[3])
			&& num(a[1]) + num(a[3]) > num(b[1]);
}

std::vector<int64_t> refs(const Variant &value) {
	std::vector<int64_t> out;
	if (value.get_type() == Variant::ARRAY) {
		Array a = value;
		for (int64_t i = 0; i < a.size(); i++) {
			std::vector<int64_t> inner = refs(a[i]);
			out.insert(out.end(), inner.begin(), inner.end());
		}
		return out;
	}
	if (value.get_type() != Variant::DICTIONARY) {
		return out;
	}
	Dictionary d = value;
	if (d.has("objid")) {
		Variant v = d["objid"];
		out.push_back(v.get_type() == Variant::STRING ? ((String)v).to_int() : (int64_t)num(v));
	}
	Array keys = d.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		std::vector<int64_t> inner = refs(d[keys[i]]);
		out.insert(out.end(), inner.begin(), inner.end());
	}
	return out;
}

namespace {

void walk(Variant &value, bool absolute, const String &field, int64_t dx, int64_t dy, const Dictionary &mapping, std::string *error) {
	if (value.get_type() == Variant::ARRAY) {
		Array a = value;
		for (int64_t i = 0; i < a.size(); i++) {
			Variant item = a[i];
			walk(item, absolute, field, dx, dy, mapping, error);
			a[i] = item;
		}
		return;
	}
	if (value.get_type() != Variant::DICTIONARY) {
		return;
	}
	Dictionary d = value;
	absolute = absolute && !d.has("relativeto");
	if (absolute && (field == "properties" || field == "to" || field == "start" || field == "sin" || field == "elliptical"
							|| field == "points" || d.has("xmp") || d.has("ymp"))) {
		if (dx && !d.has("xmp")) {
			d["xmp"] = (int64_t)0;
		}
		if (dy && !d.has("ymp")) {
			d["ymp"] = (int64_t)0;
		}
	}
	Array keys = d.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		String key = keys[i];
		Variant item = d[keys[i]];
		if (key == "objid") {
			int64_t id = item.get_type() == Variant::STRING ? ((String)item).to_int() : (int64_t)num(item);
			if (!mapping.has(id)) {
				if (error != nullptr && error->empty()) {
					*error = "EUB module reference outside closure: " + std::to_string(id);
				}
				return;
			}
			d[keys[i]] = mapping[id];
		} else if ((key == "xmp" || key == "ymp") && absolute) {
			int64_t v = item.get_type() == Variant::STRING ? ((String)item).to_int() : (int64_t)num(item);
			d[keys[i]] = v + (key == "xmp" ? dx : dy);
		} else {
			walk(item, absolute, key, dx, dy, mapping, error);
			d[keys[i]] = item;
		}
	}
}

} // namespace

Dictionary relocate(const Dictionary &props, int64_t dx, int64_t dy, const Dictionary &mapping, std::string *error) {
	Variant result = py::deepcopy(props);
	walk(result, true, "properties", dx, dy, mapping, error);
	return result;
}

std::vector<int64_t> supports(const Dictionary &objects, const Dictionary &p, const Variant &oid) {
	Array r = rect(p);
	double x = num(r[0]), y = num(r[1]), w = num(r[2]), h = num(r[3]);
	double feet = y + h;
	std::vector<int64_t> out;
	Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		if (oid.get_type() != Variant::NIL && (int64_t)keys[i] == (int64_t)oid) {
			continue;
		}
		Dictionary q = objects[keys[i]];
		Variant t = pget(q, "terraintype", Variant());
		if (!(t.get_type() == Variant::INT && ((int64_t)t == 1 || (int64_t)t == 2))) {
			continue;
		}
		double qx = num(pget(q, "xmp")), qy = num(pget(q, "ymp")), qw = num(pget(q, "wmp"));
		if (std::abs(qy - feet) <= 1 && x < qx + qw && x + w > qx) {
			out.push_back((int64_t)keys[i]);
		}
	}
	return out;
}

Variant normalize(const Layouts &layouts, const String &type_name, const Variant &value, std::string *error) {
	if (value.get_type() != Variant::DICTIONARY) {
		return value;
	}
	Dictionary type_doc = layouts.types.get(type_name, Dictionary());
	Array field_rows = type_doc.get("fields", Array());
	Dictionary fields;
	for (int64_t i = 0; i < field_rows.size(); i++) {
		Dictionary f = field_rows[i];
		fields[f["name"]] = f;
	}
	Dictionary in = value, result;
	Array keys = in.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		String key = py::to_str(keys[i]);
		String name = fields.has(key) ? key : key + "_";
		if (!fields.has(name)) {
			if (error != nullptr && error->empty()) {
				*error = "unknown " + py::utf8(type_name) + " field " + py::utf8(key);
			}
			return Variant();
		}
		Variant item = in[keys[i]];
		Dictionary f = fields[name];
		String child = f.get("item", String());
		if (!child.is_empty()) {
			if (item.get_type() == Variant::ARRAY) {
				Array rows = item, out;
				for (int64_t j = 0; j < rows.size(); j++) {
					out.push_back(normalize(layouts, child, rows[j], error));
				}
				item = out;
			} else {
				item = normalize(layouts, child, item, error);
			}
		}
		result[name] = item;
	}
	return result;
}

Dictionary int_keys(const Dictionary &d) {
	Dictionary out;
	Array keys = d.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Variant k = keys[i];
		int64_t id = k.get_type() == Variant::STRING ? ((String)k).to_int() : (int64_t)num(k);
		out[id] = d[k];
	}
	return out;
}

int64_t max_key(const Dictionary &d) {
	Array keys = d.keys();
	int64_t best = INT64_MIN;
	for (int64_t i = 0; i < keys.size(); i++) {
		best = std::max(best, (int64_t)keys[i]);
	}
	return best;
}

std::string sha256_file(const Archive &archive, const std::string &path) {
	PackedByteArray bytes = archive.read(path);
	auto d = sha256(bytes.ptr(), (size_t)bytes.size());
	static const char *hex = "0123456789abcdef";
	std::string out;
	for (uint8_t b : d) {
		out += hex[b >> 4];
		out += hex[b & 15];
	}
	return out;
}

} // namespace gen
} // namespace fullrun
