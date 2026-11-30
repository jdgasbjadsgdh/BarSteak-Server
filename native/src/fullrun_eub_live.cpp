// The Elite Undercity's exploration rooms in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// eub_run/enemies.py ExplorationEnemies (Dumb's actor host on the room's own
// terrain, with its _Batch), mechanics.py, presentation.py, and session.py's
// wave-chamber binding.

#include "fullrun_eub_live.h"

#include "fullrun_dumb.h"
#include "fullrun_eub_gen.h"
#include "fullrun_gen.h"
#include "fullrun_pylit.h"

#include <algorithm>
#include <cmath>

using namespace godot;

namespace fullrun {
namespace eub {

namespace {

double num(const Variant &v) { return gen::num(v); }
Variant pget(const Dictionary &d, const char *k, const Variant &f = (int64_t)0) { return d.has(k) ? d[k] : f; }
double pmax(double a, double b) { return b > a ? b : a; }
double pmin(double a, double b) { return b < a ? b : a; }

Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}

bool hp_death(const Variant &r) {
	return (r.get_type() == Variant::INT && (int64_t)r == 2) || r == Variant("HITPOINTS") || r == Variant("DESTROYREASON_HITPOINTS");
}
bool overlap(const double a[4], const double b[4]) { return a[0] < b[0] + b[2] && a[0] + a[2] > b[0] && a[1] < b[1] + b[3] && a[1] + a[3] > b[1]; }

String py_source(Archive &archive, const std::string &path) {
	PackedByteArray bytes = archive.read(path);
	return String::utf8((const char *)bytes.ptr(), bytes.size());
}

void apply_variant(Archive &archive, Dictionary &literals, const std::string &path) {
	Variant value = literals;
	archive.apply(value, path);
}

// ---------------------------------------------------------------- presentation

class EubPresentation : public Presentation {
public:
	explicit EubPresentation(ActorSession *p_host) : host(p_host) {}
	ActorSession *host;

	void modify(int64_t oid, const String &key, const Variant &value) {
		Actor *row = host->actor(oid);
		if (row == nullptr) {
			return;
		}
		row->props[key] = value;
		if (key == "vid") {
			row->vid = value;
		}
		if (key == "hitpoints") {
			row->hp = value;
		}
		String upper = key.to_upper();
		if (value.get_type() == Variant::BOOL) {
			host->batch.modify(oid, upper, Variant(), value);
		} else if (value.get_type() == Variant::STRING) {
			host->batch.modify(oid, upper, Variant(), Variant(), value);
		} else {
			host->batch.modify(oid, upper, py::to_int(value));
		}
	}
	int64_t action_offset(bool at_end) { return at_end && host->in_step && host->room_time > host->frame_start ? host->slice_ms : 0; }
	void anim(int64_t oid, int64_t slot, int64_t duration, bool at_end = false) {
		if (host->actors.has(oid)) {
			host->batch.modify(oid, "ANIMPROPS", Variant(), Variant(), Variant(), "AnimationProperties", dict({ { "animid_", slot }, { "time_", duration } }),
					action_offset(at_end));
		}
	}
	void sound(int64_t oid, const String &name, bool at_end = false, std::optional<int64_t> offset = std::nullopt) {
		if (host->actors.has(oid)) {
			host->batch.sound(oid, name, offset ? *offset : action_offset(at_end));
		}
	}
	void shield_shot(int64_t oid) { anim(oid, 3, 77, true); }
	double sweeper_prepare(int64_t oid) {
		anim(oid, 1, 1386, true);
		return 1.122;
	}
	double wall_turret_prepare(int64_t oid, int64_t slot) {
		anim(oid, slot, 2640, true);
		return 2.310;
	}
};

EubPresentation *presentation_of(ActorSession *host) { return static_cast<EubPresentation *>(host->presentation.get()); }

class EubMechanics;

// ---------------------------------------------------------------- enemies

class EubEnemies : public Controller, public DumbHost {
public:
	ActorSession *host;
	Dictionary profiles;
	std::string source_role;
	std::set<int64_t> owned, seen;
	struct Special {
		std::string species;
		double next;
		std::string phase = "idle";
		int64_t volley = 0;
		int64_t direction;
		bool has_fire = false;
		double fire = 0;
		Array flight;
		bool has_shot_at = false;
		double shot_at = 0;
		int64_t left = 0;
	};
	OrderedMap<int64_t, Special> special;
	struct Custom {
		bool ricochet = false;
		double origin[2] = { 0, 0 };
		double born = 0;
		int64_t direction = 1;
	};
	OrderedMap<int64_t, Custom> custom;
	int64_t spawn_creator = 0;
	std::unique_ptr<DumbWave> controller;
	bool wave_started = false;
	struct WavePending {
		double at;
		String species;
		double pos[2];
		int64_t fx;
	};
	std::vector<WavePending> wave_pending;
	// wave_rules roster "exact" (retail_floors): each wave spawns exactly its
	// species_counts, in random order (dumb_normal_wave's rosters)
	std::vector<String> roster_bag;
	int64_t roster_wave = -1;
	void fill_roster() {
		if (!controller || wave_rules.get("roster", Variant()) != Variant("exact") || controller->wave == roster_wave) {
			return;
		}
		roster_wave = controller->wave;
		roster_bag.clear();
		Dictionary counts = controller->row.get("species_counts", Dictionary());
		Array names = counts.keys();
		names.sort();
		for (int64_t i = 0; i < names.size(); i++) {
			for (int64_t k = py::to_int(counts[names[i]]); k > 0; k--) {
				roster_bag.push_back(names[i]);
			}
		}
		rng->shuffle(roster_bag);
	}
	EubMechanics *mechanics_ptr = nullptr;
	Dictionary wave_rules;
	// mechanics' lifts (step_elevators state), shared through this adapter
	std::map<int64_t, Dictionary> lifts;

	EubEnemies(ActorSession *p_host) : host(p_host) {
		Archive &archive = *host->pack->archive;
		actors = &host->actors;
		retired = &host->retired;
		batch = &host->batch;
		layouts = host->layouts;
		rng = &host->rng;
		supplies = host->supplies.get();
		bridge = host->bridge;
		const std::string root = "maps/eub_run/encounters/boss/";
		pack.scene = py::deepcopy(archive.json(root + "scene.json"));
		pack.templates = py::deepcopy(host->recipe["objects"]);
		pack.entities = py::deepcopy(archive.json(root + "entities.json"));
		pack.programs = py::deepcopy(archive.json(root + "programs.json"));
		pack.archetypes = archive.has(root + "archetypes.json") ? (Dictionary)py::deepcopy(archive.json(root + "archetypes.json")) : Dictionary();
		pack.animations = archive.has(root + "animation-points.json") ? (Dictionary)((Dictionary)archive.json(root + "animation-points.json"))["vids"] : Dictionary();
		Dictionary owner = host->pack->dynamic_templates();
		Array ok = owner.keys();
		for (int64_t i = 0; i < ok.size(); i++) {
			pack.archetypes[ok[i]] = py::deepcopy(owner[ok[i]]);
		}
		pack.owner_templates = owner;
		params = py_literals(py::utf8(py_source(archive, "localserver/maps/dumb_common/params.py")));
		profiles = py_literals(py::utf8(py_source(archive, "localserver/maps/eub_run/profiles.py")));
		// (ub_run's archive: the normal values, fullrun_ub.cpp)
		apply_variant(archive, params, "localserver/maps/dumb_common/params.py");
		apply_variant(archive, profiles, "localserver/maps/eub_run/profiles.py");
		for (const char *k : { "spawns", "npcs", "shots", "native_damage", "native_destroy", "splits", "cap_skips", "wall_hits", "lifetime" }) {
			counts.set(k, 0);
		}
		Dictionary metadata = host->recipe.get("metadata", Dictionary());
		Array b = metadata["bounds_mp"];
		for (int i = 0; i < 4; i++) {
			bounds[i] = num(b[i]);
		}
		npc_ceiling = bounds[1];
		has_ceiling = true;
		npc_floor = bounds[3];
		Variant sr = metadata.get("source_role", Variant());
		source_role = py::utf8(py::truthy(sr) ? (String)sr : (String)host->recipe["role"]);
		tick_params = params.duplicate(false);
		if (source_role != "wave_chamber") {
			tick_params["LIGHT_SHOT_GAPS_S"] = profiles["LIGHT_SHOT_GAPS_S"];
		}
		if (host->pack->game) {
			live_gates();
		}
		wave_rules = wave_rules_of(host->pack);
		spawn_scene = eub::wave_spawn_scene(host->pack);
	}
	Dictionary spawn_scene;

