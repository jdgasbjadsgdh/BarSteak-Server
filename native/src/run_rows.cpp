#include "run_rows.h"

#include "coop_book.h"
#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector2i.hpp>

using namespace godot;
using namespace script_values;

namespace run_rows {

constexpr int64_t GATE_HP = 1;
constexpr int64_t REFUSED_MS = 500;

bool has_num(const Dictionary &d, const char *key) { return d.has(key) && num_ok(d[key]); }
bool has_dict(const Dictionary &d, const char *key) { return d.has(key) && d[key].get_type() == Variant::DICTIONARY; }
bool dict_or_absent(const Dictionary &d, const char *key) { return !d.has(key) || d[key].get_type() == Variant::DICTIONARY; }
bool num_or_absent(const Dictionary &d, const char *key) { return !d.has(key) || num_ok(d[key]); }
bool bool_or_absent(const Dictionary &d, const char *key) { return !d.has(key) || bool_ok(d[key]); }
int64_t I(const Variant &v) { return as_int(v); }
// record.get(key, {}): a book, made (unattached) when absent
Dictionary book(const Dictionary &record, const char *key) {
	return record.has(key) ? Dictionary(record[key]) : Dictionary();
}

struct Ctx {
	Dictionary record;
	Dictionary pools;
	bool coop = false, solo = false, kernel_events = true, live_laws = false;
	Dictionary hidden_vids, counter_vids, death_zero;
	int64_t now = 0, wall = 0, low_view = -1;
	Array events;
};

// _rearm
void rearm(Dictionary record, int64_t oid) {
	Dictionary r = book(record, "rearm");
	r[oid] = true;
	record["rearm"] = r;
}

// _refused: an encounter-owned object whose credited hit was refused (its
// hit points not lowered by its encounter within REFUSED_MS) gets them back
void refused(Ctx &c, int64_t oid, Dictionary props, Dictionary meta) {
	if (!meta.has("credited_at") || !meta.has("encounter_hp")) return;
	const int64_t own = I(meta["encounter_hp"]);
	const int64_t hp = I(props.get("hitpoints", own));
	if (hp >= own || I(props.get("removetype", (int64_t)1)) != 0) {
		meta.erase("credited_at");
		return;
	}
	if (c.now - I(meta["credited_at"]) < REFUSED_MS) return;
	meta.erase("credited_at");
	props["hitpoints"] = own;
	book(c.record, "own_credit").erase(oid);
	rearm(c.record, oid);
	c.events.append(String("RETAIL_HP_REFUSED ") + String(c.record.get("key", String())) + String(" ") + num(oid) + String(" ") + num(hp) +
			String(" -> ") + num(own));
}

// _coop_value, with the clients' view read once
int64_t coop_value(Ctx &c, int64_t oid, int64_t hp) {
	const Variant v = CoopBook::value_core(c.record, oid, hp, c.now, c.wall, &c.low_view);
	return v.get_type() == Variant::NIL ? hp : I(v);
}

int64_t next_revision(Dictionary record) {
	record["gate_revision"] = I(record.get("gate_revision", (int64_t)0)) + 1;
	return I(record["gate_revision"]);
}

// _floor_max: an invulnerable floor's own maximum, below its revision
void floor_max(Ctx &c, int64_t oid, Dictionary row) {
	Dictionary floors = book(c.record, "floors");
	if (!floors.has(oid)) {
		const int64_t revision = next_revision(c.record);
		const int64_t own_max = I(row.get("maxhitpoints", (int64_t)0));
		floors[oid] = own_max > 1000 + revision && I(row["hitpoints"]) >= GATE_HP ? own_max - revision : (int64_t)0;
		c.record["floors"] = floors;
	}
	book(c.record, "ungated").erase(oid);
	if (I(floors[oid]) > 0) row["maxhitpoints"] = I(floors[oid]);
}

// _gate: the gate's pool entry, kept while unspent
Dictionary gate(Ctx &c, int64_t oid, int64_t own_max) {
	Dictionary entry = c.pools.has(oid) ? Dictionary(c.pools[oid]) : Dictionary();
	book(c.record, "ungated").erase(oid);
	book(c.record, "floors").erase(oid);
	const bool was = Variant(entry.get("gate", false)).booleanize();
	if (!was || I(entry["low"]) < I(entry["base"])) {
		const int64_t base = was && I(entry["base"]) == GATE_HP ? GATE_HP + 1 : GATE_HP;
		const int64_t revision = next_revision(c.record);
		const int64_t max_hp = own_max > 1000 + revision ? own_max - revision : GATE_HP + revision;
		entry = Dictionary();
		entry["gate"] = true;
		entry["base"] = base;
		entry["low"] = base;
		entry["revision"] = revision;
		entry["seq"] = I(c.record.get("pub_seq", (int64_t)0));
		entry["max"] = max_hp;
	}
	Dictionary(c.record["damage_pools"])[oid] = entry;
	return entry;
}

// _ungated_max: an object past its gate keeps a maximum above its hit points
void ungated_max(Ctx &c, int64_t oid, Dictionary row) {
	Dictionary ungated = book(c.record, "ungated");
	const Dictionary previous = c.pools.has(oid) ? Dictionary(c.pools[oid]) : Dictionary();
	const bool was_gate = Variant(previous.get("gate", false)).booleanize() || book(c.record, "floors").has(oid);
	book(c.record, "floors").erase(oid);
	if (!was_gate && !ungated.has(oid)) return;
	if (row.has("maxhitpoints") && !ungated.has(oid)) return; // its own
	const int64_t hp = I(row["hitpoints"]);
	if (was_gate || hp > I(ungated.get(oid, (int64_t)0))) {
		const int64_t revision = next_revision(c.record);
		ungated[oid] = hp + revision;
		c.record["ungated"] = ungated;
	}
	row["maxhitpoints"] = I(ungated[oid]);
}

// _pool_gated
void pool_gated(Ctx &c, int64_t oid, Dictionary row) {
	if (!row.has("hitpoints")) return;
	const int64_t hp = I(row["hitpoints"]);
	if (hp > GATE_HP) {
		ungated_max(c, oid, row);
		return;
	}
	if (hp == -1) return; // the protocol's "none" (SBPE skips it)
	if (I(row.get("ownertype", (int64_t)0)) == 1) return;
	if (row.has("removetype") && (I(row["removetype"]) & 1)) return;
	const bool placeholder = hp == 1 && I(row.get("maxhitpoints", (int64_t)1)) <= 1;
	const bool counter = I(row.get("removetype", (int64_t)1)) == 0;
	if (!(placeholder || counter)) return;
	if (Variant(row.get("invulnerable", false)).booleanize()) {
		floor_max(c, oid, row);
		return;
	}
	const Dictionary entry = gate(c, oid, I(row.get("maxhitpoints", (int64_t)0)));
	row["hitpoints"] = I(entry["base"]);
	row["maxhitpoints"] = I(entry["max"]);
}

// _refusing
void refusing_book(Ctx &c, int64_t oid, bool refusing) {
	Dictionary held = book(c.record, "refusing");
	if (refusing) {
		held[oid] = true;
		c.record["refusing"] = held;
		book(c.record, "own_credit").erase(oid);
		book(c.record, "rearm").erase(oid);
		return;
	}
	if (!held.has(oid)) return;
	held.erase(oid);
	Dictionary ends = book(c.record, "refusal_end");
	ends[oid] = I(c.record.get("pub_seq", (int64_t)0));
	c.record["refusal_end"] = ends;
	if (c.coop) Dictionary(c.record["coop_force"])[oid] = true;
	else rearm(c.record, oid);
}

// _unechoed: a solo player's own hits not sent back
int64_t unechoed(Ctx &c, int64_t oid, int64_t hp) {
	Dictionary own = book(c.record, "own_credit");
	int64_t value = hp;
	if (own.has(oid)) {
		const Array entry = own[oid];
		if (hp != I(entry[1])) {
			own.erase(oid); // hurt by something else, refilled, or its next stage
			if (hp > I(entry[1])) rearm(c.record, oid);
		} else {
			value = hp + I(entry[0]);
		}
	}
	Dictionary r = book(c.record, "rearm");
	if (r.has(oid)) {
		r.erase(oid);
		const Dictionary objects = book(c.record, "objects");
		const Variant last = objects.has(oid) ? Dictionary(objects[oid]).get("hitpoints", value - 1) : Variant(value - 1);
		if (value == I(last)) value += 1;
	}
	return value;
}

// _hide_hp
void hide_hp(Ctx &c, int64_t oid, Dictionary row, bool dead) {
	Dictionary(c.record["hidden"])[oid] = true;
	for (const char *k : { "refusing", "refusal_end", "floors", "ungated" }) book(c.record, k).erase(oid);
	const int64_t virtual_hp = I(book(c.record, "hidden_virtual").get(oid, GATE_HP));
	row["hitpoints"] = c.coop ? coop_value(c, oid, virtual_hp) : GATE_HP;
	row.erase("maxhitpoints");
	row["invulnerable"] = false;
	if (dead && c.death_zero.has(String(row.get("vid", String())))) row["hitpoints"] = (int64_t)0;
}

// _marker_flight (snap58): the Star Cathedral's marked summons fly their law
bool marker_flight(const Dictionary &law, const Dictionary &props) {
	if (String(props.get("vid", String())) != String("scboss.summonsb")) return false;
	const Variant to = law.get("to", Variant());
	return to.get_type() == Variant::DICTIONARY && I(Dictionary(to).get("dt", (int64_t)0)) >= 500;
}

// _live_law (snap58)
void live_law(Ctx &c, Dictionary laws, int64_t oid, const Dictionary &props, const Dictionary &meta, const Variant &law, Dictionary row) {
	const bool flown = law.get_type() == Variant::DICTIONARY && !Dictionary(law).is_empty() &&
			(!Dictionary(law).has("to") || marker_flight(law, props)) && !meta.has("placed");
	if (!laws.has(oid)) laws[oid] = flown && !book(c.record, "objects").has(oid);
	if (flown && Variant(laws[oid]).booleanize()) {
		row["move"] = law;
		return;
	}
	laws[oid] = false;
	row.erase("move");
}

// _client_law (snap58)
void client_law(Ctx &c, int64_t oid, const Dictionary &props, const Dictionary &meta, Dictionary row) {
	if (!c.kernel_events) {
		row.erase("move");
		return;
	}
	if (!c.record.has("client_laws")) c.record["client_laws"] = Dictionary();
	Dictionary laws = c.record["client_laws"];
	const Variant law = props.get("move", Variant());
	const Variant held = laws.get(oid, Variant());
	if (c.live_laws) {
		live_law(c, laws, oid, props, meta, law, row);
		return;
	}
	if (held.get_type() == Variant::DICTIONARY) {
		const Dictionary h = held;
		if (law.get_type() == Variant::DICTIONARY && UtilityFunctions::is_same(law, h["ref"]) && !meta.has("placed")) {
			row["move"] = h["law"];
			row["xmp"] = h["xmp"];
			row["ymp"] = h["ymp"];
			return;
		}
		laws[oid] = false;
	} else if (held.get_type() == Variant::NIL) {
		if (law.get_type() == Variant::DICTIONARY && (!Dictionary(law).has("to") || marker_flight(law, props)) && !Dictionary(law).is_empty() &&
				!meta.has("placed") && !book(c.record, "objects").has(oid)) {
			Dictionary h;
			h["ref"] = law;
			h["law"] = Dictionary(law).duplicate(true);
			h["xmp"] = row.get("xmp", (int64_t)0);
			h["ymp"] = row.get("ymp", (int64_t)0);
			laws[oid] = h;
			row["move"] = h["law"];
			return;
		}
		laws[oid] = false;
	}
	row.erase("move");
}

// every read below, before anything changes
bool well_formed(const Dictionary &record, const Dictionary &dynamic, const Dictionary &pools, const Dictionary &opts) {
	for (const char *k : { "coop", "solo", "kernel_events", "live_laws" })
		if (!bool_or_absent(opts, k)) return false;
	for (const char *k : { "hidden_vids", "counter_vids", "death_zero_vids" })
		if (!dict_or_absent(opts, k)) return false;
	for (const char *k : { "now", "wall", "low_view" })
		if (!num_or_absent(opts, k)) return false;
	if (!has_dict(record, "damage_pools") || !has_dict(record, "receivers") || !has_dict(record, "targets")) return false;
	for (const char *k : { "client_laws", "own_credit", "rearm", "refusing", "refusal_end", "floors", "ungated", "hidden_virtual", "objects" })
		if (!dict_or_absent(record, k)) return false;
	for (const char *k : { "gate_revision", "pub_seq" })
		if (!num_or_absent(record, k)) return false;
	if (!bool_or_absent(record, "hidden_mode")) return false;
	if (record.has("key") && !str_ok(record["key"])) return false;
	if (Variant(record.get("hidden_mode", false)).booleanize() && !has_dict(record, "hidden")) return false;
	for (const char *k : { "floors", "ungated", "hidden_virtual" }) {
		const Dictionary b = book(record, k);
		const Array v = b.values();
		for (int64_t i = 0; i < v.size(); ++i)
			if (!num_ok(v[i])) return false;
	}
	{
		const Array v = book(record, "own_credit").values();
		for (int64_t i = 0; i < v.size(); ++i) {
			if (v[i].get_type() != Variant::ARRAY || Array(v[i]).size() < 2 || !num_ok(Array(v[i])[0]) || !num_ok(Array(v[i])[1])) return false;
		}
	}
	{
		const Array v = book(record, "objects").values();
		for (int64_t i = 0; i < v.size(); ++i)
			if (v[i].get_type() != Variant::DICTIONARY || !num_or_absent(v[i], "hitpoints")) return false;
	}
	{
		const Array v = pools.values();
		for (int64_t i = 0; i < v.size(); ++i) {
			if (v[i].get_type() != Variant::DICTIONARY) return false;
			const Dictionary e = v[i];
			if (!bool_or_absent(e, "gate")) return false;
			if (Variant(e.get("gate", false)).booleanize() && (!has_num(e, "low") || !has_num(e, "base"))) return false;
		}
	}
	if (Variant(opts.get("coop", false)).booleanize() && !CoopBook::books_ok(record)) return false;
	const Array keys = dynamic.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		if (!num_ok(keys[i]) || dynamic[keys[i]].get_type() != Variant::DICTIONARY) return false;
		const Dictionary o = dynamic[keys[i]];
		if (!has_dict(o, "props") || !has_dict(o, "meta") || !bool_or_absent(o, "alive")) return false;
		const Dictionary props = o["props"], meta = o["meta"];
		for (const char *k : { "hitpoints", "maxhitpoints", "ownertype", "removetype", "interact", "xmp", "ymp", "wmp", "hmp" })
			if (!num_or_absent(props, k)) return false;
		if (!bool_or_absent(props, "invulnerable")) return false;
		if (props.has("vid") && !str_ok(props["vid"])) return false;
		if (!bool_or_absent(meta, "refusing") || !num_or_absent(meta, "encounter_hp") || !num_or_absent(meta, "credited_at")) return false;
	}
	return true;
}

} // namespace run_rows

