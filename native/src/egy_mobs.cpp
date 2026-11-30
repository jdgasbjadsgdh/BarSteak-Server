// Lane W module G2: see egy_mobs.h. Each function names the EgyEnemy one it
// follows; the comments in quotes are the script's.
#include "egy_mobs.h"

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include <algorithm>
#include <cmath>

namespace egymob {

using godot::Variant;

namespace {

const double INF = INFINITY;
// Math_PI
const double PI_D = 3.1415926535897932384626433833;
const Vector2 VINF = Vector2(INFINITY, INFINITY);

inline double sgn(double x) { return x > 0.0 ? 1.0 : (x < 0.0 ? -1.0 : 0.0); }
inline bool finite(const Vector2 &v) { return std::isfinite(v.x) && std::isfinite(v.y); }
inline double lerp(double a, double b, double w) { return a + (b - a) * w; }

// The strings the machines compare (made once, never freed: a String freed
// after the engine shuts down crashes)
struct Names {
	String empty, air, stand, walk, run, crouch, climb, pace, mech_stand, mech_walk, mech_crouch, mech_dash, run_p,
			run_m, walk_p, walk_m, pause, turn, off, jump, stop, spawn, sight, neighbour, hit, flame, idle, awaken,
			engaged, chase, step, away, mech, ready, windup, rooted, cover, shoot, throw_, punch, tail, drill,
			p_atk, p_cover, p_melee, p_patrol, p_none, eloader, scavengerloader, scavengergunman, scavengercommando,
			scavengermissiler, scavengershotgunner, rpgscavenger, scavengershredderenergy, armed_vid, lizard,
			death, hit_sfx, bombroverdeath, shoot_up;
	Names() {
		air = "air"; stand = "stand"; walk = "walk"; run = "run"; crouch = "crouch"; climb = "climb"; pace = "pace";
		mech_stand = "mech_stand"; mech_walk = "mech_walk"; mech_crouch = "mech_crouch"; mech_dash = "mech_dash";
		run_p = "run+"; run_m = "run-"; walk_p = "walk+"; walk_m = "walk-"; pause = "pause"; turn = "turn";
		off = "off"; jump = "jump"; stop = "stop"; spawn = "spawn"; sight = "sight"; neighbour = "neighbour";
		hit = "hit"; flame = "flame"; idle = "idle"; awaken = "awaken"; engaged = "engaged"; chase = "chase";
		step = "step"; away = "away"; mech = "mech"; ready = "ready"; windup = "windup"; rooted = "rooted";
		cover = "cover"; shoot = "shoot"; throw_ = "throw"; punch = "punch"; tail = "tail"; drill = "drill";
		p_atk = "_atk_"; p_cover = "_cover_"; p_melee = "_melee_"; p_patrol = "_patrol_"; p_none = "_none_";
		eloader = "hulk.eloader"; scavengerloader = "hulk.scavengerloader";
		scavengergunman = "hulk.scavengergunman"; scavengercommando = "hulk.scavengercommando";
		scavengermissiler = "hulk.scavengermissiler"; scavengershotgunner = "hulk.scavengershotgunner";
		rpgscavenger = "hulk.rpgscavenger"; scavengershredderenergy = "hulk.scavengershredderenergy";
		armed_vid = "hulk.pathlightarmed"; lizard = "lizard"; death = "death"; hit_sfx = "hit";
		bombroverdeath = "bombroverdeath"; shoot_up = "shoot_up";
	}
};
const Names &N() {
	static Names *names = new Names();
	return *names;
}

Consts *g_k = nullptr;

double num(const Dictionary &d, const char *key) { return double(d.get(key, 0.0)); }
Vector2 vec(const Dictionary &d, const char *key) { return Vector2(d.get(key, Vector2())); }
Array arr(const Dictionary &d, const char *key) { return Array(d.get(key, Array())); }
Dictionary dict(const Dictionary &d, const char *key) { return Dictionary(d.get(key, Dictionary())); }

} // namespace

// ---- the tables ----------------------------------------------------------------

Variant decode(const Variant &v) {
	if (v.get_type() == Variant::ARRAY) {
		const Array source = v;
		Array out;
		for (int64_t i = 0; i < source.size(); ++i) out.append(decode(source[i]));
		return out;
	}
	if (v.get_type() != Variant::DICTIONARY) return v;
	const Dictionary d = v;
	if (d.has("i")) return int64_t(std::llround(double(d["i"])));
	if (d.has("f")) return double(d["f"]);
	if (d.has("sn")) return godot::StringName(String(d["sn"]));
	if (d.has("v2")) {
		const Array xy = d["v2"];
		return Vector2(real_t(double(decode(xy[0]))), real_t(double(decode(xy[1]))));
	}
	if (d.has("v2i")) {
		const Array xy = d["v2i"];
		return godot::Vector2i(int32_t(int64_t(decode(xy[0]))), int32_t(int64_t(decode(xy[1]))));
	}
	if (d.has("r2")) {
		const Array r = d["r2"];
		return Rect2(real_t(double(decode(r[0]))), real_t(double(decode(r[1]))), real_t(double(decode(r[2]))),
				real_t(double(decode(r[3]))));
	}
	if (d.has("a")) return decode(d["a"]);
	Dictionary out;
	const Array pairs = d.get("d", Array());
	for (int64_t i = 0; i < pairs.size(); ++i) {
		const Array pair = pairs[i];
		out[decode(pair[0])] = decode(pair[1]);
	}
	return out;
}

Rect2 Box::logical_rect() const {
	return Rect2(real_t(double(left) * 0.5), real_t(double(top) * 0.5), real_t(double(width) * 0.5), real_t(double(height) * 0.5));
}

// BpbState.frame_at
int State::frame_at(double t_ms, bool p_loop) const {
	if (frames.empty()) return -1;
	const double total = double(duration_ms);
	if (total <= 0.0) return 0;
	double t = p_loop ? std::fmod(t_ms, total) : std::min(std::max(t_ms, 0.0), total);
	if (t < 0.0) t += total;
	int found = 0;
	for (size_t i = 0; i < frames.size(); ++i) {
		if (double(frames[i]) <= t) found = int(i);
		else break;
	}
	return found;
}

int Clip::find_state(const String &sname, int64_t sflags) const {
	for (size_t i = 0; i < states.size(); ++i)
		if (states[i].name == sname && states[i].flags == sflags) return int(i);
	return -1;
}

int64_t Consts::kind(const char *name) const { return int64_t(kinds.get(name, -1)); }

double Consts::shot_speed(int64_t p_kind, bool normal) const {
	const Dictionary normal_speed = projectile.get("NORMAL_SPEED", Dictionary());
	if (normal && normal_speed.has(p_kind)) return double(normal_speed[p_kind]);
	return double(Dictionary(projectile.get("SPEED", Dictionary())).get(p_kind, 0.0));
}

Vector2 Consts::shot_size(int64_t p_kind) const {
	const Array row = Dictionary(projectile.get("DATA", Dictionary())).get(p_kind, Array());
	return row.size() > 1 ? Vector2(row[1]) : Vector2();
}

double Consts::proj(const char *name) const { return double(projectile.get(name, 0.0)); }

bool load(const Dictionary &data, String *error) {
	auto fail = [&](const String &why) {
		if (error) *error = why;
		return false;
	};
	const Dictionary e = data.get("enemy", Dictionary());
	const Dictionary arena = data.get("arena", Dictionary());
	const Dictionary misc = data.get("misc", Dictionary());
	const Dictionary clips = data.get("clips", Dictionary());
	if (e.is_empty() || clips.is_empty()) return fail("egy tables: no enemy constants or clips");
	Consts *k = new Consts();
	k->map = e;
	k->variants = dict(e, "VARIANTS");
	k->cooldown = dict(e, "COOLDOWN");
	k->melee_anim_cooldown = dict(e, "MELEE_ANIM_COOLDOWN");
	k->attack_reach = dict(e, "ATTACK_REACH");
	k->attack_hazard = dict(e, "ATTACK_HAZARD");
	k->level_bouts = dict(e, "LEVEL_BOUTS");
	k->below_bouts = dict(e, "BELOW_BOUTS");
	k->attack_chance = dict(e, "ATTACK_CHANCE");
	k->attack_band = dict(e, "ATTACK_BAND");
	k->root_after = dict(e, "ROOT_AFTER");
	k->mech_root = dict(e, "MECH_ROOT");
	k->mech_turn_after = dict(e, "MECH_TURN_AFTER");
	k->muzzle = dict(e, "MUZZLE");
	k->shot_frame = dict(e, "SHOT_FRAME");
	k->sound_prefix = dict(e, "SOUND_PREFIX");
	k->attack_sound = dict(e, "ATTACK_SOUND");
	k->spawn_stand = dict(e, "SPAWN_STAND");
	k->swoop_jump_delay = dict(e, "SWOOP_JUMP_DELAY");
	k->pose_flags = dict(e, "POSE_FLAGS");
	k->attack_chance_dx = arr(e, "ATTACK_CHANCE_DX");
	k->wakes_facing = arr(e, "WAKES_FACING");
	k->attack_front_only = arr(e, "ATTACK_FRONT_ONLY");
	k->ship_crouch = arr(e, "SHIP_CROUCH");
	k->cover_crouch = arr(e, "COVER_CROUCH");
	k->cover_crouch_hold = arr(e, "COVER_CROUCH_HOLD");
	k->awaken_walk_placed = arr(e, "AWAKEN_WALK_PLACED");
	k->awaken_walk_spawned = arr(e, "AWAKEN_WALK_SPAWNED");
	k->awaken_walk_engineer = arr(e, "AWAKEN_WALK_ENGINEER");
	k->engineer_walk = arr(e, "ENGINEER_WALK");
	k->engineer_stand = arr(e, "ENGINEER_STAND");
	k->mech_hurt_react = arr(e, "MECH_HURT_REACT");
	k->mech_wake_react = arr(e, "MECH_WAKE_REACT");
	k->mech_drill_react = arr(e, "MECH_DRILL_REACT");
	k->mech_death_delay = arr(e, "MECH_DEATH_DELAY");
	k->neighbour_wake_delay = arr(e, "NEIGHBOUR_WAKE_DELAY");
	k->melee_leap_delay = arr(e, "MELEE_LEAP_DELAY");
	k->flame_launch_origins = arr(e, "FLAME_LAUNCH_ORIGINS");
	k->flame_lob_origins = arr(e, "FLAME_LOB_ORIGINS");
	k->flame_gaps = arr(e, "FLAME_GAPS");
	k->shotgun_pellets = arr(e, "SHOTGUN_PELLETS");
	k->gravity = num(e, "GRAVITY");
	k->fall_cap = num(e, "FALL_CAP");
	k->drop_max = num(e, "DROP_MAX");
	k->level_dy = num(e, "LEVEL_DY");
	k->air_pose_after = num(e, "AIR_POSE_AFTER");
	k->far_idle = num(e, "FAR_IDLE");
	k->chase_blink = num(e, "CHASE_BLINK");
	k->chase_close = num(e, "CHASE_CLOSE");
	k->edge_turn = num(e, "EDGE_TURN");
	k->edge_off = num(e, "EDGE_OFF");
	k->edge_jump = num(e, "EDGE_JUMP");
	k->climb_jump_standing = num(e, "CLIMB_JUMP_STANDING");
	k->climb_jump_moving = num(e, "CLIMB_JUMP_MOVING");
	k->climb_stop = num(e, "CLIMB_STOP");
	k->climb_speed = num(e, "CLIMB_SPEED");
	k->climb_min = num(e, "CLIMB_MIN");
	k->climb_max = num(e, "CLIMB_MAX");
	k->climb_let_go_below = num(e, "CLIMB_LET_GO_BELOW");
	k->wall_let_go = num(e, "WALL_LET_GO");
	k->wall_drop = num(e, "WALL_DROP");
	k->wall_spring_vy = num(e, "WALL_SPRING_VY");
	k->melee_close = num(e, "MELEE_CLOSE");
	k->melee_leap_vy = num(e, "MELEE_LEAP_VY");
	k->melee_leap_below = num(e, "MELEE_LEAP_BELOW");
	k->tail_from = num(e, "TAIL_FROM");
	k->tail_near_chance = num(e, "TAIL_NEAR_CHANCE");
	k->tail_far_chance = num(e, "TAIL_FAR_CHANCE");
	k->engineer_far = num(e, "ENGINEER_FAR");
	k->mech_stand = num(e, "MECH_STAND");
	k->mech_walk = num(e, "MECH_WALK");
	k->mech_crouch_clip = num(e, "MECH_CROUCH_CLIP");
	k->mech_dash_after = num(e, "MECH_DASH_AFTER");
	k->mech_dash_creep = num(e, "MECH_DASH_CREEP");
	k->mech_dash_pass = num(e, "MECH_DASH_PASS");
	k->mech_dash_edge = num(e, "MECH_DASH_EDGE");
	k->drill_reach = num(e, "DRILL_REACH");
	k->drill_up = num(e, "DRILL_UP");
	k->drill_down = num(e, "DRILL_DOWN");
	k->eloader_flame_after = num(e, "ELOADER_FLAME_AFTER");
	k->flame_launch_at = num(e, "FLAME_LAUNCH_AT");
	k->flame_lob_at = num(e, "FLAME_LOB_AT");
	k->flame_lob_above = num(e, "FLAME_LOB_ABOVE");
	k->attack_chance_up = num(e, "ATTACK_CHANCE_UP");
	k->attack_chance_down = num(e, "ATTACK_CHANCE_DOWN");
	k->aim_diagonal_deg = num(e, "AIM_DIAGONAL_DEG");
	k->commando_throw_chance = num(e, "COMMANDO_THROW_CHANCE");
	k->rpg_rocket_chance = num(e, "RPG_ROCKET_CHANCE");
	k->frame = num(e, "FRAME");
	k->neighbour_wake_range = num(e, "NEIGHBOUR_WAKE_RANGE");
	k->climb_clip = int64_t(e.get("CLIMB_CLIP", 0));
	k->let_go_clip = int64_t(e.get("LET_GO_CLIP", 0));
	k->mech_crouch_param = int64_t(e.get("MECH_CROUCH_PARAM", 0));
	k->punch_damage = int64_t(e.get("PUNCH_DAMAGE", 0));
	k->tail_damage = int64_t(e.get("TAIL_DAMAGE", 0));
	k->flame_count = int64_t(e.get("FLAME_COUNT", 0));
	k->shotgun_spread = int64_t(e.get("SHOTGUN_SPREAD", 0));
	k->drop_crouch = vec(e, "DROP_CROUCH");
	k->wake_box = vec(e, "WAKE_BOX");
	k->melee_pause = vec(e, "MELEE_PAUSE");
	k->pace_past_open = vec(e, "PACE_PAST_OPEN");
	k->climb_reach = vec(e, "CLIMB_REACH");
	k->climb_wait = vec(e, "CLIMB_WAIT");
	k->ship_crouch_hold = vec(e, "SHIP_CROUCH_HOLD");
	k->mech_dash_speed = vec(e, "MECH_DASH_SPEED");
	k->eloader_sight = vec(e, "ELOADER_SIGHT");
	k->grenade_muzzle = vec(e, "GRENADE_MUZZLE");
	k->rpg_muzzle = vec(e, "RPG_MUZZLE");
	k->ngrenade_muzzle = vec(e, "NGRENADE_MUZZLE");
	k->ledge_size = vec(arena, "LEDGE_SIZE");
	k->normal_units = dict(arena, "NORMAL_UNITS");
	k->berserker_climb_speed = num(arena, "BERSERKER_CLIMB_SPEED");
	k->berserker_climb_time = num(arena, "BERSERKER_CLIMB_TIME");
	k->berserker_leap_up = num(arena, "BERSERKER_LEAP_UP");
	k->victory_immune = bool(arena.get("VICTORY_IMMUNE", true));
	k->think = num(misc, "THINK");
	k->flash_duration_ms = num(misc, "FLASH_DURATION_MS");
	k->projectile = data.get("projectile", Dictionary());
	k->kinds = dict(k->projectile, "Kind");
	k->drone = data.get("drone", Dictionary());
	k->arena = arena;
	k->misc = misc;
	k->normal_drone_hp = int64_t(arena.get("NORMAL_DRONE_HP", 0));
	const Array vids = clips.keys();
	for (int64_t i = 0; i < vids.size(); ++i) {
		const String vid = vids[i];
		Clip c;
		c.name = vid;
		const Array states = clips[vid];
		bool found = false;
		for (int64_t s = 0; s < states.size(); ++s) {
			const Dictionary sd = states[s];
			State st;
			st.index = int64_t(sd.get("index", s));
			st.name = String(sd.get("name", ""));
			st.flags = int64_t(sd.get("flags", -1));
			st.prev_pose = int64_t(sd.get("prev_pose", -1));
			st.param = int64_t(sd.get("param", -1));
			st.duration_ms = int64_t(sd.get("duration_ms", 0));
			const Array frames = sd.get("frames", Array());
			for (int64_t f = 0; f < frames.size(); ++f) st.frames.push_back(int64_t(frames[f]));
			const Array boxes = sd.get("boxes", Array());
			for (int64_t b = 0; b < boxes.size(); ++b) {
				const Array row = boxes[b];
				Box box;
				box.id = row[0];
				box.start_ms = row[1];
				box.duration_ms = row[2];
				box.left = row[3];
				box.top = row[4];
				box.width = row[5];
				box.height = row[6];
				st.boxes.push_back(box);
				// Clip.hit_reach: every HIT box, either facing, merged
				if (box.is_hit()) {
					const Rect2 r = box.logical_rect();
					const Rect2 mirrored(Vector2(-(r.position.x + r.size.x), r.position.y), r.size);
					c.hit_reach = !found ? r.merge(mirrored) : c.hit_reach.merge(r).merge(mirrored);
					found = true;
				}
			}
			c.states.push_back(st);
		}
		k->clips[vid] = c;
	}
	delete g_k;
	g_k = k;
	return true;
}

bool load_file(const String &path, String *error) {
	const String text = godot::FileAccess::get_file_as_string(path);
	if (text.is_empty()) {
		if (error) *error = "egy tables: cannot read " + path;
		return false;
	}
	const Dictionary top = godot::JSON::parse_string(text);
	return load(Dictionary(decode(top.get("data", Dictionary()))), error);
}

bool loaded() { return g_k != nullptr; }
const Consts &consts() { return *g_k; }
const Clip *clip(const String &vid) {
	if (g_k == nullptr) return nullptr;
	auto it = g_k->clips.find(vid);
	return it == g_k->clips.end() ? nullptr : &it->second;
}

// ---- Pcg: RandomPCG ------------------------------------------------------------------

uint32_t Pcg::rand() {
	const uint64_t old = state;
	state = old * 6364136223846793005ULL + (inc | 1);
	const uint32_t xorshifted = uint32_t(((old >> 18u) ^ old) >> 27u);
	const uint32_t rot = uint32_t(old >> 59u);
	return (xorshifted >> rot) | (xorshifted << ((-rot) & 31));
}

void Pcg::seed(uint64_t p_seed) {
	state = 0U;
	inc = (current_inc << 1u) | 1u;
	rand();
	state += p_seed;
	rand();
}

uint32_t Pcg::rand(uint32_t p_bound) {
	if (p_bound == 0) return 0;
	const uint32_t threshold = (-p_bound) % p_bound;
	for (;;) {
		const uint32_t r = rand();
		if (r >= threshold) return r % p_bound;
	}
}

namespace {
int clz32(uint32_t x) {
	int n = 0;
	while (!(x & 0x80000000u)) {
		x <<= 1;
		n++;
	}
	return n;
}
} // namespace

double Pcg::randd() {
	const uint32_t proto_exp_offset = rand();
	if (proto_exp_offset == 0) return 0;
	const uint64_t significand = (uint64_t(rand()) << 32) | rand() | 0x8000000000000001ULL;
	return std::ldexp(double(significand), -64 - clz32(proto_exp_offset));
}

float Pcg::randf() {
	const uint32_t proto_exp_offset = rand();
	if (proto_exp_offset == 0) return 0;
	return std::ldexp(float(rand() | 0x80000001), -32 - clz32(proto_exp_offset));
}

int32_t Pcg::random(int32_t p_from, int32_t p_to) {
	if (p_from == p_to) return p_from;
	const int64_t lo = p_from < p_to ? p_from : p_to;
	const int64_t hi = p_from < p_to ? p_to : p_from;
	const uint32_t diff = uint32_t(hi - lo);
	if (diff == UINT32_MAX) return int32_t(int64_t(rand()) + lo);
	return int32_t(int64_t(rand(diff + 1)) + lo);
}

// ---- Art: BpbSprite ----------------------------------------------------------------

void Art::set_animation(const String &name) {
	animation_name = name;
	clip = egymob::clip(name);
	// _resolve: the state of the same key in the new clip, else none
	if (state >= 0) state = clip != nullptr ? clip->find_state(state_name, state_flags) : -1;
	if (clip == nullptr) state = -1;
}

bool Art::play_state_index(int index, bool restart) {
	if (clip == nullptr || index < 0 || index >= int(clip->states.size())) return false;
	if (index == state && !restart) return true;
	state = index;
	state_name = clip->states[index].name;
	state_flags = clip->states[index].flags;
	time_ms = 0.0;
	frame_index = -1;
	finished = false;
	return true;
}

const State *Art::current_state() const {
	return clip != nullptr && state >= 0 && state < int(clip->states.size()) ? &clip->states[state] : nullptr;
}

int64_t Art::current_time_ms() const {
	const State *st = current_state();
	if (st == nullptr || frame_index < 0 || frame_index >= int(st->frames.size())) return 0;
	return st->frames[frame_index];
}

// BpbSprite._process
void Art::process(double delta) {
	const State *st = current_state();
	if (st == nullptr) return;
	if (playing && st->duration_ms > 0) {
		time_ms += delta * 1000.0 * speed_scale;
		if (!loop && time_ms >= double(st->duration_ms)) {
			time_ms = double(st->duration_ms);
			finished = true;
		}
	}
	const int fi = st->frame_at(time_ms, loop);
	if (fi != frame_index) frame_index = fi;
}

// ---- EgyFsm ------------------------------------------------------------------------

void Fsm::go(const String &next, double sleep) {
	if (next != state) {
		previous = state;
		state = next;
		time_in_state = 0.0;
	}
	sleep_left = std::max(sleep, 0.0);
}

void Fsm::restart(const String &next, double sleep) {
	go(next, sleep);
	time_in_state = 0.0;
}

// ---- EgyEnemy ------------------------------------------------------------------------

double Mob::randf() { return _rng->randf(); }
double Mob::randf_range(double a, double b) { return _rng->randf_range(a, b); }

// EgyEnemy.make + _ready
void Mob::ready(Fight *p_fight, egyphys::Space *p_space, std::vector<Mob *> *p_group, const String &p_vid, const Vector2 &feet,
		bool as_berserker, int64_t with_seed) {
	k = g_k;
	fight = p_fight;
	space = p_space;
	group = p_group;
	vid = p_vid;
	berserker = as_berserker;
	entity_seed = with_seed;
	_rng.instantiate();
	if (fight != nullptr && fight->initial_seed() >= 0) _rng->set_seed(uint64_t(entity_seed >= 0 ? entity_seed : fight->next_entity_seed()));
	else _rng->randomize();
	const Array v = k->variants.get(vid, Array());
	v_hp = v[0];
	v_armor = v[1];
	v_contact = v[2];
	_size = v[3];
	v_walk = v[4];
	v_run = v[5];
	v_jump = v[6];
	_template = int(int64_t(v[7]));
	// "the normal Graveyard's hp, armour and contact (EgyArena.NORMAL_UNITS)"
	if (fight != nullptr && fight->normal() && k->normal_units.has(vid)) {
		const Array u = k->normal_units[vid];
		v_hp = u[0];
		v_armor = u[1];
		v_contact = u[2];
	}
	hitpoints = v_hp;
	// the body: layer 0, mask 1|2, floor snap 4, PLATFORM_ON_LEAVE_DO_NOTHING,
	// a RectangleShape2D of _size at (0, -h/2)
	body.shape.shape = egyphys::Shape::rectangle(Vector2(_size.x * 0.5f, _size.y * 0.5f));
	body.shape.shape_offset = Vector2(0.0f, real_t(-double(_size.y) * 0.5));
	body.shape.mask = 0b11;
	body.floor_snap_length = 4.0f;
	body.platform_on_leave = egyphys::Body::DO_NOTHING;
	body.place(feet);
	// _build_hurtbox
	hurtbox = true;
	hurtbox_on = !(_template == ROVER && !_armed);
	art.set_animation(vid);
	_armed_at = randf_range(0.1, 0.45);
	readout_visible = _template != ROVER;
	set_pose(N().stand);
	_facing = randf() < 0.5 ? -1.0 : 1.0;
	_patrol_dir = _facing;
	_cooldown = randf_range(0.3, 1.0);
	String prefix = N().p_none;
	if (_template == MELEE) prefix = N().p_melee;
	else if (_template == SHOOTER) prefix = N().p_cover;
	else if (_template == PATROL || _template == MECH) prefix = N().p_patrol;
	_atk.prefix = N().p_atk;
	_atk.state = N().ready;
	_mov.prefix = prefix;
	_mov.state = _template == MECH ? N().mech : N().idle;
	// "each lizard thinks on its own 50 ms phase, like the server's objects"
	_think_left = randf_range(0.0, k->think);
}

void Mob::swoop_jump() {
	if (_dead || !k->swoop_jump_delay.has(_template) || v_jump <= 0.0 || _jump_in >= 0.0) return;
	const Vector2 d = k->swoop_jump_delay[_template];
	_jump_in = randf_range(d.x, d.y);
}

void Mob::emerge(double facing) {
	_facing = facing >= 0.0 ? 1.0 : -1.0;
	_emerge_left = k->berserker_climb_time;
	_aggro = true;
	_woke_by = N().spawn;
}

void Mob::from_bay(int64_t i) {
	bay = i;
	_aggro = true;
	if (_mov.is_in(N().idle) && _template != MECH) fsm_think(_mov, 0.0);
	_air_t = k->air_pose_after;
	set_pose(N().air);
}

bool Mob::spawn_standing() {
	if (bay < 0 || _spawn_stood) return false;
	if (_spawn_stand < 0.0) return body.on_floor;
	if (_spawn_stand <= k->think * 0.5) {
		_spawn_stood = true;
		if (_spawn_held && _template == MELEE) _mov.restart(N().step);
		return false;
	}
	return true;
}

void Mob::roll_ledge_drop(int64_t ledge, double rate, double delta) {
	if (rate > 0.0 && randf() < 1.0 - std::exp(-rate * delta)) drop_through(ledge);
}

void Mob::drop_through(int64_t ledge) {
	if (_dead || _drop_from != 0 || !_action.is_empty() || _leaping || _climb != 0 || !body.on_floor) return;
	if (_crouch_for == 0) {
		_crouch_for = ledge;
		_crouch_left = randf_range(k->drop_crouch.x, k->drop_crouch.y);
	}
}

void Mob::set_mask_2(bool on) {
	if (on) body.shape.mask |= 0b10;
	else body.shape.mask &= ~uint32_t(0b10);
}

void Mob::drop_now(int64_t ledge) {
	_drop_from = ledge;
	_drop_left = k->drop_max;
	set_mask_2(false);
	body.position.y = real_t(double(body.position.y) + 1.0);
	set_pose(N().air);
	_air_t = k->air_pose_after;
}

Rect2 Mob::body_rect() const {
	return Rect2(body.position - Vector2(real_t(double(_size.x) * 0.5), _size.y), _size);
}

Vector2 Mob::centre() const { return body.position - Vector2(0.0f, real_t(double(_size.y) * 0.5)); }

String Mob::sound_prefix() const {
	if (k->sound_prefix.has(vid)) return k->sound_prefix[vid];
	if (vid.begins_with("hulk.scav") || vid == N().rpgscavenger) return N().lizard;
	return String();
}

// DamageRules.apply_object_armor
void Mob::take_damage(double amount, bool is_crit, int64_t armor_pierce, const Vector2 &hit_position) {
	if (_dead) return;
	if (_template == ROVER && !_armed) return;
	const int64_t damage = int64_t(std::round(amount));
	const int64_t armor_pct = v_armor;
	int64_t dealt = damage;
	bool mitigated = false;
	if (!(damage < 1 || is_crit || armor_pierce > 99 || armor_pct < 1)) {
		const int64_t effective = ((100 - armor_pierce) * armor_pct) / 100;
		dealt = std::max<int64_t>((damage * (100 - effective)) / 100, 1);
		mitigated = true;
	}
	if (dealt < 1) return;
	apply_hit(dealt, is_crit, hit_position, mitigated);
}

void Mob::apply_hit(int64_t dealt, bool, const Vector2 &, bool) {
	if (_dead || dealt < 1) return;
	hitpoints -= dealt;
	// MECH_HURT_REACT
	if (_template == MECH && !_hurt && !_provoked) {
		const double react = quantile(k->mech_hurt_react);
		if (!_action.is_empty() || _root_left > 0.0) turn(std::max(_attack_end - _age, react));
		else _provoke_in = react;
	}
	_hurt = true;
	if (!_aggro) wake(N().hit);
	_since_damage_ms = 0.0;
	update_flash();
	// DAMAGE_NUMBER_SCRIPT.new().setup(dealt, ...): damage_number.gd's one
	// global randi() for the number's drift (a headless server frees the
	// number in _ready without a second setup), before the death
	if (fight != nullptr) fight->global_rng().rand();
	const String prefix = sound_prefix();
	if (hitpoints <= 0) {
		if (killer_peer == 0 && fight != nullptr) killer_peer = fight->current_hitter();
		if (!prefix.is_empty() && fight != nullptr) fight->sfx(prefix + N().death, *this);
		if (_template == MECH) {
			if (_dying_left < 0.0) _dying_left = std::max(0.0, quantile(k->mech_death_delay) - kill_latency);
		} else {
			die();
		}
	} else if (!prefix.is_empty() && fight != nullptr) {
		fight->sfx(prefix + N().hit_sfx, *this);
	}
}

void Mob::die() {
	if (_dead) return;
	_dead = true;
	readout_visible = false;
	hurtbox = false;
	hurtbox_on = false;
	if (fight != nullptr) fight->enemy_died(*this);
	freed = true;
}

// HitFlash.apply(_art, HitFlash.amount(_since_damage_ms))
void Mob::update_flash() {
	if (_since_damage_ms < 0.0 || _since_damage_ms >= k->flash_duration_ms) flash = 0.0;
	else flash = (k->flash_duration_ms - _since_damage_ms) / k->flash_duration_ms; // (PEAK applied by the caller)
}

void Mob::step(double delta) {
	if (_dead) return;
	_age += delta;
	_cooldown -= delta;
	if (_since_damage_ms >= 0.0) {
		_since_damage_ms += delta * 1000.0;
		if (_since_damage_ms > k->flash_duration_ms) _since_damage_ms = -1.0;
		update_flash();
	}
	const Vector2 target = fight != nullptr ? fight->target_feet(body.position) : VINF;
	if (_drop_from != 0) {
		_drop_left -= delta;
		Vector2 at;
		const double under = fight != nullptr && fight->ledge_position(_drop_from, &at) ? double(at.y) + double(k->ledge_size.y) + 1.0 : -INF;
		if (_drop_left <= 0.0 || double(body.position.y) > under) {
			_drop_from = 0;
			set_mask_2(true);
		}
	}
	if (_dying_left >= 0.0) {
		// MECH_DEATH_DELAY: "dead, still standing there until the removal"
		_dying_left -= delta;
		body.velocity.x = 0.0f;
		if (_dying_left < 0.0) {
			die();
			return;
		}
		body.velocity.y = real_t(std::min(double(body.velocity.y) + k->gravity * delta, k->fall_cap));
		body.move_and_slide(*space, delta);
		return;
	}
	if (_emerge_left > 0.0) {
		_emerge_left -= delta;
		set_pose(N().air);
		art.facing = _facing;
		body.position.y = real_t(double(body.position.y) - k->berserker_climb_speed * delta);
		body.velocity = Vector2();
		if (_emerge_left <= 0.0) {
			_leaping = true;
			body.velocity = Vector2(real_t(_facing * v_run), real_t(-(k->berserker_leap_up + k->gravity * delta * 0.5)));
		}
		return;
	}
	_frame_dt = delta;
	_live = target;
	if (_jump_in >= 0.0) {
		_jump_in -= delta;
		if (_jump_in < 0.0 && _action.is_empty() && _climb == 0 && body.on_floor) take_off(delta);
	}
	if (_root_left > 0.0) _root_left -= delta;
	if (_wake_in >= 0.0) {
		_wake_in -= delta;
		if (_wake_in < 0.0 && !_aggro) wake(N().neighbour);
	}
	_think_left -= delta;
	_think_now = _think_left <= 0.0;
	if (_think_now) {
		_think_left = std::max(_think_left + k->think, 0.0);
		_late = view(target);
	}
	if (!_aggro && _template != ROVER) sense(target);
	if (_leaping) {
		set_pose(N().air);
		if (body.on_floor && body.velocity.y >= 0.0f) {
			_leaping = false;
			landed();
		}
	} else if (_climb != 0) {
		climb_step(delta);
	} else if (!_action.is_empty()) {
		_action_air_t = body.on_floor ? 0.0 : _action_air_t + delta;
		if (_action_air_t >= k->air_pose_after) {
			cancel_action();
		} else {
			step_pending_shots(delta);
			run_action(delta);
		}
		body.velocity.x = 0.0f;
	} else if (_crouch_for != 0) {
		body.velocity.x = 0.0f;
		set_pose(N().crouch);
		_crouch_left -= delta;
		Vector2 at;
		const bool valid = fight != nullptr && fight->ledge_position(_crouch_for, &at);
		if (_crouch_left <= 0.0 || !valid || !body.on_floor) {
			const int64_t ledge = _crouch_for;
			_crouch_for = 0;
			if (valid && body.on_floor) drop_now(ledge);
		}
	} else if (_template == ROVER) {
		rover(delta);
	} else if (_think_now) {
		think();
	}
	if (_climb == 0 || _climb == 3) body.velocity.y = real_t(std::min(double(body.velocity.y) + k->gravity * delta, k->fall_cap));
	const double ran = std::abs(double(body.velocity.x)) > v_walk + 1.0 ? sgn(body.velocity.x) : 0.0;
	body.move_and_slide(*space, delta);
	if (_template == ROVER && _armed && body.on_wall) {
		rover_explode();
		return;
	}
	if (_template == MELEE && _climb == 0) wall_contact(ran);
	if (bay >= 0 && _spawn_stand > 0.0 && !_spawn_stood) _spawn_stand = std::max(_spawn_stand - delta, 0.0);
	if (bay >= 0 && _spawn_stand < 0.0 && !_spawn_stood && body.on_floor && _age >= k->air_pose_after - 0.0001) {
		const Array row = k->spawn_stand.get(_template, Array());
		if (row.is_empty()) _spawn_stand = randf() < 1.0 ? 0.0 : 0.0; // [1.0, [[1.0, 0.0]]]
		else _spawn_stand = randf() < double(row[0]) ? 0.0 : quantile(row[1]);
		_spawn_held = _spawn_stand > 0.0;
	}
	update_air_pose(delta);
	step_transition(delta);
	art.facing = _facing;
	touch_player();
}

void Mob::update_air_pose(double delta) {
	if (_template == ROVER || !_action.is_empty() || _climb != 0) {
		_air_t = 0.0;
		return;
	}
	if (body.on_floor) {
		_air_t = 0.0;
		if (_pose == N().air && !_leaping) {
			if (bay >= 0 && _spawn_stand < 0.0 && !_spawn_stood) return;
			const double speed = std::abs(double(body.velocity.x));
			set_pose(speed > v_walk + 1.0 ? N().run : (speed > 1.0 ? N().walk : N().stand));
		}
		return;
	}
	_air_t += delta;
	if (_air_t >= k->air_pose_after) set_pose(N().air);
}

Vector2 Mob::rel(const Vector2 &target) const {
	return Vector2(real_t((double(target.x) - double(body.position.x)) * _facing), real_t(double(target.y) - double(body.position.y)));
}

void Mob::face(const Vector2 &target) {
	const double dx = double(target.x) - double(body.position.x);
	if (std::abs(dx) > 2.0) _facing = sgn(dx);
}

void Mob::begin(const String &action_name, int64_t param, double seconds, int64_t box_damage) {
	_action = action_name;
	_action_t = 0.0;
	_action_air_t = 0.0;
	_action_len = seconds;
	_box_damage = box_damage;
	body.velocity.x = 0.0f;
	play_param(param);
	if (k->attack_sound.has(action_name) && fight != nullptr) {
		String snd = k->attack_sound[action_name];
		if (vid == N().scavengershredderenergy && (action_name == N().punch || action_name == N().tail)) snd = "e" + snd;
		fight->sfx(snd, *this);
	}
	Vector2 cd;
	if (k->cooldown.has(vid)) cd = k->cooldown[vid];
	else {
		const double c = k->melee_anim_cooldown.has(vid) ? double(k->melee_anim_cooldown[vid]) : seconds;
		cd = Vector2(1, 1) * real_t(c);
	}
	_cooldown = randf_range(cd.x, cd.y);
	if (k->root_after.has(vid)) {
		const Array r = k->root_after[vid];
		_root_left = double(action_name == N().throw_ ? r[1] : r[0]) + randf_range(-0.015, 0.015);
	} else if (k->mech_root.has(vid)) {
		_root_left = quantile(k->mech_root[vid]);
	}
}

void Mob::cancel_action() {
	_action = String();
	_action_air_t = 0.0;
	_box_damage = 0;
	_pending_shots.clear();
	_pose = String();
	set_pose(N().air);
}

void Mob::run_action(double delta) {
	_action_t += delta;
	if (_action == N().flame) {
		_flame_next -= delta;
		while (_flames_left > 0 && _flame_next <= 0.0) emit_flame();
	}
	if (_action_t >= _action_len) {
		_action = String();
		_box_damage = 0;
		_pose = String();
		set_pose(N().stand);
	}
}

int64_t Mob::relation(const Vector2 &target) const {
	const double dy = double(target.y) - double(body.position.y);
	if (std::abs(dy) < k->level_dy) return 0;
	return dy < 0.0 ? 1 : 2;
}

bool Mob::engaged(const Vector2 &target) {
	if (!_aggro) sense(target);
	return _aggro;
}

Vector2 Mob::view(const Vector2 &target) {
	if (fight != nullptr) return fight->lizard_view(body.position);
	return target;
}

void Mob::sense(const Vector2 &) {
	if (_aggro || _dead) return;
	const Vector2 v = _late;
	if (!finite(v)) return;
	const Vector2 d = v - body.position;
	if (std::abs(double(d.x)) <= double(k->wake_box.x) && std::abs(double(d.y)) <= double(k->wake_box.y)
			&& (!k->wakes_facing.has(vid) || double(d.x) * _facing >= 0.0))
		wake(N().sight);
}

void Mob::wake(const String &cause) {
	if (_aggro && !_woke_by.is_empty()) return;
	_aggro = true;
	_woke_by = cause;
	_wake_in = -1.0;
	if (_template == MECH && cause != N().spawn) _mech_react = quantile(k->mech_wake_react);
	if (cause == N().spawn || group == nullptr) return;
	// get_tree().get_nodes_in_group("egy_enemies"): the fight's mobs in tree order
	for (Mob *n : *group) {
		if (n == this || n->_dead || n->freed || n->_aggro || n->_wake_in >= 0.0) continue;
		if (double(n->body.position.distance_to(body.position)) <= k->neighbour_wake_range)
			n->_wake_in = n->quantile(k->neighbour_wake_delay);
	}
}

double Mob::quantile(const Array &q) {
	const double u = randf();
	const Array q0 = q[0];
	if (u <= double(q0[0])) return q0[1];
	for (int64_t i = 1; i < q.size(); i++) {
		const Array b = q[i];
		if (u <= double(b[0])) {
			const Array a = q[i - 1];
			return lerp(double(a[1]), double(b[1]), (u - double(a[0])) / (double(b[0]) - double(a[0])));
		}
	}
	const Array last = q[q.size() - 1];
	return last[1];
}

void Mob::stand() {
	body.velocity.x = 0.0f;
	if (_pose == N().air && !body.on_floor) return;
	set_pose(N().stand);
}

void Mob::take_off(double delta) {
	if (!body.on_floor) return;
	_leaping = true;
	_pace_dir = 0.0;
	body.velocity.y = real_t(-(v_jump + k->gravity * delta * 0.5));
	body.velocity.x = real_t(_template == MELEE ? _facing * v_run : 0.0);
	set_pose(N().air);
}

void Mob::move(double dir, double speed, const String &pose) {
	if (dir == 0.0) {
		stand();
		return;
	}
	_facing = dir;
	body.velocity.x = real_t(dir * speed);
	set_pose(pose);
}

double Mob::reach(int64_t r) const {
	if (!k->attack_reach.has(vid)) return 300.0;
	return double(Array(k->attack_reach[vid])[r]);
}

bool Mob::blocked(double dir) {
	if (body.on_wall && sgn(body.wall_normal.x) == -dir) return true;
	if (!body.on_floor) return false;
	if (_template == MELEE && solid_ahead(dir)) return false;
	// (_patrol_dir saved and restored around _ground_ahead)
	return !ground_ahead_at(dir);
}

void Mob::pace(const Vector2 &target, double speed, bool cover) {
	_mode = N().pace;
	if (_pace_dir == 0.0) {
		_pace_dir = sgn(double(target.x) - double(body.position.x));
		if (_pace_dir == 0.0) _pace_dir = _facing;
		_pace_past = cover ? randf_range(k->pace_past_open.x, k->pace_past_open.y) : INF;
	}
	const bool wall = body.on_wall && sgn(body.wall_normal.x) == -_pace_dir;
	const double past = (double(body.position.x) - double(target.x)) * _pace_dir;
	bool turn_now = past >= _pace_past || wall;
	if (!turn_now && cover && edge_ahead(_pace_dir)) {
		if (!edge_go(_pace_dir)) {
			if (edge_choice != N().turn) return;
			turn_now = true;
		}
	} else if (!turn_now && !cover && blocked(_pace_dir)) {
		turn_now = true;
	}
	if (turn_now) {
		_pace_dir = -_pace_dir;
		_pace_past = cover ? randf_range(k->pace_past_open.x, k->pace_past_open.y) : INF;
	}
	move(_pace_dir, speed, N().run);
}

// ---- the wall ----------------------------------------------------------------------

void Mob::wall_contact(double ran) {
	if (!body.on_wall || !_action.is_empty() || _drop_from != 0 || _emerge_left > 0.0 || _crouch_for != 0) return;
	const double side = -sgn(body.wall_normal.x);
	if (side == 0.0) return;
	if (!body.on_floor) cling(side);
	else if (ran == side) start_climb(side);
}

void Mob::start_climb(double side) {
	_climb = 1;
	_climb_t = 0.0;
	_climb_up_t = 0.0;
	_wall_side = side;
	_wall_capped = false;
	_facing = side;
	_pace_dir = 0.0;
	_bout = String();
	_leaping = false;
	body.velocity = Vector2();
	wall_clip(k->climb_clip);
}

void Mob::climb_step(double delta) {
	_climb_t += delta;
	switch (_climb) {
		case 1: {
			const bool up = _climb_t >= k->think - 0.001;
			body.velocity = Vector2(real_t(_wall_side * 20.0), real_t(up ? -k->climb_speed : 0.0));
			if (up) _climb_up_t += delta;
			if (!_think_now) return;
			if (_climb_up_t >= k->climb_max - 0.001) let_go(true);
			else if (_climb_up_t > 0.0 && body.on_ceiling) let_go(false);
			else if (_climb_up_t > k->think && !body.on_wall) over_the_top();
			else if (_climb_up_t >= k->climb_min - 0.001 && finite(_late)
					&& double(_late.y) - double(body.position.y) >= k->climb_let_go_below)
				let_go(false);
		} break;
		case 2:
			body.velocity = Vector2(real_t(_wall_side * 20.0), 0.0f);
			if (_climb_t >= k->wall_let_go - 0.001) {
				if (_wall_capped) wall_drop();
				else spring();
			}
			break;
		case 3:
			body.velocity.x = 0.0f;
			if (_climb_t >= k->wall_drop - 0.001) cling(_wall_side);
			break;
	}
}

void Mob::let_go(bool capped) {
	_climb = 2;
	_climb_t = 0.0;
	_wall_capped = capped;
	body.velocity = Vector2();
	wall_clip(k->let_go_clip);
}

void Mob::cling(double side) {
	_leaping = false;
	_climb = 2;
	_climb_t = 0.0;
	_wall_side = side;
	_wall_capped = false;
	_facing = side;
	_pace_dir = 0.0;
	_bout = String();
	body.velocity = Vector2();
	wall_clip(k->let_go_clip);
}

void Mob::wall_drop() {
	_climb = 3;
	_climb_t = 0.0;
	body.velocity = Vector2(0.0f, real_t(k->wall_spring_vy));
	_pose = String();
	set_pose(N().air);
}

void Mob::spring() {
	_climb = 0;
	_facing = -_wall_side;
	_pace_dir = -_wall_side;
	_bout = String();
	_leaping = true;
	body.velocity = Vector2(real_t(-_wall_side * v_run), real_t(k->wall_spring_vy));
	_pose = String();
	set_pose(N().air);
}

void Mob::over_the_top() {
	_climb = 0;
	_leaping = true;
	body.velocity = Vector2(real_t(_wall_side * v_run), real_t(-k->climb_speed));
	_pose = String();
	set_pose(N().air);
}

void Mob::wall_clip(int64_t param) {
	_pose = N().climb;
	play_param(param);
}

// ---- shots -----------------------------------------------------------------------

Vector2 Mob::muzzle(const Vector2 &offset) const {
	return body.position + Vector2(real_t(double(offset.x) * _facing), offset.y);
}

void Mob::fire(const Vector2 &target) {
	face(target);
	const Vector2 aim = target - body.position;
	const double steep = std::atan2(-double(aim.y), std::max(std::abs(double(aim.x)), 0.001)) * (180.0 / PI_D);
	int64_t param = 3;
	if (steep > k->aim_diagonal_deg) param = 2;
	else if (steep < -k->aim_diagonal_deg) param = 4;
	double tilt = 0.0;
	if (param == 2) tilt = -PI_D * 0.25;
	else if (param == 4) tilt = PI_D * 0.25;
	const double snapped = (_facing > 0.0 ? 0.0 : PI_D) + tilt * _facing;
	Array level;
	if (k->muzzle.has(vid)) level = k->muzzle[vid];
	else level.append(Vector2(14.5f, -30.5f));
	const Vector2 from = muzzle(level[std::min<int64_t>(std::max<int64_t>(param - 2, 0), level.size() - 1)]);
	const bool normal = fight != nullptr && fight->normal();
	// Vector2.from_angle(real_t): cos and sin of the angle as a float
	auto from_angle = [](double a) {
		const float f = float(a);
		return Vector2(std::cos(f), std::sin(f));
	};
	const Consts &c = *k;
	if (vid == N().scavengergunman) {
		begin(N().shoot, param, 1.056);
		const int64_t kind = c.kind("SGMBULLET");
		shot(kind, from, from_angle(snapped) * real_t(c.shot_speed(kind, normal)));
	} else if (vid == N().scavengercommando) {
		if (randf() < c.commando_throw_chance) {
			begin(N().throw_, 27, 1.386);
			shot(c.kind("GRENADE"), muzzle(c.grenade_muzzle), Vector2(real_t(_facing * c.proj("GRENADE_VX")), real_t(c.proj("GRENADE_VY"))));
		} else {
			begin(N().shoot, param, 1.056);
			const int64_t kind = c.kind("SGMBULLET");
			shot(kind, from, from_angle(snapped) * real_t(c.shot_speed(kind, normal)));
		}
	} else if (vid == N().scavengermissiler) {
		begin(N().shoot, param, 1.056);
		shot(c.kind("SMISSILE"), from, from_angle(snapped) * real_t(c.proj("SMISSILE_SLOW")));
	} else if (vid == N().scavengershotgunner) {
		begin(N().shoot, param, 1.056);
		const Dictionary frames = c.shot_frame.get(vid, Dictionary());
		const int64_t frame = int64_t(frames[param == 2 ? N().shoot_up : N().shoot]);
		const int64_t n = int64_t(c.shotgun_pellets[int64_t(_rng->randi()) % c.shotgun_pellets.size()]);
		const int64_t kind = c.kind("SSHOT");
		for (int64_t i = 0; i < n; i++) {
			const double a = snapped + double(_rng->randi_range(int32_t(-c.shotgun_spread), int32_t(c.shotgun_spread))) * (PI_D / 180.0);
			shot(kind, from, from_angle(a) * real_t(c.shot_speed(kind, normal)), frame);
		}
	} else if (vid == N().rpgscavenger) {
		if (randf() < c.rpg_rocket_chance) {
			begin(N().shoot, 2, 1.584);
			shot(c.kind("RPG"), muzzle(c.rpg_muzzle), Vector2(real_t(_facing * c.proj("RPG_SPEED")), 0.0f));
		} else {
			begin(N().throw_, 27, 2.112);
			shot(c.kind("NGRENADE"), muzzle(c.ngrenade_muzzle), Vector2(real_t(_facing * c.proj("NGRENADE_VX")), real_t(c.proj("NGRENADE_VY"))));
		}
	}
}

void Mob::shot(int64_t kind, const Vector2 &from_centre, const Vector2 &vel, int64_t frame) {
	if (frame < 0) {
		const Dictionary frames = k->shot_frame.get(vid, Dictionary());
		frame = int64_t(frames.get(_action, 0));
	}
	if (frame <= 0) {
		emit_shot(kind, from_centre, vel);
		return;
	}
	Pending p;
	p.t = double(frame) * k->frame;
	p.kind = kind;
	p.rel = from_centre - body.position;
	p.vel = vel;
	_pending_shots.push_back(p);
}

void Mob::emit_shot(int64_t kind, const Vector2 &from_centre, const Vector2 &vel) {
	if (fight == nullptr) return;
	ShotOut s;
	s.kind = kind;
	s.centre = from_centre;
	s.vel = vel;
	fight->shot(s, *this);
}

void Mob::step_pending_shots(double delta) {
	if (_pending_shots.empty()) return;
	if (_action.is_empty()) {
		_pending_shots.clear();
		return;
	}
	// "for shot in _pending_shots.duplicate()": each counted down once, in
	// order; those whose frame has come leave on this think tick
	for (size_t i = 0; i < _pending_shots.size();) {
		Pending &p = _pending_shots[i];
		p.t -= delta;
		if (p.t <= 0.0 && _think_now) {
			const Pending f = p;
			_pending_shots.erase(_pending_shots.begin() + i);
			emit_shot(f.kind, body.position + f.rel, f.vel);
		} else {
			i++;
		}
	}
}

// ---- the machines ------------------------------------------------------------------

// EgyFsm.think
void Mob::fsm_think(Fsm &f, double dt) {
	f.time_in_state += dt;
	if (f.sleep_left > 0.0) {
		f.sleep_left -= dt;
		// "a whole number of ticks must not leave a float crumb behind"
		if (f.sleep_left > 1e-6) return;
		f.sleep_left = 0.0;
	}
	dispatch(f, dt);
}

// _owner.call(_prefix + state, dt) where the method exists
void Mob::dispatch(Fsm &f, double dt) {
	const Names &n = N();
	const String &st = f.state;
	if (f.prefix == n.p_atk) {
		if (st == n.ready) atk_ready(dt);
		else if (st == n.windup) atk_windup(dt);
		else if (st == n.rooted) atk_rooted(dt);
	} else if (f.prefix == n.p_cover) {
		if (st == n.idle) cover_idle(dt);
		else if (st == n.awaken) cover_awaken(dt);
		else if (st == n.engaged) cover_engaged(dt);
		else if (st == n.climb) cover_climb(dt);
		else if (st == n.crouch) cover_crouch(dt);
		else if (st == n.cover) cover_cover(dt);
	} else if (f.prefix == n.p_melee) {
		if (st == n.idle) melee_idle(dt);
		else if (st == n.stand) melee_stand(dt);
		else if (st == n.step) melee_step(dt);
		else if (st == n.chase) melee_chase(dt);
	} else if (f.prefix == n.p_patrol) {
		if (st == n.idle) patrol_idle(dt);
		else if (st == n.awaken) patrol_awaken(dt);
		else if (st == n.away) patrol_away(dt);
		else if (st == n.stand) patrol_stand(dt);
		else if (st == n.mech) patrol_mech(dt);
	}
}

void Mob::think() {
	edge_t -= k->think;
	const bool was_standing = bay >= 0 && !_spawn_stood && _spawn_stand >= 0.0;
	if (spawn_standing()) {
		body.velocity.x = 0.0f;
		if (_spawn_stand >= 0.0) stand();
		return;
	}
	if (was_standing && _spawn_stood) {
		fsm_think(_mov, k->think);
		return;
	}
	fsm_think(_atk, k->think);
	if (!_action.is_empty()) return;
	if (_root_left > 0.0 || !_atk.is_in(N().ready)) {
		body.velocity.x = 0.0f;
		set_pose(body.on_floor ? N().stand : N().air);
		return;
	}
	fsm_think(_mov, k->think);
	if (bay >= 0 && _spawn_stand < 0.0 && !_spawn_stood) {
		body.velocity.x = 0.0f;
		set_pose(N().air);
	}
}

void Mob::landed() {
	if (_template == MELEE && _aggro) {
		stand();
		_mov.go(N().stand, randf_range(k->melee_pause.x, k->melee_pause.y));
	}
}

// --- the attack machine

void Mob::atk_ready(double) {
	if (!_aggro || !k->attack_chance.has(vid) || _cooldown > 0.0) return;
	if (!body.on_floor || _leaping || _climb != 0 || _crouch_for != 0 || _drop_from != 0 || _emerge_left > 0.0 || _jump_in >= 0.0) return;
	if (_mov.is_in(N().idle) || _mov.is_in(N().crouch)) return;
	const Vector2 t = _late;
	if (!finite(t)) return;
	const double p = attack_chance(t);
	if (p <= 0.0 || randf() >= p) return;
	start_attack(t);
	if (!_action.is_empty()) _atk.go(N().windup);
}

void Mob::atk_windup(double dt) {
	if (_action.is_empty()) {
		_atk.go(N().rooted);
		atk_rooted(dt);
	}
}

void Mob::atk_rooted(double) {
	if (_root_left > 0.0) return;
	_atk.go(N().ready);
	if (_template == MELEE && _aggro) _mov.go(N().step);
}

double Mob::attack_chance(const Vector2 &t) const {
	const Array rows = k->attack_chance.get(vid, Array());
	if (rows.is_empty()) return 0.0;
	const double dy = double(t.y) - double(body.position.y);
	if (k->attack_front_only.has(vid) && (double(t.x) - double(body.position.x)) * _facing <= 0.0) return 0.0;
	if (k->attack_band.has(vid)) {
		const Vector2 band = k->attack_band[vid];
		if (dy < double(band.x) || dy >= double(band.y)) return 0.0;
	}
	Array row;
	if (std::abs(dy) < k->level_dy) {
		row = rows[0];
	} else if (dy < 0.0) {
		if (-dy > k->attack_chance_up) return 0.0;
		row = rows[1];
	} else {
		if (dy > k->attack_chance_down) return 0.0;
		row = rows[2];
	}
	if (row.is_empty()) return 0.0;
	const double adx = std::abs(double(t.x) - double(body.position.x));
	int64_t i = 0;
	for (int64_t j = 0; j < k->attack_chance_dx.size(); j++)
		if (adx >= double(k->attack_chance_dx[j])) i = j;
	return double(row[std::min<int64_t>(i, row.size() - 1)]) / 100.0;
}

void Mob::start_attack(const Vector2 &t) {
	body.velocity.x = 0.0f;
	face(t);
	switch (_template) {
		case SHOOTER:
			fire(t);
			break;
		case MELEE: {
			const double adx = std::abs(double(t.x) - double(body.position.x));
			const double tail_chance = adx >= k->tail_from ? k->tail_far_chance : k->tail_near_chance;
			if (randf() < tail_chance) begin(N().tail, 22, 1.584, k->tail_damage);
			else begin(N().punch, 17, 0.858, k->punch_damage);
		} break;
		case PATROL:
			begin(N().tail, 22, 1.584, k->tail_damage);
			break;
		default:
			break;
	}
}

// --- the cover machine

void Mob::cover_idle(double) {
	stand();
	if (!_aggro) return;
	if (_woke_by.is_empty()) _woke_by = N().spawn;
	_awaken_len = quantile(_woke_by == N().spawn ? k->awaken_walk_spawned : k->awaken_walk_placed);
	_mov.go(N().awaken);
}

void Mob::cover_awaken(double dt) {
	if (!body.on_floor) {
		_mov.time_in_state = 0.0;
		return;
	}
	if (_mov.time_in_state >= _awaken_len) {
		_mov.go(N().engaged);
		cover_engaged(dt);
		return;
	}
	walk_toward_late();
}

void Mob::walk_toward_late(bool keep) {
	const Vector2 t = _late;
	if (!finite(t) || !body.on_floor) return;
	double dir = toward_now(double(t.x) - double(body.position.x));
	if (keep) {
		if (_walk_dir == 0.0 || _mov.time_in_state <= k->think + 0.0001) _walk_dir = dir;
		dir = _walk_dir;
	}
	if (wall_ahead(dir)) {
		face(t);
		stand();
		return;
	}
	move(dir, v_walk, N().walk);
}

void Mob::cover_engaged(double dt) {
	const Vector2 t = _late;
	if (!finite(t)) {
		stand();
		return;
	}
	if (!body.on_floor) {
		set_pose(N().air);
		return;
	}
	const int64_t r = relation(t);
	const double dx = double(t.x) - double(body.position.x);
	const double adx = std::abs(dx);
	if (r != _bout_rel) {
		_bout = String();
		if (r != 1) _pace_dir = 0.0;
	}
	_bout_rel = r;
	const bool standing = std::abs(double(body.velocity.x)) < 1.0;
	const double ship_p = double(Array(k->ship_crouch[r])[standing ? 1 : 0]);
	if (randf() < ship_p && on_ship_ledge()) {
		stand();
		set_pose(N().crouch);
		_mov.go(N().crouch, randf_range(k->ship_crouch_hold.x, k->ship_crouch_hold.y));
		return;
	}
	if (standing && randf() < double(Array(k->cover_crouch[r])[adx > k->far_idle ? 1 : 0]) && on_solid()) {
		stand();
		set_pose(N().crouch);
		_mov.go(N().cover, quantile(k->cover_crouch_hold));
		return;
	}
	if (r == 0) cover_chase(dx);
	else if (r == 1) cover_above(t);
	else cover_below(dt, t);
}

void Mob::cover_chase(double dx) {
	_pace_dir = 0.0;
	const double dir = dx != 0.0 ? sgn(dx) : _facing;
	if (std::abs(dx) < k->chase_close || randf() < k->chase_blink) {
		face(body.position + Vector2(real_t(dx), 0.0f));
		stand();
		return;
	}
	if (wall_ahead(dir)) {
		face(body.position + Vector2(real_t(dx), 0.0f));
		stand();
		return;
	}
	if (edge_ahead(dir) && !edge_go(dir)) {
		if (edge_choice == N().turn) move(-dir, v_run, N().run);
		return;
	}
	move(dir, v_run, N().run);
}

void Mob::cover_above(const Vector2 &t) {
	if (ledge_overhead()) {
		const bool standing = std::abs(double(body.velocity.x)) < 1.0;
		if (randf() < (standing ? k->climb_jump_standing : k->climb_jump_moving)) {
			climb_up();
			return;
		}
		if (randf() < k->climb_stop) {
			_climb_wait = randf_range(k->climb_wait.x, k->climb_wait.y);
			face(t);
			stand();
			_mov.go(N().climb);
			return;
		}
	}
	pace(t, v_run, true);
}

void Mob::climb_up() {
	if (!body.on_floor) return;
	stand();
	take_off(_frame_dt);
}

void Mob::cover_climb(double) {
	const Vector2 t = _late;
	if (!body.on_floor || !finite(t) || relation(t) != 1 || !ledge_overhead() || _mov.time_in_state >= _climb_wait) {
		_mov.go(N().engaged);
		return;
	}
	face(t);
	stand();
	if (randf() < k->climb_jump_standing) {
		climb_up();
		_mov.go(N().engaged);
	}
}

void Mob::cover_below(double dt, const Vector2 &t) {
	if (std::abs(double(t.x) - double(body.position.x)) > k->far_idle) {
		_bout = String();
		face(t);
		stand();
		return;
	}
	below_bouts(dt, t);
}

void Mob::cover_crouch(double) {
	_mov.go(N().engaged);
	if (!body.on_floor) {
		set_pose(N().air);
		return;
	}
	set_pose(N().stand);
	const Vector2 t = _late;
	if (!finite(t)) return;
	const double dir = toward_now(double(t.x) - double(body.position.x));
	_bout = N().run_p;
	_bout_rel = relation(t);
	_bout_left = bout_length(0.4);
	_bout_toward = dir;
	_pace_dir = dir;
	_pace_past = randf_range(k->pace_past_open.x, k->pace_past_open.y);
	move(dir, v_run, N().run);
}

void Mob::cover_cover(double) {
	set_pose(N().stand);
	_mov.go(N().engaged);
}

// --- the melee machine

void Mob::melee_idle(double) {
	stand();
	if (!_aggro) return;
	if (_woke_by.is_empty()) _woke_by = N().spawn;
	_mov.go(N().step);
}

void Mob::melee_stand(double dt) {
	_mov.go(N().step);
	melee_step(dt);
}

void Mob::melee_step(double dt) {
	if (_mov.time_in_state >= 0.10) {
		_mov.go(N().chase);
		melee_chase(dt);
		return;
	}
	walk_toward_late();
}

void Mob::melee_chase(double dt) {
	const Vector2 t = finite(_late) ? _late : _live;
	if (!finite(t)) {
		stand();
		return;
	}
	if (leap_at_airborne(dt, finite(_live) ? _live : t)) return;
	if (!body.on_floor) {
		set_pose(N().air);
		return;
	}
	const int64_t r = relation(t);
	const double dx = double(t.x) - double(body.position.x);
	const double adx = std::abs(dx);
	if (r == 0) {
		_pace_dir = 0.0;
		if (adx <= k->melee_close) {
			_bout = String();
			face(t);
			stand();
			return;
		}
		const Array bands = k->level_bouts[int64_t(MELEE)];
		if (adx < double(Array(bands[0])[0])) {
			_bout = String();
			move(sgn(dx), v_run, N().run);
			return;
		}
		if (_bout_rel != 0) _bout = String();
		_bout_rel = 0;
		level_bouts(dt, t);
		return;
	}
	if (r == 2 && adx > k->far_idle) {
		_bout = String();
		face(t);
		stand();
		return;
	}
	if (r == 2) {
		if (_bout_rel != 2) _bout = String();
		_bout_rel = 2;
		below_bouts(dt, t);
		return;
	}
	_bout = String();
	_bout_rel = r;
	pace(t, v_run);
}

// --- the patrolling machine

void Mob::patrol_idle(double) {
	stand();
	if (!_aggro) return;
	if (_woke_by.is_empty()) _woke_by = N().spawn;
	_awaken_len = quantile(k->awaken_walk_engineer);
	_mov.go(N().awaken);
}

void Mob::patrol_awaken(double dt) {
	if (!body.on_floor) {
		_mov.time_in_state = 0.0;
		return;
	}
	if (_mov.time_in_state >= _awaken_len) {
		_patrol_len = quantile(k->engineer_walk);
		_mov.go(N().away);
		patrol_away(dt);
		return;
	}
	walk_toward_late();
}

void Mob::patrol_away(double) {
	const Vector2 t = _late;
	if (!finite(t)) {
		stand();
		return;
	}
	double toward = sgn(double(t.x) - double(body.position.x));
	if (toward == 0.0) toward = _facing;
	const double away = -toward;
	if (!body.on_floor) {
		body.velocity.x = 0.0f;
		return;
	}
	if (_mov.time_in_state >= _patrol_len || wall_ahead(away) || edge_ahead(away)) {
		face(t);
		stand();
		const bool far = std::abs(double(t.x) - double(body.position.x)) > k->engineer_far;
		_mov.go(N().stand, quantile(k->engineer_stand) * (far ? 3.0 : 1.0));
		return;
	}
	_facing = toward;
	body.velocity.x = real_t(away * v_walk);
	set_pose(N().walk);
}

void Mob::patrol_stand(double dt) {
	if (finite(_late)) face(_late);
	_patrol_len = quantile(k->engineer_walk);
	_mov.go(N().away);
	patrol_away(dt);
}

void Mob::patrol_mech(double dt) { mech(dt, finite(_late) ? _late : _live); }

// --- bouts

namespace {
// the band's table: the last band whose lower edge adx reaches
Dictionary band_table(const Array &bands, double adx) {
	Dictionary table = Array(bands[0])[1];
	for (int64_t i = 0; i < bands.size(); i++) {
		const Array b = bands[i];
		if (adx >= double(b[0])) table = b[1];
	}
	return table;
}
} // namespace

void Mob::level_bouts(double delta, const Vector2 &target) {
	const double dx = double(target.x) - double(body.position.x);
	const double adx = std::abs(dx);
	const Dictionary table = band_table(k->level_bouts[int64_t(_template)], adx);
	if (_bout.is_empty() || !table.has(_bout)) {
		_bout = _template == SHOOTER ? N().run_p : N().pause;
		_bout_left = bout_seconds(_bout, double(Array(table[_bout])[0]));
		_bout_toward = toward_now(dx);
	}
	_bout_left -= delta;
	if (_bout_left <= 0.0) {
		const Dictionary follow = Array(table[_bout])[1];
		double r = randf();
		const Array keys = follow.keys();
		String pick = keys[0];
		for (int64_t i = 0; i < keys.size(); i++) {
			r -= double(follow[keys[i]]);
			if (r <= 0.0) {
				pick = keys[i];
				break;
			}
		}
		_bout = table.has(pick) ? pick : N().pause;
		_bout_left = bout_seconds(_bout, double(Array(table[_bout])[0]));
		_bout_toward = toward_now(dx);
	}
	const double toward = _bout_toward;
	if (_bout == N().run_p) {
		move(toward, v_run, N().run);
	} else if (_bout == N().walk_p) {
		move(toward, v_walk, N().walk);
	} else if (_bout == N().run_m || _bout == N().walk_m) {
		if (blocked(-toward)) {
			_bout_left = 0.0;
			face(target);
			stand();
		} else {
			const bool run = _bout == N().run_m;
			move(-toward, run ? v_run : v_walk, run ? N().run : N().walk);
		}
	} else {
		face(target);
		stand();
	}
}

void Mob::below_bouts(double delta, const Vector2 &target) {
	const double dx = double(target.x) - double(body.position.x);
	const double adx = std::abs(dx);
	const Dictionary table = band_table(k->below_bouts[int64_t(_template)], adx);
	if (_bout.is_empty() || !table.has(_bout)) {
		_bout = N().pause;
		_bout_left = bout_seconds(_bout, double(Array(table[_bout])[0]));
		_bout_toward = toward_now(dx);
	}
	_bout_left -= delta;
	if (_bout_left <= 0.0) {
		const Dictionary follow = Array(table[_bout])[1];
		double r = randf();
		const Array keys = follow.keys();
		String pick = keys[0];
		for (int64_t i = 0; i < keys.size(); i++) {
			r -= double(follow[keys[i]]);
			if (r <= 0.0) {
				pick = keys[i];
				break;
			}
		}
		_bout = table.has(pick) ? pick : N().pause;
		_bout_left = bout_seconds(_bout, double(Array(table[_bout])[0]));
		_bout_toward = toward_now(dx);
	}
	if (_template != MELEE && on_ship_ledge()) {
		ride(target);
		return;
	}
	const double toward = _bout_toward;
	const double dir = _bout.ends_with("+") ? toward : -toward;
	if (_bout == N().pause || (body.on_wall && sgn(body.wall_normal.x) == -dir)) {
		face(target);
		stand();
		return;
	}
	const bool run = _bout.begins_with("run");
	move(dir, run ? v_run : v_walk, run ? N().run : N().walk);
}

void Mob::ride(const Vector2 &target) {
	if (_pace_dir == 0.0) _pace_dir = toward_now(double(target.x) - double(body.position.x));
	if (_bout == N().pause) {
		stand();
		return;
	}
	if (wall_ahead(_pace_dir)) {
		_pace_dir = -_pace_dir;
	} else if (edge_ahead(_pace_dir) && !edge_go(_pace_dir)) {
		if (edge_choice != N().turn) return;
		_pace_dir = -_pace_dir;
	}
	const bool run = _bout.begins_with("run");
	move(_pace_dir, run ? v_run : v_walk, run ? N().run : N().walk);
}

bool Mob::leap_at_airborne(double delta, const Vector2 &target) {
	const bool airborne = fight != nullptr && fight->target_airborne(body.position);
	if (!airborne || double(target.y) - double(body.position.y) > k->melee_leap_below) {
		_target_air = 0.0;
		_leap_after = -1.0;
		return false;
	}
	if (_leap_after < 0.0) _leap_after = leap_delay();
	_target_air += delta;
	const double dx = double(target.x) - double(body.position.x);
	const bool running = std::abs(double(body.velocity.x)) > v_walk + 1.0 && _action.is_empty() && _climb == 0 && body.on_floor;
	if (_target_air < _leap_after || !running || std::abs(dx) <= k->melee_close) return false;
	_leap_after = INF;
	_facing = std::abs(dx) > 2.0 ? sgn(dx) : _facing;
	_leaping = true;
	_pace_dir = 0.0;
	_bout = String();
	body.velocity = Vector2(real_t(_facing * v_run), real_t(-(k->melee_leap_vy + k->gravity * delta * 0.5)));
	set_pose(N().air);
	return true;
}

double Mob::leap_delay() { return quantile(k->melee_leap_delay); }

double Mob::bout_length(double mean) { return -mean * std::log(std::max(1.0 - randf(), 0.0001)); }

double Mob::toward_now(double dx) const { return std::abs(dx) > 2.0 ? sgn(dx) : _facing; }

double Mob::bout_seconds(const String &bout, double mean) {
	if (_template == MELEE && bout == N().pause) return randf_range(k->melee_pause.x, k->melee_pause.y);
	return bout_length(mean);
}

// --- the probes

bool Mob::ray_hits(const Vector2 &from, const Vector2 &to, uint32_t mask) const {
	if (space == nullptr) return false;
	Vector2 pos, normal;
	return space->intersect_ray(from, to, mask, std::set<int64_t>(), false, &pos, &normal) >= 0;
}

bool Mob::ground_at(double off) const {
	if (space == nullptr) return true;
	const Vector2 probe = body.position + Vector2(real_t(off), -8.0f);
	return ray_hits(probe, probe + Vector2(0.0f, 30.0f), 0b11);
}

bool Mob::ground_ahead_at(double dir) const { return ground_at(dir * (double(_size.x) * 0.5 + 4.0)); }

bool Mob::solid_ahead(double dir) const {
	if (space == nullptr) return false;
	const Vector2 from = body.position - Vector2(0.0f, real_t(double(_size.y) * 0.5));
	return ray_hits(from, from + Vector2(real_t(dir * (double(_size.x) * 0.5 + 6.0)), 0.0f), 0b01);
}

bool Mob::wall_ahead(double dir) const { return body.on_wall && sgn(body.wall_normal.x) == -dir; }

bool Mob::edge_ahead(double dir) const { return body.on_floor && !ground_ahead_at(dir); }

bool Mob::edge_go(double dir) {
	if (edge_dir != dir || edge_t <= 0.0) {
		const double r = randf();
		String c = N().stop;
		if (r < k->edge_turn) c = N().turn;
		else if (r < k->edge_turn + k->edge_off) c = N().off;
		else if (r < k->edge_turn + k->edge_off + k->edge_jump) c = N().jump;
		edge_dir = dir;
		edge_choice = c;
		edge_t = c == N().off ? 0.6 : k->think * 1.5;
	}
	if (edge_choice == N().off) return true;
	if (edge_choice == N().jump) {
		edge_choice = N().stop;
		take_off(_frame_dt);
		return false;
	}
	if (edge_choice == N().turn) return false;
	face(finite(_late) ? _late : body.position + Vector2(real_t(dir), 0.0f));
	stand();
	return false;
}

bool Mob::ledge_overhead() const {
	if (space == nullptr) return false;
	const double top = double(k->climb_reach.y) - double(k->ledge_size.y);
	const Vector2 size(_size.x, real_t(std::max(top - double(k->climb_reach.x), 1.0)));
	// RectangleShape2D.size = size: the shape's data is size * 0.5
	const Vector2 origin = body.position - Vector2(0.0f, real_t((top + double(k->climb_reach.x)) * 0.5));
	return space->intersect_shape(egyphys::Shape::rectangle(size * 0.5f), origin, Vector2(), 0.0f, 0b10, std::set<int64_t>(), 1) > 0;
}

bool Mob::on_ship_ledge() const {
	if (fight == nullptr || !body.on_floor) return false;
	if (!fight->has_ship()) return false;
	const Vector2 half(real_t(double(_size.x) * 0.5 - 1.0), 0.0f);
	return fight->ledge_under(body.position) != 0 || fight->ledge_under(body.position - half) != 0
			|| fight->ledge_under(body.position + half) != 0;
}

bool Mob::on_solid() const {
	if (!body.on_floor) return false;
	if (space == nullptr) return false;
	return ray_hits(body.position + Vector2(0.0f, -2.0f), body.position + Vector2(0.0f, 6.0f), 0b01);
}

// ---- the mechs ------------------------------------------------------------------------

void Mob::mech(double delta, const Vector2 &target) {
	if (!_aggro || !finite(target)) {
		stand();
		return;
	}
	const double dx = double(target.x) - double(body.position.x);
	const double dy = double(target.y) - double(body.position.y);
	const double adx = std::abs(dx);
	if (_provoke_in >= 0.0) {
		_provoke_in -= delta;
		if (_provoke_in <= 0.0001) {
			_mech_react = -1.0;
			turn(0.0);
			if (_cooldown <= 0.0 && body.on_floor && in_drill_reach(adx, dy)) {
				begin_drill(target);
				return;
			}
			mech_cycle(delta, target, dx, adx);
			return;
		}
	}
	if (_mech_react >= 0.0) {
		_mech_react -= delta;
		stand();
		return;
	}
	if (_provoked) {
		mech_cycle(delta, target, dx, adx);
		return;
	}
	if (_flame_in >= 0.0) {
		_flame_in -= delta;
		if (_flame_in <= 0.0001) {
			_flame_in = -1.0;
			begin_flames(target);
			return;
		}
	}
	if (_cooldown <= 0.0 && body.on_floor) {
		if (in_drill_reach(adx, dy)) {
			if (_drill_react < 0.0) _drill_react = quantile(k->mech_drill_react);
			_drill_react -= delta;
			if (_drill_react < 0.0) {
				begin_drill(target);
				return;
			}
		} else {
			_drill_react = -1.0;
		}
	}
	if (_mode == N().mech_stand) {
		_mode_t -= delta;
		if (_mode_t > 0.0) {
			stand();
			return;
		}
		_mode = String();
	}
	if (_mode != N().mech_walk) {
		_mode = N().mech_walk;
		_mode_t = k->mech_walk;
	} else {
		_mode_t -= delta;
		if (_mode_t <= 0.0) {
			_mode_t = k->mech_walk;
			if (vid == N().eloader && _cooldown <= 0.0 && body.on_floor && eloader_flames_at(dx, dy)) {
				_mode = N().mech_stand;
				_mode_t = k->mech_stand;
				_flame_in = k->eloader_flame_after;
				stand();
				return;
			}
		}
	}
	mech_walk(dx, adx);
}

void Mob::mech_cycle(double delta, const Vector2 &target, double dx, double adx) {
	if (_mode == N().mech_crouch) {
		if (!body.on_floor) {
			_mode = N().mech_walk;
			_mode_t = 0.0;
			body.velocity.x = 0.0f;
			return;
		}
		if (_age - _crouch_at < k->mech_dash_after - 0.001) {
			set_pose(N().stand);
			body.velocity.x = real_t(_facing * k->mech_dash_creep);
			return;
		}
		_mode = N().mech_dash;
		_dash_stop = false;
	}
	if (_mode == N().mech_dash) {
		if (mech_dash(target)) return;
	}
	if (_mode != N().mech_walk) {
		_mode = N().mech_walk;
		_mode_t = k->mech_walk;
	} else {
		_mode_t -= delta;
		if (_mode_t <= 0.0) {
			if (body.on_floor) {
				crouch();
				return;
			}
			_mode_t = 0.0;
		}
	}
	mech_walk(dx, adx);
}

void Mob::crouch() {
	body.velocity.x = 0.0f;
	_mode = N().mech_crouch;
	_crouch_at = _age;
	_dash_stop = false;
	_action = N().crouch;
	_action_t = 0.0;
	_action_air_t = 0.0;
	_action_len = k->mech_crouch_clip;
	_box_damage = 0;
	play_param(k->mech_crouch_param);
}

bool Mob::mech_dash(const Vector2 &target) {
	const double dir = _facing;
	if (!body.on_floor) {
		_dash_stop = false;
		body.velocity.x = 0.0f;
		_mode = N().mech_walk;
		_mode_t = k->mech_walk;
		return true;
	}
	if (_dash_stop) {
		_dash_stop = false;
		_mode = N().mech_walk;
		_mode_t = k->mech_walk;
		return false;
	}
	if (wall_ahead(dir) || !ground_at(dir * k->mech_dash_edge)) {
		_facing = -dir;
		crouch();
		return true;
	}
	if ((double(target.x) - double(body.position.x)) * dir < k->mech_dash_pass) _dash_stop = true;
	body.velocity.x = real_t(dir * double(dir < 0.0 ? k->mech_dash_speed.x : k->mech_dash_speed.y));
	set_pose(N().run);
	return true;
}

void Mob::mech_walk(double dx, double adx) {
	const double dir = sgn(dx);
	if (dir != 0.0 && adx > k->drill_reach * 0.5 && !blocked(dir)) move(dir, v_walk, N().walk);
	else stand();
}

bool Mob::in_drill_reach(double adx, double dy) const {
	return vid == N().scavengerloader && adx <= k->drill_reach && dy >= -k->drill_up && dy <= k->drill_down;
}

void Mob::begin_drill(const Vector2 &target) {
	face(target);
	begin(N().drill, 22, 1.848);
	after_attack();
}

void Mob::turn(double after) {
	_provoke_in = -1.0;
	_provoked = true;
	_root_left = after;
	_mode = N().mech_walk;
	_mode_t = 0.0;
}

void Mob::after_attack() {
	_attack_end = _age + _action_len + double(k->mech_turn_after.get(_action, 0.0));
	_mode = N().mech_walk;
	_mode_t = k->mech_walk;
	if (_provoked || _provoke_in >= 0.0) turn(_attack_end - _age);
}

bool Mob::eloader_flames_at(double dx, double dy) const {
	return !_hurt && dx * _facing > 0.0 && std::abs(dx) <= double(k->eloader_sight.x) && std::abs(dy) <= double(k->eloader_sight.y);
}

void Mob::begin_flames(const Vector2 &target) {
	const bool above = double(target.y) < double(body.position.y) - k->flame_lob_above;
	begin(N().flame, above ? 32 : 12, above ? 3.2 : 2.574);
	after_attack();
	_flames_left = k->flame_count;
	_flame_gap_i = 0;
	_flame_next = above ? k->flame_lob_at : k->flame_launch_at;
	_flame_dir = above ? Vector2(real_t(_facing), -1.0f).normalized() : Vector2(real_t(_facing), 0.0f);
}

void Mob::emit_flame() {
	const bool lob = _flame_dir.y < 0.0f;
	const Array &origins = lob ? k->flame_lob_origins : k->flame_launch_origins;
	const int64_t i = std::min<int64_t>(std::max<int64_t>(k->flame_count - _flames_left, 0), origins.size() - 1);
	const int64_t kind = k->kind("FLAME");
	shot(kind, muzzle(origins[i]), _flame_dir * real_t(k->shot_speed(kind, fight != nullptr && fight->normal())));
	_flames_left -= 1;
	_flame_next += double(k->flame_gaps[_flame_gap_i % k->flame_gaps.size()]);
	_flame_gap_i += 1;
}

// ---- the bomb rover ---------------------------------------------------------------------

void Mob::rover(double) {
	if (!_armed && _age >= _armed_at && body.on_floor) {
		_armed = true;
		if (hurtbox) hurtbox_on = true;
		art.set_animation(N().armed_vid);
		art.play_state_index(0, true);
		readout_visible = true;
	}
	const bool standing = spawn_standing();
	body.velocity.x = real_t(_armed && !standing ? _patrol_dir * v_walk : 0.0);
	_facing = _patrol_dir;
}

void Mob::rover_explode() {
	if (fight != nullptr) {
		ShotOut s;
		s.kind = k->kind("BOMBROVERX");
		s.centre = centre();
		s.vel = Vector2();
		fight->shot(s, *this);
		fight->sfx(N().bombroverdeath, *this);
	}
	die();
}

// ---- the touch -------------------------------------------------------------------------

void Mob::touch_player() {
	if (fight == nullptr) return;
	if (_template == ROVER && !_armed) return;
	Rect2 area = body_rect();
	if (art.clip != nullptr && art.clip->hit_reach.has_area()) {
		const Rect2 reach_r = art.clip->hit_reach;
		area = area.merge(Rect2(body.position + reach_r.position, reach_r.size));
	}
	if (!fight->anyone_touching(area, body.position)) return;
	touch_hit();
}

void Mob::touch_hit() {
	const std::vector<Rect2> boxes = authored_boxes();
	if (!boxes.empty()) {
		const int64_t dmg = _box_damage > 0 ? _box_damage : v_contact;
		for (const Rect2 &box : boxes)
			if (fight->hurt_player_in(box, dmg, centre(), *this)) return;
		return;
	}
	fight->hurt_player_in(body_rect(), v_contact, centre(), *this);
}

std::vector<Mob::HurtBox> Mob::net_hurt_boxes() const {
	std::vector<HurtBox> out;
	if (fight == nullptr) return out;
	if (_dead || _dying_left >= 0.0 || _emerge_left > 0.0) return out;
	if (_template == ROVER && !_armed) return out;
	if (fight->victory() && k->victory_immune) return out;
	const Vector2 origin = fight->origin();
	const std::vector<Rect2> boxes = authored_boxes();
	if (!boxes.empty()) {
		const int64_t dmg = _box_damage > 0 ? _box_damage : v_contact;
		for (const Rect2 &box : boxes) out.push_back({ Rect2(box.position + origin, box.size), dmg });
		return out;
	}
	const Rect2 b = body_rect();
	out.push_back({ Rect2(b.position + origin, b.size), v_contact });
	return out;
}

void Mob::net_hurt_on_body(int64_t *damage, int64_t *hitboxdamage) const {
	if (net_hurt_boxes().empty()) {
		*damage = 0;
		*hitboxdamage = 0;
		return;
	}
	const int64_t contact = std::max<int64_t>(0, v_contact);
	*damage = contact;
	*hitboxdamage = _box_damage > 0 ? _box_damage : contact;
}

std::vector<Rect2> Mob::authored_boxes() const {
	std::vector<Rect2> out;
	const State *st = art.current_state();
	if (st == nullptr) return out;
	const int64_t t_ms = art.current_time_ms();
	for (const Box &box : st->boxes) {
		if (!box.is_hit() || !box.active_at(t_ms)) continue;
		Rect2 r = box.logical_rect();
		if (_facing < 0.0) r.position.x = -(r.position.x + r.size.x);
		out.push_back(Rect2(body.position + r.position, r.size));
	}
	return out;
}

// ---- the art ---------------------------------------------------------------------------

void Mob::set_pose(const String &p) {
	if (!_action.is_empty() && p != N().air) return;
	if (p == _pose && art.current_state() != nullptr) return;
	const int64_t from = int64_t(k->pose_flags.get(_pose, -1));
	_pose = p;
	_trans_left = -1.0;
	const int64_t flags = int64_t(k->pose_flags.get(p, 4));
	const Clip *c = art.clip;
	if (c != nullptr && from >= 0) {
		for (size_t i = 0; i < c->states.size(); i++) {
			const State &s = c->states[i];
			if (s.flags == flags && s.prev_pose == from && s.param < 0) {
				art.loop = false;
				if (art.play_state_index(int(i), true)) {
					_trans_left = double(s.duration_ms) / 1000.0;
					return;
				}
			}
		}
	}
	if (!play_flags(flags)) {
		if (!play_flags(4)) art.play_state_index(0);
	}
}

bool Mob::play_flags(int64_t flags) {
	const Clip *c = art.clip;
	if (c == nullptr) return false;
	int first = -1;
	for (size_t i = 0; i < c->states.size(); i++) {
		const State &s = c->states[i];
		if (s.flags != flags) continue;
		if (s.prev_pose < 0 && s.param < 0) {
			art.loop = true;
			return art.play_state_index(int(i));
		}
		if (first < 0 && s.prev_pose < 0) first = int(i);
	}
	if (first >= 0) {
		art.loop = true;
		return art.play_state_index(first);
	}
	return false;
}

void Mob::step_transition(double delta) {
	if (_trans_left < 0.0) return;
	_trans_left -= delta;
	if (_trans_left < 0.0 && _action.is_empty()) play_flags(int64_t(k->pose_flags.get(_pose, 4)));
}

void Mob::play_param(int64_t param) {
	_trans_left = -1.0;
	const Clip *c = art.clip;
	if (c == nullptr) return;
	for (size_t i = 0; i < c->states.size(); i++) {
		const State &s = c->states[i];
		if (s.flags < 0 && s.param == param) {
			art.loop = false;
			art.play_state_index(int(i), true);
			return;
		}
	}
}

} // namespace egymob
