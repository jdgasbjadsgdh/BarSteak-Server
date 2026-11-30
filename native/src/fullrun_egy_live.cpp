// The Elite Graveyard's exploration rooms in C++ (research/docs/EGY_RUN_CPP_PORT.md):
// what full_map_worker.FullRunWorker builds for egy_run -- the shared
// ActorSession (fullrun_actors.cpp) with
//
// - GodotEnemies (full_map_worker.py): no reference NPC AI; a canister's
//   miniseeker is handed to the game as an `egy_actor` command;
// - Presentation (egy_run/presentation.py): body sound prefixes, danger
//   warnings, effect and canister sounds, each once per (phase, token);
// - ExplorationMechanics (egy_run/mechanics.py): danger fire cycles, force
//   fields and their generators, standing/rolling barrels, crane hooks and
//   their cargo, sensor canisters.
//
// A mechanism's state is kept as the Python dict it is (a Dictionary per
// object), so run_generation.runtime_terrain_ids walks the same values.

#include "fullrun_egy_live.h"

#include "fullrun_gen.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace godot;

namespace fullrun {
namespace egy {

namespace {

const double FIRE_WARNING_S = .990;
const int64_t FIRE_LIFETIME_MS = 1572;
const double GRAVITY = 340000.0;
const double TERMINAL = 160000.0;
const double BARREL_SPEED = 59000.0;
const double BARREL_HOP = -78000.0;

// SIM_DEFAULTS
const double FIRE_INITIAL_DELAY_S = 2.0;
const double FIRE_PHASE_SPREAD_S = 2.0;
const double FIRE_COOLDOWN_S = 4.0;
const int64_t SENSOR_RADIUS_MP = 240 * 256;
const double SENSOR_DELAY_S = .75;
// The normal Graveyard's sensor canister (gy_run's yellow room; no Elite room
// holds one): MEASURED 3 of 3 in the friend's recording, a hulk.seekercanister
// turns hulk.unstableseekercanister when a player comes near (250-258 px off
// for two; the third at 190-200 px) and splits into a mini-Seeker 2.04-2.05 s
// later (research/docs/GY_RUN_2026-11-21.md).
const double DORMANT_SENSOR_DELAY_S = 2.05;
const int64_t CARGO_SMALL_DAMAGE = 250;
const int64_t FIELD_PAIR_TOLERANCE_MP = 1024;

Variant pget(const Dictionary &d, const char *k, const Variant &f = (int64_t)0) { return d.has(k) ? d[k] : f; }
double n(const Variant &v) { return gen::num(v); }

Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}

void setdefault(Dictionary &d, const char *k, const Variant &v) {
	if (!d.has(k)) {
		d[k] = v;
	}
}

// batch.modify(oid, key, boolval= / stringval= / intval=int(value))
void modify_value(DeltaBatch &batch, int64_t oid, const String &key, const Variant &value) {
	if (value.get_type() == Variant::BOOL) {
		batch.modify(oid, key, Variant(), value);
	} else if (value.get_type() == Variant::STRING) {
		batch.modify(oid, key, Variant(), Variant(), value);
	} else {
		batch.modify(oid, key, py::to_int(value));
	}
}

// interactions.can_interact
bool can_interact(const PlayerState *player) {
	if (player == nullptr || !player->alive) {
		return false;
	}
	const Dictionary &raw = player->raw;
	if (py::truthy(raw.get("spectator", Variant())) || raw.get("loaded", true) == Variant(false) || py::truthy(raw.get("interaction_blocked", Variant()))) {
		return false;
	}
	if (raw.get("vid", Variant()) != Variant("assassin") && !py::eq(raw.get("player_type", Variant()), (int64_t)2)) {
		return true;
	}
	if (raw.has("action_type")) {
		Variant a = raw["action_type"];
		return !(a == Variant("FlailSpinAction") || a == Variant("DashAction") || a == Variant("DashDownAction"));
	}
	Variant anim = raw.get("animprops", Variant());
	Dictionary animation = anim.get_type() == Variant::DICTIONARY ? (Dictionary)anim : Dictionary();
	Variant id = animation.has("animid_") ? animation["animid_"] : animation.get("animid", Variant());
	for (int64_t blocked : { 10, 11, 12, 13, 14, 19, 24, 29 }) {
		if (py::eq(id, blocked)) {
			return false;
		}
	}
	return true;
}

// ------------------------------------------------------------------ presentation

class EgyPresentation : public Presentation {
public:
	explicit EgyPresentation(ActorSession *p_host) : host(p_host) {}
	ActorSession *host;
	// _once's seen lists: on the actor's row while it is live, else the
	// presentation's own (_states)
	std::map<int64_t, std::vector<std::string>> row_seen, loose_seen;

	bool once(int64_t oid, const std::string &phase, const std::string &token) {
		std::vector<std::string> &seen = host->actor(oid) != nullptr ? row_seen[oid] : loose_seen[oid];
		std::string key = phase + '\x1f' + token;
		if (std::find(seen.begin(), seen.end(), key) != seen.end()) {
			return false;
		}
		seen.push_back(key);
		if (seen.size() > 64) {
			seen.erase(seen.begin(), seen.end() - 64);
		}
		return true;
	}

	void modify(int64_t oid, const String &key, const Variant &value) {
		Actor *row = host->actor(oid);
		if (row != nullptr) {
			row->props[key.to_lower()] = value;
		}
		modify_value(host->batch, oid, key, value);
	}