using namespace run_rows;

Variant RunRows::object_rows(Dictionary record, const Dictionary &dynamic, Dictionary out, const Dictionary &pools, const Dictionary &opts) {
	if (!well_formed(record, dynamic, pools, opts)) return Variant();
	Ctx c;
	c.record = record;
	c.pools = pools;
	c.coop = Variant(opts.get("coop", false)).booleanize();
	c.solo = Variant(opts.get("solo", false)).booleanize();
	c.kernel_events = Variant(opts.get("kernel_events", true)).booleanize();
	c.live_laws = Variant(opts.get("live_laws", false)).booleanize();
	c.hidden_vids = opts.get("hidden_vids", Dictionary());
	c.counter_vids = opts.get("counter_vids", Dictionary());
	c.death_zero = opts.get("death_zero_vids", Dictionary());
	c.now = I(opts.get("now", (int64_t)0));
	c.wall = I(opts.get("wall", (int64_t)0));
	c.low_view = I(opts.get("low_view", (int64_t)-1));
	// the client laws of objects no longer here go
	if (record.has("client_laws")) {
		Dictionary laws = record["client_laws"];
		const Array held = laws.keys();
		for (int64_t i = 0; i < held.size(); ++i)
			if (!dynamic.has(held[i])) laws.erase(held[i]);
	}
	const bool hidden_mode = Variant(record.get("hidden_mode", false)).booleanize();
	const Array keys = dynamic.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Dictionary object = dynamic[keys[i]];
		if (!Variant(object.get("alive", true)).booleanize()) continue;
		const int64_t oid = I(keys[i]);
		Dictionary props = object["props"];
		Dictionary meta = object["meta"];
		bool refusing = Variant(meta.get("refusing", false)).booleanize();
		const String vid = props.get("vid", String());
		const bool hide = hidden_mode && props.has("hitpoints") &&
				(c.hidden_vids.has(vid) || (c.counter_vids.has(vid) && I(props.get("removetype", (int64_t)1)) == 0));
		if (hide) refusing = false;
		if (!refusing && !hide) refused(c, oid, props, meta);
		Dictionary row = props.duplicate(true);
		out[oid] = row;
		if (row.has("hitpoints") && I(row.get("ownertype", (int64_t)0)) != 1) row["boundsworld"] = false;
		if (hide) {
			hide_hp(c, oid, row, meta.has("encounter_hp") && I(meta["encounter_hp"]) == 0);
		} else {
			if (refusing) {
				if (row.has("hitpoints")) floor_max(c, oid, row);
			} else if (!(meta.has("encounter_hp") && I(meta["encounter_hp"]) > GATE_HP && I(row.get("hitpoints", GATE_HP + 1)) <= GATE_HP)) {
				pool_gated(c, oid, row);
			}
			refusing_book(c, oid, refusing);
			const Dictionary pools_now = record["damage_pools"];
			if (c.coop) {
				if (I(props.get("hitpoints", (int64_t)0)) > 0 && I(row.get("ownertype", (int64_t)0)) != 1 && !pools_now.has(oid))
					row["hitpoints"] = coop_value(c, oid, I(props["hitpoints"]));
			} else if (c.solo && (book(record, "own_credit").has(oid) || book(record, "rearm").has(oid)) && row.has("hitpoints") && !pools_now.has(oid)) {
				row["hitpoints"] = unechoed(c, oid, I(props.get("hitpoints", (int64_t)0)));
			}
			if (refusing && row.has("hitpoints")) {
				const Dictionary objects = book(record, "objects");
				row["hitpoints"] = objects.has(oid) ? I(Dictionary(objects[oid]).get("hitpoints", row["hitpoints"])) : I(row["hitpoints"]);
			}
		}
		// a held kernel shot (retail_player.gd shield_row): no art, no harm
		if (meta.has("retail_shield_at")) {
			row["draw"] = false;
			if (row.has("damage")) row["damage"] = (int64_t)0;
			if (row.has("hitboxdamage")) row["hitboxdamage"] = (int64_t)0;
		}
		client_law(c, oid, props, meta, row);
		row.erase("interactlabel");
		Dictionary receivers = record["receivers"];
		receivers[oid] = object;
		if (I(props.get("interact", (int64_t)0)) > 0) {
			// WorldObject.rect_logical: its mp box over 512
			const Vector2i at((int32_t)I(props.get("xmp", (int64_t)0)), (int32_t)I(props.get("ymp", (int64_t)0)));
			const Vector2i size((int32_t)I(props.get("wmp", (int64_t)0)), (int32_t)I(props.get("hmp", (int64_t)0)));
			Dictionary target;
			target["box"] = Rect2(Vector2(at) / (real_t)512.0, Vector2(size) / (real_t)512.0);
			target["node"] = object;
			Dictionary targets = record["targets"];
			targets[oid] = target;
		}
	}
	return c.events;
}

