#include "shield_play.h"

#include "player_pose.h"
#include "shield_sweep.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/rect2.hpp>

#include <cmath>

using namespace godot;

namespace {

constexpr double MP = 512.0;          // WorldRoom.MP
constexpr double SWEEP_MAX_PX = 160.0; // retail_player.gd SWEEP_MAX_PX

bool is_dict(const Variant &v) { return v.get_type() == Variant::DICTIONARY; }
bool is_list(const Variant &v) { return v.get_type() == Variant::ARRAY; }
int64_t I(const Variant &v) { return v.get_type() == Variant::FLOAT ? (int64_t)double(v) : int64_t(v); }
double F(const Variant &v) { return v.get_type() == Variant::INT ? double(int64_t(v)) : double(v); }
Dictionary book_of(Dictionary book, const char *key) {
	if (!book.has(key) || !is_dict(book[key])) book[key] = Dictionary();
	return book[key];
}

// IroncladPose
int64_t posev_of(int64_t facing_deg) {
	const int64_t f = ((facing_deg % 360) + 360) % 360;
	if (f > 0 && f < 180) return 2; // POSEV_DOWN
	if (f > 180) return 1;          // POSEV_UP
	return 0;
}

int64_t pick(const Dictionary &clip_map, const Dictionary &fallback, int64_t fp) {
	if (clip_map.has(fp)) return I(clip_map[fp]);
	const Array candidates = fallback.has(fp) ? Array(fallback[fp]) : Array::make(fp);
	for (int64_t i = 0; i < candidates.size(); ++i)
		if (clip_map.has(I(candidates[i]))) return I(clip_map[I(candidates[i])]);
	return -1;
}

// IroncladPose.locomotion: [state, time]
void locomotion(const Dictionary &tables, int64_t fp, int64_t prev_pose, double pose_time, int64_t &state, double &t) {
	const Dictionary durations = tables.get("durations", Dictionary());
	t = std::max(pose_time, 0.0);
	const Dictionary transitions = tables.get("transitions", Dictionary());
	const Dictionary into = transitions.has(fp) ? Dictionary(transitions[fp]) : Dictionary();
	if (into.has(prev_pose)) {
		const int64_t trans = I(into[prev_pose]);
		const double length = F(durations.get(trans, (int64_t)0));
		if (t < length) {
			state = trans;
			return;
		}
		t -= length;
	}
	const Dictionary loco = tables.get("locomotion", Dictionary());
	state = pick(loco, tables.get("fallback", Dictionary()), fp);
	if (state < 0) state = I(loco[I(tables.get("air", (int64_t)1))]);
	const double loop_length = F(durations.get(state, (int64_t)0));
	if (loop_length > 0.0) {
		t = std::fmod(t, loop_length);
		if (t < 0.0) t += loop_length; // fposmod
	}
}

// ShieldPass on the book: begin, moved, moved_since_pass
Vector2 flight(const Vector2 &at, const Vector2 &from) {
	const Vector2 moved = at - from;
	return double(moved.length_squared()) <= SWEEP_MAX_PX * SWEEP_MAX_PX ? moved : Vector2();
}

void begin(Dictionary book, int64_t tick) {
	const int64_t frame = I(book.get("frame", (int64_t)-1));
	if (frame == tick) return;
	book["was"] = frame == tick - 1 ? book_of(book, "is") : Dictionary();
	book["is"] = Dictionary();
	book["frame"] = tick;
}

Vector2 moved(Dictionary book, int64_t id, const Vector2 &at) {
	Dictionary is = book_of(book, "is");
	is[id] = at;
	const Dictionary was = book_of(book, "was");
	return was.has(id) ? flight(at, Vector2(was[id])) : Vector2();
}

Vector2 moved_since_pass(Dictionary book, int64_t id, const Vector2 &at, int64_t tick) {
	const int64_t frame = I(book.get("frame", (int64_t)-1));
	if (frame != tick && frame != tick - 1) return Vector2();
	const Dictionary is = book_of(book, "is");
	return is.has(id) ? flight(at, Vector2(is[id])) : Vector2();
}

// WorldObject.rect_logical() at its position
Rect2 shot_rect(const Dictionary &props) {
	const Vector2 at = Vector2((real_t)I(props.get("xmp", (int64_t)0)), (real_t)I(props.get("ymp", (int64_t)0))) / (real_t)MP;
	const Vector2 size = Vector2((real_t)I(props.get("wmp", (int64_t)0)), (real_t)I(props.get("hmp", (int64_t)0))) / (real_t)MP;
	return Rect2(at, size);
}

// a shot a shield took keeps its mark (SHIELD_META) until it goes: never taken again
bool held(const Dictionary &book, int64_t oid) {
	return Dictionary(book.get("taken", Dictionary())).has(oid);
}

void take(Dictionary book, int64_t oid, int64_t now, Array &actions) {
	if (!book.has("held") || !is_list(book["held"])) book["held"] = Array();
	Array rows = book["held"];
	rows.append(Array::make(oid, now));
	book_of(book, "taken")[oid] = true;
	actions.append(Array::make(String("shield_take"), oid));
}

// a Godot shot's test (net_bullet: its "shield" and boxes, world px):
// ShieldPass.takes_boxes -- the move of its first box, any box touching
bool bullet_takes(Dictionary book, const Array &shields, int64_t oid, const Dictionary &info, bool at_end, int64_t frame) {
	if (!Variant(info.get("shield", false)).booleanize()) return false;
	const Array boxes = info.get("boxes", Array());
	if (boxes.is_empty() || !is_list(boxes[0]) || Array(boxes[0]).is_empty() || Array(boxes[0])[0].get_type() != Variant::RECT2) return false;
	const Vector2 at = Rect2(Array(boxes[0])[0]).position;
	const Vector2 move = at_end ? moved_since_pass(book, oid, at, frame) : moved(book, oid, at);
	for (int64_t i = 0; i < boxes.size(); ++i) {
		if (!is_list(boxes[i]) || Array(boxes[i]).is_empty() || Array(boxes[i])[0].get_type() != Variant::RECT2) return false;
		if (ShieldSweep::swept_touches(shields, Rect2(Array(boxes[i])[0]), move)) return true;
	}
	return false;
}

// a player's shields now (none: not present, downed, or no shield)
bool shields_of(const Dictionary &player, Array &shields) {
	const PackedFloat32Array rel = player.get("rel", PackedFloat32Array());
	const Array construct = player.get("construct", Array());
	if ((rel.is_empty() && construct.is_empty()) || !Variant(player.get("present", true)).booleanize() || Variant(player.get("downed", false)).booleanize())
		return false;
	shields = ShieldPlay::shield_rects(rel, player.get("feet", Vector2()), construct);
	return true;
}

} // namespace