	void animation(int64_t oid, int64_t anim, int64_t time_ms) {
		host->batch.animprops(oid, anim, time_ms, false, 0);
		Actor *row = host->actor(oid);
		if (row != nullptr) {
			row->props["animprops"] = dict({ { "animid", anim }, { "time", time_ms } });
		}
	}

	void sound(int64_t oid, const String &name) { host->batch.sound(oid, name, 0); }

	void body_created(int64_t oid) override {
		Actor *row = host->actor(oid);
		if (row == nullptr) {
			return;
		}
		String vid = row->vid;
		if (!once(oid, "body-created", "s:" + py::utf8(vid))) {
			return;
		}
		static const std::map<std::string, const char *> prefixes = {
			{ "hulk.scavengergunman", "hulk.lizard" }, { "hulk.scavengershotgunner", "hulk.lizard" },
			{ "hulk.scavengermissiler", "hulk.lizard" }, { "hulk.scavengercommando", "hulk.lizard" },
			{ "hulk.rpgscavenger", "hulk.lizard" }, { "hulk.scavengerengineer", "hulk.lizard" },
			{ "hulk.scavengershredder", "hulk.lizard" }, { "hulk.scavengerwaller", "hulk.lizard" },
			{ "hulk.scavengershredderenergy", "hulk.elizard" }, { "hulk.scavengerwallerenergy", "hulk.elizard" },
			{ "hulk.cranehooksmall", "hulk.cranehook" }, { "hulk.cranehooklarge", "hulk.cranehook" },
		};
		auto f = prefixes.find(py::utf8(vid));
		if (f != prefixes.end() && !py::truthy(row->props.get("soundprefix", Variant()))) {
			modify(oid, "SOUNDPREFIX", f->second);
		}
	}

	bool effect_created(int64_t oid, const String &vid) {
		if (!once(oid, "effect-created", "s:" + py::utf8(vid))) {
			return false;
		}
		static const std::map<std::string, const char *> sounds = {
			{ "hulk.sshotx", "hulk.shotx" }, { "hulk.smissilex", "hulk.missilex" }, { "hulk.grenadex", "hulk.grenadex" },
			{ "hulk.barrelx", "hulk.barrelx" }, { "hulk.cannonshotx", "hulk.mortarx" }, { "hulk.cannonshotenergyx", "hulk.mortarex" },
			{ "hulk.grenadepulse", "hulk.grenadebounce" }, { "hulk.minispawn", "hulk.miniseekergen" },
		};
		auto f = sounds.find(py::utf8(vid));
		if (f == sounds.end()) {
			return false;
		}
		sound(oid, f->second);
		return true;
	}

	bool canister_opened(int64_t child) {
		if (!once(child, "canister-opened", "s:birth")) {
			return false;
		}
		sound(child, "hulk.canisterdeath");
		return true;
	}

	bool danger_warning(int64_t oid, double token) {
		Actor *row = host->actor(oid);
		String vid = row != nullptr ? row->vid : String();
		if (!(vid == "hulk.danger" || vid == "hulk.danger64h" || vid == "hulk.danger64w" || vid == "hulk.danger96h" || vid == "hulk.danger96w")) {
			return false;
		}
		if (!once(oid, "danger-warning", "f:" + py::float_repr(token))) {
			return false;
		}
		animation(oid, vid == "hulk.danger64h" ? 0 : 1, 990);
		return true;
	}
};

// ------------------------------------------------------------------ enemies

// full_map_worker.GodotEnemies
class GodotEnemies : public Controller {
public:
	explicit GodotEnemies(ActorSession *p_host) : host(p_host) {}
	ActorSession *host;

	Dictionary status() override { return dict({ { "ai", "godot" }, { "reference_npc_ticks", (int64_t)0 } }); }

	bool add_actor(int64_t oid) override {
		Actor *row = host->actor(oid);
		Dictionary command = dict({ { "kind", "egy_actor" }, { "id", oid }, { "props", row != nullptr ? row->props : Dictionary() } });
		host->bridge->commands.push_back(command);
		return true;
	}
};

// ------------------------------------------------------------------ mechanics

class Mechanics : public Controller {
public:
	explicit Mechanics(ActorSession *p_host) : host(p_host), presentation(static_cast<EgyPresentation *>(p_host->presentation.get())) {}
	ActorSession *host;
	EgyPresentation *presentation;
	// self.states (self.rows has the same keys, in the same order)
	Dictionary states;
	// self.effects
	std::vector<int64_t> effect_order;
	std::set<int64_t> effect_set;

	void fail(const std::string &message) {
		if (host->error.empty()) {
			host->error = message;
		}
		if (host->server->error.empty()) {
			host->server->error = message;
		}
	}

	struct Rect {
		double x, y, w, h;
	};
	static Rect rect(const Actor *row) { return { row->pos[0], row->pos[1], row->w(), row->h() }; }

	bool tmpl(const String &vid, Dictionary *out) {
		Dictionary templates = host->pack->dynamic_templates();
		if (!templates.has(vid)) {
			fail("EGY mechanism requires missing template: " + py::utf8(vid));
			return false;
		}
		Dictionary p = templates[vid];
		if (p.is_empty() || pget(p, "vid", vid) != Variant(vid)) {
			fail("EGY mechanism requires missing template: " + py::utf8(vid));
			return false;
		}
		*out = py::deepcopy(p);
		return true;
	}