void RunRows::keep_target_boxes(Dictionary record, int64_t now, int64_t history_ms) {
	// each published target's box over time: [first ms, last ms, box] while
	// it stays put, a new entry when it moves; kept history_ms
	const int64_t at = I(record.get("targets_at", now));
	Dictionary kept = book(record, "target_boxes");
	const Dictionary targets = book(record, "targets");
	const Array oids = targets.keys();
	for (int64_t i = 0; i < oids.size(); ++i) {
		const Rect2 box = Dictionary(targets[oids[i]])["box"];
		Array list = kept.has(oids[i]) ? Array(kept[oids[i]]) : Array();
		if (!list.is_empty() && Rect2(Array(list[list.size() - 1])[2]) == box) {
			Array last = list[list.size() - 1];
			last[1] = at;
		} else {
			list.append(Array::make(at, at, box));
		}
		kept[oids[i]] = list;
	}
	const Array keys = kept.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		Array list = kept[keys[i]];
		while (!list.is_empty() && I(Array(list[0])[1]) < now - history_ms) list.pop_front();
		if (list.is_empty()) kept.erase(keys[i]);
	}
	record["target_boxes"] = kept;
}

void RunRows::press_targets_begin(Dictionary record, int64_t now) {
	// _objects: _keep_target_boxes(record), then the targets made anew
	keep_target_boxes(record, now, PRESS_HISTORY_MS);
	record["targets"] = Dictionary();
	record["targets_at"] = now;
}