	// In game only (pack->game: the run carried retail_floors; the worker
	// transcripts never do, so they replay the reference): the decision gates
	// the reference marks SIM, set from the user's 68 live EUB sessions
	// (research/tools/eub_ai/measure_ranges.py, measure_species.py;
	// research/docs/MAPWORK_COMPARISON.md "EUB enemy AI"). Ranges are the
	// distance from the shooter to the nearest player at each live shot by an
	// enemy no player had hit yet (the reference alerts a hit enemy at any
	// range), so the true range is at least this.
	void live_gates() {
		Dictionary species = py::deepcopy(params["SPECIES"]);
		auto set = [&](const char *name, const char *key, const Variant &value) {
			Dictionary s = species[name];
			s[key] = value;
			species[name] = s;
		};
		// MEASURED: trooper shots, n=52: 19% within the reference's 42000,
		// 94% within 128000; 61 of 97 trooper bullets were not level (25 of
		// those pointed within 20 degrees at the nearest player): troopers aim
		set("trooper", "aggro_mp", (int64_t)128000);
		set("trooper", "aimed", true);
		// MEASURED: heavy shots, n=45: 36% within its 128000, 93% within 256000
		set("heavy", "acquire_mp", (int64_t)256000);
		set("heavy", "aggro_mp", (int64_t)256000);
		// MEASURED: sniper drone launches, n=46: 76% within 160000, 96% within 256000
		set("sniper", "acquire_mp", (int64_t)256000);
		// MEASURED: rocketeer shots, n=164: 82% within 160000, 96% within 280000 (its aggro)
		set("rocketeer", "acquire_mp", (int64_t)280000);
		set("erocketeer", "acquire_mp", (int64_t)280000);
		tick_params["SPECIES"] = species;
		// MEASURED: robosweeper shot to shot, n=30 on the server clock: median
		// 1.445 s (p25 1.07, p75 1.57) against the reference's SIM 2.0
		Dictionary sim = py::deepcopy(profiles["SIM"]);
		sim["sweeper_shot_s"] = 1.445;
		profiles["SIM"] = sim;
	}

	// dumb_wave.gd _spawn_batch (r4 dumb_wave): a region of the room that the
	// species was recorded spawning in, weighted by those counts; feet on the
	// region's surface, centre uniform across it, kept inside the playable
	// bounds. false: no region (the reference's lane is used).
	bool region_spawn(const String &species, const Dictionary &body, double position[2]) {
		if (spawn_scene.is_empty()) {
			return false;
		}
		Dictionary regions = spawn_scene["regions"];
		Array keys = regions.keys();
		std::vector<double> weights;
		std::vector<Dictionary> picks;
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary region = regions[keys[i]];
			double count = num(((Dictionary)region["species"]).get(species, (int64_t)0));
			if (count > 0) {
				weights.push_back(count);
				picks.push_back(region);
			}
		}
		if (picks.empty()) {
			return false;
		}
		Array rect = picks[(size_t)rng->choices_weighted(weights, 1)[0]]["rect_mp"];
		Array playable = spawn_scene["playable_bounds_mp"];
		double wmp = num(body["wmp"]);
		double centre = rng->uniform(num(rect[0]), num(rect[0]) + num(rect[2]));
		position[0] = std::max(num(playable[0]), std::min(num(playable[2]) - wmp, centre - wmp / 2));
		position[1] = num(rect[1]) - num(body["hmp"]);
		return true;
	}
	static Dictionary wave_rules_of(Pack *pack) { return eub::wave_rules(pack); }

	// the host's clock
	double room_time() const override { return host->room_time; }
	double frame_start() const override { return host->frame_start; }
	int64_t &next_id() override { return host->next_id; }
	int64_t offset(double at) override { return std::max((int64_t)0, std::min(host->slice_ms, py::round((at - host->frame_start) * 1000))); }
	int64_t offset_now() { return offset(host->room_time); }

	// _Batch
	Dictionary batch_create(int64_t oid, const Dictionary &props_in, int64_t creatorid, int64_t off) override {
		if (!creatorid && spawn_creator) {
			creatorid = spawn_creator;
		}
		Dictionary props = py::deepcopy(props_in);
		Actor *row = actor(oid);
		if (props.has("xmp_")) {
			props["xmp_"] = py::round(row->pos[0]);
		}
		if (props.has("ymp_")) {
			props["ymp_"] = py::round(row->pos[1]);
		}
		Dictionary update = batch->create(oid, props, creatorid, off);
		host->pending_creates[oid] = update;
		host->pending_order.push_back(oid);
		host->set_wire_birth(oid, host->sent_ms + off);
		if (creatorid) {
			row = actor(oid);
			row->has_creator = true;
			row->creator = creatorid;
		}
		host->presentation->body_created(oid);
		return update;
	}
	void batch_modify(int64_t oid, const Variant &key, const Variant &intval, const Variant &boolval, const Variant &stringval, const String &message_type,
			const Variant &message, int64_t off) override {
		Actor *row = actor(oid);
		String field;
		if (key.get_type() == Variant::STRING) {
			field = ((String)key).to_lower();
		} else {
			int64_t k = py::to_int(key);
			field = k == 13 ? "facing" : k == 17 ? "damage" : k == 19 ? "hitpoints" : k == 43 ? "vid" : k == 46 ? "pose" : "";
		}
		Variant value = intval.get_type() != Variant::NIL ? intval : boolval.get_type() != Variant::NIL ? boolval : stringval;
		if (row != nullptr && !field.is_empty() && value.get_type() != Variant::NIL) {
			row->props[field] = value;
			if (field == "vid") {
				row->vid = value;
			}
			if (field == "hitpoints") {
				row->hp = value;
			}
		}
		batch->modify(oid, key, intval, boolval, stringval, message_type, message, off);
	}
	void batch_destroy(int64_t oid, const Variant &reason, int64_t off) override {
		host->lifetimes.pop(oid);
		batch->destroy(oid, worldid, reason, off);
	}
	void batch_move_to(int64_t oid, int64_t x, int64_t y, int64_t dt, int64_t off) override {
		Actor *row = actor(oid);
		if (row != nullptr && row->vid == "dumb.elevator") {
			off = 0;
			dt = std::max((int64_t)1, host->slice_ms);
		}
		batch->move_to(oid, x, y, dt, off);
	}

	Actor &decorate(int64_t oid, const std::string &kind = "static", const Variant &ai = Variant()) {
		Actor saved = *actor(oid);
		Actor &row = base_add_actor(oid, saved.props, host->room_time, kind, saved.hp, ai, saved.vel);
		row.tags = saved.tags;
		row.once = saved.once;
		row.wire_born_ms = saved.wire_born_ms;
		row.born = saved.born;
		row.has_creator = saved.has_creator;
		row.creator = saved.creator;
		return row;
	}

	Actor &add_actor(int64_t objid, const Dictionary &props_in, double at, const std::string &kind, const Variant &hp, const Variant &ai,
			const double *vel, const double *accel) override {
		Dictionary props = py::deepcopy(props_in);
		for (const char *axis : { "xmp", "ymp" }) {
			if (props.has(axis)) {
				props[axis] = py::round(num(props[axis]));
			}
		}
		Actor &row = base_add_actor(objid, props, at, kind, hp, ai, vel, accel);
		row.hp = props.get("hitpoints", row.hp);
		if (kind == "npc" || kind == "projectile" || kind == "fx") {
			row.tags["_eub_enemy"] = kind == "npc";
			row.tags["_eub_projectile"] = kind != "npc";
			owned.insert(objid);
		}
		return row;
	}

	void prepare() override {
		Array common = profiles["COMMON"], specials = profiles["SPECIAL"];
		Dictionary species_params = params["SPECIES"];
		for (int64_t oid : std::vector<int64_t>(actors->order)) {
			Actor *row = actor(oid);
			String species = row->vid.begins_with("dumb.") ? row->vid.substr(5) : row->vid;
			std::string kind = common.has(species) ? "npc" : specials.has(species) ? "special" : "static";
			Variant ai;
			if (kind == "npc") {
				Dictionary spec = species_params[species];
				Variant cadence = spec.get("cadence_s", Variant());
				double next = rng->uniform(.2, py::truthy(cadence) ? num(cadence) : 1);
				ai = dict({ { "species", species }, { "dir", py::eq(row->props.get("facing", Variant()), (int64_t)180) ? (int64_t)-1 : (int64_t)1 },
						{ "next_shot_at", next }, { "min_x", bounds[0] }, { "max_x", bounds[2] - num(pget(row->props, "wmp")) } });
			}
			Actor &r = decorate(oid, kind, ai);
			if (kind == "npc" || kind == "special") {
				owned.insert(oid);
				r.tags["_eub_enemy"] = true;
			}
			if (kind == "special") {
				Special s;
				s.species = py::utf8(species);
				s.next = rng->uniform(.2, 1);
				s.direction = d(r).facing == 180 ? -1 : 1;
				special.set(oid, s);
			}
		}
		refresh_geometry();
	}

	void refresh_geometry() {
		walls.clear();
		for (int64_t oid : actors->order) {
			Actor *r = actor(oid);
			Variant t = r->props.get("terraintype", Variant());
			if (py::eq(t, (int64_t)1)) {
				walls.push_back({ r->pos[0], r->pos[1], num(pget(r->props, "wmp")), num(pget(r->props, "hmp")), 1 });
			}
		}
	}

