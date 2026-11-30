// The Star Cathedral's full run (localserver/maps/sc_run), in C++
// (research/docs/FULL_RUN_NATIVE_PORT.md): run.py ScLevelRun, session.py
// ScRunLiveSession's snapshot/progress/transients, and full_map_worker's
// sc_run paths (Gen announcements, the firing-sequence timer, the collapse
// and its boss warp, the progress flush, sc_progress in every reply).

#include "fullrun_actors.h"
#include "fullrun_gen.h"
#include "fullrun_kernel.h"
#include "fullrun_sc_encounters.h"
#include "fullrun_sc_gen.h"
#include "fullrun_sc_live.h"
#include "fullrun_sc_rooms.h"

#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>
#include <functional>
#include <set>

using namespace godot;

namespace fullrun {

namespace {

Dictionary pydict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}

// run.py ScLevelRun (its clock is time.monotonic, as the worker's)
class ScLevelRun : public LevelRun {
public:
	static constexpr double INITIAL_SECONDS = 24 * 60, GEN_BONUS_SECONDS = 120, COLLAPSE_SECONDS = 24.;
	ScLevelRun(std::unique_ptr<Pack> p_pack, int64_t p_seed) : LevelRun(std::move(p_pack), p_seed) {
		// a frozen (replayed) clock is the Python worker's elapsed time since its start
		started_at = wall_clock_frozen ? 0.0 : clock();
	}
	double started_at;
	std::set<int64_t> gens;
	std::optional<double> collapse_started;
	std::map<std::string, double> room_seen;
	int64_t timer_notice_boundary = 0;
	int64_t announced_gen_count = 0;
	bool announced = false;

	static double clock() { return wall_clock_frozen ? wall_clock_value : (double)Time::get_singleton()->get_ticks_usec() / 1e6; }
	bool boss_entered() const { return current == "boss" || completed; }
	double remaining(std::optional<double> now = std::nullopt) const {
		double t = now ? *now : clock();
		return std::max(0., INITIAL_SECONDS + GEN_BONUS_SECONDS * (double)gens.size() - (t - started_at));
	}
	std::optional<int64_t> timer_notice() {
		double now = clock();
		int64_t boundary = (int64_t)std::floor(std::max(0., now - started_at) / 60);
		if (boundary <= timer_notice_boundary) {
			return std::nullopt;
		}
		timer_notice_boundary = boundary;
		if (collapse_started || boss_entered()) {
			return std::nullopt;
		}
		int64_t minutes = (int64_t)std::ceil(remaining(now) / 60);
		return minutes > 0 ? std::optional<int64_t>(minutes) : std::nullopt;
	}
	bool mark_gen(int64_t index, double now) {
		if (index < 0 || index > 3 || gens.count(index)) {
			return false;
		}
		gens.insert(index);
		events.push_back(pydict({ { "kind", "gen_destroyed" }, { "index", index }, { "bonus_seconds", (int64_t)GEN_BONUS_SECONDS } }));
		if (gens.size() == 4) {
			collapse_started = now;
		}
		return true;
	}
	void observe(RoomInstance *instance) {
		double now = clock();
		if (py::truthy(instance->flags.get("gen_destroyed", Variant()))) {
			mark_gen(py::to_int(((Dictionary)instance->recipe["metadata"])["gen_index"]), now);
		}
		room_seen[instance->role] = now;
	}
	std::optional<double> collapse_age() const {
		if (!collapse_started) {
			return std::nullopt;
		}
		return std::max(0., clock() - *collapse_started);
	}
	bool boss_due() const {
		auto age = collapse_age();
		return !boss_entered() && age && *age >= COLLAPSE_SECONDS;
	}
	bool allows(const Dictionary &link, const std::string &role = "") override {
		Variant destination = link.get("destination", Variant());
		if (boss_due() && destination != Variant("boss") && destination != Variant("home") && destination != Variant("lobby")) {
			return false;
		}
		if (destination == Variant("boss")) {
			return gens.size() == 4;
		}
		if (link.get("requires", Variant()) == Variant("mid_cleared")) {
			RoomInstance *r = room(role);
			return r != nullptr && py::truthy(r->flags.get("mid_cleared", Variant()));
		}
		return LevelRun::allows(link, role);
	}
	Dictionary status() override {
		Dictionary out = LevelRun::status();
		Array generators;
		for (int64_t g : gens) {
			generators.push_back(g);
		}
		out["generators"] = generators;
		out["remaining_seconds"] = remaining();
		auto age = collapse_age();
		out["collapse_age"] = age ? Variant(*age) : Variant();
		out["boss_entered"] = boss_entered();
		return out;
	}
};

const std::set<std::string> TRANSIENT = { "sc.aim", "sc.aimend", "sc.sliver", "sc.sliverx", "sc.burst", "sc.shard", "sc.golemb", "sc.golemw",
	"sc.wraith", "sc.enginefire", "sc.enginefireseed", "sc.enginefireub" };

class ScWorker : public Worker {
public:
	ScWorker(std::shared_ptr<Archive> a, std::unique_ptr<Pack> pack, int64_t seed) : Worker("sc_run", a, std::move(pack), seed) {
		run = std::make_unique<ScLevelRun>(std::move(run->pack), seed);
	}
	ScLevelRun *sc() { return static_cast<ScLevelRun *>(run.get()); }
	std::map<std::string, int64_t> shake_levels; // wrapper._shake_level
	// the boss's programs and their precomputation, shared by the process
	// (sc::boss_programs); held for the run once asked for
	std::shared_ptr<sc::boss::SharedPrograms> boss_programs;

