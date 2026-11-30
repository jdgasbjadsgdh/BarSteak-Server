// The Star Cathedral's creatures in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/sc_run/enemies.py ScEnemies, abilities.py ScProjectiles and
// monks.position, with the room factory (ScRunLiveSession.create_runtime's
// ActorSession over ScEnemies / ScMechanics / ScPresentation). Same draws, same
// order, same wire.

#include "fullrun_sc_rooms.h"

#include "fullrun_sc_live.h"

namespace fullrun {
namespace sc {
namespace rooms {

namespace {

const std::vector<std::string> GHOSTS = { "sc.scout", "sc.bomber", "sc.sniper", "sc.assassin", "sc.titan" };
const std::set<std::string> GROUND = { "sc.skeleton", "sc.golem", "sc.egolem", "sc.tank", "sc.titan" };
const std::set<std::string> BODIES = { "sc.skeleton", "sc.golem", "sc.egolem", "sc.tank", "sc.titan", "sc.scout", "sc.bomber", "sc.sniper",
	"sc.assassin", "sc.flytank", "sc.monk", "sc.hunter", "sc.eassassin" };
const std::set<std::string> SHOTS = { "sc.shard", "sc.sliver", "sc.sliverx", "sc.burst", "sc.golemb", "sc.golemw", "sc.wraith" };
bool in(const std::set<std::string> &s, const Variant &v) { return v.get_type() == Variant::STRING && s.count(py::utf8(v)) > 0; }
bool is_ghost(const Variant &v) { return v.get_type() == Variant::STRING && std::find(GHOSTS.begin(), GHOSTS.end(), py::utf8(v)) != GHOSTS.end(); }
int64_t vitals(const String &vid) {
	if (vid == "sc.skeleton") {
		return 1000;
	}
	if (vid == "sc.golem") {
		return 5000;
	}
	if (vid == "sc.egolem") {
		return 10000;
	}
	if (vid == "sc.tank" || vid == "sc.monk") {
		return 3000;
	}
	if (vid == "sc.flytank" || vid == "sc.titan") {
		return 2000;
	}
	return 750;
}
bool has_vital(const String &vid) {
	return vid == "sc.skeleton" || vid == "sc.golem" || vid == "sc.egolem" || vid == "sc.tank" || vid == "sc.flytank" || vid == "sc.monk" ||
			vid == "sc.titan" || is_ghost(vid);
}

Dictionary species_defaults() {
	Dictionary d;
	d["sc.skeleton"] = dict({ { "wake_px", 1600. }, { "acquire_px", 960. }, { "release_px", 1500. }, { "scan_s", .45 }, { "speed", 14000. * 1000 / 256 },
			{ "attack_px", 170. } });
	d["sc.golem"] = dict({ { "wake_px", 475. }, { "wake_metric", "body" }, { "acquire_px", 1200. }, { "release_px", 1700. }, { "scan_s", .55 },
			{ "speed", 7000. * 1000 / 256 }, { "attack_px", 475. }, { "attack_metric", "body" } });
	d["sc.tank"] = dict({ { "wake_px", 1600. }, { "acquire_px", 1200. }, { "release_px", 1700. }, { "scan_s", .5 }, { "speed", 10000. * 1000 / 256 },
			{ "attack_px", 1150. } });
	d["sc.flytank"] = dict({ { "wake_px", 1600. }, { "acquire_px", 900. }, { "release_px", 1300. }, { "scan_s", .6 }, { "speed", 32000. }, { "attack_px", 800. } });
	d["sc.hunter"] = dict({ { "wake_px", 1600. }, { "wake_shape", "box" }, { "acquire_px", 1600. }, { "acquire_shape", "box" }, { "release_px", 2400. },
			{ "scan_s", .4 }, { "speed", 118000. }, { "attack_px", 150. } });
	d["sc.monk"] = dict({ { "wake_px", 900. }, { "acquire_px", 1000. }, { "release_px", 1500. }, { "scan_s", .65 }, { "speed", 70000. }, { "attack_px", 900. } });
	d["sc.scout"] = dict({ { "wake_px", 1500. }, { "acquire_px", 900. }, { "release_px", 1500. }, { "scan_s", .5 }, { "speed", 30000. }, { "attack_px", 900. } });
	return d;
}

Dictionary fit_defaults() {
	Dictionary d;
	d["respawn_s"] = 120.;
	d["gravity"] = 200000.;
	d["skeleton_jump_v"] = 181000.;
	d["skeleton_gravity"] = 340000.;
	d["skeleton_jump_max_v"] = 350000.;
	d["skeleton_jump_clearance_px"] = 32.;
	d["skeleton_platform_wait_s"] = .15;
	d["titan_jump_v"] = 125000.;
	d["golem_jump_v"] = 90000.;
	d["golem_gravity"] = 200000.;
	d["golem_close_px"] = 450.;
	d["golem_jump_weight"] = .5;
	d["golem_restitution"] = .8;
	d["hunter_manifest_px"] = 160.;
	d["hunter_acceleration"] = 80000.;
	d["urn_step_s"] = .2;
	d["urn_birth_offset_px"] = arr({ 1., -18. });
	d["urn_emit_s"] = .105;
	d["manifest_s"] = .83;
	d["titan_manifest_s"] = 1.62;
	d["skeleton_thrust_cooldown"] = .605;
	d["skeleton_cleave_cooldown"] = .8;
	d["skeleton_variant_policy"] = "object_id_fit";
	d["patrol_px"] = 240.;
	d["patrol_leg_s"] = 1.1;
	d["steer_leg_s"] = arr({ .45, 1.0 });
	d["assassin_visible_s"] = 1.5;
	d["assassin_initial_wait_s"] = .1;
	d["assassin_ghost_wait_s"] = .325;
	d["assassin_pause_s"] = .78;
	d["assassin_ghost_speed"] = 2200. * 256;
	d["assassin_ghost_min_step_s"] = .264;
	d["assassin_manifest_px"] = 160.;
	d["ghost_form_weights"] = dict({ { "sc.titan", 15. }, { "sc.scout", 33.5 }, { "sc.bomber", 33.5 }, { "sc.sniper", 33.5 }, { "sc.assassin", 33.5 } });
	d["burst_axis_mp_s"] = arr({ (int64_t)-16000, (int64_t)15000 });
	d["shard_gravity"] = 156000.;
	d["monk_interval_s"] = 0.;
	d["monk_prepare_s"] = 4.;
	d["monk_refill_s"] = 1.92;
	d["monk_orb_interval_s"] = .25;
	d["monk_radius_bias_px"] = 10.;
	d["monk_radius_px"] = 200.;
	d["monk_radial_rate"] = 1.;
	d["monk_angular_rate"] = 10. / 7.;
	d["monk_mode_choices"] = arr({ "sequential", "radial", "focused" });
	d["laser_segment_px"] = 32.;
	d["laser_range_px"] = 1600.;
	d["laser_max_segments"] = (int64_t)50;
	d["laser_draw_z"] = (int64_t)-128;
	d["fly_acceleration"] = 50000.;
	d["scout_dive_acceleration"] = 350000.;
	d["scout_dive_speed"] = 175000.;
	d["scout_dive_s"] = 3.;
	d["scout_cooldown_s"] = arr({ 2.2, 3.4 });
	d["scout_min_drop_px"] = 32.;
	d["scout_recover_s"] = 1.;
	d["scout_recover_speed"] = 60000.;
	d["scout_recover_acceleration"] = 120000.;
	d["scout_blocked_retry_s"] = .55;
	d["scout_max_retries"] = (int64_t)2;
	d["skeleton_melee_vertical_px"] = 110.;
	d["flytank_hover_span_px"] = 180.;
	d["golem_stand_px"] = 520.;
	d["golem_stand_scale"] = .25;
	d["golem_wave_gravity"] = 180000.;
	d["wraith_interval_s"] = arr({ .5, .85 });
	d["wraith_initial_delay_s"] = .1;
	d["wraith_life_s"] = 7.5;
	return d;
}

// monks.position
std::array<double, 2> monk_position(Array home, double elapsed, double heading, double bias, double radius, double radial_rate, double angular_rate) {
	if (elapsed <= 0) {
		return { num(home[0]), num(home[1]) };
	}
	double phase = radius ? std::asin(-bias / radius) : 0.;
	double r = bias + radius * std::sin(elapsed * radial_rate + phase);
	double angle = heading + elapsed * angular_rate;
	return { std::trunc(num(home[0]) / 256 + r * std::cos(angle)) * 256, std::trunc(num(home[1]) / 256 + r * std::sin(angle)) * 256 };
}

std::string tok(double now) { return py::float_repr(now); }

} // namespace

// --------------------------------------------------------------- projectiles

class ScProjectiles {
public:
	ActorSession *host;
	Dictionary *fit;
	Dictionary shots;

	ScProjectiles(ActorSession *p_host, Dictionary *p_fit) : host(p_host), fit(p_fit) {}

	static std::array<int64_t, 2> wire_velocity(int64_t x, int64_t y) { return { (x >> 8) * 1000, (y >> 8) * 1000 }; }
	Dictionary shot(int64_t oid) { return shots[oid]; }
	bool has(int64_t oid) const { return shots.has(oid); }

	int64_t adopt(int64_t oid, const Variant &owner = Variant(), std::optional<std::array<Variant, 2>> velocity = std::nullopt, double gravity = 0.,
			bool bounce = false, const Variant &orbit = Variant()) {
		Actor *row = host->actor(oid);
		Dictionary m = py::truthy(row->props.get("move", Variant())) ? (Dictionary)py::deepcopy(row->props["move"]) : Dictionary();
		Dictionary v = pget(m, "vel", Dictionary());
		Variant vx, vy;
		if (velocity) {
			vx = (*velocity)[0];
			vy = (*velocity)[1];
		} else {
			auto w = wire_velocity(py::to_int(pget(v, "xvel", (int64_t)0)), py::to_int(pget(v, "yvel", (int64_t)0)));
			vx = w[0];
			vy = w[1];
		}
		double born = host->room_time;
		bool native_wraith = row->vid == "sc.wraith" && py::truthy(pget(m, "sin"));
		// esc_run: every shot flies 1.2x as fast (ELITE_SPEED); an orbit's
		// speed comes on its release, a native wraith's from its own motion
		if (elite_run(host) && is_nil(orbit) && !native_wraith) {
			vx = elite_speed(host, num(vx));
			vy = elite_speed(host, num(vy));
		}
		if (!is_nil(orbit) || native_wraith) {
			born = (double)row->wire_born_ms / 1000.;
		}
		Variant own = py::truthy(owner) ? owner : Variant(row->has_creator ? row->creator : (int64_t)0);
		Dictionary s = dict({ { "vid", row->vid }, { "owner", own }, { "vx", vx }, { "vy", vy }, { "gravity", gravity }, { "bounce", bounce },
				{ "orbit", orbit }, { "orbit_model", !is_nil(orbit) ? py::deepcopy(pget(m, "elliptical")) : Variant() }, { "born", born },
				{ "origin", pos_of(*row) }, { "native", py::truthy(pget(m, "sin")) ? Variant(m) : Variant() },
				{ "expiry", !is_nil(orbit) ? INF : host->room_time + (py::truthy(row->props.get("lifetime", Variant())) ? num(row->props["lifetime"]) : 8000.) / 1000 } });
		shots[oid] = s;
		row->tags["_sc_projectile"] = true;
		if (!native_wraith) {
			stop_motion(host, oid);
		}
		return oid;
	}

	std::optional<std::array<double, 2>> orbit_point(int64_t oid) {
		if (!shots.has(oid)) {
			return std::nullopt;
		}
		Dictionary s = shots[oid];
		if (is_nil(s["orbit"])) {
			return std::nullopt;
		}
		Actor *parent = host->actor(py::to_int(s["owner"]));
		if (parent == nullptr) {
			return std::nullopt;
		}
		Variant mv = pget(s, "orbit_model");
		if (py::truthy(mv)) {
			Dictionary model = mv;
			double elapsed = (host->room_time - num(s["born"])) * 1000 + pnum(model, "pos", 0);
			double phase = elapsed * 2 * PI / std::max(1., pnum(model, "period", 2000));
			double angle = radians(pnum(model, "angle", 0));
			double ra = pnum(model, "radiusamp", 20480);
			double a = ra * std::cos(phase);
			double b = (model.has("radiusbmp") ? num(model["radiusbmp"]) : ra) * std::sin(phase);
			return std::array<double, 2>{ parent->pos[0] + pnum(model, "xmp", 5120) + a * std::cos(angle) - b * std::sin(angle),
				parent->pos[1] + pnum(model, "ymp", 9216) + a * std::sin(angle) + b * std::cos(angle) };
		}
		double phase = num(s["orbit"]) + host->room_time * PI;
		return std::array<double, 2>{ parent->pos[0] + 5120 + 20480 * std::cos(phase), parent->pos[1] + 9216 + 20480 * std::sin(phase) };
	}

	void resume_orbits() {
		Array keys = shots.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			auto point = orbit_point(keys[i]);
			if (point) {
				place(host, keys[i], (*point)[0], (*point)[1]);
			}
		}
	}

	int64_t spawn(const String &vid, double px, double py_, double vx, double vy, int64_t owner, double gravity = 0., bool bounce = false,
			Dictionary changes = Dictionary(), std::optional<int64_t> creator = std::nullopt) {
		changes = changes.duplicate(false);
		changes["move"] = zero_move();
		if (!(vx == 0. && vy == 0.) && !changes.has("facing")) {
			changes["facing"] = py::mod(py::round(degrees(std::atan2(vy, vx))), (int64_t)360);
		}
		int64_t oid = host->create(vid, px, py_, creator ? *creator : owner, changes);
		adopt(oid, owner, std::array<Variant, 2>{ vx, vy }, gravity, bounce);
		presentation_of(host)->projectile_created(oid, vid);
		return oid;
	}

	int64_t spawn_sinusoid(const String &vid, Array point, Dictionary parameters, int64_t owner = 0, std::optional<double> lifetime_s = std::nullopt) {
		Dictionary sin = parameters.duplicate(false);
		sin["xmp"] = py::round(num(point[0]));
		sin["ymp"] = py::round(num(point[1]));
		sin["pos"] = (int64_t)0;
		int64_t oid = host->create(vid, num(point[0]), num(point[1]), owner, dict({ { "move", dict({ { "sin", sin } }) }, { "facing", parameters["angle"] } }));
		adopt(oid, owner);
		if (lifetime_s) {
			shot(oid)["local_cleanup_at"] = host->room_time + *lifetime_s;
		}
		presentation_of(host)->projectile_created(oid, vid);
		return oid;
	}

