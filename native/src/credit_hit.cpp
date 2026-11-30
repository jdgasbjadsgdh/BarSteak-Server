#include "credit_hit.h"

#include "mission_rewards.h"
#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cstdlib>

using namespace godot;
using namespace script_values;

namespace credit_hit {

constexpr int64_t GATE_HP = 1;
constexpr int64_t COOP_UNSENT = (int64_t)1 << 60;
constexpr int64_t DUMMY_REBASE = 100000000;
constexpr int64_t EXTRA_X = 16, EXTRA_Y = -16; // EXTRA_HIT_OFFSET

bool has_num(const Dictionary &d, const char *key) { return d.has(key) && num_ok(d[key]); }
bool num_or_absent(const Dictionary &d, const char *key) { return !d.has(key) || num_ok(d[key]); }
bool dict_or_absent(const Dictionary &d, const char *key) { return !d.has(key) || d[key].get_type() == Variant::DICTIONARY; }
bool is_dict(const Variant &v) { return v.get_type() == Variant::DICTIONARY; }
Dictionary book(const Dictionary &d, const char *key) { return d.has(key) ? Dictionary(d[key]) : Dictionary(); }
int64_t I(const Variant &v) { return as_int(v); }
// `d.key = v`: an existing key keeps its spelling, a new one is a StringName
void put(Dictionary d, const char *key, const Variant &v) {
	const String k(key);
	if (d.has(k)) d[k] = v;
	else d[StringName(k)] = v;
}

struct Pre {
	int64_t extra = 0;
	bool kill_pending = false, past_zero = false, credit_local = false;
};

// _credit_hit's first lines, for every receiver (read only but credit_lows)
Pre prelude(const Dictionary &cx, int64_t oid, const Dictionary &after, int64_t remaining, int64_t fresh, bool by_view) {
	Pre p;
	const Dictionary record = cx["record"];
	const Dictionary kick = cx["kick"];
	const Dictionary hidden_now = cx["hidden_now"];
	// Extra Hit: the credited damage N more times (a damage pool, a gate and
	// a hidden-HP boss get none); the client's own copy is lowered by its
	// numbers, so the low it reports next is set here
	if (I(kick["extra_hit"]) > 0 && !book(record, "damage_pools").has(oid) && !hidden_now.has(oid)) {
		p.extra = fresh * I(kick["extra_hit"]);
		if (!by_view) {
			Array low = Dictionary(cx["credit_lows"])[oid];
			low[0] = remaining - p.extra;
		}
	}
	p.kill_pending = remaining <= 0 && remaining + fresh > 0;
	p.past_zero = remaining < 0 && !hidden_now.has(oid);
	p.credit_local = after.is_empty() || remaining <= 0;
	return p;
}

bool prelude_ok(const Dictionary &cx, int64_t oid, bool by_view) {
	for (const char *k : { "record", "kick", "hidden_now", "credit_lows", "mission_damage" })
		if (!cx.has(k) || !is_dict(cx[k])) return false;
	if (!cx.has("extra_numbers") || cx["extra_numbers"].get_type() != Variant::ARRAY) return false;
	if (!cx.has("id") || !num_ok(cx["id"])) return false;
	for (const char *k : { "population", "now", "wall" })
		if (!num_or_absent(cx, k)) return false;
	if (cx.has("below_zero_credit") && !bool_ok(cx["below_zero_credit"])) return false;
	const Dictionary record = cx["record"];
	for (const char *k : { "damage_pools", "own_credit", "rearm", "hidden_virtual", "coop_track" })
		if (!dict_or_absent(record, k)) return false;
	if (record.has("tally") && !str_ok(record["tally"])) return false;
	if (record.has("key") && !str_ok(record["key"])) return false;
	if (record.has("hidden_mode") && !bool_ok(record["hidden_mode"])) return false;
	const Dictionary kick = cx["kick"];
	if (!has_num(kick, "extra_hit")) return false;
	if (I(kick["extra_hit"]) > 0 && !by_view) {
		const Dictionary lows = cx["credit_lows"];
		if (!lows.has(oid) || lows[oid].get_type() != Variant::ARRAY || Array(lows[oid]).is_empty()) return false;
	}
	// The same tests on the values in place (compat Dictionary::bs_for_each),
	// not on copies from values(), and once per state reply: this runs for
	// every hit of every reply (twice: hit and after), and own_credit holds
	// every object the player has hit and that is gone without a refusal.
	// MEASURED 2026-11-28 (tools/wire_replay.cpp, the 20-client workload):
	// own_credit reached 6,601 entries in lab_mid and 3,432 in tl_run@mid
	// after 30 s; prelude_ok was 28% of the main thread in the live load.
	// Within one reply (one cx: play_rules credit_loop's) the books only get
	// well-formed writes (own_credit: two-int entries; hidden_credit: ints;
	// erases; CreditRules' fresh empty book), so books that passed keep
	// passing while they are the same dictionaries; another reply's cx, or a
	// book replaced since, is tested again. INFERRED from those writers.
	// BARSTEAK_CREDIT_BOOKS_VERIFY=1 tests every call anyway and logs a
	// reuse the test would have refused.
	// (an absent book is a new empty one each time: book(); it matches an
	// absent one)
	struct BooksPassed {
		Dictionary cx, own, hidden; // held: a later cx cannot take this one's address
		bool own_present = false, hidden_present = false, valid = false;
	};
	static thread_local BooksPassed passed;
	static const bool verify = std::getenv("BARSTEAK_CREDIT_BOOKS_VERIFY") != nullptr;
	const bool own_present = record.has("own_credit"), hidden_present = record.has("hidden_virtual");
	const Dictionary own = book(record, "own_credit"), hidden = book(record, "hidden_virtual");
	const bool reuse = passed.valid && passed.cx.bs_same(cx) && passed.own_present == own_present && passed.hidden_present == hidden_present &&
			(!own_present || passed.own.bs_same(own)) && (!hidden_present || passed.hidden.bs_same(hidden));
	if (!reuse || verify) {
		bool books_ok = true;
		own.bs_for_each([&books_ok](const Variant &, const Variant &value) {
			if (!books_ok) return;
			const Array *entry = value.bs_get_if<Array>();
			if (entry == nullptr || entry->size() < 2 || !num_ok((*entry)[0]) || !num_ok((*entry)[1])) books_ok = false;
		});
		hidden.bs_for_each([&books_ok](const Variant &, const Variant &value) {
			if (books_ok && !num_ok(value)) books_ok = false;
		});
		if (reuse && !books_ok) {
			static int64_t told = 0;
			if (++told <= 5) UtilityFunctions::print("CREDIT_BOOKS_REUSE_REFUSED ", record.get("key", String()), " ", oid);
		}
		if (!books_ok) {
			passed = BooksPassed();
			return false;
		}
		if (!reuse) passed = BooksPassed{ cx, own, hidden, own_present, hidden_present, true };
	}
	const Dictionary pools = book(record, "damage_pools");
	if (pools.has(oid) && (!is_dict(pools[oid]) || (!Dictionary(pools[oid]).is_empty() && !has_num(pools[oid], "low")))) return false;
	return true;
}

// _tally_damage (MissionRewards.tally, as the script calls it natively)
void tally(const Dictionary &cx, int64_t amount) {
	const Dictionary record = cx["record"];
	MissionRewards::tally(cx["mission_damage"], String(record.get("tally", String())), I(cx.get("id", (int64_t)0)), amount);
}

// _rearm
void rearm(Dictionary record, int64_t oid) {
	Dictionary r = book(record, "rearm");
	r[oid] = true;
	record["rearm"] = r;
}

// _own_credit: a solo player's own hits, not sent back (_unechoed)
void own_credit(const Dictionary &cx, int64_t oid, int64_t before, int64_t after) {
	Dictionary record = cx["record"];
	const int64_t drop = before - (after > 0 ? after : 0);
	if (drop <= 0 || I(cx.get("population", (int64_t)0)) != 1) return;
	Dictionary own = book(record, "own_credit");
	Array entry = own.has(oid) ? Array(own[oid]) : Array::make((int64_t)0, before);
	if (I(entry[1]) != before) {
		if (before > I(entry[1])) rearm(record, oid);
		entry = Array::make((int64_t)0, before);
	}
	entry[0] = I(entry[0]) + drop;
	entry[1] = after > 0 ? after : (int64_t)0;
	own[oid] = entry;
	record["own_credit"] = own;
}

// _hidden_credit
void hidden_credit(const Dictionary &cx, int64_t oid, int64_t dealt) {
	Dictionary record = cx["record"];
	Dictionary virtuals = book(record, "hidden_virtual");
	virtuals[oid] = I(virtuals.get(oid, GATE_HP)) - (dealt > 0 ? dealt : 0);
	record["hidden_virtual"] = virtuals;
}

// _extra_number: an extra hit's damage number, marked as the player's own
Dictionary extra_number(int64_t oid, const Dictionary &props, int64_t amount) {
	Dictionary damage;
	damage["ownerid"] = (int64_t)1;
	damage["objid"] = oid;
	damage["val"] = amount;
	damage["x"] = EXTRA_X;
	damage["y"] = -(I(props.get("hmp", (int64_t)0)) >> 9) + EXTRA_Y;
	damage["damagefxvid"] = String("barsteak.ownhit");
	Dictionary row;
	row["offset"] = (int64_t)1;
	row["damage"] = damage;
	return row;
}

bool object_ok(const Dictionary &object) {
	if (!object.has("props") || !is_dict(object["props"]) || !object.has("meta") || !is_dict(object["meta"])) return false;
	if (object.has("alive") && !bool_ok(object["alive"])) return false;
	if (object.has("host") && !bool_ok(object["host"])) return false;
	const Dictionary props = object["props"], meta = object["meta"];
	for (const char *k : { "hitpoints", "removetype" })
		if (!num_or_absent(props, k)) return false;
	for (const char *k : { "encounter_hp", "hp_answers", "hp_pending", "credited_at" })
		if (!num_or_absent(meta, k)) return false;
	return true;
}

} // namespace credit_hit