	bool fly_step(Actor &row, double dt, double vx, double vy) override {
		double x = row.pos[0], y = row.pos[1], w = num(row.props["wmp"]), h = num(row.props["hmp"]);
		double nx = x + vx * dt, ny = y + vy * dt;
		bool hit = false;
		for (auto &s : surfaces()) {
			if (s[4] != 1) {
				continue;
			}
			double sx = s[0], sy = s[1], sw = s[2], sh = s[3];
			if (y + h > sy && y < sy + sh) {
				if (vx > 0 && x + w <= sx && nx + w > sx) {
					nx = sx - w;
					hit = true;
				} else if (vx < 0 && x >= sx + sw && nx < sx + sw) {
					nx = sx + sw;
					hit = true;
				}
			}
			if (nx + w > sx && nx < sx + sw) {
				if (vy > 0 && y + h <= sy && ny + h > sy) {
					ny = sy - h;
					hit = true;
				} else if (vy < 0 && y >= sy + sh && ny < sy + sh) {
					ny = sy + sh;
					hit = true;
				}
			}
		}
		row.pos[0] = pmax(bounds[0], pmin(nx, bounds[2] - w));
		row.pos[1] = pmax(bounds[1], pmin(ny, bounds[3] - h));
		return hit;
	}

	std::pair<bool, bool> ground_step(Actor &row, double dt, double vx) override {
		if (source_role == "wave_chamber") {
			return npcs_ground_step(row, dt, vx);
		}
		Variant aiv = d(row).ai;
		Dictionary ai = aiv.get_type() == Variant::DICTIONARY ? (Dictionary)aiv : Dictionary();
		bool hopping = ai.get("species", Variant()) == Variant("light") && ai.get("hop_started", Variant()).get_type() != Variant::NIL &&
				!py::truthy(ai.get("hop_landed", Variant()));
		auto [grounded, hit] = npcs_ground_step(row, dt, vx);
		if (hopping && !grounded && hit && vx) {
			int64_t direction = -py::to_int(ai["hop_dir"]);
			ai["hop_dir"] = direction;
			ai["_eub_hop_return_dir"] = direction;
			face(row, (double)direction, host->room_time);
		}
		return { grounded, hit };
	}

	void npc_tick(Actor &row, double dt, double at) override {
		int64_t objid = row.id;
		Dictionary ai = d(row).ai;
		bool was_hopping = ai.get("hop_started", Variant()).get_type() != Variant::NIL;
		tick(row, dt, at);
		if (was_hopping && ai.get("hop_started", Variant()).get_type() == Variant::NIL && ai.has("_eub_hop_return_dir") && source_role != "wave_chamber") {
			ai["dir"] = ai["_eub_hop_return_dir"];
			ai.erase("_eub_hop_return_dir");
		}
		(void)objid;
	}

	void sync_actor(Actor &row, double at) override {
		DumbRow &r = d(row);
		if (pmax(std::fabs(row.pos[0] - r.sent[0]), std::fabs(row.pos[1] - r.sent[1])) < 1) {
			return;
		}
		batch_move_to(row.id, py::round(row.pos[0]), py::round(row.pos[1]), std::max((int64_t)1, host->slice_ms), 0);
		Actor *again = actor(row.id);
		if (again == nullptr) {
			return;
		}
		DumbRow &a = d(*again);
		a.sent[0] = again->pos[0];
		a.sent[1] = again->pos[1];
		a.sent_at = at;
		a.send_at = at;
	}

	std::optional<int64_t> spawn_shot(const String &key, int64_t creator, double at, ShotArgs args) override {
		if (args.lifetime_ms.get_type() == Variant::NIL) {
			args.lifetime_ms = pack.projectile_props(key).get("lifetime", (int64_t)0);
		}
		return base_spawn_shot(key, creator, at, args);
	}

	void native_velocity(int64_t oid, double at) override {
		Actor &row = *actor(oid);
		DumbRow &r = d(row);
		int64_t cap = py::round((r.has_max_speed ? r.max_speed : 195312.5) / 3.90625);
		Dictionary velocity = dict({ { "xvel", py::round(row.vel[0] / 3.90625) }, { "yvel", py::round(row.vel[1] / 3.90625) },
				{ "xaccel", py::round(r.accel[0] / 3906.25) }, { "yaccel", py::round(r.accel[1] / 3906.25) }, { "minxvel", -cap }, { "maxxvel", cap } });
		auto model = std::make_shared<NativeMotion>(row.pos[0], row.pos[1]);
		model->move = dict({ { "vel", velocity } });
		r.native_velocity = true;
		r.native_motion = model;
		r.native_motion_ms = host->sent_ms + offset(at);
		batch_modify(oid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", host->normalize("Properties_Move", dict({ { "vel", velocity } })), offset(at));
	}

	void step_projectiles(double start, double end) override {
		std::vector<int64_t> native;
		for (int64_t oid : actors->order) {
			Actor *row = actor(oid);
			if (row->dumb && d(*row).native_velocity && d(*row).kind == "projectile") {
				native.push_back(oid);
				d(*row).kind = "eub-native-velocity";
			}
		}
		base_step_projectiles(start, end);
		for (int64_t oid : native) {
			Actor *row = actor(oid);
			if (row == nullptr) {
				continue;
			}
			DumbRow &r = d(*row);
			r.kind = "projectile";
			Vec2d p = r.native_motion->position((double)std::max((int64_t)0, host->wire_end_ms - r.native_motion_ms) / 1000);
			double point[2] = { p.x, p.y };
			double size[2] = { num(row->props["wmp"]), num(row->props["hmp"]) };
			bool any = false;
			double best = 0;
			for (auto &wall : walls) {
				double rect[4] = { wall[0], wall[1], wall[2], wall[3] };
				auto t = dumb_sweep_entry(row->pos, point, size, rect);
				if (t) {
					best = any ? pmin(best, *t) : *t;
					any = true;
				}
			}
			if (any) {
				double fraction = pmax(0, best - 1e-6);
				for (int axis = 0; axis < 2; axis++) {
					point[axis] = row->pos[axis] + (point[axis] - row->pos[axis]) * fraction;
				}
			}
			row->pos[0] = point[0];
			row->pos[1] = point[1];
			bool expired = host->wire_lifetime_due(oid) == 1;
			bool block = any || outside(point[0], point[1], row->props) || blocked(point[0], point[1], row->props);
			if (expired || block) {
				r.has_split = true;
				r.split_origin[0] = r.sent[0];
				r.split_origin[1] = r.sent[1];
				sync_actor(*row, end);
				count(expired ? "lifetime" : "wall_hits");
				retire(oid, expired ? (int64_t)6 : (int64_t)5, end);
			}
		}
	}

	void munitions_burst(Actor &row, double at) override {
		int64_t previous = spawn_creator;
		spawn_creator = row.id;
		base_munitions_burst(row, at);
		spawn_creator = previous;
	}

	std::optional<int64_t> spawn(const String &species, const double pos[2], int64_t creator) {
		spawn_creator = creator;
		auto oid = spawn_npc(species, host->room_time, std::array<double, 2>{ pos[0], pos[1] });
		spawn_creator = 0;
		return oid;
	}

	int64_t shot(const String &vid, int64_t creator, const double pos[2], const double velocity[2], double gravity = 0.,
			const Dictionary &changes = Dictionary(), const std::string &kind = "projectile") {
		int64_t oid = host->create(vid, pos[0], pos[1], creator, changes);
		Actor &row = decorate(oid, kind);
		row.vel[0] = velocity[0];
		row.vel[1] = velocity[1];
		d(row).accel[0] = 0.;
		d(row).accel[1] = gravity;
		row.tags["_eub_projectile"] = true;
		owned.insert(oid);
		const int64_t *deadline = host->lifetimes.find(oid);
		d(row).has_expire = deadline != nullptr;
		d(row).expire = deadline != nullptr ? (double)*deadline / 1000 : 0;
		host->created_at_end(oid);
		count("shots");
		return oid;
	}

	void retire(int64_t oid, const Variant &reason, double at, bool native = false) override;
	void eub_retire(int64_t oid, const Variant &reason) { retire(oid, reason, host->room_time); }

	void burst(Actor &row, const String &vid, int64_t n, double speed, int64_t damage) {
		double x = row.pos[0], y = row.pos[1];
		int64_t parent = row.id;
		for (int64_t index = 0; index < n; index++) {
			double angle = 2 * 3.141592653589793 * (double)index / (double)n;
			double pos[2] = { x, y }, vel[2] = { speed * std::cos(angle), speed * std::sin(angle) };
			shot(vid, parent, pos, vel, 0., dict({ { "damage", damage } }));
		}
		count("splits");
	}

	bool expire(int64_t oid) override {
		if (!owned.count(oid)) {
			return false;
		}
		eub_retire(oid, (int64_t)6);
		return true;
	}

	bool feedback(const Dictionary &event) override {
		Variant victim = event.has("victim") ? event["victim"] : event.get("objid", (int64_t)0);
		int64_t oid = py::truthy(victim) ? py::to_int(victim) : 0;
		if (!owned.count(oid)) {
			return false;
		}
		Variant token = event.get("event_id", Variant());
		if (token.get_type() != Variant::NIL) {
			int64_t t = py::to_int(token);
			if (seen.count(t)) {
				return true;
			}
			seen.insert(t);
		}
		Actor *row = actor(oid);
		if (row == nullptr) {
			return true;
		}
		if (py::truthy(row->props.get("invulnerable", Variant()))) {
			return true;
		}
		Variant kind = event.get("kind", Variant());
		if (kind == Variant("damage") && row->hp.get_type() != Variant::NIL) {
			int64_t hp = std::max((int64_t)0, py::to_int(row->hp) - std::max((int64_t)0, py::to_int(event.get("value", (int64_t)0))));
			row->hp = hp;
			row->props["hitpoints"] = hp;
			batch_modify(oid, "HITPOINTS", hp, Variant(), Variant(), String(), Variant(), offset_now());
			note_npc_damage(*row, host->room_time);
			count("native_damage");
			if (hp <= 0) {
				eub_retire(oid, (int64_t)2);
			}
		} else if (kind == Variant("destroy")) {
			Variant reason = event.get("reason", (int64_t)1);
			eub_retire(oid, hp_death(reason) ? Variant((int64_t)2) : reason == Variant("CANCEL") ? Variant("CANCEL") : reason);
		}
		return true;
	}

	void npc_died(int64_t objid, Actor &row, double at, const Variant &reason) override {
		DumbHost::npc_died(objid, row, at, reason);
		if (controller) {
			controller->npc_died(objid);
		}
	}
	void special_step(int64_t oid, Special &state, double dt);
	void step(double dt) override;

	Dictionary status() override {
		Dictionary out;
		out["owned"] = (int64_t)owned.size();
		int64_t ordinary = 0;
		for (int64_t oid : actors->order) {
			Actor *r = actor(oid);
			ordinary += r->dumb && d(*r).kind == "npc" ? 1 : 0;
		}
		out["ordinary"] = ordinary;
		out["special"] = (int64_t)special.size();
		Dictionary c;
		for (auto &k : counts.order) {
			c[py::str(k)] = *counts.find(k);
		}
		out["counts"] = c;
		out["policy"] = py::deepcopy(profiles["SIM"]);
		out["wave"] = controller ? Variant(controller->status()) : Variant();
		return out;
	}

	// vars(ExplorationEnemies): the shared actor table (each Dumb row as
	// Python keeps it), the terrain caches, bounds and the id sets
	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		auto add = [&](int64_t v) {
			if (terrain.count(v)) {
				out.insert(v);
			}
		};
		for (int64_t oid : actors->order) {
			const Actor &row = *actors->find(oid);
			add(oid);
			Dictionary mirror;
			mirror["objid"] = oid;
			mirror["props"] = row.props;
			if (row.dumb) {
				Array start;
				start.push_back(row.props.get("xmp", (int64_t)0));
				start.push_back(row.props.get("ymp", (int64_t)0));
				mirror["start"] = start;
				mirror["move"] = row.dumb->move;
				mirror["ai"] = row.dumb->ai;
			}
			mirror["id"] = oid;
			terrain_visit(mirror, terrain, out);
		}
		for (auto &wall : walls) {
			add((int64_t)wall[4]);
		}
		for (int64_t oid : actors->order) {
			const Actor &r = *actors->find(oid);
			Variant t = r.props.get("terraintype", Variant());
			if (py::eq(t, (int64_t)1) || py::eq(t, (int64_t)2)) {
				for (const char *k : { "wmp", "hmp", "terraintype" }) {
					Variant v = r.props.get(k, (int64_t)0);
					if (v.get_type() == Variant::INT) {
						add((int64_t)v);
					}
				}
			}
		}
		Dictionary metadata = host->recipe.get("metadata", Dictionary());
		terrain_visit(metadata.get("bounds_mp", Array()), terrain, out);
		for (int64_t oid : owned) {
			add(oid);
		}
		for (int64_t oid : seen) {
			add(oid);
		}
		for (int64_t oid : special.order) {
			add(oid);
		}
		for (int64_t oid : custom.order) {
			add(oid);
		}
		for (auto &[parent, children] : drone_children) {
			add(parent);
			for (int64_t c : children) {
				add(c);
			}
		}
	}
};

// ---------------------------------------------------------------- mechanics

class EubMechanics : public Controller {
public:
	explicit EubMechanics(ActorSession *p_host) : host(p_host) {
		profiles = py_literals(py::utf8(py_source(*host->pack->archive, "localserver/maps/eub_run/profiles.py")));
		apply_variant(*host->pack->archive, profiles, "localserver/maps/eub_run/profiles.py");
	}
	ActorSession *host;
	Dictionary profiles;
	std::set<int64_t> owned;
	struct State {
		String vid;
		double next;
		std::set<int64_t> children;
		struct Pending {
			String species;
			double position[2];
			double due;
			int64_t fx;
		};
		std::vector<Pending> pending;
		bool has_shot = false;
		double shot_at = 0;
		int64_t shot_slot = 0;
		double shot_angle = 0;
	};
	OrderedMap<int64_t, State> states;
	struct Effect {
		int64_t parent;
		int64_t on, off;
		bool active = false;
		int64_t telegraph_at;
		bool telegraphed = false;
	};
	OrderedMap<int64_t, Effect> effects;
	struct Move {
		double start[2], end[2];
		double born;
		int64_t born_ms, duration_ms;
	};
	OrderedMap<int64_t, Move> moves;
	std::set<int64_t> seen;
	std::map<int64_t, Dictionary> plans;
	std::set<int64_t> results;
	struct Press {
		bool has_down = false, down = false;
		bool armed = false, consumed = false;
	};
	std::map<std::tuple<int64_t, int64_t, std::string>, Press> presses;
	EubEnemies *enemies = nullptr;

