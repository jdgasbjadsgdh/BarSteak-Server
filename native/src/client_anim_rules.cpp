#include "client_anim_rules.h"

#include "rw_rules.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/vector2.hpp>

using namespace godot;

namespace client_anim_rules {

const int64_t ANIM_DESTROY = 60;

int64_t posmod(int64_t x, int64_t y) {
	int64_t value = x % y;
	if ((value < 0 && y > 0) || (value > 0 && y < 0)) value += y;
	return value;
}

void file(Dictionary &anims, const Variant &ganim, int64_t fp, int64_t state) {
	if (!anims.has(ganim)) anims[ganim] = Dictionary();
	Dictionary by_pose = anims[ganim];
	if (!by_pose.has(fp)) by_pose[fp] = Array();
	Array list = by_pose[fp];
	list.append(state);
}

// a state row's fields; false where it is no row of six
bool row(const Variant &v, int64_t &index, String &name, int64_t &flags, int64_t &prev_pose, int64_t &param, int64_t &duration) {
	if (v.get_type() != Variant::ARRAY) return false;
	const Array r = v;
	if (r.size() < 6 || r[0].get_type() != Variant::INT || !rw::is_text(r[1]) || r[2].get_type() != Variant::INT || r[3].get_type() != Variant::INT ||
			r[4].get_type() != Variant::INT || r[5].get_type() != Variant::INT)
		return false;
	index = r[0];
	name = r[1];
	flags = r[2];
	prev_pose = r[3];
	param = r[4];
	duration = r[5];
	return true;
}

bool build(const Array &states, Dictionary &anims, Dictionary &transitions) {
	for (int64_t i = 0; i < states.size(); ++i) {
		int64_t index = 0, flags = 0, prev_pose = 0, param = 0, duration = 0;
		String name;
		if (!row(states[i], index, name, flags, prev_pose, param, duration)) return false;
		const int64_t fp = flags > 0 ? flags : 0;
		if (param >= 0) file(anims, param, fp, index);
		else if (!name.is_empty()) file(anims, name, fp, index);
		else if (prev_pose >= 0) {
			if (!transitions.has(fp)) transitions[fp] = Dictionary();
			Dictionary into = transitions[fp];
			into[prev_pose] = index;
		} else file(anims, int64_t(0), fp, index);
	}
	return true;
}

int64_t pick(const Dictionary &anims, const Variant &ganim, int64_t fp, int64_t id, const Dictionary &fallback) {
	if (!anims.has(ganim)) return -1;
	const Dictionary by_pose = anims[ganim];
	Array candidates;
	if (fallback.has(fp)) candidates = fallback[fp];
	else candidates.append(fp);
	for (int64_t i = 0; i < candidates.size(); ++i) {
		const Variant candidate = candidates[i];
		if (!by_pose.has(candidate)) continue;
		const Array list = by_pose[candidate];
		return list.size() == 1 ? int64_t(list[0]) : int64_t(list[posmod(id, list.size())]);
	}
	return -1;
}

} // namespace client_anim_rules

using namespace client_anim_rules;

int64_t ClientAnimRules::posev_for(int64_t facing) {
	const int64_t f = posmod(facing, 360);
	if (f - 1 >= 0 && f - 1 <= 178) return 2; // POSEV_DOWN
	return f > 180 ? 1 : 0; // POSEV_UP, POSEV_NORMAL
}

int64_t ClientAnimRules::full_pose(int64_t pose, int64_t facing) {
	return posev_for(facing) * 11 + pose;
}

Variant ClientAnimRules::index(const Array &states) {
	Dictionary anims, transitions;
	if (!build(states, anims, transitions)) return Variant();
	Dictionary out;
	out["anims"] = anims;
	out["transitions"] = transitions;
	out["count"] = states.size();
	return out;
}

Variant ClientAnimRules::for_anim(const Array &states, const Variant &ganim, int64_t fp, int64_t id, const Dictionary &fallback) {
	Dictionary anims, transitions;
	if (!build(states, anims, transitions)) return Variant();
	return pick(anims, ganim, fp, id, fallback);
}

