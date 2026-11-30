#include "coop_book.h"

#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/vector2i.hpp>

using namespace godot;
using namespace script_values;

namespace coop_book {

constexpr int64_t COOP_HOLD_MS = 1000;
constexpr int64_t COOP_HISTORY = 256;
constexpr int64_t COOP_BLIND_ACKS = 40;
constexpr int64_t COOP_BLIND_MS = 3000;
constexpr int64_t LEDGER_ID = 1999998;

// `d.key = v`: an existing key keeps its spelling, a new one is a
// StringName (MEASURED, Godot 4.7.1)
void put(Dictionary d, const char *key, const Variant &v) {
	const String k(key);
	if (d.has(k)) d[k] = v;
	else d[StringName(k)] = v;
}
bool has_num(const Dictionary &d, const char *key) { return d.has(key) && num_ok(d[key]); }
bool has_dict(const Dictionary &d, const char *key) { return d.has(key) && d[key].get_type() == Variant::DICTIONARY; }
bool has_array(const Dictionary &d, const char *key) { return d.has(key) && d[key].get_type() == Variant::ARRAY; }
int64_t I(const Dictionary &d, const char *key) { return as_int(d[key]); }

// _coop_seq's reads: coop_open (bool) and coop_led (int)
bool seq_ok(const Dictionary &record) { return record.has("coop_open") && bool_ok(record["coop_open"]) && has_num(record, "coop_led"); }

// _coop_seq: the ledger number of the publication being built
int64_t seq(Dictionary record) {
	if (!Variant(record["coop_open"]).booleanize()) {
		put(record, "coop_led", I(record, "coop_led") + 1);
		put(record, "coop_open", true);
	}
	return I(record, "coop_led");
}

enum Plan { BAD, VIEWS, IDLE, GO };

// _coop_flush's reads past its hold (read only): its ledger number, its
// history's last value, its pending losses and their relays
bool tail_ok(const Dictionary &record, const Dictionary &t, bool extra) {
	if (!has_array(t, "pend")) return false;
	const Array pend = t["pend"];
	if (!seq_ok(record) || !has_array(t, "hist")) return false;
	const Array hist = t["hist"];
	if (hist.is_empty()) return false;
	const Variant last = hist[hist.size() - 1];
	if (last.get_type() != Variant::ARRAY || Array(last).size() < 2 || !num_ok(Array(last)[1])) return false;
	bool relays = extra;
	for (int64_t i = 0; i < pend.size(); ++i) {
		if (pend[i].get_type() != Variant::ARRAY) return false;
		const Array e = pend[i];
		if (e.size() < 3 || !num_ok(e[1])) return false;
		// its credit's box takes the ledger number
		if (e[2].get_type() != Variant::NIL && (e[2].get_type() != Variant::ARRAY || Array(e[2]).is_empty())) return false;
		if (as_int(e[1]) > 0) {
			if (!num_ok(e[0]) || e.size() < 4 || !num_ok(e[3]) || (e.size() > 4 && !num_ok(e[4]))) return false;
			relays = true;
		}
	}
	if (relays && !has_array(record, "coop_out")) return false;
	if (!has_num(t, "epoch")) return false;
	return true;
}

// what _coop_flush does with `t` (read only): BAD a script error ahead,
// VIEWS it must first read the clients' views, IDLE nothing (no losses, or
// held for the object's reset), GO a flush; `extra`: one more (positive)
// loss is about to join its pend (_coop_value's)
Plan flush_plan(const Dictionary &record, const Dictionary &t, int64_t now, bool extra, bool &clear_hold, const int64_t *view, bool &set_low) {
	clear_hold = false;
	set_low = false;
	if (!has_array(t, "pend")) return BAD;
	const Array pend = t["pend"];
	if (pend.is_empty() && !extra) return IDLE;
	if (!has_num(t, "hold")) return BAD;
	if (I(t, "hold") > 0) {
		if (!has_num(record, "coop_low")) return BAD;
		int64_t low = I(record, "coop_low");
		if (low == -2) {
			// _coop_low_view: the players' metas (a caller that has it: `view`)
			if (view == nullptr) return VIEWS;
			low = *view;
			set_low = true;
		}
		if (low < I(t, "hold")) {
			if (!has_num(t, "hold_ms")) return BAD;
			if (now - I(t, "hold_ms") < COOP_HOLD_MS) return IDLE;
		}
		clear_hold = true;
	}
	return tail_ok(record, t, extra) ? GO : BAD;
}

// _coop_flush's changes, once flush_plan said GO
void flush_apply(Dictionary record, int64_t oid, Dictionary t, bool clear_hold, const int64_t *view, bool set_low) {
	if (set_low) put(record, "coop_low", *view);
	if (clear_hold) put(t, "hold", (int64_t)0);
	const int64_t s = seq(record);
	Array hist = t["hist"];
	int64_t value = as_int(Array(hist[hist.size() - 1])[1]);
	const Array pend = t["pend"];
	Array out;
	if (has_array(record, "coop_out")) out = record["coop_out"];
	for (int64_t i = 0; i < pend.size(); ++i) {
		const Array e = pend[i];
		value -= as_int(e[1]);
		if (e[2].get_type() != Variant::NIL) {
			Array box = e[2];
			box[0] = s;
		}
		if (as_int(e[1]) > 0)
			out.append(Array::make(oid, as_int(e[0]), as_int(e[1]), as_int(e[3]), e.size() > 4 ? as_int(e[4]) : (int64_t)0));
	}
	hist.append(Array::make(s, value, I(t, "epoch")));
	if (hist.size() > COOP_HISTORY) put(t, "hist", hist.slice(hist.size() - COOP_HISTORY / 2));
	put(t, "pend", Array());
}

} // namespace coop_book

