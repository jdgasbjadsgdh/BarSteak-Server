// The Elite Jungle's mid encounter in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/jungle_mid/session.py JungleMidLiveSession (over
// jungle_common/session.py JungleRoomActors), controller.py
// JungleMidController (thirteen damage gates) and orbits.py, on the run's
// compiled mid pack (est_run/scene.py CompiledMidPack), rolled again with the
// room's seed as the session's prepare() does.

#include "fullrun_jungle_encounters.h"

#include "fullrun_dumb.h"
#include "fullrun_jungle.h"
#include "fullrun_pylit.h"

#include <algorithm>
#include <cmath>
#include <functional>

using namespace godot;

namespace fullrun {
namespace jungle {

namespace {

constexpr double INF = std::numeric_limits<double>::infinity();
constexpr double TAU = 2 * PI;

// jungle_mid/controller.py JungleMidController
class MidController {
public:
	MidController(const Dictionary &p_entities, int64_t seed) : entities(p_entities), rng(seed) {
		hp = num(mouth()["hp_per_bar"]);
	}
	Dictionary entities;
	PyRandom rng;
	double time = 0.;
	int64_t broken = 0;
	double damage_total = 0.;
	double hp = 0.;
	std::string state = "idle";
	bool started = false, cocoons = false;
	struct Queued {
		double at;
		int64_t seq;
		Dictionary event;
		bool operator>(const Queued &o) const { return at > o.at || (at == o.at && seq > o.seq); }
	};
	std::vector<Queued> queue;
	int64_t sequence = 0;

	Dictionary mouth() const { return entities["mouth"]; }
	Dictionary cocoon() const { return entities["cocoons"]; }
	double reaction() const { return num(((Dictionary)entities["movement"])["reaction_s"]); }

	Array begin() {
		Array out;
		if (started) {
			return out;
		}
		started = true;
		Dictionary e;
		e["kind"] = "wave";
		e["at"] = time;
		e["ring"] = (int64_t)0;
		out.push_back(e);
		return out;
	}

	void schedule(double at, const char *kind, const Dictionary &values = Dictionary()) {
		sequence += 1;
		Dictionary e;
		e["kind"] = kind;
		e["at"] = at;
		Array k = values.keys();
		for (int64_t i = 0; i < k.size(); i++) {
			e[k[i]] = values[k[i]];
		}
		queue.push_back({ at, sequence, e });
		std::push_heap(queue.begin(), queue.end(), std::greater<Queued>());
	}

	Array add_damage(double value) {
		Array out;
		if (!std::isfinite(value) || value <= 0 || !started || !(state == "idle" || state == "sweep")) {
			return out;
		}
		double taken = std::min(value, hp);
		hp -= taken;
		damage_total += taken;
		if (hp > 0) {
			return out;
		}
		broken += 1;
		Dictionary config = mouth();
		state = broken == py::to_int(config["bars"]) ? "finishing" : "recovering";
		hp = num(config["hp_per_bar"]);
		Dictionary ring;
		ring["ring"] = broken;
		schedule(time + num(config["wave_delay_s"]), "wave", ring);
		schedule(time + reaction(), "motion");
		Dictionary c = cocoon();
		if (broken >= py::to_int(c["unlock_bars"]) && !cocoons) {
			cocoons = true;
			Array first = c["first_cast_delay_s"];
			schedule(time + rng.uniform(num(first[0]), num(first[1])), "egg_cast");
		}
		if (state == "finishing") {
			schedule(time + num(config["finish_delay_s"]), "victory");
		} else {
			schedule(time + num(config["recovery_s"]), "recover");
		}
		Dictionary e;
		e["kind"] = "bar_break";
		e["at"] = time;
		e["bar"] = broken;
		out.push_back(e);
		return out;
	}

	Array step(double dt) {
		double end = time + dt;
		Array events;
		while (!queue.empty() && queue.front().at <= end + 1e-9) {
			std::pop_heap(queue.begin(), queue.end(), std::greater<Queued>());
			Queued q = queue.back();
			queue.pop_back();
			if (state == "defeated") {
				continue;
			}
			String kind = q.event["kind"];
			if (kind == "recover") {
				hp = num(mouth()["hp_per_bar"]);
				state = broken >= 2 ? "sweep" : "idle";
			} else if (kind == "victory") {
				state = "defeated";
			} else if (kind == "egg_cast") {
				if (state == "finishing") {
					continue;
				}
				Dictionary c = cocoon();
				schedule(q.at + num(c["cast_windup_s"]), "egg");
				schedule(q.at + reaction(), "motion");
				Array interval = c["interval_s"];
				schedule(q.at + rng.uniform(num(interval[0]), num(interval[1])), "egg_cast");
			}
			events.push_back(q.event);
		}
		time = end;
		return events;
	}

