#include "play_rules.h"

#include "coop_book.h"
#include "credit_hit.h"
#include "credit_rules.h"
#include "command_rules.h"
#include "elite_key.h"
#include "fate_rules.h"
#include "extra_shells.h"
#include "held_presses.h"
#include "key_depository_rules.h"
#include "key_master.h"
#include "portal_book.h"
#include "portal_rules.h"
#include "mission_rewards.h"
#include "mission_score_native.h"
#include "player_pose.h"
#include "press_rules.h"
#include "script_values.h"
#include "shell_fate.h"
#include "travel_doc.h"
#include "trip_facts.h"

#include <godot_cpp/core/class_db.hpp>

#include <cstdlib>
#include <string>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rect2i.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/vector2.hpp>

using namespace godot;
using namespace script_values;

namespace play_rules {

constexpr int64_t GATE_BEACON_ID = 1999997;
constexpr int64_t ABSENT_MS = 750;
constexpr int64_t HURTBOX_RESYNC_MS = 700;
constexpr int64_t REFUSED_MS = 500;
constexpr int64_t REASON_HITPOINTS = 2;
constexpr int64_t GATE_HP = 1;
constexpr int64_t PRESS_SLACK_MS = 150;
constexpr int64_t PRESS_HISTORY_MS = 2000;
constexpr int64_t PICKUP_WAIT_MAX_MS = 1500;
constexpr int64_t PICKUP_REPORT_MS = 150;
constexpr int64_t PICKUP_REPLIES = 2;
constexpr int64_t PORTAL_OPEN_MS = 4 * 60 * 1000;
constexpr int64_t PORTAL_NEVER_MS = (int64_t)1 << 62;
constexpr int64_t PORTAL_CROWD = 10;
constexpr int64_t PORTAL_CROWD_MS = 30 * 1000;
constexpr int64_t BIG = (int64_t)1 << 60;
constexpr int64_t EXTRA_CONTROL_MS = 500;
constexpr int64_t HOME_MS = 10000;        // retail_game.gd HOME_MS
constexpr int64_t SPARK_HOME_MS = 2000;   // SPARK_HOME_MS (Spark::doInput)
constexpr int64_t HOME_WINDOW_MS = 10000; // HOME_WINDOW_MS
constexpr int64_t LEVEL_CHECK_MS = 3000;
constexpr int64_t STAT_TOTALSCORE = 64;
constexpr int64_t STAT_HEALTH = 1;
constexpr double MP = 512.0; // WorldRoom.MP
// mission_score.gd LEVEL_XP (tools/play_rules_native_verify holds it to the script's)
constexpr int64_t LEVEL_XP[] = { 0, 50, 200, 400, 800, 1400, 2200, 3500, 5500, 8000, 12000, 18000, 26000, 38000, 55000, 80000, 110000, 160000,
	230000, 330000 };

int64_t I(const Variant &v) { return as_int(v); }
bool is_dict(const Variant &v) { return v.get_type() == Variant::DICTIONARY; }
Dictionary book(const Dictionary &d, const char *key) { return d.has(key) && is_dict(d[key]) ? Dictionary(d[key]) : Dictionary(); }
// a client's book: its own Dictionary, made when it has none
Dictionary client_book(Dictionary client, const char *key) {
	if (!client.has(key) || !is_dict(client[key])) client[key] = Dictionary();
	return client[key];
}
int64_t row_int(const Dictionary &d, const Variant &key, const char *field, int64_t otherwise) {
	if (!d.has(key) || !is_dict(d[key])) return otherwise;
	return I(Dictionary(d[key]).get(field, otherwise));
}
void act(Array &out, const Variant &a) { out.append(a); }

// _rearm
void rearm(Dictionary record, const Variant &oid) {
	Dictionary r = book(record, "rearm");
	r[oid] = true;
	record["rearm"] = r;
}

struct Loop {
	Dictionary record, client, ctx, cx;
	Dictionary expected, observed, seen, absent, stuck, missing, cs, credit_lows, hidden_now;
	bool coop = false, leech_by_credit = false, leech_credit = false, kill_pending = false, credit_local = false;
	int64_t id = 0, player_objid = 0, now = 0;
	Array actions;
};

// _coop_fresh: what this client has dealt to an object and not been credited
// yet: [amount, its state for the object, whether its view is from before
// the object's last reset]; [] when its view tells nothing about it
Array coop_fresh(Dictionary cs, const Dictionary &t, const Variant &oid, int64_t view, int64_t remaining) {
	const Array hist = t["hist"];
	int64_t at = hist.size() - 1;
	while (at >= 0 && I(Array(hist[at])[0]) > view) --at;
	if (at < 0) return Array();
	const int64_t epoch = I(Array(hist[at])[2]);
	Dictionary objs = cs["objs"];
	Dictionary st = objs.has(oid) && is_dict(objs[oid]) ? Dictionary(objs[oid]) : Dictionary();
	if (st.is_empty() || I(st["epoch"]) < epoch) {
		st = Dictionary();
		st["epoch"] = epoch;
		st["ignored"] = (int64_t)0;
		st["own"] = Array();
		objs[oid] = st;
	} else if (I(st["epoch"]) > epoch) {
		return Array();
	}
	int64_t later = 0;
	Array kept;
	const Array own = st["own"];
	for (int64_t i = 0; i < own.size(); ++i) {
		const Array entry = own[i];
		if (I(entry[0]) <= view) st["ignored"] = I(st["ignored"]) + I(entry[1]) - I(entry[2]);
		else {
			later += I(entry[1]);
			kept.append(entry);
		}
	}
	st["own"] = kept;
	return Array::make(I(Array(hist[at])[1]) - remaining - I(st["ignored"]) - later, st, epoch != I(t["epoch"]));
}

// the kernel's part of a world object's credit, then the rest
void world_effects(Loop &L, const Variant &oid, const Variant &on_damage) {
	if (I(on_damage) >= 0) act(L.actions, Array::make(String("damage"), oid, I(on_damage), L.player_objid));
}

// _credit_hit: false when its receiver is gone
bool credit_hit(Loop &L, const Variant &oid, const Dictionary &before, const Dictionary &after, int64_t hp, int64_t remaining, int64_t fresh,
		const Dictionary &own_state, bool late, bool by_view) {
	const Dictionary receivers = book(L.record, "receivers");
	if (!receivers.has(oid) || !is_dict(receivers[oid])) return false;
	Dictionary view = receivers[oid];
	if (String(view.get("kind", String())) == String("dummy")) {
		Dictionary lows = client_book(L.client, "dummy_low");
		const Variant got = CreditHit::dummy(L.cx, I(oid), before, after, hp, remaining, fresh, by_view, lows);
		if (got.get_type() == Variant::NIL) return true;
		const Dictionary d = got;
		L.kill_pending = L.kill_pending || Variant(d["kill_pending"]).booleanize();
		L.credit_local = Variant(d["credit_local"]).booleanize();
		if (I(d["take_damage"]) >= 0) act(L.actions, Array::make(String("take_damage"), oid, I(d["take_damage"])));
		return true;
	}
	const Variant got = CreditHit::hit(L.cx, I(oid), view, before, after, hp, remaining, fresh, by_view);
	if (got.get_type() == Variant::NIL) return true;
	const Dictionary h = got;
	L.kill_pending = L.kill_pending || Variant(h["kill_pending"]).booleanize();
	L.credit_local = Variant(h["credit_local"]).booleanize();
	world_effects(L, oid, h["on_damage"]);
	if (!Variant(h["then"]).booleanize()) return true;
	const Variant done = CreditHit::after(L.cx, I(oid), view, before, h["pending"], own_state, late, by_view);
	if (done.get_type() == Variant::NIL) return true;
	const Dictionary a = done;
	L.kill_pending = L.kill_pending || Variant(a["kill_pending"]).booleanize();
	if (Variant(a["remove"]).booleanize() && Variant(view.get("alive", true)).booleanize()) {
		view["alive"] = false;
		act(L.actions, Array::make(String("destroyed"), oid, REASON_HITPOINTS));
	}
	return true;
}

// _gate_report: the test and books (CreditRules), then the gate object's hit
void gate_report(Loop &L, const Variant &oid, const Dictionary &before, const Dictionary &after) {
	const Variant spent = CreditRules::gate_report(L.record, L.id, I(oid), before, after, L.seen, L.observed, GATE_BEACON_ID);
	if (spent.get_type() == Variant::NIL || !spent.booleanize()) return;
	const Dictionary receivers = book(L.record, "receivers");
	if (!receivers.has(oid) || !is_dict(receivers[oid])) return;
	Dictionary view = receivers[oid];
	// a receiver already going (queued for deletion) takes no more
	if (!Variant(view.get("alive", true)).booleanize()) return;
	if (String(view.get("kind", String())) == String("dummy")) {
		MissionRewards::tally(L.cx["mission_damage"], String(L.record.get("tally", String())), L.id, GATE_HP);
		act(L.actions, Array::make(String("take_damage"), oid, GATE_HP));
		return;
	}
	const Variant got = CreditHit::gate_hit(L.cx, view);
	if (got.get_type() == Variant::NIL) return;
	const Dictionary g = got;
	world_effects(L, oid, g["on_damage"]);
	if (Variant(g["then"]).booleanize() && CreditHit::gate_removes(view, I(g.get("removetype", (int64_t)1)))) {
		view["alive"] = false;
		act(L.actions, Array::make(String("destroyed"), oid, REASON_HITPOINTS));
	}
}

// _credit_absent: an enemy the client killed unseen (three absences and ABSENT_MS)
void credit_absent(Loop &L, const Variant &oid, int64_t hp) {
	const Dictionary receivers = book(L.record, "receivers");
	Dictionary view = receivers[oid];
	if (String(view.get("kind", String())) == String("dummy")) {
		act(L.actions, Array::make(String("take_damage"), oid, hp));
		L.kill_pending = true;
		return;
	}
	const Variant got = CreditHit::absent(view, hp, L.now);
	if (got.get_type() == Variant::NIL) return;
	const Dictionary a = got;
	if (!Variant(a["credited"]).booleanize()) return;
	world_effects(L, oid, a["on_damage"]);
	if (CreditHit::absent_removes(view)) {
		view["alive"] = false;
		act(L.actions, Array::make(String("destroyed"), oid, REASON_HITPOINTS));
	}
	L.kill_pending = true;
}

// _credit_loop: each row the request listed
void credit_loop(Loop &L, const Variant &positive_hp_keys) {
	Dictionary record = L.record;
	// Standalone publications share the positive-HP list across clients
	// and replies. A hidden receiver may have had nonpositive HP at send time.
	const Array keys = L.hidden_now.is_empty() && positive_hp_keys.get_type() == Variant::ARRAY ?
			Array(positive_hp_keys) : L.expected.keys();
	// The rows the loop leaves as they are, passed by in plain tests
	// (heavy-rooms, 2026-11-30: in a 1,300-zombie Temple mid nearly every
	// row, every reply). A row is passed only when the loop below would do
	// nothing with it: not hidden, no refusal or pool, a row in the reply,
	// none of this client's absent, missing or stuck books naming it, not a
	// co-op room; and then its maximum differs from the request's, or it is
	// no receiver, or the client reports no damage on it. The books are read
	// once, and again after any row that took the whole way.
	const bool fast = PlayRules::fast_rows() && !L.coop;
	static const Variant HP = "hitpoints", MAXHP = "maxhitpoints", OWNER = "ownertype", INVULNERABLE = "invulnerable";
	static const Variant HP_ = "hitpoints_", MAXHP_ = "maxhitpoints_";
	Dictionary refusing, refusal_end, pools, receivers;
	auto read_books = [&]() {
		refusing = book(record, "refusing");
		refusal_end = book(record, "refusal_end");
		pools = book(record, "damage_pools");
		receivers = book(record, "receivers");
	};
	bool books_stale = fast;
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Variant oid_v = keys[i];
		if (fast) {
			if (books_stale) {
				read_books();
				books_stale = false;
			}
			const Variant asked = L.expected.get(oid_v, Variant());
			if (!is_dict(asked)) continue;
			const Dictionary before = asked;
			const int64_t hp = I(before.get(HP, (int64_t)-1));
			const bool hidden = L.hidden_now.has(oid_v);
			if ((hp <= 0 && !hidden) || I(before.get(OWNER, (int64_t)0)) == 1 || Variant(before.get(INVULNERABLE, false)).booleanize()) continue;
			const Variant reported = L.observed.get(oid_v, Variant());
			if (!hidden && is_dict(reported) && !Dictionary(reported).is_empty() && !refusing.has(oid_v) && !refusal_end.has(oid_v) && !pools.has(oid_v) &&
					!L.absent.has(oid_v) && !L.missing.has(oid_v) && !L.stuck.has(oid_v)) {
				const Dictionary after = reported;
				if ((before.has(MAXHP) && I(after.get(MAXHP_, (int64_t)-1)) != I(before[MAXHP])) || !receivers.has(oid_v) || I(after.get(HP_, (int64_t)0)) >= hp) {
					++PlayRules::rows_passed();
					continue;
				}
			}
			++PlayRules::rows_whole();
		}
		books_stale = true; // (the whole way may change the books: read them again)
		if (!is_dict(L.expected[oid_v])) continue;
		const Dictionary before = L.expected[oid_v];
		const int64_t oid = I(oid_v);
		const int64_t hp = I(before.get("hitpoints", (int64_t)-1));
		// (PublishRows.credit_candidates, then the loop's own test)
		if ((hp <= 0 && !L.hidden_now.has(oid)) || I(before.get("ownertype", (int64_t)0)) == 1 || Variant(before.get("invulnerable", false)).booleanize())
			continue;
		if (book(record, "refusing").has(oid)) {
			L.credit_lows.erase(oid);
			L.stuck.erase(oid);
			L.absent.erase(oid);
			continue;
		}
		const int64_t ended = I(book(record, "refusal_end").get(oid, (int64_t)-1));
		if (ended >= 0) {
			const int64_t asked = row_int(L.expected, GATE_BEACON_ID, "hitpoints", -1);
			const int64_t viewed = row_int(L.observed, GATE_BEACON_ID, "hitpoints_", -1);
			if ((asked >= 0 && asked < ended) || (viewed >= 0 && viewed < ended)) {
				L.credit_lows.erase(oid);
				L.stuck.erase(oid);
				continue;
			}
		}
		const Dictionary after = L.observed.has(oid) ? Dictionary(L.observed[oid]) : Dictionary();
		const Dictionary pools = book(record, "damage_pools");
		if (pools.has(oid) && is_dict(pools[oid]) && Variant(Dictionary(pools[oid]).get("gate", false)).booleanize()) {
			L.credit_lows.erase(oid);
			gate_report(L, oid, before, after);
			continue;
		}
		const Dictionary known = !after.is_empty() ? after : (L.seen.has(oid) ? Dictionary(L.seen[oid]) : Dictionary());
		const Dictionary receivers = book(record, "receivers");
		if (known.is_empty()) {
			const int64_t view = row_int(L.observed, GATE_BEACON_ID, "hitpoints_", -1);
			const bool in_view = view > I(book(record, "first_seq").get(oid, BIG));
			if (I(before.get("lifetime", (int64_t)-1)) < 0 && ((I(before.get("removetype", (int64_t)1)) & 1) || in_view) && receivers.has(oid)) {
				Array since = L.absent.has(oid) ? Array(L.absent[oid]) : Array::make((int64_t)0, L.now);
				since[0] = I(since[0]) + 1;
				L.absent[oid] = since;
				if (I(since[0]) < 3 || L.now - I(since[1]) < ABSENT_MS) continue;
				credit_absent(L, oid, hp);
				L.absent.erase(oid);
			}
			continue;
		}
		L.absent.erase(oid);
		if (after.is_empty() && oid >= 3500000 && oid < 4000000 && (I(before.get("removetype", (int64_t)0)) & 1)) {
			const int64_t since = I(L.missing.get(oid, (int64_t)0));
			if (since == 0) L.missing[oid] = L.now;
			else if (L.now - since > HURTBOX_RESYNC_MS && book(record, "objects").has(oid)) {
				const Variant delta = CreditHit::resync(record, oid, L.seen, L.credit_lows, L.missing, L.coop);
				if (delta.get_type() != Variant::NIL) act(L.actions, Array::make(String("delta"), L.id, delta));
				act(L.actions, Array::make(String("log"), String("RETAIL_HURTBOX_RESYNC ") + num(L.id) + String(" ") + num(oid)));
				continue;
			}
		} else {
			L.missing.erase(oid);
		}
		if (after.is_empty() && oid < 3500000) {
			const int64_t view = row_int(L.observed, GATE_BEACON_ID, "hitpoints_", -1);
			if (view >= 0 && view < I(book(record, "value_seq").get(oid, (int64_t)0))) continue;
			const int64_t since = I(L.stuck.get(oid, (int64_t)0));
			if (since == 0) L.stuck[oid] = L.now;
			else if (L.now - since >= REFUSED_MS && view >= 0) {
				L.stuck[oid] = L.now;
				book(record, "own_credit").erase(oid);
				rearm(record, oid);
				if (L.coop) {
					Dictionary force = record["coop_force"];
					force[oid] = true;
				}
				L.credit_lows.erase(oid);
				act(L.actions, Array::make(String("log"), String("RETAIL_HP_RESEND ") + String(record.get("key", String())) + String(" ") + num(oid) +
						String(" to ") + num(L.id) + String(" hp ") + num(hp)));
				continue;
			}
		} else {
			L.stuck.erase(oid);
		}
		const Dictionary track = L.coop ? book(record, "coop_track") : Dictionary();
		const Dictionary shared = track.has(oid) && is_dict(track[oid]) ? Dictionary(track[oid]) : Dictionary();
		const bool blind = L.coop && Variant(L.cs.get("blind", false)).booleanize();
		const bool by_view = !shared.is_empty() && !blind;
		if (L.coop && !by_view && !blind) continue;
		if (!by_view && before.has("maxhitpoints") && I(known.get("maxhitpoints_", (int64_t)-1)) != I(before["maxhitpoints"])) continue;
		const int64_t remaining = I(after.get("hitpoints_", (int64_t)0));
		if (!receivers.has(oid)) continue;
		int64_t fresh = 0;
		Dictionary own_state;
		bool late = false;
		if (by_view) {
			L.credit_lows.erase(oid);
			if (I(L.cs["ack"]) < 0) continue;
			const Array mine = coop_fresh(L.cs, shared, oid, I(L.cs["ack"]), remaining);
			if (mine.is_empty() || I(mine[0]) <= 0) continue;
			fresh = I(mine[0]);
			own_state = mine[1];
			late = Variant(mine[2]).booleanize();
		} else {
			if (remaining >= hp) continue;
			if (pools.has(oid) && !after.has("hitpoints_")) continue;
			Array credit = L.credit_lows.has(oid) ? Array(L.credit_lows[oid]) : Array::make(hp, hp);
			if (hp > I(credit[1])) credit = Array::make(hp, hp);
			credit[1] = hp;
			fresh = (hp < I(credit[0]) ? hp : I(credit[0])) - remaining;
			L.credit_lows[oid] = credit;
			if (fresh <= 0) continue;
			credit[0] = remaining;
		}
		if (!credit_hit(L, oid, before, after, hp, remaining, fresh, own_state, late, by_view)) continue;
		if (L.leech_by_credit) L.leech_credit = true;
	}
}

