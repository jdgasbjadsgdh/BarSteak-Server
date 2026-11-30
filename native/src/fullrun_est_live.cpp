// The Elite Jungle's exploration rooms in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/est_run/enemies.py ExplorationEnemies (with the
// jungle_common/session.py JungleRoomActors fauna it inherits, and the
// borrowed JungleMidLiveSession._cocoon_tick/_spawn_egg and
// JungleBossLiveSession._snake_tick), mechanics.py ExplorationMechanics,
// presentation.py Presentation, and live/terrain.py GroundMotion for frogs.
// Same draws from the room's random.Random, same dict orders, same wire.

#include "fullrun_est_live.h"

#include "fullrun_jungle.h"

#include "fullrun_dumb.h"
#include "fullrun_gen.h"
#include "fullrun_pylit.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <optional>
#include <set>

using namespace godot;

namespace fullrun {
namespace est {

namespace {

using namespace jungle;

// ------------------------------------------------------------ presentation

const char *sound_for(const String &vid) {
	if (vid == "jungle.stinger") return "jungle.stingergen";
	if (vid == "jungle.drops") return "jungle.dropsgen";
	if (vid == "jungle.pollen") return "jungle.pollengen";
	if (vid == "jungle.spitegg") return "jungle.egggen";
	if (vid == "jungle.larva") return "jungle.eggcrack";
	if (vid == "jungle.spitter") return "jungle.chrysalispop";
	if (vid == "jungle.swirlbb") return "jungle.swirlbshoot";
	return nullptr;
}

struct ActionSpec {
	int64_t anim, duration;
	const char *sound;
};
ActionSpec action_spec(const std::string &name) {
	static const std::map<std::string, ActionSpec> table = {
		{ "wasp", { 1, 924, nullptr } },
		{ "fly", { 1, 528, nullptr } },
		{ "nest", { 2, 1188, nullptr } },
		{ "frog_tongue", { 1, 2574, "jungle.frogtongue" } },
		{ "nest_right", { 3, 1188, nullptr } },
		{ "nest_center", { 4, 1188, nullptr } },
		{ "spider_drop", { 1, 1056, "jungle.spiderdrop" } },
		{ "pinwheel", { 1, 2706, nullptr } },
		{ "turtle_drop", { 1, 1254, nullptr } },
		{ "turtle_drop_fast", { 2, 1254, nullptr } },
		{ "spitter", { 1, 1716, nullptr } },
		{ "pincer", { 0, 2500, "jungle.pincerattack" } },
	};
	return table.at(name);
}

// presentation.py Presentation
class EstPresentation : public Presentation {
public:
	explicit EstPresentation(ActorSession *p_host) : host(p_host) {}
	ActorSession *host;
	std::set<std::string> seen;
	std::deque<std::string> order;

	bool once(const std::string &key) {
		if (seen.count(key)) {
			return false;
		}
		seen.insert(key);
		order.push_back(key);
		if (order.size() > 4096) {
			seen.erase(order.front());
			order.pop_front();
		}
		return true;
	}

	void body_created(int64_t oid) override {
		Actor *row = host->actor(oid);
		if (row == nullptr || !once("create|" + std::to_string(oid))) {
			return;
		}
		String vid = row->vid;
		if (vid == "jungle.stinger" || vid == "jungle.drops" || vid == "jungle.pollen") {
			host->batch.sound(oid, sound_for(vid), 0);
		}
		if (vid == "jungle.pollen") {
			host->batch.animprops(oid, 2, 660, false, 0);
			row->props["wmp"] = (int64_t)(34 * 256);
			host->batch.modify(oid, (int64_t)8, (int64_t)34, Variant(), Variant(), String(), Variant(), 0);
		}
	}

	bool action(int64_t oid, const std::string &name, const std::string &token) {
		if (!once("action|" + std::to_string(oid) + "|" + name + "|" + token)) {
			return false;
		}
		ActionSpec a = action_spec(name);
		host->batch.animprops(oid, a.anim, a.duration, false, 0);
		if (a.sound) {
			host->batch.sound(oid, a.sound, 0);
		}
		return true;
	}

	void sound(int64_t oid, const String &name, const std::string &token) {
		if (once("sound|" + std::to_string(oid) + "|" + py::utf8(name) + "|" + token)) {
			host->batch.sound(oid, name, 0);
		}
	}
};

std::string token_of(double t) { return "f:" + repr_double(t); }

// ------------------------------------------------------------- the fauna

std::string species_of(const String &vid) {
	static const std::map<std::string, std::string> table = {
		{ "jungle.skitterup", "skitter" }, { "jungle.skitterdown", "skitter" }, { "jungle.skitterp", "pod" }, { "jungle.hopperhive", "hive" },
		{ "jungle.hopper", "hopper" }, { "jungle.snakehead", "snake" }, { "jungle.snakebody", "link" }, { "jungle.snaketail", "link" },
		{ "jungle.spitter", "spitter" }, { "jungle.spitegg", "egg" }, { "jungle.larva", "larva" }, { "jungle.chrysalis", "chrysalis" },
		{ "jungle.wasp", "wasp" }, { "jungle.nest", "nest" }, { "jungle.fly", "fly" }, { "jungle.frog", "frog" }, { "jungle.spider", "spider" },
		{ "jungle.gnatsl", "gnats" }, { "jungle.gnatsm", "gnats" }, { "jungle.gnatss", "gnats" }, { "jungle.pinwheel", "pinwheel" },
		{ "jungle.petal", "petal" }, { "jungle.turtlehead", "turtlehead" }, { "jungle.turtleparasite", "parasite" }, { "jungle.slinkypart", "slinky" },
	};
	auto f = table.find(py::utf8(vid));
	return f == table.end() ? "" : f->second;
}

// enemies.SIM
const double WAKE_PX = 1800., NEST_CAP = 4, NEST_COOLDOWN = 4.5, WASP_COOLDOWN = 2.6, FLY_COOLDOWN = 2.3, FROG_COOLDOWN = 2.6, SPIDER_DEPTH = 300.,
			 PINWHEEL_COOLDOWN = 3.1, TURTLE_COOLDOWN = 2.8, GNATS_LOCK = .7, FROG_JUMP = 215000., FROG_HORIZONTAL = 39000.;
// enemies.COCOONS
const double EGG_GRAVITY = 78125., CHRYSALIS_LIFE = 2.5, SPITTER_RADIUS = 600 * 256, SPITTER_WINDUP = 1.4;

Dictionary sim_policy() {
	return dict({ { "wake_px", 1800. }, { "nest_cap", (int64_t)4 }, { "nest_cooldown_s", 4.5 }, { "wasp_cooldown_s", 2.6 }, { "fly_cooldown_s", 2.3 },
			{ "frog_cooldown_s", 2.6 }, { "spider_depth_px", 300. }, { "pinwheel_cooldown_s", 3.1 }, { "turtle_cooldown_s", 2.8 }, { "gnats_lock_s", .7 },
			{ "frog_jump_mp_s", 215000. }, { "frog_horizontal_mp_s", 39000. } });
}

class EstEnemies : public Controller, public JungleActors {
public:
	ActorSession *host;
	EstPresentation *presentation;
	std::set<int64_t> owned;
	EstRoom room;
	std::vector<Rect> solids;
	double bounds[4] = { 0, 0, 0, 0 };
	OrderedMap<int64_t, std::vector<int64_t>> slinky_groups;
	Dedupe dedupe;

	EstEnemies(ActorSession *p_host, EstPresentation *p_presentation, Dictionary p_fauna, Dictionary p_boss) : host(p_host), presentation(p_presentation) {
		fauna = std::move(p_fauna);
		boss_params = std::move(p_boss);
		room_time = host->room_time;
		fauna["SKITTER_RANGE_MP"] = WAKE_PX * 256;
		geometry();
	}

	PyRandom &rng() override { return host->rng; }
	DeltaBatch &batch() override { return host->batch; }
	int64_t offset(double at) override { return 0; }


	void geometry() {
		room.refresh(host);
		platforms.clear();
		solids.clear();
		for (auto &s : room.rows) {
			if (s.kind == 2) {
				platforms.push_back(s.rect);
			}
		}
		for (auto &s : room.rows) {
			if (s.kind == 1) {
				solids.push_back(s.rect);
			}
		}
		std::vector<Rect> all = platforms;
		all.insert(all.end(), solids.begin(), solids.end());
		double bottom = 0;
		bool any = false;
		for (auto &r : all) {
			bottom = any ? pmax(bottom, r[1] + r[3]) : r[1] + r[3];
			any = true;
		}
		pit_y = (any ? bottom : 0) + 1024 * 256;
		auto agg = [&](int which) {
			double v = 0;
			bool first = true;
			for (auto &r : all) {
				double x = which == 0 ? r[0] : which == 1 ? r[1] : r[0] + r[2];
				v = first ? x : (which == 2 ? pmax(v, x) : pmin(v, x));
				first = false;
			}
			return first ? (which == 2 ? 1000000. : -1000000.) : v;
		};
		bounds[0] = agg(0);
		bounds[1] = agg(1);
		bounds[2] = agg(2);
		bounds[3] = pit_y;
	}

