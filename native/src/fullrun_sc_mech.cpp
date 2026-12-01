// The Star Cathedral's room mechanisms in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/sc_run/mechanics.py ScMechanics (over efb_run/abilities.py
// Ownership) and engine.py ScEngine, with efb_run/physics.py TriangleTerrain
// (over etl_motion.Terrain) for the vermin. Same draws, same order, same wire.

#include "fullrun_sc_rooms.h"
#include "fullrun_trap_triggers.h"

#include <queue>

namespace fullrun {
namespace sc {
namespace rooms {

namespace {

const std::set<std::string> WORKERS = { "sc.libworker", "sc.libworkerb", "sc.libworkerr" };
const std::set<std::string> BOOKS = { "sc.book", "sc.evilbook" };
const std::set<std::string> JUMP_HAZARDS = { "sc.peg32", "sc.evilpeg32", "sc.wheel128", "sc.wheel256" };
const std::set<std::string> MECHANISMS = { "sc.enginecore", "sc.denginecore", "sc.engineball", "sc.enginefireseed", "sc.enginefire",
	"sc.enginefireub", "sc.enginespawner", "sc.dropwall", "sc.tshooter", "sc.tshot", "sc.hive", "sc.vermin", "sc.switch", "sc.switchdone",
	"sc.core", "sc.dcore", "sc.libworker", "sc.libworkerb", "sc.libworkerr", "sc.book", "sc.evilbook", "sc.peg32", "sc.evilpeg32",
	"sc.wheel128", "sc.wheel256" };
bool in(const std::set<std::string> &s, const String &v) { return s.count(py::utf8(v)) > 0; }

Array pair_of(double a, double b) { return arr({ a, b }); }

// mechanics.DEFAULTS
Dictionary defaults() {
	Dictionary d;
	d["engine_hp"] = (int64_t)60000;
	d["gen_hp"] = (int64_t)5000;
	d["wall_hp"] = (int64_t)5000;
	d["wall_yaccel"] = (int64_t)40;
	d["wall_maxyvel"] = (int64_t)50000;
	d["engine_seed_count"] = (int64_t)3;
	d["engine_seed_wire_speed"] = (int64_t)26000;
	d["engine_spawner_birth_s"] = .416;
	d["engine_spawner_hp"] = (int64_t)300;
	d["engine_spawner_orbit_ms"] = (int64_t)32000;
	d["engine_fire_lifetime_s"] = 4.5;
	d["engine_ring_count"] = (int64_t)10;
	d["engine_ring_wire_speed"] = (int64_t)20000;
	d["engine_wave_period_px"] = (int64_t)400;
	d["engine_ring_amplitude"] = (int64_t)20480;
	d["tshooter_windup_s"] = .416;
	d["wall_min_settled_s"] = 7.05;
	d["wall_trigger_x_px"] = (int64_t)500;
	d["wall_trigger_y_px"] = (int64_t)640;
	d["wall_fallback_drop_px"] = (int64_t)512;
	d["engine_attack_modes"] = arr({ "summon", "spiral", "wave", "chains", "straight" });
	d["engine_round_pause_s"] = pair_of(5.10, 5.14);
	d["engine_burst_interval_s"] = pair_of(1.02, 1.05);
	d["engine_ring_bursts"] = (int64_t)3;
	d["engine_straight_bursts"] = (int64_t)5;
	d["engine_straight_interval_s"] = pair_of(.77, .79);
	d["engine_chain_phase_hp_fraction"] = .5;
	d["engine_seed_flight_s"] = pair_of(2.35, 3.95);
	d["engine_seed_radius_px"] = arr({ (int64_t)900, (int64_t)1400 });
	d["engine_spawner_fire_s"] = pair_of(1.0, 1.05);
	d["tshooter_initial_s"] = 0.;
	d["tshooter_respawn_s"] = pair_of(5., 6.);
	d["tshot_speed_px_s"] = 79000. / 256;
	d["tshot_accel_px_s2"] = (int64_t)300;
	d["tshot_turn_pause_s"] = pair_of(.95, 1.);
	d["tshot_decide_s"] = pair_of(1., 2.5);
	d["worker_speed_px_s"] = (int64_t)124;
	d["worker_wait_s"] = pair_of(.25, 1.);
	d["worker_carry_radius_px"] = (int64_t)900;
	d["worker_place_random_nearest"] = (int64_t)6;
	d["worker_place_search_cells"] = (int64_t)24;
	d["mledge_speed_px_s"] = (int64_t)150;
	d["jump_turn_deg_s"] = (int64_t)90;
	d["switch_float_px"] = (int64_t)12;
	d["switch_float_period_s"] = 2.5;
	d["switch_interact_radius_px"] = (int64_t)160;
	d["hive_active_radius_px"] = (int64_t)1200;
	d["hive_max_children"] = (int64_t)4;
	d["hive_spawn_s"] = pair_of(4., 7.);
	d["hive_first_s"] = pair_of(.5, 2.);
	d["vermin_speed_px_s"] = 20000. * 1000 / 256 / 256;
	d["vermin_patrol_speed_px_s"] = 20000. * 1000 / 256 / 256;
	d["vermin_jump_px_s"] = (int64_t)375;
	d["vermin_gravity_px_s2"] = 340000. / 256;
	d["vermin_jump_cooldown_s"] = pair_of(1.3, 2.5);
	d["vermin_jump_clearance_px"] = (int64_t)8;
	d["vermin_aggro_px"] = (int64_t)900;
	d["vermin_release_px"] = (int64_t)1400;
	d["vermin_chase_s"] = pair_of(2.5, 5.);
	d["vermin_reaggro_s"] = pair_of(3., 7.);
	d["vermin_hop_s"] = pair_of(2.5, 6.);
	d["vermin_climb_px"] = (int64_t)48;
	d["vermin_climb_jump_px_s"] = (int64_t)750;
	d["vermin_lunge_speed_px_s"] = 40000. * 1000 / 256 / 256;
	d["vermin_lunge_s"] = .66;
	d["vermin_lunge_x_px"] = (int64_t)320;
	d["vermin_lunge_y_px"] = (int64_t)256;
	d["vermin_lunge_cooldown_s"] = pair_of(1.3, 2.5);
	return d;
}

// ------------------------------------------------- etl_motion.Terrain + TriangleTerrain

struct TriTerrain {
	struct Surface {
		int64_t oid;
		double x, y, w, h;
		int64_t kind;
	};
	struct Tri {
		int64_t oid;
		double x, y, w, h;
		int64_t shape, kind;
	};
	std::vector<Surface> surfaces;
	std::vector<Tri> triangles;

	Variant support(double x, double y, double w, double h) const {
		for (auto &s : surfaces) {
			if (std::fabs(y + h - s.y) < 2 && x < s.x + s.w && x + w > s.x) {
				return s.oid;
			}
		}
		for (auto &t : triangles) {
			auto top = efb::surface(t.x, t.y, t.w, t.h, t.shape, x, w);
			if (top && std::fabs(y + h - *top) <= 1) {
				return t.oid;
			}
		}
		return Variant();
	}
	// etl_motion.Terrain.step (its support() is the rectangle one)
	Variant rect_support(double x, double y, double w, double h) const {
		for (auto &s : surfaces) {
			if (std::fabs(y + h - s.y) < 2 && x < s.x + s.w && x + w > s.x) {
				return s.oid;
			}
		}
		return Variant();
	}
	void rect_step(Dictionary &body, double dt, double vx, double gravity, double terminal, bool triangle_support) const {
		double x = num(body["x"]), y = num(body["y"]), w = num(body["w"]), h = num(body["h"]);
		double oldvy = pnum(body, "vy", 0.);
		auto sup = [&](double sx) { return triangle_support ? support(sx, y, w, h) : rect_support(sx, y, w, h); };
		if (py::truthy(pget(body, "grounded")) && is_nil(sup(x))) {
			body["grounded"] = false;
		}
		bool grounded = py::truthy(pget(body, "grounded", false));
		double tx = x + vx * dt;
		bool blocked = false;
		for (auto &s : surfaces) {
			if (s.kind != 1 || y >= s.y + s.h || y + h <= s.y) {
				continue;
			}
			if (vx > 0 && x + w <= s.x && tx + w > s.x) {
				tx = s.x - w;
				blocked = true;
			} else if (vx < 0 && x >= s.x + s.w && tx < s.x + s.w) {
				tx = s.x + s.w;
				blocked = true;
			}
		}
		if (grounded && !is_nil(sup(tx))) {
			body["x"] = tx;
			body["vy"] = 0.;
			body["grounded"] = true;
			body["blocked"] = blocked;
			return;
		}
		double accelerated = std::min(dt, std::max(0., (terminal - oldvy) / gravity));
		double ty = y + oldvy * accelerated + .5 * gravity * (accelerated * accelerated) + terminal * (dt - accelerated);
		double vy = std::min(terminal, oldvy + gravity * dt);
		bool has_floor = false, has_ceil = false;
		int64_t floor_oid = 0;
		double floor_y = 0, ceil = 0;
		for (auto &s : surfaces) {
			if (ty + h >= s.y && y + h <= s.y + 1 && ty > y) {
				double f = std::max(0., std::min(1., (s.y - y - h) / (ty - y)));
				double cx = x + (tx - x) * f;
				if (cx < s.x + s.w && cx + w > s.x && (!has_floor || s.y < floor_y)) {
					has_floor = true;
					floor_oid = s.oid;
					floor_y = s.y;
				}
			}
			if (s.kind == 1 && ty < s.y + s.h && s.y + s.h <= y && ty < y) {
				double f = std::max(0., std::min(1., (s.y + s.h - y) / (ty - y)));
				double cx = x + (tx - x) * f;
				if (cx < s.x + s.w && cx + w > s.x && (!has_ceil || s.y + s.h > ceil)) {
					has_ceil = true;
					ceil = s.y + s.h;
				}
			}
		}
		if (has_floor) {
			ty = floor_y - h;
			vy = 0.;
		} else if (has_ceil) {
			ty = ceil;
			vy = 0.;
		}
		body["x"] = tx;
		body["y"] = ty;
		body["vy"] = vy;
		body["grounded"] = has_floor;
		body["support"] = has_floor ? Variant(floor_oid) : Variant();
		body["blocked"] = blocked;
	}
	// physics.resolve_triangles
	void resolve(Dictionary &body, const Dictionary &previous) const {
		const double tolerance = 1.;
		double x = num(previous["x"]), y = num(previous["y"]), w = num(body["w"]), h = num(body["h"]);
		double nx = num(body["x"]), ny = num(body["y"]);
		bool descending = pnum(previous, "vy", 0) >= 0 && pnum(body, "vy", 0) >= 0;
		std::optional<std::pair<double, int64_t>> floor;
		std::vector<double> ceilings;
		for (auto &t : triangles) {
			auto top = efb::surface(t.x, t.y, t.w, t.h, t.shape, nx, w);
			if (!top) {
				continue;
			}
			auto oldtop = efb::surface(t.x, t.y, t.w, t.h, t.shape, x, w);
			bool contact = oldtop && std::fabs(y + h - *oldtop) <= tolerance;
			bool crossing = y + h <= (oldtop ? *oldtop : *top) + tolerance && ny + h >= *top - tolerance;
			if (descending && (contact || crossing)) {
				std::pair<double, int64_t> c{ *top, t.oid };
				if (!floor || c < *floor) {
					floor = c;
				}
			}
			if (t.kind == 1 && pnum(previous, "vy", 0) < 0) {
				auto bottom = efb::surface(t.x, t.y, t.w, t.h, t.shape, nx, w, false);
				auto oldbottom = efb::surface(t.x, t.y, t.w, t.h, t.shape, x, w, false);
				if (y >= (oldbottom ? *oldbottom : *bottom) - tolerance && ny <= *bottom) {
					ceilings.push_back(*bottom);
				}
			}
		}
		if (floor) {
			if (!py::truthy(pget(body, "grounded")) || floor->first <= ny + h + tolerance) {
				ny = floor->first - h;
				body["vy"] = 0.;
				body["grounded"] = true;
				body["support"] = floor->second;
			}
		} else if (!ceilings.empty()) {
			double m = ceilings[0];
			for (double c : ceilings) {
				if (c > m) {
					m = c;
				}
			}
			ny = m;
			body["vy"] = 0.;
			body["grounded"] = false;
			body["support"] = Variant();
		}
		std::optional<std::pair<double, int64_t>> hit;
		for (auto &t : triangles) {
			if (t.kind != 1) {
				continue;
			}
			auto at = efb::swept_shape(t.x, t.y, t.w, t.h, t.shape, x, y, nx, ny, w, h, true, tolerance);
			if (at) {
				std::pair<double, int64_t> c{ *at, t.oid };
				if (!hit || c < *hit) {
					hit = c;
				}
			}
		}
		if (hit) {
			double f = std::max(0., hit->first - 1e-10);
			double tx = x + (nx - x) * f, ty = y + (ny - y) * f;
			if (std::fabs(ty - ny) > tolerance) {
				body["grounded"] = false;
				body["support"] = Variant();
			}
			body["blocked"] = py::truthy(pget(body, "blocked")) || std::fabs(tx - nx) > tolerance;
			nx = tx;
			ny = ty;
		}
		body["x"] = nx;
		body["y"] = ny;
	}
	void step(Dictionary &body, double dt, double vx, double gravity, double terminal = 160000.) const {
		if (triangles.empty()) {
			rect_step(body, dt, vx, gravity, terminal, false);
			return;
		}
		Dictionary previous = body.duplicate(false);
		rect_step(body, dt, vx, gravity, terminal, true);
		resolve(body, previous);
	}
};

} // namespace

// --------------------------------------------------------------------- mechanics

class ScMechanics : public Controller {
public:
	ActorSession *host;
	std::set<int64_t> owned, retired;
	std::set<std::tuple<std::string, int64_t, std::string>> seen;
	Dictionary states;
	OrderedMap<int64_t, Track> tracks;
	Array pending;
	double now;
	Dictionary config;
	Variant physics_clock;
	Dictionary deltas; // platform_deltas
	int64_t guardian = 0;
	bool guardian_row = false;
	bool guardian_killed = false;
	Array guardian_pos;
	Array worker_sites;
	Variant mledge_bounds;
	Variant mledge_stream;
	bool mledge_stream_started = false;
	bool mledge_resuming = false;
	Dictionary mledge_hold; // oid -> [direction, movement]
	// the players' paths since the last step: a warp through a wall's trap
	// box drops it (fullrun_trap_triggers.h PlayerSweep)
	PlayerSweep player_paths;
	// left_room: the recipe's metadata.bounds, read once
	bool room_bounds_read = false;
	std::optional<std::array<double, 4>> room_bounds;

