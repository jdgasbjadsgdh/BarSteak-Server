#include "fullrun_run.h"

#include "fullrun_py_random.h"
#include <algorithm>

using namespace godot;

namespace fullrun {

int64_t room_seed(int64_t seed, const std::string &role) {
	std::string text = std::to_string(seed) + ":" + role;
	auto d = sha256((const uint8_t *)text.data(), text.size());
	uint32_t v = (uint32_t)d[0] << 24 | (uint32_t)d[1] << 16 | (uint32_t)d[2] << 8 | (uint32_t)d[3];
	return (int64_t)(v & 0x7fffffffU);
}

RoomInstance *LevelRun::room(const std::string &role_in) {
	std::string role = role_in.empty() ? current : role_in;
	auto *found = rooms.find(role);
	if (found != nullptr) {
		return found->get();
	}
	int64_t s = room_seed(seed, role);
	std::string pack_error;
	Dictionary recipe = pack->room(role, s, &pack_error);
	if (!pack_error.empty()) {
		error = pack_error;
		return nullptr;
	}
	return rooms.set(role, std::make_unique<RoomInstance>(recipe, s)).get();
}

bool LevelRun::mark_defeated(const std::string &role) {
	if (defeated.count(role)) {
		return false;
	}
	defeated.insert(role);
	if (role == "boss") {
		completed = true;
	}
	Dictionary event;
	event["kind"] = "encounter_defeated";
	event["room"] = py::str(role);
	events.push_back(event);
	return true;
}

bool LevelRun::allows(const Dictionary &link, const std::string &role) {
	Variant trigger = link.has("trigger") ? link["trigger"] : link.get("interaction", Variant());
	if (trigger.get_type() == Variant::STRING && (String)trigger == "disabled") {
		return false;
	}
	Variant required = link.get("requires", Variant());
	if (!py::truthy(required) && !(required.get_type() == Variant::INT && (int64_t)required != 0)) {
		if (required.get_type() == Variant::NIL || required.get_type() == Variant::BOOL ||
				(required.get_type() == Variant::STRING && ((String)required).is_empty())) {
			return true;
		}
	}
	Array requirements;
	if (required.get_type() == Variant::ARRAY) {
		requirements = required;
	} else {
		requirements.push_back(required);
	}
	for (int64_t i = 0; i < requirements.size(); i++) {
		if (requirements[i].get_type() != Variant::STRING) {
			error = "Unsupported level requirement: " + py::utf8(py::to_str(requirements[i]));
			return false;
		}
		std::string key = py::utf8(requirements[i]);
		bool passed;
		if (key.rfind("encounter:", 0) == 0) {
			RoomInstance *r = room(role);
			passed = defeated.count(key.substr(10)) > 0 || (r != nullptr && py::truthy(r->flags.get(py::str(key), Variant())));
		} else if ((key.size() >= 9 && key.compare(key.size() - 9, 9, "_defeated") == 0) ||
				(key.size() >= 8 && key.compare(key.size() - 8, 8, "_cleared") == 0)) {
			passed = defeated.count(key.substr(0, key.rfind('_'))) > 0;
		} else {
			RoomInstance *r = room(role);
			passed = r != nullptr && py::truthy(r->flags.get(py::str(key), Variant()));
		}
		if (!passed) {
			return false;
		}
	}
	return true;
}

Array LevelRun::defeated_list() const {
	Array out;
	for (const std::string &role : defeated) {
		out.push_back(py::str(role));
	}
	return out;
}

Dictionary LevelRun::status() {
	Dictionary out;
	out["seed"] = seed;
	out["room"] = py::str(current);
	out["entry"] = py::str(entry);
	out["completed"] = completed;
	out["defeated"] = defeated_list();
	out["transitions"] = transitions;
	Dictionary visited;
	Dictionary flags;
	for (const std::string &role : rooms.order) {
		RoomInstance *r = rooms.find(role)->get();
		visited[py::str(role)] = r->visits;
		if (!r->flags.is_empty()) {
			flags[py::str(role)] = r->flags.duplicate(false);
		}
	}
	out["visited"] = visited;
	out["flags"] = flags;
	return out;
}

} // namespace fullrun