	Dictionary state(int64_t oid, const String &kind) {
		Dictionary s = states.has(oid) ? (Dictionary)states[oid] : dict({ { "kind", kind } });
		setdefault(s, "kind", kind);
		states[oid] = s;
		return s;
	}

	// _set: each (KEY, value) into the row's props and the Delta
	void set(int64_t oid, std::initializer_list<std::pair<const char *, Variant>> values) {
		Actor *row = host->actor(oid);
		if (row == nullptr) {
			return;
		}
		for (auto &kv : values) {
			String key = kv.first;
			row->props[key.to_lower()] = kv.second;
			if (key == "VID") {
				row->vid = kv.second;
			}
			modify_value(host->batch, oid, key, kv.second);
		}
	}

	void retire(int64_t oid, const Variant &reason = "INTERNAL", bool native = false) {
		if (states.has(oid)) {
			Dictionary s = states[oid];
			if (py::truthy(s.get("retired", Variant()))) {
				return;
			}
			s["retired"] = true;
		}
		host->retire(oid, reason, native);
	}

	Dictionary effect(int64_t oid, const String &kind) {
		host->created_at_end(oid);
		Dictionary s = state(oid, kind);
		Actor *row = host->actor(oid);
		double lifetime = row != nullptr ? n(row->props.get("lifetime", (int64_t)500)) : 500.0;
		setdefault(s, "expires", host->room_time + lifetime / 1000.);
		const int64_t *deadline = host->lifetimes.find(oid);
		if (deadline != nullptr) {
			setdefault(s, "expires_ms", *deadline);
			s["expires"] = n(s["expires_ms"]) / 1000.;
		}
		if (!effect_set.count(oid)) {
			effect_set.insert(oid);
			effect_order.push_back(oid);
		}
		return s;
	}

	static std::vector<std::pair<double, double>> fire_points(const Actor *row) {
		Rect r = rect(row);
		std::vector<std::pair<double, double>> out;
		int64_t rows_n = std::max((int64_t)1, (int64_t)std::ceil((r.h - 12288) / 8192) + 1);
		int64_t cols_n = std::max((int64_t)1, (int64_t)std::ceil((r.w - 12288) / 8192) + 1);
		for (int64_t iy = 0; iy < rows_n; iy++) {
			for (int64_t ix = 0; ix < cols_n; ix++) {
				out.push_back({ r.x + std::min((double)(ix * 8192), std::max(0.0, r.w - 12288)),
						r.y + std::min((double)(iy * 8192), std::max(0.0, r.h - 12288)) });
			}
		}
		return out;
	}