bool ctx_ok(const Dictionary &ctx) {
	for (const char *k : { "id", "now" })
		if (!ctx.has(k) || !num_ok(ctx[k])) return false;
	if (ctx.has("kick") && !is_dict(ctx["kick"])) return false;
	if (ctx.has("mission_damage") && !is_dict(ctx["mission_damage"])) return false;
	return true;
}

// _resolve_press: the best target now or as it was within `span` ms, and
// what it does (false: a target not of PressRules' shapes)
bool resolve(const Dictionary &record, const Rect2 &body, int64_t span, const Dictionary &ctx, Array &actions) {
	const int64_t id = I(ctx["id"]);
	const int64_t now = I(ctx["now"]);
	// _resolve_press: the best target now or as it was within the span
	const Dictionary targets = book(record, "targets");
	const Variant picked = PressRules::best_target(targets, record.get("target_boxes", Dictionary()), id, body, span, now);
	if (picked.get_type() != Variant::ARRAY) return false;
	const int64_t best = I(Array(picked)[0]);
	// _note_dispenser_miss
	const Array oids = targets.keys();
	for (int64_t i = 0; i < oids.size(); ++i) {
		const Dictionary t = targets[oids[i]];
		if (!t.has("toaster_dispenser") || I(oids[i]) == best) continue;
		if (!Dictionary(t.get("only", Dictionary())).has(id)) continue;
		actions.append(Array::make(String("log"), String("RETAIL_TOASTER_DISPENSER missed #") + String(Variant(t["toaster_dispenser"])) + String(" by ") + num(id)));
	}
	if (best < 0) return true;
	const Dictionary target = targets[best];
	if (PressRules::overlap_score(body, target["box"]) < 0)
		actions.append(Array::make(String("log"), String("RETAIL_PRESS_VIEW ") + num(id) + String(" ") + num(best) + String(" span=") + num(span)));
	// the target's kind (_node_kind): a hub entry's own, a run room object's
	String kind = target.get("kind", String());
	const Variant node = target.get("node", Variant());
	if (kind.is_empty() && is_dict(node) && Dictionary(node).has("props")) kind = "world_object";
	const Array exits = ctx.get("exit_rapid_names", Array());
	Dictionary pctx;
	pctx["exit_rapid"] = target.has("destination") && Variant(ctx.get("rapid", false)).booleanize() && exits.has(target.get("name", String()));
	pctx["eschaton"] = Variant(ctx.get("eschaton", false)).booleanize();
	pctx["run_maps"] = ctx.get("run_maps", Array());
	Dictionary probe = target;
	if (!probe.has("node")) probe["node"] = Variant();
	const Variant plan_v = PressRules::press_action(probe, kind, pctx);
	if (plan_v.get_type() != Variant::ARRAY) return false;
	const Array plan = plan_v;
	if (plan.is_empty()) return true;
	const String what = plan[0];
	if (what == String("travel")) actions.append(Array::make(String("travel"), plan[1], plan[2], plan[3]));
	else if (what == String("world_object")) actions.append(Array::make(String("interact"), best, I(ctx.get("player_objid", (int64_t)0))));
	else if (what == String("deposit") || what == String("buy_hat") || what == String("buy_skin") || what == String("open_chest") || what == String("activated"))
		actions.append(Array::make(what, best));
	else actions.append(plan);
	return true;
}