	static std::string encounter_kind(RoomInstance *instance) {
		Variant kind = ((Dictionary)instance->recipe["metadata"]).get("encounter_kind", Variant());
		return py::truthy(kind) ? py::utf8(kind) : "";
	}
	static bool is_encounter(const std::string &kind) { return kind == "patriarch" || kind == "bonesaw" || kind == "hive" || kind == "boss"; }

	// run_generation.generate_room for sc_run: arrivals keep the native feet,
	// for the standard 20x40 logical footprint (ScRunLiveSession.entry_position)
	void compile_room(RoomInstance *instance, Dictionary &compiled) override {
		Dictionary entries = compiled.get("entries", Dictionary());
		Array names = entries.keys();
		for (int64_t i = 0; i < names.size(); i++) {
			std::string err;
			auto point = sc::arrival(instance->recipe, names[i], 10240, 20480, &err);
			if (!err.empty()) {
				error = err;
				return;
			}
			if (!point) {
				// RunLiveSession.entry_position for an entry with no door
				if (String(names[i]).begins_with("door_")) {
					error = "sc_run entry " + py::utf8(names[i]) + " has no port (not ported)";
					return;
				}
				Array value = ((Dictionary)instance->recipe["entries"])[names[i]];
				Array footprint = ((Dictionary)instance->recipe["metadata"]).get("spawn_footprint_mp", Array());
				double width = footprint.size() == 2 ? gen::num(footprint[0]) : 10240, height = footprint.size() == 2 ? gen::num(footprint[1]) : 20480;
				point = std::array<int64_t, 2>{ py::round(gen::num(value[0]) + (width - 10240) / 2), py::round(gen::num(value[1]) + height - 20480) };
			}
			Array row;
			row.push_back((*point)[0]);
			row.push_back((*point)[1]);
			entries[names[i]] = row;
		}
		Array footprint;
		footprint.push_back((int64_t)10240);
		footprint.push_back((int64_t)20480);
		((Dictionary)compiled["metadata"])["spawn_footprint_mp"] = footprint;
	}

	// ScRunLiveSession._clear_transients
	void clear_transients(RoomInstance *instance) {
		ActorSession *host = dynamic_cast<ActorSession *>(instance->runtime.get());
		std::set<int64_t> stale;
		Dictionary objects = instance->recipe["objects"];
		Array keys = objects.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Variant vid = ((Dictionary)objects[keys[i]]).get("vid", Variant());
			if (vid.get_type() == Variant::STRING && TRANSIENT.count(py::utf8(vid))) {
				stale.insert(py::to_int(keys[i]));
			}
		}
		if (instance->snapshot) {
			for (const ObjKey &key : instance->snapshot->objects.order) {
				if (key.first != 1) {
					continue;
				}
				Variant vid = instance->snapshot->objects.find(key)->props.get("vid_", Variant());
				if (vid.get_type() == Variant::STRING && TRANSIENT.count(py::utf8(vid))) {
					stale.insert(key.second);
				}
			}
		}
		if (host != nullptr) {
			for (int64_t oid : host->actors.order) {
				if (TRANSIENT.count(py::utf8(host->actors.find(oid)->vid))) {
					stale.insert(oid);
				}
			}
			for (int64_t oid : sc::rooms::enemy_effects(host)) {
				stale.insert(oid);
			}
			for (int64_t oid : sc::rooms::released_monk_orbs(host)) {
				stale.insert(oid);
			}
		}
		for (int64_t oid : stale) {
			objects.erase(oid);
			if (host != nullptr && host->actor(oid) != nullptr) {
				sc::rooms::retire_transient(host, oid);
			}
			if (instance->snapshot) {
				instance->snapshot->retire({ 1, oid });
			}
		}
	}