	Dictionary status() const {
		int64_t bars = py::to_int(mouth()["bars"]);
		Dictionary gate;
		gate["bars"] = cocoon()["unlock_bars"];
		gate["enabled"] = cocoons;
		Dictionary out;
		out["state"] = py::str(state);
		out["time"] = time;
		out["broken_bars"] = broken;
		out["bars_left"] = bars - broken;
		out["bar_hp"] = hp;
		out["damage_total"] = damage_total;
		out["cocoon_gate"] = gate;
		return out;
	}
};

const char *destroy_name(int64_t reason) { return reason == 2 ? "HITPOINTS" : reason == 6 ? "LIFETIME" : "INTERNAL"; }
bool hp_death(const Variant &reason) {
	return py::eq(reason, (int64_t)2) || reason == Variant("HITPOINTS") || reason == Variant("DESTROYREASON_HITPOINTS");
}

struct WormMotion {
	std::string kind;
	double epoch = 0;
	std::array<double, 2> start{ 0, 0 }, target{ 0, 0 }, center{ 0, 0 };
	double rx = 0, ry = 0, phase = 0, drx = 0, dry = 0;
	double accel[2] = { 0, 0 };
};

// jungle_mid/session.py JungleMidLiveSession
class MidSession : public Encounter, public JungleActors {
public:
	Transport *server;
	Bridge *live_bridge;
	std::shared_ptr<Layouts> layouts;
	DeltaBatch own_batch;
	PyRandom own_rng;
	est::EncounterPack pack;
	std::unique_ptr<SupplyDrops> supplies;
	int64_t seed;
	double frame_start = 0., wire_ms = 0.;
	int64_t sent_ms = 0, frames = 0, next_id = 0;
	std::unique_ptr<MidController> controller;
	std::string phase = "waiting";
	std::vector<Rect> solids;
	double bounds[4] = { 0, 0, 0, 0 };
	int64_t mouth_id = 0;
	std::array<double, 2> mouth_position{ 0, 0 }, base_position{ 0, 0 }, rest_mouth{ 0, 0 };
	std::optional<WormMotion> worm_motion;
	double worm_velocity[2] = { 0., 0. };
	double motion_decision = INF;
	Array pushers;
	Dictionary scene, entities;

	MidSession(Transport *p_server, Bridge *p_bridge, est::EstPack *run_pack, int64_t p_seed, std::string *err) :
			server(p_server), live_bridge(p_bridge), layouts(p_server->layouts), own_batch(p_server->layouts, 1), own_rng(p_seed), seed(p_seed) {
		supplies = std::make_unique<SupplyDrops>(server, &error, "jungle_mid", SupplyDrops::os_random());
		// prepare(): self.pack.rolled_world(self.seed)
		if (!run_pack->roll("mid", seed, err)) {
			return;
		}
		pack = *run_pack->encounter_pack("mid");
		pack.run_objects = py::deepcopy(pack.run_objects);
		PackedByteArray text = run_pack->archive->read("localserver/maps/jungle_mid/params.py");
		fauna = py_literals(std::string((const char *)text.ptr(), (size_t)text.size()));
		scene = pack.data["scene"];
		entities = pack.data["entities"];
		Dictionary cocoons = entities["cocoons"];
		egg_gravity = num(cocoons["egg_gravity_mp_s2"]);
		spitter_radius = num(cocoons["spitter_acquire_radius_mp"]);
		spitter_windup = num(cocoons["spitter_windup_s"]);
		for (const char *k : { "spawns", "pods", "hoppers", "hives", "shots", "cap_skips", "lifetime", "wall_hits", "pincer_slashes", "native_damage",
					 "native_destroy", "rings", "eggs", "transforms" }) {
			counts.values.set(k, 0);
		}
		next_id = gen::max_key(pack.run_objects) + 1000;
		Array ids = pack.run_objects.keys();
		for (int64_t i = 0; i < ids.size(); i++) {
			add_row(py::to_int(ids[i]), pack.run_objects[ids[i]], 0.);
		}
		for (auto &s : est::platform_slabs(pack.run_objects)) {
			platforms.push_back({ num(s[0]), num(s[1]), num(s[2]), num(s[3]) });
		}
		for (int64_t i = 0; i < pack.protected_platforms.size(); i++) {
			Array r = pack.protected_platforms[i];
			Rect p{ num(r[0]), num(r[1]), num(r[2]), num(r[3]) };
			if (!is_protected(p)) {
				protected_platforms.push_back(p);
			}
		}
		for (int64_t i = 0; i < ids.size(); i++) {
			Dictionary p = pack.run_objects[ids[i]];
			Variant t = p.get("terraintype", Variant());
			if (py::eq(t, (int64_t)1) || py::eq(t, (int64_t)2)) {
				solids.push_back({ pnum(p, "xmp"), pnum(p, "ymp"), pnum(p, "wmp"), pnum(p, "hmp") });
			}
		}
		Array b = scene["bounds_mp"];
		for (int i = 0; i < 4; i++) {
			bounds[i] = num(b[i]);
		}
		pit_y = bounds[3];
		mouth_id = py::to_int(scene["mouth"]);
		Row &mouth = *actors.find(mouth_id);
		mouth.kind = "boss";
		mouth.hp = (int64_t)575;
		mouth_position = mouth.pos;
		base_position = actors.find(py::to_int(scene["base"]))->pos;
		rest_mouth = mouth_position;
		pincer_pairs = py::deepcopy(pack.pincers);
		for (int64_t i = 0; i < pincer_pairs.size(); i++) {
			Dictionary p = pincer_pairs[i];
			PincerTimer t;
			t.remain = own_rng.uniform(0., F("PINCER_CD_S"));
			pincer_timers[py::to_int(p["left"])] = t;
		}
		pushers = py::deepcopy(pack.pushers);
		for (int64_t i = 0; i < pack.hives.size(); i++) {
			activate_hive(py::to_int(pack.hives[i]), (int64_t)1125);
		}
		for (int64_t i = 0; i < pack.skitters.size(); i++) {
			activate_skitter(py::to_int(pack.skitters[i]));
		}
		body_positions();
	}