	// enemies._target_player: the nearest live player to origin
	const PlayerState *target_player(const std::array<double, 2> &origin) override {
		std::vector<const PlayerState *> candidates;
		if (!host->players.empty()) {
			for (const PlayerState *p : host->players) {
				if (p != nullptr && p->alive) {
					candidates.push_back(p);
				}
			}
		} else if (host->player != nullptr && host->player->alive) {
			candidates.push_back(host->player);
		}
		const PlayerState *best = nullptr;
		double best_d = 0;
		for (const PlayerState *p : candidates) {
			double d = py::hypot((double)p->cx() - origin[0], (double)p->cy() - origin[1]);
			if (best == nullptr || d < best_d) {
				best = p;
				best_d = d;
			}
		}
		return best;
	}
	Dictionary spawn_props(const String &vid) override {
		// self.host.pack.props(vid): the run's dynamic templates (KeyError
		// when absent)
		Dictionary templates = host->pack->dynamic_templates();
		if (!templates.has(vid)) {
			if (error.empty()) {
				error = "KeyError: " + py::utf8(vid);
			}
			return Dictionary();
		}
		return py::deepcopy(templates[vid]);
	}

	void send_move(int64_t oid, const Dictionary &move) {
		std::string err;
		batch().modify(oid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", dumb_normalize(*host->layouts, "Properties_Move", move, &err), 0);
	}

	static Dictionary still() { return dict({ { "vel", dict({ { "xvel", (int64_t)0 }, { "yvel", (int64_t)0 } }) } }); }

	void prepare() override {
		for (int64_t oid : std::vector<int64_t>(host->actors.order)) {
			add_actor(oid);
		}
		chains();
		prepare_slinky();
	}

	bool add_actor(int64_t oid) override {
		Actor *source = host->actor(oid);
		if (source == nullptr || retired.count(oid)) {
			return false;
		}
		if (actors.has(oid)) {
			return true;
		}
		String vid = source->vid;
		std::string species = species_of(vid);
		if (species.empty()) {
			return false;
		}
		if (source->hp.get_type() != Variant::NIL && num(source->hp) <= 0) {
			return false;
		}
		Row row;
		row.objid = oid;
		row.props = source->props;
		row.vid = vid;
		row.pos = { source->pos[0], source->pos[1] };
		row.hp = source->hp;
		row.ai.species = species;
		row.facing = pnum(source->props, "facing");
		if (source->has_creator) {
			row.parent = source->creator;
		}
		row.native_motion = species == "link" || species == "petal" || species == "turtlehead" || species == "parasite";
		row.send_at = -1.;
		row.sent_at = room_time;
		row.sent = row.pos;
		Row &r = actors.set(oid, row);
		owned.insert(oid);
		source->tags["_enemy_ai"] = true;
		Ai &ai = r.ai;
		ai.active = false;
		ai.home[0] = r.pos[0];
		ai.home[1] = r.pos[1];
		ai.next_action = room_time + .5;
		ai.direction = r.facing == 180 ? -1 : 1;
		ai.has_pending = false;
		ai.next_nav = room_time;
		if (species == "skitter") {
			activate_skitter(oid);
			r.hp = source->hp;
		} else if (species == "hive") {
			activate_hive(oid, r.hp);
		} else if (species == "pod") {
			r.expire = room_time + pnum(source->props, "lifetime", 3000) / 1000;
		} else if (species == "hopper") {
			ai.vel[0] = ai.vel[1] = 0.;
			ai.grounded = false;
			ai.birth_arc = false;
			ai.next_decision = room_time;
			ai.dir = ai.direction;
		} else if (species == "snake") {
			ai.vel[0] = ai.vel[1] = 0.;
			ai.next_lock = room_time;
			ai.next_pose = room_time + 1.1;
		} else if (species == "egg" || species == "larva" || species == "chrysalis" || species == "spitter") {
			auto c = center(r);
			ai.platform = platform_of(c[0], c[1]);
			ai.born = room_time;
			if (species == "egg") {
				ai.vx = ai.vy = 0.;
				ai.transform.reset();
			} else if (species == "larva") {
				ai.transform = room_time + 1.4;
			} else if (species == "chrysalis") {
				ai.transform = room_time + pnum(source->props, "lifetime", 2500) / 1000;
			} else {
				ai.next_shot = room_time + 3.;
			}
		} else if (species == "frog") {
			ai.body = { r.pos[0], r.pos[1], pnum(r.props, "wmp"), pnum(r.props, "hmp") };
			ai.motion = std::make_shared<GroundMotion>(&room);
			ai.next_hop = room_time + 1.;
		} else if (species == "spider") {
			ai.mode = "wait";
			ai.vy = 0.;
			ai.goal_y = r.pos[1];
			ai.wait_until = 0.;
		}
		if (!r.native_motion) {
			source->tags["_est_driven"] = true;
			source->props["move"] = still();
			send_move(oid, source->props["move"]);
		}
		return true;
	}

	void chains() {
		for (int64_t hid : actors.order) {
			Row &head = *actors.find(hid);
			if (head.ai.species != "snake") {
				continue;
			}
			std::vector<int64_t> chain{ head.objid };
			while (true) {
				std::vector<int64_t> children;
				for (int64_t oid : actors.order) {
					Row &r = *actors.find(oid);
					if (r.ai.species != "link") {
						continue;
					}
					Dictionary rel = dict_or_empty(dict_or_empty(r.props.get("move", Variant())).get("relativeto", Dictionary()));
					Variant parent = rel.get("objid", Variant());
					if (parent.get_type() != Variant::NIL && py::eq(parent, chain.back())) {
						children.push_back(oid);
					}
				}
				if (children.empty()) {
					break;
				}
				int64_t child = *std::min_element(children.begin(), children.end());
				if (std::find(chain.begin(), chain.end(), child) != chain.end()) {
					break;
				}
				chain.push_back(child);
			}
			head.chain = chain;
		}
	}

	void chain_tick(Row &row, double at) override {
		std::vector<int64_t> chain = row.chain;
		for (size_t i = 1; i < chain.size(); i++) {
			Row *parent = actors.find(chain[i - 1]), *child = actors.find(chain[i]);
			if (parent == nullptr || child == nullptr) {
				continue;
			}
			double dx = child->pos[0] - parent->pos[0], dy = child->pos[1] - parent->pos[1];
			double distance = py::hypot(dx, dy);
			Dictionary follow = dict_or_empty(dict_or_empty(child->props.get("move", Variant())).get("follow", Dictionary()));
			double limit = pnum(follow, "maxdist", 48) * 256;
			if (distance > limit) {
				child->pos = { parent->pos[0] + dx / distance * limit, parent->pos[1] + dy / distance * limit };
			}
			sync_actor(*child, at);
		}
	}

	void prepare_slinky() {
		OrderedMap<double, std::vector<int64_t>> groups;
		for (int64_t oid : actors.order) {
			Row &r = *actors.find(oid);
			if (r.ai.species == "slinky") {
				std::vector<int64_t> *g = groups.find(r.pos[0]);
				if (g == nullptr) {
					groups.set(r.pos[0], { oid });
				} else {
					g->push_back(oid);
				}
			}
		}
		for (double key : groups.order) {
			std::vector<int64_t> members = *groups.find(key);
			std::stable_sort(members.begin(), members.end(), [&](int64_t a, int64_t b) { return actors.find(a)->pos[1] < actors.find(b)->pos[1]; });
			for (size_t start = 0; start < members.size(); start += 5) {
				std::vector<int64_t> group(members.begin() + start, members.begin() + std::min(members.size(), start + 5));
				if (group.size() <= 1) {
					continue;
				}
				double hi = -INFINITY, lo = INFINITY;
				for (int64_t o : group) {
					hi = pmax(hi, actors.find(o)->pos[1]);
					lo = pmin(lo, actors.find(o)->pos[1]);
				}
				if (hi - lo <= 4 * 8192) {
					int64_t k = *std::min_element(group.begin(), group.end());
					slinky_groups.set(k, group);
					for (int64_t o : group) {
						actors.find(o)->ai.slinky_group = k;
					}
					bind_slinky(k, false);
				}
			}
		}
	}

	void bind_slinky(int64_t key, bool emit = true) {
		std::vector<int64_t> group;
		for (int64_t o : *slinky_groups.find(key)) {
			if (actors.has(o) && !retired.count(o)) {
				group.push_back(o);
			}
		}
		if (group.empty()) {
			return;
		}
		int64_t leader = group[0];
		for (size_t index = 0; index < group.size(); index++) {
			int64_t oid = group[index];
			Row &row = *actors.find(oid);
			Actor *source = host->actor(oid);
			row.ai.species = index == 0 ? "slinky" : "slinky_link";
			row.ai.leader = leader;
			if (!emit) {
				continue;
			}
			Dictionary move = index == 0 ? still()
										 : dict({ { "relativeto", dict({ { "objid", group[index - 1] } }) }, { "follow", dict({ { "maxdist", (int64_t)64 } }) } });
			row.props["move"] = move;
			row.native_motion = index > 0;
			if (source != nullptr) {
				source->tags["_est_driven"] = index == 0;
			}
			send_move(oid, move);
		}
		counts.add("slinky_bindings");
	}

	// enemies._create over host._create
	int64_t create(const String &vid, Dictionary props, double at, const std::string &kind = "npc", const Variant &hp = Variant(),
			const Ai *ai = nullptr, const double *vel = nullptr, const double *accel = nullptr, std::optional<int64_t> parent = std::nullopt) override {
		Dictionary changes = py::deepcopy(props);
		Variant x = changes.get("xmp", (int64_t)0), y = changes.get("ymp", (int64_t)0);
		changes.erase("xmp");
		changes.erase("ymp");
		changes["move"] = still();
		if (hp.get_type() != Variant::NIL) {
			changes["hitpoints"] = hp;
		}
		int64_t oid = host->create(vid, num(x), num(y), parent ? *parent : 0, changes);
		add_actor(oid);
		Actor *source = host->actor(oid);
		if (!actors.has(oid)) {
			Row row;
			row.objid = oid;
			row.props = source->props;
			row.vid = vid;
			row.pos = { source->pos[0], source->pos[1] };
			row.hp = source->hp;
			row.kind = kind;
			row.npc = kind == "npc";
			if (ai) {
				row.ai = *ai;
			}
			if (vel) {
				row.vel[0] = vel[0];
				row.vel[1] = vel[1];
			}
			if (accel) {
				row.accel[0] = accel[0];
				row.accel[1] = accel[1];
			}
			row.parent = parent;
			row.facing = pnum(source->props, "facing");
			row.native_motion = false;
			row.send_at = -1.;
			row.sent_at = at;
			row.sent = { num(x), num(y) };
			actors.set(oid, row);
			owned.insert(oid);
			source->tags["_enemy_ai"] = true;
			source->tags["_est_driven"] = true;
		}
		Row &row = *actors.find(oid);
		row.kind = kind;
		row.npc = kind == "npc";
		row.parent = parent;
		if (ai) {
			row.ai = *ai;
		}
		if (vel) {
			row.vel[0] = vel[0];
			row.vel[1] = vel[1];
		}
		if (accel) {
			row.accel[0] = accel[0];
			row.accel[1] = accel[1];
		}
		if (kind == "projectile" || kind == "fx") {
			row.expire = at + pnum(row.props, "lifetime", 3000) / 1000;
			if (vid == "jungle.pollen") {
				row.next_growth = at + .125;
			}
		}
		host->created_at_end(oid);
		presentation->body_created(oid);
		if (vid == "jungle.spitegg" || vid == "jungle.larva" || vid == "jungle.spitter") {
			presentation->sound(oid, sound_for(vid), "s:morph-birth");
		}
		counts.add("spawns");
		return oid;
	}

	void sync_actor(Row &row, double at, std::optional<double> interval = std::nullopt) override {
		Actor *source = host->actor(row.objid);
		if (source == nullptr) {
			return;
		}
		source->pos[0] = row.pos[0];
		source->pos[1] = row.pos[1];
		source->pos_int[0] = source->pos_int[1] = false;
		source->hp = row.hp;
		source->vid = row.vid;
		source->props["vid"] = row.vid;
		int64_t rf = py::round(row.facing);
		if ((double)rf != pnum(source->props, "facing")) {
			source->props["facing"] = rf;
		}
		if (row.native_motion) {
			return;
		}
		if (at + 1e-9 < row.send_at) {
			return;
		}
		if (row.pos != row.sent) {
			batch().move_to(row.objid, py::round(row.pos[0]), py::round(row.pos[1]), std::max((int64_t)1, py::round((at - row.sent_at) * 1000)), 0);
			row.sent = row.pos;
			row.sent_at = at;
		}
		row.send_at = at + (interval ? *interval : .05);
	}

	void retire(int64_t oid, const Variant &reason, double at, bool native = false) override {
		if (retired.count(oid)) {
			return;
		}
		Row row;
		bool had = actors.pop(oid, &row);
		retired.insert(oid);
		if (!had) {
			return;
		}
		if (row.ai.slinky_group) {
			bind_slinky(*row.ai.slinky_group);
		}
		int64_t code = reason_code(reason);
		if (row.ai.species == "snake") {
			for (size_t i = 1; i < row.chain.size(); i++) {
				retire(row.chain[i], (int64_t)1, at);
			}
		}
		// A killed pinwheel takes its petals with it. USER-REPORTED 2026-11-21
		// (via the main session): "FOr the enemies with teh orange balls
		// rotating around them, the orange balls don't dissapear when the head
		// is killed like thye should" (st_run). MEASURED, the normal Strands
		// recording 20261117-001622: the player's kill of the pinwheel, then
		// all 8 of its petals destroyed by the server in one tick, reason
		// INTERNAL (20261115-151739: both pinwheels' petals within 0.3 s, 2 a
		// tick; the head's kill tick itself is not sent to the killer, so the
		// delay is INFERRED: the same tick). A petal is the pinwheel's when its
		// orbit (move.elliptical) centres it on the pinwheel's centre, as every
		// recorded and reference room has them.
		if (code == 2 && row.ai.species == "pinwheel") {
			double cx = row.pos[0] + pnum(row.props, "wmp", 24576) / 2, cy = row.pos[1] + pnum(row.props, "hmp", 24576) / 2;
			std::vector<int64_t> petals;
			for (int64_t id : actors.order) {
				Row &petal = *actors.find(id);
				if (petal.ai.species != "petal") {
					continue;
				}
				Dictionary orbit = dict_or_empty(dict_or_empty(petal.props.get("move", Variant())).get("elliptical", Variant()));
				if (orbit.is_empty()) {
					continue;
				}
				double ex = pnum(orbit, "xmp") + pnum(petal.props, "wmp", 16384) / 2, ey = pnum(orbit, "ymp") + pnum(petal.props, "hmp", 16384) / 2;
				if (std::fabs(ex - cx) <= 8192 && std::fabs(ey - cy) <= 8192) {
					petals.push_back(id);
				}
			}
			for (int64_t id : petals) {
				retire(id, (int64_t)1, at);
			}
		}
		for (int64_t child : std::vector<int64_t>(host->actors.order)) {
			Actor *source = host->actor(child);
			if (source == nullptr || !source->vid.is_empty()) {
				continue;
			}
			Dictionary rel = dict_or_empty(dict_or_empty(source->props.get("move", Variant())).get("relativeto", Dictionary()));
			Variant parent = rel.get("objid", Variant());
			if (parent.get_type() != Variant::NIL && py::eq(parent, oid)) {
				host->retire(child, "INTERNAL");
			}
		}
		if (code == 2 && row.kind == "npc" && row.ai.species != "hopper" && row.ai.species != "link") {
			auto c = center(row);
			host->supplies->killed(c[0], c[1]);
		}
		host->retire(oid, code, native);
		counts.add("retired");
	}

	void transform(Row &row_in, const String &vid, const std::string &species, int64_t hp, double at) override {
		int64_t old = row_in.objid;
		if (retired.count(old)) {
			return;
		}
		Row &row = row_in;
		std::optional<Rect> plat = row.ai.platform;
		if (!plat) {
			auto c = center(row);
			plat = platform_of(c[0], c[1]);
		}
		if (!plat) {
			retire(old, (int64_t)1, at);
			return;
		}
		Dictionary props = spawn_props(vid);
		double cx = center(row)[0];
		double pw = pnum(props, "wmp");
		double x = pmax((*plat)[0], pmin((*plat)[0] + (*plat)[2] - pw, cx - pw / 2));
		Ai ai;
		ai.species = species;
		ai.platform = plat;
		ai.born = at;
		if (species == "larva") {
			ai.transform = at + 1.4;
			ai.direction = rng().choice_index(2) == 0 ? -1 : 1;
		} else if (species == "chrysalis") {
			ai.transform = at + 2.5;
			props["animprops"] = dict({ { "animid", (int64_t)0 }, { "time", (int64_t)1452 } });
		} else {
			ai.next_shot = at + 3.;
		}
		Dictionary changes = props.duplicate(false);
		changes["xmp"] = x;
		changes["ymp"] = (*plat)[1] - pnum(props, "hmp");
		create(vid, changes, at, "npc", hp, &ai, nullptr, nullptr, old);
		retire(old, (int64_t)1, at);
		counts.add("transforms");
	}

	void set_pose(Row &row, int64_t pose) {
		if (!py::eq(row.props.get("pose", Variant()), pose)) {
			row.props["pose"] = pose;
			batch().modify(row.objid, "POSE", pose, Variant(), Variant(), String(), Variant(), 0);
		}
	}
	void face(Row &row, int64_t direction) {
		int64_t facing = direction < 0 ? 180 : 0;
		if (row.facing != (double)facing) {
			row.facing = facing;
			row.props["facing"] = facing;
			batch().modify(row.objid, "FACING", facing, Variant(), Variant(), String(), Variant(), 0);
		}
	}

	int64_t shot(Row &row, const String &vid, double speed = 0., double gravity = 0., bool aim = true, bool drop_fast = false) {
		Dictionary p = spawn_props(vid);
		auto origin = center(row);
		auto target = player_center(&origin);
		double angle = aim ? std::atan2(target[1] - origin[1], target[0] - origin[0]) : PI / 2;
		if (vid == "jungle.stinger" || vid == "jungle.drops") {
			bool left = row.facing == 180;
			angle = left ? PI : 0.;
			speed = vid == "jungle.stinger" ? (left ? 88000. : 87000.) : (drop_fast ? (left ? 102000. : 101000.) : (left ? 55000. : 54000.));
			gravity = vid == "jungle.drops" ? 340000. : 0.;
			p["facing"] = (int64_t)(left ? 180 : 0);
			if (vid == "jungle.stinger") {
				p["pose"] = (int64_t)2;
			}
		}
		double position[2] = { origin[0] - pnum(p, "wmp") / 2, origin[1] - pnum(p, "hmp") / 2 };
		if (vid == "jungle.stinger") {
			position[0] = row.pos[0] + (row.facing == 180 ? -1792 : 8960);
			position[1] = row.pos[1] + 8192;
		} else if (vid == "jungle.flyspit") {
			position[0] = row.pos[0] + (row.facing == 180 ? 2304 : 5888);
			position[1] = row.pos[1] + 5888;
		} else if (vid == "jungle.pollen") {
			position[0] = row.pos[0] + 8448;
			position[1] = row.pos[1] + 13568;
		} else if (vid == "jungle.drops") {
			position[1] = row.pos[1] + (drop_fast ? 3072 : 7168);
		}
		double velocity[2];
		if (vid == "jungle.stinger" || vid == "jungle.drops") {
			velocity[0] = row.facing == 180 ? -speed : speed;
			velocity[1] = 0.;
		} else {
			velocity[0] = speed * std::cos(angle);
			velocity[1] = speed * std::sin(angle);
		}
		double accel[2] = { 0, gravity };
		Dictionary changes = p.duplicate(false);
		changes["xmp"] = position[0];
		changes["ymp"] = position[1];
		int64_t oid = create(vid, changes, room_time, "projectile", Variant(), nullptr, velocity, accel, row.objid);
		if (vid == "jungle.drops") {
			actors.find(oid)->terminal_y = 160000.;
		}
		counts.add("shots");
		return oid;
	}

	void action(Row &row, const std::string &name, double delay, const std::string &emit) {
		double token = room_time;
		presentation->action(row.objid, name, token_of(token));
		row.ai.has_pending = true;
		row.ai.pending_at = token + delay;
		row.ai.pending_emit = emit;
		row.ai.pending_action = name;
	}

	// -------------------------------------------------------- EST's fauna

	void new_tick(Row &row, double dt, double at, const PlayerState *target) {
		Ai &ai = row.ai;
		const std::string species = ai.species;
		bool near = target != nullptr && dist(center(row), pcenter(target)) <= WAKE_PX * 256;
		if (near) {
			ai.active = true;
		}
		if (!ai.active) {
			return;
		}
		int64_t objid = row.objid;
		if (ai.has_pending && at + 1e-9 >= ai.pending_at) {
			ai.has_pending = false;
			std::string emit = ai.pending_emit, pending_action = ai.pending_action;
			if (emit == "fly") {
				int64_t flies = 0;
				for (int64_t oid : actors.order) {
					Row &r = *actors.find(oid);
					flies += (r.parent && *r.parent == objid && r.ai.species == "fly") ? 1 : 0;
				}
				if (flies < NEST_CAP) {
					double bx = pending_action == "nest_right" ? 41216 : pending_action == "nest_center" ? 22016 : 5888;
					double by = pending_action == "nest_center" ? -2048 : -3072;
					Dictionary p = spawn_props("jungle.fly");
					p["xmp"] = row.pos[0] + bx;
					p["ymp"] = row.pos[1] + by;
					create("jungle.fly", p, at, "npc", Variant(), nullptr, nullptr, nullptr, objid);
				}
			} else if (emit == "stinger") {
				shot(*actors.find(objid), "jungle.stinger", 88000.);
			} else if (emit == "flyspit") {
				shot(*actors.find(objid), "jungle.flyspit", 54687.5);
			} else if (emit == "pollen") {
				shot(*actors.find(objid), "jungle.pollen", 59000.);
			} else if (emit == "drops" || emit == "drops_fast") {
				shot(*actors.find(objid), "jungle.drops", 0., 0., true, emit == "drops_fast");
			}
		}
		Row &r = *actors.find(objid);
		Ai &a = r.ai;
		if (species == "wasp") {
			if (at >= a.next_nav) {
				a.next_nav = at + .666;
				int64_t offset = rng().randint(-6144, 6144);
				a.native_start[0] = r.pos[0];
				a.native_start[1] = r.pos[1];
				a.native_epoch = at;
				Variant hx = home_value(r, 0), hy = home_value(r, 1);
				Array points;
				points.push_back(dict({ { "xmp", hx }, { "ymp", add_int(hy, offset) }, { "dt", (int64_t)333 } }));
				points.push_back(dict({ { "xmp", hx }, { "ymp", hy }, { "dt", (int64_t)333 } }));
				a.native_move = dict({ { "waypoint", dict({ { "points", points } }) } });
				send_move(objid, a.native_move);
				r.native_motion = true;
			}
			r.pos = jungle_motion_position(a.native_start, a.native_move, at - a.native_epoch);
		} else if (species == "fly") {
			if (at >= a.next_nav) {
				a.next_nav = at + 2.5;
				a.direction *= -1;
				a.nav_goal[0] = a.home[0] + a.direction * 45000;
				a.nav_goal[1] = a.home[1] - 50000 + rng().randint(-8192, 8192);
				face(r, a.direction);
			}
			double delta[2] = { a.nav_goal[0] - r.pos[0], a.nav_goal[1] - r.pos[1] };
			double distance = py::hypot(delta[0], delta[1]);
			double scale = pmin(1, 36000 * dt / pmax(1, distance));
			r.pos = { r.pos[0] + delta[0] * scale, r.pos[1] + delta[1] * scale };
		} else if (species == "gnats") {
			if (at >= a.next_nav) {
				a.next_nav = at + GNATS_LOCK;
				std::array<double, 2> goal = near ? pcenter(target) : std::array<double, 2>{ a.home[0], a.home[1] };
				auto c = center(r);
				double angle = std::atan2(goal[1] - c[1], goal[0] - c[0]) + rng().uniform(-.4, .4);
				double speed = r.vid.ends_with("l") ? 75000 : 90000;
				a.vel[0] = std::cos(angle) * speed;
				a.vel[1] = std::sin(angle) * speed;
			}
			r.pos = { r.pos[0] + a.vel[0] * dt, r.pos[1] + a.vel[1] * dt };
		} else if (species == "spider") {
			double y = a.home[1];
			bool below = near && (double)target->ymp > y && std::fabs((double)target->cx() - center(r)[0]) < 120 * 256;
			if (a.mode == "wait" && below && at >= a.next_action) {
				a.mode = "down";
				a.vy = 0.;
				a.goal_y = pmin(y + SPIDER_DEPTH * 256, (double)target->ymp - num(r.props["hmp"]));
				presentation->action(objid, "spider_drop", token_of(at));
			} else if (a.mode == "down") {
				double speed = pmin(160000, a.vy + 340000 * dt);
				r.pos[1] = pmin(a.goal_y, r.pos[1] + (a.vy + speed) * dt / 2);
				a.vy = speed;
				if (r.pos[1] >= a.goal_y) {
					a.mode = "hold";
					a.wait_until = at + .6;
				}
			} else if (a.mode == "hold" && at >= a.wait_until) {
				a.mode = "up";
			} else if (a.mode == "up") {
				r.pos[1] = pmax(y, r.pos[1] - 160000 * dt);
				if (r.pos[1] <= y) {
					a.mode = "wait";
					a.next_action = at + 2.;
				}
			}
		} else if (species == "frog") {
			Body &b = a.body;
			b.x = r.pos[0];
			b.y = r.pos[1];
			GroundMotion &motion = *a.motion;
			double vx = !motion.grounded ? a.air_vx : 0.;
			if (near && motion.grounded && at >= a.next_hop) {
				int64_t direction = (double)target->cx() >= center(r)[0] ? 1 : -1;
				face(r, direction);
				if (std::fabs((double)target->cx() - center(r)[0]) < 180 * 256 && std::fabs((double)target->ymp - b.y) < 100 * 256) {
					presentation->action(objid, "frog_tongue", token_of(at));
					a.next_hop = at + 3.0;
				} else {
					motion.jump(FROG_JUMP, &b);
					vx = direction * FROG_HORIZONTAL;
					a.air_vx = vx;
					a.next_hop = at + FROG_COOLDOWN;
					presentation->sound(objid, "jungle.frogjump", token_of(at));
				}
			}
			motion.step(b, dt, vx, at);
			r.pos = { b.x, b.y };
			set_pose(r, motion.grounded ? 4 : 3);
		} else if (species == "slinky") {
			if (!a.follow_started && a.slinky_group) {
				bind_slinky(*a.slinky_group);
				a.follow_started = true;
			}
			std::optional<Rect> platform = a.platform;
			if (!platform) {
				auto c = center(r);
				platform = platform_of(c[0], c[1]);
			}
			if (platform) {
				a.platform = platform;
				double lo = (*platform)[0], py_ = (*platform)[1], w = (*platform)[2];
				double pw = num(r.props["wmp"]), ph = num(r.props["hmp"]);
				double nx = r.pos[0] + a.direction * 125000 * dt;
				if (nx < lo || nx > lo + w - pw) {
					a.direction *= -1;
				}
				double goal_y = py_ - ph, dy = goal_y - r.pos[1];
				r.pos = { pmax(lo, pmin(lo + w - pw, nx)), r.pos[1] + pmax(-125000 * dt, pmin(125000 * dt, dy)) };
				face(r, a.direction);
				set_pose(r, (int64_t)std::floor(at) % 2 ? 2 : 3);
			}
		}
		if (!near || a.has_pending || at < a.next_action) {
			return;
		}
		std::string name, emit;
		double delay = 0, cooldown = 0;
		bool configured = true;
		if (species == "wasp") {
			name = "wasp", delay = .462, emit = "stinger", cooldown = WASP_COOLDOWN;
		} else if (species == "fly") {
			name = "fly", delay = .198, emit = "flyspit", cooldown = FLY_COOLDOWN;
		} else if (species == "pinwheel") {
			name = "pinwheel", delay = 2.244, emit = "pollen", cooldown = PINWHEEL_COOLDOWN;
		} else if (species == "turtlehead") {
			name = "turtle_drop", delay = .462, emit = "drops", cooldown = TURTLE_COOLDOWN;
		} else if (species == "nest") {
			static const char *ACTIONS[] = { "nest", "nest_right", "nest_center" };
			name = ACTIONS[rng().choice_index(3)];
			delay = 792 / 1000.;
			emit = "fly";
			cooldown = NEST_COOLDOWN;
		} else {
			configured = false;
		}
		if (configured) {
			if (species == "turtlehead" && std::fabs((double)target->cx() - center(r)[0]) > 300 * 256) {
				name = "turtle_drop_fast";
				emit = "drops_fast";
			}
			if (target && species != "nest") {
				face(r, (double)target->cx() >= center(r)[0] ? 1 : -1);
			}
			action(r, name, delay, emit);
			a.next_action = at + cooldown;
		}
	}

	// ai['home'] keeps the props' ints (tuple(row['pos']) of the props)
	Variant home_value(Row &row, int i) {
		double v = row.ai.home[i];
		return v == std::floor(v) && std::fabs(v) < 9e15 ? Variant((int64_t)v) : Variant(v);
	}
	static Variant add_int(const Variant &a, int64_t b) { return a.get_type() == Variant::INT ? Variant((int64_t)a + b) : Variant(num(a) + (double)b); }

	bool due(int64_t oid, double fallback) {
		int d = host->wire_lifetime_due(oid);
		return d < 0 ? room_time + 1e-9 >= fallback : d == 1;
	}

	void step(double dt) override {
		room_time = host->room_time;
		geometry();
		double at = room_time;
		for (int64_t oid : std::vector<int64_t>(actors.order)) {
			Row *rp = actors.find(oid);
			if (rp == nullptr) {
				continue;
			}
			Actor *source = host->actor(oid);
			if (source == nullptr) {
				actors.pop(oid);
				retired.insert(oid);
				continue;
			}
			Row &row = *rp;
			row.pos = { source->pos[0], source->pos[1] };
			row.hp = source->hp;
			if (row.kind == "projectile" || row.kind == "fx") {
				if (row.expire && due(oid, *row.expire)) {
					retire(oid, (int64_t)6, at);
					continue;
				}
				if (row.kind == "projectile") {
					for (int j = 0; j < 2; j++) {
						double acceleration = row.accel[j], velocity = row.vel[j];
						std::optional<double> cap = j == 1 ? row.terminal_y : std::nullopt;
						double active = (cap && acceleration > 0) ? pmin(dt, pmax(0., (*cap - velocity) / acceleration)) : dt;
						row.pos[j] += velocity * active + .5 * acceleration * active * active;
						if (active < dt) {
							row.pos[j] += *cap * (dt - active);
						}
						row.vel[j] = cap ? pmin(*cap, velocity + acceleration * dt) : velocity + acceleration * dt;
					}
					if (row.vid == "jungle.pollen" && at + 1e-9 >= row.next_growth) {
						// re-armed from the 60 Hz frame that saw it due (fullrun_step60.h):
						// from a 50 ms step's end, a growth came every 150 ms, not 133
						row.next_growth = at - step60::over(at + 1e-9, row.next_growth, dt) + .125;
						int64_t w = py::to_int(row.props.get("wmp", (int64_t)0)) + 512;
						row.props["wmp"] = w;
						batch().modify(oid, (int64_t)8, py::floordiv(w, (int64_t)256), Variant(), Variant(), String(), Variant(), 0);
					}
				}
				sync_actor(row, at);
				continue;
			}
			std::string species = row.ai.species;
			const PlayerState *target = target_player(center(row));
			player = target;
			if (species == "skitter") {
				skitter_tick(row, dt, at);
			} else if (species == "hive") {
				hive_tick(row, at);
			} else if (species == "hopper") {
				hopper_tick(row, dt, at);
			} else if (species == "pod") {
				if (row.expire && due(oid, *row.expire)) {
					pod_fire(row, at);
				}
			} else if (species == "snake") {
				if (target && dist(center(row), pcenter(target)) <= WAKE_PX * 256) {
					row.ai.active = true;
				}
				if (row.ai.active) {
					snake_tick(row, dt, at);
				}
			} else if (species == "egg" || species == "larva" || species == "chrysalis" || species == "spitter") {
				bool pending = row.ai.release_at.has_value();
				if (species == "chrysalis" && due(oid, *row.ai.transform)) {
					transform(row, "jungle.spitter", "spitter", 600, at);
					continue;
				}
				if (species == "chrysalis") {
					continue;
				}
				if (species != "spitter" || pending || (target && dist(center(row), pcenter(target)) <= SPITTER_RADIUS)) {
					cocoon_tick(row, dt, at);
				}
			} else if (species != "link" && species != "petal" && species != "parasite" && species != "slinky_link") {
				new_tick(row, dt, at, target);
			}
			Row *still_here = actors.find(oid);
			if (still_here != nullptr) {
				sync_actor(*still_here, at);
			}
		}
	}

	bool feedback(const Dictionary &event) override {
		Variant kind = event.get("kind", Variant());
		if (!(kind == Variant("damage") || kind == Variant("destroy"))) {
			return false;
		}
		if (event.has("ownerid") && (py::truthy(event["ownerid"]) ? py::to_int(event["ownerid"]) : 0) != host->worldid) {
			return false;
		}
		Variant v = event.has("victim") ? event["victim"] : event.get("objid", (int64_t)0);
		int64_t oid = py::truthy(v) ? py::to_int(v) : 0;
		if (!owned.count(oid)) {
			return false;
		}
		if (retired.count(oid) || dedupe.check(event_token(event, { "event_id", "eventId", "seq", "native_t", "source_t_ms" }))) {
			return true;
		}
		Row *row = actors.find(oid);
		if (row == nullptr) {
			return true;
		}
		Actor *source = host->actor(oid);
		if (source != nullptr) {
			row->pos = { source->pos[0], source->pos[1] };
			row->hp = source->hp;
		}
		if (py::truthy(row->props.get("invulnerable", Variant()))) {
			return true;
		}
		Variant reason = event.get("reason", (int64_t)2);
		if (kind == Variant("damage")) {
			Variant val = event.has("value") ? event["value"] : event.get("val", (int64_t)0);
			int64_t value = py::truthy(val) ? py::to_int(val) : 0;
			if (value <= 0 || row->hp.get_type() == Variant::NIL) {
				return true;
			}
			int64_t hp = std::max((int64_t)0, py::to_int(row->hp) - value);
			row->hp = hp;
			if (source != nullptr) {
				source->hp = hp;
			}
			row->props["hitpoints"] = hp;
			batch().modify(oid, "HITPOINTS", hp, Variant(), Variant(), String(), Variant(), 0);
			if (hp > 0) {
				return true;
			}
			reason = (int64_t)2;
		}
		int64_t code = reason_code(reason);
		if (code == 6 && (row->ai.species == "pod" || row->ai.species == "chrysalis")) {
			return expire(oid);
		}
		if (code == 2 && row->ai.species == "hopper") {
			hopper_burst(*row, room_time);
		}
		if (code == 2 && row->ai.species == "gnats") {
			gnats_split(*row, room_time);
		}
		retire(oid, code, room_time, kind == Variant("destroy"));
		return true;
	}

	// A killed gnat swarm splits. USER-REPORTED 2026-11-21 (via the main
	// session): "the big orange ball enemies in st/est are supposed to split
	// into more enemies when killed". MEASURED in the friend's normal Strands
	// recordings (st_captures 20261117-001622 and -001718; no gnat died in the
	// Elite ones), research/docs/ST_RUN_2026-11-21.md "Gnat splits":
	// - a large swarm (gnatsl) leaves 4 medium ones (gnatsm), 2 of 2 deaths;
	// - a medium one leaves 2 to 4 small ones (gnatss): 2, 3, 4 and 5 from two
	//   at once (INFERRED: uniform 2-4); a small one leaves nothing;
	// - the children at the dying swarm's place, their centres within a
	//   quarter of its size of its centre (MEASURED up to 8857 mp from a
	//   36864 mp gnatsl, 3248 from a 18432 mp gnatsm; INFERRED uniform), in
	//   the same tick, the first with the sound jungle.gnatsplit;
	// - each child at its species' full health (the templates': normal 200 /
	//   100, MEASURED) and moving on with the parent's velocity (MEASURED: the
	//   children's first moves have the parent's last heading and speed);
	//   they pick their own heading at their next lock (INFERRED).
	void gnats_split(Row &row, double at) {
		String child = row.vid == "jungle.gnatsl" ? String("jungle.gnatsm") : row.vid == "jungle.gnatsm" ? String("jungle.gnatss") : String();
		if (child.is_empty()) {
			return;
		}
		// (create() may move the rows: everything read first)
		int64_t count = row.vid == "jungle.gnatsl" ? 4 : rng().randint(2, 4);
		double w = pnum(row.props, "wmp", 18432), h = pnum(row.props, "hmp", 18432);
		double cx = row.pos[0] + w / 2, cy = row.pos[1] + h / 2;
		double vel[2] = { row.ai.vel[0], row.ai.vel[1] };
		int64_t parent = row.objid;
		Dictionary base = spawn_props(child);
		if (base.is_empty()) {
			return;
		}
		double cw = pnum(base, "wmp", 9216), ch = pnum(base, "hmp", 9216);
		for (int64_t i = 0; i < count; i++) {
			Dictionary p = py::deepcopy(base);
			p["xmp"] = (int64_t)std::llround(cx + rng().uniform(-w / 4, w / 4) - cw / 2);
			p["ymp"] = (int64_t)std::llround(cy + rng().uniform(-h / 4, h / 4) - ch / 2);
			int64_t oid = create(child, p, at, "npc", Variant(), nullptr, nullptr, nullptr, parent);
			Row *kid = actors.find(oid);
			if (kid == nullptr) {
				continue;
			}
			kid->ai.species = "gnats";
			kid->ai.active = true;
			kid->ai.vel[0] = vel[0];
			kid->ai.vel[1] = vel[1];
			kid->ai.next_nav = at + GNATS_LOCK;
			if (i == 0) {
				batch().sound(oid, "jungle.gnatsplit", offset(at));
			}
		}
	}

	bool expire(int64_t oid) override {
		if (!owned.count(oid)) {
			return false;
		}
		Row *row = actors.find(oid);
		if (row == nullptr || retired.count(oid)) {
			return true;
		}
		if (row->ai.species == "pod") {
			pod_fire(*row, host->room_time);
		} else if (row->ai.species == "chrysalis") {
			transform(*row, "jungle.spitter", "spitter", 600, host->room_time);
		} else {
			retire(oid, (int64_t)6, host->room_time);
		}
		return true;
	}

	Dictionary status() override {
		return dict({ { "alive", (int64_t)actors.size() }, { "owned", (int64_t)owned.size() }, { "counts", counts.dict() }, { "policy", sim_policy() },
				{ "decisionEvidence", "SIM" } });
	}

	// run_generation.runtime_terrain_ids over vars(enemies) before a step
	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		for (int64_t oid : actors.order) {
			if (terrain.count(oid)) {
				out.insert(oid); // the actors dict's keys
			}
		}
		for (int64_t oid : owned) {
			if (terrain.count(oid)) {
				out.insert(oid);
			}
		}
		for (int64_t oid : retired) {
			if (terrain.count(oid)) {
				out.insert(oid);
			}
		}
		for (int64_t key : slinky_groups.order) {
			if (terrain.count(key)) {
				out.insert(key);
			}
			for (int64_t o : *slinky_groups.find(key)) {
				if (terrain.count(o)) {
					out.insert(o);
				}
			}
		}
		for (int64_t oid : actors.order) {
			const Row &r = *actors.find(oid);
			// row: objid, parent (*_id/objid keys), chain list, ai['leader'] / ['slinky_group']
			if (terrain.count(r.objid)) {
				out.insert(r.objid);
			}
			for (int64_t c : r.chain) {
				if (terrain.count(c)) {
					out.insert(c);
				}
			}
			terrain_visit(r.props, terrain, out);
		}
	}
};

// ---------------------------------------------------------------- mechanics

struct NativeState {
	double start[2];
	Dictionary move;
	double epoch;
	bool has_last = false;
	double last = 0;
};
struct Mover {
	double home[2];
	double lo, hi;
	int64_t direction;
	double speed;
	bool turtle;
	double last;
};
struct PincerGroup {
	std::vector<int64_t> ids;
	double left, right, y, next;
	std::optional<double> pending, restore;
	double last;
};

class EstMechanics : public Controller {
public:
	ActorSession *host;
	EstPresentation *presentation;
	std::set<int64_t> owned, retired;
	OrderedMap<int64_t, NativeState> native;
	OrderedMap<int64_t, Mover> movers;
	std::vector<PincerGroup> pincers;
	OrderedMap<int64_t, int64_t> blobs;
	Counts counts;
	Dedupe dedupe;