	Dictionary sim() const { return profiles["SIM"]; }
	Dictionary laser() const { return profiles["LASER"]; }

	void prepare() override {
		for (int64_t oid : host->actors.order) {
			Actor *row = host->actor(oid);
			String vid = row->vid;
			if (vid == "dumb.teleportspawner" || vid == "dumb.flameturret" || vid == "dumb.eturret" || vid == "dumb.rturret") {
				State s;
				s.vid = vid;
				s.next = host->room_time + .1;
				states.set(oid, s);
				owned.insert(oid);
				row->tags["_eub_mechanic"] = true;
			}
		}
	}

	void enemy_retired(int64_t oid) {
		for (int64_t key : states.order) {
			states.find(key)->children.erase(oid);
		}
	}

	void own_retire(int64_t oid, const Variant &reason) {
		host->retire(oid, reason);
		owned.erase(oid);
		effects.pop(oid);
		State state;
		if (states.pop(oid, &state)) {
			for (auto &p : state.pending) {
				if (host->actors.has(p.fx)) {
					host->retire(p.fx, "CANCEL");
				}
			}
		}
	}

	bool expire(int64_t oid) override {
		if (!owned.count(oid)) {
			return false;
		}
		own_retire(oid, "LIFETIME");
		return true;
	}

	bool has_teleport_feedback() const override { return true; }
	void teleport_feedback(const Dictionary &event) override {
		int64_t command = py::to_int(event.get("command_id", Variant()));
		if (results.count(command)) {
			return;
		}
		results.insert(command);
		int64_t oid = py::truthy(event.get("source_oid", Variant())) ? py::to_int(event["source_oid"]) : 0;
		auto f = plans.find(oid);
		if (f == plans.end()) {
			return;
		}
		Dictionary plan = f->second;
		plans.erase(f);
		Variant applied = event.get("applied", Variant());
		if (!(applied.get_type() == Variant::BOOL && (bool)applied)) {
			return;
		}
		for (const char *key : { "source_fx", "destination_fx" }) {
			Array position = plan[key];
			int64_t child = host->create("dumb.teleportfx", num(position[0]), num(position[1]), 0, dict({ { "lifetime", (int64_t)594 } }));
			host->created_at_end(child);
		}
		presentation_of(host)->sound(oid, "dumb.teleportenemy");
	}

	bool feedback(const Dictionary &event) override {
		Variant kind = event.get("kind", Variant());
		if (kind == Variant("interact")) {
			Variant who = event.has("objid") ? event["objid"] : event.get("victim", (int64_t)0);
			return interact(py::truthy(who) ? py::to_int(who) : 0, host->player);
		}
		Variant victim = event.has("victim") ? event["victim"] : event.get("objid", (int64_t)0);
		int64_t oid = py::truthy(victim) ? py::to_int(victim) : 0;
		if (!owned.count(oid)) {
			return false;
		}
		Actor *row = host->actor(oid);
		if (row == nullptr) {
			return true;
		}
		if (py::truthy(row->props.get("invulnerable", Variant()))) {
			return true;
		}
		Variant token = event.get("event_id", Variant());
		if (token.get_type() != Variant::NIL) {
			if (seen.count(py::to_int(token))) {
				return true;
			}
			seen.insert(py::to_int(token));
		}
		if (kind == Variant("damage") && row->hp.get_type() != Variant::NIL) {
			int64_t hp = std::max((int64_t)0, py::to_int(row->hp) - std::max((int64_t)0, py::to_int(event.get("value", (int64_t)0))));
			row->hp = hp;
			presentation_of(host)->modify(oid, "hitpoints", hp);
			if (!hp) {
				own_retire(oid, "HITPOINTS");
			}
		} else if (kind == Variant("destroy")) {
			own_retire(oid, hp_death(event.get("reason", Variant())) ? "HITPOINTS" : "CANCEL");
		}
		return true;
	}

