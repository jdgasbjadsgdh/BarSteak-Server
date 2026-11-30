#include "ma_egy_ship.h"

#include <godot_cpp/core/math.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace godot;

namespace maegy {

namespace {

#include "ma_egy_arena_data.inc"

inline bool finite(const Vector2 &v) {
	return std::isfinite(v.x) && std::isfinite(v.y);
}

// GDScript's float helpers (core/math/math_funcs.h, on doubles)
inline double lerpd(double from, double to, double weight) {
	return from + (to - from) * weight;
}
inline double snappedd(double value, double step) {
	return step != 0 ? std::floor(value / step + 0.5) * step : value;
}
inline double wrapd(double value, double min, double max) {
	double range = max - min;
	if (Math::is_zero_approx(range)) {
		return min;
	}
	double result = value - (range * std::floor((value - min) / range));
	if (Math::is_equal_approx(result, max)) {
		return min;
	}
	return result;
}
inline double clampd(double v, double lo, double hi) {
	return v < lo ? lo : (v > hi ? hi : v);
}
// GDScript's deg_to_rad / rad_to_deg (doubles; Godot's and godot-cpp's are
// the same formula)
inline double deg_to_rad(double d) {
	return Math::deg_to_rad(d);
}
inline double rad_to_deg(double r) {
	return Math::rad_to_deg(r);
}

double D(const Dictionary &d, const char *k) {
	return (double)d[String(k)];
}
int64_t I(const Dictionary &d, const char *k) {
	return (int64_t)d[String(k)];
}
Vector2 V(const Dictionary &d, const char *k) {
	return (Vector2)d[String(k)];
}
// ma_egy_v4i's value: a Vector4i, or the standalone's Array of four ints
Vector4i V4I(const Variant &v) {
	Array a = v;
	return Vector4i((int32_t)(int64_t)a[0], (int32_t)(int64_t)a[1], (int32_t)(int64_t)a[2], (int32_t)(int64_t)a[3]);
}
std::vector<double> DS(const Array &a) {
	std::vector<double> out;
	for (int64_t i = 0; i < a.size(); i++) {
		out.push_back((double)a[i]);
	}
	return out;
}
std::vector<int64_t> IS(const Array &a) {
	std::vector<int64_t> out;
	for (int64_t i = 0; i < a.size(); i++) {
		out.push_back((int64_t)a[i]);
	}
	return out;
}
std::vector<Vector2> VS(const Array &a) {
	std::vector<Vector2> out;
	for (int64_t i = 0; i < a.size(); i++) {
		out.push_back((Vector2)a[i]);
	}
	return out;
}

// (plain strings: a godot::String may not be made before the library is
// initialized)
const char *const S_CLOSED = "closed";
const char *const S_OPEN = "open";
const char *const S_CLOSING = "closing";
const char *const S_DESTROYED = "destroyed";

} // namespace

const Arena &Arena::get() {
	static const Arena arena = [] {
		Arena a;
		Dictionary d = ma_egy_arena();
		Dictionary g = ma_egy_generated();
		Dictionary x = ma_egy_extra();
		a.all = d.duplicate();
		Array gk = g.keys();
		for (int64_t i = 0; i < gk.size(); i++) {
			a.all[gk[i]] = g[gk[i]];
		}
		a.ship_size = V(d, "SHIP_SIZE");
		a.ship_start = V(d, "SHIP_START");
		a.entry_leg_ms = IS(d["ENTRY_LEG_MS"]);
		a.entry_leg_dx = D(d, "ENTRY_LEG_DX");
		a.home_right_x = D(d, "HOME_RIGHT_X");
		a.home_left_x = D(d, "HOME_LEFT_X");
		a.bob_leg = D(d, "BOB_LEG");
		a.bob_max = D(d, "BOB_MAX");
		a.bob_step = D(d, "BOB_STEP");
		a.settle_ms_per_px = DS(d["SETTLE_MS_PER_PX"]);
		a.swoop_height_changes = DS(d["SWOOP_HEIGHT_CHANGES"]);
		a.swoop_tick = D(d, "SWOOP_TICK");
		a.swoop_pose_2_at = D(d, "SWOOP_POSE_2_AT");
		a.swoop_pose_3_at = D(d, "SWOOP_POSE_3_AT");
		a.swoop_left = VS(g["SWOOP_LEFT"]);
		a.swoop_right = VS(g["SWOOP_RIGHT"]);
		a.slide_a_ms = IS(d["SLIDE_A_MS"]);
		a.slide_b_ms = IS(d["SLIDE_B_MS"]);
		a.slide_far_x = D(d, "SLIDE_FAR_X");
		a.slide_mid_x = D(d, "SLIDE_MID_X");
		a.crash_sink_speed = D(d, "CRASH_SINK_SPEED");
		a.crash_rest_y = D(d, "CRASH_REST_Y");
		a.crash_anim_period = D(d, "CRASH_ANIM_PERIOD");
		a.crash_bossx_rect = (Rect2)d["CRASH_BOSSX_RECT"];
		a.ledge_size = V(d, "LEDGE_SIZE");
		Array ledges = d["LEDGES"];
		for (int64_t i = 0; i < ledges.size(); i++) {
			Array row = ledges[i];
			// Vector2(row[0], row[1]): the script's floats as the vector's
			a.ledges.push_back({ Vector2((real_t)(double)row[0], (real_t)(double)row[1]), (int64_t)row[2] });
		}
		a.ledge_anim = D(d, "LEDGE_ANIM");
		a.portals = VS(d["PORTALS"]);
		a.weakspots = VS(d["WEAKSPOTS"]);
		a.panels = VS(d["PANELS"]);
		a.portal_size = V(d, "PORTAL_SIZE");
		a.weakspot_size = V(d, "WEAKSPOT_SIZE");
		a.panel_size = V(d, "PANEL_SIZE");
		a.turret_size = V(d, "TURRET_SIZE");
		a.portal_floor = D(d, "PORTAL_FLOOR");
		a.weakspot_arm = D(d, "WEAKSPOT_ARM");
		a.weakspot_open_time = D(d, "WEAKSPOT_OPEN_TIME");
		a.weakspot_disarm = D(d, "WEAKSPOT_DISARM");
		a.weakspot_open_delay = D(d, "WEAKSPOT_OPEN_DELAY");
		a.weakspot_hp = I(d, "WEAKSPOT_HP");
		a.normal_weakspot_hp = I(d, "NORMAL_WEAKSPOT_HP");
		a.panel_arm = D(d, "PANEL_ARM");
		a.panel_use_latency = D(d, "PANEL_USE_LATENCY");
		a.turret_left_count = (Vector2i)d["TURRET_LEFT_COUNT"];
		a.turret_row_count = (Vector2i)d["TURRET_ROW_COUNT"];
		a.normal_turret_left_count = (Vector2i)d["NORMAL_TURRET_LEFT_COUNT"];
		a.normal_turret_row_count = (Vector2i)d["NORMAL_TURRET_ROW_COUNT"];
		a.turret_set_max = V4I(d["TURRET_SET_MAX"]);
		a.side_step_min = D(d, "SIDE_STEP_MIN");
		a.turret_right_x = D(d, "TURRET_RIGHT_X");
		a.turret_turn_rate = D(d, "TURRET_TURN_RATE");
		a.turret_wake_range = D(d, "TURRET_WAKE_RANGE");
		a.one_way_margin = D(x, "ONE_WAY_MARGIN");
		a.flash_ms = D(x, "FLASH_MS");
		a.all[String("ONE_WAY_MARGIN")] = x["ONE_WAY_MARGIN"];
		a.all[String("FLASH_MS")] = x["FLASH_MS"];
		a.all[String("THINK")] = x["THINK"];
		return a;
	}();
	return arena;
}

// --- EgyArena's functions ---------------------------------------------------

double side_step(int64_t n) {
	double step = 120.0 / (double)std::max<int64_t>(n, 1);
	return step >= Arena::get().side_step_min || n <= 1 ? step : 120.0 / (double)(n - 1);
}

Vector4i turret_counts_min(bool normal) {
	const Arena &A = Arena::get();
	if (normal) {
		return Vector4i(A.normal_turret_left_count.x, A.normal_turret_row_count.x, A.normal_turret_row_count.x, 0);
	}
	return Vector4i(A.turret_left_count.x, A.turret_row_count.x, A.turret_row_count.x, 0);
}

bool turret_counts_valid(const Vector4i &counts, bool normal) {
	const Vector4i least = turret_counts_min(normal);
	const Vector4i most = Arena::get().turret_set_max;
	return counts.x >= least.x && counts.x <= most.x && counts.y >= least.y && counts.y <= most.y && counts.z >= least.z &&
			counts.z <= most.z && counts.w >= 0 && counts.w <= most.w;
}

std::vector<TurretSpec> turret_layout(RandomNumberGenerator &rng, const Vector4i &counts, int64_t seeking, int64_t shotgun, bool normal) {
	const Arena &A = Arena::get();
	std::vector<TurretSpec> out;
	const Vector2i left_count = normal ? A.normal_turret_left_count : A.turret_left_count;
	const Vector2i row_count = normal ? A.normal_turret_row_count : A.turret_row_count;
	const double missiles = normal ? 0.0 : 0.5;
	const int64_t n_left = counts.x > 0 ? (int64_t)counts.x : (int64_t)rng.randi_range(left_count.x, left_count.y);
	for (int64_t i = 0; i < n_left; i++) {
		int64_t w = (double)rng.randf() < 0.5 ? CSBULLET : SCATTER;
		out.push_back({ Vector2(-32.0f, (real_t)(152.0 + (double)i * side_step(n_left))), 0, w });
	}
	const int64_t n_top = counts.y > 0 ? (int64_t)counts.y : (int64_t)rng.randi_range(row_count.x, row_count.y);
	for (int64_t i = 0; i < n_top; i++) {
		int64_t w = (double)rng.randf() < 1.0 - missiles ? CSBULLET : MISSILE;
		out.push_back({ Vector2((real_t)(160.0 + (double)i * 924.0 / (double)n_top), -40.0f), 1, w });
	}
	const int64_t n_bottom = counts.z > 0 ? (int64_t)counts.z : (int64_t)rng.randi_range(row_count.x, row_count.y);
	for (int64_t i = 0; i < n_bottom; i++) {
		int64_t w = (double)rng.randf() < 1.0 - missiles ? CSBULLET : MISSILE;
		out.push_back({ Vector2((real_t)(925.0 * (double)(i + 1) / (double)n_bottom), 256.0f), 2, w });
	}
	const int64_t n_right = std::max<int64_t>(counts.w, 0);
	const double left_bottom = 152.0 + (double)(n_left - 1) * side_step(n_left);
	for (int64_t i = 0; i < n_right; i++) {
		int64_t w = (double)rng.randf() < 0.5 ? CSBULLET : SCATTER;
		double y = left_bottom - (double)(n_right - 1 - i) * side_step(n_right);
		out.push_back({ Vector2((real_t)A.turret_right_x, (real_t)y), 3, w });
	}
	if (seeking >= 0) {
		choose_weapons(rng, out, { 1, 2 }, seeking, MISSILE);
	}
	if (shotgun >= 0) {
		choose_weapons(rng, out, { 0, 3 }, shotgun, SCATTER);
	}
	return out;
}

void choose_weapons(RandomNumberGenerator &rng, std::vector<TurretSpec> &layout, const std::vector<int64_t> &sides, int64_t n, int64_t weapon) {
	std::vector<int64_t> picks;
	for (int64_t i = 0; i < (int64_t)layout.size(); i++) {
		if (std::find(sides.begin(), sides.end(), layout[i].side) != sides.end()) {
			picks.push_back(i);
		}
	}
	for (int64_t i = (int64_t)picks.size() - 1; i > 0; i--) {
		int64_t j = rng.randi_range(0, (int32_t)i);
		std::swap(picks[i], picks[j]);
	}
	for (int64_t k = 0; k < (int64_t)picks.size(); k++) {
		layout[picks[k]].weapon = k < n ? weapon : (int64_t)CSBULLET;
	}
}

String pick_weighted(RandomNumberGenerator &rng, const Dictionary &table) {
	Array keys = table.keys();
	double total = 0.0;
	for (int64_t i = 0; i < keys.size(); i++) {
		total += (double)table[keys[i]];
	}
	double r = (double)rng.randf() * total;
	for (int64_t i = 0; i < keys.size(); i++) {
		r -= (double)table[keys[i]];
		if (r <= 0.0) {
			return keys[i];
		}
	}
	return keys[0];
}

const std::vector<Vector2> &swoop_table(bool leftward) {
	return leftward ? Arena::get().swoop_left : Arena::get().swoop_right;
}

Array layout_array(const std::vector<TurretSpec> &layout) {
	Array out;
	for (const TurretSpec &t : layout) {
		Array row;
		row.push_back(t.offset);
		row.push_back(t.side);
		row.push_back(t.weapon);
		out.push_back(row);
	}
	return out;
}

std::vector<TurretSpec> layout_from(const Array &rows) {
	std::vector<TurretSpec> out;
	for (int64_t i = 0; i < rows.size(); i++) {
		Array row = rows[i];
		out.push_back({ (Vector2)row[0], (int64_t)row[1], (int64_t)row[2] });
	}
	return out;
}

Dictionary Sprite::row() const {
	Dictionary d;
	d["clip"] = animation_name;
	d["state"] = state;
	d["param"] = param;
	d["restart"] = restart;
	d["loop"] = loop;
	d["plays"] = plays;
	d["rotation"] = (double)(real_t)rotation; // the node's (float) rotation
	d["facing"] = facing;
	d["z"] = z;
	d["visible"] = visible;
	return d;
}

// --- parts ------------------------------------------------------------------

Vector2 Turret::centre(const Vector2 &ship_at) const {
	return ship_at + position + Arena::get().turret_size * (real_t)0.5;
}

Vector2 Turret::muzzle(const Vector2 &ship_at, double radius, double angle_offset) const {
	double a = deg_to_rad(Math::round(facing) + angle_offset);
	// centre() + Vector2(cos(a), sin(a)) * radius: the vector's float parts
	// times the script's float
	return centre(ship_at) + Vector2((real_t)std::cos(a), (real_t)std::sin(a)) * (real_t)radius;
}

void Ship::build(ShipFight *p_fight, bool normal) {
	const Arena &A = Arena::get();
	fight = p_fight;
	position = A.ship_start;
	rng.instantiate();
	z = -55;
	hull = Sprite();
	hull.animation_name = "hulk.dropship";
	hull.facing = -1.0; // MEASURED: the Dropship object has facing 180
	hull.z = -55;
	hull.play(0);
	bays.clear();
	for (size_t i = 0; i < A.portals.size(); i++) {
		Sprite bay;
		bay.animation_name = "hulk.bossportal";
		bay.z = -51;
		bay.play(0);
		bays.push_back(bay);
	}
	ledges.clear();
	for (const Arena::LedgeRow &row : A.ledges) {
		Ledge l;
		l.position = row.at;
		l.row = row.row;
		l.margin = (float)A.one_way_margin;
		l.art.animation_name = "hulk.bossledgeshorttelegraph";
		l.art.z = -50;
		l.art.loop = false;
		l.art.play(0);
		ledges.push_back(l);
	}
	weakspots.clear();
	panels.clear();
	for (size_t i = 0; i < A.weakspots.size(); i++) {
		Weakspot w;
		w.index = (int64_t)i;
		w.hitpoints = normal ? A.normal_weakspot_hp : A.weakspot_hp;
		w.position = A.weakspots[i];
		w.art.animation_name = "hulk.weakspotclosed";
		w.art.z = -35;
		w.art.loop = false;
		w.art.play(0);
		weakspots.push_back(w);
		Panel p;
		p.index = (int64_t)i;
		p.position = A.panels[i];
		p.art.animation_name = "hulk.accesspaneloff";
		p.art.z = -35;
		p.art.play(0);
		panels.push_back(p);
	}
	turrets.clear();
}

void Ship::seed_with(int64_t value) {
	rng->set_seed((uint64_t)value);
}

uint64_t Ship::rng_state() const {
	return rng->get_state();
}

void Ship::build_turrets(const std::vector<TurretSpec> &layout) {
	turrets.clear();
	for (const TurretSpec &spec : layout) {
		Turret t;
		t.id = next_turret_id++;
		t.side = spec.side;
		t.weapon = spec.weapon;
		t.position = spec.offset;
		t.facing = t.side == 0 ? 180.0 : 0.0;
		t.art.animation_name = "hulk.bossgunturret";
		t.art.z = -12;
		t.art.play(0);
		t.art.rotation = deg_to_rad(Math::round(t.facing));
		turrets.push_back(t);
	}
}

Vector2 Ship::size() const {
	return Arena::get().ship_size;
}

Rect2 Ship::rect() const {
	return Rect2(position, Arena::get().ship_size);
}

Vector2 Ship::bay_spawn_feet(int64_t i) const {
	const Arena &A = Arena::get();
	const Vector2 b = A.portals[i];
	// position + Vector2(b.x + PORTAL_SIZE.x * 0.5, b.y + PORTAL_FLOOR)
	return position + Vector2((real_t)((double)b.x + (double)A.portal_size.x * 0.5), (real_t)((double)b.y + A.portal_floor));
}

bool Ship::is_idle() const {
	return legs.empty() && swoop.empty() && wait_left <= 0.0 && !sinking;
}

int64_t Ship::ledge_at_feet(const Vector2 &feet) const {
	const double w = Arena::get().ledge_size.x;
	for (size_t i = 0; i < ledges.size(); i++) {
		if (!ledges[i].solid) {
			continue;
		}
		const Vector2 top = position + ledges[i].position;
		if (std::abs((double)feet.y - (double)top.y) <= 1.5 && feet.x >= top.x && (double)feet.x <= (double)top.x + w) {
			return (int64_t)i;
		}
	}
	return -1;
}

int64_t Ship::ledge_under(const Vector2 &feet) const {
	int64_t l = ledge_at_feet(feet);
	if (l < 0 && last_step != Vector2()) {
		l = ledge_at_feet(feet + last_step);
	}
	return l;
}

Rect2 Ship::ledge_rect(int64_t i) const {
	return Rect2(position + ledges[i].position, Arena::get().ledge_size);
}

Rect2 Ship::weakspot_rect(int64_t i) const {
	return Rect2(position + weakspots[i].position, Arena::get().weakspot_size);
}

Rect2 Ship::panel_rect(int64_t i) const {
	return Rect2(position + panels[i].position, Arena::get().panel_size);
}

void Ship::sfx(const String &sound, PartKind kind, int64_t index) {
	if (fight != nullptr) {
		fight->sfx(sound, PartRef{ kind, index });
	}
}

// --- programs ---------------------------------------------------------------

void Ship::set_legs(const std::vector<std::pair<Vector2, double>> &next) {
	legs = next;
	leg_from = position;
	leg_t = 0.0;
}

void Ship::start_entry() {
	const Arena &A = Arena::get();
	program_name = "entry";
	std::vector<std::pair<Vector2, double>> next;
	double x = A.ship_start.x;
	for (int64_t ms : A.entry_leg_ms) {
		x += A.entry_leg_dx;
		next.push_back({ Vector2((real_t)x, position.y), (double)ms / 1000.0 });
	}
	set_legs(next);
	for (Turret &t : turrets) {
		t.visible = true;
	}
}

void Ship::start_bob() {
	const Arena &A = Arena::get();
	program_name = "bob";
	const int64_t steps = (int64_t)(2.0 * A.bob_max / A.bob_step) + 1;
	const double dy = -A.bob_max + A.bob_step * (double)rng->randi_range(0, (int32_t)(steps - 1));
	set_legs({ { position + Vector2(0.0f, (real_t)dy), A.bob_leg }, { position, A.bob_leg } });
}

int64_t Ship::start_swoop() {
	const Arena &A = Arena::get();
	const bool leftward = (double)position.x > (A.home_left_x + A.home_right_x) * 0.5;
	program_name = "swoop";
	swoop = swoop_table(leftward);
	swoop_from = position;
	swoop_t = 0.0;
	const double end_dy = swoop.back().y;
	const double change = A.swoop_height_changes[(int64_t)rng->randi() % (int64_t)A.swoop_height_changes.size()];
	swoop_lift = change - end_dy;
	pose = 3;
	return (int64_t)swoop.size();
}

void Ship::start_settle() {
	const Arena &A = Arena::get();
	program_name = "settle";
	const double from_x = position.x;
	const double dist = std::abs(A.home_right_x - from_x);
	std::vector<std::pair<Vector2, double>> next;
	for (int64_t i = 0; i < 10; i++) {
		double x = lerpd(from_x, A.home_right_x, (double)(i + 1) / 10.0);
		next.push_back({ Vector2((real_t)x, position.y), A.settle_ms_per_px[i] * dist / 1000.0 });
	}
	set_legs(next);
}

void Ship::start_slide_half(bool outward, bool second_half) {
	const Arena &A = Arena::get();
	program_name = "slide";
	double from_x, to_x;
	const std::vector<int64_t> &ms_list = !second_half ? A.slide_a_ms : A.slide_b_ms;
	if (outward) {
		from_x = !second_half ? A.home_right_x : A.slide_mid_x;
		to_x = !second_half ? A.slide_mid_x : A.slide_far_x;
	} else {
		from_x = !second_half ? A.slide_far_x : A.slide_mid_x;
		to_x = !second_half ? A.slide_mid_x : A.home_right_x;
	}
	std::vector<std::pair<Vector2, double>> next;
	for (int64_t i = 0; i < 10; i++) {
		double x = lerpd(from_x, to_x, (double)(i + 1) / 10.0);
		next.push_back({ Vector2((real_t)snappedd(x, 0.5), position.y), (double)ms_list[i] / 1000.0 });
	}
	set_legs(next);
}

void Ship::wait(double seconds) {
	program_name = "dwell";
	wait_left = seconds;
}

void Ship::start_crash() {
	legs.clear();
	swoop.clear();
	wait_left = 0.0;
	program_name = "crash";
	sinking = true;
	crash_anim = 0.0;
	z = -61;
	hull.z = -61;
}

Vector2 Ship::random_explosion_point() {
	const Rect2 r = Arena::get().crash_bossx_rect;
	const double fx = (double)rng->randf() * (double)r.size.x;
	const double fy = (double)rng->randf() * (double)r.size.y;
	return position + r.position + Vector2((real_t)fx, (real_t)fy);
}

// --- stepping ---------------------------------------------------------------

void Ship::step(double delta) {
	const Arena &A = Arena::get();
	const Vector2 before = position;
	if (sinking) {
		position.y = (real_t)std::min((double)position.y + A.crash_sink_speed * delta, A.crash_rest_y);
		crash_anim -= delta;
		if (crash_anim <= 0.0) {
			crash_anim += A.crash_anim_period;
			// _play_param(55): the hull's `interact` state, once
			hull.loop = false;
			hull.play_param(55);
		}
		if ((double)position.y >= A.crash_rest_y) {
			sinking = false;
			if (fight != nullptr) {
				fight->crashed();
			}
		}
	} else if (!swoop.empty()) {
		swoop_t += delta;
		const double i_f = swoop_t / A.swoop_tick;
		const int64_t i = (int64_t)i_f;
		if (i >= (int64_t)swoop.size() - 1) {
			const Vector2 last = swoop.back();
			position = swoop_from + last + Vector2(0.0f, (real_t)swoop_lift);
			swoop.clear();
			pose = 3;
		} else {
			const Vector2 a = swoop[i];
			const Vector2 b = swoop[i + 1];
			const double f = i_f - (double)i;
			const double span = (double)(swoop.size() - 1) * A.swoop_tick;
			position = swoop_from + a.lerp(b, (real_t)f) + Vector2(0.0f, (real_t)(swoop_lift * swoop_t / span));
			const double since_step = swoop_t + A.swoop_tick;
			pose = since_step >= A.swoop_pose_2_at && since_step < A.swoop_pose_3_at ? 2 : 3;
		}
	} else if (!legs.empty()) {
		double remaining = delta;
		while (remaining > 0.0 && !legs.empty()) {
			const Vector2 to = legs.front().first;
			const double seconds = std::max(legs.front().second, 0.0001);
			const double need = seconds - leg_t;
			if (remaining < need) {
				leg_t += remaining;
				position = leg_from.lerp(to, (real_t)(leg_t / seconds));
				remaining = 0.0;
			} else {
				remaining -= need;
				position = to;
				leg_from = to;
				leg_t = 0.0;
				legs.erase(legs.begin());
			}
		}
	} else if (wait_left > 0.0) {
		wait_left -= delta;
	}
	velocity = delta > 0.0 ? (position - before) / (real_t)delta : Vector2();
	last_step = position - before;
	// the ledges' one-way margin grows by the climb (Ledge.set_rise); their
	// bodies and the armed generators' follow the ship at once (the host's)
	const double rise = (double)before.y - (double)position.y;
	for (size_t i = 0; i < ledges.size(); i++) {
		ledges[i].margin = (real_t)(A.one_way_margin + std::max(rise, 0.0));
		ledge_tick((int64_t)i, delta);
	}
	for (size_t i = 0; i < weakspots.size(); i++) {
		weakspot_step((int64_t)i, delta);
	}
	for (size_t i = 0; i < panels.size(); i++) {
		panel_step((int64_t)i, delta);
	}
	for (size_t i = 0; i < turrets.size(); i++) {
		turret_step((int64_t)i, delta);
	}
}

// --- Ledge ------------------------------------------------------------------

void Ship::ledge_extend_now(int64_t i) {
	Ledge &l = ledges[i];
	l.extended = true;
	l.pending = 0.0;
	l.off_timer = -1.0;
	l.art.animation_name = "hulk.bossledgeshort";
	l.art.play(0);
	l.solid = true;
}

void Ship::ledge_set_extended(int64_t i, bool on) {
	Ledge &l = ledges[i];
	if (on == l.extended) {
		return;
	}
	l.extended = on;
	l.art.animation_name = on ? "hulk.bossledgeshort" : "hulk.bossledgeshorttelegraph";
	l.art.play_param(55); // _play_interact
	l.pending = Arena::get().ledge_anim;
	l.want_solid = on;
	sfx(on ? "ledgeextend" : "ledgeretract", LEDGE, i);
}

void Ship::ledge_retract_for(int64_t i, double seconds) {
	ledge_set_extended(i, false);
	ledges[i].off_timer = seconds;
}

void Ship::ledge_tick(int64_t i, double delta) {
	Ledge &l = ledges[i];
	if (l.pending > 0.0) {
		l.pending -= delta;
		if (l.pending <= 0.0) {
			l.solid = l.want_solid;
		}
	}
	if (l.off_timer > 0.0) {
		l.off_timer -= delta;
		if (l.off_timer <= 0.0) {
			l.off_timer = -1.0;
			ledge_set_extended(i, true);
		}
	}
}

// --- Weakspot ---------------------------------------------------------------

void Ship::weakspot_open(int64_t i) {
	Weakspot &w = weakspots[i];
	if (w.state != S_CLOSED) {
		return;
	}
	w.state = S_OPEN;
	w.t = 0.0;
	w.art.animation_name = "hulk.weakspotopen";
	w.art.play_param(55);
	sfx("panelopen", WEAKSPOT, i);
}

void Ship::weakspot_step(int64_t i, double delta) {
	const Arena &A = Arena::get();
	Weakspot &w = weakspots[i];
	if (w.since_damage_ms >= 0.0) {
		w.since_damage_ms += delta * 1000.0;
		if (w.since_damage_ms > A.flash_ms) {
			w.since_damage_ms = -1.0;
		}
	}
	if (w.state == S_OPEN) {
		w.t += delta;
		if (!w.damageable && w.t >= A.weakspot_arm) {
			weakspot_set_damageable(i, true);
		}
		if (w.t >= A.weakspot_open_time) {
			weakspot_begin_closing(i);
		}
	} else if (w.state == S_CLOSING) {
		w.t += delta;
		if (w.t >= A.weakspot_disarm) {
			weakspot_set_damageable(i, false);
			w.state = S_CLOSED;
		}
	}
}

void Ship::weakspot_begin_closing(int64_t i) {
	Weakspot &w = weakspots[i];
	w.state = S_CLOSING;
	w.t = 0.0;
	w.art.animation_name = "hulk.weakspotclosed";
	w.art.play_param(55);
	sfx("panelclose", WEAKSPOT, i);
}

void Ship::weakspot_set_damageable(int64_t i, bool on) {
	Weakspot &w = weakspots[i];
	w.damageable = on;
	w.readout_visible = w.state != S_DESTROYED;
	if (!on) {
		w.since_damage_ms = -1.0;
	}
}

int64_t Ship::weakspot_damage(int64_t i, double amount) {
	Weakspot &w = weakspots[i];
	if (!w.damageable || w.state == S_DESTROYED) {
		return 0;
	}
	const int64_t dealt = std::max<int64_t>((int64_t)Math::round(amount), 0);
	if (dealt < 1) {
		return 0;
	}
	w.hitpoints -= dealt;
	w.since_damage_ms = 0.0;
	sfx("panelhit", WEAKSPOT, i);
	if (w.hitpoints <= 0) {
		weakspot_destroy(i);
	}
	return dealt;
}

void Ship::weakspot_destroy(int64_t i) {
	Weakspot &w = weakspots[i];
	w.state = S_DESTROYED;
	weakspot_set_damageable(i, false);
	w.art.animation_name = "hulk.weakspotdestroyed";
	w.art.loop = true;
	w.art.play(0, true);
	sfx("paneldeath", WEAKSPOT, i);
	if (fight != nullptr) {
		fight->generator_destroyed(i);
	}
}

// --- AccessPanel ------------------------------------------------------------

void Ship::panel_light(int64_t i, bool on) {
	Panel &p = panels[i];
	p.lit = on;
	p.arm = on ? Arena::get().panel_arm : 0.0;
	p.enabled = false;
	p.art.animation_name = on ? "hulk.accesspanelon" : "hulk.accesspaneloff";
	p.art.play(0, true);
}

void Ship::panel_step(int64_t i, double delta) {
	Panel &p = panels[i];
	if (p.lit && !p.enabled) {
		p.arm -= delta;
		if (p.arm <= 0.0) {
			p.enabled = true;
		}
	}
	if (p.use_in > 0.0) {
		p.use_in -= delta;
		if (p.use_in <= 0.0) {
			p.use_in = -1.0;
			panel_server_use(i);
		}
	}
	if (p.open_in > 0.0) {
		p.open_in -= delta;
		if (p.open_in <= 0.0) {
			p.open_in = -1.0;
			weakspot_open(i);
		}
	}
}

void Ship::use_panel(int64_t i) {
	Panel &p = panels[i];
	if (!p.lit || p.use_in > 0.0) {
		return;
	}
	p.use_in = Arena::get().panel_use_latency;
}

void Ship::panel_server_use(int64_t i) {
	Panel &p = panels[i];
	if (!p.lit || !p.enabled) {
		return;
	}
	panel_light(i, false);
	p.open_in = Arena::get().weakspot_open_delay;
	if (fight != nullptr) {
		fight->panel_used(i);
	}
}

// --- Turret -----------------------------------------------------------------

void Ship::turret_step(int64_t i, double delta) {
	const Arena &A = Arena::get();
	if (fight == nullptr) {
		return;
	}
	Turret &t = turrets[i];
	const Vector2 target = fight->turret_centre(*this, i);
	if (!finite(target)) {
		return;
	}
	const Vector2 centre = t.centre(position);
	if (!t.awake && (double)centre.distance_to(target) <= A.turret_wake_range && fight->turrets_active()) {
		t.awake = true;
	}
	if (t.hold > 0.0) {
		t.hold -= delta;
		return;
	}
	// the side columns (left 0, right 3) never turn
	if (!t.awake || t.side == 0 || t.side == 3) {
		return;
	}
	const double want = rad_to_deg((double)(target - centre).angle());
	const double diff = wrapd(want - t.facing, -180.0, 180.0);
	const double turn = A.turret_turn_rate * delta;
	t.facing = wrapd(t.facing + clampd(diff, -turn, turn), 0.0, 360.0);
	t.art.rotation = deg_to_rad(Math::round(t.facing));
}

// --- checks -----------------------------------------------------------------

Dictionary Ship::state() const {
	Dictionary d;
	d["position"] = position;
	d["velocity"] = velocity;
	d["last_step"] = last_step;
	d["pose"] = pose;
	d["z"] = z;
	d["program"] = program_name;
	d["idle"] = is_idle();
	d["swooping"] = is_swooping();
	d["sinking"] = sinking;
	d["crash_anim"] = crash_anim;
	d["legs"] = (int64_t)legs.size();
	d["leg_t"] = leg_t;
	d["leg_from"] = leg_from;
	d["swoop_t"] = swoop_t;
	d["swoop_lift"] = swoop_lift;
	d["wait"] = wait_left;
	d["rng"] = (int64_t)rng->get_state();
	d["hull"] = hull.row();
	Array b;
	for (const Sprite &s : bays) {
		b.push_back(s.row());
	}
	d["bays"] = b;
	Array ls;
	for (const Ledge &l : ledges) {
		Dictionary r;
		r["position"] = l.position;
		r["row"] = l.row;
		r["extended"] = l.extended;
		r["solid"] = l.solid;
		r["pending"] = l.pending;
		r["want_solid"] = l.want_solid;
		r["off_timer"] = l.off_timer;
		r["margin"] = (double)l.margin;
		r["art"] = l.art.row();
		ls.push_back(r);
	}
	d["ledges"] = ls;
	Array ws;
	for (const Weakspot &w : weakspots) {
		Dictionary r;
		r["hitpoints"] = w.hitpoints;
		r["state"] = w.state;
		r["damageable"] = w.damageable;
		r["t"] = w.t;
		r["since_damage_ms"] = w.since_damage_ms;
		r["readout"] = w.readout_visible;
		r["art"] = w.art.row();
		ws.push_back(r);
	}
	d["weakspots"] = ws;
	Array ps;
	for (const Panel &p : panels) {
		Dictionary r;
		r["lit"] = p.lit;
		r["enabled"] = p.enabled;
		r["arm"] = p.arm;
		r["use_in"] = p.use_in;
		r["open_in"] = p.open_in;
		r["art"] = p.art.row();
		ps.push_back(r);
	}
	d["panels"] = ps;
	Array ts;
	for (const Turret &t : turrets) {
		Dictionary r;
		r["position"] = t.position;
		r["side"] = t.side;
		r["weapon"] = t.weapon;
		r["facing"] = t.facing;
		r["awake"] = t.awake;
		r["hold"] = t.hold;
		r["visible"] = t.visible;
		r["art"] = t.art.row();
		ts.push_back(r);
	}
	d["turrets"] = ts;
	return d;
}

} // namespace maegy
