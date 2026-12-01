#include "idle_kick.h"

#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/core/class_db.hpp>

#include <unordered_set>

using namespace godot;

IdleKick::IdleKick() {
	OS *os = OS::get_singleton();
	if (os == nullptr) return;
	const String from_env = os->get_environment("BARSTEAK_IDLE_KICK_MS");
	if (from_env.is_valid_int()) limit_ms = from_env.to_int();
}

bool IdleKick::note_input(int64_t id, const Dictionary &input, int64_t now_ms) {
	Seen &s = seen[id];
	const int64_t total = int64_t(input.get("total_", input.get("total", int64_t(0))));
	const int64_t hit = int64_t(input.get("hit_", input.get("hit", int64_t(0))));
	const int64_t unhit = int64_t(input.get("unhit_", input.get("unhit", int64_t(0))));
	const bool changed = !s.has_total || total != s.total;
	s.total = total;
	s.has_total = true;
	if (hit == 0 && unhit == 0 && !changed) return false;
	s.last = now_ms;
	s.known = true;
	return true;
}

void IdleKick::note_active(int64_t id, int64_t now_ms) {
	Seen &s = seen[id];
	s.last = now_ms;
	s.known = true;
}

bool IdleKick::exempt_room(const String &map, bool safe) {
	return safe || map == "eschaton" || map == "home";
}

bool IdleKick::due(int64_t id, const String &map, bool safe, bool downed, int64_t now_ms) {
	Seen &s = seen[id];
	if (!s.known || downed || exempt_room(map, safe) || limit_ms <= 0) {
		s.last = now_ms;
		s.known = true;
		return false;
	}
	if (now_ms - s.last < limit_ms) return false;
	s.last = now_ms;
	return true;
}

int64_t IdleKick::idle_ms(int64_t id, int64_t now_ms) const {
	auto it = seen.find(id);
	if (it == seen.end() || !it->second.known) return 0;
	return now_ms - it->second.last;
}

void IdleKick::forget(int64_t id) {
	seen.erase(id);
}

void IdleKick::keep_only(const Array &ids) {
	std::unordered_set<int64_t> keep;
	for (int64_t i = 0; i < ids.size(); ++i) keep.insert(int64_t(ids[i]));
	for (auto it = seen.begin(); it != seen.end();) {
		if (keep.count(it->first) == 0) it = seen.erase(it);
		else ++it;
	}
}

void IdleKick::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_limit_ms", "ms"), &IdleKick::set_limit_ms);
	ClassDB::bind_method(D_METHOD("get_limit_ms"), &IdleKick::get_limit_ms);
	ClassDB::bind_method(D_METHOD("note_input", "id", "input", "now_ms"), &IdleKick::note_input);
	ClassDB::bind_method(D_METHOD("note_active", "id", "now_ms"), &IdleKick::note_active);
	ClassDB::bind_static_method("IdleKick", D_METHOD("exempt_room", "map", "safe"), &IdleKick::exempt_room);
	ClassDB::bind_method(D_METHOD("due", "id", "map", "safe", "downed", "now_ms"), &IdleKick::due);
	ClassDB::bind_method(D_METHOD("idle_ms", "id", "now_ms"), &IdleKick::idle_ms);
	ClassDB::bind_method(D_METHOD("forget", "id"), &IdleKick::forget);
	ClassDB::bind_method(D_METHOD("keep_only", "ids"), &IdleKick::keep_only);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "limit_ms"), "set_limit_ms", "get_limit_ms");
}