	void retire(int64_t oid, const Variant &reason = "INTERNAL", bool native = false) {
		Variant s = shots.get(oid, Variant());
		shots.erase(oid);
		Actor *row = host->actor(oid);
		if (is_nil(s) || row == nullptr) {
			return;
		}
		Dictionary sd = s;
		// USER-REQUESTED 2026-11-18: "the split bullets shuoldnt leave residue if
		// they hit an ironclad shield": a shield's removal (SHIELD, 3) leaves no
		// sc.sliverx; a player or terrain still do (r4 burst it on all three).
		bool sliver_hit = reason == Variant("BLOCKED") || reason == Variant("DAMAGES") ||
				(reason.get_type() == Variant::INT && ((int64_t)reason == 4 || (int64_t)reason == 5));
		if (sd["vid"] == Variant("sc.sliver") && sliver_hit) {
			Dictionary p = host->template_props("sc.sliverx");
			auto c = center(*row);
			int64_t child = spawn("sc.sliverx", c[0] - num(p["wmp"]) / 2, c[1] - num(p["hmp"]) / 2, 0., 0., oid);
			host->created_at_end(child);
		}
		host->retire(oid, reason, native);
	}

	bool feedback(const Dictionary &event) {
		Variant victim = event.has("victim") ? event["victim"] : event.get("objid", (int64_t)0);
		int64_t oid = py::truthy(victim) ? py::to_int(victim) : 0;
		if (!shots.has(oid)) {
			return false;
		}
		Variant kind = event.get("kind", Variant());
		if (kind == Variant("destroy")) {
			retire(oid, event.get("reason", "INTERNAL"), true);
		} else if (kind == Variant("damage")) {
			Actor *row = host->actor(oid);
			if (row != nullptr && !is_nil(row->hp) && !py::truthy(row->props.get("invulnerable", Variant()))) {
				row->hp = std::max((int64_t)0, py::to_int(row->hp) - std::max((int64_t)0, py::to_int(event.get("value", (int64_t)0))));
				prop(host, oid, "hitpoints", row->hp);
				if (py::to_int(row->hp) == 0) {
					retire(oid, "HITPOINTS");
				}
			}
		}
		return true;
	}
	bool expire(int64_t oid) {
		if (!shots.has(oid)) {
			return false;
		}
		retire(oid, "LIFETIME");
		return true;
	}
	bool expire_due(int64_t oid) {
		if (!shots.has(oid)) {
			return false;
		}
		Dictionary s = shots[oid];
		int due = host->wire_lifetime_due(oid);
		Variant reason;
		if (due == 1) {
			reason = "LIFETIME";
		} else if (host->room_time >= pnum(s, "local_cleanup_at", INF)) {
			reason = "INTERNAL";
		} else if (due == -1 && host->room_time >= num(s["expiry"])) {
			reason = "LIFETIME";
		} else {
			return false;
		}
		retire(oid, reason);
		return true;
	}

	void step(double dt, const Terrain &terrain) {
		double now = host->room_time;
		Array keys = shots.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			int64_t oid = keys[i];
			if (!shots.has(oid)) {
				continue;
			}
			Dictionary s = shots[oid];
			Actor *row = host->actor(oid);
			if (row == nullptr) {
				shots.erase(oid);
				continue;
			}
			if (expire_due(oid)) {
				continue;
			}
			if (!is_nil(s["orbit"])) {
				auto point = orbit_point(oid);
				if (!point) {
					retire(oid);
					continue;
				}
				move(host, oid, (*point)[0], (*point)[1], dt);
				continue;
			}
			if (num(s["born"]) >= now - 1e-9) {
				continue;
			}
			int64_t owner = py::truthy(s["owner"]) ? py::to_int(s["owner"]) : 0;
			Box b = rect(*row);
			std::array<double, 2> end;
			std::optional<std::pair<double, int64_t>> hit;
			if (s["vid"] == Variant("sc.golemw")) {
				auto wave = ground_wave(terrain, oid, b, num(s["vx"]), dt);
				if (!wave.second) {
					retire(oid, "INTERNAL");
				} else {
					move(host, oid, wave.first[0], wave.first[1], dt);
				}
				continue;
			}
			if (py::truthy(s["native"])) {
				std::array<double, 2> origin{ num(((Array)s["origin"])[0]), num(((Array)s["origin"])[1]) };
				auto point = sinusoid(s["native"], origin, now - num(s["born"]));
				if (s["vid"] == Variant("sc.wraith")) {
					row->vel[0] = dt ? (point[0] - row->pos[0]) / dt : 0.;
					row->vel[1] = dt ? (point[1] - row->pos[1]) / dt : 0.;
					row->pos[0] = point[0];
					row->pos[1] = point[1];
					row->pos_int[0] = row->pos_int[1] = false;
					continue;
				} else if (!py::truthy(row->props.get("blocktype", Variant()))) {
					end = point;
				} else {
					auto f = flight(terrain, oid, b, (point[0] - row->pos[0]) / dt, (point[1] - row->pos[1]) / dt, dt, { owner });
					end = f.first;
					hit = f.second;
				}
			} else if (s["vid"] == Variant("sc.shard")) {
				Box body = b;
				if (py::truthy(pget(s, "grounded"))) {
					Dictionary deltas = platform_deltas(host);
					Variant support = pget(s, "support");
					if (!is_nil(support) && deltas.has(support)) {
						Array d = deltas[support];
						Array old = d[0], nw = d[1];
						body.x = row->pos[0] + num(nw[0]) - num(old[0]);
						body.y = row->pos[1] + num(nw[1]) - num(old[1]);
					}
				}
				end = ground(terrain, oid, body, s, dt, num(s["vx"]), num(s["gravity"]), false, INF);
				prop(host, oid, "pose", py::truthy(pget(s, "grounded")) ? (int64_t)5 : (int64_t)1);
			} else if (py::truthy(s["bounce"])) {
				double oldvy = num(s["vy"]);
				Terrain solids = terrain;
				Actor *owner_row = host->actor(owner);
				if (owner_row != nullptr) {
					Box ob = rect(*owner_row);
					if (b.x < ob.x + ob.w && b.x + b.w > ob.x && b.y < ob.y + ob.h && b.y + b.h > ob.y) {
						solids.clear();
						for (auto &t : terrain) {
							if (t.oid != owner) {
								solids.push_back(t);
							}
						}
					}
				}
				end = ground(solids, oid, b, s, dt, num(s["vx"]), num(s["gravity"]));
				double restitution = num((*fit)["golem_restitution"]);
				if (py::truthy(pget(s, "grounded")) && oldvy > 0) {
					s["vy"] = -std::max(25000., oldvy * restitution);
					s["grounded"] = false;
					prop(host, oid, "pose", (int64_t)3);
				}
				if (py::truthy(pget(s, "blocked"))) {
					s["vx"] = num(s["vx"]) * -restitution;
				}
			} else {
				double vx = num(s["vx"]), vy = num(s["vy"]) + .5 * num(s["gravity"]) * dt;
				s["vy"] = num(s["vy"]) + num(s["gravity"]) * dt;
				if (!py::truthy(row->props.get("blocktype", Variant()))) {
					end = { row->pos[0] + vx * dt, row->pos[1] + vy * dt };
				} else {
					auto f = flight(terrain, oid, b, vx, vy, dt, { owner });
					end = f.first;
					hit = f.second;
				}
			}
			move(host, oid, end[0], end[1], dt);
			if (hit) {
				retire(oid, "BLOCKED");
			}
		}
	}
};

// --------------------------------------------------------------- enemies

class ScEnemies : public Controller {
public:
	ActorSession *host;
	Dictionary fit, policies;
	Dictionary units, urns;
	Array pending, respawns;
	std::set<int64_t> owned, retired, effects;
	std::set<std::tuple<std::string, int64_t, std::string>> seen;
	double now;
	ScProjectiles projectiles;
	Dictionary counts;
	Terrain terrain;
	Dictionary urn_counts;
	Variant guardian_id;
	bool guardian_rewarded = false;
	Array emitters;
	Array manifest_choices;

	explicit ScEnemies(ActorSession *p_host) : host(p_host), now(p_host->room_time), projectiles(p_host, &fit) {
		Dictionary metadata = host->recipe.get("metadata", Dictionary());
		Dictionary overrides = py::truthy(pget(metadata, "sc_enemy_fit")) ? (Dictionary)py::deepcopy(metadata["sc_enemy_fit"]) : Dictionary();
		Dictionary species = pget(overrides, "species", Dictionary());
		overrides.erase("species");
		fit = fit_defaults();
		Array ok = overrides.keys();
		for (int64_t i = 0; i < ok.size(); i++) {
			fit[ok[i]] = overrides[ok[i]];
		}
		policies = species_defaults();
		Array sk = species.keys();
		for (int64_t i = 0; i < sk.size(); i++) {
			if (!policies.has(sk[i])) {
				policies[sk[i]] = Dictionary();
			}
			Dictionary target = policies[sk[i]], values = species[sk[i]];
			Array vk = values.keys();
			for (int64_t j = 0; j < vk.size(); j++) {
				target[vk[j]] = values[vk[j]];
			}
		}
		if (elite_run(host)) {
			// esc_run: every species' pace and the fliers' speeds (ELITE_SPEED)
			Array pk = policies.keys();
			for (int64_t i = 0; i < pk.size(); i++) {
				Dictionary p = policies[pk[i]];
				if (p.has("speed")) {
					p["speed"] = num(p["speed"]) * ELITE_SPEED;
				}
			}
			// (the monks' orbit rates; shots, bursts included, in ScProjectiles::adopt)
			for (const char *key : { "hunter_acceleration", "assassin_ghost_speed", "fly_acceleration", "scout_dive_acceleration", "scout_dive_speed",
						 "scout_recover_speed", "scout_recover_acceleration", "monk_radial_rate", "monk_angular_rate" }) {
				fit[key] = num(fit[key]) * ELITE_SPEED;
			}
		}
		urn_counts = py::truthy(pget(metadata, "sc_surn_counts")) ? (Dictionary)metadata["sc_surn_counts"] : Dictionary();
		guardian_id = pget(metadata, "chest_guardian");
		Array profiles = pget(metadata, "sc_wraith_emitters", Array());
		for (int64_t i = 0; i < profiles.size(); i++) {
			Dictionary profile = py::deepcopy(profiles[i]);
			Variant interval = profile.has("interval_s") ? profile["interval_s"] : fit["wraith_interval_s"];
			emitters.push_back(dict({ { "profile", profile }, { "interval", interval }, { "next", now + num(fit["wraith_initial_delay_s"]) } }));
		}
		Variant forms = pget(metadata, "sc_ghost_forms");
		if (py::truthy(forms)) {
			manifest_choices = forms;
		} else {
			for (auto &g : GHOSTS) {
				manifest_choices.push_back(py::str(g));
			}
		}
	}

	PyRandom &rng() { return host->rng; }
	double f(const char *k) { return num(fit[k]); }
	void count(const char *key) { counts[key] = py::to_int(counts.get(key, (int64_t)0)) + 1; }
	Dictionary unit(int64_t oid) { return units[oid]; }

	Dictionary policy(String vid) {
		if (vid == "sc.egolem") {
			vid = "sc.golem";
		}
		// (the ghosts' drift: their pace, elite in esc_run like the policies')
		Dictionary out = dict({ { "wake_px", 1500. }, { "acquire_px", 900. }, { "release_px", 1500. }, { "scan_s", .5 }, { "speed", elite_speed(host, 30000.) },
				{ "attack_px", 800. } });
		Dictionary p = policies.has(vid) ? (Dictionary)policies[vid] : Dictionary();
		Array keys = p.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			out[keys[i]] = p[keys[i]];
		}
		return out;
	}

	void own(int64_t oid) {
		owned.insert(oid);
		host->actor(oid)->tags["_sc_enemy"] = true;
	}

	// ----------------------------------------------------------- birth

