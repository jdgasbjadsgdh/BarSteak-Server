#include "sc_arena_fight.h"
#include "sc_arena_terrain.h"

#include <algorithm>
#include <cmath>

using namespace godot;

namespace sc_arena {
namespace {

const Vector2 head_at(590.3f + 46.0f + 149.5f * 0.5f, 686.5f + 60.5f + 174.5f * 0.5f);
const Vector2 eye_offsets[] = {{-40, -22}, {40, -22}, {-23, 80}, {23, 80}};

// MEASURED from 1,516 summoning markers, 512 mp per logical px. The
// per-hand coordinate CDFs are independent in the reference simulation.
constexpr double marker_x[2][21] = {
	{482,589.4,647,687,728.3,777.6,809.5,852,882.5,912.3,939.2,961.9,987.5,1016,1049.5,1088.4,1117,1150.7,1190.7,1234.1,1347},
	{111,245.8,300.1,340.3,377.5,421.4,460.1,493.9,516.4,546,572.8,600.7,627.5,654.5,681.5,712.5,739.8,776.2,812.7,853.7,925.5},
};
constexpr double marker_y[2][21] = {
	{328,442.8,506.9,560.3,597.6,628.1,647.5,667.5,686.9,702.8,723.8,739.1,760.2,788.5,808,834.4,861.1,883.7,917,971.6,1139.5},
	{294,446.9,491,539.9,584,614.6,637.5,660.9,677.5,694.8,713,736.5,758,776.5,797.5,819.2,845.6,881.9,911.2,961.1,1143.5},
};
constexpr double summon_extra_chance[] = {.13,.31,.70,.72,.92};
constexpr double summon_extra[5][11] = {
	{1.10,1.13,1.26,1.30,1.44,1.60,1.76,1.80,1.80,1.80,1.90},
	{1.20,1.48,1.60,1.90,2.12,2.30,2.60,3.02,3.20,3.82,4.10},
	{1.10,1.30,1.60,1.90,2.20,2.60,3.00,3.40,3.70,4.10,4.60},
	{1.00,1.20,1.40,1.60,1.90,2.40,2.70,3.00,3.30,3.70,4.30},
	{1.11,1.38,1.78,2.01,2.20,2.46,2.91,3.24,3.46,4.04,4.46},
};
constexpr double summon_base[5][11] = {
	{4.90,5.30,5.30,5.40,5.40,5.50,5.70,6.20,6.56,9.86,15.2},
	{4.90,5.30,5.30,5.40,5.40,5.60,5.90,6.20,6.60,7.65,17.4},
	{4.70,5.30,5.30,5.40,5.40,5.50,5.70,6.18,6.72,7.16,10.5},
	{4.60,5.30,5.30,5.40,5.50,5.70,5.94,6.23,6.62,7.52,8.90},
	{5.34,5.34,5.34,5.36,5.38,5.52,5.65,5.69,5.73,6.05,6.37},
};
// MEASURED r4 eye charge periods and phases. Own stream preserves every
// other seeded draw of the fight.
constexpr double eye_templates[][5] = {{4.74,.665,.648,0,.633},{3.96,.439,.942,0,.687},
	{3.91,.049,.458,0,.762},{7.58,.334,.476,0,.024},{3.92,.161,.439,0,.602},
	{3.87,.749,.925,0,.814},{3.90,.597,.200,0,.308}};

Vector2 point(const Array &a) { return Vector2(double(a[0]), double(a[1])); }

String station_for(const String &shape) {
	if (shape.ends_with("_r")) return "r";
	if (shape.ends_with("_l")) return "l";
	if (shape.ends_with("_b")) return "b";
	return shape == "sides" ? String("sides") : String("t");
}

int corner_of(const String &station) {
	if (station == "r") return 1;
	if (station == "b") return 2;
	return station == "l" || station == "sides" ? 3 : 0;
}

double attack_lead(const String &stage) {
	if (stage == "arrow_r") return .66;
	if (stage == "arrow_l") return .65;
	if (stage == "cloud_b") return .27;
	if (stage == "nova") return 0;
	return .25;
}

} // namespace

Arena::Arena(bool elite, uint64_t seed, const Dictionary &bank, const Dictionary &clips, const Dictionary &boxes) :
		phase(elite), platforms(seed), elite(elite), bank(bank), clips(clips), head_boxes(boxes) {
	rng.instantiate();
	eye_rng.instantiate();
	rng->set_seed(seed);
	eye_rng->set_seed(seed ^ 0x5C3E);
	formations = std::make_unique<Formations>(bank, *rng.ptr());
	collision_head = current_head_boxes();
}

bool Arena::advance(ActorArt &art, double dt) {
	const Dictionary desc = clips.get(art.key, Dictionary());
	const double duration = desc.get("time", 0);
	art.ms += dt * 1000;
	if (duration <= 0 || bool(desc.get("loop", true)) || art.ms < duration) return false;
	art.ms = duration;
	return true;
}

void Arena::art_tick(double dt) {
	if (advance(head, dt)) head.play(complete() ? "" : "scboss/head");
	collision_head = current_head_boxes();
	if (advance(body, dt)) body.play(complete() ? "" : "scboss/body");
	for (auto &shot : shots) shot.art_ms += dt * 1000;
	for (auto &eye : eyes) if (advance(eye, dt)) eye.play("scboss/eye");
	for (auto &squid : squids) if (advance(squid.art, dt)) squid.art_finished();
	for (auto &vortex : vortices) advance(vortex.art, dt);
	for (auto &blast : blasts) advance(blast.art, dt);
	for (auto &hopper : hoppers) if (advance(hopper.art, dt) && hopper.art_finished()) add_blast(hopper.box().get_center());
	for (const auto &piece : platforms.pieces()) platform_art[piece.serial] += dt * 1000;
	for (const auto &particle : platforms.particles()) platform_art[particle.serial] += dt * 1000;
}

void Arena::frame(double dt, const std::vector<Target> &players, const Array &shields) {
	// BPB ticks in the process pass between the preceding physics frame
	// and this one. At a 20 Hz world tick the fight itself still slices at 60.
	players_now = players;
	const uint64_t before = next_serial;
	art_tick(dt);
	const int count = std::max(1, int(std::ceil(dt * 60 - 1e-6)));
	for (int i = 0; i < count; ++i) slice(dt / count, players, shields);
	for (auto &shot : shots) if (!shot.driven && shot.serial < before) shot.step(dt, terrain, shields);
	for (auto &blast : blasts) blast.age += dt;
	blasts.erase(std::remove_if(blasts.begin(), blasts.end(), [](const Blast &p) { return p.age >= 0.6; }), blasts.end());
	shots.erase(std::remove_if(shots.begin(), shots.end(), [](const Shot &p) { return p.removed; }), shots.end());
	squids.erase(std::remove_if(squids.begin(), squids.end(), [](const Squid &p) { return p.removed(); }), squids.end());
	hoppers.erase(std::remove_if(hoppers.begin(), hoppers.end(), [](const Hopper &p) { return p.removed(); }), hoppers.end());
}

void Arena::slice(double dt, const std::vector<Target> &players, const Array &shields) {
	phase.advance_time(dt);
	if (since_damage >= 0) {
		since_damage += dt * 1000;
		if (since_damage > 132) since_damage = -1;
	}
	run_pending();
	platforms.step(dt);
	terrain.set_platforms(platforms.pieces());
	for (auto &squid : squids) {
		if (squid.removed()) continue;
		for (const auto &init : squid.step(dt, players)) spawn_shot(ShotKind::squid, init.centre, init.velocity).driven = false;
	}
	const auto ray = [&](Vector2 from, Vector2 to, bool ledges) { return actor_ray(from, to, ledges, platforms.pieces()); };
	for (auto &hopper : hoppers) if (!hopper.removed() && hopper.step(dt, ray)) add_blast(hopper.box().get_center());
	run_vortices();

	// Godot's step_list reads the current Array size after landed handlers,
	// so newly appended bits get their first step in the same slice.
	for (size_t i = 0; i < shots.size(); ++i) {
		Shot &shot = shots[i];
		if (shot.driven && shot.step(dt, terrain, shields)) bomb_burst(shot.centre());
	}
	if (phase.check_clock().advanced) phase_changed();
	if (complete()) return;
	run_summons();
	run_eyes(players);
	run_stage();
	for (const Shot &shot : shots) {
		if (!shot.removed && shot.kind == ShotKind::scream &&
				std::find(screams.begin(), screams.end(), shot.serial) != screams.end()) {
			platforms.scream_contact(shot.box(), splitting);
		}
	}
	if (lava) run_lava();
}

void Arena::after(double seconds, std::function<void()> action) {
	pending.emplace_back(time() + std::max(seconds, 0.0), std::move(action));
}

void Arena::run_pending() {
	std::vector<std::function<void()>> due;
	std::vector<std::pair<double, std::function<void()>>> keep;
	for (auto &event : pending) {
		if (time() >= event.first) due.push_back(std::move(event.second));
		else keep.push_back(std::move(event));
	}
	pending = std::move(keep);
	for (const auto &action : due) action();
}

void Arena::hit_head(int64_t amount) {
	if (amount <= 0 || complete()) return;
	const auto changed = phase.hit(amount);
	if (!complete()) since_damage = 0;
	if (changed.advanced) phase_changed();
}

std::optional<int64_t> Arena::hit_actor(uint64_t serial, int64_t amount) {
	for (auto &squid : squids) {
		if (squid.serial != serial) continue;
		squid.hit(amount);
		return squid.hp;
	}
	for (auto &hopper : hoppers) {
		if (hopper.serial != serial) continue;
		hopper.hit(amount);
		return hopper.hp;
	}
	return {};
}

double Arena::flash() const { return since_damage < 0 ? 0 : (132 - since_damage) / 132; }

Array Arena::current_head_boxes() const {
	const Array frames = head_boxes.get(head.key, Array());
	const Dictionary clip = clips.get(head.key, Dictionary());
	const double duration = clip.get("time", 0);
	const double t = duration > 0 && bool(clip.get("loop", false)) ? std::fmod(head.ms, duration) : head.ms;
	Array found;
	for (int64_t i = 0; i < frames.size(); ++i) {
		const Array frame = frames[i];
		if (double(frame[0]) > t) break;
		found = frame;
	}
	return found;
}

Vector2 Arena::attack_origin(const Vector2 &size) const {
	const Array frame = current_head_boxes();
	const Vector2 at = frame.size() > 1 ? point(frame[1]) : head_at;
	return at - size * real_t(0.5);
}

std::vector<Rect2> Arena::touches() const {
	std::vector<Rect2> out;
	if (complete()) return out;
	const Array &frame = collision_head;
	if (frame.size() < 4) return out;
	const Array boxes = frame[3];
	for (int64_t i = 0; i < boxes.size(); ++i) {
		const Array r = boxes[i];
		out.emplace_back(double(r[0]), double(r[1]), double(r[2]), double(r[3]));
	}
	return out;
}

Rect2 Arena::head_box() const {
	const Array &frame = collision_head;
	if (frame.size() >= 3) {
		const Array r = frame[2];
		return Rect2(double(r[0]), double(r[1]), double(r[2]), double(r[3]));
	}
	return Rect2(636.3f, 747, 149.5f, 174.5f);
}

void Arena::phase_changed() {
	platforms.set_phase(phase.number());
	if (complete()) {
		pending.clear();
		lava = false;
		for (auto &shot : shots) if (shot.charging) shot.removed = true;
		vortices.erase(std::remove_if(vortices.begin(), vortices.end(), [](const Vortex &v) { return v.spout; }), vortices.end());
		head.play(clips.has("scboss/head/death") ? "scboss/head/death" : "");
		body.play(clips.has("scboss/body/death") ? "scboss/body/death" : "");
	} else if (phase.number() == 1) {
		body.play("scboss/body/swing");
		after(31.7 - 30.0, [this] {
			platforms.break_ledge();
			set_stage("halves_loose");
			after(2.1, [this] {
				platforms.send_halves(formations->halves());
				set_stage("halves", "halves");
			});
		});
	} else if (phase.number() == 5) {
		screams.clear();
		platforms.to_line(formations->line(platforms.pieces().size()));
		set_stage("line");
		after(6.0, [this] {
			lava = true;
			for (int i = 0; i < 6; ++i) vortices.push_back({next_serial++, Vector2(480 + i * 80, 980), time(), {}, true});
		});
		next_lava = time() + 7.7;
	}
}

void Arena::set_stage(const String &name, const String &shape) {
	++stage_serial;
	nova_offsets.clear();
	stage = name;
	stage_shape = shape;
	arrived = false;
}

void Arena::run_stage() {
	if (arrived || stage == "ledge" || stage == "halves_loose" || stage == "line" || !platforms.all_arrived()) return;
	arrived = true;
	if (stage == "halves" || stage == "sides") {
		const bool sides = stage == "sides";
		after(sides ? 2.0 : 2.01, [this, sides] { scream(sides); });
	} else if (stage == "stair") {
		open_vortices();
		after(double(layout.get("retract_after", 12.66)), [this] { retract(); });
	} else if (stage == "retract") {
		after(2.09, [this] { leave_stage(); });
	} else if (stage == "prering") {
		platforms.start_rings(rings);
		stage = "nova";
		start_attack(stage);
	} else if (stage != "route") {
		start_attack(stage);
		if (stage == "bar" && post_scream_bar) open_vortices();
	}
}

Shot &Arena::spawn_shot(ShotKind kind, Vector2 at, Vector2 v) {
	shots.emplace_back(next_serial++, kind, at, v, elite);
	return shots.back();
}

void Arena::start_attack(const String &kind) {
	const int serial = stage_serial;
	const double lead = attack_lead(kind), span = layout.get("attack_s", 0);
	const Array profiles = bank["profiles"];
	const Array entries = layout[elite ? "elite_shots" : "shots"];
	for (int64_t i = 0; i < entries.size(); ++i) {
		const Array entry = entries[i];
		const double delay = entry[0];
		const Dictionary profile = profiles[int64_t(entry[1])];
		const int group = entry.size() > 2 ? int(entry[2]) : -1;
		after(lead + delay, [this, profile, serial, span, delay, group] {
			reference_shot(profile, serial, std::max(0.0, span - delay), group);
		});
	}
	after(lead + span, [this, serial] { if (serial == stage_serial && phase.number() < 5) leave_stage(); });
}

void Arena::reference_shot(const Dictionary &profile, int serial, double window, int group) {
	if (serial != stage_serial || phase.number() >= 5) return;
	const String vid = profile["vid"];
	const Dictionary props = profile["props"];
	const Dictionary move = props.get("move", Dictionary());
	const bool split = vid == "scboss.gshot" && !move.has("to");
	ShotKind kind = ShotKind::lob;
	String anim = "scboss/head/lob";
	if (vid == "scboss.rshot") { kind = ShotKind::launch; anim = "scboss/head/launch"; }
	if (vid == "scboss.plinkos") { kind = ShotKind::plinko; anim = "scboss/head/drop"; }
	if (vid == "scboss.gshot") { kind = split ? ShotKind::nova : ShotKind::aimed; anim = "scboss/head/shoot"; }
	Vector2 offset;
	if (!split) {
		head.play(anim);
		const Vector2 size = Vector2(double(props["wmp"]), double(props["hmp"])) / real_t(512);
		offset = attack_origin(size) - Vector2(double(props["xmp"]), double(props["ymp"])) / real_t(512);
		if (group >= 0) nova_offsets[group] = offset;
	} else if (group >= 0) {
		const auto previous = nova_offsets.find(group);
		if (previous != nova_offsets.end()) offset = previous->second;
	}
	spawn_shot(kind, {}, {}).reference(profile, offset, window, bank["rshot"], *rng.ptr());
}

void Arena::scream(bool resplit) {
	if (stage == "line") return;
	head.play("scboss/head/scream");
	splitting = resplit;
	const Vector2 origin(590.3f, 686.5f);
	screams.push_back(spawn_shot(ShotKind::scream, (origin + Vector2(42.6f, -94.8f)) + Vector2(32, 240), {-190.45f, 0}).serial);
	screams.push_back(spawn_shot(ShotKind::scream, (origin + Vector2(130.5f, -94.8f)) + Vector2(32, 240), {190.45f, 0}).serial);
	after(4.05, [this, resplit] { after_scream(resplit); });
}

void Arena::after_scream(bool resplit) {
	if (resplit) {
		platforms.finish_resplit();
		fine = true;
	}
	if (stage == "line") {
		platforms.to_line(formations->line(platforms.pieces().size()));
		return;
	}
	post_scream_bar = resplit;
	if (fine) {
		layout = bank["fine_bar"];
		platforms.gather_bar(formations->points(platforms.pieces(), layout["pieces"], false), true);
	} else {
		platforms.gather_bar(formations->opening_bar(platforms.pieces().size()));
		layout = formations->layout(0, "bar");
	}
	last_family = "bar";
	set_stage("bar", "bar");
	if (resplit) {
		circuit_step = -1;
		++circuit_round;
	}
}

void Arena::leave_stage() {
	if (stage == "line") return;
	static constexpr const char *circuit[] = {"r", "b", "l", "t", "r", "sides"};
	if (++circuit_step >= (fine ? 4 : 6)) {
		circuit_step = 0;
		++circuit_round;
	}
	const String next = circuit[circuit_step];
	platforms.route(corner_of(station_for(stage_shape)));
	set_stage("route");
	after(route_seconds(next), [this, next] { retarget(next); });
}

double Arena::route_seconds(const String &next) const {
	if (next == "r") return circuit_round > 0 ? 5.7 : (circuit_step == 0 ? 8.0 : 6.3);
	if (next == "b") return last_family == "retract" ? 6.85 : 10.2;
	if (next == "l") return last_family == "cloud" ? 7.9 : 6.2;
	if (next == "t") {
		if (last_family == "nova") return 6.05;
		return last_family == "retract" ? 6.0 : 8.9;
	}
	return last_family == "nova" ? 7.3 : 8.15;
}

void Arena::retarget(const String &next) {
	if (stage != "route" || phase.number() >= 5) return;
	if (next == "sides") {
		platforms.to_sides();
		last_family = "sides";
		set_stage("sides", "sides");
		return;
	}
	const int corner = corner_of(next);
	const int slot = next == "r" ? (fine || circuit_step != 0 ? 5 : 1) : (corner == 0 ? 4 : corner);
	const String shape = formations->shape(slot, next, elite);
	layout = formations->layout(slot, shape);
	last_family = shape.get_slice("_", 0);
	if (shape == "nova") {
		rings = platforms.rings_entry(formations->circles(layout));
		set_stage("prering", String("nova_") + next);
	} else {
		platforms.form(formations->points(platforms.pieces(), layout["pieces"], shape == "cloud_b"), true);
		set_stage(last_family == "stair" ? String("stair") : shape, shape);
	}
}

void Arena::retract() {
	if (stage == "line") return;
	platforms.form(formations->points(platforms.pieces(), layout["retract"], false), true);
	last_family = "retract";
	set_stage("retract", String("retract_") + station_for(stage_shape));
}

void Arena::open_vortices() {
	const auto &pieces = platforms.pieces();
	if (pieces.empty()) return;
	std::vector<size_t> order(pieces.size());
	for (size_t i = 0; i < order.size(); ++i) order[i] = i;
	for (size_t n = order.size(); n > 1; --n) std::swap(order[n - 1], order[size_t(rng->randi_range(0, int32_t(n - 1)))]);
	const int count = std::min(int(pieces.size()), rng->randi_range(11, 17));
	// MEASURED weights over 225 vortices.
	constexpr int weights[] = {4, 80, 76, 39, 15, 10, 1};
	for (int i = 0; i < count; ++i) {
		const auto &piece = pieces[order[i]];
		const Vector2 at(double(piece.position.x) + double(piece.size.x) * .5 - 24, double(piece.position.y) - 64);
		double roll = double(rng->randf()) * 225;
		int amount = 0;
		for (int weight : weights) {
			roll -= weight;
			if (roll <= 0) break;
			++amount;
		}
		Vortex v{next_serial++, at, time(), {}, false};
		for (int j = 0; j < amount; ++j) v.hoppers.push_back(time() + rng->randf_range(1.35f, 3.60f));
		std::sort(v.hoppers.begin(), v.hoppers.end());
		vortices.push_back(std::move(v));
	}
}

void Arena::run_vortices() {
	for (auto &vortex : vortices) {
		while (!vortex.hoppers.empty() && time() >= vortex.hoppers.front()) {
			vortex.hoppers.pop_front();
			hoppers.emplace_back(next_serial++, vortex.position + Vector2(16, 16), rng->randi(), elite);
		}
	}
	vortices.erase(std::remove_if(vortices.begin(), vortices.end(), [this](const Vortex &v) {
		return !v.spout && time() - v.opened >= 5;
	}), vortices.end());
}

void Arena::run_summons() {
	if (time() < next_summon) return;
	const int i = std::max(phase.number(), 1) - 1;
	const bool extra = rng->randf() < summon_extra_chance[i];
	next_summon = time() + quantile(extra ? summon_extra[i] : summon_base[i], *rng.ptr()) / (elite ? 1.2 : 1.0);
	const int alive = int(std::count_if(squids.begin(), squids.end(), [](const Squid &s) {
		return !s.removed() && s.state != Squid::State::dying;
	}));
	if (alive + 2 > phase.squid_cap() || (phase.number() == 5 && alive >= phase.final_squid_limit())) return;
	body.play("scboss/body/summon");
	after(.9, [this] { summon(); });
}

void Arena::summon() {
	for (int i = 0; i < 2; ++i) {
		const Vector2 at = i == 0 ? Vector2(435, 977) : Vector2(933.5f, 970.5f);
		const real_t x = real_t(quantile(marker_x[i], *rng.ptr()));
		const real_t y = real_t(quantile(marker_y[i], *rng.ptr()));
		squids.emplace_back(next_serial++, at, Vector2(x, y), rng->randi(), elite);
	}
}

Vector2 Arena::eye_at(size_t i) const { return head_at + eye_offsets[i]; }

void Arena::run_eyes(const std::vector<Target> &) {
	if (eye_period == 0) {
		const auto &set = eye_templates[eye_rng->randi_range(0, 6)];
		eye_period = set[0] / (elite ? 1.2 : 1.0);
		for (size_t i = 0; i < next_eye.size(); ++i) next_eye[i] = 1.01 + set[i + 1] * eye_period;
	}
	for (size_t i = 0; i < next_eye.size(); ++i) {
		while (time() >= next_eye[i]) {
			next_eye[i] += eye_period;
			charge_eye(i);
		}
	}
}

void Arena::charge_eye(size_t index) {
	eyes[index].play("scboss/eye/charge");
	Shot &shot = spawn_shot(ShotKind::squid, eye_at(index), {});
	shot.charge();
	const uint64_t serial = shot.serial;
	after(1.056, [this, index, serial] {
		if (complete()) return;
		for (auto &s : shots) {
			if (s.serial != serial || s.removed) continue;
			const Vector2 at = eye_at(index);
			Vector2 aim = (nearest(players_now, at).value_or(Vector2(590.3f, 686.5f) + Vector2(120, -300)) - at).normalized();
			if (aim == Vector2()) aim = Vector2(0, 1);
			s.release(at, aim * real_t(78000.0 / 512));
			return;
		}
	});
}

void Arena::run_lava() {
	if (time() < next_lava) return;
	const Dictionary bombs = bank["bombs"];
	next_lava = time() + double(bombs["interval_s"]);
	const Array profiles = bank["profiles"], entries = bombs[elite ? "elite" : "normal"];
	for (int64_t i = 0; i < entries.size(); ++i) {
		const Dictionary profile = profiles[int64_t(entries[i])];
		after(double(bombs["delay_s"]), [this, profile] {
			if (phase.number() == 5 && lava) spawn_shot(ShotKind::bomb, {}, {}).reference(profile, {}, INFINITY, {}, *rng.ptr());
		});
	}
}

void Arena::bomb_burst(Vector2 at) {
	const Rect2 edges = platforms.cloud();
	for (int i = 0; i < 8; ++i) {
		double vx = rng->randf_range(-74000, 74000) / 512.0;
		if (at.x - edges.position.x < 90 && vx < 0) vx = -vx;
		if (edges.get_end().x - at.x < 90 && vx > 0) vx = -vx;
		const double vy = rng->randf_range(-55000, -35000) / 512.0;
		spawn_shot(ShotKind::bits, at + Vector2(0, -7), Vector2(vx, vy)).gravity = 54 * (1000.0 / 131.072);
	}
}

void Arena::add_blast(Vector2 at) {
	blasts.push_back({next_serial++, at - Vector2(32, 32)});
}

} // namespace sc_arena