	// sc_progress's task screens (in key order, with each one's rank) and
	// minute sprites (by xmp, stable), per room. The recipe's objects keep
	// their keys, vids and places while a run lasts (clear_transients drops
	// only TRANSIENT ones), and reading every object's vid on every step was
	// ~13 % of an occupied room's kernel step (MEASURED 2026-11-16, ESC run, 8
	// players over 6 rooms). Rebuilt when the objects Dictionary or its size
	// changes. Same changes, same order.
	struct ProgressSlots {
		Dictionary objects;
		int64_t size = -1;
		std::vector<std::pair<int64_t, size_t>> slots;
		std::vector<int64_t> minutes_ids;
	};
	std::map<std::string, ProgressSlots> progress_slots;
	const ProgressSlots &progress_slots_of(RoomInstance *instance) {
		Dictionary objects = instance->recipe["objects"];
		ProgressSlots &cached = progress_slots[instance->role];
		if (cached.size == objects.size() && UtilityFunctions::is_same(cached.objects, objects)) {
			return cached;
		}
		cached = ProgressSlots();
		cached.objects = objects;
		cached.size = objects.size();
		Array keys = objects.keys();
		std::vector<int64_t> slots, &minutes_ids = cached.minutes_ids;
		for (int64_t i = 0; i < keys.size(); i++) {
			String vid = ((Dictionary)objects[keys[i]]).get("vid", "");
			if (vid.begins_with("sc.task")) {
				slots.push_back(py::to_int(keys[i]));
			}
			if (vid.begins_with("sc.min")) {
				minutes_ids.push_back(py::to_int(keys[i]));
			}
		}
		std::vector<int64_t> sorted_slots = slots;
		std::sort(sorted_slots.begin(), sorted_slots.end());
		for (int64_t oid : slots) {
			cached.slots.push_back({ oid, (size_t)(std::find(sorted_slots.begin(), sorted_slots.end(), oid) - sorted_slots.begin()) });
		}
		if (!minutes_ids.empty()) {
			std::stable_sort(minutes_ids.begin(), minutes_ids.end(), [&](int64_t a, int64_t b) {
				return gen::num(((Dictionary)objects[a]).get("xmp", (int64_t)0)) < gen::num(((Dictionary)objects[b]).get("xmp", (int64_t)0));
			});
		}
		return cached;
	}

	// ScRunLiveSession.apply_progress's own part: task screens and minute sprites
	void sc_progress(RoomInstance *instance, bool emit) {
		const ProgressSlots &cached = progress_slots_of(instance);
		for (const auto &slot : cached.slots) {
			bool filled = slot.second < sc()->gens.size();
			change(instance, slot.first, "vid", filled ? "sc.taskfull" : "sc.taskempty", emit);
		}
		const std::vector<int64_t> &minutes_ids = cached.minutes_ids;
		if (!minutes_ids.empty()) {
			int64_t minutes = std::min((int64_t)(4 * minutes_ids.size()), (int64_t)std::ceil(sc()->remaining() / 60));
			for (auto it = minutes_ids.rbegin(); it != minutes_ids.rend(); ++it) {
				int64_t value = std::min((int64_t)4, minutes);
				minutes -= value;
				change(instance, *it, "vid", "sc.min" + String::num_int64(value), emit);
			}
		}
	}
	void progress(RoomInstance *instance, bool emit) override {
		apply_progress(run.get(), instance, emit);
		sc_progress(instance, emit);
	}