// _instance_of: a room key's instance (`#<n>`), 0 for none
int64_t instance_of(const String &key) { return key.contains("#") ? key.get_slice("#", 1).to_int() : 0; }

// _close_portal
void close_portal(Dictionary portals, const String &key, const String &reason, bool gates_on, int64_t now, Array &actions) {
	if (!portals.has(key)) return;
	const Dictionary portal = portals[key];
	actions.append(Array::make(String("log"), String("RETAIL_PORTAL_CLOSED ") + String(portal.get("mission", key)) + String(" #") +
			num(I(portal.get("instance", (int64_t)0))) + String(" ") + reason));
	portals.erase(key);
	const int64_t gate = I(portal.get("gate", (int64_t)0));
	if (gate > 0 && gates_on) actions.append(Array::make(String("gate_close"), gate, reason == String("timer") ? String("LIFETIME") : String("INTERNAL"), now));
}

void refused(Array &actions, int64_t id, const String &mission, const String &reason, int64_t gate) {
	actions.append(Array::make(String("log"), String("RETAIL_PORTAL_REFUSED ") + num(id) + String(" ") + mission + String(" ") + reason +
			(gate > 0 ? String(" gate=") + num(gate) : String())));
}

// --- R30: the rest of _state ---------------------------------------------

Array level_xp() {
	Array out;
	for (int64_t x : LEVEL_XP) out.append(x);
	return out;
}

String text_of(const Variant &v) { return v.get_type() == Variant::STRING || v.get_type() == Variant::STRING_NAME ? String(v) : String(); }

// _toaster_leech
void toaster_leech(Array &actions, int64_t id, int64_t amount, const String &source, int64_t window, const Dictionary &live) {
	const int64_t hp = I(live.get("hitpoints_", (int64_t)0));
	const int64_t top = I(live.get("maxhitpoints_", hp));
	const int64_t heal = std::min(amount, std::max<int64_t>(top - hp, 0));
	actions.append(Array::make(String("log"), String("RETAIL_TOASTER_LEECH ") + num(id) + String(" leech=") + num(amount) + String(" healed=") + num(heal) +
			String(" hp=") + num(hp) + String("/") + num(top) + String(" source=") + source + String(" combo=") + num(window)));
	if (amount > 0) {
		Dictionary boost;
		boost["stat"] = STAT_HEALTH;
		boost["val"] = amount;
		boost["increment"] = true;
		Dictionary delta;
		delta["statboost"] = boost;
		actions.append(Array::make(String("delta"), id, delta));
	}
}