void RunRows::press_target(Dictionary record, int64_t oid, const Dictionary &props) {
	// _object_rows_script: if object.props.interact > 0, record.targets[oid] =
	// {"box": object.rect_logical(), "node": object}
	if (I(props.get("interact", (int64_t)0)) <= 0) return;
	const Vector2i at((int32_t)I(props.get("xmp", (int64_t)0)), (int32_t)I(props.get("ymp", (int64_t)0)));
	const Vector2i size((int32_t)I(props.get("wmp", (int64_t)0)), (int32_t)I(props.get("hmp", (int64_t)0)));
	Dictionary node;
	node["props"] = props;
	Dictionary target;
	target["box"] = Rect2(Vector2(at) / (real_t)512.0, Vector2(size) / (real_t)512.0);
	target["node"] = node;
	if (!has_dict(record, "targets")) record["targets"] = Dictionary();
	Dictionary targets = record["targets"];
	targets[oid] = target;
}

void RunRows::static_rows(Dictionary record, Dictionary out, const Array &objects, const Dictionary &dynamic, const Dictionary &dynamic_ids, bool host) {
	// only static terrain survives here with a host; live objects come from the encounter
	for (int64_t i = 0; i < objects.size(); ++i) {
		const Array row = objects[i];
		const int64_t oid = I(row[0]);
		if (dynamic.has(oid)) continue;
		if (host && dynamic_ids.has(oid)) continue;
		const Dictionary props = row[1];
		if (host && I(props.get("terraintype", (int64_t)0)) == 0) continue;
		// _static_row: its published copy, made again when the data row is another
		if (!record.has("static_rows")) record["static_rows"] = Dictionary();
		Dictionary copies = record["static_rows"];
		Array cached = copies.has(oid) ? Array(copies[oid]) : Array();
		if (cached.is_empty() || !UtilityFunctions::is_same(cached[0], props)) {
			cached = Array::make(props, props.duplicate(true));
			copies[oid] = cached;
		}
		out[oid] = cached[1];
	}
}