	// ScRunLiveSession.initial_snapshot
	bool sc_initial_snapshot(RoomInstance *instance, std::string *err) {
		clear_transients(instance);
		if (!initial_snapshot(layouts, run.get(), instance, err)) {
			return false;
		}
		sc_progress(instance, false);
		ActorSession *host = dynamic_cast<ActorSession *>(instance->runtime.get());
		auto last = sc()->room_seen.find(instance->role);
		if (host != nullptr && last != sc()->room_seen.end()) {
			double elapsed = std::max(0., ScLevelRun::clock() - last->second);
			instance->snapshot->advance(elapsed);
			host->room_time += elapsed;
			host->wire_ms += elapsed * 1000;
			host->wire_end_ms = py::round(host->wire_ms);
			host->sent_ms = host->wire_end_ms;
			host->slice_ms = 0;
			sc::rooms::mechanics_resume(host, elapsed);
			sc::rooms::enemies_resume(host, elapsed);
			host->expire_lifetimes();
			if (!host->batch.empty()) {
				host->batch.dt = 0;
				instance->snapshot->apply(host->batch.message());
				host->sent_ms = host->wire_end_ms;
				host->batch.clear();
				host->pending_creates.clear();
				host->pending_order.clear();
			}
		}
		sc()->room_seen[instance->role] = ScLevelRun::clock();
		progress(instance, false);
		return true;
	}

	Dictionary activate(const String &role_in, bool want_reply, bool resume) override {
		if (!run->pack->room_names().has(role_in)) {
			return failure("ValueError: Unknown room: " + role_in);
		}
		std::string r = py::utf8(role_in);
		std::string previous = role;
		if (previous != r && wrappers.count(previous)) {
			RoomInstance *old = run->room(previous);
			if (old != nullptr) {
				sc()->observe(old);
			}
		}
		role = r;
		run->current = r;
		std::unique_ptr<Bridge> &slot = bridges[r];
		if (!slot) {
			slot = std::make_unique<Bridge>();
		}
		bridge = slot.get();
		RoomInstance *instance = run->room(r);
		if (instance == nullptr) {
			return failure(py::str(run->error));
		}
		server.instance = instance;
		std::string err;
		if (instance->runtime && resume) {
			if (!sc_initial_snapshot(instance, &err)) {
				return failure(py::str(err));
			}
		}
		if (!instance->runtime) {
			if (!sc_initial_snapshot(instance, &err)) {
				return failure(py::str(err));
			}
			instance->runtime = create_runtime(instance);
			if (!error.empty()) {
				return failure(py::str(error));
			}
			wrappers.insert(r);
		}
		progress(instance, true);
		return want_reply ? reply(true) : Dictionary();
	}

	// A Cathedral run split over several room hosts (retail_game.gd room
	// parts): each host's kernel steps its own rooms; the run's clock and its
	// generators are the run's. `elapsed_s`: the run's age (its hub's epoch),
	// so every part's firing sequence counts from one start; `gens`: every
	// generator destroyed anywhere (each marked here as when it arrives: its
	// bonus, the collapse at the fourth, this part's own announcement).
	Dictionary sync(const Dictionary &command) override {
		ScLevelRun *s = sc();
		double now = ScLevelRun::clock();
		Variant elapsed = command.get("elapsed_s", Variant());
		if (elapsed.get_type() == Variant::INT || elapsed.get_type() == Variant::FLOAT) {
			s->started_at = now - (double)elapsed;
			// its minute lines from the next minute on, not a catch-up line now
			s->timer_notice_boundary = std::max(s->timer_notice_boundary, (int64_t)std::floor(std::max(0., now - s->started_at) / 60));
		}
		Array gens = command.get("gens", Array());
		for (int64_t i = 0; i < gens.size(); i++) {
			s->mark_gen(py::to_int(gens[i]), now);
		}
		// another part's generators and collapse: that part said so to the
		// whole run (retail_game.gd run_announce), not this one again
		s->announced_gen_count = std::max(s->announced_gen_count, (int64_t)s->gens.size());
		if (s->collapse_started) {
			s->announced = true;
		}
		Dictionary out;
		out["ok"] = true;
		out["op"] = "run_sync";
		Dictionary progress = run->status();
		progress["boss_due"] = s->boss_due();
		out["sc_progress"] = progress;
		return out;
	}