// _toaster_finisher_leech
void finisher_leech(Array &actions, int64_t id, const String &source, int64_t window, const Dictionary &character, const Dictionary &live) {
	const Dictionary bonus = ExtraShells::kick_bonus(character);
	const int64_t amount = ExtraShells::finisher_leech(I(bonus.get("leech", (int64_t)0)));
	if (amount > 0) toaster_leech(actions, id, amount, source, window, live);
}

// _toaster_combo_claim
void combo_claim(Array &actions, Dictionary client, int64_t id, const String &source, int64_t now, const Dictionary &character, const Dictionary &live) {
	const Dictionary got = ExtraShells::combo_claim(client_book(client, "toaster_combo"), source, now);
	if (I(got.get("expired", (int64_t)0)) > 0)
		actions.append(Array::make(String("log"), String("RETAIL_TOASTER_FINISHER_UNMATCHED ") + num(id) + String(" claims=") + num(I(got["expired"]))));
	const bool grant = Variant(got.get("grant", false)).booleanize();
	if (source == String("module") || grant)
		actions.append(Array::make(String("log"), String("RETAIL_TOASTER_FINISHER ") + num(id) + String(" ") + source + String(" combo=") +
				num(I(got.get("window", (int64_t)0))) + String(" ") + String(got.get("why", String()))));
	if (grant) finisher_leech(actions, id, source, I(got.get("window", (int64_t)0)), character, live);
}

// the stand-in's pose after update_native (PlayerPose.pose, else
// update_native_script): feet, size, health
bool pose_of(const Dictionary &props, Vector2 &feet, Vector2 &size, int64_t &health) {
	const Variant pose = PlayerPose::pose(props, MP);
	if (is_dict(pose)) {
		const Dictionary p = pose;
		feet = p["feet"];
		size = p["size"];
		health = I(p["health"]);
		return true;
	}
	for (const char *k : { "wmp_", "hmp_", "xmp_", "ymp_", "hitpoints_" })
		if (props.has(k) && !num_ok(props[k])) return false;
	size = Vector2((real_t)as_float(props.get("wmp_", (int64_t)7680)), (real_t)as_float(props.get("hmp_", (int64_t)17920))) / (real_t)MP;
	feet = Vector2((real_t)as_float(props.get("xmp_", (int64_t)0)), (real_t)as_float(props.get("ymp_", (int64_t)0))) / (real_t)MP +
			Vector2(size.x * (real_t)0.5, size.y);
	health = I(props.get("hitpoints_", (int64_t)150));
	return true;
}

} // namespace play_rules

using namespace play_rules;

int64_t PlayRules::press_span(int64_t rtt_ms, int64_t buffer_ms, bool press_now_only) {
	// how far back a press may count a target's box (_press_span_ms)
	if (press_now_only) return -1;
	const int64_t span = rtt_ms + buffer_ms + 75 + PRESS_SLACK_MS;
	return span < PRESS_HISTORY_MS ? span : PRESS_HISTORY_MS;
}

bool &PlayRules::fast_rows() {
	static bool on = []() {
		const char *v = std::getenv("BARSTEAK_CREDIT_FAST");
		return v == nullptr || std::string(v) != "0";
	}();
	return on;
}

int64_t &PlayRules::rows_passed() {
	static int64_t n = 0;
	return n;
}

int64_t &PlayRules::rows_whole() {
	static int64_t n = 0;
	return n;
}

Variant PlayRules::state_reply(Dictionary record, Dictionary client, const Dictionary &snapshot, const Dictionary &ctx) {
	if (!ctx_ok(ctx) || (snapshot.has("expected") && !is_dict(snapshot["expected"]))) return Variant();
	Loop L;
	L.record = record;
	L.client = client;
	L.ctx = ctx;
	L.id = I(ctx["id"]);
	L.player_objid = I(ctx.get("player_objid", (int64_t)0));
	L.now = I(ctx["now"]);
	L.expected = snapshot.get("expected", Dictionary());
	L.hidden_now = book(record, "hidden");
	L.seen = client_book(client, "native_seen_objects");
	L.absent = client_book(client, "native_absent_objects");
	L.credit_lows = client_book(client, "credit_lows");
	L.stuck = client_book(client, "native_stuck");
	const bool below_zero = Variant(ctx.get("credits_below_zero", false)).booleanize() && !L.expected.is_empty();
	// _state_observed: the reply's rows; below 0 dropped but for the objects
	// asked about (a hidden boss's, or every object's below 0)
	const Dictionary keep = below_zero ? L.expected : L.hidden_now;
	const Array rows = Dictionary(snapshot.get("serverworld_", Dictionary())).get("obj_", Array());
	for (int64_t i = 0; i < rows.size(); ++i) {
		const Dictionary row = rows[i];
		L.observed[I(row.get("objid_", (int64_t)0))] = row.get("props_", Dictionary());
	}
	const Array listed = L.observed.keys();
	for (int64_t i = 0; i < listed.size(); ++i)
		if (I(Dictionary(L.observed[listed[i]]).get("hitpoints_", (int64_t)0)) < 0 && !keep.has(listed[i])) L.observed.erase(listed[i]);
	if (!L.expected.is_empty()) {
		for (Dictionary *d : { &L.seen, &L.credit_lows, &L.absent }) {
			const Array k = d->keys();
			for (int64_t i = 0; i < k.size(); ++i)
				if (!L.expected.has(k[i])) d->erase(k[i]);
		}
	}
	if (below_zero) {
		// _pool_rows_below_zero: a damage pool's rows below 0 are its own
		const Array oids = book(record, "damage_pools").keys();
		for (int64_t i = 0; i < oids.size(); ++i)
			if (L.observed.has(oids[i]) && !L.hidden_now.has(oids[i]) && I(Dictionary(L.observed[oids[i]]).get("hitpoints_", (int64_t)0)) < 0)
				L.observed.erase(oids[i]);
	}
	const int64_t rtt = I(snapshot.get("rtt_ms", (int64_t)-1));
	if (rtt >= 0) client["rtt_ms"] = rtt; // _press_span_ms
	const double kill_latency = (double(rtt >= 0 ? rtt : 35) + double(I(ctx.get("buffer_ms", (int64_t)40))) + 75.0) / 1000.0;
	if (rtt >= 0 && Variant(ctx.get("portal_keys", false)).booleanize()) {
		const double was = as_float(client.get(StringName("net_view_s"), kill_latency));
		client[StringName("net_view_s")] = was + (kill_latency - was) * 0.2;
	}
	L.missing = client_book(client, "native_missing_hurtboxes");
	if (!L.expected.is_empty()) {
		const Array k = L.missing.keys();
		for (int64_t i = 0; i < k.size(); ++i)
			if (!L.expected.has(k[i])) L.missing.erase(k[i]);
	}
	L.coop = Variant(record.get("coop", false)).booleanize();
	if (L.coop) {
		const Variant made = CoopBook::client(record, book(client, "coop_state"), L.expected, L.observed, L.credit_lows, L.now);
		if (made.get_type() == Variant::ARRAY) {
			const Array m = made;
			L.cs = m[0];
			if (Variant(m[1]).booleanize()) client["coop_state"] = L.cs;
			if (Variant(m[2]).booleanize())
				act(L.actions, Array::make(String("log"), String("RETAIL_LEDGER_BLIND ") + num(L.id) + String(" ") + String(record.get("key", String()))));
		}
	}
	const Dictionary kick = ctx.get("kick", Dictionary());
	Dictionary kick_now;
	kick_now["extra_hit"] = I(kick.get("extra_hit", (int64_t)0));
	kick_now["leech"] = I(kick.get("leech", (int64_t)0));
	Array extra_numbers;
	L.leech_by_credit = I(kick_now["leech"]) > 0 && !Variant(ctx.get("finisher", false)).booleanize();
	L.cx["record"] = record;
	L.cx["id"] = L.id;
	L.cx["kick"] = kick_now;
	L.cx["hidden_now"] = L.hidden_now;
	L.cx["credit_lows"] = L.credit_lows;
	L.cx["extra_numbers"] = extra_numbers;
	L.cx["mission_damage"] = ctx.get("mission_damage", Dictionary());
	L.cx["below_zero_credit"] = Variant(ctx.get("below_zero_credit", true)).booleanize();
	L.cx["population"] = I(ctx.get("population", (int64_t)1));
	L.cx["now"] = L.now;
	L.cx["wall"] = I(ctx.get("wall", (int64_t)0));
	credit_loop(L, snapshot.get("positive_hp_keys", Variant()));
	if (!extra_numbers.is_empty()) {
		// _send_extra_numbers
		Dictionary update;
		update["worldid"] = (int64_t)1;
		update["generalupdates"] = extra_numbers;
		Dictionary delta;
		delta["worldupdate"] = update;
		act(L.actions, Array::make(String("delta"), L.id, delta));
		act(L.actions, Array::make(String("log"), String("RETAIL_TOASTER_EXTRA_SHOWN ") + num(L.id) + String(" ") + num(extra_numbers.size())));
	}
	if (L.leech_credit) act(L.actions, Array::make(String("combo_claim"), String("credit")));
	L.seen.merge(L.observed, true);
	const Array k = L.stuck.keys();
	for (int64_t i = 0; i < k.size(); ++i)
		if (!L.expected.has(k[i])) L.stuck.erase(k[i]);
	Dictionary out;
	out["actions"] = L.actions;
	out["kill_pending"] = L.kill_pending;
	out["credit_local"] = L.credit_local;
	return out;
}