	// JungleActors' host
	PyRandom &rng() override { return own_rng; }
	DeltaBatch &batch() override { return own_batch; }
	int64_t offset(double at) override { return std::max((int64_t)0, py::round((at - frame_start) * 1000.)); }
	DeltaBatch *delta_batch() override { return &own_batch; }
	void set_bridge(Bridge *p) override { live_bridge = p; }

	// JungleRoomActors._add_actor
	Row &add_row(int64_t objid, const Dictionary &props, double at, const std::string &kind = "static", const Variant &hp = Variant(), const Ai *ai = nullptr,
			const double *vel = nullptr, const double *accel = nullptr, std::optional<int64_t> parent = std::nullopt) {
		Row row;
		row.objid = objid;
		row.props = py::deepcopy(props);
		row.kind = kind;
		row.hp = hp;
		if (ai) {
			row.ai = *ai;
		}
		row.vid = props.get("vid", "");
		row.npc = kind == "npc";
		row.parent = parent;
		row.pos = { pnum(props, "xmp"), pnum(props, "ymp") };
		if (vel) {
			row.vel[0] = vel[0];
			row.vel[1] = vel[1];
		}
		if (accel) {
			row.accel[0] = accel[0];
			row.accel[1] = accel[1];
		}
		row.sent = row.pos;
		row.sent_at = row.send_at = at;
		row.facing = pnum(props, "facing");
		return actors.set(objid, row);
	}

	int64_t create(const String &vid, Dictionary props, double at, const std::string &kind = "npc", const Variant &hp = Variant(), const Ai *ai = nullptr,
			const double *vel = nullptr, const double *accel = nullptr, std::optional<int64_t> parent = std::nullopt) override {
		next_id += 1;
		int64_t objid = next_id;
		Dictionary full = props.duplicate(false);
		full["vid"] = vid;
		if (!full.has("ownertype")) {
			full["ownertype"] = (int64_t)2;
		}
		add_row(objid, full, at, kind, hp, ai, vel, accel, parent);
		std::string err;
		own_batch.create(objid, dumb_normalize(*layouts, "Properties", py::deepcopy(full), &err), parent ? *parent : 0, offset(at));
		counts.add("spawns");
		return objid;
	}

	void sync_actor(Row &row, double at, std::optional<double> interval = std::nullopt) override {
		if (row.native_motion || at < row.send_at) {
			return;
		}
		if (std::fabs(row.pos[0] - row.sent[0]) < 256 && std::fabs(row.pos[1] - row.sent[1]) < 256) {
			return;
		}
		int64_t dt_ms = std::max((int64_t)1, py::round((at - row.sent_at) * 1000.));
		own_batch.move_to(row.objid, py::round(row.pos[0]), py::round(row.pos[1]), dt_ms, offset(at));
		row.sent = row.pos;
		row.sent_at = at;
		row.send_at = at + (interval ? *interval : (row.kind == "projectile" ? 0.05 : 0.08));
	}

	void retire(int64_t objid, const Variant &reason, double at, bool native = false) override {
		Row row;
		if (!actors.pop(objid, &row)) {
			return;
		}
		retired.insert(objid);
		if (row.kind == "npc" && row.ai.species != "hopper" && hp_death(reason)) {
			supplies->killed(row.pos[0] + pnum(row.props, "wmp") / 2., row.pos[1] + pnum(row.props, "hmp") / 2.);
		}
		if (!native) {
			int64_t code = reason.get_type() == Variant::INT ? (int64_t)reason : 1;
			own_batch.destroy(objid, 1, destroy_name(code), offset(at));
		}
	}

	Dictionary species_props(const String &vid) {
		Dictionary dynamic = pack.data["dynamic"];
		if (dynamic.has(vid)) {
			return py::deepcopy(dynamic[vid]);
		}
		Dictionary t = pack.data["templates"];
		Array keys = t.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary p = t[keys[i]];
			if (p.get("vid", Variant()) == Variant(vid)) {
				return py::deepcopy(p);
			}
		}
		return Dictionary();
	}