using namespace coop_book;

void CoopBook::start(Dictionary record) {
	record["coop"] = true;
	record["coop_led"] = (int64_t)1;
	record["coop_open"] = false;
	record["coop_track"] = Dictionary(); // oid -> {hp, pub, sent, hist [[seq, value, epoch]], epoch, pend, hold, hold_ms}
	record["coop_out"] = Array(); // relays for the next publication
	record["coop_resynced"] = Dictionary();
	record["coop_force"] = Dictionary();
	record["coop_present"] = Dictionary();
	record["coop_seen"] = Dictionary();
	record["coop_low"] = (int64_t)-2;
	record.erase("own_credit"); // every object starts over from its true value
}

Variant CoopBook::value(Dictionary record, int64_t oid, int64_t hp, int64_t now, int64_t wall) {
	return value_core(record, oid, hp, now, wall, nullptr);
}

Variant CoopBook::value_seen(Dictionary record, int64_t oid, int64_t hp, int64_t now, int64_t wall, int64_t low_view) {
	return value_core(record, oid, hp, now, wall, &low_view);
}

Variant CoopBook::value_core(Dictionary record, int64_t oid, int64_t hp, int64_t now, int64_t wall, const int64_t *view) {
	if (!has_dict(record, "coop_track") || !has_dict(record, "coop_seen")) return Variant();
	Dictionary track = record["coop_track"];
	Dictionary seen = record["coop_seen"];
	if (!track.has(oid)) {
		if (!seq_ok(record)) return Variant();
		seen[oid] = true;
		const int64_t first = seq(record);
		Dictionary t;
		t["hp"] = hp;
		t["pub"] = hp;
		t["sent"] = (int64_t)-1;
		t["hist"] = Array::make(Array::make(first, hp, first));
		t["epoch"] = first;
		t["pend"] = Array();
		t["hold"] = (int64_t)0;
		t["hold_ms"] = (int64_t)0;
		track[oid] = t;
		return hp;
	}
	if (track[oid].get_type() != Variant::DICTIONARY) return Variant();
	Dictionary t = track[oid];
	if (!has_num(t, "hp")) return Variant();
	const int64_t was = I(t, "hp");
	bool forced = false;
	if (hp <= was) {
		if (!has_dict(record, "coop_force")) return Variant();
		forced = Dictionary(record["coop_force"]).has(oid);
	}
	if (hp > was || forced) {
		// a rise, or everyone must start over: the true value, once
		if (!seq_ok(record) || !has_array(t, "hist") || !has_dict(record, "coop_resynced") || !has_dict(record, "coop_force")) return Variant();
		seen[oid] = true;
		const int64_t s = seq(record);
		put(t, "hp", hp);
		put(t, "pub", hp);
		put(t, "epoch", s);
		put(t, "pend", Array());
		put(t, "hold", s);
		put(t, "hold_ms", now);
		Array hist = t["hist"];
		hist.append(Array::make(s, hp, s));
		Dictionary resynced = record["coop_resynced"];
		resynced[oid] = true;
		Dictionary force = record["coop_force"];
		force.erase(oid);
		return hp;
	}
	if (!has_num(t, "pub")) return Variant();
	if (hp < was) {
		// hurt by something that is no client's hit (a barrel's blast): relayed to all
		bool clear_hold = false, set_low = false;
		const Plan plan = flush_plan(record, t, now, true, clear_hold, view, set_low);
		if (plan == BAD || plan == VIEWS) return Variant();
		seen[oid] = true;
		Array pend = t["pend"];
		pend.append(Array::make((int64_t)0, was - hp, Variant(), wall));
		put(t, "hp", hp);
		// (a hold the reset still keeps: the view read all the same)
		if (plan == IDLE && set_low) put(record, "coop_low", *view);
		if (plan == GO) flush_apply(record, oid, t, clear_hold, view, set_low);
		return I(t, "pub");
	}
	seen[oid] = true;
	return I(t, "pub");
}