void RunRows::finish_books(Dictionary record, Dictionary out, const Vector2 &corner) {
	// the first publication of each object with hit points, and the one that
	// last changed its published value: a reply's view shows which it has
	const int64_t seq = I(record.get("pub_seq", (int64_t)0));
	Dictionary first_seq = book(record, "first_seq");
	Dictionary value_seq = book(record, "value_seq");
	const Dictionary last = book(record, "objects");
	const Array oids = out.keys();
	for (int64_t i = 0; i < oids.size(); ++i) {
		const Dictionary row = out[oids[i]];
		if (!row.has("hitpoints")) continue;
		if (!first_seq.has(oids[i])) first_seq[oids[i]] = seq;
		const Variant was = last.has(oids[i]) ? Dictionary(last[oids[i]]).get("hitpoints", (int64_t)-2147483648LL) : Variant((int64_t)-2147483648LL);
		if (I(was) != I(row["hitpoints"])) value_seq[oids[i]] = seq;
	}
	const Array firsts = first_seq.keys();
	for (int64_t i = 0; i < firsts.size(); ++i) {
		if (out.has(firsts[i])) continue;
		first_seq.erase(firsts[i]);
		value_seq.erase(firsts[i]);
	}
	record["first_seq"] = first_seq;
	record["value_seq"] = value_seq;
	// the publication number (_gate_beacon: no size, well outside the map)
	if (!record.has("gate_at")) record["gate_at"] = corner - Vector2(4100, 4100);
	const Vector2 at = record["gate_at"];
	Dictionary beacon;
	beacon["xmp"] = UtilityFunctions::roundi((double)at.x * 512.0);
	beacon["ymp"] = UtilityFunctions::roundi((double)at.y * 512.0);
	beacon["wmp"] = (int64_t)0;
	beacon["hmp"] = (int64_t)0;
	beacon["draw"] = false;
	beacon["ownertype"] = (int64_t)1;
	beacon["hitpoints"] = seq;
	beacon["removetype"] = (int64_t)0;
	beacon["boundsworld"] = false;
	beacon["invulnerable"] = true;
	out[(int64_t)1999997] = beacon;
	// the books of objects no longer published
	for (const char *k : { "ungated", "floors", "refusing", "refusal_end" }) {
		Dictionary b = book(record, k);
		const Array keys = b.keys();
		for (int64_t i = 0; i < keys.size(); ++i)
			if (!out.has(keys[i])) b.erase(keys[i]);
	}
}