	EstMechanics(ActorSession *p_host, EstPresentation *p_presentation) : host(p_host), presentation(p_presentation) {}

	void prepare() override {
		Dictionary pairs = host->recipe.get("gate_pairs", Dictionary());
		Array doors = pairs.keys();
		for (int64_t i = 0; i < doors.size(); i++) {
			Dictionary pair = pairs[doors[i]];
			int64_t blob = py::to_int(pair["blob"]);
			blobs.set(blob, py::to_int(doors[i]));
			owned.insert(blob);
			Actor *row = host->actor(blob);
			if (row != nullptr) {
				row->tags["_mechanic"] = true;
			}
		}
		auto surfaces = host_surfaces(host);
		for (int64_t oid : host->actors.order) {
			Actor *row = host->actor(oid);
			Dictionary props = row->props;
			Dictionary move = dict_or_empty(props.get("move", Variant()));
			if (!move.is_empty() && !row->tagged("_est_driven")) {
				native.set(oid, { { row->pos[0], row->pos[1] }, py::deepcopy(move), host->room_time });
				row->tags["_mechanic_motion"] = true;
			}
			if (row->vid == "jungle.stonepusher" || row->vid == "jungle.turtlebody") {
				owned.insert(oid);
				row->tags["_mechanic"] = true;
				double x = row->pos[0], y = row->pos[1], w = pnum(props, "wmp");
				std::optional<std::array<double, 5>> platform;
				double best = 0;
				for (auto &s : surfaces) {
					if (s[4] == 2 && s[2] >= w) {
						double score = std::fabs(s[1] - (y + pnum(props, "hmp"))) + std::fabs(s[0] + s[2] / 2 - (x + w / 2));
						if (!platform || score < best) {
							platform = s;
							best = score;
						}
					}
				}
				double lo, hi, speed;
				if (row->vid == "jungle.stonepusher" && platform) {
					lo = (*platform)[0];
					hi = (*platform)[0] + (*platform)[2] - w;
					speed = 25600.;
				} else {
					lo = x - 192 * 256;
					hi = x + 192 * 256;
					speed = 24000.;
				}
				movers.set(oid, { { x, y }, pmin(lo, x), pmax(hi, x), py::eq(pget(props, "facing"), (int64_t)180) ? -1 : 1, speed, row->vid == "jungle.turtlebody",
										host->room_time });
			}
		}
		prepare_pincers();
	}