Variant ClientAnimRules::for_pose(const Array &states, int64_t fp, int64_t prev_pose, double pose_ms, int64_t id, const Dictionary &fallback) {
	Array out;
	if (states.size() == 1) {
		out.append(int64_t(0));
		out.append(pose_ms);
		return out;
	}
	Dictionary anims, transitions;
	if (!build(states, anims, transitions)) return Variant();
	double t = pose_ms;
	if (prev_pose > 0 && transitions.has(fp) && Dictionary(transitions[fp]).has(prev_pose)) {
		const int64_t trans = Dictionary(transitions[fp])[prev_pose];
		if (trans < 0 || trans >= states.size()) return Variant(); // clip.states[trans]
		const double length = double(int64_t(Array(states[trans])[5]));
		if (t < length) {
			out.append(trans);
			out.append(t);
			return out;
		}
		t -= length;
	}
	out.append(pick(anims, int64_t(0), fp, id, fallback));
	out.append(t);
	return out;
}

Variant ClientAnimRules::for_destroy(const Array &states, int64_t reason, int64_t fp, int64_t id, const Dictionary &fallback) {
	if (reason < 0) return int64_t(-1);
	Dictionary anims, transitions;
	if (!build(states, anims, transitions)) return Variant();
	if (reason != 0) {
		const int64_t specific = pick(anims, ANIM_DESTROY + reason, fp, id, fallback);
		if (specific != -1) return specific;
	}
	return pick(anims, ANIM_DESTROY, fp, id, fallback);
}

Variant ClientAnimRules::idle_state(const Array &states, const Dictionary &fallback) {
	const Variant pose = for_pose(states, 1, 0, 0.0, 0, fallback);
	if (pose.get_type() != Variant::ARRAY) return Variant();
	return Array(pose)[0];
}

String ClientAnimRules::closed_clip(const String &animation, const Dictionary &closed_clips) {
	const Variant closed = closed_clips.get(animation, animation);
	return rw::str_ok(closed) ? String(closed) : animation;
}

Variant ClientAnimRules::fit(const Rect2 &source, const Rect2 &reference) {
	if (!source.has_area() || !reference.has_area()) return Variant();
	const Vector2 scale = reference.size / source.size;
	Array out;
	out.append(scale);
	out.append(reference.position - source.position * scale);
	return out;
}

void ClientAnimRules::_bind_methods() {
	ClassDB::bind_static_method("ClientAnimRules", D_METHOD("posev_for", "facing"), &ClientAnimRules::posev_for);
	ClassDB::bind_static_method("ClientAnimRules", D_METHOD("full_pose", "pose", "facing"), &ClientAnimRules::full_pose);
	ClassDB::bind_static_method("ClientAnimRules", D_METHOD("index", "states"), &ClientAnimRules::index);
	ClassDB::bind_static_method("ClientAnimRules", D_METHOD("for_anim", "states", "ganim", "fp", "id", "fallback"), &ClientAnimRules::for_anim);
	ClassDB::bind_static_method("ClientAnimRules", D_METHOD("for_pose", "states", "fp", "prev_pose", "pose_ms", "id", "fallback"), &ClientAnimRules::for_pose);
	ClassDB::bind_static_method("ClientAnimRules", D_METHOD("for_destroy", "states", "reason", "fp", "id", "fallback"), &ClientAnimRules::for_destroy);
	ClassDB::bind_static_method("ClientAnimRules", D_METHOD("idle_state", "states", "fallback"), &ClientAnimRules::idle_state);
	ClassDB::bind_static_method("ClientAnimRules", D_METHOD("closed_clip", "animation", "closed_clips"), &ClientAnimRules::closed_clip);
	ClassDB::bind_static_method("ClientAnimRules", D_METHOD("fit", "source", "reference"), &ClientAnimRules::fit);
}