	explicit ScMechanics(ActorSession *p_host) : host(p_host), now(p_host->room_time) {
		config = defaults();
		Dictionary meta = host->recipe.get("metadata", Dictionary());
		Dictionary extra = pget(meta, "mechanics", Dictionary());
		Array ek = extra.keys();
		for (int64_t i = 0; i < ek.size(); i++) {
			config[ek[i]] = extra[ek[i]];
		}
		for (const char *key : { "engine_hp", "gen_hp", "wall_hp", "engine_spawner_hp" }) {
			config[key] = elite_health(host, py::to_int(config[key]));
		}
		if (elite_run(host)) {
			// esc_run: the engine's rings, the turrets' shots, the library
			// workers and the vermin 1.2x as fast (ELITE_SPEED); the engine's
			// seeds keep their flight (they plant on a timer), walls and
			// moving ledges their pace
			for (const char *key : { "engine_ring_wire_speed", "tshot_speed_px_s", "tshot_accel_px_s2", "worker_speed_px_s", "vermin_speed_px_s",
						 "vermin_patrol_speed_px_s", "vermin_lunge_speed_px_s" }) {
				Variant v = config[key];
				config[key] = v.get_type() == Variant::INT ? Variant((int64_t)py::round(num(v) * ELITE_SPEED)) : Variant(num(v) * ELITE_SPEED);
			}
		}
		Variant g = pget(meta, "chest_guardian");
		guardian = py::truthy(g) ? py::to_int(g) : 0;
		mledge_bounds = pget(meta, "sc_mledge_bounds");
		mledge_stream = py::deepcopy(pget(meta, "sc_mledge_stream"));
	}

	Dictionary st(int64_t oid) { return states[oid]; }
	PyRandom &rng() { return host->rng; }
	double range(const char *key) {
		Variant value = config[key];
		if (value.get_type() == Variant::ARRAY) {
			Array a = value;
			return rng().uniform(num(a[0]), num(a[1]));
		}
		return num(value);
	}
	double cfg(const char *key) { return num(config[key]); }

	void own(int64_t oid) {
		owned.insert(oid);
		host->actor(oid)->tags["_sc_mechanic"] = true;
	}

	// ----------------------------------------------------------- prepare

	void prepare() override {
		Dictionary natives;
		for (int64_t oid : host->actors.order) {
			Actor &row = *host->actors.find(oid);
			if (row.vid.begins_with("sc.mledge")) {
				natives[oid] = py::deepcopy(py::truthy(row.props.get("move", Variant())) ? row.props["move"] : Variant(Dictionary()));
			}
		}
		for (int64_t oid : std::vector<int64_t>(host->actors.order)) {
			add_actor(oid);
		}
		Array keys = states.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary s = states[keys[i]];
			if (s["vid"] == Variant("sc.tshooter")) {
				tshooter_child(keys[i], s);
			}
		}
		guardian_row = host->actor(guardian) != nullptr;
		worker_sites = Array();
		std::vector<int64_t> ledges;
		for (int64_t oid : host->actors.order) {
			Actor &row = *host->actors.find(oid);
			if (in(WORKERS, row.vid)) {
				worker_sites.push_back(pos_of(row));
			}
			if (row.vid.begins_with("sc.mledge")) {
				ledges.push_back(oid);
			}
		}
		if (!ledges.empty() && !py::truthy(mledge_bounds)) {
			double left = 0, right = 0;
			for (size_t i = 0; i < ledges.size(); i++) {
				Actor &row = *host->actor(ledges[i]);
				double l = row.pos[0], r = row.pos[0] + row.w();
				left = i == 0 ? l : std::min(left, l);
				right = i == 0 ? r : std::max(right, r);
			}
			mledge_bounds = dict({ { "left", left - 256 * 256 }, { "right", right + 256 * 256 } });
		}
		mledge_hold = Dictionary();
		if (py::truthy(mledge_stream)) {
			for (int64_t oid : ledges) {
				retire(oid, "INTERNAL");
				tracks.pop(oid);
				states.erase(oid);
			}
		} else if (py::truthy(mledge_bounds)) {
			std::vector<int64_t> stock;
			for (int64_t oid : host->actors.order) {
				if (host->actors.find(oid)->vid.begins_with("sc.mledge")) {
					stock.push_back(oid);
				}
			}
			std::stable_sort(stock.begin(), stock.end(), [&](int64_t a, int64_t b) { return host->actor(a)->pos[0] < host->actor(b)->pos[0]; });
			Dictionary bounds = mledge_bounds;
			for (int64_t oid : stock) {
				Actor *row = host->actor(oid);
				double width = row->w();
				Variant facing = row->props.get("facing", Variant());
				int64_t direction = py::eq(facing, (int64_t)180) ? -1 : 1;
				Dictionary movement = natives.has(oid) && py::truthy(natives[oid]) ? (Dictionary)natives[oid]
																					 : (Dictionary)py::deepcopy(py::truthy(row->props.get("move", Variant())) ? row->props["move"] : Variant(Dictionary()));
				Variant velocity = pget(pget(movement, "vel", Dictionary()).operator Dictionary(), "xvel");
				if (py::truthy(velocity)) {
					direction = num(velocity) < 0 ? -1 : 1;
				}
				double x = direction > 0 ? num(bounds["left"]) - width : num(bounds["right"]);
				place(host, oid, x, row->pos[1]);
				tracks.pop(oid);
				row->props.erase("move");
				mledge_hold[oid] = arr({ direction, movement });
				st(oid)["native_move"] = movement;
			}
		}
		keys = states.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary s = states[keys[i]];
			if (s["vid"] != Variant("sc.vermin")) {
				continue;
			}
			int64_t oid = keys[i];
			Actor *row = host->actor(oid);
			if (row == nullptr) {
				continue;
			}
			auto point = vermin_opening({ row->pos[0], row->pos[1] }, { row->w(), row->h() }, { oid });
			if (point && ((*point)[0] != row->pos[0] || (*point)[1] != row->pos[1])) {
				place(host, oid, (*point)[0], (*point)[1]);
				Dictionary body = s["body"];
				body["x"] = pos_value(*row, 0);
				body["y"] = pos_value(*row, 1);
				body["vy"] = 0.;
				body["grounded"] = false;
				body["support"] = Variant();
			}
		}
		keys = states.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary s = states[keys[i]];
			if (!in(BOOKS, s["vid"])) {
				continue;
			}
			Dictionary movement = pget(host->actor(keys[i])->props, "move", Dictionary());
			Variant carrier = pget(pget(movement, "relativeto", Dictionary()).operator Dictionary(), "objid");
			if (!is_nil(carrier) && states.has(carrier) && in(WORKERS, ((Dictionary)states[carrier])["vid"])) {
				s["carrier"] = carrier;
				((Dictionary)states[carrier])["book"] = keys[i];
			}
		}
		sync_carried_books();
		bind_jump_turns();
		sync_relative_hazards(py::round(now * 1000));
		if (py::truthy(host->instance->flags.get("mid_cleared", Variant()))) {
			stop_jump();
		}
	}

	bool add_actor(int64_t oid) override {
		Actor *row = host->actor(oid);
		if (row == nullptr || row->dead || row->tagged("_sc_enemy")) {
			return false;
		}
		if (owned.count(oid)) {
			return true;
		}
		String vid = row->vid;
		Variant movement = row->props.get("move", Variant());
		Dictionary m = movement.get_type() == Variant::DICTIONARY ? (Dictionary)movement : Dictionary();
		bool moving_terrain = py::truthy(movement) && !py::truthy(pget(m, "relativeto")) && is_terrain(*row);
		if (!in(MECHANISMS, vid) && !vid.begins_with("sc.mledge") && !moving_terrain) {
			return false;
		}
		own(oid);
		Dictionary s = dict({ { "vid", vid }, { "origin", pos_of(*row) }, { "next", now }, { "phase", "idle" } });
		states[oid] = s;
		if (py::truthy(movement) && !py::truthy(pget(m, "relativeto"))) {
			tracks.set(oid, Track{ { row->pos[0], row->pos[1] }, py::deepcopy(m), py::round(now * 1000) });
		}
		if (vid == "sc.enginecore" || vid == "sc.core") {
			Variant hp = config[vid == "sc.enginecore" ? "engine_hp" : "gen_hp"];
			row->hp = hp;
			eprop(host, oid, "hitpoints", hp);
			if (vid == "sc.enginecore") {
				s["engine"] = dict({ { "phase", "idle" }, { "next", now }, { "requested", false }, { "summons", (int64_t)0 } });
				eprop(host, oid, "terraintype", (int64_t)1);
			}
		} else if (vid == "sc.dropwall") {
			bool active = !is_nil(row->hp);
			s["phase"] = active ? "settled" : "waiting";
			s["damage"] = (int64_t)0;
			s["settled"] = active ? Variant(now) : Variant();
			if (active) {
				s["open_at"] = py::eq(row->props.get("removetype", Variant()), (int64_t)1) ? now : now + cfg("wall_min_settled_s");
			}
		} else if (vid == "sc.enginespawner") {
			bool active = !is_nil(row->hp);
			s["phase"] = active ? "active" : "birth";
			s["ready"] = active ? now : now + cfg("engine_spawner_birth_s");
			s["next"] = now + range("engine_spawner_fire_s");
		} else if (vid == "sc.enginefireseed") {
			s["plant_at"] = now + range("engine_seed_flight_s");
		} else if (vid == "sc.tshooter") {
			s["next"] = now + range("tshooter_initial_s");
			s["child"] = Variant();
		} else if (vid == "sc.tshot") {
			s["speed"] = 0.;
			s["heading"] = py::mod(py::to_int(row->props.get("facing", (int64_t)90)), (int64_t)360);
			s["next"] = now + range("tshot_decide_s");
			row->hp = !is_nil(row->hp) ? row->hp : Variant((int64_t)1000);
			eprop(host, oid, "hitpoints", row->hp);
			eprop(host, oid, "terraintype", (int64_t)1);
			eprop(host, oid, "blocktype", (int64_t)2);
		} else if (in(WORKERS, vid)) {
			s["book"] = Variant();
			s["destination"] = Variant();
			s["next"] = now + range("worker_wait_s");
			tracks.pop(oid);
			Dictionary leg = pget(m, "to", Dictionary());
			if (py::truthy(leg)) {
				Array destination = arr({ pget(leg, "xmp", pos_value(*row, 0)), pget(leg, "ymp", pos_value(*row, 1)) });
				double remaining = (double)std::max((int64_t)1, py::to_int(pget(leg, "dt", (int64_t)1)) - py::to_int(pget(leg, "pos", (int64_t)0))) / 1000.;
				s["destination"] = destination;
				s["leg_speed"] = dist(row->pos[0], row->pos[1], num(destination[0]), num(destination[1])) / remaining;
			}
		} else if (in(BOOKS, vid)) {
			s["carrier"] = Variant();
			eprop(host, oid, "terraintype", (int64_t)2);
		} else if (vid == "sc.hive") {
			s["next"] = now + range("hive_first_s");
			s["children"] = Array();
		} else if (vid == "sc.vermin") {
			Box b = rect(*row);
			tracks.pop(oid);
			stop(host, oid);
			s["body"] = dict({ { "x", pos_value(*row, 0) }, { "y", pos_value(*row, 1) }, { "w", row->props.get("wmp", (int64_t)0) },
					{ "h", row->props.get("hmp", (int64_t)0) }, { "vy", 0. }, { "grounded", false } });
			(void)b;
			s["next_jump"] = now + range("vermin_jump_cooldown_s");
			s["next_attack"] = now;
			s["aggro"] = false;
			s["direction"] = py::eq(row->props.get("facing", Variant()), (int64_t)180) ? (int64_t)-1 : (int64_t)1;
			s["next_hop"] = now + range("vermin_hop_s");
		} else if (vid.begins_with("sc.mledge") && !py::truthy(movement)) {
			s["direction"] = py::eq(row->props.get("facing", Variant()), (int64_t)180) ? (int64_t)-1 : (int64_t)1;
		}
		return true;
	}

	int64_t spawn(const String &vid, double x, double y, int64_t owner = 0, const Dictionary &changes = Dictionary()) {
		int64_t oid = host->create(vid, x, y, owner, changes);
		add_actor(oid);
		return oid;
	}

	void movement_of(int64_t oid, const Dictionary &movement) {
		set_motion(host, oid, movement);
		if (py::truthy(pget(movement, "relativeto"))) {
			tracks.pop(oid);
			return;
		}
		Actor *row = host->actor(oid);
		tracks.set(oid, Track{ { row->pos[0], row->pos[1] }, py::deepcopy(movement), py::round(now * 1000) });
	}