	Variant teleport_plan(int64_t oid, const PlayerState &player) {
		Array pairs = ((Dictionary)host->recipe["mechanics"])["telepad_pairs"];
		for (int64_t i = 0; i < pairs.size(); i++) {
			Dictionary pair = pairs[i];
			int64_t source = py::to_int(pair["source"]);
			if (oid != source && oid != source - 1) {
				continue;
			}
			Actor *target = host->actor(py::to_int(pair["destination"]));
			if (target == nullptr) {
				return Variant();
			}
			double x = target->pos[0], y = target->pos[1], w = num(pget(target->props, "wmp"));
			Array to;
			to.push_back(py::round(x + (w - (double)player.wmp) / 2));
			to.push_back(py::round(y - (double)player.hmp));
			Array source_fx, destination_fx;
			source_fx.push_back((double)player.xmp + (double)player.wmp / 2 - 8960);
			source_fx.push_back((double)(player.ymp + player.hmp - 38400));
			destination_fx.push_back(num(to[0]) + (double)player.wmp / 2 - 8960);
			destination_fx.push_back(num(to[1]) + (double)player.hmp - 38400);
			return dict({ { "source", pair["source"] }, { "destination", pair["destination"] }, { "to", to }, { "source_fx", source_fx },
					{ "destination_fx", destination_fx } });
		}
		return Variant();
	}

	bool has_teleport_press() const override { return true; }
	void teleport_press(const PlayerState *player) override { press(player); }
	Press *press(const PlayerState *player_in = nullptr) {
		const PlayerState *current = host->bridge->player();
		const PlayerState *player = player_in ? player_in : current;
		if (current == nullptr || player == nullptr || !current->alive) {
			return nullptr;
		}
		auto key_of = [](const PlayerState *p) { return std::make_tuple(p->worldid, p->objid, py::utf8(py::to_str(p->raw.get("life_id", Variant())))); };
		auto key = key_of(player);
		if (key != key_of(current)) {
			return nullptr;
		}
		Press &state = presses[key];
		if (!host->bridge->interact_key) {
			state.has_down = true;
			state.down = false;
			state.armed = true;
			state.consumed = false;
		} else {
			state.has_down = true;
			state.down = true;
		}
		return &state;
	}

	bool interact(int64_t oid, const PlayerState *player_in) override {
		Actor *row = host->actor(oid);
		const PlayerState *player = player_in ? player_in : host->player;
		if (player != nullptr) {
			if (!player->alive || py::truthy(player->raw.get("spectator", false)) || py::truthy(player->raw.get("interaction_blocked", false))) {
				return false;
			}
			Variant loaded = player->raw.get("loaded", true);
			if (loaded.get_type() == Variant::BOOL && !(bool)loaded) {
				return false;
			}
		}
		if (row == nullptr) {
			return false;
		}
		if (player == nullptr || !player->alive) {
			return false;
		}
		double px = (double)player->cx(), py_ = (double)player->cy();
		double x = row->pos[0], y = row->pos[1], w = num(pget(row->props, "wmp")), h = num(pget(row->props, "hmp"));
		if (py::hypot(px - x - w / 2, py_ - y - h / 2) > 120 * 256) {
			return false;
		}
		Dictionary switches = host->recipe.get("switches", Dictionary());
		if (!switches.has(oid)) {
			Variant plan = teleport_plan(oid, *player);
			if (py::truthy(plan)) {
				Press *p = press(player);
				if (p == nullptr || !p->armed || !p->down || p->consumed) {
					return false;
				}
				int64_t applied = host->bridge->request_player_teleport(oid, player->objid, ((Dictionary)plan)["to"]);
				if (applied) {
					p->consumed = true;
					plans[oid] = plan;
				}
				return applied != 0;
			}
			return false;
		}
		Dictionary state = switches[oid];
		String key = state.get("flag", "switch:" + String::num_int64(oid));
		if (py::truthy(host->instance->flags.get(key, Variant()))) {
			return false;
		}
		Array targets = state["targets"];
		Array proofs = state.get("proofs", Array());
		Dictionary direct_moves = proofs.is_empty() ? Dictionary() : (Dictionary)((Dictionary)proofs[0]).get("door_moves", Dictionary());
		for (int64_t i = 0; i < targets.size(); i++) {
			int64_t target = py::to_int(targets[i]);
			Actor *door = host->actor(target);
			if (door == nullptr) {
				continue;
			}
			Dictionary move = direct_moves.get(String::num_int64(target), Dictionary());
			Dictionary point = move.get("to", Dictionary());
			double x0 = door->pos[0], y0 = door->pos[1];
			int64_t duration = std::max((int64_t)1, py::to_int(point.get("dt", (int64_t)396)));
			double end[2];
			if (!point.is_empty()) {
				end[0] = num(pget(point, "xmp", x0));
				end[1] = num(pget(point, "ymp", y0));
			} else {
				double lowest = DUMB_INF;
				for (int64_t j = 0; j < targets.size(); j++) {
					Actor *o = host->actor(py::to_int(targets[j]));
					if (o != nullptr) {
						lowest = pmin(lowest, o->pos[1]);
					}
				}
				end[0] = x0;
				end[1] = y0 == lowest ? y0 - num(door->props["hmp"]) : y0 + num(door->props["hmp"]);
			}
			Move m{ { x0, y0 }, { end[0], end[1] }, host->room_time, host->sent_ms, duration };
			moves.set(target, m);
			host->batch.move_to(target, py::round(end[0]), py::round(end[1]), duration, 0);
			// a retail big door (research/tools/efb_retail/export_eub_floors.py,
			// only in rooms drawn with retail_floors): MEASURED, its opening parts
			// turn dumb.bigdoorclosed with animprops {animid 0, time 2508}
			if (state.has("door_vid")) {
				presentation_of(host)->modify(target, "vid", state["door_vid"]);
				Dictionary anim = state.get("door_anim", Dictionary());
				if (!anim.is_empty()) {
					presentation_of(host)->anim(target, py::to_int(anim.get("animid", (int64_t)0)), py::to_int(anim.get("time", (int64_t)0)));
				}
			}
		}
		Array sk = switches.keys();
		std::vector<int64_t> mine;
		for (int64_t i = 0; i < targets.size(); i++) {
			mine.push_back(py::to_int(targets[i]));
		}
		std::sort(mine.begin(), mine.end());
		for (int64_t i = 0; i < sk.size(); i++) {
			Dictionary other = switches[sk[i]];
			Array ot = other["targets"];
			std::vector<int64_t> theirs;
			for (int64_t j = 0; j < ot.size(); j++) {
				theirs.push_back(py::to_int(ot[j]));
			}
			std::sort(theirs.begin(), theirs.end());
			if (theirs != mine) {
				continue;
			}
			int64_t sw = py::to_int(sk[i]);
			if (host->actors.has(sw)) {
				presentation_of(host)->modify(sw, "vid", "dumb.switchclosed");
				presentation_of(host)->modify(sw, "interact", (int64_t)0);
				host->unlock(other.get("flag", "switch:" + String::num_int64(sw)));
			}
		}
		return true;
	}

	void unlock_exits(const String &key) {
		for (int64_t oid : host->actors.order) {
			Actor *row = host->actor(oid);
			if (row->vid != "dumb.closedDoor") {
				continue;
			}
			String vid = py::eq(row->props.get("facing", Variant()), (int64_t)180) ? "dumb.prevDoor" : "dumb.nextDoor";
			presentation_of(host)->modify(oid, "vid", vid);
			presentation_of(host)->anim(oid, 0, 660);
		}
		host->unlock(key);
	}

	std::vector<std::pair<String, std::array<double, 2>>> spawn_candidates(int64_t oid, State &state) {
		Actor *row = host->actor(oid);
		double x = row->pos[0], y = row->pos[1], w = num(row->props["wmp"]), h = num(row->props["hmp"]);
		Dictionary specs = ((Dictionary)host->recipe["mechanics"]).get("spawner_specs", Dictionary());
		Dictionary spec = specs.has(String::num_int64(oid)) ? (Dictionary)specs[String::num_int64(oid)] : (Dictionary)specs.get(oid, Dictionary());
		std::vector<double> planes;
		bool fixed = spec.get("spawn_feet_mp", Variant()).get_type() != Variant::NIL;
		if (fixed) {
			planes.push_back(num(spec["spawn_feet_mp"]));
		}
		auto surfaces = host_surfaces();
		for (auto &s : surfaces) {
			if (s[0] <= x + w / 2 && x + w / 2 < s[0] + s[2] && s[1] >= y + h) {
				planes.push_back(s[1]);
			}
		}
		if (planes.empty()) {
			return {};
		}
		double feet = planes[0];
		if (!fixed) {
			double best = 0;
			bool any = false;
			for (double v : planes) {
				double d = std::fabs(v - (y + h));
				if (!any || d < best) {
					best = d;
					feet = v;
					any = true;
				}
			}
		}
		std::vector<std::pair<String, std::array<double, 2>>> result;
		Array species_list = sim()["spawner_species"];
		for (int64_t i = 0; i < species_list.size(); i++) {
			String species = species_list[i];
			Variant pv = enemies->pack.species_props(species);
			if (!py::truthy(pv)) {
				continue;
			}
			Dictionary props = pv;
			double width = num(props["wmp"]), height = num(props["hmp"]);
			std::set<double> choices = { x + w / 2 - width / 2 };
			Variant range = spec.get("spawn_left_range_mp", Variant());
			if (py::truthy(range)) {
				Array r = range;
				for (int64_t j = 0; j < r.size(); j++) {
					choices.insert(num(r[j]));
				}
			}
			for (double left : choices) {
				double body[4] = { left, feet - height, width, height };
				bool block = false;
				for (auto &s : surfaces) {
					double rect[4] = { s[0], s[1], s[2], s[3] };
					if (s[4] == 1 && overlap(body, rect)) {
						block = true;
					}
				}
				bool occupied = false;
				for (int64_t key : host->actors.order) {
					Actor *r = host->actor(key);
					double rect[4] = { r->pos[0], r->pos[1], num(pget(r->props, "wmp")), num(pget(r->props, "hmp")) };
					if (r->tagged("_eub_enemy") && overlap(body, rect)) {
						occupied = true;
					}
				}
				for (auto &p : state.pending) {
					Dictionary reserved = enemies->pack.species_props(p.species);
					double rect[4] = { p.position[0], p.position[1], num(reserved["wmp"]), num(reserved["hmp"]) };
					occupied = occupied || overlap(body, rect);
				}
				if (!block && !occupied) {
					result.push_back({ species, { left, feet - height } });
				}
			}
		}
		return result;
	}