using namespace credit_hit;

Variant CreditHit::hit(const Dictionary &cx, int64_t oid, Dictionary object, const Dictionary &before, const Dictionary &after, int64_t hp,
		int64_t remaining, int64_t fresh, bool by_view) {
	if (!prelude_ok(cx, oid, by_view) || !object_ok(object) || !num_or_absent(before, "hmp")) return Variant();
	const Pre p = prelude(cx, oid, after, remaining, fresh, by_view);
	Dictionary record = cx["record"];
	const Dictionary hidden_now = cx["hidden_now"];
	Dictionary props = object["props"];
	Dictionary meta = object["meta"];
	const bool host = Variant(object.get("host", false)).booleanize();
	Dictionary out;
	out["kill_pending"] = p.kill_pending;
	out["credit_local"] = p.credit_local;
	out["on_damage"] = (int64_t)-1;
	out["then"] = false;
	const int64_t dealt = fresh + p.extra;
	const Dictionary pools = book(record, "damage_pools");
	Dictionary pool = pools.has(oid) ? Dictionary(pools[oid]) : Dictionary();
	if (!pool.is_empty()) {
		// the client's pool only falls: `fresh` is what it lost since its last credit
		if (!after.has("hitpoints_")) return out;
		const int64_t low = I(pool["low"]);
		put(pool, "low", low < remaining ? low : remaining);
		tally(cx, dealt);
		// removetype 0: the encounter owns this object's life (a gated boss)
		if (I(props.get("removetype", (int64_t)1)) == 0) {
			if (host) out["on_damage"] = dealt;
			return out;
		}
	}
	const int64_t object_hp = I(props.get("hitpoints", hp));
	if (pool.is_empty()) {
		const int64_t capped = dealt < (object_hp > 0 ? object_hp : 0) ? dealt : (object_hp > 0 ? object_hp : 0);
		tally(cx, p.past_zero || (by_view && !after.has("hitpoints_")) ? capped : dealt);
	}
	const bool below_zero = Variant(cx.get("below_zero_credit", true)).booleanize() && Variant(record.get("hidden_mode", false)).booleanize();
	const int64_t floor_hp =
			below_zero && I(props.get("removetype", (int64_t)1)) == 0 && meta.has("encounter_hp") ? (object_hp < 1 ? object_hp : (int64_t)1) : (int64_t)0;
	props["hitpoints"] = object_hp - dealt > floor_hp ? object_hp - dealt : floor_hp;
	if (!below_zero) meta["credited_at"] = I(cx.get("now", (int64_t)0)); // _refused
	else if (meta.has("credited_at")) meta.erase("credited_at");
	const bool hidden_hp = hidden_now.has(oid);
	if (hidden_hp) hidden_credit(cx, oid, dealt);
	else if (!by_view && !below_zero) own_credit(cx, oid, object_hp, I(props["hitpoints"]));
	Dictionary pending;
	pending["object_hp"] = object_hp;
	pending["dealt"] = dealt;
	pending["fresh"] = fresh;
	pending["extra"] = p.extra;
	pending["below_zero"] = below_zero;
	pending["hidden_hp"] = hidden_hp;
	pending["answers"] = I(meta.get("hp_answers", (int64_t)0));
	pending["kill_pending"] = p.kill_pending;
	if (host) out["on_damage"] = dealt;
	out["then"] = true;
	out["pending"] = pending;
	return out;
}