PackedFloat32Array ShieldPlay::shield_rel(const Dictionary &props, const Dictionary &tables) {
	PackedFloat32Array out;
	if (String(props.get("vid_", String())) != String("heavy")) return out;
	// the stand-in's facing (update_native: PlayerPose's)
	const Variant pose = PlayerPose::pose(props, MP);
	const double facing = is_dict(pose) ? double(Dictionary(pose).get("facing", 1.0)) : 1.0;
	const Dictionary durations = tables.get("durations", Dictionary());
	int64_t state = -1;
	double t = 0.0;
	const Variant anim_v = props.get("animprops_", Variant());
	if (is_dict(anim_v) && Dictionary(anim_v).has("animid_")) {
		const Dictionary anim = anim_v;
		state = I(anim["animid_"]);
		const double length = F(durations.get(state, (int64_t)0));
		const double span = std::max(1.0, F(anim.get("time_", length)));
		t = F(anim.get("pos_", (int64_t)0)) * length / span;
	} else {
		const int64_t fp = posev_of(I(props.get("facing_", (int64_t)0))) * 11 + I(props.get("pose_", tables.get("stand", (int64_t)4)));
		locomotion(tables, fp, I(props.get("prevpose_", (int64_t)0)), F(props.get("posetime_", (int64_t)0)), state, t);
	}
	if (state < 0) return out;
	const Dictionary boxes = tables.get("boxes", Dictionary());
	if (!boxes.has(state)) return out;
	const Array rows = boxes[state];
	const int64_t at = (int64_t)t; // int(t)
	for (int64_t i = 0; i < rows.size(); ++i) {
		const Array box = rows[i];
		const int64_t start = I(box[4]), duration = I(box[5]);
		if (!(at >= start && at < start + std::max<int64_t>(duration, 1))) continue;
		Rect2 r((real_t)(double(I(box[0])) * 0.5), (real_t)(double(I(box[1])) * 0.5), (real_t)(double(I(box[2])) * 0.5), (real_t)(double(I(box[3])) * 0.5));
		if (facing < 0.0) r.position.x = -(r.position.x + r.size.x);
		out.append(r.position.x);
		out.append(r.position.y);
		out.append(r.size.x);
		out.append(r.size.y);
	}
	return out;
}

Array ShieldPlay::shield_rects(const PackedFloat32Array &rel, const Vector2 &feet, const Array &construct) {
	Array out;
	for (int64_t i = 0; i + 3 < rel.size(); i += 4) out.append(Rect2(feet + Vector2(rel[i], rel[i + 1]), Vector2(rel[i + 2], rel[i + 3])));
	for (int64_t i = 0; i < construct.size(); ++i) {
		if (construct[i].get_type() != Variant::RECT2) continue;
		const Rect2 r = construct[i];
		out.append(Rect2(r.position / (real_t)MP, r.size / (real_t)MP));
	}
	return out;
}

bool ShieldPlay::removable(const Dictionary &props) {
	// WorldObject._cache_tick_props, shield_removable
	const bool enemy = I(props.get("ownertype", (int64_t)0)) == 2;
	const int64_t contact = I(props.get("damage", (int64_t)0));
	const int64_t boxes = I(props.get("hitboxdamage", (int64_t)0));
	const int64_t box_damage = boxes != 0 ? boxes : contact;
	return enemy && (I(props.get("removetype", (int64_t)0)) & 2) != 0 && (contact != 0 || box_damage > 0);
}