void RunRows::hit_sounds(Dictionary out, const Dictionary &table, const Array &silent) {
	// enemies whose hit sound the client takes from soundprefix
	const Array oids = out.keys();
	for (int64_t i = 0; i < oids.size(); ++i) {
		const Variant row_v = out[oids[i]];
		if (row_v.get_type() != Variant::DICTIONARY) continue;
		Dictionary row = row_v;
		const String vid = row.get("vid", String());
		if (!table.has(vid)) continue;
		if (!row.has("hitpoints") || I(row.get("ownertype", (int64_t)0)) != 2) continue;
		const String own = row.get("soundprefix", String());
		if (own.is_empty() || silent.has(own)) row["soundprefix"] = table[vid];
	}
}

void RunRows::_bind_methods() {
	ClassDB::bind_static_method("RunRows", D_METHOD("object_rows", "record", "dynamic", "out", "pools", "opts"), &RunRows::object_rows);
	ClassDB::bind_static_method("RunRows", D_METHOD("keep_target_boxes", "record", "now", "history_ms"), &RunRows::keep_target_boxes);
	ClassDB::bind_static_method("RunRows", D_METHOD("static_rows", "record", "out", "objects", "dynamic", "dynamic_ids", "host"), &RunRows::static_rows);
	ClassDB::bind_static_method("RunRows", D_METHOD("finish_books", "record", "out", "corner"), &RunRows::finish_books);
	ClassDB::bind_static_method("RunRows", D_METHOD("hit_sounds", "out", "table", "silent"), &RunRows::hit_sounds);
}