Variant CoopBook::flush(Dictionary record, int64_t oid, const Variant &tv, int64_t now) {
	return flush_core(record, oid, tv, now, nullptr);
}

Variant CoopBook::flush_seen(Dictionary record, int64_t oid, const Variant &tv, int64_t now, int64_t low_view) {
	return flush_core(record, oid, tv, now, &low_view);
}

Variant CoopBook::flush_core(Dictionary record, int64_t oid, const Variant &tv, int64_t now, const int64_t *view) {
	if (tv.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary t = tv;
	bool clear_hold = false, set_low = false;
	const Plan plan = flush_plan(record, t, now, false, clear_hold, view, set_low);
	if (plan == BAD || plan == VIEWS) return Variant();
	if (plan == IDLE && set_low) put(record, "coop_low", *view);
	if (plan == GO) flush_apply(record, oid, t, clear_hold, view, set_low);
	return true;
}

bool CoopBook::books_ok(const Dictionary &record) {
	if (!has_dict(record, "coop_track") || !has_dict(record, "coop_seen") || !has_dict(record, "coop_force") || !has_dict(record, "coop_resynced")) return false;
	if (!has_array(record, "coop_out") || !seq_ok(record) || !has_num(record, "coop_low")) return false;
	const Dictionary track = record["coop_track"];
	const Array keys = track.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		if (track[keys[i]].get_type() != Variant::DICTIONARY) return false;
		const Dictionary t = track[keys[i]];
		for (const char *k : { "hp", "pub", "epoch", "hold", "hold_ms" })
			if (!has_num(t, k)) return false;
		// every flush of it can go (the extra loss a drop adds is always well formed)
		if (!tail_ok(record, t, true)) return false;
	}
	return true;
}