void ShieldPlay::shield_row(Dictionary row) {
	row["draw"] = false;
	if (row.has("damage")) row["damage"] = (int64_t)0;
	if (row.has("hitboxdamage")) row["hitboxdamage"] = (int64_t)0;
}

Array ShieldPlay::tick(Dictionary book, const Array &players, const Array &shots, int64_t frame, int64_t now) {
	Array actions;
	if (players.is_empty()) return actions;
	// _end_held: once a tick, the first player's
	if (I(book.get("held_frame", (int64_t)-1)) != frame && is_list(book.get("held", Variant())) && !Array(book["held"]).is_empty()) {
		book["held_frame"] = frame;
		Dictionary alive;
		for (int64_t i = 0; i < shots.size(); ++i) {
			const Array shot = shots[i];
			if (Variant(shot[2]).booleanize()) alive[I(shot[0])] = true;
		}
		const Array rows = book["held"];
		Array query;
		for (int64_t i = 0; i < rows.size(); ++i) {
			const Array row = rows[i];
			// (a kernel shot ends with net_bullet_end: every WorldObject has it)
			query.append(Array::make(alive.has(I(row[0])), row[1], true));
		}
		const Variant due_v = PlayerPose::held_due(query, now, SHIELD_GRACE_MS);
		if (is_list(due_v)) {
			const Array due = due_v;
			Array keep;
			const Array kept = due[0], ending = due[1];
			for (int64_t i = 0; i < kept.size(); ++i) keep.append(rows[I(kept[i])]);
			for (int64_t i = 0; i < ending.size(); ++i) actions.append(Array::make(String("shield_end"), Array(rows[I(ending[i])])[0]));
			book["held"] = keep;
		}
	}
	// (the marks of shots gone: forgotten)
	{
		Dictionary present;
		for (int64_t i = 0; i < shots.size(); ++i) present[I(Array(shots[i])[0])] = true;
		Dictionary taken = book_of(book, "taken");
		const Array marked = taken.keys();
		for (int64_t i = 0; i < marked.size(); ++i)
			if (!present.has(marked[i])) taken.erase(marked[i]);
	}
	for (int64_t p = 0; p < players.size(); ++p) {
		if (!is_dict(players[p])) continue;
		Array shields;
		if (!shields_of(players[p], shields)) continue;
		begin(book, frame);
		for (int64_t i = 0; i < shots.size(); ++i) {
			const Array shot = shots[i];
			const int64_t oid = I(shot[0]);
			if (!Variant(shot[2]).booleanize() || held(book, oid)) continue;
			if (shot.size() > 3 && is_dict(shot[3])) {
				// a Godot shot (an EgyProjectile ...): its net_bullet
				if (bullet_takes(book, shields, oid, shot[3], false, frame)) take(book, oid, now, actions);
				continue;
			}
			const Dictionary props = shot[1];
			if (!removable(props)) continue;
			const Rect2 rect = shot_rect(props);
			if (ShieldSweep::swept_touches(shields, rect, moved(book, oid, rect.position))) take(book, oid, now, actions);
		}
	}
	return actions;
}

Variant ShieldPlay::taken_at_end(Dictionary book, const Array &players, int64_t oid, const Dictionary &props, int64_t frame, int64_t now,
		const Variant &bullet) {
	// ShieldBlock.taken_at_end over every player (RetailPlayer.shield_takes_end)
	const bool godot_shot = is_dict(bullet);
	if (held(book, oid) || (!godot_shot && !removable(props))) return false;
	const Rect2 rect = shot_rect(props);
	for (int64_t p = 0; p < players.size(); ++p) {
		if (!is_dict(players[p])) continue;
		Array shields;
		if (!shields_of(players[p], shields)) continue;
		if (godot_shot ? !bullet_takes(book, shields, oid, bullet, true, frame)
					   : !ShieldSweep::swept_touches(shields, rect, moved_since_pass(book, oid, rect.position, frame)))
			continue;
		Array actions;
		take(book, oid, now, actions);
		return actions;
	}
	return false;
}

void ShieldPlay::_bind_methods() {
	ClassDB::bind_static_method("ShieldPlay", D_METHOD("shield_rel", "props", "tables"), &ShieldPlay::shield_rel);
	ClassDB::bind_static_method("ShieldPlay", D_METHOD("shield_rects", "rel", "feet", "construct"), &ShieldPlay::shield_rects);
	ClassDB::bind_static_method("ShieldPlay", D_METHOD("removable", "props"), &ShieldPlay::removable);
	ClassDB::bind_static_method("ShieldPlay", D_METHOD("tick", "book", "players", "shots", "frame", "now"), &ShieldPlay::tick);
	ClassDB::bind_static_method("ShieldPlay", D_METHOD("taken_at_end", "book", "players", "oid", "props", "frame", "now", "bullet"), &ShieldPlay::taken_at_end,
			DEFVAL(Variant()));
	ClassDB::bind_static_method("ShieldPlay", D_METHOD("shield_row", "row"), &ShieldPlay::shield_row);
}