	void bind_jump_turns() {
		std::map<int64_t, std::vector<double>> rates; // parent -> distinct rates, first seen order
		for (int64_t oid : host->actors.order) {
			Actor &row = *host->actors.find(oid);
			Dictionary movement = py::truthy(row.props.get("move", Variant())) ? (Dictionary)row.props["move"] : Dictionary();
			Variant parent = pget(pget(movement, "relativeto", Dictionary()).operator Dictionary(), "objid");
			Dictionary ellipse = py::truthy(pget(movement, "elliptical")) ? (Dictionary)movement["elliptical"] : Dictionary();
			double a = pnum(ellipse, "radiusamp", 0);
			double b = ellipse.has("radiusbmp") ? num(ellipse["radiusbmp"]) : a;
			if (!is_nil(parent) && states.has(parent) && pnum(ellipse, "period", 0) > 0 && a * b != 0) {
				double rate = std::copysign(360000. / num(ellipse["period"]), a * b);
				auto &v = rates[py::to_int(parent)];
				if (std::find(v.begin(), v.end(), rate) == v.end()) {
					v.push_back(rate);
				}
			}
		}
		Array keys = states.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary s = states[keys[i]];
			if (s["vid"] != Variant("sc.wheel128") && s["vid"] != Variant("sc.wheel256")) {
				continue;
			}
			auto f = rates.find(py::to_int(keys[i]));
			if (f != rates.end() && f->second.size() == 1) {
				s["turn_rate"] = f->second[0];
				s["turn_at"] = 0.;
				s["turn_facing"] = 0.;
			} else {
				s["turn_rate"] = config["jump_turn_deg_s"];
				s["turn_at"] = now;
				s["turn_facing"] = host->actor(keys[i])->props.get("facing", (int64_t)0);
			}
		}
	}

	// ----------------------------------------------------------- physics

	void note_delta(int64_t oid, const Array &old, const Array &now_pos, Actor &row) {
		deltas[oid] = arr({ old, now_pos, arr({ row.props.get("wmp", (int64_t)0), row.props.get("hmp", (int64_t)0) }) });
	}

	void pre_physics(double dt) {
		if (!mledge_hold.is_empty() && !players(host).empty()) {
			release_ledges();
		}
		int64_t clock = py::round(host->room_time * 1000);
		if (!is_nil(physics_clock) && py::to_int(physics_clock) == clock) {
			return;
		}
		physics_clock = clock;
		now = host->room_time;
		stream_ledges();
		deltas = Dictionary();
		for (int64_t oid : std::vector<int64_t>(tracks.order)) {
			Actor *row = host->actor(oid);
			if (row == nullptr) {
				tracks.pop(oid);
				continue;
			}
			int64_t evaluated = clock;
			if (row->vid == "sc.enginefireseed") {
				evaluated = std::min(clock, py::round(num(st(oid)["plant_at"]) * 1000));
			}
			Array old = pos_of(*row);
			auto p = tracks.find(oid)->position(host, evaluated);
			row->pos[0] = p[0];
			row->pos[1] = p[1];
			row->pos_int[0] = row->pos_int[1] = false;
			if ((num(old[0]) != p[0] || num(old[1]) != p[1]) && is_terrain(*row)) {
				geometry_changed(host);
				note_delta(oid, old, pt(p[0], p[1]), *row);
			}
		}
		sync_relative_hazards(clock);
		sync_engine_followers(dt);
		if (!py::truthy(host->instance->flags.get("mid_cleared", Variant()))) {
			Array keys = states.keys();
			for (int64_t i = 0; i < keys.size(); i++) {
				Dictionary s = states[keys[i]];
				if (s.has("turn_rate") && host->actor(keys[i]) != nullptr) {
					double angle = num(s["turn_facing"]) + num(s["turn_rate"]) * ((double)clock / 1000. - num(s["turn_at"]));
					eprop(host, keys[i], "facing", (int64_t)std::trunc(std::fmod(angle, 360.)));
				}
			}
		}
	}

	void sync_relative_hazards(int64_t clock_ms) {
		WorldSnapshot *snapshot = host->instance->snapshot.get();
		if (snapshot == nullptr) {
			return;
		}
		for (int64_t oid : host->actors.order) {
			Actor &row = *host->actors.find(oid);
			// the vid first: every actor comes through here each step and only
			// jump hazards go on (the reads below only read; same result)
			if (!in(JUMP_HAZARDS, row.vid)) {
				continue;
			}
			Dictionary movement = py::truthy(row.props.get("move", Variant())) ? (Dictionary)row.props["move"] : Dictionary();
			ObjKey key{ 1, oid };
			if (!py::truthy(pget(movement, "relativeto")) || !snapshot->objects.has(key)) {
				continue;
			}
			Array old = pos_of(row);
			Vec2d p = snapshot->position_at(key, (double)clock_ms / 1000., nullptr);
			row.pos[0] = p.x;
			row.pos[1] = p.y;
			row.pos_int[0] = row.pos_int[1] = false;
			if ((num(old[0]) != p.x || num(old[1]) != p.y) && is_terrain(row)) {
				geometry_changed(host);
				note_delta(oid, old, pt(p.x, p.y), row);
			}
		}
	}

	std::array<double, 2> core_center(const Variant &owner = Variant()) {
		Actor *row = is_nil(owner) ? nullptr : host->actor(py::to_int(owner));
		if (row == nullptr) {
			for (int64_t oid : host->actors.order) {
				Actor *r = host->actors.find(oid);
				if (r->vid == "sc.enginecore" || r->vid == "sc.denginecore") {
					row = r;
					break;
				}
			}
		}
		if (row != nullptr) {
			return { row->pos[0] + row->w() / 2, row->pos[1] + row->h() / 2 };
		}
		return { 0., 0. };
	}

	void sync_engine_followers(double dt) {
		std::set<int64_t> done;
		std::function<void(int64_t, std::set<int64_t>)> follow = [&](int64_t oid, std::set<int64_t> visiting) {
			Actor *row = host->actor(oid);
			if (row == nullptr || done.count(oid) || visiting.count(oid)) {
				return;
			}
			// only engine fires follow: the vid first, before the reads below
			// (every owned object comes through here each step; same result)
			if (row->vid != "sc.enginefire") {
				return;
			}
			Dictionary movement = py::truthy(row->props.get("move", Variant())) ? (Dictionary)row->props["move"] : Dictionary();
			Variant model = pget(movement, "follow");
			if (row->vid != "sc.enginefire" || !py::truthy(model)) {
				return;
			}
			Variant parent = pget(pget(movement, "relativeto", Dictionary()).operator Dictionary(), "objid");
			if (is_nil(parent) || host->actor(py::to_int(parent)) == nullptr) {
				return;
			}
			visiting.insert(oid);
			follow(py::to_int(parent), visiting);
			Actor *p = host->actor(py::to_int(parent));
			double point[2] = { p->pos[0], p->pos[1] }, old[2] = { row->pos[0], row->pos[1] };
			int64_t dx = ((int64_t)old[0] >> 8) - ((int64_t)point[0] >> 8), dy = ((int64_t)old[1] >> 8) - ((int64_t)point[1] >> 8);
			int64_t maximum = std::max((int64_t)0, py::to_int(pget((Dictionary)model, "maxdist", (int64_t)0)));
			int64_t distance2 = dx * dx + dy * dy;
			if (distance2 > maximum * maximum) {
				int64_t root = (int64_t)std::sqrt((double)distance2);
				while (root * root > distance2) {
					root--;
				}
				while ((root + 1) * (root + 1) <= distance2) {
					root++;
				}
				int64_t scale = py::floordiv(maximum << 10, std::max((int64_t)1, root));
				double nx = point[0] + std::trunc((double)(dx * scale) / 1024) * 256, ny = point[1] + std::trunc((double)(dy * scale) / 1024) * 256;
				row->pos[0] = nx;
				row->pos[1] = ny;
				row->pos_int[0] = row->pos_int[1] = false;
				row->vel[0] = dt ? (nx - old[0]) / dt : 0.;
				row->vel[1] = dt ? (ny - old[1]) / dt : 0.;
			}
			done.insert(oid);
		};
		for (int64_t oid : std::vector<int64_t>(owned.begin(), owned.end())) {
			follow(oid, {});
		}
	}

	// ----------------------------------------------------------- engine

	void plant_seed(int64_t oid, Dictionary s) {
		Actor *row = host->actor(oid);
		if (row == nullptr) {
			return;
		}
		auto c = core_center(pget(s, "core"));
		double x = row->pos[0], y = row->pos[1];
		int64_t child = spawn("sc.enginespawner", x - 24 * 256, y - 24 * 256, py::truthy(pget(s, "core")) ? py::to_int(s["core"]) : 0);
		Dictionary cs = st(child);
		Array cc = pt(c[0] - 32 * 256, c[1] - 32 * 256);
		cs["core_center"] = cc;
		cs["orbit_radius"] = dist(x, y, num(cc[0]), num(cc[1]));
		cs["orbit_angle"] = degrees(std::atan2(y - num(cc[1]), x - num(cc[0])));
		animate(host, child, 1, 396);
		retire(oid, "INTERNAL");
	}

	void spawner(int64_t oid, Dictionary s) {
		Actor *row = host->actor(oid);
		if (s["phase"] == Variant("birth")) {
			if (now < num(s["ready"])) {
				return;
			}
			s["phase"] = "active";
			row->hp = config["engine_spawner_hp"];
			eprop(host, oid, "hitpoints", row->hp);
			eprop(host, oid, "damage", elite_hit(host, 15));
			std::array<double, 2> c;
			if (s.has("core_center")) {
				Array cc = s["core_center"];
				c = { num(cc[0]), num(cc[1]) };
			} else {
				c = core_center();
			}
			double radius = s.has("orbit_radius") ? num(s["orbit_radius"]) : range("engine_seed_radius_px") * 256;
			movement_of(oid, dict({ { "elliptical", dict({ { "xmp", py::round(c[0]) }, { "ymp", py::round(c[1]) }, { "radiusamp", py::round(radius) },
																{ "angle", py::round(pnum(s, "orbit_angle", 0)) }, { "period", config["engine_spawner_orbit_ms"] } }) } }));
			s["next"] = now + .1;
		}
		if (now < num(s["next"])) {
			return;
		}
		animate(host, oid, 3, 528);
		auto c = core_center();
		int64_t child = spawn("sc.enginefire", row->pos[0] + 16 * 256, row->pos[1] + 16 * 256, oid);
		movement_of(child, dict({ { "to", dict({ { "xmp", py::round(c[0] - 16 * 256) }, { "ymp", py::round(c[1] - 16 * 256) },
														{ "dt", py::round(cfg("engine_fire_lifetime_s") * 1000) } }) } }));
		s["next"] = now + range("engine_spawner_fire_s");
	}

	void engine_damage(Dictionary state, double before, double after) {
		Dictionary e = state["engine"];
		if (after <= 0 || before <= after) {
			return;
		}
		if (e["phase"] == Variant("recovery") && now >= num(e["next"])) {
			e["phase"] = "idle";
		}
		if (e["phase"] == Variant("idle")) {
			e["requested"] = true;
		}
	}
	void engine_recover(Dictionary e) {
		e["phase"] = "recovery";
		e["next"] = now + range("engine_round_pause_s");
	}
	void engine_step(int64_t oid, Dictionary state) {
		Dictionary e = state["engine"];
		if (e["phase"] == Variant("recovery") && now >= num(e["next"])) {
			e["phase"] = "idle";
		}
		if (e["phase"] == Variant("idle")) {
			if (!py::truthy(e["requested"])) {
				return;
			}
			e["requested"] = false;
			Array modes = config["engine_attack_modes"];
			String mode = modes[rng().choice_index(modes.size())];
			if (mode == "summon") {
				e["summons"] = py::to_int(e["summons"]) + 1;
				summon(oid);
				engine_recover(e);
				return;
			}
			e["phase"] = "burst";
			e["mode"] = mode;
			e["burst"] = (int64_t)0;
			e["rotation"] = rng().randrange(360);
			e["next"] = now;
		}
		if (e["phase"] != Variant("burst") || now + 1e-9 < num(e["next"])) {
			return;
		}
		String mode = e["mode"];
		if (mode == "chains") {
			chains(oid);
		} else if (mode == "straight") {
			straight(oid, e);
		} else {
			ring(oid, e);
		}
		e["burst"] = py::to_int(e["burst"]) + 1;
		int64_t count = mode == "chains" ? 1 : mode == "straight" ? py::to_int(config["engine_straight_bursts"]) : py::to_int(config["engine_ring_bursts"]);
		if (py::to_int(e["burst"]) >= count) {
			engine_recover(e);
		} else {
			e["next"] = now + range(mode == "straight" ? "engine_straight_interval_s" : "engine_burst_interval_s");
		}
	}
	void engine_resume(Dictionary state) {
		Dictionary e = state["engine"];
		e["phase"] = "idle";
		e["requested"] = false;
		e["next"] = now;
	}
	void summon(int64_t oid) {
		auto c = core_center(oid);
		cue(oid, 2, "sc.enginesummon");
		int64_t n = py::to_int(config["engine_seed_count"]);
		for (int64_t i = 0; i < n; i++) {
			double angle = rng().uniform(0, 2 * PI);
			double speed = cfg("engine_seed_wire_speed");
			Dictionary movement = dict({ { "vel", dict({ { "xvel", py::round(std::cos(angle) * speed) }, { "yvel", py::round(std::sin(angle) * speed) } }) } });
			int64_t child = spawn("sc.enginefireseed", c[0] - 8 * 256, c[1] - 8 * 256, oid);
			host->created_at_end(child);
			movement_of(child, movement);
			st(child)["core"] = oid;
		}
	}
	int64_t shot(int64_t oid, std::array<double, 2> c, const Dictionary &movement, const String &vid = "sc.enginefire",
			const Dictionary &changes = Dictionary()) {
		int64_t child = spawn(vid, c[0] - 16 * 256, c[1] - 16 * 256, oid, changes);
		host->created_at_end(child);
		movement_of(child, movement);
		Track *track = tracks.find(child);
		if (track != nullptr) {
			auto p = track->position(host, py::round(now * 1000));
			Actor *row = host->actor(child);
			row->pos[0] = p[0];
			row->pos[1] = p[1];
			row->pos_int[0] = row->pos_int[1] = false;
		}
		return child;
	}
	void cue(int64_t oid, int64_t animation, const String &sound) {
		int64_t offset = host->in_step ? host->slice_ms : 0;
		host->actor(oid)->props["animprops"] = dict({ { "animid", animation }, { "time", (int64_t)990 } });
		host->batch.animprops(oid, animation, 990, false, offset);
		host->batch.sound(oid, sound, offset);
	}
	void ring(int64_t oid, Dictionary state) {
		auto c = core_center(oid);
		int64_t cx = py::round(c[0]), cy = py::round(c[1]);
		cue(oid, 1, "sc.engineshoot");
		int64_t count = py::to_int(config["engine_ring_count"]);
		if (state["mode"] == Variant("spiral")) {
			int64_t phase = rng().randrange(12000);
			int64_t sign = py::to_int(state["burst"]) % 2 == 0 ? 1 : -1;
			for (int64_t index = 0; index < count; index++) {
				shot(oid, c, dict({ { "elliptical", dict({ { "xmp", cx }, { "ymp", cy }, { "radiusamp", (int64_t)0 }, { "radiusbmp", (int64_t)0 },
														 { "ravel", (int64_t)70 }, { "rbvel", sign * 70 }, { "period", (int64_t)12000 }, { "pos", phase },
														 { "angle", py::round((double)index * 360 / (double)count) } }) } }));
			}
		} else {
			for (int64_t index = 0; index < count; index++) {
				shot(oid, c, dict({ { "sin", dict({ { "xmp", cx }, { "ymp", cy }, { "vel", config["engine_ring_wire_speed"] }, { "period", config["engine_wave_period_px"] },
												 { "amp", config["engine_ring_amplitude"] },
												 { "angle", py::mod(py::to_int(state["rotation"]) + py::round((double)index * 360 / (double)count), (int64_t)360) } }) } }));
			}
		}
	}
	void chains(int64_t oid) {
		auto c = core_center(oid);
		int64_t cx = py::round(c[0]), cy = py::round(c[1]);
		bool low = num(host->actor(oid)->hp) <= cfg("engine_hp") * cfg("engine_chain_phase_hp_fraction");
		int64_t count = low ? 6 : 3, sign = low ? -1 : 1;
		for (int64_t index = 0; index < count; index++) {
			cue(oid, 1, "sc.engineshoot");
			int64_t parent = shot(oid, c, dict({ { "elliptical", dict({ { "xmp", cx }, { "ymp", cy }, { "radiusamp", (int64_t)0 }, { "radiusbmp", (int64_t)0 },
																{ "ravel", (int64_t)70 }, { "rbvel", sign * 70 }, { "period", (int64_t)7000 },
																{ "angle", 360 - py::round((double)index * 360 / (double)count) }, { "pos", (int64_t)0 } }) } }));
			for (int k = 0; k < 9; k++) {
				parent = shot(oid, c, dict({ { "relativeto", dict({ { "objid", parent } }) }, { "follow", dict({ { "maxdist", (int64_t)50 } }) } }));
			}
		}
	}
	void straight(int64_t oid, Dictionary state) {
		auto c = core_center(oid);
		int64_t count = py::to_int(config["engine_ring_count"]);
		double offset = py::to_int(state["burst"]) % 2 ? 180. / (double)count : 0;
		cue(oid, 1, "sc.engineshoot");
		for (int64_t index = 0; index < count; index++) {
			int64_t angle = py::mod(py::round(num(state["rotation"]) + offset + (double)index * 360 / (double)count), (int64_t)360);
			double r = radians((double)angle);
			double speed = cfg("engine_ring_wire_speed");
			Dictionary movement = dict({ { "vel", dict({ { "xvel", (int64_t)(std::cos(r) * speed) }, { "yvel", (int64_t)(std::sin(r) * speed) } }) } });
			shot(oid, c, movement, "sc.enginefireub", dict({ { "facing", angle } }));
		}
	}

	// ----------------------------------------------------------- drop walls

	// A waiting wall's trap box: an undrawn TRIGGER 1 object over the range
	// that drops it, spent (TRIGGER 0) when it does, as retail's trap boxes
	// (fullrun_trap_triggers.h). USER-STATED (2026-11-21): "SC/ESC does have
	// trap/trigger boxes. Think of the walls that come down." The user chose
	// the walls' current range for it: x the wall's centre +- wall_trigger_x_px,
	// y from 16 px above its bottom to wall_trigger_y_px below (client px).
	// INFERRED: no retail SC room was recorded, so retail's own box size and
	// place are not known. A re-entered room's box (same place) is reused.
	int64_t wall_box(int64_t oid, Dictionary s) {
		Variant known = pget(s, "box");
		if (!is_nil(known) && host->actor(py::to_int(known)) != nullptr) {
			return py::to_int(known);
		}
		Box b = rect(*host->actor(oid));
		double reach = cfg("wall_trigger_x_px") * 256, top = b.y + b.h - 16 * 256;
		int64_t x = py::round(b.x + b.w / 2 - reach), y = py::round(top);
		int64_t w = py::round(2 * reach), h = py::round(b.y + b.h + cfg("wall_trigger_y_px") * 256 - top);
		for (int64_t other : host->actors.order) {
			const Actor &r = *host->actors.find(other);
			if (!r.dead && r.vid.is_empty() && r.props.has("trigger") && py::eq(r.props.get("xmp", Variant()), x) &&
					py::eq(r.props.get("ymp", Variant()), y) && py::eq(r.props.get("wmp", Variant()), w) && py::eq(r.props.get("hmp", Variant()), h)) {
				s["box"] = other;
				return other;
			}
		}
		int64_t box = host->create("", (double)x, (double)y, oid,
				dict({ { "wmp", w }, { "hmp", h }, { "trigger", (int64_t)1 }, { "draw", false } }));
		s["box"] = box;
		return box;
	}

	void start_wall(int64_t oid, Dictionary s) {
		Actor *row = host->actor(oid);
		Variant box = pget(s, "box");
		Actor *trap = is_nil(box) ? nullptr : host->actor(py::to_int(box));
		if (trap != nullptr && py::eq(trap->props.get("trigger", Variant()), (int64_t)1)) {
			trap->props["trigger"] = (int64_t)0;
			host->batch.modify(trap->id, "TRIGGER", (int64_t)0);
		}
		row->hp = config["wall_hp"];
		eprop(host, oid, "hitpoints", row->hp);
		s["phase"] = "falling";
		s["velocity"] = 0.;
		s["damage"] = (int64_t)0;
		s["started"] = now;
		Box b = rect(*row);
		std::optional<double> floor;
		for (int64_t other : host->actors.order) {
			if (other == oid) {
				continue;
			}
			Actor &r = *host->actors.find(other);
			if (is_terrain(r) && r.pos[0] < b.x + b.w && r.pos[0] + r.w() > b.x && r.pos[1] >= b.y + b.h - 1) {
				double f = r.pos[1] - b.h;
				if (!floor || f < *floor) {
					floor = f;
				}
			}
		}
		s["floor"] = floor ? *floor : b.y + cfg("wall_fallback_drop_px") * 256;
		set_motion(host, oid, dict({ { "vel", dict({ { "yaccel", config["wall_yaccel"] }, { "maxyvel", config["wall_maxyvel"] } }) } }));
	}

	void wall(int64_t oid, Dictionary s, double dt) {
		Actor *row = host->actor(oid);
		if (s["phase"] == Variant("waiting")) {
			// a player in its trap box, or through it since the last step
			// (a warp), drops it (the box is the range a player's centre and
			// feet were tested against before)
			Actor *trap = host->actor(wall_box(oid, s));
			row = host->actor(oid);
			Box b = rect(*trap);
			for (const PlayerState *p : players(host)) {
				if (player_paths.touches(p, b.x, b.y, b.w, b.h)) {
					start_wall(oid, s);
					break;
				}
			}
		} else if (s["phase"] == Variant("falling")) {
			double accel = cfg("wall_yaccel") * 1000000 / 256, maximum = cfg("wall_maxyvel") * 1000 / 256;
			double before = num(s["velocity"]);
			s["velocity"] = std::min(maximum, before + accel * dt);
			double y = std::min(num(s["floor"]), row->pos[1] + (before + num(s["velocity"])) * dt / 2);
			if (y >= num(s["floor"]) - 1) {
				place(host, oid, row->pos[0], num(s["floor"]));
				s["phase"] = "settled";
				s["settled"] = now;
				s["open_at"] = now + cfg("wall_min_settled_s");
			} else {
				move(host, oid, row->pos[0], y, dt, Variant(), Variant(), true);
			}
		} else if (s["phase"] == Variant("settled") && now + 1e-9 >= num(s["open_at"])) {
			eprop(host, oid, "removetype", (int64_t)1);
			if (!is_nil(row->hp) && num(row->hp) <= 0) {
				killed(oid);
			}
		}
	}

	// ----------------------------------------------------------- nests

	Variant tshooter_child(const Variant &oid_v, Dictionary s) {
		int64_t oid = oid_v;
		Variant child = pget(s, "child");
		Actor *row = is_nil(child) ? nullptr : host->actor(py::to_int(child));
		if (row != nullptr && !row->dead && row->vid == "sc.tshot") {
			return child;
		}
		for (int64_t other : host->actors.order) {
			Actor &r = *host->actors.find(other);
			if (r.vid == "sc.tshot" && !r.dead && r.has_creator && r.creator == oid) {
				if (states.has(other)) {
					st(other)["owner"] = oid;
				}
				s["child"] = other;
				s["phase"] = "idle";
				s["next"] = Variant();
				return other;
			}
		}
		if (!is_nil(child)) {
			s["child"] = Variant();
			s["phase"] = "idle";
			s["child_lost_at"] = now;
			s["next"] = now + range("tshooter_respawn_s");
		}
		return Variant();
	}

	void tshot_spawn(int64_t oid, Dictionary s) {
		Actor *row = host->actor(oid);
		Box b = rect(*row);
		int64_t heading = py::mod(py::to_int(row->props.get("facing", (int64_t)90)), (int64_t)360);
		double angle = radians((double)heading);
		Dictionary size = host->pack->dynamic_templates().operator Dictionary().get("sc.tshot", Dictionary());
		double sw = pnum(size, "wmp", 0), sh = pnum(size, "hmp", 0);
		Terrain terrain = geometry(host);
		std::vector<std::array<double, 2>> candidates = { { b.x + 54 * 256 * std::cos(angle), b.y + 54 * 256 * std::sin(angle) },
			{ b.x + b.w / 2 - sw / 2, b.y + b.h / 2 - sh / 2 } };
		for (int step = 0; step < 360; step += 45) {
			candidates.push_back({ b.x + b.w / 2 + std::cos(radians(step)) * 48 * 256, b.y + b.h / 2 + std::sin(radians(step)) * 48 * 256 });
		}
		std::optional<std::array<double, 2>> point;
		for (auto &c : candidates) {
			if (!sweep(terrain, c[0], c[1], c[0], c[1], sw, sh, { oid })) {
				point = c;
				break;
			}
		}
		if (!point) {
			s["phase"] = "idle";
			s["next"] = now + range("tshooter_respawn_s");
			return;
		}
		int64_t child = spawn("sc.tshot", (*point)[0], (*point)[1], oid, dict({ { "facing", heading }, { "lifetime", (int64_t)0 } }));
		st(child)["owner"] = oid;
		st(child)["heading"] = Variant();
		s["child"] = child;
		s["phase"] = "idle";
		s["next"] = Variant();
	}

	Variant tshot_heading(int64_t oid, Dictionary s, const Terrain &terrain) {
		Actor *row = host->actor(oid);
		double w = row->w(), h = row->h(), x = row->pos[0], y = row->pos[1];
		std::vector<int64_t> ignore = { oid, py::truthy(pget(s, "owner")) ? py::to_int(s["owner"]) : 0 };
		std::vector<int64_t> options = { 0, 90, 180, 270 };
		rng().shuffle(options);
		Variant target = pget(s, "target_center");
		if (py::truthy(target)) {
			Array t = target;
			std::stable_sort(options.begin(), options.end(), [&](int64_t a, int64_t b) {
				auto key = [&](int64_t q) {
					return -((num(t[0]) - x - w / 2) * std::cos(radians((double)q)) + (num(t[1]) - y - h / 2) * std::sin(radians((double)q)));
				};
				return key(a) < key(b);
			});
		}
		for (int64_t a : options) {
			double px = x + std::cos(radians((double)a)) * 8 * 256, py_ = y + std::sin(radians((double)a)) * 8 * 256;
			if (!sweep(terrain, x, y, px, py_, w, h, ignore)) {
				return a;
			}
		}
		return Variant();
	}

	bool tshot_unstick(int64_t oid, Dictionary s) {
		Actor *row = host->actor(oid);
		Variant owner_v = pget(s, "owner");
		Actor *owner = is_nil(owner_v) ? nullptr : host->actor(py::to_int(owner_v));
		Terrain terrain = geometry(host);
		double w = row->w(), h = row->h();
		if (trace_on()) {
			UtilityFunctions::print("STANDALONE_SC_TSHOT_UNSTICK ", oid, " ", py::round(row->pos[0]), " ", py::round(row->pos[1]));
		}
		std::vector<std::array<double, 2>> seeds;
		if (owner != nullptr) {
			seeds.push_back({ owner->pos[0], owner->pos[1] });
		}
		seeds.push_back({ row->pos[0], row->pos[1] });
		for (auto &sd : seeds) {
			for (double radius : { 0., 32. * 256, 64. * 256, 128. * 256 }) {
				for (int step = 0; step < 360; step += 45) {
					double px = sd[0] + std::cos(radians(step)) * radius, py_ = sd[1] + std::sin(radians(step)) * radius;
					if (!sweep(terrain, px, py_, px, py_, w, h, { oid })) {
						place(host, oid, px, py_);
						s["speed"] = 0.;
						s["wait_until"] = now + range("tshot_turn_pause_s");
						return true;
					}
				}
			}
		}
		retire(oid, "INTERNAL");
		return false;
	}

	void tshot(int64_t oid, Dictionary s, double dt, const PlayerState *target) {
		Actor *row = host->actor(oid);
		if (pnum(s, "wait_until", 0) > now) {
			return;
		}
		Terrain terrain = geometry(host);
		if (target != nullptr) {
			auto c = center(target);
			s["target_center"] = arr({ c[0], c[1] });
		}
		// A meatball with no way out (the reference unsticks it, below) is
		// only stuck when it is inside a wall. Boxed in by the maze and
		// another meatball (they are solid: terraintype 1), or meeting one
		// head-on, it waits a turn pause and chooses again, as at a
		// corridor's end. USER-REPORTED 2026-11-30 ("in the ball maze in sc,
		// the balls behave strangely, flying around and such"); MEASURED
		// (sc_maze_motion_check.py, scmid03, 40 s): 32 unsticks, 31 of them
		// a meatball in a jam, not in a wall; each put it back beside its
		// nest, up to 1,000 px away, which the client drew as a 50 ms
		// move-to across the maze. The reference's unstick
		// (mechanics.py _tshot_unstick: "must never stay inside a wall")
		// stays for a meatball that is.
		if (is_nil(pget(s, "heading"))) {
			Variant heading = tshot_heading(oid, s, terrain);
			if (is_nil(heading)) {
				if (tshot_inside(oid, s, terrain)) {
					tshot_unstick(oid, s);
				} else {
					s["speed"] = 0.;
					s["wait_until"] = now + range("tshot_turn_pause_s");
				}
				return;
			}
			s["heading"] = heading;
		}
		double before = num(s["speed"]);
		double maximum = cfg("tshot_speed_px_s") * 256, acceleration = cfg("tshot_accel_px_s2") * 256;
		double ramp = acceleration > 0 ? std::min(dt, std::max(0., maximum - before) / acceleration) : 0.;
		double travel = before * ramp + .5 * acceleration * ramp * ramp + maximum * (dt - ramp);
		s["speed"] = std::min(maximum, before + acceleration * dt);
		Box b = rect(*row);
		int64_t heading = py::to_int(s["heading"]);
		double angle = radians((double)heading);
		double ex = b.x + std::cos(angle) * travel, ey = b.y + std::sin(angle) * travel;
		auto hit = sweep(terrain, b.x, b.y, ex, ey, b.w, b.h, { oid, py::truthy(pget(s, "owner")) ? py::to_int(s["owner"]) : 0 });
		if (hit) {
			double f = std::max(0., hit->first - 1e-6);
			ex = b.x + (ex - b.x) * f;
			ey = b.y + (ey - b.y) * f;
			s["goal"] = pt(ex, ey);
			s["speed"] = 0.;
			s["heading"] = Variant();
			s["wait_until"] = now + range("tshot_turn_pause_s");
			if (f <= 0. && tshot_inside(oid, s, terrain)) {
				tshot_unstick(oid, s);
				return;
			}
		}
		move(host, oid, ex, ey, dt, hit ? (int64_t)1 : py::mod(heading, (int64_t)180) == 0 ? (int64_t)2 : (int64_t)3, heading, true);
	}

	// a meatball overlapping solid terrain (not its own nest): a zero-length
	// sweep finds only a real overlap, not a wall it touches
	bool tshot_inside(int64_t oid, Dictionary s, const Terrain &terrain) {
		Actor *row = host->actor(oid);
		return bool(sweep(terrain, row->pos[0], row->pos[1], row->pos[0], row->pos[1], row->w(), row->h(),
				{ oid, py::truthy(pget(s, "owner")) ? py::to_int(s["owner"]) : 0 }));
	}

	// ----------------------------------------------------------- library

	void book_attach(int64_t worker, int64_t book) {
		st(book)["carrier"] = worker;
		st(book).erase("reserved");
		st(worker)["book"] = book;
		eprop(host, book, "draw", false);
		eprop(host, book, "terraintype", (int64_t)2);
		set_motion(host, book, dict({ { "relativeto", dict({ { "objid", worker } }) }, { "to", dict({ { "xmp", (int64_t)(16 * 256) }, { "ymp", (int64_t)(64 * 256) } }) } }));
		sync_carried_books();
	}
	void sync_carried_books() {
		Array keys = states.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary s = states[keys[i]];
			if (!in(BOOKS, s["vid"])) {
				continue;
			}
			Variant cv = pget(s, "carrier");
			Actor *carrier = is_nil(cv) ? nullptr : host->actor(py::to_int(cv));
			Actor *row = host->actor(keys[i]);
			if (row == nullptr || carrier == nullptr) {
				continue;
			}
			Dictionary movement = py::truthy(row->props.get("move", Variant())) ? (Dictionary)row->props["move"] : Dictionary();
			Dictionary offset = pget(movement, "to", Dictionary());
			double x = carrier->pos[0] + pnum(offset, "xmp", 16 * 256), y = carrier->pos[1] + pnum(offset, "ymp", 64 * 256);
			if (row->pos[0] != x || row->pos[1] != y) {
				row->pos[0] = x;
				row->pos[1] = y;
				row->pos_int[0] = carrier->pos_int[0] && (!offset.has("xmp") || offset["xmp"].get_type() == Variant::INT);
				row->pos_int[1] = carrier->pos_int[1] && (!offset.has("ymp") || offset["ymp"].get_type() == Variant::INT);
				geometry_changed(host);
			}
		}
	}
	// mechanic_helpers.legal_book_sites
	std::vector<std::array<double, 2>> legal_book_sites(std::array<double, 2> point, double sw, double sh, int64_t ignore, int64_t radius_cells) {
		const double grid = 32 * 256;
		double sx = (double)py::round(point[0] / grid) * grid, sy = (double)py::round(point[1] / grid) * grid;
		std::vector<Box> obstacles;
		for (int64_t oid : host->actors.order) {
			if (oid == ignore) {
				continue;
			}
			Actor &r = *host->actors.find(oid);
			if (is_terrain(r)) {
				obstacles.push_back(rect(r));
			}
		}
		double far = 0;
		for (auto &o : obstacles) {
			far = std::max(far, std::max({ std::fabs(o.x - sx), std::fabs(o.x + o.w - sx), std::fabs(o.y - sy), std::fabs(o.y + o.h - sy) }));
		}
		int64_t perimeter = 1 + (int64_t)std::ceil(far / grid);
		int64_t limit = std::max(radius_cells, perimeter);
		std::vector<std::array<double, 2>> candidates;
		auto overlaps = [](Box a, Box b, double inset) {
			return a.x + a.w > b.x + inset && a.x < b.x + b.w - inset && a.y + a.h > b.y + inset && a.y < b.y + b.h - inset;
		};
		for (int64_t ring = 0; ring < limit + 1; ring++) {
			for (int64_t dx = -ring; dx < ring + 1; dx++) {
				for (int64_t dy = -ring; dy < ring + 1; dy++) {
					if (std::max(std::llabs(dx), std::llabs(dy)) != ring) {
						continue;
					}
					double x = sx + (double)dx * grid, y = sy + (double)dy * grid;
					bool blocked = false;
					for (auto &o : obstacles) {
						if (overlaps({ x, y, sw, sh }, o, .5)) {
							blocked = true;
							break;
						}
					}
					if (!blocked) {
						candidates.push_back({ x, y });
					}
				}
			}
			if (candidates.size() >= 8) {
				break;
			}
			if (ring >= radius_cells && !candidates.empty()) {
				break;
			}
		}
		std::stable_sort(candidates.begin(), candidates.end(), [&](auto &a, auto &b) {
			return dist(point[0], point[1], a[0], a[1]) < dist(point[0], point[1], b[0], b[1]);
		});
		return candidates;
	}
	bool book_place(int64_t worker, std::array<double, 2> point) {
		Dictionary s = st(worker);
		Variant book = pget(s, "book");
		Actor *row = is_nil(book) ? nullptr : host->actor(py::to_int(book));
		if (row == nullptr) {
			s["book"] = Variant();
			return true;
		}
		int64_t b = py::to_int(book);
		auto sites = legal_book_sites(point, pnum(row->props, "wmp", 8192), pnum(row->props, "hmp", 8192), b,
				py::to_int(config["worker_place_search_cells"]));
		if (sites.empty()) {
			return false;
		}
		size_t n = std::min(sites.size(), (size_t)std::max((int64_t)1, py::to_int(config["worker_place_random_nearest"])));
		auto destination = sites[(size_t)rng().choice_index((int64_t)n)];
		place(host, b, destination[0], destination[1]);
		eprop(host, b, "draw", true);
		eprop(host, b, "terraintype", (int64_t)2);
		st(b)["carrier"] = Variant();
		s["book"] = Variant();
		return true;
	}
	void worker(int64_t oid, Dictionary s, double dt) {
		Actor *row = host->actor(oid);
		Variant dest_v = pget(s, "destination");
		if (!is_nil(dest_v)) {
			Array dest = dest_v;
			double dx = num(dest[0]) - row->pos[0], dy = num(dest[1]) - row->pos[1];
			double distance = py::hypot(dx, dy);
			double travel = pnum(s, "leg_speed", cfg("worker_speed_px_s") * 256) * dt;
			bool arrived = distance <= travel;
			double px = arrived ? num(dest[0]) : row->pos[0] + dx * travel / distance, py_ = arrived ? num(dest[1]) : row->pos[1] + dy * travel / distance;
			move(host, oid, px, py_, dt, (int64_t)5, dx < 0 ? (int64_t)180 : (int64_t)0, true);
			Variant book = pget(s, "book");
			if (!is_nil(book) && host->actor(py::to_int(book)) != nullptr) {
				Actor *br = host->actor(py::to_int(book));
				br->pos[0] = px + 16 * 256;
				br->pos[1] = py_ + 64 * 256;
				br->pos_int[0] = br->pos_int[1] = false;
				geometry_changed(host);
			}
			if (!arrived) {
				return;
			}
			stop(host, oid);
			s.erase("leg_speed");
			s["destination"] = Variant();
			s["next"] = now + range("worker_wait_s");
			Variant pickup = pget(s, "pickup");
			if (!is_nil(pickup) && host->actor(py::to_int(pickup)) != nullptr && is_nil(pget(st(pickup), "carrier"))) {
				s.erase("pickup");
				book_attach(oid, py::to_int(pickup));
			} else if (!is_nil(pget(s, "book"))) {
				book_place(oid, { px + 16 * 256, py_ + 64 * 256 });
			}
			return;
		}
		if (now < num(s["next"])) {
			return;
		}
		if (is_nil(pget(s, "book"))) {
			std::vector<int64_t> choices;
			Array keys = states.keys();
			for (int64_t i = 0; i < keys.size(); i++) {
				Dictionary bs = states[keys[i]];
				if (in(BOOKS, bs["vid"]) && is_nil(pget(bs, "carrier")) && !py::truthy(pget(bs, "reserved")) && host->actor(keys[i]) != nullptr) {
					choices.push_back(keys[i]);
				}
			}
			if (choices.empty()) {
				s["next"] = now + 1.;
				return;
			}
			// each book's distance once, then the same stable order (the
			// comparator recomputed both distances and looked both actors up
			// for every comparison)
			std::vector<std::pair<double, int64_t>> ranked;
			ranked.reserve(choices.size());
			for (int64_t c : choices) {
				Actor *rc = host->actor(c);
				ranked.push_back({ dist(rc->pos[0], rc->pos[1], row->pos[0], row->pos[1]), c });
			}
			std::stable_sort(ranked.begin(), ranked.end(), [](const std::pair<double, int64_t> &a, const std::pair<double, int64_t> &b) {
				return a.first < b.first;
			});
			for (size_t i = 0; i < choices.size(); i++) {
				choices[i] = ranked[i].second;
			}
			if (choices.size() > 20) {
				choices.resize(20);
			}
			int64_t book = choices[(size_t)rng().choice_index((int64_t)choices.size())];
			st(book)["reserved"] = oid;
			Actor *br = host->actor(book);
			s["pickup"] = book;
			s["destination"] = pt(br->pos[0] - 16 * 256, br->pos[1] - 64 * 256);
		} else {
			double radius = cfg("worker_carry_radius_px") * 256;
			double ux = rng().uniform(-radius, radius);
			double uy = rng().uniform(-radius, radius);
			double dx = row->pos[0] + ux, dy = row->pos[1] + uy;
			std::vector<std::array<double, 2>> books;
			Array keys = states.keys();
			for (int64_t i = 0; i < keys.size(); i++) {
				Dictionary bs = states[keys[i]];
				if (in(BOOKS, bs["vid"])) {
					Array o = bs["origin"];
					books.push_back({ num(o[0]), num(o[1]) });
				}
			}
			if (!books.empty()) {
				double minx = books[0][0], maxx = books[0][0], miny = books[0][1], maxy = books[0][1];
				for (auto &p : books) {
					minx = std::min(minx, p[0]);
					maxx = std::max(maxx, p[0]);
					miny = std::min(miny, p[1]);
					maxy = std::max(maxy, p[1]);
				}
				dx = std::min(std::max(dx, minx), maxx);
				dy = std::min(std::max(dy, miny), maxy);
			}
			s["destination"] = pt(dx - 16 * 256, dy - 64 * 256);
		}
		Array d = s["destination"];
		double distance = dist(row->pos[0], row->pos[1], num(d[0]), num(d[1]));
		int64_t duration = std::max((int64_t)1, py::round(distance / (cfg("worker_speed_px_s") * 256) * 1000));
		set_motion(host, oid, dict({ { "to", dict({ { "xmp", py::round(num(d[0])) }, { "ymp", py::round(num(d[1])) }, { "dt", duration },
												 { "start", dict({ { "xmp", py::round(row->pos[0]) }, { "ymp", py::round(row->pos[1]) } }) } }) } }));
	}

	// ----------------------------------------------------------- vermin

	std::optional<std::array<double, 2>> vermin_opening(std::array<double, 2> point, std::array<double, 2> size, const std::vector<int64_t> &ignore,
			std::optional<std::array<double, 2>> limit = std::nullopt) {
		Terrain terrain = geometry(host);
		bool supported = false;
		for (const TRow &t : terrain) {
			if (contains(ignore, t.oid)) {
				continue;
			}
			auto top = top_of(t, point[0], size[0]);
			if (top && std::fabs(*top - point[1] - size[1]) <= 1) {
				supported = true;
				break;
			}
		}
		using Q = std::tuple<double, double, double>;
		std::priority_queue<Q, std::vector<Q>, std::greater<Q>> queue;
		std::set<std::pair<double, double>> visited = { { point[0], point[1] } };
		queue.push({ 0., point[0], point[1] });
		while (!queue.empty()) {
			auto [d, x, y] = queue.top();
			queue.pop();
			auto hit = sweep(terrain, x, y, x, y, size[0], size[1], ignore);
			if (!hit) {
				return std::array<double, 2>{ x, y };
			}
			const TRow *b = find_row(terrain, hit->second);
			std::array<double, 2> cands[4] = { { b->x - size[0], y }, { b->x + b->w, y }, { x, b->y - size[1] }, { x, b->y + b->h } };
			for (auto &c : cands) {
				double dx = c[0] - point[0], dy = c[1] - point[1];
				if (visited.count({ c[0], c[1] }) || (supported && dy > 1) || (limit && (std::fabs(dx) > (*limit)[0] || std::fabs(dy) > (*limit)[1]))) {
					continue;
				}
				visited.insert({ c[0], c[1] });
				queue.push({ dx * dx + dy * dy, c[0], c[1] });
			}
		}
		return std::nullopt;
	}

	void hive(int64_t oid, Dictionary s, const PlayerState *target) {
		Array children = s["children"], kept;
		for (int64_t i = 0; i < children.size(); i++) {
			if (host->actor(py::to_int(children[i])) != nullptr) {
				kept.push_back(children[i]);
			}
		}
		s["children"] = kept;
		if (now < num(s["next"]) || kept.size() >= py::to_int(config["hive_max_children"]) || target == nullptr) {
			return;
		}
		Actor *row = host->actor(oid);
		if (distance_to_rect(center(target), rect(*row)) > cfg("hive_active_radius_px") * 256) {
			return;
		}
		Box b = rect(*row);
		// A hive's vermin come out of its open side: the one away from its
		// facing. INFERRED from the recorded room (sc_reference.zip
		// maps/sc_run/rooms/scmid11.json, the only room with hives): all 8
		// hives are mounted on a wall, and each one's facing points into that
		// wall (facing 180: a wall on its left, the corridor on its right;
		// facing 0, the other way round). The reference births them on the
		// facing side (mechanics.py _hive, a FIT: no birth was recorded), in
		// the wall, and its opening search then found the first free spot
		// past the wall: for the two hives on the room's outer left wall
		// (scmid11 291 and 226) that is outside the maze, where they walked
		// off the top of the outer wall and fell forever. USER-REPORTED
		// 2026-11-30: "In the small maze, the enemies somehow get outside of
		// the playable area." MEASURED (sc_maze_motion_check.py --room=hive,
		// 30 s): 8 of 64 vermin outside the room, up to 7,000 px below it.
		std::array<double, 2> base{ py::eq(row->props.get("facing", Variant()), (int64_t)180) ? b.x + b.w : b.x - 48 * 256, b.y + b.h - 48 * 256 };
		auto point = vermin_opening(base, { 48 * 256, 48 * 256 }, { oid }, std::array<double, 2>{ 64 * 256, 32 * 256 });
		// and never through a wall: the opening is one a vermin reaches from
		// the hive's mouth (the foot of its own box: a hive is no terrain)
		std::array<double, 2> mouth{ b.x + b.w / 2 - 24 * 256, b.y + b.h - 48 * 256 };
		Terrain terrain = geometry(host);
		if (point && sweep(terrain, mouth[0], mouth[1], (*point)[0], (*point)[1], 48 * 256, 48 * 256, { oid })) {
			point = std::nullopt;
		}
		if (!point && !sweep(terrain, mouth[0], mouth[1], mouth[0], mouth[1], 48 * 256, 48 * 256, { oid })) {
			point = mouth;
		}
		if (!point) {
			s["next"] = now + range("hive_spawn_s");
			return;
		}
		int64_t child = spawn("sc.vermin", (*point)[0], (*point)[1], oid);
		Array c2 = s["children"];
		c2.push_back(child);
		s["next"] = now + range("hive_spawn_s");
	}

	Array vermin_routes(int64_t oid, Dictionary b) {
		Terrain terrain = geometry(host);
		double x = num(b["x"]), y = num(b["y"]), w = num(b["w"]), h = num(b["h"]);
		double feet = y + h;
		double gravity = cfg("vermin_gravity_px_s2") * 256, clearance = cfg("vermin_jump_clearance_px") * 256;
		Variant bsup = pget(b, "support");
		const TRow *support = is_nil(bsup) ? nullptr : find_row(terrain, py::to_int(bsup));
		std::vector<std::pair<double, Dictionary>> up;
		std::vector<std::pair<double, int64_t>> below;
		for (const TRow &t : terrain) {
			auto top = top_of(t, x, w);
			if (!top || t.oid == oid || (!is_nil(bsup) && py::eq(t.oid, bsup))) {
				continue;
			}
			if (*top > feet + 1) {
				below.push_back({ *top, t.oid });
			} else if (*top < feet - 1) {
				for (const char *key : { "vermin_jump_px_s", "vermin_climb_jump_px_s" }) {
					double speed = cfg(key) * 256;
					double rise = speed * speed / (2 * gravity);
					if (feet - *top + clearance > rise) {
						continue;
					}
					if (!sweep(terrain, x, y, x, y - rise, w, h, { oid }) && clear(host, { x, *top - h, w, h }, { oid })) {
						up.push_back({ feet - *top, dict({ { "action", "up" }, { "support", t.oid }, { "top", *top }, { "speed", speed } }) });
						break;
					}
				}
			}
		}
		std::stable_sort(up.begin(), up.end(), [](auto &a, auto &b2) { return a.first < b2.first; });
		Array routes;
		for (auto &u : up) {
			routes.push_back(u.second);
		}
		if (support != nullptr && support->kind == 2 && !below.empty()) {
			auto low = *std::min_element(below.begin(), below.end());
			bool other_support = false;
			for (const TRow &t : terrain) {
				if (t.oid == support->oid) {
					continue;
				}
				auto value = top_of(t, x, w);
				if (value && std::fabs(*value - feet) <= 1) {
					other_support = true;
					break;
				}
			}
			if (!other_support && !sweep(terrain, x, y, x, low.first - h, w, h, { oid }) && clear(host, { x, low.first - h, w, h }, { oid })) {
				routes.push_back(dict({ { "action", "down" }, { "support", support->oid }, { "landing", low.second }, { "top", low.first } }));
			}
		}
		return routes;
	}

	void vermin(int64_t oid, Dictionary s, double dt, const PlayerState *target, std::optional<TriTerrain> &terrain_cache) {
		Dictionary b = s["body"];
		double cx = num(b["x"]) + num(b["w"]) / 2, cy = num(b["y"]) + num(b["h"]) / 2;
		std::optional<double> px, py_, reach;
		if (target != nullptr) {
			auto c = center(target);
			px = c[0];
			py_ = c[1];
			reach = py::hypot(*px - cx, *py_ - cy);
		}
		if (py::truthy(s["aggro"])) {
			if (!reach || *reach > cfg("vermin_release_px") * 256 || now >= pnum(s, "aggro_until", INF)) {
				s["aggro"] = false;
				s["reaggro_at"] = now + range("vermin_reaggro_s");
			}
		} else if (reach && *reach <= cfg("vermin_aggro_px") * 256 && now >= pnum(s, "reaggro_at", 0.)) {
			s["aggro"] = true;
			s["aggro_until"] = now + range("vermin_chase_s");
		}
		bool aggro = py::truthy(s["aggro"]);
		bool rushing = now < pnum(s, "attack_until", 0.);
		const char *speed_key = rushing ? "vermin_lunge_speed_px_s" : aggro ? "vermin_speed_px_s" : "vermin_patrol_speed_px_s";
		int64_t wire_speed = py::round(cfg(speed_key) * 256 * 256 / 1000);
		int64_t direction = py::to_int(s["direction"]);
		double vx = (double)((direction * wire_speed) >> 8) * 1000;
		if (aggro && px && !rushing && std::fabs(*px - cx) <= 8 * 256) {
			vx = 0.;
		}
		bool climbing = aggro && py_ && *py_ < num(b["y"]) - cfg("vermin_climb_px") * 256;
		bool descending = aggro && py_ && *py_ > cy + cfg("vermin_climb_px") * 256;
		if (py::truthy(pget(b, "grounded"))) {
			s.erase("air_vx");
			Variant route;
			if (!rushing && aggro && now >= num(s["next_jump"]) && (climbing || descending)) {
				String desired = climbing ? "up" : "down";
				Array routes = vermin_routes(oid, b);
				for (int64_t i = 0; i < routes.size(); i++) {
					if (((Dictionary)routes[i])["action"] == Variant(desired)) {
						route = routes[i];
						break;
					}
				}
			} else if (!rushing && !aggro && now >= num(s["next_hop"])) {
				Array routes = vermin_routes(oid, b);
				route = routes.is_empty() ? Variant() : routes[rng().choice_index(routes.size())];
				s["next_hop"] = now + range("vermin_hop_s");
			}
			if (py::truthy(route)) {
				Dictionary r = route;
				s["air_vx"] = 0.;
				vx = 0.;
				b["vy"] = r["action"] == Variant("up") ? Variant(-num(r["speed"])) : Variant(0.);
				b["grounded"] = false;
				if (r["action"] == Variant("down")) {
					b["drop_support"] = r["support"];
					b["y"] = num(b["y"]) + 1;
					place(host, oid, num(b["x"]), num(b["y"]));
				}
				s["next_jump"] = now + range("vermin_jump_cooldown_s");
			} else if (!rushing && aggro && px && now >= num(s["next_attack"]) && 8 * 256 < (*px - cx) * (double)direction &&
					(*px - cx) * (double)direction <= cfg("vermin_lunge_x_px") * 256 && std::fabs(*py_ - cy) <= cfg("vermin_lunge_y_px") * 256) {
				double speed = cfg("vermin_lunge_speed_px_s") * 256 * 256 / 1000;
				vx = (double)((direction * py::round(speed)) >> 8) * 1000;
				s["air_vx"] = vx;
				b["vy"] = -cfg("vermin_jump_px_s") * 256;
				b["grounded"] = false;
				s["attack_until"] = now + cfg("vermin_lunge_s");
				s["next_attack"] = num(s["attack_until"]) + range("vermin_lunge_cooldown_s");
			}
		} else if (s.has("air_vx")) {
			vx = num(s["air_vx"]);
		}
		if (!terrain_cache) {
			TriTerrain t;
			for (int64_t id : host->actors.order) {
				Actor &r = *host->actors.find(id);
				if (!is_terrain(r)) {
					continue;
				}
				int64_t shape = py::to_int(r.props.get("shapetype", (int64_t)0));
				int64_t kind = py::to_int(r.props["terraintype"]);
				if (shape) {
					t.triangles.push_back({ id, r.pos[0], r.pos[1], r.w(), r.h(), shape, kind });
				} else {
					t.surfaces.push_back({ id, r.pos[0], r.pos[1], r.w(), r.h(), kind });
				}
			}
			terrain_cache = t;
		}
		const TriTerrain *terrain = &*terrain_cache;
		TriTerrain filtered;
		Variant drop_support = pget(b, "drop_support");
		if (!is_nil(drop_support)) {
			Actor *sup = host->actor(py::to_int(drop_support));
			if (sup == nullptr || num(b["y"]) > sup->pos[1] + sup->h() + 1) {
				b.erase("drop_support");
			} else if (py::eq(sup->props.get("terraintype", Variant()), (int64_t)2)) {
				int64_t ds = py::to_int(drop_support);
				for (auto &r : terrain->surfaces) {
					if (r.oid != ds) {
						filtered.surfaces.push_back(r);
					}
				}
				for (auto &r : terrain->triangles) {
					if (r.oid != ds) {
						filtered.triangles.push_back(r);
					}
				}
				terrain = &filtered;
			}
		}
		terrain->step(b, dt, vx, cfg("vermin_gravity_px_s2") * 256);
		if (py::truthy(pget(b, "blocked")) && vx) {
			direction = -direction;
			s["direction"] = direction;
			if (py::truthy(pget(s, "air_vx"))) {
				int64_t speed = py::round(cfg("vermin_lunge_speed_px_s") * 256 * 256 / 1000);
				s["air_vx"] = (double)((direction * speed) >> 8) * 1000;
			}
		}
		bool grounded = py::truthy(pget(b, "grounded"));
		int64_t pose = grounded ? (vx ? 5 : 4) : (num(b["vy"]) < 0 ? 3 : 1);
		move(host, oid, num(b["x"]), num(b["y"]), dt, pose, direction < 0 ? (int64_t)180 : (int64_t)0, true);
	}

	// ----------------------------------------------------------- switches

	void stop_jump() {
		sync_relative_hazards(py::round(host->room_time * 1000));
		for (int64_t oid : std::vector<int64_t>(host->actors.order)) {
			Actor *row = host->actor(oid);
			if (row == nullptr) {
				continue;
			}
			if (in(JUMP_HAZARDS, row->vid)) {
				place(host, oid, row->pos[0], row->pos[1]);
				tracks.pop(oid);
			} else if (row->vid == "sc.ccoredoor" || row->vid == "sc.coredoor") {
				eprop(host, oid, "vid", "sc.coredoor");
				eprop(host, oid, "interact", (int64_t)1);
			} else if (row->vid == "sc.switch" || row->vid == "sc.switchdone") {
				eprop(host, oid, "vid", "sc.switchdone");
				eprop(host, oid, "interact", (int64_t)0);
			}
		}
	}

	bool interact(int64_t oid, const PlayerState *player) override {
		Actor *row = host->actor(oid);
		if (row == nullptr || (row->vid != "sc.switch" && row->vid != "sc.switchdone")) {
			return false;
		}
		if (row->vid == "sc.switchdone" || py::truthy(host->instance->flags.get("mid_cleared", Variant()))) {
			return true;
		}
		if (player == nullptr || distance_to_rect(center(player), rect(*row)) > cfg("switch_interact_radius_px") * 256) {
			return true;
		}
		Variant reaction = row->props.get("interactreaction", Variant());
		if (!(reaction.get_type() == Variant::DICTIONARY && py::truthy(((Dictionary)reaction).get("sound", Variant())))) {
			host->batch.sound(oid, "sc.switch");
		}
		host->unlock("mid_cleared");
		stop_jump();
		return true;
	}

	bool guardian_defeated(const Variant &oid) {
		if (guardian && py::eq(oid, guardian)) {
			if (!py::truthy(host->instance->flags.get("chest_cleared", Variant()))) {
				Actor *row = host->actor(guardian);
				Array p = row != nullptr ? pos_of(*row) : guardian_pos;
				if (row != nullptr || guardian_row) {
					host->instance->flags["chest_drop_position_mp"] = p;
				}
			}
			host->unlock("chest_cleared");
			return true;
		}
		return false;
	}
	void mark_killed(int64_t oid) {
		Actor *row = host->actor(oid);
		if (row != nullptr) {
			row->tags["_sc_killed"] = true;
			if (oid == guardian && guardian_row && !guardian_killed) {
				guardian_pos = pos_of(*row);
			}
		}
		if (oid == guardian && guardian_row) {
			guardian_killed = true;
		}
	}

	// ----------------------------------------------------------- moving ledges

	void release_ledges() {
		double speed = cfg("mledge_speed_px_s") * 256 * 256 / 1000;
		Array keys = mledge_hold.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Array hold = mledge_hold[keys[i]];
			int64_t oid = keys[i];
			if (host->actor(oid) == nullptr) {
				mledge_hold.erase(keys[i]);
				continue;
			}
			Dictionary movement = hold[1];
			movement_of(oid, py::truthy(movement) ? movement : dict({ { "vel", dict({ { "xvel", py::round(num(hold[0]) * speed) } }) } }));
		}
		mledge_hold.clear();
	}
	void stream_ledges() {
		if (!py::truthy(mledge_stream) || mledge_resuming) {
			return;
		}
		Array streams = ((Dictionary)mledge_stream)["streams"];
		if (!mledge_stream_started) {
			if (players(host).empty()) {
				return;
			}
			mledge_stream_started = true;
			for (int64_t i = 0; i < streams.size(); i++) {
				((Dictionary)streams[i])["next"] = now;
			}
		}
		for (int64_t i = 0; i < streams.size(); i++) {
			Dictionary stream = streams[i];
			if (now + 1e-9 < num(stream["next"])) {
				continue;
			}
			Array samples = stream["joint_samples"];
			stream_birth(stream, samples[rng().choice_index(samples.size())]);
			Array pool = stream["interval_ms_pool"];
			stream["next"] = now + num(pool[rng().choice_index(pool.size())]) / 1000.;
		}
	}
	void stream_birth(Dictionary stream, Array sample, double age = 0.) {
		double y = num(sample[0]), width = num(sample[1]), velocity = num(sample[3]);
		int64_t direction = py::to_int(stream["direction"]);
		double x = num(stream["spawn_xmp"]) - (direction > 0 ? width : 0) + velocity * age;
		double edge = num(stream["retire_xmp"]);
		if ((direction > 0 && x > edge) || (direction < 0 && x < edge)) {
			return;
		}
		Dictionary movement = dict({ { "vel", dict({ { "xvel", py::round(velocity * 256 / 1000) } }) } });
		int64_t oid = spawn(sample[4], x, y, 0,
				dict({ { "wmp", sample[1] }, { "hmp", sample[2] }, { "z", (int64_t)62 }, { "facing", velocity > 0 ? (int64_t)0 : (int64_t)180 },
						{ "terraintype", (int64_t)2 }, { "move", movement } }));
		st(oid)["stream_direction"] = stream["direction"];
	}
	void resume_ledges() {
		if (!py::truthy(mledge_stream) || !mledge_stream_started) {
			return;
		}
		Array streams = ((Dictionary)mledge_stream)["streams"];
		for (int64_t i = 0; i < streams.size(); i++) {
			Dictionary stream = streams[i];
			while (num(stream["next"]) < now) {
				double born = num(stream["next"]);
				Array samples = stream["joint_samples"];
				stream_birth(stream, samples[rng().choice_index(samples.size())], now - born);
				Array pool = stream["interval_ms_pool"];
				stream["next"] = num(stream["next"]) + num(pool[rng().choice_index(pool.size())]) / 1000.;
			}
		}
	}
	void mledge(int64_t oid, Dictionary s, double dt) {
		if (mledge_hold.has(oid)) {
			return;
		}
		Actor *row = host->actor(oid);
		Dictionary movement = py::truthy(row->props.get("move", Variant())) ? (Dictionary)row->props["move"] : Dictionary();
		Variant velocity = pget(pget(movement, "vel", Dictionary()).operator Dictionary(), "xvel");
		int64_t direction = py::truthy(velocity) ? (num(velocity) < 0 ? -1 : 1) : py::to_int(pget(s, "direction", (int64_t)1));
		if (!tracks.has(oid)) {
			int64_t v = py::round((double)direction * cfg("mledge_speed_px_s") * 256 * 256 / 1000);
			movement_of(oid, dict({ { "vel", dict({ { "xvel", v } }) } }));
		}
		double x = row->pos[0], width = row->w();
		if (py::truthy(mledge_stream)) {
			Array streams = ((Dictionary)mledge_stream)["streams"];
			for (int64_t i = 0; i < streams.size(); i++) {
				Dictionary stream = streams[i];
				if (py::to_int(stream["direction"]) != direction) {
					continue;
				}
				double edge = num(stream["retire_xmp"]);
				if ((direction > 0 && x > edge) || (direction < 0 && x < edge)) {
					retire(oid, "INTERNAL");
					tracks.pop(oid);
					states.erase(oid);
				}
				break;
			}
			return;
		}
		if (!py::truthy(mledge_bounds)) {
			return;
		}
		Dictionary bounds = mledge_bounds;
		if ((direction > 0 && x > num(bounds["right"])) || (direction < 0 && x + width < num(bounds["left"]))) {
			Array origin = s["origin"];
			double px = direction > 0 ? num(bounds["left"]) - width : num(bounds["right"]);
			Dictionary props = py::deepcopy(row->props);
			props.erase("xmp");
			props.erase("ymp");
			String vid = row->vid;
			Variant native = pget(s, "native_move");
			retire(oid, "INTERNAL");
			int64_t child = spawn(vid, px, num(origin[1]), 0, props);
			if (py::truthy(native)) {
				st(child)["native_move"] = py::deepcopy(native);
				movement_of(child, py::deepcopy(native));
			}
		}
	}

	// ----------------------------------------------------------- resume

	void resume(double elapsed_s) {
		now = host->room_time;
		deltas = Dictionary();
		mledge_resuming = true;
		pre_physics(0.);
		mledge_resuming = false;
		Array keys = states.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			if (!states.has(keys[i])) {
				continue;
			}
			int64_t oid = keys[i];
			Dictionary s = states[keys[i]];
			Actor *row = host->actor(oid);
			if (row == nullptr) {
				continue;
			}
			String vid = row->vid;
			if (vid == "sc.dropwall") {
				if (s["phase"] == Variant("falling")) {
					Array origin = s["origin"];
					double distance = std::max(0., num(s["floor"]) - num(origin[1]));
					double acceleration = cfg("wall_yaccel") * 1000000 / 256, maximum = cfg("wall_maxyvel") * 1000 / 256;
					double ramp_s = maximum / acceleration, ramp_distance = .5 * acceleration * ramp_s * ramp_s;
					double flight = distance <= ramp_distance ? std::sqrt(2 * distance / acceleration) : ramp_s + (distance - ramp_distance) / maximum;
					double started = s.has("started") ? num(s["started"]) : now - elapsed_s;
					double age = std::max(0., now - started);
					double ramp = std::min(age, ramp_s);
					double fallen = .5 * acceleration * ramp * ramp + maximum * std::max(0., age - ramp_s);
					place(host, oid, row->pos[0], std::min(num(s["floor"]), num(origin[1]) + fallen));
					s["velocity"] = std::min(maximum, acceleration * age);
					if (now >= started + flight) {
						s["phase"] = "settled";
						s["settled"] = started + flight;
						s["open_at"] = started + flight + cfg("wall_min_settled_s");
					} else {
						set_motion(host, oid, dict({ { "vel", dict({ { "yvel", py::round(num(s["velocity"]) * 256 / 1000) }, { "yaccel", config["wall_yaccel"] },
																	{ "maxyvel", config["wall_maxyvel"] } }) } }));
					}
				}
				if (s["phase"] == Variant("settled")) {
					wall(oid, s, 0.);
				}
			} else if (vid == "sc.enginecore") {
				engine_resume(s);
			} else if (vid == "sc.enginespawner") {
				s["next"] = now + range("engine_spawner_fire_s");
			} else if (vid == "sc.tshooter") {
				if (s["phase"] == Variant("windup")) {
					clear_prop(host, oid, "animprops");
					s["phase"] = "idle";
					s["next"] = now + range("tshooter_respawn_s");
				}
				tshooter_child(oid, s);
			} else if (vid == "sc.hive") {
				s["next"] = now + range("hive_spawn_s");
			} else if (vid == "sc.enginefireseed" && now >= num(s["plant_at"])) {
				plant_seed(oid, s);
			} else if (in(WORKERS, vid) && !is_nil(pget(s, "destination"))) {
				worker(oid, s, elapsed_s);
				row = host->actor(oid);
				place(host, oid, row->pos[0], row->pos[1]);
				if (!is_nil(pget(s, "destination"))) {
					Array destination = s["destination"];
					double speed = pnum(s, "leg_speed", cfg("worker_speed_px_s") * 256);
					int64_t duration = std::max((int64_t)1, py::round(dist(row->pos[0], row->pos[1], num(destination[0]), num(destination[1])) / std::max(1., speed) * 1000));
					set_motion(host, oid, dict({ { "to", dict({ { "xmp", py::round(num(destination[0])) }, { "ymp", py::round(num(destination[1])) }, { "dt", duration } }) } }));
				}
			} else if (vid.begins_with("sc.mledge")) {
				mledge(oid, s, 0.);
			}
		}
		sync_carried_books();
		resume_ledges();
	}

	// ----------------------------------------------------------- step

	void step(double dt) override {
		now = host->room_time;
		player_paths.update(players(host));
		pre_physics(dt);
		std::optional<TriTerrain> terrain;
		Array keys = states.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			if (!states.has(keys[i])) {
				continue;
			}
			int64_t oid = keys[i];
			Dictionary s = states[keys[i]];
			Actor *row = host->actor(oid);
			if (row == nullptr) {
				states.erase(keys[i]);
				continue;
			}
			String vid = s["vid"];
			const PlayerState *target = nearest(host, row->pos[0] + row->w() / 2, row->pos[1] + row->h() / 2);
			if (vid == "sc.enginecore" && row->vid == vid) {
				engine_step(oid, s);
			} else if (vid == "sc.enginefireseed" && now >= num(s["plant_at"])) {
				plant_seed(oid, s);
			} else if (vid == "sc.enginespawner") {
				spawner(oid, s);
			} else if (vid == "sc.dropwall") {
				wall(oid, s, dt);
			} else if (vid == "sc.tshooter") {
				if (!is_nil(tshooter_child(oid, s))) {
					continue;
				}
				if (s["phase"] == Variant("windup") && now >= num(s["release_at"])) {
					tshot_spawn(oid, s);
				} else if (s["phase"] == Variant("idle") && now >= num(s["next"])) {
					animate(host, oid, 1, 990);
					s["phase"] = "windup";
					s["release_at"] = now + cfg("tshooter_windup_s");
				}
			} else if (vid == "sc.tshot") {
				tshot(oid, s, dt, target);
				left_room(oid);
			} else if (in(WORKERS, vid)) {
				worker(oid, s, dt);
			} else if (vid == "sc.hive") {
				hive(oid, s, target);
			} else if (vid == "sc.vermin") {
				vermin(oid, s, dt, target, terrain);
				left_room(oid);
			} else if (vid.begins_with("sc.mledge")) {
				mledge(oid, s, dt);
			} else if ((vid == "sc.switch" || vid == "sc.switchdone") && !tracks.has(oid)) {
				Array origin = s["origin"];
				double y = num(origin[1]) + std::sin(now * 2 * PI / cfg("switch_float_period_s")) * cfg("switch_float_px") * 256;
				move(host, oid, num(origin[0]), y, dt, Variant(), Variant(), true);
			}
		}
		if (guardian_row && guardian_killed) {
			guardian_defeated(guardian);
		}
		trace_maze();
	}

	// The room's bounds (its recipe's metadata.bounds: the generator's box
	// around every piece of it). A maze enemy whose middle leaves them has
	// left the maze (no SC enemy flies): it is retired, with a line in the
	// log, instead of being stepped, sent and drawn falling forever. A
	// safety net only: hive births (above) and the meatballs' unstick keep
	// them in, and sc_maze_motion_check.py fails on any such line.
	bool left_room(int64_t oid) {
		Actor *row = host->actor(oid);
		if (row == nullptr || row->dead || retired.count(oid)) {
			return false;
		}
		if (!room_bounds_read) {
			room_bounds_read = true;
			Dictionary meta = host->recipe.get("metadata", Dictionary());
			Variant b = pget(meta, "bounds", Variant());
			if (b.get_type() == Variant::ARRAY && ((Array)b).size() == 4) {
				Array a = b;
				room_bounds = { num(a[0]), num(a[1]), num(a[2]), num(a[3]) };
			}
		}
		if (!room_bounds) {
			return false;
		}
		const auto &r = *room_bounds;
		double cx = row->pos[0] + row->w() / 2, cy = row->pos[1] + row->h() / 2;
		if (r[0] <= cx && cx <= r[2] && r[1] <= cy && cy <= r[3]) {
			return false;
		}
		UtilityFunctions::print("STANDALONE_SC_MAZE_ESCAPE ", oid, " ", row->vid, " ", py::round(row->pos[0]), " ", py::round(row->pos[1]));
		retire(oid, "INTERNAL");
		return true;
	}

	// Test only (sc_maze_motion_check.py): BARSTEAK_SC_MAZE_TRACE=1 prints the
	// maze enemies' own positions (meatballs, vermin) each step:
	// "STANDALONE_SC_MAZE_TRACE oid vid x y w h;..."
	static bool trace_on() {
		static const bool on = OS::get_singleton()->get_environment("BARSTEAK_SC_MAZE_TRACE") == "1";
		return on;
	}
	void trace_maze() {
		if (!trace_on()) {
			return;
		}
		String line;
		for (int64_t oid : host->actors.order) {
			const Actor *row = host->actor(oid);
			if (row == nullptr || row->dead || (row->vid != "sc.tshot" && row->vid != "sc.vermin")) {
				continue;
			}
			line += (line.is_empty() ? "" : ";") + String::num_int64(oid) + " " + row->vid + " " + String::num_int64(py::round(row->pos[0])) + " " +
					String::num_int64(py::round(row->pos[1])) + " " + String::num_int64(py::round(row->w())) + " " + String::num_int64(py::round(row->h()));
		}
		if (!line.is_empty()) {
			UtilityFunctions::print("STANDALONE_SC_MAZE_TRACE ", line);
		}
	}

	void dead_core(int64_t oid, bool engine) {
		Actor *row = host->actor(oid);
		row->hp = Variant();
		clear_prop(host, oid, "hitpoints");
		clear_prop(host, oid, "damage");
		if (engine) {
			eprop(host, oid, "terraintype", (int64_t)0);
			eprop(host, oid, "vid", "sc.denginecore");
			animate(host, oid, 0, 990, "sc.enginecoredeath");
			for (int64_t child : std::vector<int64_t>(host->actors.order)) {
				Actor *body = host->actor(child);
				if (body != nullptr && body->vid == "sc.engineball") {
					retire(child, "INTERNAL");
				}
			}
		} else {
			eprop(host, oid, "vid", "sc.dcore");
			animate(host, oid, 0, 2970, "sc.coredeath");
			host->unlock("gen_destroyed");
		}
	}

	void killed(int64_t oid, bool native = false) {
		Actor *row = host->actor(oid);
		Dictionary s = st(oid);
		String vid = row->vid;
		if (vid == "sc.dropwall") {
			if (!is_nil(row->hp) && num(row->hp) <= 0 && s.has("open_at") && !is_nil(s["open_at"]) && now + 1e-9 >= num(s["open_at"])) {
				eprop(host, oid, "removetype", (int64_t)1);
				mark_killed(oid);
				retire(oid, "HITPOINTS", native);
			}
			return;
		}
		mark_killed(oid);
		if (vid == "sc.enginecore" || vid == "sc.core") {
			dead_core(oid, vid == "sc.enginecore");
		} else if (in(WORKERS, vid)) {
			Variant pickup = pget(s, "pickup");
			if (!is_nil(pickup) && states.has(pickup)) {
				st(pickup).erase("reserved");
			}
			book_place(oid, { row->pos[0] + 16 * 256, row->pos[1] + 64 * 256 });
			Array sites = worker_sites.is_empty() ? arr({ s["origin"] }) : worker_sites;
			Array point = sites[rng().choice_index(sites.size())];
			Dictionary props;
			Array keys = row->props.keys();
			for (int64_t i = 0; i < keys.size(); i++) {
				String k = keys[i];
				if (k != "xmp" && k != "ymp" && k != "move" && k != "animprops" && k != "pose") {
					props[k] = py::deepcopy(row->props[keys[i]]);
				}
			}
			props["hitpoints"] = elite_health(host, 200);
			retire(oid, "HITPOINTS", native);
			spawn(vid, num(point[0]), num(point[1]), 0, props);
		} else {
			guardian_defeated(oid);
			retire(oid, "HITPOINTS", native);
		}
	}

	bool feedback(const Dictionary &event) override {
		Variant victim = event.has("victim") ? event["victim"] : event.get("objid", (int64_t)0);
		int64_t oid = py::truthy(victim) ? py::to_int(victim) : 0;
		if (!owned.count(oid) && !retired.count(oid)) {
			return false;
		}
		if (retired.count(oid)) {
			return true;
		}
		Variant identity = event.has("event_id") ? event["event_id"] : event.get("seq", Variant());
		if (!is_nil(identity)) {
			auto key = std::make_tuple(py::utf8(py::to_str(event.get("kind", Variant()))), oid, py::utf8(py::to_str(identity)));
			if (seen.count(key)) {
				return true;
			}
			seen.insert(key);
		}
		Actor *row = host->actor(oid);
		if (row == nullptr) {
			return true;
		}
		now = host->room_time;
		Variant kind = event.get("kind", Variant());
		if (kind == Variant("interact")) {
			return interact(oid, host->player);
		}
		if (row->vid == "sc.dcore" || row->vid == "sc.denginecore") {
			return true;
		}
		if (row->vid == "sc.tshooter" && (kind == Variant("damage") || kind == Variant("destroy"))) {
			return true;
		}
		if (kind == Variant("damage")) {
			if (is_nil(row->hp) || py::truthy(row->props.get("invulnerable", Variant()))) {
				return true;
			}
			int64_t value = std::max((int64_t)0, py::to_int(event.get("value", (int64_t)0)));
			int64_t before = py::to_int(row->hp);
			if (row->vid == "sc.dropwall") {
				row->hp = before - value;
				Dictionary s = st(oid);
				s["damage"] = py::to_int(s["damage"]) + value;
			} else {
				row->hp = std::max((int64_t)0, before - value);
			}
			eprop(host, oid, "hitpoints", row->hp);
			if (row->vid == "sc.enginecore") {
				engine_damage(st(oid), (double)before, num(row->hp));
			}
			if (num(row->hp) <= 0) {
				killed(oid);
			}
		} else if (kind == Variant("destroy")) {
			Variant reason = event.get("reason", "INTERNAL");
			if ((py::eq(reason, (int64_t)2) || reason == Variant("HITPOINTS") || reason == Variant("hitpoints")) && !is_nil(row->hp)) {
				killed(oid, true);
			} else if (row->vid == "sc.enginefireseed") {
				plant_seed(oid, st(oid));
			} else if (row->vid == "sc.enginefire" || row->vid == "sc.vermin") {
				retire(oid, reason, true);
			}
		}
		return true;
	}

	void retire(int64_t oid, const Variant &reason = "INTERNAL", bool native = false) {
		Variant state = states.get(oid, Variant());
		states.erase(oid);
		Actor *row = host->actor(oid);
		Variant parent;
		if (state.get_type() == Variant::DICTIONARY && ((Dictionary)state)["vid"] == Variant("sc.tshot")) {
			Dictionary s = state;
			parent = s.has("owner") ? s["owner"] : (row != nullptr && row->has_creator ? Variant(row->creator) : Variant());
		}
		tracks.pop(oid);
		// efb_run/abilities.Ownership.retire
		if (!retired.count(oid)) {
			retired.insert(oid);
			owned.erase(oid);
			if (row != nullptr && is_terrain(*row)) {
				geometry_changed(host);
			}
			host->retire(oid, reason, native);
		}
		if (!is_nil(parent) && states.has(parent) && st(parent)["vid"] == Variant("sc.tshooter")) {
			now = host->room_time;
			tshooter_child(parent, st(parent));
		}
	}

	bool expire(int64_t oid) override {
		if (!owned.count(oid)) {
			return false;
		}
		Actor *row = host->actor(oid);
		if (row != nullptr && row->vid == "sc.enginefireseed") {
			plant_seed(oid, st(oid));
		} else if (row != nullptr && (row->vid == "sc.enginefire" || row->vid == "sc.enginefireub")) {
			retire(oid, "LIFETIME");
		} else {
			host->lifetimes.pop(oid);
		}
		return true;
	}

	Dictionary status() override {
		Dictionary inventory;
		Array keys = states.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Actor *row = host->actor(keys[i]);
			if (row == nullptr) {
				continue;
			}
			inventory[row->vid] = py::to_int(inventory.get(row->vid, (int64_t)0)) + 1;
		}
		return dict({ { "objects", (int64_t)states.size() }, { "movingPlatforms", (int64_t)tracks.size() }, { "inventory", inventory },
				{ "chestGuardian", guardian }, { "mledgeBoundsFit", mledge_bounds },
				{ "evidence", "D native fields/actions; USER progression and damage gates; configurable FIT decisions" },
				{ "fit", config.duplicate(false) } });
	}

	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		Array lists;
		Array o, r, sk, tk, ws;
		for (int64_t v : owned) {
			o.push_back(v);
		}
		for (int64_t v : retired) {
			r.push_back(v);
		}
		for (auto &k : seen) {
			sk.push_back(arr({ py::str(std::get<0>(k)), std::get<1>(k), py::str(std::get<2>(k)) }));
		}
		Dictionary track_keys;
		for (int64_t k : tracks.order) {
			track_keys[k] = true;
		}
		for (const Variant &v : { Variant(o), Variant(r), Variant(sk), Variant(states), Variant(track_keys), Variant(pending), Variant(config),
					 Variant(deltas), Variant(worker_sites), mledge_bounds, mledge_stream, Variant(mledge_hold) }) {
			terrain_visit(v, terrain, out);
		}
	}
};