Variant CoopBook::end(Dictionary record, Dictionary out, const Vector2 &corner) {
	if (!has_dict(record, "coop_track")) return Variant();
	Dictionary track = record["coop_track"];
	const Array keys = track.keys();
	bool erasing = false;
	for (int64_t i = 0; i < keys.size(); ++i) {
		if (!has_dict(record, "coop_seen")) return Variant();
		if (!Dictionary(record["coop_seen"]).has(keys[i])) {
			erasing = true;
			continue;
		}
		if (track[keys[i]].get_type() != Variant::DICTIONARY) return Variant();
		const Dictionary t = track[keys[i]];
		if (!has_num(t, "pub") || !has_num(t, "hp")) return Variant();
	}
	if (erasing && (!has_dict(record, "coop_force") || !has_dict(record, "coop_resynced"))) return Variant();
	const Variant row_now = record.get("coop_ledger", Dictionary());
	if (row_now.get_type() != Variant::DICTIONARY) return Variant();
	Dictionary row = row_now;
	const Variant row_hp = row.get("hitpoints", (int64_t)-1);
	if (!num_ok(row_hp) || !has_num(record, "coop_led")) return Variant();
	const bool rebuild = as_int(row_hp) != I(record, "coop_led");
	Vector2 at;
	if (rebuild) {
		if (record.has("coop_at")) {
			const Variant a = record["coop_at"];
			if (a.get_type() == Variant::VECTOR2) at = a;
			else if (a.get_type() == Variant::VECTOR2I) at = Vector2(Vector2i(a));
			else return Variant();
		} else {
			at = corner - Vector2(4000, 4000);
		}
	}
	// forget what is no longer published; keep own_credit (what the suites
	// read true hit points from)
	Dictionary own;
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Variant oid = keys[i];
		if (!Dictionary(record["coop_seen"]).has(oid)) {
			track.erase(oid);
			Dictionary force = record["coop_force"];
			force.erase(oid);
			Dictionary resynced = record["coop_resynced"];
			resynced.erase(oid);
			continue;
		}
		const Dictionary t = track[oid];
		if (I(t, "pub") != I(t, "hp")) own[oid] = Array::make(I(t, "pub") - I(t, "hp"), I(t, "hp"));
	}
	record["own_credit"] = own;
	if (rebuild) {
		// No size, well outside the map (shots end at its bounds), and a
		// player's own object (ownertype 1, as the City's barricades are:
		// MapInfo::calculateTypeDesc gives those no PLAYER_DAMAGEABLE), so
		// nothing touches or targets it, and _state never credits it.
		if (!record.has("coop_at")) record["coop_at"] = at;
		Dictionary made;
		made["xmp"] = UtilityFunctions::roundi((double)at.x * 512.0);
		made["ymp"] = UtilityFunctions::roundi((double)at.y * 512.0);
		made["wmp"] = (int64_t)0;
		made["hmp"] = (int64_t)0;
		made["draw"] = false;
		made["ownertype"] = (int64_t)1;
		made["hitpoints"] = I(record, "coop_led");
		made["removetype"] = (int64_t)0;
		made["boundsworld"] = false;
		made["invulnerable"] = true;
		record["coop_ledger"] = made;
		row = made;
	}
	out[LEDGER_ID] = row;
	return true;
}

Variant CoopBook::arrivals(Dictionary record, const String &key, const Dictionary &in_world, const Dictionary &locations) {
	Dictionary present;
	bool arrived = false;
	const Array ids = locations.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		const Variant at = locations[ids[i]];
		if (!str_ok(at)) return Variant();
		if (String(at) != key || !in_world.has(ids[i])) continue;
		present[ids[i]] = true;
		if (!has_dict(record, "coop_present")) return Variant();
		if (!Dictionary(record["coop_present"]).has(ids[i])) arrived = true;
	}
	Array forced;
	if (arrived) {
		// every object with hit points held back starts over from its true
		// value (the newcomer's world has that value)
		if (!has_dict(record, "coop_track")) return Variant();
		const Dictionary track = record["coop_track"];
		const Array keys = track.keys();
		for (int64_t i = 0; i < keys.size(); ++i) {
			if (track[keys[i]].get_type() != Variant::DICTIONARY) return Variant();
			const Dictionary t = track[keys[i]];
			if (!has_num(t, "pub") || !has_num(t, "hp")) return Variant();
			bool force = I(t, "pub") != I(t, "hp");
			if (!force) {
				if (!has_array(t, "pend")) return Variant();
				force = !Array(t["pend"]).is_empty();
			}
			if (force) forced.append(keys[i]);
		}
		if (!forced.is_empty() && !has_dict(record, "coop_force")) return Variant();
	}
	record["coop_present"] = present;
	if (!forced.is_empty()) {
		Dictionary force = record["coop_force"];
		for (int64_t i = 0; i < forced.size(); ++i) force[forced[i]] = true;
	}
	return true;
}