	void prepare() override {
		double now = host->room_time;
		std::vector<int64_t> ids(host->actors.order);
		for (int64_t oid : ids) {
			if (host->actor(oid) == nullptr) {
				continue;
			}
			presentation->body_created(oid);
			Actor *row = host->actor(oid);
			String vid = row->vid;
			Dictionary t;
			if (vid.begins_with("hulk.danger") && vid != "hulk.dangerfire" && vid != "hulk.dangerpanel") {
				if (!tmpl("hulk.dangerfire", &t)) {
					return;
				}
				Dictionary s = state(oid, "danger");
				setdefault(s, "phase", "cooldown");
				double deadline = now + FIRE_INITIAL_DELAY_S + host->rng.random() * FIRE_PHASE_SPREAD_S;
				setdefault(s, "deadline", deadline);
				setdefault(s, "children", Array());
				set(oid, { { "DAMAGE", (int64_t)0 }, { "HITBOXDAMAGE", (int64_t)0 } });
			} else if (vid == "hulk.ffield") {
				state(oid, "field");
			} else if (vid == "hulk.fgen") {
				state(oid, "generator");
				if (row->hp.get_type() == Variant::NIL) {
					row->hp = row->props.get("hitpoints", (int64_t)3000);
				}
			} else if (vid == "hulk.standingbarrel" || vid == "hulk.leaningbarrel" || vid == "hulk.rollingbarrel") {
				if (!tmpl("hulk.barrelx", &t) || !tmpl("hulk.rollingbarrel", &t)) {
					return;
				}
				Dictionary s = state(oid, "barrel");
				setdefault(s, "phase", vid.ends_with("rollingbarrel") ? "rolling" : "standing");
				if (s["phase"] == Variant("standing")) {
					if (row->hp.get_type() == Variant::NIL) {
						row->hp = row->props.get("hitpoints", (int64_t)100);
					}
					set(oid, { { "INTERACT", (int64_t)1 } });
				} else if (row->vel[0] == 0.0 && row->vel[1] == 0.0) {
					row->vel[0] = BARREL_SPEED * (py::eq(row->props.get("facing", Variant()), (int64_t)180) ? -1 : 1);
					row->vel[1] = 0.0;
				}
			} else if (vid == "hulk.cranehooklarge" || vid == "hulk.cranehooksmall") {
				Dictionary s = state(oid, "hook");
				setdefault(s, "cargo", Array());
				if (row->hp.get_type() == Variant::NIL) {
					row->hp = row->props.get("hitpoints", (int64_t)10);
				}
			} else if (vid.begins_with("hulk.cargopod")) {
				Variant move = row->props.get("move", Variant());
				Variant parent;
				if (py::truthy(move) && move.get_type() == Variant::DICTIONARY) {
					parent = py::get(((Dictionary)move).get("relativeto", Dictionary()), "objid");
				}
				Dictionary s = state(oid, "cargo");
				setdefault(s, "parent", parent);
				setdefault(s, "phase", parent.get_type() != Variant::NIL ? "hanging" : "falling");
				if (s["phase"] == Variant("hanging")) {
					set(oid, { { "DAMAGE", (int64_t)0 }, { "HITBOXDAMAGE", (int64_t)0 } });
				}
			} else if (vid == "hulk.unstableseekercanister" || vid == "hulk.seekercanister") {
				if (!tmpl("hulk.miniseeker", &t)) {
					return;
				}
				Dictionary s = state(oid, "sensor");
				setdefault(s, "phase", "idle");
			} else if (vid == "hulk.barrelx" || vid == "hulk.dangerfire") {
				effect(oid, vid == "hulk.dangerfire" ? "fire" : "blast");
			}
		}
		if (!pair_fields()) {
			return;
		}
		// fire already burning in the room joins its danger panel
		std::map<std::pair<double, double>, int64_t> points;
		Array keys = states.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			int64_t oid = keys[i];
			if (((Dictionary)states[keys[i]])["kind"] != Variant("danger")) {
				continue;
			}
			Actor *row = host->actor(oid);
			if (row == nullptr) {
				continue;
			}
			for (auto &pt : fire_points(row)) {
				points.emplace(pt, oid);
			}
		}
		for (int64_t child : effect_order) {
			Dictionary e = states[child];
			if (e["kind"] != Variant("fire")) {
				continue;
			}
			Actor *row = host->actor(child);
			if (row == nullptr) {
				continue;
			}
			auto f = points.find({ row->pos[0], row->pos[1] });
			if (f == points.end()) {
				continue; // initial_fire_unpaired
			}
			Dictionary s = states[f->second];
			Array children = s["children"];
			if (!children.has(child)) {
				children.push_back(child);
			}
			Variant expires = e["expires"];
			Variant current = s["phase"] == Variant("active") ? s["deadline"] : Variant((int64_t)0);
			s["deadline"] = n(current) > n(expires) ? current : expires;
			Variant expires_ms = e.get("expires_ms", Variant());
			if (expires_ms.get_type() != Variant::NIL) {
				Variant prior = s.get("deadline_ms", (int64_t)0);
				s["deadline_ms"] = n(prior) > n(expires_ms) ? prior : expires_ms;
			}
			s["phase"] = "active";
		}
		keys = states.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary s = states[keys[i]];
			if (s["kind"] != Variant("cargo") || s.get("phase", Variant()) != Variant("hanging")) {
				continue;
			}
			Variant parent = s["parent"];
			Variant hook_value = parent.get_type() == Variant::NIL ? Variant() : states.get(parent, Variant());
			if (hook_value.get_type() != Variant::DICTIONARY || ((Dictionary)hook_value)["kind"] != Variant("hook")) {
				fail("EGY cargo " + py::utf8(py::to_str(keys[i])) + " references missing cranehook " + py::utf8(py::to_str(parent)));
				return;
			}
			Array cargo = ((Dictionary)hook_value)["cargo"];
			if (!cargo.has(keys[i])) {
				cargo.push_back(keys[i]);
			}
		}
	}