	void prepare_pincers() {
		std::vector<int64_t> available;
		for (int64_t oid : host->actors.order) {
			if (host->actor(oid)->vid == "jungle.pincer") {
				available.push_back(oid);
			}
		}
		std::vector<int64_t> sorted = available;
		std::stable_sort(sorted.begin(), sorted.end(), [&](int64_t a, int64_t b) {
			Actor *x = host->actor(a), *y = host->actor(b);
			if (x->pos[0] != y->pos[0]) {
				return x->pos[0] < y->pos[0];
			}
			return x->pos[1] < y->pos[1];
		});
		std::set<int64_t> used;
		for (int64_t oid : sorted) {
			if (used.count(oid)) {
				continue;
			}
			Actor *row = host->actor(oid);
			double x = row->pos[0], y = row->pos[1], w = pnum(row->props, "wmp", 34560);
			std::optional<std::pair<double, int64_t>> best;
			for (int64_t key : available) {
				Actor *other = host->actor(key);
				if (used.count(key) || key == oid || !(other->pos[0] > x) || !(std::fabs(other->pos[1] - y) < 512) || !(other->pos[0] - x <= 150000)) {
					continue;
				}
				std::pair<double, int64_t> c{ std::fabs(other->pos[0] - x), key };
				if (!best || c < *best) {
					best = c;
				}
			}
			std::vector<int64_t> ids{ oid };
			if (best) {
				ids.push_back(best->second);
			}
			double right = 0;
			bool first = true;
			for (int64_t key : ids) {
				used.insert(key);
				owned.insert(key);
				Actor *a = host->actor(key);
				a->tags["_mechanic"] = true;
				double r = a->pos[0] + pnum(a->props, "wmp", w);
				right = first ? r : pmax(right, r);
				first = false;
			}
			pincers.push_back({ ids, x, right, y, host->room_time + 8., std::nullopt, std::nullopt, host->room_time });
		}
	}