Variant CoopBook::published(Dictionary record, const Dictionary &objects) {
	if (!has_dict(record, "coop_track")) return Variant();
	const Dictionary track = record["coop_track"];
	const Array keys = track.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		if (!objects.has(keys[i])) continue;
		if (track[keys[i]].get_type() != Variant::DICTIONARY || objects[keys[i]].get_type() != Variant::DICTIONARY) return Variant();
		if (!num_ok(Dictionary(objects[keys[i]]).get("hitpoints", (int64_t)-1))) return Variant();
	}
	put(record, "coop_open", false);
	for (int64_t i = 0; i < keys.size(); ++i) {
		if (!objects.has(keys[i])) continue;
		put(track[keys[i]], "sent", as_int(Dictionary(objects[keys[i]]).get("hitpoints", (int64_t)-1)));
	}
	return true;
}

Variant CoopBook::client(Dictionary record, const Dictionary &cs_in, const Dictionary &expected, const Dictionary &observed,
		Dictionary credit_lows, int64_t now) {
	const bool fresh = cs_in.is_empty();
	Dictionary cs = cs_in;
	if (fresh) {
		cs = Dictionary();
		cs["view"] = (int64_t)-1;
		cs["ack"] = (int64_t)-1;
		cs["blind"] = false;
		cs["miss"] = (int64_t)0;
		cs["miss_since"] = (int64_t)0;
		cs["objs"] = Dictionary();
	}
	// the reads, in the script's order, before anything changes
	const Variant row_now = observed.get(LEDGER_ID, Dictionary());
	if (row_now.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary row = row_now;
	bool acked = false, missed = false, blind = false;
	int64_t ack = -1, miss = 0;
	if (row.has("hitpoints_")) {
		if (!num_ok(row["hitpoints_"]) || !has_num(cs, "view")) return Variant();
		acked = true;
		ack = as_int(row["hitpoints_"]);
	} else if (expected.has(LEDGER_ID) && !observed.is_empty()) {
		if (!cs.has("blind") || !bool_ok(cs["blind"])) return Variant();
		if (!Variant(cs["blind"]).booleanize()) {
			if (!has_num(cs, "miss")) return Variant();
			missed = true;
			miss = I(cs, "miss");
			if (miss + 1 >= COOP_BLIND_ACKS) {
				if (miss != 0 && !has_num(cs, "miss_since")) return Variant();
				const int64_t since = miss == 0 ? now : I(cs, "miss_since");
				blind = now - since >= COOP_BLIND_MS;
			}
			if (blind) {
				if (!has_dict(record, "coop_track")) return Variant();
				const Dictionary track = record["coop_track"];
				const Array keys = track.keys();
				for (int64_t i = 0; i < keys.size(); ++i) {
					if (track[keys[i]].get_type() != Variant::DICTIONARY) return Variant();
					const Dictionary t = track[keys[i]];
					if (!has_num(t, "pub") || !has_num(t, "hp")) return Variant();
					if (I(t, "pub") != I(t, "hp") && !has_dict(record, "coop_force")) return Variant();
					if (!observed.has(keys[i])) continue;
					if (observed[keys[i]].get_type() != Variant::DICTIONARY) return Variant();
					if (!num_ok(Dictionary(observed[keys[i]]).get("hitpoints_", (int64_t)0))) return Variant();
					const Variant e = expected.get(keys[i], Dictionary());
					if (e.get_type() != Variant::DICTIONARY || !num_ok(Dictionary(e).get("hitpoints", (int64_t)0))) return Variant();
				}
			}
		}
	}
	if (!has_dict(cs, "objs")) return Variant();
	const bool trim = Dictionary(cs["objs"]).size() > 512;
	if (trim && !has_dict(record, "coop_track")) return Variant();
	// the changes
	put(cs, "ack", (int64_t)-1);
	if (acked) {
		put(cs, "ack", ack);
		const int64_t view = I(cs, "view");
		put(cs, "view", view > ack ? view : ack);
		put(cs, "miss", (int64_t)0);
	} else if (missed) {
		if (miss == 0) put(cs, "miss_since", now);
		put(cs, "miss", miss + 1);
		if (blind) {
			// lists objects but never the ledger: credited the old way, no
			// relays (what it shows now holds relays it played: only what it
			// loses from here on is its own)
			put(cs, "blind", true);
			const Dictionary track = record["coop_track"];
			const Array keys = track.keys();
			for (int64_t i = 0; i < keys.size(); ++i) {
				const Dictionary t = track[keys[i]];
				if (I(t, "pub") != I(t, "hp")) {
					Dictionary force = record["coop_force"];
					force[keys[i]] = true;
				}
				if (observed.has(keys[i]))
					credit_lows[keys[i]] = Array::make(as_int(Dictionary(observed[keys[i]]).get("hitpoints_", (int64_t)0)),
							as_int(Dictionary(expected.get(keys[i], Dictionary())).get("hitpoints", (int64_t)0)));
			}
		}
	}
	if (trim) {
		Dictionary objs = cs["objs"];
		const Dictionary track = record["coop_track"];
		const Array keys = objs.keys();
		for (int64_t i = 0; i < keys.size(); ++i)
			if (!track.has(keys[i])) objs.erase(keys[i]);
	}
	return Array::make(cs, fresh, blind);
}

int64_t CoopBook::low_view(const Dictionary &record, const Dictionary &states, const Dictionary &locations) {
	// _coop_low_view: the oldest view among the clients playing here (-1: one
	// has not said yet); `states`: each client's coop_state meta
	int64_t low = (int64_t)1 << 60;
	const Dictionary present = record.get("coop_present", Dictionary());
	const String key = record.get("key", String());
	const Array ids = present.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		if (!states.has(ids[i]) || !locations.has(ids[i]) || String(locations[ids[i]]) != key) continue;
		const Dictionary cs = states[ids[i]];
		if (Variant(cs.get("blind", false)).booleanize()) continue;
		const int64_t view = as_int(cs.get("view", (int64_t)-1));
		if (view < low) low = view;
	}
	return low;
}