Variant PlayRules::input(Dictionary record, Dictionary client, const Dictionary &input, const Dictionary &ctx) {
	if (!ctx_ok(ctx)) return Variant();
	Array actions;
	const int64_t id = I(ctx["id"]);
	const int64_t now = I(ctx["now"]);
	// _player_input: the pose the client reports, then its keys
	if (input.has("_pose")) actions.append(Array::make(String("pose"), input["_pose"]));
	const int64_t hit = I(input.get("hit_", (int64_t)0));
	const Dictionary blast = ctx.get("blast", Dictionary());
	if (Variant(blast.get("blocked", false)).booleanize())
		actions.append(Array::make(String("log"), String("RETAIL_PRESS_BLAST_BLOCKED ") + num(id) + String(" ") + String(ctx.get("room_key", String())) +
				String(" ") + String(blast.get("from", String())) + String(" state=") + String(Variant(blast.get("state", Variant())))));
	const Variant steps_v = PressRules::input_plan(hit, blast, ctx.get("homing", Variant()));
	if (steps_v.get_type() != Variant::ARRAY) return Variant();
	const Array steps = steps_v;
	for (int64_t s = 0; s < steps.size(); ++s) {
		const String step = steps[s];
		if (step == String("bay")) actions.append(Array::make(String("bay")));
		else if (step == String("cancel")) actions.append(Array::make(String("cancel_homing")));
		else if (step == String("home")) actions.append(Array::make(String("start_homing")));
		else if (step != String("press")) continue;
		if (step != String("press")) continue;
		// _press_now: a Star mid-use presses nothing (ExtraShells.blocks_interact)
		if (Variant(ctx.get("blocks_interact", false)).booleanize()) {
			actions.append(Array::make(String("blocked")));
			actions.append(Array::make(String("log"), String("RETAIL_PRESS_STAR_BLOCKED ") + num(id) + String(" ") + String(ctx.get("room_key", String()))));
			continue;
		}
		const Rect2 body = ctx.get("feet_box", Rect2());
		const int64_t span = press_span(I(client.get("rtt_ms", (int64_t)35)), I(ctx.get("buffer_ms", (int64_t)40)),
				Variant(ctx.get("press_now_only", false)).booleanize());
		// _hold_press: a press next to loot waits for the pickup's report
		if (Variant(ctx.get("pickup_hold", false)).booleanize()) {
			if (!client.has("held_presses") || client["held_presses"].get_type() != Variant::ARRAY) client["held_presses"] = Array();
			Array held = client["held_presses"];
			const Variant spot = ctx.get("loot_spot", (int64_t)-1);
			const Variant holds = HeldPresses::hold(held, I(spot.get_type() == Variant::NIL ? Variant((int64_t)-1) : spot), String(ctx.get("room_key", String())),
					body, span, now, ctx.get("kit", Array()), PICKUP_WAIT_MAX_MS);
			if (holds.get_type() != Variant::NIL && holds.booleanize()) {
				actions.append(Array::make(String("held")));
				continue;
			}
		}
		if (!resolve(record, body, span, ctx, actions)) return Variant();
	}
	return actions;
}

Variant PlayRules::held_replies(Dictionary client, const Dictionary &snapshot, int64_t now) {
	// _count_held_replies: a held press counts the replies after it
	if (!client.has("held_presses") || client["held_presses"].get_type() != Variant::ARRAY) return true;
	return HeldPresses::count_replies(client["held_presses"], snapshot, now, PICKUP_REPORT_MS);
}

Variant PlayRules::settle(const Dictionary &record, Dictionary client, const Dictionary &ctx) {
	// _settle_held_presses: each held press resumes, turns out a pickup, or waits
	if (!ctx_ok(ctx)) return Variant();
	Array actions;
	if (!client.has("held_presses") || client["held_presses"].get_type() != Variant::ARRAY) return actions;
	Array held = client["held_presses"];
	const int64_t id = I(ctx["id"]);
	const int64_t now = I(ctx["now"]);
	const Variant here = ctx.get("room_key", Variant());
	while (!held.is_empty()) {
		const Variant step_v = HeldPresses::settle_next(held, here, ctx.get("kit", Array()), now, PICKUP_REPLIES, PRESS_HISTORY_MS);
		if (step_v.get_type() != Variant::ARRAY) return Variant();
		const Array step = step_v;
		const String what = step[0];
		if (what == String("gone") || what == String("wait")) break;
		const Dictionary press = step[1];
		if (what == String("pickup")) {
			// the loot spot by the press's body goes (_loot_near), the bay press with it
			actions.append(Array::make(String("pickup"), press["body"]));
			actions.append(Array::make(String("log"), String("RETAIL_PRESS_PICKUP ") + num(id) + String(" ") + String(press.get("room", String())) +
					String(" waited=") + num(now - I(press["at"]))));
			continue;
		}
		actions.append(Array::make(String("log"), String("RETAIL_PRESS_RESUMED ") + num(id) + String(" ") + String(press.get("room", String())) +
				String(" waited=") + num(now - I(press["at"])) + String(" replies=") + num(I(press.get("replies", (int64_t)0)))));
		if (!resolve(record, press["body"], I(step[2]), ctx, actions)) return Variant();
	}
	if (held.is_empty()) actions.append(Array::make(String("held_done")));
	return actions;
}

String PlayRules::entrance(const Dictionary &book, const String &run, const String &pressed_gate, int64_t now, int64_t capacity) {
	// run_entrance's first rule: an open portal's own entrance, while it is open and not full
	const Dictionary portals = book.get("portals", Dictionary());
	const String key = pressed_gate.is_empty() ? run : pressed_gate;
	if (!portals.has(key) || !is_dict(portals[key])) return String();
	const Dictionary portal = portals[key];
	if (portal.has("entrance") && now < I(portal.get("closes_at", (int64_t)0)) && I(portal.get("entered", (int64_t)0)) < capacity) return String(portal["entrance"]);
	return String();
}