	std::vector<std::array<double, 2>> players() {
		std::vector<std::array<double, 2>> out;
		std::vector<const PlayerState *> list;
		if (!host->players.empty()) {
			list = host->players;
		} else {
			list.push_back(host->player);
		}
		for (const PlayerState *p : list) {
			if (p != nullptr && p->alive) {
				out.push_back({ (double)p->cx(), (double)(p->ymp + p->hmp) });
			}
		}
		return out;
	}

	void native_position(int64_t oid, std::set<int64_t> &visiting) {
		Actor *row = host->actor(oid);
		NativeState *state = native.find(oid);
		if (row == nullptr || state == nullptr || visiting.count(oid)) {
			return;
		}
		visiting.insert(oid);
		Dictionary move = state->move;
		double at = host->room_time, elapsed = pmax(0., at - state->epoch);
		Variant parent = dict_or_empty(move.get("relativeto", Variant())).get("objid", Variant());
		double origin[2] = { 0., 0. };
		if (parent.get_type() != Variant::NIL) {
			int64_t pid = py::to_int(parent);
			native_position(pid, visiting);
			Actor *parent_row = host->actor(pid);
			row = host->actor(oid);
			if (parent_row == nullptr) {
				if (row != nullptr && row->vid.is_empty()) {
					host->retire(oid, "INTERNAL");
					retired.insert(oid);
				}
				visiting.erase(oid);
				return;
			}
			origin[0] = parent_row->pos[0];
			origin[1] = parent_row->pos[1];
		}
		if (row == nullptr) {
			visiting.erase(oid);
			return;
		}
		Dictionary ellipse = dict_or_empty(move.get("elliptical", Variant()));
		double position[2];
		if (!ellipse.is_empty()) {
			double period = pmax(1, pnum(ellipse, "period", 6000));
			double phase = pnum(ellipse, "pos", 0) + elapsed * 1000;
			double angle = phase / period * 2 * PI;
			double ra = pnum(ellipse, "radiusamp", 0) + pnum(ellipse, "ravel", 0) * 1000 * elapsed;
			double rb = pnum(ellipse, "radiusbmp", std::fabs(ra)) + pnum(ellipse, "rbvel", 0) * 1000 * elapsed;
			position[0] = origin[0] + pnum(ellipse, "xmp", 0) + ra * std::cos(angle);
			position[1] = origin[1] + pnum(ellipse, "ymp", 0) + rb * std::sin(angle);
		} else if (py::truthy(move.get("follow", Variant())) && parent.get_type() != Variant::NIL) {
			double dx = row->pos[0] - origin[0], dy = row->pos[1] - origin[1];
			double distance = py::hypot(dx, dy);
			double limit = pnum(dict_or_empty(move["follow"]), "maxdist", 48) * 256;
			if (distance > limit) {
				position[0] = origin[0] + dx / distance * limit;
				position[1] = origin[1] + dy / distance * limit;
			} else {
				position[0] = row->pos[0];
				position[1] = row->pos[1];
			}
		} else {
			double start[2] = { 0., 0. };
			if (parent.get_type() == Variant::NIL) {
				start[0] = state->start[0];
				start[1] = state->start[1];
			}
			auto point = jungle_motion_position(start, move, elapsed);
			position[0] = origin[0] + point[0];
			position[1] = origin[1] + point[1];
		}
		double previous[2] = { row->pos[0], row->pos[1] };
		row->pos[0] = position[0];
		row->pos[1] = position[1];
		row->pos_int[0] = row->pos_int[1] = false;
		double dt = at - (state->has_last ? state->last : state->epoch);
		for (int j = 0; j < 2; j++) {
			row->vel[j] = dt > 0 ? (position[j] - previous[j]) / dt : 0.;
		}
		state->has_last = true;
		state->last = at;
		visiting.erase(oid);
	}