std::unique_ptr<Controller> make_mechanics(ActorSession *host) { return std::make_unique<ScMechanics>(host); }

static ScMechanics *mech(ActorSession *host) { return static_cast<ScMechanics *>(host->mechanics.get()); }
Dictionary platform_deltas(ActorSession *host) { return host->mechanics ? mech(host)->deltas : Dictionary(); }
void mechanics_pre_physics(ActorSession *host, double dt) {
	if (host->mechanics) {
		mech(host)->pre_physics(dt);
	}
}
void mechanics_guardian_defeated(ActorSession *host, const Variant &oid) {
	if (host->mechanics) {
		mech(host)->guardian_defeated(oid);
	}
}
bool mechanics_tracks(ActorSession *host, int64_t oid) { return host->mechanics && mech(host)->tracks.has(oid); }
void mechanics_resume(ActorSession *host, double elapsed) { mech(host)->resume(elapsed); }
void mechanics_mark_killed(ActorSession *host, int64_t oid) {
	if (host->mechanics) {
		mech(host)->mark_killed(oid);
	} else if (Actor *row = host->actor(oid)) {
		row->tags["_sc_killed"] = true;
	}
}
bool mechanics_retire_transient(ActorSession *host, int64_t oid) {
	ScMechanics *m = mech(host);
	if (!m->owned.count(oid)) {
		return false;
	}
	m->retire(oid, "INTERNAL", true);
	return true;
}

} // namespace rooms
} // namespace sc
} // namespace fullrun