	static bool ported(const std::string &kind) { return kind == "patriarch" || kind == "hive" || kind == "bonesaw" || kind == "boss"; }

	bool encounter_finished(RoomInstance *instance) override {
		std::string kind = encounter_kind(instance);
		if (is_encounter(kind)) {
			bool done = ported(kind) && static_cast<sc::Encounter *>(instance->runtime.get())->done();
			if (done && kind != "boss") {
				instance->flags["mid_cleared"] = true;
			}
			return done;
		}
		return py::truthy(instance->flags.get("mid_cleared", Variant()));
	}

	std::unique_ptr<Runtime> create_runtime(RoomInstance *instance) override {
		std::string kind = encounter_kind(instance);
		if (ported(kind)) {
			std::string err;
			std::unique_ptr<Runtime> runtime;
			if (kind == "boss") {
				if (!boss_programs) {
					boss_programs = sc::boss_programs(archive);
				}
				runtime = sc::boss_session(&server, bridge, *archive, run->pack->dynamic_templates(), instance, run->pack->game, boss_programs, &err,
						run->pack->elite);
			} else if (kind == "bonesaw") {
				runtime = sc::bonesaw_session(&server, bridge, *archive, run->pack->dynamic_templates(), instance, run->pack->game, &err);
			} else {
				auto make = kind == "patriarch" ? sc::patriarch_session : sc::hive_session;
				runtime = make(&server, bridge, *archive, run->pack->dynamic_templates(), instance, &err);
			}
			if (!err.empty()) {
				error = err;
			}
			return runtime;
		}
		if (is_encounter(kind)) {
			error = "sc_run " + kind + " encounter is not ported yet";
			return nullptr;
		}
		std::string err;
		std::unique_ptr<Runtime> runtime = sc::exploration(&server, instance, bridge, run->pack.get(), &err);
		if (!err.empty()) {
			error = err;
		}
		return runtime;
	}

	void after_runtime_step(RoomInstance *instance) override {
		ScLevelRun *s = sc();
		s->observe(instance);
		int64_t count = (int64_t)s->gens.size();
		for (int64_t index = s->announced_gen_count + 1; index < count + 1; index++) {
			server.output.push_back(pydict({ { "kind", "announcement" }, { "text", "Gen" + String::num_int64(index) + " Offline" } }));
		}
		s->announced_gen_count = count;
		auto minutes = s->timer_notice();
		if (minutes) {
			server.output.push_back(pydict({ { "kind", "announcement" }, { "text", "Firing Sequence Completes in " + String::num_int64(*minutes) + " Minutes" } }));
		}
		auto age = s->collapse_age();
		if (age && !s->boss_entered()) {
			if (!s->announced) {
				server.output.push_back(pydict({ { "kind", "announcement" }, { "text", "Firing Sequence Cancelled" } }));
				s->announced = true;
			}
			int64_t level = std::min((int64_t)20, (int64_t)*age);
			if (level > shake_levels[role]) {
				server.output.push_back(pydict({ { "kind", "screenshake" }, { "magnitude", 2 * level }, { "duration", (int64_t)1000 } }));
				shake_levels[role] = level;
			}
			if (s->boss_due()) {
				bridge->commands.push_back(pydict({ { "kind", "sc_boss_warp" } }));
			}
		}
	}

	// SC progress updates join the room's commit (RunLiveSession._flush_progress)
	void after_progress(RoomInstance *instance) override {
		DeltaBatch *batch = instance->runtime ? instance->runtime->delta_batch() : nullptr;
		if (batch == nullptr || batch->empty()) {
			return;
		}
		batch->dt = 0;
		std::string err;
		server.send_delta(batch->encode(&err));
		if (!err.empty() && server.error.empty()) {
			server.error = err;
		}
		batch->clear();
	}

	void decorate_reply(Dictionary &result, Array &commands, RoomInstance *instance, bool initial) override {
		if (encounter_kind(instance) == "patriarch" && instance->runtime) {
			static_cast<sc::Encounter *>(instance->runtime.get())->commands(commands);
		}
		Dictionary progress = run->status();
		progress["boss_due"] = sc()->boss_due();
		result["sc_progress"] = progress;
	}
};