	void step(double dt) override {
		double at = host->room_time;
		for (int64_t oid : std::vector<int64_t>(movers.order)) {
			Mover &state = *movers.find(oid);
			Actor *row = host->actor(oid);
			if (row == nullptr) {
				continue;
			}
			double old[2] = { row->pos[0], row->pos[1] };
			double x = old[0] + state.direction * state.speed * dt;
			if (x < state.lo) {
				x = 2 * state.lo - x;
				state.direction = 1;
			}
			if (x > state.hi) {
				x = 2 * state.hi - x;
				state.direction = -1;
			}
			double y = state.home[1];
			if (state.turtle) {
				y += std::sin(at * PI / 4) * 8192;
			}
			row->pos[0] = x;
			row->pos[1] = y;
			row->pos_int[0] = row->pos_int[1] = false;
			row->vel[0] = dt ? (x - old[0]) / dt : 0.;
			row->vel[1] = dt ? (y - old[1]) / dt : 0.;
			host->batch.move_to(oid, py::round(x), py::round(y), std::max((int64_t)1, py::round(dt * 1000)), 0);
		}
		for (int64_t oid : std::vector<int64_t>(host->actors.order)) {
			Actor *row = host->actor(oid);
			if (row == nullptr) {
				continue;
			}
			if (row->tagged("_est_driven")) {
				native.pop(oid);
				continue;
			}
			NativeState *state = native.find(oid);
			if (state != nullptr && py_equal(state->move, row->props.get("move", Variant()))) {
				continue;
			}
			if (py::truthy(row->props.get("move", Variant()))) {
				native.set(oid, { { row->pos[0], row->pos[1] }, py::deepcopy(row->props["move"]), at });
				row->tags["_mechanic_motion"] = true;
			}
		}
		for (int64_t oid : std::vector<int64_t>(native.order)) {
			std::set<int64_t> visiting;
			native_position(oid, visiting);
		}
		auto list = players();
		for (PincerGroup &pair : pincers) {
			std::vector<int64_t> alive;
			for (int64_t oid : pair.ids) {
				if (host->actor(oid) != nullptr) {
					alive.push_back(oid);
				}
			}
			if (alive.empty()) {
				continue;
			}
			if (pair.restore && at >= *pair.restore) {
				for (int64_t oid : alive) {
					host->batch.animprops(oid, 1, 660, false, 0);
				}
				pair.restore.reset();
			}
			bool near = false;
			for (auto &p : list) {
				if (pair.left - 8192 <= p[0] && p[0] <= pair.right + 8192 && pair.y - 81920 <= p[1] && p[1] <= pair.y + 34560 + 4096) {
					near = true;
					break;
				}
			}
			if (near && !pair.pending && at - pair.last >= 4.) {
				pair.pending = at + 1.;
			}
			if (at >= pair.next || (pair.pending && at >= *pair.pending)) {
				pair.next = at + 8.;
				pair.pending.reset();
				pair.restore = at + 2.5;
				pair.last = at;
				for (int64_t oid : alive) {
					presentation->action(oid, "pincer", token_of(at));
				}
				counts.add("pincer_slashes");
			}
		}
	}