	std::vector<std::array<double, 5>> host_surfaces() {
		std::vector<std::array<double, 5>> out;
		for (int64_t oid : host->actors.order) {
			Actor *r = host->actor(oid);
			Variant t = r->props.get("terraintype", Variant());
			int64_t k = py::eq(t, (int64_t)1) ? 1 : py::eq(t, (int64_t)2) ? 2 : 0;
			if (!r->dead && k) {
				out.push_back({ r->pos[0], r->pos[1], num(pget(r->props, "wmp")), num(pget(r->props, "hmp")), (double)k });
			}
		}
		return out;
	}

	void spawner(int64_t oid, State &state) {
		double now = host->room_time;
		for (auto it = state.children.begin(); it != state.children.end();) {
			it = host->actors.has(*it) ? std::next(it) : state.children.erase(it);
		}
		for (auto &p : std::vector<State::Pending>(state.pending)) {
			if (now < p.due) {
				continue;
			}
			auto child = enemies->spawn(p.species, p.position, oid);
			if (child) {
				state.children.insert(*child);
			}
			for (size_t i = 0; i < state.pending.size(); i++) {
				if (state.pending[i].fx == p.fx && state.pending[i].due == p.due) {
					state.pending.erase(state.pending.begin() + (std::ptrdiff_t)i);
					break;
				}
			}
		}
		if (now < state.next || (double)(state.children.size() + state.pending.size()) >= num(((Dictionary)profiles["USER"])["spawner_capacity"])) {
			return;
		}
		auto candidates = spawn_candidates(oid, state);
		state.next = now + num(sim()["spawner_retry_s"]);
		if (candidates.empty()) {
			return;
		}
		auto [species, pos] = candidates[(size_t)host->rng.choice_index((int64_t)candidates.size())];
		int64_t fx = host->create(species == "heavy" ? "dumb.largeteleportfxenemy" : "dumb.teleportfxenemy", pos[0], pos[1], oid);
		host->created_at_end(fx);
		presentation_of(host)->sound(oid, "dumb.teleportenemy", true);
		state.pending.push_back({ species, { pos[0], pos[1] }, now + .775, fx });
	}

	void laser_step(int64_t oid, State &state) {
		double now = host->room_time;
		if (now < state.next) {
			return;
		}
		Actor *row = host->actor(oid);
		Dictionary specs = ((Dictionary)host->recipe["mechanics"]).get("laser_specs", Dictionary());
		Dictionary spec = specs.has(String::num_int64(oid)) ? (Dictionary)specs[String::num_int64(oid)] : (Dictionary)specs.get(oid, Dictionary());
		Array def;
		def.push_back((int64_t)0);
		def.push_back(row->props.get("hmp", (int64_t)16384));
		Array offset = spec.get("offset_mp", def);
		Array dims_def;
		dims_def.push_back((int64_t)16384);
		dims_def.push_back((int64_t)57344);
		Array dims = spec.get("dimensions_mp", dims_def);
		Dictionary L = laser();
		int64_t child = host->create("dumb.flame", row->pos[0] + num(offset[0]), row->pos[1] + num(offset[1]), oid,
				dict({ { "wmp", dims[0] }, { "hmp", dims[1] }, { "damage", (int64_t)0 }, { "lifetime", L["lifetime_ms"] } }));
		host->created_at_end(child);
		owned.insert(child);
		int64_t born = host->actor(child)->wire_born_ms;
		Effect e;
		e.parent = oid;
		e.on = born + py::round(num(L["windup_s"]) * 1000);
		e.off = born + py::round((num(L["windup_s"]) + num(L["active_s"])) * 1000);
		e.telegraph_at = born + py::to_int(L["telegraph_delay_ms"]);
		effects.set(child, e);
		state.next = now + num(sim()["laser_cycle_s"]);
	}

	void turret(int64_t oid, State &state) {
		const PlayerState *player = host->player;
		if (player == nullptr || !player->alive) {
			return;
		}
		Actor *row = host->actor(oid);
		double x = row->pos[0], y = row->pos[1], w = num(row->props["wmp"]), h = num(row->props["hmp"]);
		double tx = (double)player->cx(), ty = (double)player->cy();
		double angle = std::atan2(ty - y - h / 2, tx - x - w / 2);
		String vid = state.vid == "dumb.eturret" ? "dumb.explodingproj" : "dumb.ricochetproj";
		if (!state.has_shot) {
			if (host->room_time < state.next || py::hypot(tx - x - w / 2, ty - y - h / 2) > num(sim()["activation_px"]) * 256) {
				return;
			}
			double dx = tx - x - w / 2, dy = ty - y - h / 2;
			int64_t slot = std::fabs(dx) >= std::fabs(dy) ? (dx >= 0 ? 3 : 4) : (dy >= 0 ? 2 : 5);
			double delay = presentation_of(host)->wall_turret_prepare(oid, slot);
			state.has_shot = true;
			state.shot_at = host->room_time + delay;
			state.shot_slot = slot;
			state.shot_angle = angle;
			state.next = host->room_time + num(sim()["turret_cooldown_s"]);
			return;
		}
		if (host->room_time < state.shot_at) {
			return;
		}
		state.has_shot = false;
		int64_t slot = state.shot_slot;
		angle = state.shot_angle;
		Dictionary specs = ((Dictionary)host->recipe["mechanics"]).get("turret_specs", Dictionary());
		Dictionary spec = specs.has(String::num_int64(oid)) ? (Dictionary)specs[String::num_int64(oid)] : (Dictionary)specs.get(oid, Dictionary());
		Dictionary shot_props = host->template_props(vid);
		double off[2];
		if (slot == 3 || slot == 4) {
			off[0] = (slot == 3 ? 14080 : 3328) - num(shot_props["wmp"]) / 2;
			off[1] = 8192 - num(shot_props["hmp"]) / 2;
		} else if (spec.has("offset_mp")) {
			Array o = spec["offset_mp"];
			off[0] = num(o[0]);
			off[1] = num(o[1]);
		} else {
			off[0] = (w - num(shot_props["wmp"])) / 2;
			off[1] = slot == 2 ? h : -num(shot_props["hmp"]);
		}
		double speed = 60000.;
		double pos[2] = { x + off[0], y + off[1] }, vel[2] = { speed * std::cos(angle), speed * std::sin(angle) };
		int64_t child = enemies->shot(vid, oid, pos, vel);
		if (vid == "dumb.ricochetproj") {
			enemies->d(*host->actor(child)).kind = "custom-projectile";
			EubEnemies::Custom c;
			c.ricochet = true;
			enemies->custom.set(child, c);
		}
	}

	void step_elevators(double start, double end, const Array &identities);

	void step(double dt) override {
		press();
		double now = host->room_time;
		for (int64_t oid : std::vector<int64_t>(moves.order)) {
			Move *m = moves.find(oid);
			Actor *row = host->actor(oid);
			if (row == nullptr) {
				moves.pop(oid);
				continue;
			}
			double progress = pmin(1., pmax(0., (double)(host->wire_end_ms - m->born_ms) / (double)m->duration_ms));
			for (int j = 0; j < 2; j++) {
				row->pos[j] = m->start[j] + (m->end[j] - m->start[j]) * progress;
			}
			if (progress >= 1) {
				moves.pop(oid);
			}
		}
		for (int64_t oid : std::vector<int64_t>(states.order)) {
			State *state = states.find(oid);
			if (state == nullptr || !host->actors.has(oid)) {
				continue;
			}
			if (state->vid == "dumb.teleportspawner") {
				spawner(oid, *state);
			} else if (state->vid == "dumb.flameturret") {
				laser_step(oid, *state);
			} else {
				turret(oid, *state);
			}
		}
		Dictionary L = laser();
		for (int64_t oid : std::vector<int64_t>(effects.order)) {
			Effect *e = effects.find(oid);
			if (!host->actors.has(oid)) {
				effects.pop(oid);
				continue;
			}
			if (!e->telegraphed) {
				if (host->wire_end_ms >= e->telegraph_at) {
					int64_t off = std::max((int64_t)0, std::min(host->slice_ms, e->telegraph_at - host->sent_ms));
					presentation_of(host)->sound(oid, "dumb.flametelegraph", false, off);
					e->telegraphed = true;
				}
			}
			bool active = e->on <= host->wire_end_ms && host->wire_end_ms < e->off;
			if (active != e->active) {
				presentation_of(host)->modify(oid, "damage", active ? L["damage"] : Variant((int64_t)0));
				e->active = active;
				if (active) {
					presentation_of(host)->sound(oid, "dumb.flamegen");
				}
			}
		}
		Array elevators = ((Dictionary)host->recipe["mechanics"])["elevators"];
		if (!elevators.is_empty()) {
			enemies->player = host->player;
			step_elevators(now - dt, now, elevators);
		}
	}