Variant CreditHit::after(const Dictionary &cx, int64_t oid, Dictionary object, const Dictionary &before, const Dictionary &pending,
		const Dictionary &own_state, bool late, bool by_view) {
	if (!prelude_ok(cx, oid, true) || !object_ok(object) || !num_or_absent(before, "hmp")) return Variant();
	for (const char *k : { "object_hp", "dealt", "fresh", "extra", "answers" })
		if (!has_num(pending, k)) return Variant();
	Dictionary record = cx["record"];
	Dictionary props = object["props"];
	Dictionary meta = object["meta"];
	if (!props.has("hitpoints")) return Variant();
	if (by_view) {
		// the co-op credit's books (_coop_credit, _coop_extra)
		if (!own_state.has("own") || own_state["own"].get_type() != Variant::ARRAY || !record.has("coop_track")) return Variant();
		const Dictionary track = book(record, "coop_track");
		if (track.has(oid)) {
			if (!is_dict(track[oid])) return Variant();
			const Dictionary t = track[oid];
			if (!t.is_empty() && (!has_num(t, "hp") || !t.has("pend") || t["pend"].get_type() != Variant::ARRAY)) return Variant();
		}
	}
	const int64_t object_hp = I(pending["object_hp"]), dealt = I(pending["dealt"]), fresh = I(pending["fresh"]), extra = I(pending["extra"]);
	const bool below_zero = Variant(pending.get("below_zero", false)).booleanize(), hidden_hp = Variant(pending.get("hidden_hp", false)).booleanize();
	const bool host = Variant(object.get("host", false)).booleanize();
	const bool alive = Variant(object.get("alive", true)).booleanize();
	bool kill = false;
	// an encounter that answers a step later (a native kernel): its answer is
	// held below by this credit until it holds it (WorldHost.hp_answer)
	if (host && alive && meta.has("encounter_hp") && I(meta.get("hp_answers", (int64_t)0)) == I(pending["answers"]))
		meta["hp_pending"] = I(meta.get("hp_pending", (int64_t)0)) + dealt;
	// below 0: after the encounter's answer, so a floor it keeps is no rise sent back
	if (below_zero && !hidden_hp && !by_view) own_credit(cx, oid, object_hp, I(props.get("hitpoints", (int64_t)0)));
	const int64_t lost = hidden_hp ? dealt : object_hp - I(props.get("hitpoints", (int64_t)0));
	int64_t extra_lost = lost - fresh < extra ? lost - fresh : extra;
	if (extra_lost < 0) extra_lost = 0;
	if (by_view) {
		const int64_t wall = I(cx.get("wall", (int64_t)0));
		const int64_t id = I(cx.get("id", (int64_t)0));
		Dictionary track = book(record, "coop_track");
		Dictionary t = track.has(oid) ? Dictionary(track[oid]) : Dictionary();
		if (!t.is_empty()) {
			// _coop_credit: what the client dealt, held for its view
			int64_t taken = lost - extra_lost;
			if (taken < 0) taken = 0;
			put(t, "hp", I(t["hp"]) - taken);
			const Array entry = Array::make(COOP_UNSENT, fresh, late ? (int64_t)0 : taken);
			Array(own_state["own"]).append(entry);
			Array(t["pend"]).append(Array::make(late ? (int64_t)0 : id, taken, late ? Variant() : Variant(entry), wall));
		}
		if (extra_lost > 0 && !t.is_empty()) {
			// _coop_extra: an extra hit and who dealt it (_extra_number)
			put(t, "hp", I(t["hp"]) - extra_lost);
			Array(t["pend"]).append(Array::make((int64_t)0, extra_lost, Variant(), wall, id));
		}
		if (I(props["hitpoints"]) <= 0) kill = true;
	} else if (extra_lost > 0) {
		Array(cx["extra_numbers"]).append(extra_number(oid, before, extra_lost));
	}
	Dictionary out;
	out["kill_pending"] = kill || Variant(pending.get("kill_pending", false)).booleanize();
	out["remove"] = I(props["hitpoints"]) <= 0 && (I(props.get("removetype", (int64_t)1)) & 1);
	return out;
}