Variant PlayRules::travel(Dictionary book, const Dictionary &ctx) {
	// _instance_for: the instance a trip to `destination` goes to, a portal
	// opened (or entered) on the way, or a refusal
	if (!ctx_ok(ctx) || !ctx.has("destination")) return Variant();
	if (!book.has("portals") || !is_dict(book["portals"])) book["portals"] = Dictionary();
	Dictionary portals = book["portals"];
	Array actions;
	const int64_t id = I(ctx["id"]);
	const int64_t now = I(ctx["now"]);
	const String destination = ctx["destination"];
	const String mission = ctx.get("mission", String());
	Dictionary out;
	out["actions"] = actions;
	auto result = [&](const Array &r) {
		out["result"] = r;
		return out;
	};
	if (mission.is_empty()) return result(Array::make(String("travel"), destination, (int64_t)0));
	// a trip inside its own mission (or a side room of it) stays in its instance
	const String here = ctx.get("here", String());
	const String here_mission = ctx.get("here_mission", String());
	const int64_t here_instance = instance_of(here);
	if (here_instance > 0 && here_mission == mission) return result(Array::make(String("travel"), destination, here_instance));
	// RUN_SIDE_ROOMS: a mission a run leads into from inside (its run)
	Dictionary side_rooms;
	if (ctx.has("side_rooms")) side_rooms = ctx["side_rooms"];
	else side_rooms["dumb_wave"] = String("eub_run");
	if (here_instance > 0 && side_rooms.has(mission) && here_mission == String(side_rooms[mission]))
		return result(Array::make(String("travel"), destination, here_instance));
	const String pressed = ctx.get("pressed_gate", String());
	const String key = pressed.is_empty() ? mission : pressed;
	const int64_t gate = key.begins_with("gate:") ? key.trim_prefix("gate:").to_int() : 0;
	const bool gates_on = Variant(ctx.get("gates_on", false)).booleanize();
	// _portal_capacity / _portal_untimed (ctx.capacity: BARSTEAK_PORTAL_CAPACITY's)
	const int64_t capacity = ctx.has("capacity") ? I(ctx["capacity"]) : PortalRules::capacity(mission);
	const bool untimed = ctx.has("untimed") ? Variant(ctx["untimed"]).booleanize() : PortalRules::untimed(mission);
	Dictionary portal = portals.has(key) && is_dict(portals[key]) ? Dictionary(portals[key]) : Dictionary();
	const Variant expired = PortalBook::portal_expired(portal, now, capacity);
	if (expired.get_type() == Variant::NIL) return Variant();
	if (!String(expired).is_empty()) {
		play_rules::close_portal(portals, key, expired, gates_on, now, actions);
		portal = Dictionary();
	}
	Dictionary character = ctx.get("character", Dictionary());
	if (portal.is_empty()) {
		if (gate > 0 && (!gates_on || !Variant(ctx.get("gate_pressable", false)).booleanize())) {
			refused(actions, id, mission, "gate_shut", gate);
			return result(Array::make(String("refused"), String("gate_shut"), Variant()));
		}
		const int64_t zone = I(ctx.get("zone", (int64_t)-1));
		if (Variant(ctx.get("portal_keys", false)).booleanize() && zone >= 0) {
			// take_key_drop takes the client's report of the key it spent, so it
			// is asked only here: ["need_paid", zone] (the portal book as left:
			// call again with ctx.paid, keeping these actions)
			if (!ctx.has("paid")) return result(Array::make(String("need_paid"), zone));
			const bool paid = Variant(ctx["paid"]).booleanize();
			const Variant left_v = paid ? PortalBook::held_keys(character, zone) : PortalBook::spend_key(character, zone);
			if (left_v.get_type() == Variant::NIL) return Variant();
			const int64_t left = I(left_v);
			if (!paid && left >= 0) actions.append(Array::make(String("save_character"), character));
			const Array zone_names = KeyDepositoryRules::tables().get("zone_names", Array());
			const String zone_name = zone < zone_names.size() ? String(zone_names[zone]) : String("mission");
			if (left < 0) {
				refused(actions, id, mission, String("no_key zone=") + num(zone), gate);
				const String chat = String("You need a ") + zone_name + String(" key to open this portal.");
				actions.append(Array::make(String("chat"), id, chat, true));
				return result(Array::make(String("refused"), String("no_key"), chat));
			}
			if (paid)
				actions.append(Array::make(String("log"), String("RETAIL_KEY_PAID_BY_CLIENT ") + num(id) + String(" ") + mission + String(" zone=") + num(zone) +
						String(" left=") + num(left)));
			actions.append(Array::make(String("chat"), id, String("Portal opened (") + num(left) + String(" ") + zone_name + String(" keys left)."), false));
		}
		const int64_t instance = I(book.get("instances", (int64_t)0)) + 1;
		book["instances"] = instance;
		actions.append(Array::make(String("open_seed"), instance, mission));
		const int64_t closes_at = untimed ? PORTAL_NEVER_MS : now + (gate > 0 ? I(ctx.get("gate_open_ms", (int64_t)0)) : PORTAL_OPEN_MS);
		portal = PortalBook::portal_open(instance, mission, now, closes_at, destination, gate);
		if (gate > 0) actions.append(Array::make(String("gate_open"), gate, now, closes_at));
		portals[key] = portal;
		actions.append(Array::make(String("log"), String("RETAIL_PORTAL_OPENED ") + mission + String(" #") + num(instance) + String(" by ") + num(id) +
				(gate > 0 ? String(" gate=") + num(gate) : String())));
		// _faction_lock: a faction key held makes it its members' alone
		const String faction = ctx.get("faction", String());
		if (Variant(ctx.get("key_master_ready", false)).booleanize() && !mission.begins_with("sc") && zone >= 0) {
			const Dictionary used = KeyMaster::use_faction_key(character, faction, zone);
			if (Variant(used.get("used", false)).booleanize()) {
				actions.append(Array::make(String("save_character"), used["character"]));
				portal["faction"] = faction;
				actions.append(Array::make(String("chat"), id, String(used.get("name", String())) + String(" used: only ") + faction +
						String(" members can enter this portal. (") + num(I(used.get("left", (int64_t)0))) + String(" left.)"), false));
				actions.append(Array::make(String("log"), String("RETAIL_FACTION_PORTAL ") + mission + String(" #") + num(instance) + String(" zone=") + num(zone) +
						String(" faction=") + faction + String(" by ") + num(id)));
			}
		}
		actions.append(Array::make(String("announce_portal_open"), mission, destination, portal.duplicate(true))); // as it is when announced
	} else {
		// _faction_may_enter
		const String locked = portal.get("faction", String());
		if (!locked.is_empty() && Variant(ctx.get("key_master_ready", false)).booleanize() &&
				!KeyMaster::may_enter(locked, String(ctx.get("faction", String())))) {
			const String chat = String("This portal was opened with a faction key: only ") + locked + String(" members can enter.");
			actions.append(Array::make(String("chat"), id, chat, true));
			actions.append(Array::make(String("log"), String("RETAIL_FACTION_PORTAL_REFUSED ") + num(id) + String(" faction=") + locked));
			refused(actions, id, mission, "faction", gate);
			return result(Array::make(String("refused"), String("faction"), chat));
		}
	}
	const Variant entry_v = PortalBook::portal_enter(portal, now, untimed, capacity, PORTAL_CROWD, PORTAL_CROWD_MS);
	if (entry_v.get_type() != Variant::ARRAY || Array(entry_v).size() < 4) return result(Array::make(String("travel"), destination, (int64_t)0));
	const Array entry = entry_v;
	if (gate > 0 && gates_on) {
		actions.append(Array::make(String("gate_used"), gate, I(entry[1])));
		actions.append(Array::make(String("gate_closes"), gate, I(entry[2])));
	}
	if (Variant(entry[3]).booleanize()) play_rules::close_portal(portals, key, "full", gates_on, now, actions);
	return result(Array::make(String("travel"), destination, I(entry[0])));
}

Array PlayRules::level_xp() { return play_rules::level_xp(); }

Variant PlayRules::combo_claim(Dictionary client, const String &source, const Dictionary &ctx) {
	// _toaster_combo_claim (the module's finisher line, the credit's Leech)
	if (!ctx_ok(ctx)) return Variant();
	Array actions;
	play_rules::combo_claim(actions, client, I(ctx["id"]), source, I(ctx["now"]), ctx.get("character", Dictionary()), ctx.get("props", Dictionary()));
	return actions;
}