	void unlock(int64_t blob) {
		int64_t door = *blobs.find(blob);
		Actor *row = host->actor(door);
		if (row != nullptr) {
			row->props["interact"] = (int64_t)1;
			host->batch.modify(door, "INTERACT", (int64_t)1, Variant(), Variant(), String(), Variant(), 0);
		}
		host->unlock("doorblob:" + String::num_int64(blob));
		counts.add("doors_unlocked");
	}

	bool feedback(const Dictionary &event) override {
		Variant kind = event.get("kind", Variant());
		if (!(kind == Variant("damage") || kind == Variant("destroy"))) {
			return false;
		}
		if (event.has("ownerid") && (py::truthy(event["ownerid"]) ? py::to_int(event["ownerid"]) : 0) != host->worldid) {
			return false;
		}
		Variant v = event.has("victim") ? event["victim"] : event.get("objid", (int64_t)0);
		int64_t oid = py::truthy(v) ? py::to_int(v) : 0;
		if (!owned.count(oid)) {
			return false;
		}
		if (retired.count(oid)) {
			return true;
		}
		if (dedupe.check(event_token(event, { "event_id", "seq", "native_t", "source_t_ms" }))) {
			return true;
		}
		Actor *row = host->actor(oid);
		if (row == nullptr) {
			retired.insert(oid);
			return true;
		}
		if (py::truthy(row->props.get("invulnerable", Variant())) || !blobs.has(oid)) {
			return true;
		}
		Variant reason = event.get("reason", (int64_t)2);
		if (kind == Variant("damage")) {
			Variant val = event.has("value") ? event["value"] : event.get("val", (int64_t)0);
			int64_t value = py::truthy(val) ? py::to_int(val) : 0;
			if (value <= 0) {
				return true;
			}
			int64_t hp = std::max((int64_t)0, py::to_int(row->hp) - value);
			row->hp = hp;
			row->props["hitpoints"] = hp;
			host->batch.modify(oid, "HITPOINTS", hp, Variant(), Variant(), String(), Variant(), 0);
			if (hp > 0) {
				return true;
			}
			reason = (int64_t)2;
		}
		bool is_hp = py::eq(reason, (int64_t)2) || py::to_str(reason).to_upper() == "HITPOINTS";
		if (is_hp) {
			unlock(oid);
		}
		host->retire(oid, reason, kind == Variant("destroy"));
		retired.insert(oid);
		return true;
	}