// The Elite Star Cathedral full run (esc_run): the Star Cathedral's run with
// elite enemies. USER-REQUESTED (2026-11-10): "build elite sc full run"; its
// boss is the standalone Elite Star Cathedral boss (sc_boss_elite, Godot's
// game/scripts/sc_arena.gd ELITE), where the game sends this run's boss
// room (WorldRunState.address). The real game has no Elite Star Cathedral
// (sc_arena.gd: r4's USER-DEFINED variant), so nothing was recorded.
// INFERRED: every enemy stat the run's SC data gives is scaled as r4's elite
// boss scales its enemies (sc_arena.gd ELITE enemy_hp 1.5 and enemy_damage
// 1.25, integer halves rounding up): hit points (hitpoints, maxhitpoints,
// the encounters' hp, initial_hp and Bonesaw's required_damage) x1.5, every
// hit (damage, hitboxdamage) x1.25, in the rooms, the dynamic templates and
// the guardians' entities alike. USER-REQUESTED (2026-11-10): "Things shoud
// move faster" -- the guardians' movement and shots 1.2x as fast (their
// entities' *speed_px_s and *acceleration_px_s2 x1.2, travel times / 1.2;
// INFERRED from ELITE squid_speed / projectile_speed 1.2; the rooms' own
// enemies: rooms::ELITE_SPEED), "elite hive should be in there too" -- the
// Hive is the Elite Hive (game/scripts/hive_boss.gd elite: its 20,000 stage
// 25,000, i.e. its health x1.25, hits x1.25, its clock (refills, spawns, the
// mouths' animation, the steering windows) and its spirits and slivers
// 1.25x as fast). Layouts are the Star Cathedral's own.
void elite_stats(Variant &value, const std::string &path) {
	if (path.rfind("maps/sc_", 0) != 0) {
		return;
	}
	const bool hive = path.rfind("maps/sc_hive/", 0) == 0;
	const bool entities = path.size() >= 13 && path.compare(path.size() - 13, 13, "entities.json") == 0;
	constexpr double HIVE_TICK = 1.25;
	// the Hive's own body (its overlay, in the Hive room's and the run's
	// templates too) is the Elite Hive's wherever it is
	static const Variant HIVE_BODY = String("sc.spirithiveoverlay");
	// required_damage, timer_damage, fast_damage: the Bonesaw's damage taken
	// to fall, to start its timer and to speed up; the Hive's hp {initial,
	// refill}
	static const std::set<std::string> HEALTH = { "hitpoints", "hitpoints_", "maxhitpoints", "maxhitpoints_", "hp", "initial_hp",
		"required_damage", "timer_damage", "fast_damage" };
	static const std::set<std::string> HIVE_HP = { "initial", "refill" };
	static const std::set<std::string> HITS = { "damage", "damage_", "hitboxdamage", "hitboxdamage_" };
	static const std::set<std::string> HIVE_CLOCK = { "first_refill_s", "refill_period_s", "last_refill_s", "emit_ms", "anim_time_ms",
		"first_spawn_s", "period_s", "at_s" };
	static const std::set<std::string> HIVE_PACE = { "speed_mp_s", "speed_wire", "turn_deg_s" };
	static const std::set<std::string> TRAVEL = { "travel_s", "fast_travel_s" };
	auto ends = [](const std::string &s, const std::string &suffix) {
		return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
	};
	// the factor for `key` (0: kept); `health_key`: a health, whose placeholder 1 stays
	auto factor_of = [&](const std::string &key, const std::string &parent, bool hive_body, bool &health_key) -> double {
		health_key = HEALTH.count(key) || (hive && parent == "hp" && HIVE_HP.count(key));
		if (health_key) {
			return hive || hive_body ? HIVE_TICK : 1.5;
		}
		if (HITS.count(key)) {
			return 1.25;
		}
		if (hive) {
			return HIVE_CLOCK.count(key) ? 1 / HIVE_TICK : HIVE_PACE.count(key) ? HIVE_TICK : 0.;
		}
		if (entities && (ends(key, "speed_px_s") || ends(key, "acceleration_px_s2"))) {
			return sc::rooms::ELITE_SPEED;
		}
		return entities && TRAVEL.count(key) ? 1 / sc::rooms::ELITE_SPEED : 0.;
	};
	std::function<void(Variant &, const std::string &)> walk = [&](Variant &v, const std::string &parent) {
		if (v.get_type() == Variant::DICTIONARY) {
			Dictionary d = v;
			Array keys = d.keys();
			const bool hive_body = d.get("vid", Variant()) == HIVE_BODY || d.get("vid_", Variant()) == HIVE_BODY;
			for (int64_t i = 0; i < keys.size(); i++) {
				Variant item = d[keys[i]];
				std::string key = keys[i].get_type() == Variant::STRING ? py::utf8(keys[i]) : "";
				bool health_key = false;
				double factor = factor_of(key, parent, hive_body, health_key);
				// a health of 1 is a placeholder (a saw, a counted boss), kept
				if (factor > 0 && item.get_type() == Variant::INT && (int64_t)item > (health_key ? 1 : 0)) {
					// more rounds up (r4's integer halves); a shorter time to the nearest
					double scaled = (double)(int64_t)item * factor;
					d[keys[i]] = (int64_t)(factor > 1 ? std::ceil(scaled) : std::round(scaled));
				} else if (factor > 0 && item.get_type() == Variant::FLOAT && (double)item > 0) {
					d[keys[i]] = (double)item * factor;
				} else if (item.get_type() == Variant::DICTIONARY || item.get_type() == Variant::ARRAY) {
					walk(item, key);
				}
			}
		} else if (v.get_type() == Variant::ARRAY) {
			Array a = v;
			for (int64_t i = 0; i < a.size(); i++) {
				Variant item = a[i];
				if (item.get_type() == Variant::DICTIONARY || item.get_type() == Variant::ARRAY) {
					walk(item, parent);
				}
			}
		}
	};
	walk(value, "");
}