	Dictionary spawn_props(const String &vid) override {
		Dictionary spawn = fauna["SPAWN_PROPS"];
		Dictionary props = spawn.has(vid) ? ((Dictionary)spawn[vid]).duplicate(false) : Dictionary();
		Dictionary recorded = species_props(vid);
		Array keys = recorded.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			if (!props.has(keys[i])) {
				props[keys[i]] = recorded[keys[i]];
			}
		}
		props["ownertype"] = (int64_t)2;
		recorded = species_props(vid);
		keys = recorded.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			props[keys[i]] = recorded[keys[i]];
		}
		return props;
	}

	// JungleMidLiveSession._transform
	void transform(Row &row, const String &vid, const std::string &species, int64_t hp, double at) override {
		int64_t old = row.objid;
		if (!actors.has(old)) {
			return;
		}
		double old_center = row.pos[0] + num(row.props["wmp"]) / 2;
		Dictionary props = spawn_props(vid);
		Rect plat = *row.ai.platform;
		double pw = num(props["wmp"]), ph = num(props["hmp"]);
		double x = std::min(std::max(old_center - pw / 2, plat[0]), plat[0] + plat[2] - pw);
		double y = plat[1] - ph;
		Ai ai;
		ai.species = species;
		ai.platform = plat;
		ai.born = at;
		if (species == "larva") {
			ai.transform = at + 1.4;
			ai.direction = rng().choice_index(2) == 0 ? -1 : 1;
		} else if (species == "chrysalis") {
			double life = num(((Dictionary)entities["cocoons"])["chrysalis_lifetime_s"]);
			ai.transform = at + life;
			props["lifetime"] = py::round(life * 1000);
			Dictionary anim;
			anim["animid"] = (int64_t)0;
			anim["time"] = (int64_t)1452;
			props["animprops"] = anim;
		} else {
			ai.next_shot = at + 3.;
			props["pose"] = (int64_t)1;
			props["facing"] = (int64_t)0;
		}
		retire(old, (int64_t)1, at);
		props["xmp"] = py::round(x);
		props["ymp"] = py::round(y);
		props["hitpoints"] = hp;
		create(vid, props, at, "npc", hp, &ai);
		counts.add("transforms");
	}

	const PlayerState *target_player(const std::array<double, 2> &origin) override { return dumb_nearest(live_bridge, origin[0], origin[1]); }
	void chain_tick(Row &row, double at) override {}

	void body_positions() {
		double base_center[2] = { base_position[0] + 51200, base_position[1] + 51200 };
		double mouth_center[2] = { mouth_position[0] + 12288, mouth_position[1] + 12288 };
		Array segments = scene["segments"];
		const double fractions[] = { .14, .28, .42, .57, .71, .85 };
		for (int64_t i = 0; i < segments.size() && i < 6; i++) {
			Row *r = actors.find(py::to_int(segments[i]));
			if (r != nullptr) {
				for (int j = 0; j < 2; j++) {
					r->pos[j] = base_center[j] + (mouth_center[j] - base_center[j]) * fractions[i] - 25600;
				}
			}
		}
		Row *head = actors.find(py::to_int(scene["head"]));
		if (head != nullptr) {
			head->pos = { mouth_position[0] - 13312, mouth_position[1] - 13312 };
		}
	}