	Dictionary status() override {
		Dictionary out;
		out["devices"] = (int64_t)states.size();
		out["effects"] = (int64_t)effects.size();
		out["moving_doors"] = (int64_t)moves.size();
		Dictionary spawners;
		for (int64_t oid : states.order) {
			State *s = states.find(oid);
			if (s->vid != "dumb.teleportspawner") {
				continue;
			}
			spawners[String::num_int64(oid)] = dict({ { "alive", (int64_t)s->children.size() }, { "pending", (int64_t)s->pending.size() },
					{ "capacity", ((Dictionary)profiles["USER"])["spawner_capacity"] },
					{ "evidence", "USER two; D native same-creator three-child counterexample unresolved" } });
		}
		out["spawners"] = spawners;
		return out;
	}

	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		auto add = [&](int64_t v) {
			if (terrain.count(v)) {
				out.insert(v);
			}
		};
		for (int64_t oid : owned) {
			add(oid);
		}
		for (int64_t oid : states.order) {
			add(oid);
			for (int64_t c : states.find(oid)->children) {
				add(c);
			}
		}
		for (int64_t oid : effects.order) {
			add(oid);
		}
		for (int64_t oid : moves.order) {
			add(oid);
		}
	}
};

// dumb_common/elevators.step_elevators over the enemies adapter
void EubMechanics::step_elevators(double start, double end, const Array &identities) {
	EubEnemies &self = *enemies;
	const PlayerState *player = self.player;
	if (player == nullptr || !player->alive) {
		return;
	}
	double bottom = -DUMB_INF;
	for (int64_t i = 0; i < identities.size(); i++) {
		bottom = pmax(bottom, num(pget(host->actor(py::to_int(identities[i]))->props, "ymp")));
	}
	double ceiling_rule = num(((Array)((Dictionary)host->recipe["metadata"])["bounds_mp"])[1]) + 16384;
	double speed = 30000., dt = pmax(0., end - start);
	const double MOUNT = 6144, BAND = 8192;
	for (int64_t i = 0; i < identities.size(); i++) {
		int64_t objid = py::to_int(identities[i]);
		Actor *row = self.actor(objid);
		if (row == nullptr) {
			continue;
		}
		DumbRow &r = self.d(*row);
		double x = r.start[0], y = r.start[1], pw = num(row->props["wmp"]);
		Dictionary state = self.lifts.count(objid) ? self.lifts[objid] : Dictionary();
		double feet = (double)(player->ymp + player->hmp), gap = feet - y;
		bool ov = (double)(player->xmp + player->wmp) > x && (double)player->xmp < x + pw;
		double ceiling = ceiling_rule;
		for (int64_t key : self.actors->order) {
			Actor *solid = self.actor(key);
			if (!py::eq(solid->props.get("terraintype", Variant()), (int64_t)1)) {
				continue;
			}
			auto sp = self.position(key, start);
			double underside = sp[1] + num(pget(solid->props, "hmp"));
			if ((double)(player->xmp + player->wmp) > sp[0] && (double)player->xmp < sp[0] + num(pget(solid->props, "wmp")) && underside <= (double)player->ymp + 256) {
				ceiling = pmax(ceiling, underside);
			}
		}
		bool released = py::truthy(state.get("released", false));
		if (!ov || (double)player->ymp > ceiling + (double)player->hmp + 512) {
			released = false;
		}
		bool occupied = ov && !released && std::fabs(gap) <= (py::truthy(state.get("occupied", Variant())) ? BAND : MOUNT);
		bool squeeze = py::truthy(state.get("squeeze", false)) && ov;
		if (occupied && (double)player->ymp <= ceiling + 512 && y <= ceiling + (double)player->hmp + 1024) {
			squeeze = true;
		}
		if (squeeze) {
			occupied = true;
			if (y <= ceiling + 1) {
				squeeze = false;
				occupied = false;
				released = true;
			}
		}
		double target = occupied ? ceiling : bottom;
		double new_y = y + pmax(-speed * dt, pmin(speed * dt, target - y));
		new_y = pmax(ceiling, pmin(bottom, new_y));
		if (std::fabs(new_y - y) > 1e-6) {
			r.start[0] = x;
			r.start[1] = new_y;
			row->pos[0] = x;
			row->pos[1] = new_y;
			self.batch_move_to(objid, py::round(x), py::round(new_y), std::max((int64_t)1, py::round(dt * 1000)), self.offset(end));
		}
		self.lifts[objid] = dict({ { "y", new_y }, { "target", target }, { "occupied", occupied }, { "squeeze", squeeze }, { "released", released } });
	}
}

void EubEnemies::retire(int64_t oid, const Variant &reason, double at, bool native) {
	Actor *row = actor(oid);
	if (row == nullptr) {
		return;
	}
	bool cancel = (reason.get_type() == Variant::INT && (int64_t)reason == 7) || reason == Variant("CANCEL") || reason == Variant("INTERNAL_CANCEL") ||
			reason == Variant("DESTROYREASON_CANCEL");
	if (cancel) {
		host->retire(oid, "CANCEL", native);
		owned.erase(oid);
		special.pop(oid);
		custom.pop(oid);
		return;
	}
	if (row->vid == "dumb.robosweeperbullet") {
		burst(*row, "dumb.shrapnel", 8, 39000., py::to_int(host->template_props("dumb.shrapnel").get("damage", (int64_t)15)));
	} else if (row->vid == "dumb.explodingproj") {
		Dictionary fx = host->template_props("dumb.explodingprojx");
		double point[2] = { row->pos[0] + (num(row->props["wmp"]) - num(fx["wmp"])) / 2, row->pos[1] + (num(row->props["hmp"]) - num(fx["hmp"])) / 2 };
		double zero[2] = { 0, 0 };
		shot("dumb.explodingprojx", oid, point, zero, 0., Dictionary(), "fx");
	}
	row = actor(oid);
	if (row != nullptr && d(*row).kind == "special" && hp_death(reason)) {
		supplies->killed(row->pos[0] + num(row->props["wmp"]) / 2, row->pos[1] + num(row->props["hmp"]) / 2);
	}
	custom.pop(oid);
	special.pop(oid);
	base_retire(oid, reason, at, false);
	host->lifetimes.pop(oid);
	owned.erase(oid);
	if (mechanics_ptr != nullptr) {
		mechanics_ptr->enemy_retired(oid);
	}
}

void EubEnemies::special_step(int64_t oid, Special &state, double dt) {
	Actor *row = actor(oid);
	if (row == nullptr) {
		return;
	}
	const PlayerState *p = player;
	if (p == nullptr || !p->alive) {
		return;
	}
	double x = row->pos[0], y = row->pos[1], w = num(row->props["wmp"]), h = num(row->props["hmp"]);
	double dx = (double)p->xmp + (double)p->wmp / 2 - x - w / 2, dy = (double)p->ymp + (double)p->hmp / 2 - y - h / 2;
	double now = host->room_time;
	Dictionary sim = profiles["SIM"], shield = profiles["SHIELD"];
	bool near_ = py::hypot(dx, dy) <= num(sim["activation_px"]) * 256;
	const std::string &species = state.species;
	if (species == "towersegment") {
		npcs_ground_step(*row, dt, 0.);
		if (near_ && now >= state.next) {
			int64_t direction = dx >= 0 ? 1 : -1;
			Array flights = profiles["TOWER_FLIGHTS"];
			Array flight = flights[rng->choice_index(flights.size())];
			anim(oid, 0, 1188, now);
			state.next = now + num(sim["tower_cycle_s"]);
			state.has_fire = true;
			state.fire = now + .955;
			state.flight = flight;
			state.direction = direction;
		}
		if (state.has_fire && state.fire <= now) {
			double vx = num(state.flight[0]), vy = num(state.flight[1]), g = num(state.flight[2]);
			state.has_fire = false;
			double pos[2] = { x + (state.direction > 0 ? w : -4096), y + 8192 };
			double vel[2] = { (double)state.direction * vx, vy };
			shot("dumb.munitions", oid, pos, vel, g);
		}
	} else if (species == "robosweeper") {
		Dictionary speeds = profiles["SWEEPER_SPEEDS_MP_S"];
		double speed = num(speeds[state.direction]);
		if (fly_step(*row, dt, (double)state.direction * speed, 0)) {
			state.direction *= -1;
		}
		face(*row, (double)state.direction, now);
		set_pose(oid, 2, now);
		if (near_ && now >= state.next && !state.has_fire) {
			double delay = presentation_of(host)->sweeper_prepare(oid);
			state.has_fire = true;
			state.fire = now + delay;
			state.next = now + num(sim["sweeper_shot_s"]);
		}
		if (state.has_fire && state.fire <= now) {
			state.has_fire = false;
			row = actor(oid);
			double ox = row->pos[0] + (d(*row).facing == 0 ? 6144 : 2048), oy = row->pos[1] + 13312;
			double tx = (double)p->cx(), ty = (double)p->cy();
			double angle = std::atan2(ty - oy, tx - ox);
			double s = source_role == "wave_chamber" ? num(sim["sweeper_shot_speed"]) : num(profiles["SWEEPER_SHOT_SPEED_MP_S"]);
			double pos[2] = { ox, oy }, vel[2] = { std::cos(angle) * s, std::sin(angle) * s };
			shot("dumb.robosweeperbullet", oid, pos, vel);
		}
	} else if (species == "shieldturret") {
		if (near_ && now >= state.next) {
			face(*row, dx, now);
			anim(oid, 2, 462, now);
			state.next = now + num(sim["shield_cycle_s"]);
			state.has_shot_at = true;
			state.shot_at = now + num(shield["windup_s"]);
			state.left = 8;
			state.direction = dx >= 0 ? 1 : -1;
		}
		if (state.left && now >= state.shot_at) {
			int64_t direction = state.direction;
			double pos[2] = { x + (direction > 0 ? 10496 : -4864), y + 10752 };
			double vel[2] = { (double)direction * num(shield["speed"]), 0 };
			int64_t child = shot("dumb.turretwave", oid, pos, vel);
			d(*actor(child)).kind = "custom-projectile";
			Custom c;
			c.origin[0] = pos[0];
			c.origin[1] = pos[1];
			c.born = now;
			c.direction = direction;
			custom.set(child, c);
			presentation_of(host)->shield_shot(oid);
			state.left -= 1;
			state.shot_at += num(shield["gap_s"]);
			if (!state.left) {
				state.volley += 1;
				if (state.volley % 2 == 0) {
					int64_t wall = host->create("dumb.shieldwall", x + (direction > 0 ? 16384 : -8192), y, oid);
					decorate(wall, "static");
					owned.insert(wall);
					host->created_at_end(wall);
					presentation_of(host)->sound(wall, "dumb.shieldwallgen", true);
				}
			}
		}
	} else if (species == "tank") {
		if (near_ && now >= state.next) {
			double pos[2] = { x + w / 2, y }, vel[2] = { 0, 20000 };
			shot("dumb.tankmunitions", oid, pos, vel, 340000.);
			state.next = now + 4.;
		}
	}
	row = actor(oid);
	if (row != nullptr) {
		sync_actor(*row, now);
	}
}