	Dictionary status() override {
		return dict({ { "owned", (int64_t)owned.size() }, { "native_motions", (int64_t)native.size() }, { "moving_surfaces", (int64_t)movers.size() },
				{ "pincer_groups", (int64_t)pincers.size() }, { "counts", counts.dict() },
				{ "evidence", "D native geometry/attachments; SIM routes and pincer decisions" } });
	}

	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		for (const std::set<int64_t> *s : { &owned, &retired }) {
			for (int64_t oid : *s) {
				if (terrain.count(oid)) {
					out.insert(oid);
				}
			}
		}
		for (int64_t oid : native.order) {
			if (terrain.count(oid)) {
				out.insert(oid);
			}
			terrain_visit(native.find(oid)->move, terrain, out);
		}
		for (int64_t oid : movers.order) {
			if (terrain.count(oid)) {
				out.insert(oid);
			}
		}
		for (const PincerGroup &p : pincers) {
			for (int64_t oid : p.ids) {
				if (terrain.count(oid)) {
					out.insert(oid);
				}
			}
		}
		for (int64_t blob : blobs.order) {
			if (terrain.count(blob)) {
				out.insert(blob);
			}
		}
	}
};

} // namespace

std::array<double, 2> jungle_motion_position(const double start[2], const Dictionary &move, double elapsed) {
	if (move.is_empty()) {
		return { start[0], start[1] };
	}
	Variant vel_v = move.get("vel", Variant());
	if (py::truthy(vel_v)) {
		Dictionary vel = vel_v;
		const double V = 1000. / 256.;
		return { start[0] + pnum(vel, "xvel", 0) * V * elapsed + .5 * pnum(vel, "xaccel", 0) * 3906.25 * elapsed * elapsed,
			start[1] + pnum(vel, "yvel", 0) * V * elapsed + .5 * pnum(vel, "yaccel", 0) * 3906.25 * elapsed * elapsed };
	}
	Array points;
	Dictionary wp = dict_or_empty(move.get("waypoint", Variant()));
	Variant pts = wp.get("points", Variant());
	if (pts.get_type() == Variant::ARRAY) {
		points = pts;
	} else if (move.has("to")) {
		points.push_back(move["to"]);
	}
	double position[2] = { start[0], start[1] };
	double remaining = pmax(0., elapsed);
	for (int64_t i = 0; i < points.size(); i++) {
		Dictionary point = points[i];
		double end[2] = { pnum(point, "xmp", position[0]), pnum(point, "ymp", position[1]) };
		double seconds = pmax(0., pnum(point, "dt", 0) / 1000.);
		if (seconds > 0 && remaining < seconds) {
			double factor = remaining / seconds;
			return { position[0] + (end[0] - position[0]) * factor, position[1] + (end[1] - position[1]) * factor };
		}
		position[0] = end[0];
		position[1] = end[1];
		remaining -= seconds;
	}
	return { position[0], position[1] };
}

std::unique_ptr<Runtime> exploration(Transport *server, RoomInstance *instance, Bridge *bridge, Pack *pack, std::string *error) {
	PackedByteArray mid = pack->archive->read("localserver/maps/jungle_mid/params.py");
	PackedByteArray boss = pack->archive->read("localserver/maps/jungle_boss/params.py");
	Dictionary fauna = py_literals(std::string((const char *)mid.ptr(), (size_t)mid.size()));
	Dictionary boss_params = py_literals(std::string((const char *)boss.ptr(), (size_t)boss.size()));
	auto session = std::make_unique<ActorSession>(server, instance, bridge, pack, "est_run",
			[fauna, boss_params](ActorSession *host) {
				return std::make_unique<EstEnemies>(host, static_cast<EstPresentation *>(host->presentation.get()), fauna.duplicate(true), boss_params);
			},
			[](ActorSession *host) { return std::make_unique<EstMechanics>(host, static_cast<EstPresentation *>(host->presentation.get())); },
			[](ActorSession *host) { return std::make_unique<EstPresentation>(host); });
	if (!session->error.empty()) {
		*error = session->error;
	}
	std::string enemies_error = static_cast<EstEnemies *>(session->enemies.get())->error;
	if (!enemies_error.empty() && error->empty()) {
		*error = enemies_error;
	}
	return session;
}

} // namespace est
} // namespace fullrun