	bool pair_fields() {
		std::set<int64_t> used;
		Array keys = states.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			int64_t oid = keys[i];
			Dictionary s = states[keys[i]];
			if (s["kind"] != Variant("field") || py::truthy(s.get("retired", Variant()))) {
				continue;
			}
			Array ends;
			if (py::truthy(s.get("ends", Variant()))) {
				ends = ((Array)s["ends"]).duplicate(false);
			} else {
				Actor *field = host->actor(oid);
				if (field == nullptr) {
					fail("EGY ffield " + std::to_string(oid) + " is not live");
					return false;
				}
				Rect f = rect(field);
				for (int side : { -1, 1 }) {
					bool found = false;
					double best = 0;
					int64_t best_gid = 0;
					for (int64_t j = 0; j < keys.size(); j++) {
						int64_t gid = keys[j];
						if (((Dictionary)states[keys[j]])["kind"] != Variant("generator") || used.count(gid) || ends.has(gid)) {
							continue;
						}
						Actor *gen_row = host->actor(gid);
						if (gen_row == nullptr) {
							continue;
						}
						Rect g = rect(gen_row);
						double error = std::abs((side < 0 ? g.x + g.w : g.x) - (side < 0 ? f.x : f.x + f.w));
						error += std::abs(g.y + g.h - f.y - f.h);
						if (!found || error < best || (error == best && gid < best_gid)) {
							found = true;
							best = error;
							best_gid = gid;
						}
					}
					if (!found || best > FIELD_PAIR_TOLERANCE_MP) {
						fail("EGY ffield " + std::to_string(oid) + " has no adjacent " + (side < 0 ? "left" : "right") + " fgen");
						return false;
					}
					ends.push_back(best_gid);
				}
				s["ends"] = ends;
			}
			for (int64_t e = 0; e < ends.size(); e++) {
				Variant gid = ends[e];
				if (!states.has(gid) || ((Dictionary)states[gid])["kind"] != Variant("generator")) {
					fail("EGY ffield " + std::to_string(oid) + " has missing saved endpoint");
					return false;
				}
				((Dictionary)states[gid])["field"] = oid;
				used.insert(py::to_int(gid));
			}
		}
		return true;
	}

	void open_field(int64_t gid, bool native) {
		Dictionary s = states[gid];
		Variant fid = s.get("field", Variant());
		if (fid.get_type() == Variant::NIL || !states.has(fid)) {
			fail("EGY generator " + std::to_string(gid) + " is not linked to a field");
			return;
		}
		Dictionary group = states[fid];
		if (py::truthy(group.get("opened", Variant()))) {
			return;
		}
		group["opened"] = true;
		std::vector<int64_t> ids = { py::to_int(fid) };
		Array ends = group["ends"];
		for (int64_t i = 0; i < ends.size(); i++) {
			ids.push_back(py::to_int(ends[i]));
		}
		for (int64_t oid : ids) {
			set(oid, { { "TERRAINTYPE", (int64_t)0 }, { "BLOCKTYPE", (int64_t)0 }, { "DAMAGE", (int64_t)0 } });
			retire(oid, oid == gid ? "HITPOINTS" : "INTERNAL", native && oid == gid);
		}
	}

	void step_fire(int64_t oid, Dictionary s, double now) {
		bool due;
		Variant deadline_ms = s.get("deadline_ms", Variant());
		if (s["phase"] == Variant("active") && deadline_ms.get_type() != Variant::NIL) {
			due = host->wire_end_ms >= py::to_int(deadline_ms);
		} else {
			due = now + 1e-9 >= n(s["deadline"]);
		}
		if (!due) {
			return;
		}
		String phase = s["phase"];
		if (phase == "cooldown") {
			s["phase"] = "warning";
			s["deadline"] = now + FIRE_WARNING_S;
			presentation->danger_warning(oid, n(s["deadline"]));
		} else if (phase == "warning") {
			Dictionary p;
			if (!tmpl("hulk.dangerfire", &p)) {
				return;
			}
			Variant lifetime = pget(p, "lifetime", FIRE_LIFETIME_MS);
			s["phase"] = "active";
			s["deadline"] = now + n(lifetime) / 1000.;
			Array children;
			s["children"] = children;
			Actor *row = host->actor(oid);
			std::vector<std::pair<double, double>> points = fire_points(row);
			for (auto &pt : points) {
				Dictionary changes = dict({ { "damage", pget(p, "damage", (int64_t)30) }, { "hitboxdamage", (int64_t)0 }, { "lifetime", lifetime } });
				int64_t child = host->create("hulk.dangerfire", pt.first, pt.second, oid, changes);
				effect(child, "fire");
				children.push_back(child);
			}
			bool all = !children.is_empty();
			Variant best;
			for (int64_t i = 0; i < children.size(); i++) {
				Variant ms = ((Dictionary)states[children[i]]).get("expires_ms", Variant());
				if (ms.get_type() == Variant::NIL) {
					all = false;
					break;
				}
				if (best.get_type() == Variant::NIL || n(ms) > n(best)) {
					best = ms;
				}
			}
			if (all) {
				s["deadline_ms"] = best;
				s["deadline"] = n(best) / 1000.;
			}
		} else {
			Array children = s["children"];
			for (int64_t i = 0; i < children.size(); i++) {
				int64_t child = children[i];
				if (host->actor(child) != nullptr) {
					set(child, { { "DAMAGE", (int64_t)0 }, { "HITBOXDAMAGE", (int64_t)0 } });
					retire(child, "LIFETIME");
				}
			}
			s["phase"] = "cooldown";
			s["deadline"] = now + FIRE_COOLDOWN_S;
			s["children"] = Array();
			s.erase("deadline_ms");
		}
	}

	void explode(int64_t oid, const Variant &reason = "DAMAGES", bool native = false) {
		Dictionary s = states[oid];
		if (py::truthy(s.get("spent", Variant()))) {
			return;
		}
		Dictionary t;
		if (!tmpl("hulk.barrelx", &t)) {
			return;
		}
		s["spent"] = true;
		Actor *row = host->actor(oid);
		if (row != nullptr) {
			Rect r = rect(row);
			double bw = n(pget(t, "wmp", (int64_t)24576)), bh = n(pget(t, "hmp", (int64_t)24576));
			Dictionary changes = dict({ { "damage", pget(t, "damage", (int64_t)1000) }, { "lifetime", pget(t, "lifetime", (int64_t)500) }, { "ownertype", (int64_t)1 } });
			int64_t blast = host->create("hulk.barrelx", r.x + (r.w - bw) / 2, r.y + (r.h - bh) / 2, oid, changes);
			effect(blast, "blast");
			presentation->effect_created(blast, "hulk.barrelx");
		}
		retire(oid, reason, native);
	}

	Dictionary still_move() {
		Dictionary vel = dict({ { "xvel", (int64_t)0 }, { "yvel", (int64_t)0 } });
		return host->normalize("Properties_Move", dict({ { "vel", vel } }));
	}

	void release_cargo(int64_t oid) {
		Dictionary s = states[oid];
		if (s.get("phase", Variant()) != Variant("hanging")) {
			return;
		}
		Actor *row = host->actor(oid);
		String vid;
		if (row != nullptr) {
			row->props.erase("move");
			row->vel[0] = row->vel[1] = 0.0;
			vid = row->vid;
		}
		s["phase"] = "falling";
		s["released_at"] = host->room_time;
		int64_t damage = vid == "hulk.cargopodlarge" ? 1000 : vid == "hulk.cargopodmedium" ? 500 : CARGO_SMALL_DAMAGE;
		set(oid, { { "DAMAGE", damage }, { "REMOVETYPE", (int64_t)7 } });
		host->batch.modify(oid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", still_move(), 0);
	}

	void spawn_sensor(int64_t oid, bool native = false) {
		Dictionary s = states[oid];
		if (py::truthy(s.get("spent", Variant()))) {
			return;
		}
		Dictionary t;
		if (!tmpl("hulk.miniseeker", &t)) {
			return;
		}
		Actor *row = host->actor(oid);
		Rect r = row != nullptr ? rect(row) : Rect{ 0, 0, 0, 0 };
		double mw = n(pget(t, "wmp", (int64_t)16384)), mh = n(pget(t, "hmp", (int64_t)16384));
		// (the template's: the Elite's 350 / 40, the normal run's own, fullrun_gy.cpp)
		Dictionary changes = dict({ { "hitpoints", pget(t, "hitpoints", (int64_t)350) }, { "damage", pget(t, "damage", (int64_t)40) },
				{ "ownertype", (int64_t)2 }, { "blocktype", (int64_t)2 } });
		int64_t child = host->create("hulk.miniseeker", r.x + (r.w - mw) / 2, r.y + r.h - mh, oid, changes);
		s["spent"] = true;
		s["phase"] = "spent";
		s["child"] = child;
		retire(oid, "INTERNAL", native);
		host->enemies->add_actor(child);
		presentation->canister_opened(child);
		host->created_at_end(child);
	}

	// _fall: gravity in 20 ms slices against the room's live terrain
	void fall(int64_t oid, double dt, bool barrel) {
		double remaining = dt;
		while (remaining > 1e-8) {
			Actor *row = host->actor(oid);
			if (row == nullptr) {
				break;
			}
			double step = std::min(.02, remaining);
			remaining -= step;
			Rect r = rect(row);
			double x = r.x, y = r.y, w = r.w, h = r.h;
			double vx = row->vel[0], vy = row->vel[1];
			double nv = std::min(TERMINAL, vy + GRAVITY * step);
			double nx = x + vx * step, ny = y + (vy + nv) * step / 2.;
			bool nx_int = false, ny_int = false;
			bool hit = false;
			for (int64_t sid : host->actors.order) {
				const Actor *q = host->actor(sid);
				Variant terrain = q->props.get("terraintype", Variant());
				if (!(py::eq(terrain, (int64_t)1) || py::eq(terrain, (int64_t)2))) {
					continue;
				}
				double sx = q->pos[0], sy = q->pos[1], sw = q->w(), sh = q->h();
				if (std::abs(sx - x) < 1 && std::abs(sy - y) < 1 && std::abs(sw - w) < 1 && std::abs(sh - h) < 1) {
					continue;
				}
				if (y + h <= sy + 1 && ny + h >= sy && nv >= 0) {
					double frac = ny != y ? std::max(0., std::min(1., (sy - y - h) / (ny - y))) : 0.;
					double crossx = x + (nx - x) * frac;
					if (crossx < sx + sw && crossx + w > sx) {
						if (sy - h < ny) {
							ny = sy - h;
							ny_int = q->pos_int[1] && row->props.get("hmp", (int64_t)0).get_type() == Variant::INT;
						}
						hit = true;
					}
				}
				if (!py::eq(terrain, (int64_t)1) || std::max(y, ny) >= sy + sh || std::min(y + h, ny + h) <= sy) {
					continue;
				}
				if (vx > 0 && x + w <= sx + 1 && nx + w >= sx) {
					if (sx - w < nx) {
						nx = sx - w;
						nx_int = q->pos_int[0] && row->props.get("wmp", (int64_t)0).get_type() == Variant::INT;
					}
					hit = true;
				} else if (vx < 0 && x >= sx + sw - 1 && nx <= sx + sw) {
					if (sx + sw > nx) {
						nx = sx + sw;
						nx_int = q->pos_int[0] && q->props.get("wmp", (int64_t)0).get_type() == Variant::INT;
					}
					hit = true;
				}
			}
			row->pos[0] = nx;
			row->pos[1] = ny;
			row->pos_int[0] = nx_int;
			row->pos_int[1] = ny_int;
			row->props["xmp"] = py::round(nx);
			row->props["ymp"] = py::round(ny);
			row->vel[0] = vx;
			row->vel[1] = nv;
			if (hit) {
				host->batch.move_to(oid, py::round(nx), py::round(ny), std::max((int64_t)1, py::round(step * 1000)), 0);
				if (barrel) {
					explode(oid, "BLOCKED");
				} else {
					set(oid, { { "DAMAGE", (int64_t)0 }, { "HITBOXDAMAGE", (int64_t)0 }, { "TERRAINTYPE", (int64_t)0 } });
					retire(oid, "BLOCKED");
				}
				break;
			}
		}
		Actor *row = host->actor(oid);
		if (row != nullptr && dt > 0) {
			host->batch.move_to(oid, py::round(row->pos[0]), py::round(row->pos[1]), std::max((int64_t)1, py::round(dt * 1000)), 0);
		}
	}

	bool lifetime_due(int64_t oid, double expires) {
		int due = host->wire_lifetime_due(oid);
		return due < 0 ? host->room_time + 1e-9 >= expires : due == 1;
	}

	std::vector<const PlayerState *> live_players() {
		std::vector<const PlayerState *> out;
		if (!host->players.empty()) {
			for (const PlayerState *p : host->players) {
				if (p != nullptr && p->alive) {
					out.push_back(p);
				}
			}
		} else if (host->player != nullptr && host->player->alive) {
			out.push_back(host->player);
		}
		return out;
	}

	void step(double dt) override {
		if (!std::isfinite(dt) || dt < 0) {
			fail("EGY mechanics dt must be finite and nonnegative");
			return;
		}
		double now = host->room_time;
		Array keys = states.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			int64_t oid = keys[i];
			Dictionary s = states[keys[i]];
			if (host->actor(oid) == nullptr || py::truthy(s.get("retired", Variant()))) {
				continue;
			}
			String kind = s["kind"];
			if (kind == "danger") {
				step_fire(oid, s, now);
			} else if (kind == "barrel" && s["phase"] == Variant("rolling")) {
				fall(oid, dt, true);
			} else if (kind == "cargo" && s["phase"] == Variant("falling")) {
				fall(oid, dt, false);
			} else if (kind == "sensor") {
				if (s["phase"] == Variant("idle")) {
					Rect r = rect(host->actor(oid));
					for (const PlayerState *p : live_players()) {
						double px = (double)p->xmp + (double)p->wmp / 2, py_ = (double)p->ymp + (double)p->hmp / 2;
						double ax = std::max({ r.x - px, 0.0, px - r.x - r.w }), ay = std::max({ r.y - py_, 0.0, py_ - r.y - r.h });
						if (py::hypot(ax, ay) <= (double)SENSOR_RADIUS_MP) {
							s["phase"] = "triggered";
							s["deadline"] = now + SENSOR_DELAY_S;
							if (host->actor(oid)->vid == String("hulk.seekercanister")) {
								s["deadline"] = now + DORMANT_SENSOR_DELAY_S;
								set(oid, { { "VID", "hulk.unstableseekercanister" } });
							}
							break;
						}
					}
				}
				if (s["phase"] == Variant("triggered") && now >= n(s["deadline"])) {
					spawn_sensor(oid);
				}
			}
		}
		std::vector<int64_t> effects(effect_order);
		for (int64_t oid : effects) {
			Dictionary s = states[oid];
			if (py::truthy(s.get("retired", Variant())) || !lifetime_due(oid, n(s["expires"]))) {
				continue;
			}
			set(oid, { { "DAMAGE", (int64_t)0 }, { "HITBOXDAMAGE", (int64_t)0 } });
			retire(oid, "LIFETIME");
		}
	}

	bool interact(int64_t oid, const PlayerState *player) override {
		if (!can_interact(player)) {
			return false;
		}
		if (!states.has(oid)) {
			return false;
		}
		Dictionary s = states[oid];
		if (s["kind"] != Variant("barrel") || s.get("phase", Variant()) != Variant("standing") || py::truthy(s.get("spent", Variant()))) {
			return false;
		}
		Actor *row = host->actor(oid);
		if (row == nullptr || !player->alive) {
			return false;
		}
		Dictionary p;
		if (!tmpl("hulk.rollingbarrel", &p)) {
			return false;
		}
		Variant oldh = row->props.get("hmp", (int64_t)24576);
		Array pkeys = p.keys();
		for (int64_t i = 0; i < pkeys.size(); i++) {
			row->props[pkeys[i]] = p[pkeys[i]];
		}
		row->props.erase("move");
		Variant newh = pget(p, "hmp", (int64_t)16384);
		row->pos[1] += n(oldh) - n(newh);
		row->pos_int[1] = row->pos_int[1] && oldh.get_type() == Variant::INT && newh.get_type() == Variant::INT;
		row->props["xmp"] = py::round(row->pos[0]);
		row->props["ymp"] = py::round(row->pos[1]);
		int64_t facing = py::mod(player->facing, (int64_t)360);
		int direction = (90 < facing && facing < 270) ? -1 : 1;
		row->hp = Variant();
		row->vel[0] = direction * BARREL_SPEED;
		row->vel[1] = BARREL_HOP;
		s["phase"] = "rolling";
		set(oid, { { "VID", "hulk.rollingbarrel" }, { "WMP", pget(p, "wmp", (int64_t)16384) }, { "HMP", pget(p, "hmp", (int64_t)16384) },
						 { "DAMAGE", pget(p, "damage", (int64_t)150) }, { "HITBOXDAMAGE", (int64_t)0 }, { "OWNERTYPE", (int64_t)1 },
						 { "TERRAINTYPE", (int64_t)2 }, { "BLOCKTYPE", (int64_t)1 }, { "REMOVETYPE", (int64_t)7 }, { "HITPOINTS", (int64_t)-1 },
						 { "INTERACT", (int64_t)0 }, { "FACING", (int64_t)(direction < 0 ? 180 : 0) } });
		host->batch.modify(oid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", still_move(), 0);
		host->batch.modify(oid, "POSE", (int64_t)3, Variant(), Variant(), String(), Variant(), 0);
		row = host->actor(oid);
		host->batch.move_to(oid, py::round(row->pos[0]), py::round(row->pos[1]), (int64_t)1, 0);
		return true;
	}

	bool feedback(const Dictionary &event) override {
		String kind = py::to_str(event.get("kind", ""));
		Variant victim = event.has("victim") ? event["victim"] : event.has("objid") ? event["objid"] : event.get("id", (int64_t)0);
		int64_t oid = py::truthy(victim) ? py::to_int(victim) : 0;
		if (!states.has(oid)) {
			return false;
		}
		if (!(kind == "damage" || kind == "destroy" || kind == "client-damage" || kind == "client-destroy")) {
			return false;
		}
		Dictionary s = states[oid];
		Actor *row = host->actor(oid);
		if (py::truthy(s.get("retired", Variant())) || py::truthy(s.get("spent", Variant())) || row == nullptr) {
			return true;
		}
		bool destroy = kind.contains("destroy");
		if (!destroy) {
			Variant raw = event.has("value") ? event["value"] : event.get("val", (int64_t)0);
			int64_t value = py::truthy(raw) ? py::to_int(raw) : 0;
			if (value <= 0 || row->hp.get_type() == Variant::NIL) {
				return true;
			}
			int64_t hp = py::to_int(row->hp) - value;
			row->hp = hp;
			if (hp > 0) {
				set(oid, { { "HITPOINTS", hp } });
				return true;
			}
		}
		Variant reason = event.get("reason", "HITPOINTS");
		if (reason.get_type() == Variant::DICTIONARY) {
			Dictionary r = reason;
			reason = r.has("name") ? r["name"] : r.get("value", "HITPOINTS");
		}
		static const char *names[] = { nullptr, "INTERNAL", "HITPOINTS", "SHIELD", "DAMAGES", "BLOCKED", "LIFETIME", "CANCEL" };
		String why;
		bool numeric = reason.get_type() == Variant::INT || reason.get_type() == Variant::BOOL || reason.get_type() == Variant::FLOAT;
		double value = n(reason);
		if (numeric && value >= 1 && value <= 7 && value == std::floor(value)) {
			why = names[(int)value];
		} else {
			why = py::to_str(reason).replace("DESTROYREASON_", "");
		}
		String state_kind = s["kind"];
		if (state_kind == "generator") {
			open_field(oid, destroy);
		} else if (state_kind == "hook") {
			Array cargo = s["cargo"];
			for (int64_t i = 0; i < cargo.size(); i++) {
				release_cargo(cargo[i]);
			}
			retire(oid, why, destroy);
		} else if (state_kind == "barrel" && why != "INTERNAL") {
			explode(oid, why, destroy);
		} else if (state_kind == "sensor" && (why == "HITPOINTS" || why == "BLOCKED" || why == "DAMAGES" || why == "LIFETIME")) {
			spawn_sensor(oid, destroy);
		} else {
			retire(oid, why, destroy);
		}
		return true;
	}

	Dictionary status() override {
		Dictionary counts;
		int64_t opened = 0, exploded = 0, split = 0;
		Array keys = states.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary s = states[keys[i]];
			String kind = s["kind"];
			if (host->actor(keys[i]) != nullptr && !py::truthy(s.get("retired", Variant()))) {
				counts[kind] = (int64_t)counts.get(kind, (int64_t)0) + 1;
			}
			opened += py::truthy(s.get("opened", Variant())) ? 1 : 0;
			exploded += (kind == "barrel" && py::truthy(s.get("spent", Variant()))) ? 1 : 0;
			split += (kind == "sensor" && py::truthy(s.get("spent", Variant()))) ? 1 : 0;
		}
		Dictionary sim = dict({ { "fire_initial_delay_s", FIRE_INITIAL_DELAY_S }, { "fire_phase_spread_s", FIRE_PHASE_SPREAD_S },
				{ "fire_cooldown_s", FIRE_COOLDOWN_S }, { "sensor_radius_mp", SENSOR_RADIUS_MP }, { "sensor_delay_s", SENSOR_DELAY_S },
				{ "cargo_small_damage", CARGO_SMALL_DAMAGE }, { "field_pair_tolerance_mp", FIELD_PAIR_TOLERANCE_MP } });
		return dict({ { "counts", counts }, { "fieldsOpened", opened }, { "barrelsExploded", exploded }, { "sensorsSplit", split }, { "sim", sim } });
	}

	// vars(ExplorationMechanics) as run_generation walks them: rows (each
	// row as the host keeps it), states, effects
	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		Array keys = states.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			int64_t oid = keys[i];
			if (terrain.count(oid)) {
				out.insert(oid);
			}
			const Actor *row = host->actors.find(oid);
			if (row == nullptr) {
				continue;
			}
			Dictionary mirror;
			mirror["id"] = oid;
			mirror["objid"] = oid;
			mirror["props"] = row->props;
			Array pos;
			for (int k = 0; k < 2; k++) {
				pos.push_back(row->pos_int[k] ? Variant((int64_t)row->pos[k]) : Variant(row->pos[k]));
			}
			mirror["pos"] = pos;
			terrain_visit(mirror, terrain, out);
		}
		terrain_visit(states, terrain, out);
	}
};

} // namespace

std::unique_ptr<Runtime> exploration(Transport *server, RoomInstance *instance, Bridge *bridge, Pack *pack, std::string *error) {
	auto session = std::make_unique<ActorSession>(server, instance, bridge, pack, "egy_run",
			[](ActorSession *host) { return std::make_unique<GodotEnemies>(host); },
			[](ActorSession *host) { return std::make_unique<Mechanics>(host); },
			[](ActorSession *host) { return std::make_unique<EgyPresentation>(host); });
	if (!session->error.empty()) {
		*error = session->error;
	}
	return session;
}

} // namespace egy
} // namespace fullrun