void EubEnemies::step(double dt) {
	player = host->player;
	bridge = host->bridge;
	for (int64_t oid : std::vector<int64_t>(actors->order)) {
		if (!actor(oid)->dumb) {
			decorate(oid);
		}
	}
	refresh_geometry();
	double start = host->room_time - dt, end = host->room_time;
	if (controller && player != nullptr && player->alive) {
		Array events;
		if (!wave_started) {
			events.append_array(controller->begin());
			wave_started = true;
		}
		events.append_array(controller->step(dt));
		for (int64_t i = 0; i < events.size(); i++) {
			Dictionary event = events[i];
			if (event["kind"] == Variant("title") && py::truthy(wave_rules.get("titles", false))) {
				// In game only (retail_floors, fullrun_eub_gen.cpp live_wave_rules):
				// MEASURED live, one world title at (50, 20), replaced each second
				host->batch.general.push_back(dict({ { "offset_", offset_now() },
						{ "worldtitle_", dict({ { "title_", event["text"] }, { "x_", (int64_t)50 }, { "y_", (int64_t)20 } }) } }));
			} else if (event["kind"] == Variant("spawn_batch")) {
				Dictionary weights = controller->row["species_weights"];
				Array names = weights.keys();
				std::vector<double> w;
				for (int64_t k = 0; k < names.size(); k++) {
					w.push_back(num(weights[names[k]]));
				}
				fill_roster();
				Dictionary alias = wave_rules.get("species_lane_alias", Dictionary());
				int64_t n = py::to_int(event["count"]);
				for (int64_t k = 0; k < n; k++) {
					String species;
					if (!roster_bag.empty()) {
						species = roster_bag.back();
						roster_bag.pop_back();
					} else {
						species = names[rng->choices_weighted(w, 1)[0]];
					}
					// erocketeer/elight spawn where their plain kinds do
					String lane_species = alias.get(species, species);
					Dictionary body = pack.species_props(species);
					double position[2];
					if (!region_spawn(species, body, position) && !region_spawn(lane_species, body, position)) {
						Array all_lanes = wave_rules["spawn_lanes"], lanes;
						for (int64_t l = 0; l < all_lanes.size(); l++) {
							Dictionary lane = all_lanes[l];
							if (py::truthy(((Dictionary)lane["species"]).get(lane_species, Variant()))) {
								lanes.push_back(lane);
							}
						}
						Dictionary lane = lanes[rng->choice_index(lanes.size())];
						Array rect = lane["rect_mp"];
						double x = num(rect[0]), feet = num(rect[1]), width = num(rect[2]);
						double left = rng->uniform(x, pmax(x, x + width - num(body["wmp"])));
						position[0] = left;
						position[1] = feet - num(body["hmp"]);
					}
					int64_t fx = host->create(species == "heavy" ? "dumb.largeteleportfxenemy" : "dumb.teleportfxenemy", position[0], position[1], 0);
					decorate(fx, "fx");
					host->created_at_end(fx);
					wave_pending.push_back({ end + .775, species, { position[0], position[1] }, fx });
				}
			} else if (event["kind"] == Variant("complete") && mechanics_ptr != nullptr) {
				mechanics_ptr->unlock_exits("encounter:wave_chamber");
			}
		}
		for (auto &p : std::vector<WavePending>(wave_pending)) {
			if (end < p.at) {
				continue;
			}
			auto oid = spawn(p.species, p.pos, 0);
			if (oid) {
				controller->npc_created(*oid);
			}
			for (size_t i = 0; i < wave_pending.size(); i++) {
				if (wave_pending[i].fx == p.fx) {
					wave_pending.erase(wave_pending.begin() + (std::ptrdiff_t)i);
					break;
				}
			}
		}
	}
	std::map<int64_t, std::pair<bool, double>> saved;
	for (int64_t oid : owned) {
		Actor *row = actor(oid);
		if (row != nullptr && row->dumb && d(*row).has_expire) {
			saved[oid] = { true, d(*row).expire };
			d(*row).expire = host->wire_lifetime_due(oid) == 1 ? -DUMB_INF : DUMB_INF;
		}
	}
	step_dynamics(start, end);
	for (auto &[oid, value] : saved) {
		Actor *row = actor(oid);
		if (row != nullptr) {
			d(*row).expire = value.second;
		}
	}
	for (int64_t oid : std::vector<int64_t>(special.order)) {
		Special *s = special.find(oid);
		if (s != nullptr) {
			special_step(oid, *s, dt);
		}
	}
	Dictionary shield = profiles["SHIELD"];
	for (int64_t oid : std::vector<int64_t>(custom.order)) {
		Custom *state = custom.find(oid);
		Actor *row = actor(oid);
		if (state == nullptr || row == nullptr) {
			continue;
		}
		if (state->ricochet) {
			DumbRow &r = d(*row);
			bool had = r.has_expire;
			double deadline = r.expire;
			r.has_expire = true;
			r.expire = host->wire_lifetime_due(oid) == 1 ? -DUMB_INF : DUMB_INF;
			step_bounding(*row, dt, end);
			Actor *again = actor(oid);
			if (again != nullptr) {
				d(*again).has_expire = had;
				d(*again).expire = deadline;
			}
			continue;
		}
		double age = end - state->born;
		double x = state->origin[0] + (double)state->direction * num(shield["speed"]) * age;
		double y = state->origin[1] + num(shield["amplitude"]) * std::sin(2 * 3.141592653589793 * age / num(shield["period_s"]));
		double target[2] = { x, y }, size[2] = { num(row->props["wmp"]), num(row->props["hmp"]) };
		bool hit = false;
		for (auto &wall : walls) {
			double rect[4] = { wall[0], wall[1], wall[2], wall[3] };
			if (dumb_sweep_entry(row->pos, target, size, rect)) {
				hit = true;
				break;
			}
		}
		if (hit) {
			eub_retire(oid, (int64_t)5);
		} else {
			row->pos[0] = x;
			row->pos[1] = y;
			sync_actor(*row, end);
		}
	}
}

} // namespace

std::unique_ptr<Runtime> exploration(Transport *server, RoomInstance *instance, Bridge *bridge, Pack *pack, bool wave_chamber, std::string *error) {
	auto session = std::make_unique<ActorSession>(server, instance, bridge, pack, "eub_run",
			[wave_chamber](ActorSession *host) {
				auto enemies = std::make_unique<EubEnemies>(host);
				if (wave_chamber && !enemies->controller) {
					enemies->controller = std::make_unique<DumbWave>(enemies->wave_rules, host->instance->seed);
				}
				return enemies;
			},
			[](ActorSession *host) {
				auto mechanics = std::make_unique<EubMechanics>(host);
				auto *enemies = static_cast<EubEnemies *>(host->enemies.get());
				mechanics->enemies = enemies;
				enemies->mechanics_ptr = mechanics.get();
				return mechanics;
			},
			[](ActorSession *host) { return std::make_unique<EubPresentation>(host); });
	if (!session->error.empty()) {
		*error = session->error;
	}
	return session;
}

} // namespace eub
} // namespace fullrun