class ScRun : public WorkerRun {
public:
	// `elite`: esc_run (Pack::elite), set before any room is made (its
	// rooms' zone, fullrun_sc_gen.cpp ScPack::room)
	explicit ScRun(int64_t seed, std::shared_ptr<Archive> archive = Archive::open("sc_reference.zip"), bool elite = false) {
		std::string error;
		std::unique_ptr<Pack> pack = sc::make_pack(archive, seed, &error);
		if (pack) {
			pack->elite = elite;
		}
		owned = std::make_unique<ScWorker>(archive, std::move(pack), seed);
		owned->error = error;
		worker = owned.get();
		// ScLevelRun: the whole level is prepared before entry
		if (error.empty()) {
			Array roles = worker->run->pack->room_names();
			for (int64_t i = 0; i < roles.size(); i++) {
				worker->run->room(py::utf8(roles[i]));
			}
			for (int64_t i = 0; i < roles.size(); i++) {
				RoomInstance *instance = worker->run->room(py::utf8(roles[i]));
				std::string kind = ScWorker::encounter_kind(instance);
				if (ScWorker::is_encounter(kind) && !ScWorker::ported(kind)) {
					pending_roles.insert(instance->role);
				}
			}
		}
	}
	// The run's AI kernel (init/activate/step; room generation activates the
	// worker directly) makes the boss's precomputation a few milliseconds per
	// step before the boss, instead of all of it when the boss room is entered:
	// ~1.3 s (more under load) with every room on the server stopped
	// (research/docs/NET_SMOOTHNESS.md).
	static constexpr int64_t BOSS_PROGRAMS_USEC_PER_STEP = 4000;
	Dictionary activate(const String &role) override {
		if (!owned->boss_programs && owned->error.empty()) {
			owned->boss_programs = sc::boss_programs(owned->archive);
			// its first piece (reading programs.json out of the archive, ~20 ms)
			// with the run's own loading rather than in a step
			sc::advance_boss_programs(*owned->boss_programs, 0);
		}
		return WorkerRun::activate(role);
	}
	Dictionary step(const Dictionary &command) override {
		if (owned->boss_programs) {
			sc::advance_boss_programs(*owned->boss_programs, BOSS_PROGRAMS_USEC_PER_STEP);
		}
		return WorkerRun::step(command);
	}
	std::unique_ptr<ScWorker> owned;
};

class EscRun : public ScRun {
public:
	explicit EscRun(int64_t seed) : ScRun(seed, Archive::open_variant("sc_reference.zip", "elite", elite_stats), true) {}
};

} // namespace

FULLRUN_REGISTER("sc_run", ScRun, true)
FULLRUN_REGISTER("esc_run", EscRun, true)

} // namespace fullrun