Variant CreditHit::dummy(const Dictionary &cx, int64_t oid, const Dictionary &before, const Dictionary &after, int64_t hp, int64_t remaining,
		int64_t fresh, bool by_view, Dictionary lows) {
	if (!prelude_ok(cx, oid, by_view) || !num_or_absent(before, "hmp") || !num_ok(lows.get(oid, hp))) return Variant();
	const Pre p = prelude(cx, oid, after, remaining, fresh, by_view);
	Dictionary out;
	out["kill_pending"] = p.kill_pending;
	out["credit_local"] = p.credit_local;
	out["take_damage"] = (int64_t)-1;
	const Dictionary record = cx["record"];
	const Dictionary pools = book(record, "damage_pools");
	Dictionary stage_pool = pools.has(oid) ? Dictionary(pools[oid]) : Dictionary();
	if (!stage_pool.is_empty()) {
		// per client, as the WorldObject pools
		if (!after.has("hitpoints_")) return out;
		const int64_t low = I(stage_pool["low"]);
		put(stage_pool, "low", low < remaining ? low : remaining);
		tally(cx, fresh);
		out["take_damage"] = fresh;
		return out;
	}
	// the dummy's 500M HP is never reset: the drop below the lowest value
	// already credited (per client); a jump of DUMMY_REBASE or more is the
	// published value changing (snap58 _hide_dummy_hp), credit nothing
	const int64_t spent = I(lows.get(oid, hp)) - remaining;
	if ((spent < 0 ? -spent : spent) >= DUMMY_REBASE) {
		lows[oid] = remaining;
		return out;
	}
	if (spent <= 0) return out;
	lows[oid] = remaining - p.extra;
	out["take_damage"] = spent + p.extra;
	if (p.extra > 0) Array(cx["extra_numbers"]).append(extra_number(oid, before, p.extra));
	return out;
}