Variant PlayRules::state_extras(const Dictionary &record, Dictionary client, const Dictionary &props, const Dictionary &ctx) {
	// _state before its reply part, after _count_held_replies
	if (!ctx_ok(ctx)) return Variant();
	Array actions;
	const int64_t id = I(ctx["id"]);
	const int64_t now = I(ctx["now"]);
	const Dictionary character = ctx.get("character", Dictionary());
	const String info = text_of(ctx.get("module_info", String()));
	// _remember_kit: the kit near loot, the last two frames' (a pickup's diff)
	if (Variant(ctx.get("has_loot", false)).booleanize()) {
		if (I(ctx.get("loot_near", (int64_t)-1)) < 0) client.erase("kit_seen");
		else {
			const int64_t frame = I(ctx.get("frame", (int64_t)0));
			Array seen = client.get("kit_seen", Array());
			if (seen.is_empty() || I(Array(seen[seen.size() - 1])[0]) != frame) {
				seen.append(Array::make(frame, ctx.get("kit", Array())));
				if (seen.size() > 2) seen.pop_front();
				client["kit_seen"] = seen;
			}
		}
	}
	if (client.has("portal_entry") && !client.has("arrived_ms")) client["arrived_ms"] = now;
	if (!props.is_empty()) {
		Vector2 feet, size;
		int64_t health = 0;
		if (!pose_of(props, feet, size, health)) return Variant();
		actions.append(Array::make(String("pose"), props));
		// _toaster_sound
		const String vid = text_of(props.get("vid_", String()));
		const Array was = client.has("toaster_anim") && client["toaster_anim"].get_type() == Variant::ARRAY ? Array(client["toaster_anim"])
																												   : Array::make(String(), (int64_t)-1, (int64_t)0);
		if (vid.begins_with("toaster") || String(was[0]).begins_with("toaster")) {
			const Dictionary anim = is_dict(props.get("animprops_", Variant())) ? Dictionary(props["animprops_"]) : Dictionary();
			const Array now_a = Array::make(vid, I(anim.get("animid_", (int64_t)-1)), I(anim.get("pos_", (int64_t)0)));
			client["toaster_anim"] = now_a;
			if (ExtraShells::is_kick_state(vid, I(now_a[1]))) client["kick_ms"] = now;
			// _toaster_combo_report
			const Dictionary step = ExtraShells::combo_report(client_book(client, "toaster_combo"), vid, I(now_a[1]), I(now_a[2]), now);
			if (I(step.get("expired", (int64_t)0)) > 0)
				actions.append(Array::make(String("log"), String("RETAIL_TOASTER_FINISHER_UNMATCHED ") + num(id) + String(" claims=") + num(I(step["expired"]))));
			if (Variant(step.get("grant", false)).booleanize()) {
				actions.append(Array::make(String("log"), String("RETAIL_TOASTER_FINISHER ") + num(id) + String(" module combo=") +
						num(I(step.get("window", (int64_t)0))) + String(" (its report after the claim)")));
				finisher_leech(actions, id, "module", I(step.get("window", (int64_t)0)), character, props);
			}
			const String sound = ExtraShells::attack_sound(String(was[0]), I(was[1]), I(was[2]), vid, I(now_a[1]), I(now_a[2]));
			if (!sound.is_empty()) {
				// _room_sound at the stand-in's middle; a module that plays it itself is not sent its own
				const Vector2 at = feet - Vector2((real_t)0.0, (real_t)((double)size.y * 0.5));
				Dictionary play;
				play["soundname"] = sound;
				play["wx"] = UtilityFunctions::roundi((double)at.x * 2.0);
				play["wy"] = UtilityFunctions::roundi((double)at.y * 2.0);
				Dictionary general;
				general["playsound"] = play;
				Dictionary update;
				update["worldid"] = (int64_t)1;
				update["generalupdates"] = Array::make(general);
				Dictionary delta;
				delta["worldupdate"] = update;
				actions.append(Array::make(String("room_sound"), sound, delta, info.contains("toaster-sounds=1") ? id : (int64_t)0));
			}
		}
		// _extra_hit_controls
		if (now - I(client.get("extra_ctl_at", -EXTRA_CONTROL_MS)) >= EXTRA_CONTROL_MS) {
			client["extra_ctl_at"] = now;
			if (info.contains("extra-hits=1")) {
				const int64_t count = I(ExtraShells::kick_bonus(character).get("extra_hit", (int64_t)0));
				if (I(client.get("extrahit_sent", (int64_t)-1)) != count) {
					client["extrahit_sent"] = count;
					actions.append(Array::make(String("control"), id, String("extrahit"), num(count)));
					actions.append(Array::make(String("log"), String("RETAIL_TOASTER_EXTRA_CONTROL ") + num(id) + String(" extrahit ") + num(count)));
				}
				if (count > 0) {
					Variant listed = CreditRules::noextra_words(record);
					if (listed.get_type() == Variant::NIL) {
						Array ids;
						const Dictionary pools = book(record, "damage_pools");
						const Array pk = pools.keys();
						for (int64_t i = 0; i < pk.size(); ++i) ids.append(I(pk[i]));
						const Dictionary hidden = book(record, "hidden");
						const Array hk = hidden.keys();
						for (int64_t i = 0; i < hk.size(); ++i)
							if (!ids.has(I(hk[i]))) ids.append(I(hk[i]));
						ids.sort();
						PackedStringArray words;
						for (int64_t i = 0; i < ids.size(); ++i) words.append(num(I(ids[i])));
						listed = String(" ").join(words);
					}
					const String words = listed;
					if (text_of(client.get("noextra_sent", String("-"))) != words) {
						client["noextra_sent"] = words;
						actions.append(Array::make(String("control"), id, String("noextra"), words));
						actions.append(Array::make(String("log"), String("RETAIL_TOASTER_EXTRA_CONTROL ") + num(id) + String(" noextra [") + words + String("]")));
					}
				}
			}
		}
		// _warn_old_toaster_client
		if (!client.has("toaster_client_checked") && vid.begins_with("toaster") && !info.is_empty()) {
			client["toaster_client_checked"] = true;
			const String too_old = ExtraShells::old_toaster_client(info);
			if (!too_old.is_empty()) {
				actions.append(Array::make(String("chat"), id, too_old, true));
				actions.append(Array::make(String("log"), String("RETAIL_TOASTER_OLD_CLIENT warned ") + num(id) + String(" ") + info.get_slice(" built", 0)));
			}
		}
		// its own shielding objects (StarBreakServer.get_player_shields)
		if (Variant(ctx.get("shields", false)).booleanize()) actions.append(Array::make(String("construct_shields")));
		// _sync_level
		const Variant data = props.get("playerdata_", Variant());
		if (is_dict(data) && Dictionary(data).has("level_")) {
			Dictionary check;
			if (client.has("level_check") && is_dict(client["level_check"])) check = client["level_check"];
			else {
				check["at"] = (int64_t)0;
				check["xp"] = (int64_t)-1;
				check["sent"] = (int64_t)0;
			}
			if (now >= I(check.get("at", (int64_t)0))) {
				check["at"] = now + LEVEL_CHECK_MS;
				client["level_check"] = check;
				const Dictionary charprops = character.get("charprops", Dictionary());
				if (!Variant(ctx.get("downed", false)).booleanize() && I(charprops.get("type", (int64_t)0)) != 0) {
					const int64_t xp = I(Dictionary(character.get("_simulator", Dictionary())).get("experience", (int64_t)0));
					const int64_t level = MissionScoreNative::level_for(xp, level_xp());
					const Variant send = ShellFate::level_check(check, Dictionary(data)["level_"], xp, level);
					if (send.get_type() == Variant::NIL) return Variant();
					if (send.booleanize()) {
						Dictionary boost;
						boost["stat"] = STAT_TOTALSCORE;
						boost["val"] = xp;
						Dictionary delta;
						delta["statboost"] = boost;
						actions.append(Array::make(String("delta"), id, delta));
					}
				}
			}
		}
		// homing cancelled by damage (_homing: the hit points it began at)
		const Variant homing_hp = ctx.get("homing_hp", Variant());
		if (homing_hp.get_type() != Variant::NIL && health < I(homing_hp)) actions.append(Array::make(String("cancel_homing"), String("damage")));
		// _spend_elite_key: once its holder's client reports from the Elite Star Cathedral
		if (client.has("elite_key_due")) {
			const String due = text_of(client["elite_key_due"]);
			client.erase("elite_key_due");
			if (text_of(ctx.get("here", String())) == due) {
				const int64_t held = EliteKey::held(character);
				if (held > 0) {
					actions.append(Array::make(String("save_character"), EliteKey::add_held(character, -1)));
					actions.append(Array::make(String("log"), String("RETAIL_ELITE_KEY_SPENT ") + num(id) + String(" in ") + due + String(" held ") + num(held) +
							String(" -> ") + num(held - 1)));
				}
			}
		}
		if (client.has("refill")) {
			client.erase("refill");
			actions.append(Array::make(String("control"), id, String("refill"), String()));
		}
		// /nohit: the client's flag kept equal to the room's
		const String no_hit = Variant(ctx.get("no_hit", false)).booleanize() ? String("1") : String("0");
		if (text_of(client.get("no_hit", String())) != no_hit) {
			client["no_hit"] = no_hit;
			actions.append(Array::make(String("control"), id, String("nohit"), no_hit));
		}
	}
	if (text_of(ctx.get("room_map", String())) == String("home")) actions.append(Array::make(String("sync_home")));
	// the Cathedral's opening shakes the screen while it lasts
	const int64_t shake = Variant(ctx.get("sc_opening", false)).booleanize() ? 8 : 0;
	if (I(client.get("retail_shake", (int64_t)-1)) != shake) {
		client["retail_shake"] = shake;
		Dictionary magnitude;
		magnitude["magnitude"] = shake;
		Dictionary general;
		general["screenshake"] = magnitude;
		Dictionary update;
		update["worldid"] = (int64_t)1;
		update["generalupdates"] = Array::make(general);
		Dictionary delta;
		delta["worldupdate"] = update;
		actions.append(Array::make(String("delta"), id, delta));
	}
	return actions;
}

Array PlayRules::close_portal(Dictionary portals, const String &key, const String &reason, bool gates_on, int64_t now) {
	// _close_portal
	Array actions;
	play_rules::close_portal(portals, key, reason, gates_on, now, actions);
	return actions;
}