	void prepare() override {
		std::vector<int64_t> ids(host->actors.order);
		for (int64_t oid : ids) {
			Actor *row = host->actor(oid);
			if (row != nullptr && row->vid == "sc.surn") {
				add_actor(oid);
			}
		}
		for (int64_t oid : ids) {
			add_actor(oid);
		}
		Array keys = units.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			if (units.has(keys[i]) && unit(keys[i])["vid"] == Variant("sc.monk")) {
				find_orbs(keys[i]);
			}
		}
	}

	bool add_actor(int64_t oid) override {
		Actor *row = host->actor(oid);
		if (row == nullptr || row->dead || retired.count(oid)) {
			return false;
		}
		if (owned.count(oid) || projectiles.has(oid)) {
			return true;
		}
		String vid = row->vid;
		Dictionary p = row->props;
		Dictionary move_d = py::truthy(p.get("move", Variant())) ? (Dictionary)p["move"] : Dictionary();
		if (in(SHOTS, vid)) {
			double gravity = vid == "sc.shard" ? f("shard_gravity") : vid == "sc.golemb" ? 200000. : 0.;
			projectiles.adopt(oid, Variant(), std::nullopt, gravity, vid == "sc.golemb");
			return true;
		}
		if (vid == "sc.aim" || vid == "sc.aimend") {
			own(oid);
			effects.insert(oid);
			return true;
		}
		if (vid == "sc.monkb") {
			Dictionary rel = pget(move_d, "relativeto", Dictionary());
			Variant owner = rel.has("objid") ? rel["objid"] : Variant(row->has_creator ? row->creator : (int64_t)0);
			Variant elliptical = pget(move_d, "elliptical");
			Variant phase;
			if (py::truthy(elliptical)) {
				Dictionary e = elliptical;
				phase = 2 * PI * pnum(e, "pos", 0) / std::max(1., pnum(e, "period", 2000)) - now * PI;
			}
			projectiles.adopt(oid, owner, std::nullopt, 0., false, phase);
			return true;
		}
		if (vid == "sc.surn") {
			own(oid);
			Variant c = urn_counts.has(String::num_int64(oid)) ? urn_counts[String::num_int64(oid)] : urn_counts.get(oid, (int64_t)3);
			urns[oid] = dict({ { "count", c }, { "slots", Dictionary() }, { "due", Dictionary() }, { "next", now }, { "active", false },
					{ "native", py::deepcopy(move_d) }, { "origin", pos_of(*row) } });
			stop_motion(host, oid);
			return true;
		}
		if (!in(BODIES, vid)) {
			return false;
		}
		own(oid);
		int64_t direction = py::eq(p.get("facing", (int64_t)0), (int64_t)180) ? -1 : 1;
		String family = vid == "sc.eassassin" ? String("sc.assassin") : vid;
		Dictionary u = dict({ { "vid", family }, { "active", false }, { "phase", "dormant" }, { "home", pos_of(*row) }, { "direction", direction },
				{ "target", Variant() }, { "target_point", Variant() }, { "scan", now }, { "next", now + .1 }, { "busy", 0. }, { "lock", 0. },
				{ "patrol_until", now + f("patrol_leg_s") }, { "vx", 0. }, { "vy", 0. }, { "grounded", false }, { "support", Variant() },
				{ "initial", py::deepcopy(p) }, { "saved_hp", row->hp }, { "orbs", Array() }, { "guardian", py::eq(oid, guardian_id) && !is_nil(guardian_id) } });
		units[oid] = u;
		Dictionary metadata = host->recipe.get("metadata", Dictionary());
		if (family == "sc.skeleton") {
			Variant variant = pget(p, "_sc_skeleton_variant");
			Dictionary configured = pget(metadata, "sc_skeleton_variants", Dictionary());
			if (configured.has(String::num_int64(oid))) {
				variant = configured[String::num_int64(oid)];
			} else if (configured.has(oid)) {
				variant = configured[oid];
			}
			if (variant != Variant("cleave") && variant != Variant("thrust")) {
				int64_t fit_id = oid;
				bool object_fit = fit["skeleton_variant_policy"] == Variant("object_id_fit");
				if (object_fit) {
					Dictionary sources = pget(metadata, "sc_skeleton_source_ids", Dictionary());
					Variant s = sources.has(String::num_int64(oid)) ? sources[String::num_int64(oid)] : sources.get(oid, oid);
					fit_id = py::to_int(s);
				}
				variant = object_fit && py::mod(fit_id, (int64_t)4) == 0 ? "cleave" : "thrust";
			}
			u["variant"] = variant;
		}
		if (family == "sc.hunter") {
			u["ready"] = now;
		}
		if (is_ghost(family) && is_nil(row->hp) && vid != "sc.eassassin") {
			manifest_begin(oid, u);
		} else if (vid == "sc.eassassin") {
			u["active"] = true;
			u["phase"] = "ghost";
			u["saved_hp"] = elite_health(host, 750);
			u["ghost_moves"] = (int64_t)0;
			u["ghost_at"] = now + f("assassin_ghost_wait_s");
		}
		attach_explicit_lineage(oid, row->has_creator ? row->creator : 0);
		double w = row->w(), h = row->h();
		if (family != "sc.hunter" && !clear(host, { row->pos[0], row->pos[1], w, h }, { oid })) {
			for (int radius : { 16, 32, 48, 64, 96, 128, 192 }) {
				std::optional<std::array<double, 2>> spot;
				for (int step = 0; step < 360; step += 45) {
					double px = row->pos[0] + std::cos(radians(step)) * radius * 256, py_ = row->pos[1] + std::sin(radians(step)) * radius * 256;
					if (clear(host, { px, py_, w, h }, { oid })) {
						spot = std::array<double, 2>{ px, py_ };
						break;
					}
				}
				if (spot) {
					place(host, oid, (*spot)[0], (*spot)[1]);
					u["home"] = pt((*spot)[0], (*spot)[1]);
					break;
				}
			}
		}
		stop_motion(host, oid);
		if (family == "sc.skeleton" || family == "sc.tank" || family == "sc.golem" || family == "sc.egolem") {
			auto support = supporting_surface(rect(*row));
			if (support) {
				u["grounded"] = true;
				u["support"] = support->first;
				u["vy"] = 0.;
				Actor *platform = host->actor(support->first);
				Array home = u["home"];
				u["home_support"] = support->first;
				Array off;
				for (int axis = 0; axis < 2; axis++) {
					Variant pv = pos_value(*platform, axis);
					if (home[axis].get_type() == Variant::INT && pv.get_type() == Variant::INT) {
						off.push_back((int64_t)home[axis] - (int64_t)pv);
					} else {
						off.push_back(num(home[axis]) - num(pv));
					}
				}
				u["home_offset"] = off;
				if (family == "sc.tank") {
					u["patrol_support"] = support->first;
					u["patrol_surfaces"] = arr({ support->first });
				}
			}
		}
		return true;
	}

	std::optional<std::pair<int64_t, double>> supporting_surface(Box b, const Terrain *given = nullptr, double tolerance = 2.) {
		Terrain own_terrain;
		if (given == nullptr) {
			own_terrain = geometry(host);
			given = &own_terrain;
		}
		std::optional<std::tuple<double, int64_t, double>> best;
		for (const TRow &t : *given) {
			// the surface test first: the body/shot test converts the vid to
			// UTF-8 for every row, and both must pass (same result)
			auto top = top_of(t, b.x, b.w);
			if (!top || !(std::fabs(*top - b.y - b.h) <= tolerance)) {
				continue;
			}
			Actor *a = host->actor(t.oid);
			if (a != nullptr && (in(BODIES, a->vid) || in(SHOTS, a->vid))) {
				continue;
			}
			{
				double overlap = std::min(b.x + b.w, t.x + t.w) - std::max(b.x, t.x);
				std::tuple<double, int64_t, double> c{ -overlap, t.oid, *top };
				if (!best || c < *best) {
					best = c;
				}
			}
		}
		if (!best) {
			return std::nullopt;
		}
		return std::make_pair(std::get<1>(*best), std::get<2>(*best));
	}

	void attach_explicit_lineage(int64_t oid, int64_t creator) {
		if (!urns.has(creator)) {
			return;
		}
		Dictionary urn = urns[creator];
		Dictionary slots = urn["slots"];
		Variant reserved = host->actor(oid)->tag("_sc_reserved_slot");
		Variant slot = reserved;
		if (is_nil(slot)) {
			for (int64_t s = 0; s < py::to_int(urn["count"]); s++) {
				if (!slots.has(s)) {
					slot = s;
					break;
				}
			}
		}
		if (!is_nil(slot)) {
			slots[slot] = oid;
			urn["active"] = true;
			unit(oid)["lineage"] = arr({ creator, slot });
		}
	}

	void manifest_begin(int64_t oid, Dictionary u) {
		bool titan = u["vid"] == Variant("sc.titan");
		u["active"] = true;
		u["phase"] = "manifest";
		u["busy"] = now + (titan ? f("titan_manifest_s") : f("manifest_s"));
		int64_t anim = titan ? 4 : u["vid"] == Variant("sc.assassin") ? 3 : 1;
		presentation_of(host)->attack(oid, u["vid"], anim, titan ? 1650 : 858, tok(now));
		presentation_of(host)->sound(oid, "sc.manifest", tok(now));
		prop(host, oid, "damage", (int64_t)0);
		prop(host, oid, "hitboxdamage", (int64_t)0);
		prop(host, oid, "blocktype", (int64_t)2);
		prop(host, oid, "hitpoints", Variant());
		host->actor(oid)->hp = Variant();
	}

	void manifest_end(int64_t oid, Dictionary u) {
		Actor *row = host->actor(oid);
		Variant hp = !is_nil(u["saved_hp"]) ? u["saved_hp"] : Variant(elite_health(host, vitals(u["vid"])));
		row->hp = hp;
		prop(host, oid, "hitpoints", hp);
		prop(host, oid, u["vid"] == Variant("sc.titan") ? "hitboxdamage" : "damage", elite_hit(host, 35));
		prop(host, oid, "ownertype", (int64_t)2);
		if (u["vid"] == Variant("sc.titan")) {
			prop(host, oid, "blocktype", (int64_t)1);
		}
		u["phase"] = "patrol";
		u["next"] = now + f("assassin_initial_wait_s");
		u["busy"] = 0.;
	}

	static double body_distance(const Actor &row, std::array<double, 2> p) {
		Box b = rect(row);
		return py::hypot(std::max({ b.x - p[0], p[0] - b.x - b.w, 0. }), std::max({ b.y - p[1], p[1] - b.y - b.h, 0. }));
	}
	static bool inside_range(const Dictionary &policy, const char *kind, std::array<double, 2> origin, std::array<double, 2> p) {
		double radius = num(policy[String(kind) + "_px"]) * 256;
		if (pget(policy, (std::string(kind) + "_shape").c_str()) == Variant("box")) {
			return std::max(std::fabs(p[0] - origin[0]), std::fabs(p[1] - origin[1])) <= radius;
		}
		return dist(origin[0], origin[1], p[0], p[1]) <= radius;
	}

	const PlayerState *scan(int64_t oid, Dictionary u, const std::vector<const PlayerState *> &live) {
		Actor *row = host->actor(oid);
		Dictionary pol = policy(u["vid"]);
		auto c = center(*row);
		if (!py::truthy(u["active"])) {
			bool awake = false;
			for (auto *p : live) {
				if (pget(pol, "wake_metric") == Variant("body") ? body_distance(*row, center(p)) <= num(pol["wake_px"]) * 256
																: inside_range(pol, "wake", c, center(p))) {
					awake = true;
					break;
				}
			}
			if (!awake) {
				return nullptr;
			}
			u["active"] = true;
			u["phase"] = "patrol";
			count("activations");
		}
		auto find = [&](const Variant &key) -> const PlayerState * {
			for (auto *p : live) {
				if (!is_nil(key) && py::eq(p->objid, key)) {
					return p;
				}
			}
			return nullptr;
		};
		if (!is_nil(u["target"]) && find(u["target"]) == nullptr) {
			u["target"] = Variant();
			u["target_point"] = Variant();
			if (u["phase"] == Variant("chase")) {
				u["phase"] = "patrol";
			}
		}
		if (now < num(u["scan"]) || now < num(u["lock"])) {
			return find(u["target"]);
		}
		u["scan"] = now + std::max(.01, num(pol["scan_s"]));
		const PlayerState *old = find(u["target"]);
		bool locked_ghost = u["vid"] == Variant("sc.hunter") || (u["vid"] == Variant("sc.assassin") && u["phase"] == Variant("ghost"));
		const PlayerState *target;
		if (old != nullptr && (locked_ghost || dist(center(old)[0], center(old)[1], c[0], c[1]) <= num(pol["release_px"]) * 256)) {
			target = old;
		} else {
			const PlayerState *selected = nullptr;
			double bd = 0;
			for (auto *p : live) {
				if (!inside_range(pol, "acquire", c, center(p))) {
					continue;
				}
				double d = dist(center(p)[0], center(p)[1], c[0], c[1]);
				if (selected == nullptr || d < bd) {
					selected = p;
					bd = d;
				}
			}
			u["target"] = selected != nullptr ? Variant(selected->objid) : Variant();
			target = selected;
		}
		if (target != nullptr) {
			auto tp = center(target);
			u["target_point"] = pt(tp[0], tp[1]);
			double dx = tp[0] - c[0];
			String vid = u["vid"];
			if (std::fabs(dx) > 8 * 256 && vid != "sc.flytank" && vid != "sc.tank" && vid != "sc.monk" &&
					!(vid == "sc.scout" && py::truthy(pget(u, "scout_phase")))) {
				u["direction"] = dx >= 0 ? (int64_t)1 : (int64_t)-1;
			}
			if (u["phase"] == Variant("patrol") || u["phase"] == Variant("chase")) {
				u["phase"] = "chase";
			}
		} else {
			u["target_point"] = Variant();
			if (u["phase"] == Variant("chase")) {
				u["phase"] = "patrol";
			}
		}
		return target;
	}

	void attack(int64_t oid, Dictionary u, int64_t anim, int64_t duration, std::optional<double> window = std::nullopt,
			std::optional<double> cooldown = std::nullopt, bool lock = true) {
		Actor *row = host->actor(oid);
		if (lock) {
			prop(host, oid, "facing", py::to_int(u["direction"]) > 0 ? (int64_t)0 : (int64_t)180);
		}
		u["busy"] = now + (window ? *window : (double)duration / 1000);
		u["next"] = now + (cooldown ? *cooldown : (double)duration / 1000);
		if (lock) {
			u["lock"] = std::max(num(u["busy"]), now + (double)duration / 1000);
		}
		presentation_of(host)->attack(oid, row->vid, anim, duration, tok(now));
		count("attacks");
	}

	void queue(int64_t oid, double delay, const char *kind, Dictionary values = Dictionary()) {
		Dictionary e = dict({ { "at", now + delay }, { "owner", oid }, { "kind", kind } });
		Array keys = values.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			e[keys[i]] = values[keys[i]];
		}
		pending.push_back(e);
	}

	std::array<double, 2> origin(int64_t oid, const String &vid) {
		auto c = center(*host->actor(oid));
		Dictionary p = host->template_props(vid);
		return { c[0] - pnum(p, "wmp", 0) / 2, c[1] - pnum(p, "hmp", 0) / 2 };
	}

	// ----------------------------------------------------------- hunters and urns

	void hunter(int64_t oid, Dictionary u, double dt, const PlayerState *target) {
		Actor *row = host->actor(oid);
		if (target == nullptr || now < num(u["ready"])) {
			return;
		}
		std::array<double, 2> point;
		if (py::truthy(u["target_point"])) {
			Array tp = u["target_point"];
			point = { num(tp[0]), num(tp[1]) };
		} else {
			point = center(target);
		}
		auto c = center(*row);
		double dx = point[0] - c[0], dy = point[1] - c[1];
		double distance = py::hypot(dx, dy);
		if (distance <= f("hunter_manifest_px") * 256) {
			std::vector<double> weights;
			Dictionary fw = fit["ghost_form_weights"];
			for (int64_t i = 0; i < manifest_choices.size(); i++) {
				weights.push_back(fw.has(manifest_choices[i]) ? num(fw[manifest_choices[i]]) : 1.);
			}
			String vid = manifest_choices[rng().choices_weighted(weights, 1)[0]];
			Dictionary p = host->template_props(vid);
			double px = c[0] - pnum(p, "wmp", 0) / 2, py_ = c[1] - pnum(p, "hmp", 0) / 2;
			if (clear(host, { row->pos[0], row->pos[1], row->w(), row->h() }, { oid }) && clear(host, { px, py_, pnum(p, "wmp", 0), pnum(p, "hmp", 0) }, { oid })) {
				Variant lineage = pget(u, "lineage");
				Variant chosen = u["target"];
				retire(oid, "INTERNAL");
				int64_t nid = host->create(vid, px, py_, 0,
						dict({ { "hitpoints", Variant() }, { "damage", Variant() }, { "hitboxdamage", Variant() }, { "blocktype", (int64_t)2 } }));
				add_actor(nid);
				Dictionary nu = unit(nid);
				if (nu["phase"] != Variant("manifest")) {
					nu["saved_hp"] = Variant();
					manifest_begin(nid, nu);
				}
				nu["target"] = chosen;
				nu["target_point"] = pt(point[0], point[1]);
				if (py::truthy(lineage)) {
					nu["lineage"] = lineage;
					Array l = lineage;
					if (urns.has(l[0])) {
						((Dictionary)((Dictionary)urns[l[0]])["slots"])[l[1]] = nid;
					}
				}
				count("manifests");
				return;
			}
		}
		double speed = std::min(num(policy(u["vid"])["speed"]), distance / std::max(dt, 1e-9));
		double desired[2] = { dx / std::max(1., distance) * speed, dy / std::max(1., distance) * speed };
		double change[2] = { desired[0] - num(u["vx"]), desired[1] - num(u["vy"]) };
		double scale = std::min(1., f("hunter_acceleration") * dt / std::max(1., py::hypot(change[0], change[1])));
		u["vx"] = num(u["vx"]) + change[0] * scale;
		u["vy"] = num(u["vy"]) + change[1] * scale;
		move(host, oid, row->pos[0] + num(u["vx"]) * dt, row->pos[1] + num(u["vy"]) * dt, dt, num(u["vy"]) < 0 ? (int64_t)2 : (int64_t)3,
				num(u["vx"]) >= 0 ? (int64_t)0 : (int64_t)180);
	}

	void urn_step(double dt) {
		Array keys = urns.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			int64_t oid = keys[i];
			Dictionary urn = urns[keys[i]];
			Actor *row = host->actor(oid);
			if (row == nullptr) {
				continue;
			}
			Dictionary native = urn["native"];
			if (py::truthy(pget(native, "sin"))) {
				Array o = urn["origin"];
				auto p = sinusoid(native, { num(o[0]), num(o[1]) }, now);
				move(host, oid, p[0], p[1], dt);
			}
			if (!py::truthy(urn["active"])) {
				urn["active"] = true;
			}
			if (now + 1e-9 < num(urn["next"])) {
				continue;
			}
			Dictionary slots = urn["slots"], due = urn["due"];
			for (int64_t slot = 0; slot < py::to_int(urn["count"]); slot++) {
				if (slots.has(slot) || now + 1e-9 < (due.has(slot) ? num(due[slot]) : 0.)) {
					continue;
				}
				slots[slot] = Variant();
				due.erase(slot);
				urn["next"] = now + f("urn_step_s");
				presentation_of(host)->attack(oid, row->vid, 1, 264, "(" + tok(now) + ", " + std::to_string(slot) + ")");
				queue(oid, f("urn_emit_s"), "hunter_birth", dict({ { "slot", slot } }));
				break;
			}
		}
	}

	// ----------------------------------------------------------- ground bodies

	Variant skeleton_jump_plan(int64_t oid, Dictionary u, std::optional<std::array<double, 2>> point) {
		if (!py::truthy(u["active"]) || !py::truthy(pget(u, "grounded")) || !point) {
			return Variant();
		}
		Variant target_support = pget(u, "jump_target_support");
		if (is_nil(target_support)) {
			return Variant();
		}
		Actor *row = host->actor(oid);
		Box b = rect(*row);
		double gravity = f("skeleton_gravity");
		if (gravity <= 0) {
			return Variant();
		}
		double normal = f("skeleton_jump_v"), maximum = std::max(normal, f("skeleton_jump_max_v"));
		double speed = num(policy("sc.skeleton")["speed"]);
		double margin = f("skeleton_jump_clearance_px") * 256;
		struct C {
			double score;
			int64_t platform;
			double landing_x, top, velocity, vx, fall_at;
		};
		std::vector<C> candidates;
		Variant own_support = pget(u, "support");
		for (const TRow &t : terrain) {
			if (!py::eq(t.oid, target_support) || t.oid == oid || (!is_nil(own_support) && py::eq(t.oid, own_support))) {
				continue;
			}
			double left = t.x, right = t.x + t.w - b.w;
			double landing_x = left <= right ? std::min(std::max((*point)[0] - b.w / 2, left), right) : (left + right) / 2;
			auto top = top_of(t, landing_x, b.w);
			if (!top || *top < (*point)[1]) {
				continue;
			}
			double rise = b.y + b.h - *top;
			if (rise < 24 * 256) {
				continue;
			}
			double velocity = std::max(normal, std::sqrt(2 * gravity * (std::max(0., rise) + margin)));
			if (velocity > maximum) {
				continue;
			}
			double fall_at = (velocity + std::sqrt(std::max(0., velocity * velocity - 2 * gravity * rise))) / gravity;
			double vx = (landing_x - b.x) / std::max(.01, fall_at);
			if (std::fabs(vx) > speed || !clear(host, { landing_x, *top - b.h, b.w, b.h }, { oid })) {
				continue;
			}
			double score = std::fabs(*top - (*point)[1]) + std::fabs(landing_x + b.w / 2 - (*point)[0]) * .5;
			candidates.push_back({ score, t.oid, landing_x, *top, velocity, vx, fall_at });
		}
		std::sort(candidates.begin(), candidates.end(), [](const C &a, const C &c) {
			return std::tie(a.score, a.platform, a.landing_x, a.top, a.velocity, a.vx, a.fall_at) <
					std::tie(c.score, c.platform, c.landing_x, c.top, c.velocity, c.vx, c.fall_at);
		});
		if (candidates.size() > 8) {
			candidates.resize(8);
		}
		for (auto &c : candidates) {
			double high = b.y - c.velocity * c.velocity / (2 * gravity);
			Terrain nearby;
			for (const TRow &t : terrain) {
				if (t.x < std::max(b.x, c.landing_x) + 2 * b.w && t.x + t.w > std::min(b.x, c.landing_x) - b.w && t.y <= b.y + b.h + 1 && t.y + t.h >= high - 1) {
					nearby.push_back(t);
				}
			}
			Box probe = b;
			Dictionary state = dict({ { "vy", -c.velocity }, { "grounded", false }, { "support", own_support } });
			double elapsed = 0.;
			while (elapsed < c.fall_at + .15) {
				double delta = std::min(.05, c.fall_at + .15 - elapsed);
				auto p = ground(nearby, oid, probe, state, delta, c.vx, gravity);
				probe.x = p[0];
				probe.y = p[1];
				elapsed += delta;
				if (py::truthy(pget(state, "grounded"))) {
					if (std::fabs(probe.y + b.h - c.top) <= 8 * 256) {
						return dict({ { "vy", -c.velocity }, { "vx", c.vx }, { "support", state["support"] } });
					}
					break;
				}
			}
		}
		return Variant();
	}

	std::optional<std::array<double, 2>> skeleton_platform_target(int64_t oid, Dictionary u, const PlayerState *target) {
		if (target == nullptr) {
			u.erase("jump_candidate");
			u.erase("jump_target_support");
			return std::nullopt;
		}
		Dictionary value = target->raw;
		Variant grounded = value.get("grounded", Variant()), pose = value.get("pose", Variant());
		bool airborne = grounded.get_type() == Variant::BOOL && !(bool)grounded;
		bool air_pose = (pose.get_type() == Variant::INT || pose.get_type() == Variant::FLOAT) && (py::eq(pose, (int64_t)1) || py::eq(pose, (int64_t)3));
		if (airborne || air_pose) {
			u.erase("jump_candidate");
			u.erase("jump_target_support");
			return std::nullopt;
		}
		auto point = center(target);
		double w = (double)target->wmp, h = (double)target->hmp;
		auto support = supporting_surface({ point[0] - w / 2, point[1] - h / 2, w, h }, &terrain, 4 * 256);
		Actor *row = host->actor(oid);
		if (!support || support->second >= row->pos[1] + row->h() - 24 * 256) {
			u.erase("jump_candidate");
			u.erase("jump_target_support");
			return std::nullopt;
		}
		Array candidate = arr({ u["target"], support->first });
		if (!same(pget(u, "jump_candidate"), candidate)) {
			u["jump_candidate"] = candidate;
			u["jump_candidate_at"] = now;
		}
		if (now - num(u["jump_candidate_at"]) < f("skeleton_platform_wait_s")) {
			return std::nullopt;
		}
		u["jump_target_support"] = support->first;
		return point;
	}

	bool begin_skeleton_jump(int64_t oid, Dictionary u, std::optional<std::array<double, 2>> point) {
		if (now < pnum(u, "next_jump", 0.)) {
			return false;
		}
		Variant plan = skeleton_jump_plan(oid, u, point);
		u["next_jump"] = now + (py::truthy(plan) ? .8 : .35);
		if (!py::truthy(plan)) {
			return false;
		}
		Dictionary p = plan;
		u["vy"] = p["vy"];
		u["jump_vx"] = p["vx"];
		u["jump_surface"] = p["support"];
		u["grounded"] = false;
		if (std::fabs(num(p["vx"])) > 1.) {
			u["direction"] = num(p["vx"]) > 0 ? (int64_t)1 : (int64_t)-1;
		}
		presentation_of(host)->sound(oid, "sc.skeletonjump", tok(now));
		return true;
	}

	double ground_speed(const String &vid, int64_t direction) {
		int64_t wire = py::round(num(policy(vid)["speed"]) * 256 / 1000);
		return (double)((direction * wire) >> 8) * 1000.;
	}

	bool moving_surface(int64_t oid) {
		return mechanics_tracks(host, oid) || py::truthy(host->actor(oid)->props.get("move", Variant()));
	}

	double tank_velocity(int64_t oid, Dictionary u, double dt, bool busy) {
		if (!py::truthy(pget(u, "grounded"))) {
			return 0.;
		}
		Actor *row = host->actor(oid);
		Terrain lane;
		for (const TRow &t : terrain) {
			Actor *a = host->actor(t.oid);
			if (t.oid != oid && !(a != nullptr && (in(BODIES, a->vid) || in(SHOTS, a->vid) || a->vid == "sc.tshot"))) {
				lane.push_back(t);
			}
		}
		const TRow *anchor = nullptr;
		Variant ps = pget(u, "patrol_support");
		if (!is_nil(ps)) {
			anchor = find_row(lane, py::to_int(ps));
		}
		if (anchor == nullptr) {
			Variant sup = pget(u, "support");
			anchor = is_nil(sup) ? nullptr : find_row(lane, py::to_int(sup));
			if (anchor != nullptr) {
				u["patrol_support"] = anchor->oid;
			}
		}
		if (anchor == nullptr || busy || dt <= 0) {
			return 0.;
		}
		double left = anchor->x, right = anchor->x + anchor->w, top = anchor->y;
		std::vector<int64_t> members = { anchor->oid };
		if (anchor->shape == 0 && !moving_surface(anchor->oid)) {
			std::vector<TRow> remaining;
			for (const TRow &t : lane) {
				if (t.shape == 0 && std::fabs(t.y - top) <= 1 && !moving_surface(t.oid)) {
					remaining.push_back(t);
				}
			}
			bool changed = true;
			while (changed) {
				changed = false;
				std::vector<TRow> snapshot = remaining;
				for (const TRow &item : snapshot) {
					if (item.x <= right + 1 && item.x + item.w >= left - 1) {
						double nl = std::min(left, item.x), nr = std::max(right, item.x + item.w);
						changed = changed || nl != left || nr != right;
						left = nl;
						right = nr;
						members.push_back(item.oid);
						for (size_t k = 0; k < remaining.size(); k++) {
							if (remaining[k].oid == item.oid) {
								remaining.erase(remaining.begin() + (long)k);
								break;
							}
						}
					}
				}
			}
		}
		std::set<int64_t> unique(members.begin(), members.end());
		Array surfaces;
		for (int64_t m : unique) {
			surfaces.push_back(m);
		}
		u["patrol_surfaces"] = surfaces;
		double width = row->w();
		if (right - left <= width) {
			return 0.;
		}
		double x = row->pos[0];
		double low = std::min(left, x), high = std::max(right - width, x);
		double vx = ground_speed("sc.tank", py::to_int(u["direction"]));
		double predicted = x + vx * dt;
		if (predicted < low || predicted > high) {
			predicted = std::max(low, std::min(high, predicted));
			u["direction"] = -py::to_int(u["direction"]);
		}
		return (predicted - x) / dt;
	}

	void ground_body(int64_t oid, Dictionary u, double dt, const PlayerState *target) {
		Actor *row = host->actor(oid);
		String vid = u["vid"] == Variant("sc.egolem") ? String("sc.golem") : (String)u["vid"];
		std::optional<std::array<double, 2>> point;
		if (target != nullptr && py::truthy(u["target_point"])) {
			Array tp = u["target_point"];
			point = std::array<double, 2>{ num(tp[0]), num(tp[1]) };
		}
		auto c = center(*row);
		std::optional<std::array<double, 2>> jump_point;
		if (vid == "sc.skeleton") {
			jump_point = skeleton_platform_target(oid, u, target);
		}
		bool busy = now < num(u["busy"]);
		double vx = busy ? 0. : ground_speed(vid, py::to_int(u["direction"]));
		bool tank_edge_turned = false;
		if (vid == "sc.tank") {
			int64_t direction = py::to_int(u["direction"]);
			vx = tank_velocity(oid, u, dt, busy);
			tank_edge_turned = py::to_int(u["direction"]) != direction;
		}
		if (vid == "sc.golem" && point && dist((*point)[0], (*point)[1], c[0], c[1]) <= f("golem_stand_px") * 256) {
			vx = 0.;
		}
		bool drop = false;
		if (!busy && py::truthy(pget(u, "grounded")) && point && (vid == "sc.skeleton" || vid == "sc.titan")) {
			double target_height = (double)target->hmp;
			double feet_delta = (*point)[1] + target_height / 2 - row->pos[1] - row->h();
			bool upward = vid == "sc.skeleton" ? feet_delta < -24 * 256 : (*point)[1] < c[1] - 96 * 256;
			bool downward = vid == "sc.skeleton" ? feet_delta > 96 * 256 : (*point)[1] > c[1] + 96 * 256;
			if (upward && now >= pnum(u, "next_jump", 0)) {
				if (vid == "sc.skeleton") {
					if (jump_point) {
						begin_skeleton_jump(oid, u, jump_point);
					}
				} else {
					u["vy"] = -f("titan_jump_v");
					u["next_jump"] = now + .8;
					u["grounded"] = false;
				}
			} else if (downward) {
				drop = true;
			}
		}
		if (!busy && !py::truthy(pget(u, "grounded")) && u.has("jump_vx")) {
			vx = num(u["jump_vx"]);
		}
		if (vid != "sc.tank" && !busy && py::truthy(pget(u, "grounded")) && edge_ahead(terrain, oid, rect(*row), num(u["direction"]), 8 * 256)) {
			if (vid == "sc.golem" || !point || (*point)[1] <= c[1] + 96 * 256) {
				u["direction"] = -py::to_int(u["direction"]);
				vx *= -1;
			}
		}
		bool previous = py::truthy(pget(u, "grounded", false));
		double gravity = vid == "sc.golem" ? f("golem_gravity") : vid == "sc.skeleton" ? f("skeleton_gravity") : f("gravity");
		auto pos = ground(terrain, oid, rect(*row), u, dt, vx, gravity, drop);
		if (vid == "sc.tank") {
			Array surfaces = pget(u, "patrol_surfaces", Array());
			std::optional<std::pair<double, int64_t>> best;
			for (const TRow &t : terrain) {
				bool member = false;
				for (int64_t k = 0; k < surfaces.size(); k++) {
					member = member || py::eq(surfaces[k], t.oid);
				}
				if (!member) {
					continue;
				}
				auto top = top_of(t, pos[0], row->w());
				if (top) {
					std::pair<double, int64_t> cnd{ *top, t.oid };
					if (!best || cnd < *best) {
						best = cnd;
					}
				}
			}
			if (best) {
				pos[1] = best->first - row->h();
				u["grounded"] = true;
				u["support"] = best->second;
				u["vy"] = 0.;
			}
		}
		if (py::truthy(pget(u, "blocked")) && !busy) {
			if (target == nullptr || vid == "sc.tank") {
				if (vid != "sc.tank" || !tank_edge_turned) {
					u["direction"] = -py::to_int(u["direction"]);
				}
			} else if (vid == "sc.skeleton" && py::truthy(pget(u, "grounded"))) {
				u["direction"] = -py::to_int(u["direction"]);
			} else if (vid == "sc.titan" && py::truthy(pget(u, "grounded"))) {
				u["vy"] = -f("titan_jump_v");
			}
		}
		if (vid == "sc.golem" && py::truthy(pget(u, "slam")) && py::truthy(pget(u, "grounded")) && !previous) {
			u.erase("slam");
			waves(oid, pos);
			u["busy"] = now + .2;
			u["lock"] = u["busy"];
		}
		int64_t pose;
		if (py::truthy(pget(u, "grounded"))) {
			u.erase("jump_vx");
			u.erase("jump_surface");
			pose = busy ? 4 : 5;
		} else {
			pose = num(u["vy"]) < 0 ? 3 : 1;
		}
		Variant facing = now < num(u["lock"]) ? Variant() : Variant(py::to_int(u["direction"]) > 0 ? (int64_t)0 : (int64_t)180);
		move(host, oid, pos[0], pos[1], dt, pose, facing);
	}

	// ----------------------------------------------------------- fliers

	void fly(int64_t oid, Dictionary u, double dt, const PlayerState *target) {
		Actor *row = host->actor(oid);
		std::optional<std::array<double, 2>> point;
		if (target != nullptr && py::truthy(u["target_point"])) {
			Array tp = u["target_point"];
			point = std::array<double, 2>{ num(tp[0]), num(tp[1]) };
		}
		String vid = u["vid"];
		if (vid == "sc.flytank" && now < num(u["busy"])) {
			u["vx"] = 0.;
			u["vy"] = 0.;
			stop_motion(host, oid);
			return;
		}
		if (vid == "sc.assassin" && u["phase"] == Variant("ghost")) {
			assassin_ghost_step(oid, u, dt);
			return;
		}
		if (vid == "sc.assassin" && point) {
			u["vx"] = 0.;
			u["vy"] = 0.;
			stop_motion(host, oid);
			return;
		}
		if (vid == "sc.scout" && scout_fly(oid, u, dt)) {
			return;
		}
		if (vid == "sc.monk") {
			monk_fly(oid, u, dt);
			return;
		}
		if (vid == "sc.flytank") {
			if (!u.has("hover_y")) {
				u["hover_y"] = pos_value(*row, 1);
			}
			if (!u.has("hover_x")) {
				u["hover_x"] = pos_value(*row, 0);
			}
			double hover_y = num(u["hover_y"]), home_x = num(u["hover_x"]);
			double span = f("flytank_hover_span_px") * 256;
			bool turn = false;
			if (point && now >= pnum(u, "steer_at", 0.)) {
				u["direction"] = (*point)[0] < center(*row)[0] ? (int64_t)-1 : (int64_t)1;
				turn = true;
			}
			if (row->pos[0] <= home_x - span && py::to_int(u["direction"]) < 0) {
				u["direction"] = (int64_t)1;
				turn = true;
			} else if (row->pos[0] >= home_x + span && py::to_int(u["direction"]) > 0) {
				u["direction"] = (int64_t)-1;
				turn = true;
			}
			Array steer = fit["steer_leg_s"];
			if (turn) {
				u["steer_at"] = now + rng().uniform(num(steer[0]), num(steer[1]));
			}
			double speed = num(policy(vid)["speed"]);
			auto fl = flight(terrain, oid, rect(*row), num(u["direction"]) * speed, 0., dt);
			if (fl.second) {
				u["direction"] = -py::to_int(u["direction"]);
				u["steer_at"] = now + rng().uniform(num(steer[0]), num(steer[1]));
				turn = true;
			}
			Variant facing = turn && now >= num(u["lock"]) ? Variant(py::to_int(u["direction"]) > 0 ? (int64_t)0 : (int64_t)180) : Variant();
			u["vx"] = num(u["direction"]) * speed;
			u["vy"] = 0.;
			move(host, oid, fl.first[0], hover_y, dt, (int64_t)2, facing);
			return;
		}
		std::array<double, 2> desired;
		if (!point) {
			desired = { num(u["direction"]) * num(policy(vid)["speed"]), std::sin(now * 2) * 5000. };
		} else if (now >= pnum(u, "steer_at", 0.) || !u.has("steer")) {
			auto c = center(*row);
			double dx = (*point)[0] - c[0], dy = (*point)[1] - c[1];
			if (vid == "sc.bomber") {
				dy -= 180 * 256;
			} else if (vid == "sc.sniper" || vid == "sc.monk") {
				double scale = std::max(0., py::hypot(dx, dy) - 300 * 256) / std::max(1., py::hypot(dx, dy));
				dx *= scale;
				dy *= scale;
			}
			double length = std::max(1., py::hypot(dx, dy));
			double speed = std::min(num(policy(vid)["speed"]), length * 2.);
			u["steer"] = pt(dx / length * speed, dy / length * speed);
			Array steer = fit["steer_leg_s"];
			u["steer_at"] = now + rng().uniform(num(steer[0]), num(steer[1]));
			desired = { num(((Array)u["steer"])[0]), num(((Array)u["steer"])[1]) };
		} else {
			desired = { num(((Array)u["steer"])[0]), num(((Array)u["steer"])[1]) };
		}
		double acceleration = f("fly_acceleration") * dt;
		const char *axes[2] = { "vx", "vy" };
		for (int i = 0; i < 2; i++) {
			u[axes[i]] = num(u[axes[i]]) + std::max(-acceleration, std::min(acceleration, desired[i] - num(u[axes[i]])));
		}
		Box b = rect(*row);
		auto fl = flight(terrain, oid, b, num(u["vx"]), num(u["vy"]), dt);
		auto end = fl.first;
		if (sweep(terrain, end[0], end[1], end[0], end[1], b.w, b.h, { oid })) {
			end = { row->pos[0], row->pos[1] };
			u["vx"] = -num(u["vx"]) * .3;
			u["vy"] = -std::fabs(num(u["vy"])) * .3;
		}
		if (fl.second) {
			u["vx"] = -num(u["vx"]) * .3;
			u["vy"] = -std::fabs(num(u["vy"])) * .3;
			if (target == nullptr) {
				u["direction"] = -py::to_int(u["direction"]);
			}
			u["dive_until"] = 0.;
		}
		Variant facing = now < num(u["lock"]) ? Variant() : Variant(py::to_int(u["direction"]) > 0 ? (int64_t)0 : (int64_t)180);
		move(host, oid, end[0], end[1], dt, num(u["vy"]) > 0 ? (int64_t)3 : (int64_t)2, facing);
	}

	void scout_recover(Dictionary u) {
		u["scout_phase"] = "recover";
		u["recover_until"] = now + f("scout_recover_s");
		u["dive_until"] = 0.;
		u["vy"] = std::min(0., num(u["vy"]));
	}

	bool scout_fly(int64_t oid, Dictionary u, double dt) {
		Variant phase_v = pget(u, "scout_phase");
		if (is_nil(phase_v)) {
			return false;
		}
		String phase = phase_v;
		Actor *row = host->actor(oid);
		if (phase == "retry") {
			const PlayerState *target = player_by_key(host, pget(u, "dive_target_key"));
			if (target == nullptr) {
				scout_recover(u);
				phase = "recover";
			} else if (now < num(u["retry_at"])) {
				auto fl = flight(terrain, oid, rect(*row), num(u["vx"]), 0., dt);
				if (fl.second) {
					u["vx"] = 0.;
				}
				move(host, oid, fl.first[0], fl.first[1], dt, (int64_t)2, py::to_int(u["direction"]) > 0 ? (int64_t)0 : (int64_t)180);
				return true;
			} else {
				auto point = center(target);
				auto o = center(*row);
				double dx = point[0] - o[0], dy = point[1] - o[1];
				if (dy <= 0) {
					scout_recover(u);
					phase = "recover";
				} else {
					double length = std::max(1., py::hypot(dx, dy));
					u["scout_phase"] = "dive";
					u["dive_cue"] = now;
					u["dive_target"] = pt(point[0], point[1]);
					u["dive_heading"] = pt(dx / length, dy / length);
					u["direction"] = dx >= 0 ? (int64_t)1 : (int64_t)-1;
					u["dive_until"] = now + f("scout_dive_s");
					presentation_of(host)->sound(oid, "sc.scoutattack", tok(now));
					phase = "dive";
				}
			}
		}
		if (phase == "dive" && now >= num(u["dive_until"])) {
			scout_recover(u);
			phase = "recover";
		}
		std::array<double, 2> desired;
		double acceleration;
		if (phase == "recover") {
			if (now >= num(u["recover_until"])) {
				u.erase("scout_phase");
				u.erase("steer");
				return false;
			}
			desired = { 0., -f("scout_recover_speed") };
			acceleration = f("scout_recover_acceleration") * dt;
		} else {
			Array h = u["dive_heading"];
			desired = { num(h[0]) * f("scout_dive_speed"), num(h[1]) * f("scout_dive_speed") };
			acceleration = f("scout_dive_acceleration") * dt;
		}
		double delta[2] = { desired[0] - num(u["vx"]), desired[1] - num(u["vy"]) };
		double length = py::hypot(delta[0], delta[1]);
		double scale = std::min(1., acceleration / std::max(1., length));
		u["vx"] = num(u["vx"]) + delta[0] * scale;
		u["vy"] = num(u["vy"]) + delta[1] * scale;
		Box b = rect(*row);
		auto fl = flight(terrain, oid, b, num(u["vx"]), num(u["vy"]), dt);
		auto end = fl.first;
		if (fl.second) {
			const TRow *t = find_row(terrain, fl.second->second);
			std::optional<double> top = t != nullptr ? top_of(*t, end[0], b.w) : std::nullopt;
			bool floor = top && num(u["vy"]) > 0 && std::fabs(end[1] + b.h - *top) <= 1;
			bool blocked_early = end[1] + b.h / 2 < num(((Array)u["dive_target"])[1]) - 64 * 256;
			if (phase == "dive" && floor) {
				double fraction = std::max(0., std::min(1., fl.second->first - 1e-7));
				Box landing{ end[0], *top - b.h, b.w, b.h };
				auto side = flight(terrain, oid, landing, num(u["vx"]), 0., dt * (1. - fraction));
				end = side.first;
				if (side.second) {
					u["vx"] = 0.;
				}
			}
			if (phase == "dive" && floor && blocked_early && pnum(u, "dive_retries", 0) < f("scout_max_retries")) {
				u["scout_phase"] = "retry";
				u["retry_at"] = std::max(now + .05, num(u["dive_cue"]) + f("scout_blocked_retry_s"));
				u["dive_retries"] = py::to_int(pget(u, "dive_retries", (int64_t)0)) + 1;
				u["vy"] = 0.;
				end = { end[0], *top - b.h };
			} else {
				if (phase == "dive") {
					scout_recover(u);
				}
				if (!floor) {
					u["vx"] = 0.;
				}
				u["vy"] = 0.;
			}
		}
		Variant facing = now < num(u["lock"]) ? Variant() : Variant(py::to_int(u["direction"]) > 0 ? (int64_t)0 : (int64_t)180);
		move(host, oid, end[0], end[1], dt, num(u["vy"]) > 0 ? (int64_t)3 : (int64_t)2, facing);
		return true;
	}

	void monk_fly(int64_t oid, Dictionary u, double dt) {
		Actor *row = host->actor(oid);
		if (!u.has("monk_motion_epoch")) {
			u["monk_motion_epoch"] = now - std::max(0., dt);
			u["monk_motion_heading"] = rng().uniform(0., 2 * PI);
		}
		auto end = monk_position(u["home"], now - num(u["monk_motion_epoch"]), num(u["monk_motion_heading"]), f("monk_radius_bias_px"), f("monk_radius_px"),
				f("monk_radial_rate"), f("monk_angular_rate"));
		if (dt <= 0) {
			if (clear(host, { end[0], end[1], row->w(), row->h() }, { oid })) {
				place(host, oid, end[0], end[1]);
			}
			return;
		}
		auto fl = flight(terrain, oid, rect(*row), (end[0] - row->pos[0]) / dt, (end[1] - row->pos[1]) / dt, dt);
		end = fl.first;
		u["vx"] = (end[0] - row->pos[0]) / dt;
		u["vy"] = (end[1] - row->pos[1]) / dt;
		if (std::fabs(num(u["vx"])) > 1000.) {
			u["direction"] = num(u["vx"]) > 0 ? (int64_t)1 : (int64_t)-1;
		}
		move(host, oid, end[0], end[1], dt, num(u["vy"]) < 0 ? (int64_t)2 : (int64_t)3, py::to_int(u["direction"]) > 0 ? (int64_t)0 : (int64_t)180);
	}

	// ----------------------------------------------------------- weapons

	void weapons(int64_t oid, Dictionary u, const PlayerState *target) {
		if (u["phase"] == Variant("manifest") || u["phase"] == Variant("ghost") || target == nullptr || now < num(u["next"]) || now < num(u["busy"])) {
			return;
		}
		Actor *row = host->actor(oid);
		if (!py::truthy(u["target_point"])) {
			return;
		}
		auto c = center(*row);
		Array tp = u["target_point"];
		std::array<double, 2> point{ num(tp[0]), num(tp[1]) };
		double dx = point[0] - c[0], dy = point[1] - c[1];
		double aim = py::mod(degrees(std::atan2(dy, dx)), 360.);
		double distance = py::hypot(dx, dy);
		Dictionary pol = policy(u["vid"]);
		if (pget(pol, "attack_metric") == Variant("body")) {
			distance = body_distance(*row, point);
		}
		if (distance > num(pol["attack_px"]) * 256) {
			return;
		}
		String vid = u["vid"] == Variant("sc.egolem") ? String("sc.golem") : (String)u["vid"];
		if (vid == "sc.skeleton") {
			if (!py::truthy(pget(u, "grounded")) || std::fabs(dy) > f("skeleton_melee_vertical_px") * 256) {
				return;
			}
			bool cleave = u["variant"] == Variant("cleave");
			attack(oid, u, 6, cleave ? 726 : 594, .405, f(cleave ? "skeleton_cleave_cooldown" : "skeleton_thrust_cooldown"));
			prop(host, oid, "pose", (int64_t)4);
		} else if (vid == "sc.golem") {
			if (!py::truthy(pget(u, "grounded"))) {
				return;
			}
			if (distance < f("golem_close_px") * 256 && rng().random() < f("golem_jump_weight")) {
				attack(oid, u, 4, 1320, .92, 1.18);
				u["vy"] = -f("golem_jump_v");
				u["grounded"] = false;
				u["slam"] = true;
			} else {
				int64_t anim = rng().choice_index(2) == 0 ? 9 : 11;
				attack(oid, u, anim, 2310, std::nullopt, 2.39);
				queue(oid, 1.518, "golemb", dict({ { "target", pt(point[0], point[1]) }, { "direction", u["direction"] }, { "variant", anim } }));
			}
		} else if (vid == "sc.tank" || vid == "sc.flytank") {
			bool flying = vid == "sc.flytank";
			attack(oid, u, 1, flying ? 396 : 1254, flying ? 4.525 : 2.525, flying ? 5.55 : 3.125);
			prop(host, oid, "pose", flying ? (int64_t)1 : (int64_t)4);
			prop(host, oid, "facing", py::mod(py::round(aim), (int64_t)360));
			laser(oid, point);
		} else if (vid == "sc.sniper") {
			attack(oid, u, 4, 1320, std::nullopt, 3.1);
			double angle = std::atan2(dy, dx);
			double delays[5] = { .409, .505, .561, .614, .675 };
			int offsets[5] = { 0, 5, -5, 10, -10 };
			for (int i = 0; i < 5; i++) {
				queue(oid, delays[i], "sliver", dict({ { "angle", angle + radians(offsets[i]) } }));
			}
		} else if (vid == "sc.bomber") {
			attack(oid, u, 4, 1320, std::nullopt, 3.64, false);
			int64_t first = rng().choice_index(2) == 0 ? 1 : 2;
			double delays[3] = { .305, .679, .9545 };
			for (int index = 0; index < 3; index++) {
				queue(oid, delays[index], "shard", dict({ { "variant", index % 2 == 0 ? first : 3 - first } }));
			}
		} else if (vid == "sc.scout") {
			if (py::truthy(pget(u, "scout_phase")) || dy < f("scout_min_drop_px") * 256) {
				return;
			}
			presentation_of(host)->sound(oid, "sc.scoutattack", tok(now));
			Variant cd = fit["scout_cooldown_s"];
			double cooldown = cd.get_type() == Variant::ARRAY ? rng().uniform(num(((Array)cd)[0]), num(((Array)cd)[1])) : num(cd);
			double length = std::max(1., py::hypot(dx, dy));
			u["scout_phase"] = "dive";
			u["dive_heading"] = pt(dx / length, dy / length);
			u["dive_target"] = pt(point[0], point[1]);
			u["dive_target_key"] = u["target"];
			u["dive_retries"] = (int64_t)0;
			u["dive_started"] = now;
			u["direction"] = dx >= 0 ? (int64_t)1 : (int64_t)-1;
			u["dive_cue"] = now;
			u["dive_until"] = now + f("scout_dive_s");
			u["next"] = now + cooldown;
			count("attacks");
		} else if (vid == "sc.assassin") {
			assassin_ghost(oid, u);
		} else if (vid == "sc.monk") {
			monk_attack(oid, u, point, f("monk_prepare_s"));
		}
	}

	void laser(int64_t oid, std::array<double, 2> point) {
		Actor *row = host->actor(oid);
		auto c = center(*row);
		double angle = std::atan2(point[1] - c[1], point[0] - c[0]);
		double side = row->vid == "sc.flytank" ? 36. : 44., vertical = row->vid == "sc.flytank" ? 3. : -26.;
		int direction = std::cos(angle) >= 0 ? 1 : -1;
		c = { c[0] + ((double)direction * side + 32 * std::cos(angle)) * 256, c[1] + (vertical + 32 * std::sin(angle)) * 256 };
		double length = f("laser_range_px") * 256;
		auto hit = sweep(geometry(host), c[0], c[1], c[0] + std::cos(angle) * length, c[1] + std::sin(angle) * length, 0, 0, { oid });
		if (hit) {
			length = std::max(0., hit->first * length - 8 * 256);
		}
		double step = std::max(1., f("laser_segment_px") * 256);
		int64_t count_ = std::max((int64_t)1, std::min(py::to_int(fit["laser_max_segments"]) - 1, (int64_t)std::ceil(length / step)));
		Array damage_points;
		for (int64_t index = 0; index < count_ + 1; index++) {
			String vid = index == count_ ? "sc.aimend" : "sc.aim";
			Dictionary p = host->template_props(vid);
			double d = std::min(length, (double)index * step);
			double px = c[0] + std::cos(angle) * d - num(p["wmp"]) / 2, py_ = c[1] + std::sin(angle) * d - num(p["hmp"]) / 2;
			int64_t child = host->create(vid, px, py_, 0,
					dict({ { "facing", py::round(degrees(angle)) }, { "lifetime", (int64_t)2000 }, { "z", fit["laser_draw_z"] } }));
			presentation_of(host)->laser_segment_created(child);
			own(child);
			effects.insert(child);
			damage_points.push_back(pt(c[0] + std::cos(angle) * d, c[1] + std::sin(angle) * d));
		}
		queue(oid, 1., "laser_damage", dict({ { "points", damage_points }, { "ends", now + 2. } }));
	}

	void waves(int64_t oid, std::optional<std::array<double, 2>> landed = std::nullopt) {
		Actor *row = host->actor(oid);
		Box b = rect(*row);
		if (landed) {
			b.x = (*landed)[0];
			b.y = (*landed)[1];
		}
		for (int direction : { -1, 1 }) {
			Dictionary p = host->template_props("sc.golemw");
			double px = direction > 0 ? b.x + b.w : b.x - num(p["wmp"]), py_ = b.y + b.h - num(p["hmp"]);
			projectiles.spawn("sc.golemw", px, py_, direction * 148500., 0., oid, f("golem_wave_gravity"), false, Dictionary(), (int64_t)0);
		}
	}

	// ----------------------------------------------------------- assassins

	void assassin_ghost(int64_t oid, Dictionary u) {
		Actor *row = host->actor(oid);
		u["saved_hp"] = row->hp;
		double started = host->in_step ? host->frame_start : now;
		stop_motion(host, oid);
		u["active"] = true;
		u["phase"] = "ghost";
		u["ghost_moves"] = (int64_t)0;
		u["ghost_at"] = started + f("assassin_ghost_wait_s");
		u["ghost_motion"] = Variant();
		u["next"] = INF;
		u["busy"] = 0.;
		u["lock"] = 0.;
		u["vx"] = 0.;
		u["vy"] = 0.;
		prop(host, oid, "vid", "sc.eassassin");
		prop(host, oid, "damage", (int64_t)0);
		prop(host, oid, "hitboxdamage", (int64_t)0);
		prop(host, oid, "ownertype", (int64_t)0);
		prop(host, oid, "blocktype", (int64_t)0);
		prop(host, oid, "hitpoints", Variant());
		row->hp = Variant();
		presentation_of(host)->attack(oid, "sc.eassassin", 1, 264, tok(now));
	}

	void assassin_ghost_step(int64_t oid, Dictionary u, double dt) {
		Actor *row = host->actor(oid);
		if (py::truthy(pget(u, "ghost_cancelled"))) {
			if (clear(host, rect(*row), { oid })) {
				assassin_burst(oid, u, false);
				return;
			}
			if (is_nil(u["target_point"])) {
				return;
			}
		}
		Variant motion_v = pget(u, "ghost_motion");
		if (py::truthy(motion_v)) {
			Dictionary motion = motion_v;
			double fr = std::min(1., (now - num(motion["start"])) / num(motion["duration"]));
			Array o = motion["origin"], e = motion["end"];
			double px = num(o[0]) + (num(e[0]) - num(o[0])) * fr, py_ = num(o[1]) + (num(e[1]) - num(o[1])) * fr;
			double old[2] = { row->pos[0], row->pos[1] };
			row->pos[0] = px;
			row->pos[1] = py_;
			row->pos_int[0] = row->pos_int[1] = false;
			row->vel[0] = dt ? (px - old[0]) / dt : 0.;
			row->vel[1] = dt ? (py_ - old[1]) / dt : 0.;
			if (fr >= 1) {
				row->vel[0] = row->vel[1] = 0.;
				u["ghost_motion"] = Variant();
				u["ghost_at"] = num(motion["start"]) + num(motion["duration"]) + f("assassin_pause_s");
			}
			return;
		}
		if (now < num(u["ghost_at"])) {
			return;
		}
		Variant tpv = pget(u, "target_point");
		if (is_nil(tpv)) {
			if (clear(host, rect(*row), { oid })) {
				assassin_burst(oid, u, false);
			}
			return;
		}
		Array tp = tpv;
		std::array<double, 2> point{ num(tp[0]), num(tp[1]) };
		auto c = center(*row);
		bool near = dist(point[0], point[1], c[0], c[1]) <= f("assassin_manifest_px") * 256;
		if (pnum(u, "ghost_moves", 0) && near && clear(host, rect(*row), { oid })) {
			assassin_burst(oid, u);
			return;
		}
		double w = row->w(), h = row->h();
		std::array<double, 2> desired = point;
		if (!clear(host, { point[0] - w / 2, point[1] - h / 2, w, h }, { oid })) {
			std::vector<std::array<double, 2>> candidates;
			for (int r : { 32, 64, 96, 128 }) {
				for (int i = 0; i < 8; i++) {
					double a = (double)i * PI / 4;
					std::array<double, 2> p{ point[0] + std::cos(a) * r * 256, point[1] + std::sin(a) * r * 256 };
					if (clear(host, { p[0] - w / 2, p[1] - h / 2, w, h }, { oid })) {
						candidates.push_back(p);
					}
				}
			}
			if (!candidates.empty()) {
				desired = candidates[0];
				double bd = dist(c[0], c[1], desired[0], desired[1]);
				for (auto &p : candidates) {
					double d = dist(c[0], c[1], p[0], p[1]);
					if (d < bd) {
						bd = d;
						desired = p;
					}
				}
			}
		}
		double distance = dist(c[0], c[1], desired[0], desired[1]);
		int64_t duration_ms = std::max((int64_t)1, py::round(1000 * std::max(f("assassin_ghost_min_step_s"), distance / f("assassin_ghost_speed"))));
		int64_t px = py::round(desired[0] - (c[0] - row->pos[0])), py_ = py::round(desired[1] - (c[1] - row->pos[1]));
		u["ghost_motion"] = dict({ { "start", now }, { "duration", (double)duration_ms / 1000. }, { "origin", pos_of(*row) }, { "end", arr({ px, py_ }) } });
		row->props["move"] = dict({ { "to", dict({ { "xmp", px }, { "ymp", py_ }, { "dt", duration_ms } }) } });
		int64_t offset = host->in_step ? host->slice_ms : 0;
		host->batch.modify(oid, "MOVE_TO", Variant(), Variant(), Variant(), "Linear", dict({ { "xmp_", px }, { "ymp_", py_ }, { "dt_", duration_ms } }), offset);
		int64_t facing = (double)px >= row->pos[0] ? 0 : 180;
		if (!same(row->props.get("facing", Variant()), facing)) {
			row->props["facing"] = facing;
			host->batch.modify(oid, "FACING", facing, Variant(), Variant(), String(), Variant(), offset);
		}
		u["ghost_moves"] = py::to_int(pget(u, "ghost_moves", (int64_t)0)) + 1;
	}

	void assassin_burst(int64_t oid, Dictionary u, bool attack_ = true) {
		Actor *row = host->actor(oid);
		stop_motion(host, oid);
		u["ghost_motion"] = Variant();
		prop(host, oid, "vid", "sc.assassin");
		row->hp = u["saved_hp"];
		prop(host, oid, "damage", elite_hit(host, 35));
		prop(host, oid, "hitpoints", row->hp);
		prop(host, oid, "ownertype", (int64_t)2);
		prop(host, oid, "blocktype", (int64_t)1);
		u.erase("ghost_cancelled");
		u["phase"] = !is_nil(u["target"]) ? "chase" : "patrol";
		u["busy"] = attack_ ? now + .396 : 0.;
		u["next"] = now + f("assassin_visible_s");
		if (!attack_) {
			prop(host, oid, "animprops", Variant());
			return;
		}
		presentation_of(host)->attack(oid, "sc.assassin", 2, 396, tok(now));
		Array axis = fit["burst_axis_mp_s"];
		int64_t low = py::round(num(axis[0]) / 1000), high = py::round(num(axis[1]) / 1000);
		for (int i = 0; i < 8; i++) {
			double vx = (double)rng().randint(low, high) * 1000.;
			double vy = (double)rng().randint(low, high) * 1000.;
			auto o = origin(oid, "sc.burst");
			projectiles.spawn("sc.burst", o[0], o[1], vx, vy, 0);
		}
		count("bursts");
	}

	// ----------------------------------------------------------- monks

	void find_orbs(int64_t oid) {
		Dictionary u = unit(oid);
		Array orbs = u["orbs"];
		for (int64_t child : std::vector<int64_t>(host->actors.order)) {
			Actor *row = host->actor(child);
			if (row == nullptr || row->vid != "sc.monkb") {
				continue;
			}
			Dictionary m = py::truthy(row->props.get("move", Variant())) ? (Dictionary)row->props["move"] : Dictionary();
			Dictionary rel = pget(m, "relativeto", Dictionary());
			Variant owner = rel.has("objid") ? rel["objid"] : Variant(row->has_creator ? row->creator : (int64_t)0);
			bool mine = py::eq(owner, oid);
			if (!mine && projectiles.has(child)) {
				Dictionary s = projectiles.shot(child);
				mine = py::eq(s["owner"], oid) && !is_nil(s["orbit"]);
			}
			if (mine) {
				add_actor(child);
				if (!orbs.has(child)) {
					orbs.push_back(child);
				}
			}
		}
		if (!u.has("refill_at")) {
			u["refill_at"] = now;
		}
	}

	void monk_refill(int64_t oid, Dictionary u) {
		Array orbs = u["orbs"], kept;
		for (int64_t i = 0; i < orbs.size(); i++) {
			int64_t x = orbs[i];
			if (projectiles.has(x) && !is_nil(projectiles.shot(x)["orbit"])) {
				kept.push_back(x);
			}
		}
		u["orbs"] = kept;
		if (kept.size() >= 8 || now + 1e-9 < pnum(u, "refill_at", now) || py::truthy(pget(u, "monk_firing"))) {
			return;
		}
		Dictionary model = dict({ { "xmp", (int64_t)5120 }, { "ymp", (int64_t)9216 }, { "radiusamp", (int64_t)20480 }, { "period", (int64_t)2000 }, { "pos", (int64_t)1000 } });
		Actor *parent = host->actor(oid);
		int64_t child = host->create("sc.monkb", parent->pos[0] + 5120 - 20480, parent->pos[1] + 9216, oid,
				dict({ { "lifetime", (int64_t)0 }, { "invulnerable", true }, { "blocktype", (int64_t)0 }, { "removetype", (int64_t)0 },
						{ "move", dict({ { "relativeto", dict({ { "objid", oid } }) }, { "elliptical", model } }) } }));
		projectiles.adopt(child, oid, std::nullopt, 0., false, PI - now * PI);
		presentation_of(host)->attack(child, "sc.monkb", 1, 264, "'birth'");
		kept.push_back(child);
		u["refill_at"] = now + f("monk_orb_interval_s");
	}

	void monk_attack(int64_t oid, Dictionary u, std::array<double, 2> point, double delay = 0.) {
		Array orbs = ((Array)u["orbs"]).duplicate();
		if (orbs.size() < 8 || py::truthy(pget(u, "monk_firing"))) {
			return;
		}
		Array choices = fit["monk_mode_choices"];
		String mode = choices[rng().choice_index(choices.size())];
		auto c = center(*host->actor(oid));
		double aim = std::atan2(point[1] - c[1], point[0] - c[0]);
		double phase = mode == "radial" ? rng().uniform(0., 2 * PI) : 0.;
		u["monk_firing"] = true;
		u["monk_prepare_until"] = now + delay;
		u["monk_aim"] = pt(point[0], point[1]);
		u["next"] = now + std::max(delay, f("monk_interval_s"));
		for (int64_t index = 0; index < orbs.size(); index++) {
			double angle;
			if (mode == "radial") {
				angle = phase + (double)index * PI / 4;
			} else if (mode == "sequential") {
				angle = aim - radians(40) + (double)index * PI / 16;
			} else {
				angle = aim + radians(-15 + (double)index * 30 / 7);
			}
			queue(oid, delay + (mode == "sequential" ? (double)index * .25 : 0.), "monk_release",
					dict({ { "child", orbs[index] }, { "angle", angle }, { "first", index == 0 }, { "last", index == orbs.size() - 1 } }));
		}
		count("monk_preparations");
	}

	// ----------------------------------------------------------- queued actions

	void emit(Dictionary event) {
		int64_t oid = event["owner"];
		String kind = event["kind"];
		Actor *row = host->actor(oid);
		if (row == nullptr) {
			return;
		}
		if (kind == "laser_damage") {
			int64_t remaining = py::round((num(event["ends"]) - now) * 1000);
			if (remaining <= 0) {
				return;
			}
			Array points = event["points"];
			for (int64_t i = 0; i < points.size(); i++) {
				Array p = points[i];
				int64_t child = host->create("", num(p[0]) - 8 * 256, num(p[1]) - 8 * 256, 0,
						dict({ { "wmp", (int64_t)4096 }, { "hmp", (int64_t)4096 }, { "damage", elite_hit(host, 35) }, { "draw", false }, { "lifetime", remaining } }));
				own(child);
				effects.insert(child);
				host->created_at_end(child);
			}
		} else if (kind == "hunter_birth") {
			if (!urns.has(oid)) {
				return;
			}
			Dictionary urn = urns[oid];
			Array off = fit["urn_birth_offset_px"];
			int64_t child = host->create("sc.hunter", row->pos[0] + num(off[0]) * 256, row->pos[1] + num(off[1]) * 256, oid);
			host->actor(child)->tags["_sc_new_hunter"] = true;
			host->actor(child)->tags["_sc_reserved_slot"] = event["slot"];
			add_actor(child);
			unit(child)["lineage"] = arr({ oid, event["slot"] });
			((Dictionary)urn["slots"])[event["slot"]] = child;
			presentation_of(host)->attack(child, "sc.hunter", 1, 1320, "'birth'");
		} else if (kind == "golemb") {
			Box b = rect(*row);
			Dictionary ball = host->template_props("sc.golemb");
			bool high = py::eq(event.get("variant", Variant()), (int64_t)9);
			double side = high ? 180. : 96., down = high ? -192. : 74.;
			double direction = num(event["direction"]);
			double ox = b.x + b.w / 2 + direction * side * 256 - num(ball["wmp"]) / 2, oy = b.y + b.h / 2 + down * 256 - num(ball["hmp"]) / 2;
			double vx = direction > 0 ? 136000. : -137000.;
			projectiles.spawn("sc.golemb", ox, oy, vx, 0., oid, 200000., true);
		} else if (kind == "sliver") {
			int64_t facing = py::round(degrees(num(event["angle"])));
			double angle = radians((double)facing);
			auto v = ScProjectiles::wire_velocity((int64_t)(std::cos(angle) * 25000), (int64_t)(std::sin(angle) * 25000));
			auto o = origin(oid, "sc.sliver");
			int side = py::eq(row->props.get("facing", (int64_t)0), (int64_t)180) ? -1 : 1;
			std::array<double, 2> target{ o[0] + side * 86 * 256, o[1] - 29 * 256 };
			Dictionary p = host->template_props("sc.sliver");
			for (int axis = 0; axis < 2; axis++) {
				std::array<double, 2> end = o;
				end[axis] = target[axis];
				auto hit = sweep(terrain, o[0], o[1], end[0], end[1], num(p["wmp"]), num(p["hmp"]), { oid });
				o[axis] += (end[axis] - o[axis]) * (hit ? std::max(0., hit->first - 1e-7) : 1.);
			}
			projectiles.spawn("sc.sliver", o[0], o[1], (double)v[0], (double)v[1], oid, 0., false, dict({ { "facing", facing } }));
		} else if (kind == "shard") {
			double vx = std::floor(row->vel[0] / 1000) * 1000.;
			auto o = origin(oid, "sc.shard");
			int side = py::eq(row->props.get("facing", (int64_t)0), (int64_t)180) ? -1 : 1;
			o[0] += side * 256;
			std::array<double, 2> end{ o[0], o[1] + 51 * 256 };
			Dictionary p = host->template_props("sc.shard");
			auto hit = sweep(terrain, o[0], o[1], end[0], end[1], num(p["wmp"]), num(p["hmp"]), { oid });
			o[1] += (end[1] - o[1]) * (hit ? std::max(0., hit->first - 1e-7) : 1.);
			Dictionary changes;
			if (event.has("variant")) {
				changes = dict({ { "animprops", dict({ { "animid", event["variant"] }, { "time", (int64_t)198 } }) } });
			}
			projectiles.spawn("sc.shard", o[0], o[1], vx, 0., oid, f("shard_gravity"), false, changes);
		} else if (kind == "monk_release") {
			int64_t child = event["child"];
			Variant uv = units.get(oid, Variant());
			if (projectiles.has(child)) {
				Dictionary s = projectiles.shot(child);
				if (py::truthy(event.get("first", false))) {
					count("monk_volleys");
				}
				auto v = ScProjectiles::wire_velocity(py::round(std::cos(num(event["angle"])) * 20000), py::round(std::sin(num(event["angle"])) * 20000));
				s["orbit"] = Variant();
				s["vx"] = elite_run(host) ? Variant(elite_speed(host, (double)v[0])) : Variant(v[0]);
				s["vy"] = elite_run(host) ? Variant(elite_speed(host, (double)v[1])) : Variant(v[1]);
				s["expiry"] = now + 8.;
				s["born"] = now;
				prop(host, child, "blocktype", (int64_t)4);
				prop(host, child, "removetype", (int64_t)3);
				presentation_of(host)->sound(child, "sc.monkshoot", tok(now));
				if (uv.get_type() == Variant::DICTIONARY) {
					Array orbs = ((Dictionary)uv)["orbs"];
					orbs.erase(child);
				}
			}
			if (uv.get_type() == Variant::DICTIONARY && py::truthy(event["last"])) {
				Dictionary u = uv;
				u["monk_firing"] = false;
				u["refill_at"] = now + f("monk_refill_s");
			}
		}
	}

	// ----------------------------------------------------------- step

	void step(double dt) override {
		now = host->room_time;
		if (host->mechanics) {
			mechanics_pre_physics(host, dt);
			carry(platform_deltas(host), dt);
		}
		terrain = geometry(host);
		auto live = players(host);
		respawn();
		emitters_step();
		urn_step(dt);
		Array keys = units.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			int64_t oid = keys[i];
			if (!units.has(oid)) {
				continue;
			}
			if (host->actor(oid) == nullptr) {
				units.erase(oid);
				continue;
			}
			Dictionary u = units[oid];
			if (u["phase"] == Variant("manifest")) {
				if (now < num(u["busy"])) {
					continue;
				}
				manifest_end(oid, u);
			}
			const PlayerState *target = scan(oid, u, live);
			if (!py::truthy(u["active"])) {
				continue;
			}
			if (target == nullptr && now >= num(u["patrol_until"]) && now >= num(u["lock"])) {
				u["patrol_until"] = now + f("patrol_leg_s");
				Actor *row = host->actor(oid);
				double hx = num(((Array)u["home"])[0]);
				if (u["vid"] != Variant("sc.tank") && std::fabs(row->pos[0] - hx) > f("patrol_px") * 256) {
					u["direction"] = row->pos[0] < hx ? (int64_t)1 : (int64_t)-1;
				}
			}
			if (u["vid"] == Variant("sc.hunter")) {
				hunter(oid, u, dt, target);
			} else if (in(GROUND, u["vid"])) {
				weapons(oid, u, target);
				if (host->actor(oid) != nullptr) {
					ground_body(oid, u, dt, target);
				}
			} else {
				if (u["vid"] == Variant("sc.monk")) {
					monk_refill(oid, u);
				}
				weapons(oid, u, target);
				if (host->actor(oid) != nullptr) {
					fly(oid, u, dt, target);
				}
			}
		}
		Array ready = pending;
		pending = Array();
		for (int64_t i = 0; i < ready.size(); i++) {
			Dictionary event = ready[i];
			if (now + 1e-9 >= num(event["at"])) {
				emit(event);
			} else {
				pending.push_back(event);
			}
		}
		projectiles.step(dt, terrain);
	}

	void emitters_step() {
		for (int64_t i = 0; i < emitters.size(); i++) {
			Dictionary emitter = emitters[i];
			if (now + 1e-9 < num(emitter["next"])) {
				continue;
			}
			Dictionary profile = emitter["profile"];
			Array births = profile["births"];
			Dictionary birth = births[rng().choice_index(births.size())];
			Dictionary parameters = ((Dictionary)profile["sin"]).duplicate(false);
			parameters["angle"] = profile["angle"];
			parameters["offset"] = birth["offset"];
			projectiles.spawn_sinusoid("sc.wraith", birth["pos_mp"], parameters, 0, f("wraith_life_s"));
			count("wraith_emissions");
			Array interval = emitter["interval"];
			emitter["next"] = now + rng().uniform(num(interval[0]), num(interval[1]));
		}
	}

	// One moving platform's step for carry(): its key, old and new corner, width.
	struct PlatformDelta {
		Variant key;
		double old_x, old_y, new_x, new_y, w;
	};
	void carry(const Dictionary &deltas, double dt, bool ground_families_only = false) {
		// The platforms' steps and each unit's box and support are read once
		// rather than once per (unit, platform) pair: nothing in the pair loop
		// writes them before its break. MEASURED 2026-11-10: the pair loop's
		// Dictionary reads were a third of the server's main thread with two
		// players in two Cathedral rooms (SC lag session). Same results.
		std::vector<PlatformDelta> platforms;
		bool platforms_read = false;
		Array keys = units.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary u = units[keys[i]];
			String vid = u["vid"];
			bool ground_family = vid == "sc.skeleton" || vid == "sc.tank" || vid == "sc.golem" || vid == "sc.egolem";
			if (ground_families_only && !ground_family) {
				continue;
			}
			int64_t oid = keys[i];
			Actor *row = host->actor(oid);
			if (row == nullptr || !py::truthy(pget(u, "grounded"))) {
				continue;
			}
			if (!platforms_read) {
				platforms_read = true;
				Array dk = deltas.keys();
				platforms.reserve(dk.size());
				for (int64_t j = 0; j < dk.size(); j++) {
					Array d = deltas[dk[j]];
					Array old = d[0], nw = d[1], size = d[2];
					platforms.push_back({ dk[j], num(old[0]), num(old[1]), num(nw[0]), num(nw[1]), num(size[0]) });
				}
			}
			if (platforms.empty()) {
				continue;
			}
			Box b = rect(*row);
			Variant support = pget(u, "support");
			bool has_support = !is_nil(support);
			for (const PlatformDelta &p : platforms) {
				bool supported = has_support && py::eq(p.key, support);
				if (supported || (std::fabs(b.y + b.h - p.old_y) <= 2 && b.x < p.old_x + p.w && b.x + b.w > p.old_x)) {
					double px = row->pos[0] + p.new_x - p.old_x, py_ = row->pos[1] + p.new_y - p.old_y;
					if (ground_family) {
						if (dt > 0) {
							move(host, oid, px, py_, dt);
						} else {
							place(host, oid, px, py_);
						}
					} else {
						row->pos[0] = px;
						row->pos[1] = py_;
						row->pos_int[0] = row->pos_int[1] = false;
					}
					break;
				}
			}
		}
	}

	std::array<double, 2> ground_respawn_point(Dictionary event) {
		Array home = event["home"];
		Variant support = pget(event, "home_support");
		if (is_nil(support)) {
			return { num(home[0]), num(home[1]) };
		}
		Dictionary props = event["props"];
		double w = pnum(props, "wmp", 0), h = pnum(props, "hmp", 0);
		Actor *platform = host->actor(py::to_int(support));
		if (platform != nullptr && !platform->dead && is_terrain(*platform)) {
			Array off = event["home_offset"];
			double px = platform->pos[0] + num(off[0]), py_ = platform->pos[1] + num(off[1]);
			TRow t{ platform->id, platform->pos[0], platform->pos[1], platform->w(), platform->h(), 0,
				py::to_int(platform->props.get("shapetype", (int64_t)0)) };
			auto top = top_of(t, px, w);
			if (top && std::fabs(*top - py_ - h) <= 2 && clear(host, { px, py_, w, h })) {
				return { px, py_ };
			}
		}
		std::optional<std::tuple<int, double, int64_t, double, double>> best;
		for (const TRow &t : geometry(host)) {
			Actor *a = host->actor(t.oid);
			if (in(BODIES, a->vid) || in(SHOTS, a->vid)) {
				continue;
			}
			double px = t.w >= w ? std::max(t.x, std::min(num(home[0]), t.x + t.w - w)) : t.x + (t.w - w) / 2;
			auto top = top_of(t, px, w);
			if (!top) {
				continue;
			}
			double py_ = *top - h;
			if (clear(host, { px, py_, w, h })) {
				bool below_home = std::fabs(px - num(home[0])) <= 1 && *top >= num(home[1]) + h - 2;
				std::tuple<int, double, int64_t, double, double> c{ below_home ? 0 : 1, dist(num(home[0]), num(home[1]), px, py_), t.oid, px, py_ };
				if (!best || c < *best) {
					best = c;
				}
			}
		}
		if (best) {
			return { std::get<3>(*best), std::get<4>(*best) };
		}
		return { num(home[0]), num(home[1]) };
	}

	void respawn() {
		Array list = respawns.duplicate();
		for (int64_t i = 0; i < list.size(); i++) {
			Dictionary event = list[i];
			if (now < num(event["at"])) {
				continue;
			}
			respawns.erase(event);
			Array home = event["home"];
			std::array<double, 2> point{ num(home[0]), num(home[1]) };
			String vid = event["vid"];
			if (vid == "sc.skeleton" || vid == "sc.tank" || vid == "sc.golem" || vid == "sc.egolem") {
				point = ground_respawn_point(event);
			}
			int64_t oid = host->create(vid, point[0], point[1], 0, event["props"]);
			add_actor(oid);
			Dictionary u = unit(oid);
			u["guardian"] = py::truthy(pget(event, "guardian", false)) ? pget(event, "guardian") : Variant(false);
			if (vid == "sc.skeleton" && (pget(event, "skeleton_variant") == Variant("cleave") || pget(event, "skeleton_variant") == Variant("thrust"))) {
				u["variant"] = event["skeleton_variant"];
			}
			if (is_ghost(vid)) {
				manifest_begin(oid, u);
			}
			count("respawns");
			if (vid == "sc.skeleton") {
				presentation_of(host)->attack(oid, "sc.skeleton", 0, 660, "'respawn'");
			}
		}
	}

	void retire(int64_t oid, const Variant &reason = "INTERNAL", bool native = false) {
		if (retired.count(oid)) {
			return;
		}
		Actor *row = host->actor(oid);
		Variant uv = units.get(oid, Variant());
		units.erase(oid);
		retired.insert(oid);
		owned.erase(oid);
		effects.erase(oid);
		Array kept;
		for (int64_t i = 0; i < pending.size(); i++) {
			if (!py::eq(((Dictionary)pending[i])["owner"], oid)) {
				kept.push_back(pending[i]);
			}
		}
		pending = kept;
		bool dead = reason == Variant("HITPOINTS") || reason == Variant("hitpoints") || (reason.get_type() == Variant::INT && (int64_t)reason == 2);
		if (dead && uv.get_type() == Variant::DICTIONARY && row != nullptr) {
			Dictionary u = uv;
			mechanics_mark_killed(host, oid);
			count("deaths");
			bool guardian_repeat = py::truthy(pget(u, "guardian")) && guardian_rewarded;
			if (py::truthy(pget(u, "guardian"))) {
				mechanics_guardian_defeated(host, guardian_id);
				guardian_rewarded = true;
			}
			Variant lineage = pget(u, "lineage");
			if (py::truthy(lineage) && urns.has(((Array)lineage)[0])) {
				Array l = lineage;
				Dictionary urn = urns[l[0]];
				((Dictionary)urn["slots"]).erase(l[1]);
				((Dictionary)urn["due"])[l[1]] = now + f("respawn_s");
			} else if (u["vid"] != Variant("sc.hunter")) {
				Dictionary p = py::deepcopy(u["initial"]);
				p["vid"] = u["vid"];
				p["hitpoints"] = has_vital(u["vid"]) ? Variant(elite_health(host, vitals(u["vid"]))) : pget(p, "hitpoints", (int64_t)1);
				p.erase("animprops");
				Dictionary event = dict({ { "at", now + f("respawn_s") }, { "vid", u["vid"] }, { "home", u["home"] }, { "props", p }, { "guardian", pget(u, "guardian") } });
				if (u["vid"] == Variant("sc.skeleton")) {
					event["skeleton_variant"] = u["variant"];
				}
				String vid = u["vid"];
				if ((vid == "sc.skeleton" || vid == "sc.tank" || vid == "sc.golem" || vid == "sc.egolem") && !is_nil(pget(u, "home_support"))) {
					event["home_support"] = u["home_support"];
					event["home_offset"] = u["home_offset"];
				}
				respawns.push_back(event);
			}
			if (host->supplies && !guardian_repeat) {
				auto c = center(*row);
				host->supplies->killed(c[0], c[1]);
			}
		}
		if (uv.get_type() == Variant::DICTIONARY && ((Dictionary)uv)["vid"] == Variant("sc.monk")) {
			Array orbs = ((Array)((Dictionary)uv)["orbs"]).duplicate();
			for (int64_t i = 0; i < orbs.size(); i++) {
				projectiles.retire(orbs[i]);
			}
		}
		host->retire(oid, reason, native);
	}

	bool feedback(const Dictionary &event) override {
		Variant victim = event.has("victim") ? event["victim"] : event.get("objid", (int64_t)0);
		int64_t oid = py::truthy(victim) ? py::to_int(victim) : 0;
		if (projectiles.feedback(event)) {
			return true;
		}
		if (retired.count(oid)) {
			return true;
		}
		if (!owned.count(oid)) {
			return false;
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
		if (kind == Variant("damage")) {
			if (is_nil(row->hp) || py::truthy(row->props.get("invulnerable", Variant()))) {
				return true;
			}
			row->hp = std::max((int64_t)0, py::to_int(row->hp) - std::max((int64_t)0, py::to_int(event.get("value", (int64_t)0))));
			prop(host, oid, "hitpoints", row->hp);
			if (py::to_int(row->hp) == 0) {
				retire(oid, "HITPOINTS");
			}
		} else if (kind == Variant("destroy")) {
			retire(oid, event.get("reason", "INTERNAL"), true);
		}
		return true;
	}

	bool expire(int64_t oid) override {
		if (projectiles.expire(oid)) {
			return true;
		}
		if (!owned.count(oid)) {
			return false;
		}
		retire(oid, "LIFETIME");
		return true;
	}

	void resume(double elapsed_s) {
		now = host->room_time;
		carry(platform_deltas(host), 0., true);
		for (int64_t i = 0; i < emitters.size(); i++) {
			Dictionary emitter = emitters[i];
			if (num(emitter["next"]) <= now) {
				Array interval = emitter["interval"];
				emitter["next"] = now + rng().uniform(num(interval[0]), num(interval[1]));
			}
		}
		respawn();
		for (int64_t i = 0; i < pending.size(); i++) {
			Dictionary event = pending[i];
			if (event["kind"] == Variant("hunter_birth") && urns.has(event["owner"])) {
				((Dictionary)((Dictionary)urns[event["owner"]])["slots"]).erase(event["slot"]);
			}
		}
		pending.clear();
		Array keys = units.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			int64_t oid = keys[i];
			Dictionary u = units[oid];
			u["target"] = Variant();
			u["target_point"] = Variant();
			u["scan"] = now;
			u["monk_firing"] = false;
			u["vx"] = 0.;
			u["vy"] = 0.;
			if (u["phase"] == Variant("manifest")) {
				if (now < num(u["busy"])) {
					continue;
				}
				manifest_end(oid, u);
			}
			u["busy"] = 0.;
			u["lock"] = 0.;
			u["next"] = std::max(num(u["next"]), now + .1);
			if (u["phase"] == Variant("chase")) {
				u["phase"] = "patrol";
			}
			if (u["phase"] == Variant("ghost")) {
				u["ghost_motion"] = Variant();
				u["ghost_cancelled"] = true;
				u["ghost_at"] = now + f("assassin_ghost_wait_s");
				if (clear(host, rect(*host->actor(oid)), { oid })) {
					assassin_burst(oid, u, false);
				}
			}
			for (const char *k : { "slam", "dive_until", "scout_phase", "steer", "jump_vx", "jump_surface" }) {
				u.erase(k);
			}
			prop(host, oid, "animprops", Variant());
			int64_t pose = in(GROUND, u["vid"]) ? (py::truthy(pget(u, "grounded")) ? 5 : 1) : u["vid"] == Variant("sc.flytank") ? 3 : 2;
			prop(host, oid, "pose", pose);
			if (u["vid"] == Variant("sc.monk") && u.has("monk_motion_epoch")) {
				monk_fly(oid, u, 0.);
			}
			stop_motion(host, oid);
		}
		Array sk = projectiles.shots.keys();
		for (int64_t i = 0; i < sk.size(); i++) {
			projectiles.expire_due(sk[i]);
		}
		projectiles.resume_orbits();
		for (int64_t oid : std::vector<int64_t>(effects.begin(), effects.end())) {
			bool due = host->wire_lifetime_due(oid) == 1;
			retire(oid, due ? "LIFETIME" : "INTERNAL");
		}
	}

	Dictionary status() override {
		Dictionary families, states;
		Array keys = units.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary u = units[keys[i]];
			families[u["vid"]] = py::to_int(families.get(u["vid"], (int64_t)0)) + 1;
		}
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary u = units[keys[i]];
			states[u["phase"]] = py::to_int(states.get(u["phase"], (int64_t)0)) + 1;
		}
		int64_t respawning = respawns.size();
		Array uk = urns.keys();
		for (int64_t i = 0; i < uk.size(); i++) {
			respawning += ((Dictionary)((Dictionary)urns[uk[i]])["due"]).size();
		}
		return dict({ { "alive", (int64_t)units.size() }, { "families", families }, { "urns", (int64_t)urns.size() }, { "respawning", respawning },
				{ "projectiles", (int64_t)projectiles.shots.size() }, { "effects", (int64_t)effects.size() }, { "wraith_emitters", (int64_t)emitters.size() },
				{ "states", states }, { "counts", counts.duplicate(false) },
				{ "evidence", "OBS actions/lifecycles/emit counts; USER independent distance and scan state, through-wall search, no damage wake, 120s respawn; FIT radii/periods/navigation/random choices" } });
	}

	void terrain_ids(const std::set<int64_t> &terrain_set, std::set<int64_t> &out) const override {
		Array o, r, e, sk, tr;
		for (int64_t v : owned) {
			o.push_back(v);
		}
		for (int64_t v : retired) {
			r.push_back(v);
		}
		for (int64_t v : effects) {
			e.push_back(v);
		}
		for (auto &k : seen) {
			sk.push_back(arr({ py::str(std::get<0>(k)), std::get<1>(k), py::str(std::get<2>(k)) }));
		}
		for (const TRow &t : terrain) {
			tr.push_back(arr({ t.oid, arr({ t.x, t.y, t.w, t.h }), t.kind, t.shape }));
		}
		for (const Variant &v : { Variant(fit), Variant(policies), Variant(units), Variant(urns), Variant(pending), Variant(respawns), Variant(o), Variant(r),
					 Variant(e), Variant(sk), Variant(counts), Variant(tr), Variant(urn_counts), Variant(emitters), Variant(manifest_choices) }) {
			terrain_visit(v, terrain_set, out);
		}
	}
};