Variant CoopBook::begin(Dictionary record, int64_t now, int64_t low_view) {
	// _coop_begin: the losses credited since the last publication become
	// relays and history, unless their object's reset is still on its way
	if (!books_ok(record)) return Variant();
	record["coop_seen"] = Dictionary();
	record["coop_low"] = (int64_t)-2;
	const Dictionary track = record["coop_track"];
	const Array keys = track.keys();
	for (int64_t i = 0; i < keys.size(); ++i) flush_core(record, as_int(keys[i]), track[keys[i]], now, &low_view);
	return true;
}

void CoopBook::_bind_methods() {
	ClassDB::bind_static_method("CoopBook", D_METHOD("start", "record"), &CoopBook::start);
	ClassDB::bind_static_method("CoopBook", D_METHOD("value", "record", "oid", "hp", "now", "wall"), &CoopBook::value);
	ClassDB::bind_static_method("CoopBook", D_METHOD("flush", "record", "oid", "t", "now"), &CoopBook::flush);
	ClassDB::bind_static_method("CoopBook", D_METHOD("value_seen", "record", "oid", "hp", "now", "wall", "low_view"), &CoopBook::value_seen);
	ClassDB::bind_static_method("CoopBook", D_METHOD("flush_seen", "record", "oid", "t", "now", "low_view"), &CoopBook::flush_seen);
	ClassDB::bind_static_method("CoopBook", D_METHOD("books_ok", "record"), &CoopBook::books_ok);
	ClassDB::bind_static_method("CoopBook", D_METHOD("low_view", "record", "states", "locations"), &CoopBook::low_view);
	ClassDB::bind_static_method("CoopBook", D_METHOD("begin", "record", "now", "low_view"), &CoopBook::begin);
	ClassDB::bind_static_method("CoopBook", D_METHOD("end", "record", "out", "corner"), &CoopBook::end);
	ClassDB::bind_static_method("CoopBook", D_METHOD("arrivals", "record", "key", "in_world", "locations"), &CoopBook::arrivals);
	ClassDB::bind_static_method("CoopBook", D_METHOD("published", "record", "objects"), &CoopBook::published);
	ClassDB::bind_static_method("CoopBook", D_METHOD("client", "record", "cs", "expected", "observed", "credit_lows", "now"), &CoopBook::client);
}