	void send_move(int64_t oid, const Dictionary &move, double at) {
		std::string err;
		own_batch.modify(oid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", dumb_normalize(*layouts, "Properties_Move", move, &err), offset(at));
	}

	void action(const Dictionary &event) {
		String kind = event["kind"];
		double at = num(event["at"]);
		if (kind == "bar_break") {
			phase = py::to_int(event["bar"]) == 13 ? "finishing" : "recovering";
			Row *row = actors.find(mouth_id);
			if (row != nullptr) {
				mouth_position = row->pos;
				row->hp = (int64_t)575;
				row->props["invulnerable"] = true;
				own_batch.modify(mouth_id, "INVULNERABLE", Variant(), true, Variant(), String(), Variant(), offset(at));
				own_batch.modify(mouth_id, "HITPOINTS", (int64_t)575, Variant(), Variant(), String(), Variant(), offset(at));
				own_batch.animprops(mouth_id, 2, 924, false, offset(at));
			}
			for (int64_t oid : std::vector<int64_t>(actors.order)) {
				Row &orb = *actors.find(oid);
				if (orb.orbit) {
					orb.orbit->expand();
					send_move(oid, orb.orbit->wire(mouth_id, at), at);
				}
			}
		} else if (kind == "recover") {
			Row *row = actors.find(mouth_id);
			if (row != nullptr) {
				row->props["invulnerable"] = false;
				own_batch.modify(mouth_id, "INVULNERABLE", Variant(), false, Variant(), String(), Variant(), offset(at));
			}
			phase = controller->broken >= 2 ? "sweep" : "idle";
		} else if (kind == "motion") {
			choose_motion(at);
		} else if (kind == "wave") {
			spawn_ring(py::to_int(event["ring"]), at);
		} else if (kind == "egg") {
			spawn_egg(at, mouth_id);
		} else if (kind == "egg_cast") {
			own_batch.animprops(mouth_id, 2, 924, false, offset(at));
		} else if (kind == "victory") {
			victory(at);
		}
	}

	void spawn_ring(int64_t ring, double at) {
		Dictionary props = spawn_props("jungle.swirlb");
		for (int64_t n = 0; n < 5; n++) {
			Ai ai;
			ai.species = "orbiter";
			ai.ring = ring;
			ai.born = at;
			ai.next_shot = at + rng().uniform(1., 4.);
			Dictionary p = props.duplicate(false);
			p["xmp"] = py::round(mouth_position[0] + 4096);
			p["ymp"] = py::round(mouth_position[1] + 4096);
			int64_t oid = create("jungle.swirlb", p, at, "npc", (int64_t)600, &ai, nullptr, nullptr, mouth_id);
			Row &row = *actors.find(oid);
			row.native_motion = true;
			row.orbit = std::make_shared<Orbit>(n, ring, at, (Dictionary)entities["orbiters"]);
			own_batch.animprops(oid, 1, 528, false, offset(at));
			send_move(oid, row.orbit->wire(mouth_id, at), at);
		}
		counts.add("rings");
	}

	Dictionary ellipse_wire() {
		WormMotion &m = *worm_motion;
		Dictionary e;
		e["xmp"] = py::round(m.center[0]);
		e["ymp"] = py::round(m.center[1]);
		e["radiusamp"] = py::round(m.rx);
		e["radiusbmp"] = py::round(m.ry);
		e["period"] = (int64_t)6000;
		e["pos"] = py::round(m.phase * 6000);
		e["ravel"] = py::round(m.drx / 1000);
		e["rbvel"] = py::round(m.dry / 1000);
		Dictionary out;
		out["elliptical"] = e;
		return out;
	}

	// _choose_motion: stage 2 transit, stage 6 ellipse, stage 10 acceleration
	void choose_motion(double at) {
		int64_t bars = controller->broken;
		if (bars < 2) {
			return;
		}
		Row &row = *actors.find(mouth_id);
		Dictionary config = entities["movement"];
		Dictionary move;
		auto to_start = [&](double tx, double ty, int64_t dt) {
			Dictionary start;
			start["xmp"] = py::round(row.pos[0]);
			start["ymp"] = py::round(row.pos[1]);
			Dictionary to;
			to["xmp"] = py::round(tx);
			to["ymp"] = py::round(ty);
			to["dt"] = dt;
			to["start"] = start;
			Dictionary m;
			m["to"] = to;
			return m;
		};
		if (bars < 6) {
			double angle = rng().uniform(0, TAU);
			double radius = num(config["transit_radius_mp"]);
			WormMotion m;
			m.kind = "transit";
			m.epoch = at;
			m.start = row.pos;
			m.target = { rest_mouth[0] + radius * std::cos(angle), rest_mouth[1] + radius * std::sin(angle) };
			worm_motion = m;
			move = to_start(m.target[0], m.target[1], 4000);
			motion_decision = at + num(config["decision_s"]);
		} else if (bars < 10) {
			Array off = config["ellipse_center_offset_mp"];
			WormMotion m;
			m.kind = "ellipse";
			m.center = { base_position[0] + num(off[0]), base_position[1] + num(off[1]) };
			double radius = py::hypot(row.pos[0] - m.center[0], row.pos[1] - m.center[1]);
			double angle = std::atan2(row.pos[1] - m.center[1], row.pos[0] - m.center[0]);
			m.rx = m.ry = radius;
			m.phase = py::mod(angle / TAU, 1.0);
			m.drx = (double)rng().randint(5, 9) * 1000.;
			m.dry = (double)rng().randint(5, 9) * 1000.;
			worm_motion = m;
			motion_decision = INF;
			move = ellipse_wire();
		} else {
			double angle = rng().uniform(0, TAU);
			double target[2] = { rest_mouth[0] + 102400 * std::cos(angle), rest_mouth[1] + 102400 * std::sin(angle) };
			double dx = target[0] - row.pos[0], dy = target[1] - row.pos[1];
			double distance = std::max(1., py::hypot(dx, dy));
			int64_t accel[2] = { py::round(9 * dx / distance), py::round(9 * dy / distance) };
			WormMotion m;
			m.kind = "velocity";
			m.accel[0] = (double)accel[0] * 3906.25;
			m.accel[1] = (double)accel[1] * 3906.25;
			worm_motion = m;
			motion_decision = at + rng().uniform(2., 3.5);
			move = to_start(row.pos[0], row.pos[1], 1);
			row.sent = row.pos;
			row.sent_at = at - .05;
			row.send_at = at;
		}
		row.native_motion = worm_motion->kind != "velocity";
		send_move(mouth_id, move, at);
	}

	void step_worm(double dt, double at) {
		Row *rp = actors.find(mouth_id);
		if (rp == nullptr || !worm_motion) {
			return;
		}
		Row &row = *rp;
		std::array<double, 2> previous = row.pos;
		WormMotion &m = *worm_motion;
		Dictionary config = entities["movement"];
		if (m.kind == "transit") {
			double f = std::min(1., std::max(0., (at - m.epoch) / 4.));
			row.pos = { m.start[0] + (m.target[0] - m.start[0]) * f, m.start[1] + (m.target[1] - m.start[1]) * f };
		} else if (m.kind == "ellipse") {
			m.phase = py::mod(m.phase + dt / 6., 1.0);
			m.rx += m.drx * dt;
			m.ry += m.dry * dt;
			double angle = m.phase * TAU;
			row.pos = { m.center[0] + m.rx * std::cos(angle), m.center[1] + m.ry * std::sin(angle) };
			if ((std::max(m.rx, m.ry) >= 102400 && m.drx > 0) || (std::min(m.rx, m.ry) <= 6144 && m.drx < 0)) {
				m.drx = -m.drx;
				m.dry = -m.dry;
				send_move(mouth_id, ellipse_wire(), at);
			}
		} else {
			double offset_[2] = { row.pos[0] - rest_mouth[0], row.pos[1] - rest_mouth[1] };
			double radius = py::hypot(offset_[0], offset_[1]);
			double max_distance = num(config["max_distance_mp"]);
			if (radius > num(config["turn_distance_mp"])) {
				double normal[2] = { offset_[0] / std::max(1., radius), offset_[1] / std::max(1., radius) };
				double strength = num(config["accel_wire"]) * 3906.25;
				m.accel[0] = -normal[0] * strength;
				m.accel[1] = -normal[1] * strength;
				double radial = worm_velocity[0] * normal[0] + worm_velocity[1] * normal[1];
				double allowed = std::sqrt(2 * strength * std::max(0., max_distance - radius));
				if (radial > allowed) {
					worm_velocity[0] -= normal[0] * (radial - allowed);
					worm_velocity[1] -= normal[1] * (radial - allowed);
				}
			}
			for (int j = 0; j < 2; j++) {
				double velocity = std::max(-156250., std::min(156250., worm_velocity[j] + m.accel[j] * dt));
				row.pos[j] += (velocity + worm_velocity[j]) * dt / 2;
				worm_velocity[j] = velocity;
			}
			offset_[0] = row.pos[0] - rest_mouth[0];
			offset_[1] = row.pos[1] - rest_mouth[1];
			radius = py::hypot(offset_[0], offset_[1]);
			if (radius > max_distance) {
				double normal[2] = { offset_[0] / radius, offset_[1] / radius };
				row.pos = { rest_mouth[0] + normal[0] * max_distance, rest_mouth[1] + normal[1] * max_distance };
				double radial = std::max(0., worm_velocity[0] * normal[0] + worm_velocity[1] * normal[1]);
				worm_velocity[0] -= normal[0] * radial;
				worm_velocity[1] -= normal[1] * radial;
			}
			sync_actor(row, at, .05);
		}
		if (m.kind != "velocity") {
			worm_velocity[0] = (row.pos[0] - previous[0]) / dt;
			worm_velocity[1] = (row.pos[1] - previous[1]) / dt;
		}
		mouth_position = row.pos;
		body_positions();
		if (at >= motion_decision) {
			choose_motion(at);
		}
	}

	void step_pushers(double at) {
		for (int64_t i = 0; i < pushers.size(); i++) {
			Dictionary pusher = pushers[i];
			Row *row = actors.find(py::to_int(pusher["objid"]));
			if (row == nullptr) {
				continue;
			}
			double lo = num(pusher["lo"]), span = num(pusher["hi"]) - lo;
			double phase_ = py::mod(num(pusher["phase"]) + at * 25600 / span, 2.0);
			row->pos[0] = lo + span * (phase_ <= 1 ? phase_ : 2 - phase_);
			sync_actor(*row, at, .05);
		}
	}

	void aimed_shot(Row &row, double at) {
		std::array<double, 2> c{ row.pos[0] + pnum(row.props, "wmp") / 2, row.pos[1] + pnum(row.props, "hmp") / 2 };
		auto target = player_center(nullptr);
		double angle = std::atan2(target[1] - c[1], target[0] - c[0]);
		double speed = F("SWIRL_SPEED_MP_S");
		double vel[2] = { std::cos(angle) * speed, std::sin(angle) * speed };
		spawn_shot("swirlbb", row.objid, at, { c[0] - 2048, c[1] - 2048 }, vel, degrees(std::atan2(vel[1], vel[0])));
	}

	void orbiter_tick(Row &row, double dt, double at) {
		if (row.orbit->advance(at - dt, at)) {
			send_move(row.objid, row.orbit->wire(mouth_id, at), at);
		}
		row.pos = row.orbit->position(mouth_position);
		if (at >= row.ai.next_shot) {
			int64_t objid = row.objid;
			aimed_shot(row, at);
			Array interval = ((Dictionary)entities["orbiters"])["shot_interval_s"];
			actors.find(objid)->ai.next_shot = at + rng().uniform(num(interval[0]), num(interval[1]));
		}
	}

	void npc_tick(Row &row, double dt, double at) {
		const std::string species = row.ai.species;
		if (species == "skitter") {
			skitter_tick(row, dt, at);
		} else if (species == "pod") {
			pod_tick(row, at);
		} else if (species == "hive") {
			hive_tick(row, at);
		} else if (species == "hopper") {
			hopper_tick(row, dt, at);
		} else if (species == "orbiter") {
			orbiter_tick(row, dt, at);
		} else if (species == "egg" || species == "larva" || species == "chrysalis" || species == "spitter") {
			cocoon_tick(row, dt, at);
		}
	}

	void step_npcs(double start, double end) {
		double dt = std::max(0., end - start);
		for (int64_t oid : std::vector<int64_t>(actors.order)) {
			Row *row = actors.find(oid);
			if (row == nullptr || row->kind != "npc" || retired.count(oid)) {
				continue;
			}
			npc_tick(*row, dt, end);
			row = actors.find(oid);
			if (row != nullptr) {
				sync_actor(*row, end);
			}
		}
	}

	bool outside(double x, double y, const Dictionary &props) const {
		return x < bounds[0] - 400000 || y < bounds[1] - 400000 || x + pnum(props, "wmp") > bounds[2] + 400000 || y + pnum(props, "hmp") > bounds[3] + 400000;
	}
	bool blocked(double x, double y, const Dictionary &props, const String &shot) const {
		Dictionary shots = fauna["SHOTS"];
		Dictionary spec = shots.has(shot) ? (Dictionary)shots[shot] : Dictionary();
		if (!py::truthy(spec.get("terrain", Variant()))) {
			return outside(x, y, props);
		}
		double w = pnum(props, "wmp"), h = pnum(props, "hmp");
		for (auto &s : solids) {
			if (x < s[0] + s[2] && x + w > s[0] && y < s[1] + s[3] && y + h > s[1]) {
				return true;
			}
		}
		return outside(x, y, props);
	}

	void step_projectiles(double start, double end) {
		double dt = end - start;
		for (int64_t oid : std::vector<int64_t>(actors.order)) {
			Row *row = actors.find(oid);
			if (row == nullptr) {
				continue;
			}
			if (row->kind == "projectile") {
				row->pos = { row->pos[0] + row->vel[0] * dt, row->pos[1] + row->vel[1] * dt };
				bool expired = end >= *row->expire;
				if (expired || blocked(row->pos[0], row->pos[1], row->props, row->shot)) {
					retire(oid, (int64_t)(expired ? 6 : 1), end);
				} else {
					sync_actor(*row, end, .05);
				}
			} else if (row->kind == "fx" && row->expire && end >= *row->expire) {
				retire(oid, (int64_t)6, end);
			}
		}
	}

	std::vector<const PlayerState *> combat_players() override { return active_players(live_bridge); }

	void npc_died(int64_t objid, Row &row, double at) {
		if (row.ai.species == "hopper") {
			hopper_burst(row, at);
		}
		retire(objid, (int64_t)2, at);
	}

	void feedback(const Dictionary &event) {
		Variant o = event.get("ownerid", Variant());
		if ((py::truthy(o) ? py::to_int(o) : (int64_t)1) != 1) {
			return;
		}
		Variant v = event.get("victim", Variant());
		int64_t victim = py::truthy(v) ? py::to_int(v) : 0;
		Row *row = actors.find(victim);
		if (row == nullptr) {
			return;
		}
		Variant kind = event.get("kind", Variant());
		if (victim == mouth_id) {
			if (!controller) {
				return;
			}
			double value = 0;
			if (kind == Variant("damage")) {
				Variant val = event.get("value", Variant());
				value = py::truthy(val) ? (double)py::to_int(val) : 0;
			}
			if (kind == Variant("destroy")) {
				Variant r = event.get("reason", Variant());
				if ((py::truthy(r) ? py::to_int(r) : 1) == 2) {
					value = controller->hp;
				}
			}
			if (value > 0) {
				counts.add("native_damage");
				Array actions = controller->add_damage(value);
				for (int64_t i = 0; i < actions.size(); i++) {
					action(actions[i]);
				}
				Row *mouth = actors.find(victim);
				if (mouth != nullptr) {
					mouth->hp = controller->hp;
					own_batch.modify(victim, "HITPOINTS", (int64_t)std::ceil(controller->hp));
				}
			}
			return;
		}
		if (!(row->kind == "npc" || row->kind == "projectile" || row->kind == "fx")) {
			return;
		}
		if (kind == Variant("damage") && row->hp.get_type() != Variant::NIL) {
			Variant val = event.get("value", Variant());
			int64_t value = py::truthy(val) ? py::to_int(val) : 0;
			if (value <= 0) {
				return;
			}
			counts.add("native_damage");
			Variant hp = row->hp.get_type() == Variant::INT ? Variant((int64_t)row->hp - value) : Variant(num(row->hp) - (double)value);
			row->hp = hp;
			if (num(hp) <= 0) {
				npc_died(victim, *row, room_time);
			} else {
				own_batch.modify(victim, "HITPOINTS", (int64_t)std::ceil(num(hp)));
			}
		} else if (kind == Variant("destroy")) {
			Variant r = event.get("reason", Variant());
			int64_t reason = py::truthy(r) ? py::to_int(r) : 1;
			counts.add("native_destroy");
			if (row->ai.species == "pod" && reason == 6) {
				pod_fire(*row, room_time);
			} else if (row->ai.species == "chrysalis" && reason == 6) {
				transform(*row, "jungle.spitter", "spitter", 600, room_time);
			} else {
				retire(victim, reason, room_time, true);
			}
		}
	}

	void victory(double at) {
		phase = "defeated";
		std::set<int64_t> parts;
		Array segments = scene["segments"];
		for (int64_t i = 0; i < segments.size(); i++) {
			parts.insert(py::to_int(segments[i]));
		}
		parts.insert(py::to_int(scene["head"]));
		parts.insert(mouth_id);
		for (int64_t oid : std::vector<int64_t>(actors.order)) {
			Row *row = actors.find(oid);
			if (row != nullptr && (parts.count(oid) || row->kind == "npc" || row->kind == "projectile" || row->kind == "fx")) {
				retire(oid, (int64_t)1, at);
			}
		}
		Array doors = scene["doors"];
		for (int64_t i = 0; i < doors.size(); i++) {
			int64_t oid = py::to_int(doors[i]);
			own_batch.modify(oid, "VID", Variant(), Variant(), "jungle.door", String(), Variant(), offset(at));
			own_batch.modify(oid, "INTERACT", (int64_t)1, Variant(), Variant(), String(), Variant(), offset(at));
			Row *row = actors.find(oid);
			if (row != nullptr) {
				row->vid = "jungle.door";
			}
		}
		const int64_t pool[] = { 126, 94, 250, 164, 176, 170, 247 };
		Array itemprops;
		for (int64_t i : rng().sample_indices(7, 3)) {
			Dictionary t;
			t["type_"] = pool[i];
			itemprops.push_back(t);
		}
		Dictionary last;
		last["type_"] = (int64_t)18;
		itemprops.push_back(last);
		Dictionary props;
		props["xmp_"] = py::round(mouth_position[0]);
		props["ymp_"] = py::round(mouth_position[1]);
		Dictionary loot;
		loot["props_"] = props;
		loot["itemprops_"] = itemprops;
		own_batch.extra["createloot_"] = loot;
	}

	void advance_world(double start, double end) {
		if (end - start <= 1e-10) {
			return;
		}
		room_time = end;
		if (phase != "defeated") {
			step_worm(end - start, end);
			step_npcs(start, end);
			step_projectiles(start, end);
			step_pincers(start, end);
		}
		step_pushers(end);
	}

	void step(double dt) override {
		const PlayerState *state = live_bridge->player();
		if (state != nullptr) {
			player = state;
		}
		frame_start = room_time;
		if (!controller && state != nullptr && state->alive) {
			controller = std::make_unique<MidController>(entities, seed);
			phase = "idle";
			Array events = controller->begin();
			for (int64_t i = 0; i < events.size(); i++) {
				action(events[i]);
			}
		}
		Array fb = live_bridge->poll_events();
		for (int64_t i = 0; i < fb.size(); i++) {
			if (fb[i].get_type() == Variant::DICTIONARY) {
				feedback(fb[i]);
			}
		}
		if (controller) {
			double end = room_time + dt;
			while (room_time < end - 1e-9) {
				double start = room_time;
				double target = std::min(end, start + 1 / 60.);
				Array actions = controller->step(target - start);
				for (int64_t i = 0; i < actions.size(); i++) {
					Dictionary e = actions[i];
					advance_world(room_time, num(e["at"]));
					action(e);
				}
				advance_world(room_time, target);
			}
		}
		wire_ms += dt * 1000;
		int64_t target_ms = py::round(wire_ms);
		own_batch.dt = target_ms - sent_ms;
		sent_ms = target_ms;
		std::string err;
		server->send_delta(own_batch.encode(&err));
		frames += 1;
		own_batch.clear();
		supplies->flush();
	}

	Dictionary status() override {
		Dictionary out;
		out["map"] = "jungle_mid";
		out["phase"] = py::str(phase);
		out["time"] = round_to(room_time, 3);
		out["controller"] = controller ? Variant(controller->status()) : Variant();
		out["actors"] = (int64_t)actors.size();
		out["counts"] = counts.dict();
		out["frames"] = frames;
		out["mouth_id"] = mouth_id;
		out["seed"] = seed;
		int64_t orbiters = 0;
		for (int64_t oid : actors.order) {
			orbiters += actors.find(oid)->ai.species == "orbiter" ? 1 : 0;
		}
		out["alive_orbiters"] = orbiters;
		return out;
	}

	bool done() const override { return phase == "defeated"; }

	// run_generation.runtime_terrain_ids: the session's pack.scene
	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override { terrain_visit(scene, terrain, out); }
};

} // namespace

std::unique_ptr<Runtime> mid_session(Transport *server, Bridge *bridge, est::EstPack *pack, const Dictionary &recipe, int64_t seed, std::string *error) {
	auto session = std::make_unique<MidSession>(server, bridge, pack, seed, error);
	// est_run/encounters.create: ids past the room's own
	session->next_id = std::max(session->next_id, gen::max_key(recipe["objects"]) + 1000);
	return session;
}

} // namespace jungle
} // namespace fullrun