Variant CreditHit::absent(Dictionary object, int64_t hp, int64_t now) {
	if (!object_ok(object)) return Variant();
	Dictionary out;
	out["on_damage"] = (int64_t)-1;
	out["credited"] = false;
	if (!Variant(object.get("alive", true)).booleanize()) return out;
	// an enemy the client killed unseen (three absences and ABSENT_MS)
	Dictionary props = object["props"];
	Dictionary meta = object["meta"];
	props["hitpoints"] = (int64_t)0;
	meta["credited_at"] = now; // _refused
	if (Variant(object.get("host", false)).booleanize()) out["on_damage"] = hp;
	out["credited"] = true;
	return out;
}

bool CreditHit::absent_removes(const Dictionary &object) {
	if (!object_ok(object)) return false;
	return Variant(object.get("alive", true)).booleanize() && (I(Dictionary(object["props"]).get("removetype", (int64_t)1)) & 1);
}

Variant CreditHit::gate_hit(const Dictionary &cx, Dictionary object) {
	if (!prelude_ok(cx, 0, true) || !object_ok(object)) return Variant();
	tally(cx, GATE_HP);
	Dictionary out;
	out["on_damage"] = (int64_t)-1;
	out["then"] = false;
	if (!Variant(object.get("alive", true)).booleanize()) return out;
	Dictionary props = object["props"];
	const int64_t removetype = I(props.get("removetype", (int64_t)1));
	// removetype 0: the encounter owns its life; its placeholder stays
	if (removetype != 0) {
		const int64_t hp = I(props.get("hitpoints", GATE_HP)) - GATE_HP;
		props["hitpoints"] = hp > 0 ? hp : (int64_t)0;
	}
	if (Variant(object.get("host", false)).booleanize()) out["on_damage"] = GATE_HP;
	out["then"] = true;
	out["removetype"] = removetype;
	return out;
}