Variant PlayRules::start_homing(Dictionary homing, const Dictionary &ctx) {
	// _start_homing ([H]): Home at once in a safe world or the arrival
	// window, else the countdown kept in `homing`
	if (!ctx_ok(ctx)) return Variant();
	const int64_t id = I(ctx["id"]);
	const int64_t now = I(ctx["now"]);
	const String key = ctx.get("key", String());
	const String map = ctx.get("map", String());
	const Dictionary data = ctx.get("data", Dictionary());
	// _world_props(record, current_map): its nohome and safe
	const Variant props_v = TravelDoc::world_props(map, 0, data, 0);
	if (!is_dict(props_v)) return Variant();
	const Dictionary props = props_v;
	const Variant window = FateRules::home_window(ctx.get("arrived_ms", Variant()), now, HOME_WINDOW_MS);
	if (window.get_type() == Variant::NIL) return Variant();
	const Variant plan_v = FateRules::homing_plan(Variant(props.get("nohome", false)).booleanize(), homing.has(id),
			Variant(ctx.get("portal_keys", false)).booleanize(), Variant(props.get("safe", false)).booleanize(), window.booleanize(),
			Variant(ctx.get("spark", false)).booleanize(), now, key, I(ctx.get("health", (int64_t)0)), HOME_MS, SPARK_HOME_MS);
	Array actions;
	if (plan_v.get_type() != Variant::ARRAY || Array(plan_v).is_empty()) return actions;
	const Array plan = plan_v;
	const String what = plan[0];
	if (what == String("travel")) actions.append(Array::make(String("travel"), id, String("home")));
	else if (what == String("window")) {
		actions.append(Array::make(String("log"), String("RETAIL_HOMING_INSTANT ") + num(id) + String(" from ") + key));
		actions.append(Array::make(String("travel"), id, String("home")));
	} else if (what == String("countdown")) {
		homing[id] = plan[1];
		actions.append(Array::make(String("log"), String("RETAIL_HOMING ") + num(id) + String(" from ") + key));
	}
	return actions;
}

Array PlayRules::cancel_homing(Dictionary homing, int64_t id, const String &why) {
	// _cancel_homing: the player stays
	Array actions;
	if (!homing.has(id)) return actions;
	homing.erase(id);
	actions.append(Array::make(String("log"), String("RETAIL_HOMING_CANCEL ") + num(id) + String(" ") + why));
	return actions;
}

Variant PlayRules::homing_due(Dictionary homing, const Dictionary &locations, int64_t now) {
	// _finish_homing (each tick): a countdown that ran out goes Home; one whose
	// player left the room first is dropped
	const Variant due = FateRules::homing_due(homing, locations, now);
	if (due.get_type() != Variant::ARRAY) return Variant();
	Array actions;
	const Array ids = due;
	for (int64_t i = 0; i < ids.size(); ++i) actions.append(Array::make(String("travel"), ids[i], String("home")));
	return actions;
}

Variant PlayRules::quick_command(Dictionary player_quick, const Dictionary &ctx) {
	// _player_quick_command (/quick on a multiplayer server: a player's own,
	// for the portals they open; who may type it is the hub's)
	if (!ctx.has("id")) return Variant();
	const int64_t id = I(ctx["id"]);
	const bool current = TripFacts::quick_start(Variant(ctx.get("portal_keys", true)).booleanize(), player_quick.get(id, Variant()),
			Variant(ctx.get("server_quick", false)).booleanize(), ctx.get("character", Dictionary()));
	const Array answer = CommandRules::quick_command(String(ctx.get("text", String())), current);
	Array actions;
	const String line = answer[1];
	if (!Variant(answer[0]).booleanize()) {
		actions.append(Array::make(String("chat"), id, line, true));
		return actions;
	}
	const bool want = Variant(answer[2]).booleanize();
	player_quick[id] = want;
	actions.append(Array::make(String("log"), String("RETAIL_QUICK_PLAYER ") + String(want ? "on" : "off") + String(" by ") + num(id)));
	actions.append(Array::make(String("chat"), id, line, false));
	return actions;
}

Variant PlayRules::show_score(const Dictionary &character, const Dictionary &tables, const Dictionary &ctx) {
	// show_score: the ShowCharScore overlay (MissionRewards.score_sheet)
	Dictionary out;
	out["actions"] = Array();
	out["result"] = Dictionary();
	if (character.is_empty() || !ctx.has("id")) return out;
	const int64_t id = I(ctx["id"]);
	const bool fallen = Variant(ctx.get("fallen", false)).booleanize();
	const Dictionary simulator = character.get("_simulator", Dictionary());
	const Dictionary given = ctx.get("charprops", Dictionary());
	const Dictionary props = (given.is_empty() ? Dictionary(character.get("charprops", Dictionary())) : given).duplicate(true);
	const Variant sheet_v = MissionRewards::score_sheet(props, simulator, ctx.get("tiers", Array()), Variant(ctx.get("award", false)).booleanize(),
			tables.get("score_tables", Dictionary()));
	if (!is_dict(sheet_v)) return Variant();
	const Dictionary sheet = sheet_v;
	const String name = fallen ? String(ctx.get("name", String())) : String(character.get("username", String()));
	Dictionary xp;
	xp["totalscore"] = I(sheet["after"]);
	xp["deeds"] = I(sheet["deeds"]);
	Dictionary message;
	message["charprops"] = props;
	message["username"] = name;
	message["xplevelscore"] = xp;
	Array actions;
	actions.append(Array::make(String("char_score"), id, message));
	actions.append(Array::make(String("log"), String("RETAIL_SCORE ") + num(id) + String(" fallen=") + String(fallen ? "true" : "false") + String(" base=") +
			num(I(sheet["base"])) + String(" final=") + num(I(sheet["final"])) + String(" xp=") + num(I(sheet["before"])) + String("->") + num(I(sheet["after"]))));
	Dictionary result;
	result["final"] = I(sheet["final"]);
	result["before"] = I(sheet["before"]);
	result["after"] = I(sheet["after"]);
	out["actions"] = actions;
	out["result"] = result;
	return out;
}

void PlayRules::_bind_methods() {
	ClassDB::bind_static_method("PlayRules", D_METHOD("state_reply", "record", "client", "snapshot", "ctx"), &PlayRules::state_reply);
	ClassDB::bind_static_method("PlayRules", D_METHOD("input", "record", "client", "input", "ctx"), &PlayRules::input);
	ClassDB::bind_static_method("PlayRules", D_METHOD("held_replies", "client", "snapshot", "now"), &PlayRules::held_replies);
	ClassDB::bind_static_method("PlayRules", D_METHOD("settle", "record", "client", "ctx"), &PlayRules::settle);
	ClassDB::bind_static_method("PlayRules", D_METHOD("state_extras", "record", "client", "props", "ctx"), &PlayRules::state_extras);
	ClassDB::bind_static_method("PlayRules", D_METHOD("combo_claim", "client", "source", "ctx"), &PlayRules::combo_claim);
	ClassDB::bind_static_method("PlayRules", D_METHOD("level_xp"), &PlayRules::level_xp);
	ClassDB::bind_static_method("PlayRules", D_METHOD("start_homing", "homing", "ctx"), &PlayRules::start_homing);
	ClassDB::bind_static_method("PlayRules", D_METHOD("cancel_homing", "homing", "id", "why"), &PlayRules::cancel_homing);
	ClassDB::bind_static_method("PlayRules", D_METHOD("homing_due", "homing", "locations", "now"), &PlayRules::homing_due);
	ClassDB::bind_static_method("PlayRules", D_METHOD("quick_command", "player_quick", "ctx"), &PlayRules::quick_command);
	ClassDB::bind_static_method("PlayRules", D_METHOD("show_score", "character", "tables", "ctx"), &PlayRules::show_score);
	ClassDB::bind_static_method("PlayRules", D_METHOD("close_portal", "portals", "key", "reason", "gates_on", "now"), &PlayRules::close_portal);
	ClassDB::bind_static_method("PlayRules", D_METHOD("entrance", "book", "run", "pressed_gate", "now", "capacity"), &PlayRules::entrance);
	ClassDB::bind_static_method("PlayRules", D_METHOD("travel", "book", "ctx"), &PlayRules::travel);
	ClassDB::bind_static_method("PlayRules", D_METHOD("press_span", "rtt_ms", "buffer_ms", "press_now_only"), &PlayRules::press_span);
}