std::unique_ptr<Controller> make_enemies(ActorSession *host) { return std::make_unique<ScEnemies>(host); }
static ScEnemies *enemies_of(ActorSession *host) { return static_cast<ScEnemies *>(host->enemies.get()); }
void enemies_resume(ActorSession *host, double elapsed) { enemies_of(host)->resume(elapsed); }
std::vector<int64_t> enemy_effects(ActorSession *host) {
	auto *e = enemies_of(host);
	return std::vector<int64_t>(e->effects.begin(), e->effects.end());
}
std::vector<int64_t> released_monk_orbs(ActorSession *host) {
	std::vector<int64_t> out;
	auto *e = enemies_of(host);
	Array keys = e->projectiles.shots.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Dictionary s = e->projectiles.shots[keys[i]];
		if (s["vid"] == Variant("sc.monkb") && is_nil(s["orbit"])) {
			out.push_back(keys[i]);
		}
	}
	return out;
}
// _clear_transients: shots / mechanics / enemies / the host retire it
bool retire_transient(ActorSession *host, int64_t oid) {
	auto *e = enemies_of(host);
	if (e->projectiles.has(oid)) {
		e->projectiles.retire(oid, "INTERNAL", true);
	} else if (mechanics_retire_transient(host, oid)) {
	} else if (e->owned.count(oid)) {
		e->retire(oid, "INTERNAL", true);
	} else {
		host->retire(oid, "INTERNAL", true);
	}
	return true;
}

} // namespace rooms

// ScRunLiveSession.create_runtime for an exploration room
std::unique_ptr<Runtime> exploration(Transport *server, RoomInstance *instance, Bridge *bridge, Pack *pack, std::string *error) {
	auto session = std::make_unique<ActorSession>(server, instance, bridge, pack, "sc_run", rooms::make_enemies, rooms::make_mechanics,
			[](ActorSession *host) { return std::make_unique<rooms::ScPresentation>(host); });
	if (!session->error.empty()) {
		*error = session->error;
	}
	return session;
}

} // namespace sc
} // namespace fullrun