bool CreditHit::gate_removes(const Dictionary &object, int64_t removetype) {
	if (!object_ok(object)) return false;
	return removetype != 0 && I(Dictionary(object["props"]).get("hitpoints", (int64_t)0)) <= 0 && (removetype & 1) &&
			Variant(object.get("alive", true)).booleanize();
}

Variant CreditHit::resync(Dictionary record, int64_t oid, Dictionary seen, Dictionary credit_lows, Dictionary missing, bool coop) {
	if (!record.has("objects") || !is_dict(record["objects"]) || !Dictionary(record["objects"]).has(oid)) return Variant();
	if (coop && (!record.has("coop_force") || !is_dict(record["coop_force"]))) return Variant();
	// the object made again on this client (a hurt box it lost)
	Dictionary create;
	create["objid"] = oid;
	create["props"] = Dictionary(record["objects"])[oid];
	Dictionary general;
	general["create"] = create;
	Dictionary update;
	update["worldid"] = (int64_t)1;
	update["generalupdates"] = Array::make(general);
	Dictionary delta;
	delta["worldupdate"] = update;
	seen.erase(oid);
	credit_lows.erase(oid);
	missing.erase(oid);
	// with others here: everyone starts it over from its true value
	if (coop) {
		Dictionary force = record["coop_force"];
		force[oid] = true;
	}
	return delta;
}

void CreditHit::_bind_methods() {
	ClassDB::bind_static_method("CreditHit", D_METHOD("hit", "cx", "oid", "object", "before", "after", "hp", "remaining", "fresh", "by_view"), &CreditHit::hit);
	ClassDB::bind_static_method("CreditHit", D_METHOD("after", "cx", "oid", "object", "before", "pending", "own_state", "late", "by_view"),
			&CreditHit::after);
	ClassDB::bind_static_method("CreditHit", D_METHOD("dummy", "cx", "oid", "before", "after", "hp", "remaining", "fresh", "by_view", "lows"),
			&CreditHit::dummy);
	ClassDB::bind_static_method("CreditHit", D_METHOD("absent", "object", "hp", "now"), &CreditHit::absent);
	ClassDB::bind_static_method("CreditHit", D_METHOD("absent_removes", "object"), &CreditHit::absent_removes);
	ClassDB::bind_static_method("CreditHit", D_METHOD("gate_hit", "cx", "object"), &CreditHit::gate_hit);
	ClassDB::bind_static_method("CreditHit", D_METHOD("gate_removes", "object", "removetype"), &CreditHit::gate_removes);
	ClassDB::bind_static_method("CreditHit", D_METHOD("resync", "record", "oid", "seen", "credit_lows", "missing", "coop"), &CreditHit::resync);
}
