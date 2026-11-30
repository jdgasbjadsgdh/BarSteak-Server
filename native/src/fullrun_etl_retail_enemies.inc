// Included inside class Enemies (fullrun_etl_live.cpp): two retail ETL
// species the reference rooms never held, from the 2026-11-15 elite captures
// (research/docs/ETL_RETAIL_MECHANICS_2026-11-21.md). Units: mp (1 logical
// px = 512 mp); times in seconds of room time.
//
// - lab.creepingmold: a 10,000-hp body hanging under a ceiling with three
//   arms (lab.armsegmentbase relative to the body, lab.armsegmentend relative
//   to its base, seven lab.armsegment lerped between them). Only in the
//   recorded retail rooms (retail-floors.json.gz), so only in game runs.
// - lab.risingzombie / lab.bigrisingzombie: made by the game runs'
//   zombiespawners (Mechanics::retail_spawner), never by the worker
//   transcripts.

// MEASURED: the body creeps 1000 mp per 50 ms server tick (movetoxmp updates),
// y fixed (20261115-143912, 20261105-222012).
static constexpr double MOLD_SPEED = 20000.;
// MEASURED: woke (pose 4 -> 5) when the nearest player crossed 226k-251k mp of
// the body's centre (one fresh wake, 20261115-143912 at 33.58 s: 235.7k).
static constexpr double MOLD_WAKE = 236000.;
// MEASURED: an arm's end flies at 28,821-29,618 mp/s (15 reaches over two
// rooms): dt = distance / speed.
static constexpr double ARM_SPEED = 29300.;
// MEASURED: a returning end that missed its base follows it 1536 mp per tick.
static constexpr double ARM_HOME_SPEED = 30720.;
// INFERRED: an arm reaches for a player within this of its base (reached at
// 123.7k, retracted with the nearest at 150.7k and 169.2k).
static constexpr double ARM_RANGE = 131072.;
// FIT: reaches toward farther players stopped 67.8k-78.9k from the base
// (five reaches; one 102.7k outlier); nearer players are reached.
static constexpr double ARM_MAX = 78000.;
// INFERRED: the arms engage once the body has been hit or a player is within
// this of its centre (first arm at 37k body distance in 20261115-143912; in
// 20261105-222012 0.43 s after the first hit).
static constexpr double ARM_ENGAGE = 37000.;
// MEASURED: one arm wakes at a time, 0.42-0.73 s apart (one 1.81 s gap); its
// base publishes 5000 hit points as it wakes.
static constexpr double ARM_STAGGER = .5;
static constexpr int64_t ARM_HP = 5000;
// MEASURED: a rising zombie is removed (INTERNAL) 5.82-5.90 s after its
// create, after its death sound ~70 ms earlier; it walks (pose 5) 0.75 s
// (big: 0.80 s) after rising; walk speed median 29,070 mp/s (11,714 steps).
static constexpr double RISER_LIFE = 5.85, RISER_SPEED = 29070.;

struct MoldArm {
	int64_t base = 0, end = 0;
	std::vector<int64_t> segments;
	bool active = false;
	std::string state = "attached"; // attached, reaching, homing
	std::array<double, 2> from{ 0, 0 }, to{ 0, 0 };
	double started = 0, duration = 0;
};
struct Creeper {
	std::vector<MoldArm> arms;
	bool awake = false, engaged = false;
	int64_t direction = -1;
	double next_arm = 0, hp0 = 0;
};
struct Riser {
	double dies = 0, walks = 0, left = 0, right = 0;
	bool big = false, walking = false, warned = false;
	int64_t direction = 1;
};
OrderedMap<int64_t, Creeper> creepers;
std::map<int64_t, int64_t> arm_owner; // arm part -> its mold
OrderedMap<int64_t, Riser> risers;

static Variant relative_parent(const Actor *row) {
	return dict_or_empty(dict_or_empty(row->props.get("move", Variant())).get("relativeto", Variant())).get("objid", Variant());
}

// add_actor's first look: the mold and its arm parts are ours
bool retail_add(int64_t oid, Actor *row) {
	const String &vid = row->vid;
	if (vid == "lab.armsegment" || vid == "lab.armsegmentbase" || vid == "lab.armsegmentend") {
		own(oid); // driven by its mold (retail_step); hits on them are absorbed
		return true;
	}
	if (vid != "lab.creepingmold") {
		return false;
	}
	own(oid);
	Creeper c;
	c.hp0 = num(row->props.get("hitpoints", (int64_t)10000));
	for (int64_t key : host->actors.order) {
		Actor *base = host->actor(key);
		Variant parent = relative_parent(base);
		if (base->vid != "lab.armsegmentbase" || parent.get_type() == Variant::NIL || py::to_int(parent) != oid) {
			continue;
		}
		MoldArm arm;
		arm.base = key;
		for (int64_t part : host->actors.order) {
			Actor *p = host->actor(part);
			Variant to = relative_parent(p);
			if (to.get_type() == Variant::NIL || py::to_int(to) != key) {
				continue;
			}
			if (p->vid == "lab.armsegmentend") {
				arm.end = part;
			} else if (p->vid == "lab.armsegment") {
				arm.segments.push_back(part);
			}
		}
		if (arm.end == 0) {
			continue;
		}
		arm_owner[arm.base] = oid;
		arm_owner[arm.end] = oid;
		for (int64_t s : arm.segments) {
			arm_owner[s] = oid;
		}
		c.arms.push_back(arm);
	}
	creepers.set(oid, c);
	return true;
}

void arm_move(int64_t oid, const Dictionary &movement) {
	Actor *row = host->actor(oid);
	row->props["move"] = movement;
	host->batch.modify(oid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", host->normalize("Properties_Move", movement), 0);
}

// an arm at rest or at the end of a reach: the nearest player in range, else home
void arm_choose(MoldArm &arm, const std::array<double, 2> &home) {
	Actor *base = host->actor(arm.base), *end = host->actor(arm.end);
	std::array<double, 2> hub{ home[0] + num(base->props.get("wmp", (int64_t)0)) / 2, home[1] + num(base->props.get("hmp", (int64_t)0)) / 2 };
	const PlayerState *p = nearest(host, hub);
	if (p != nullptr && dist(center(p), hub) <= ARM_RANGE) {
		auto q = center(p);
		std::array<double, 2> target{ q[0] - num(end->props.get("wmp", (int64_t)0)) / 2, q[1] - num(end->props.get("hmp", (int64_t)0)) / 2 };
		double length = dist(target, home);
		if (length > ARM_MAX) {
			target = { home[0] + (target[0] - home[0]) * ARM_MAX / length, home[1] + (target[1] - home[1]) * ARM_MAX / length };
		}
		target = { (double)py::round(target[0]), (double)py::round(target[1]) };
		std::array<double, 2> from{ end->pos[0], end->pos[1] };
		if (arm.state != "attached" && dist(from, target) < 8192) {
			// INFERRED: already on its target (retail reaches all ran 0.96-2.7 s):
			// hold a quarter second instead of re-sending a tiny reach each tick
			arm.from = arm.to = from;
			arm.started = now;
			arm.duration = .25;
			return;
		}
		int64_t ms = std::max((int64_t)50, py::round(dist(from, target) / ARM_SPEED * 1000));
		arm.state = "reaching";
		arm.from = from;
		arm.to = target;
		arm.started = now;
		arm.duration = (double)ms / 1000.;
		arm_move(arm.end, dict({ { "to", dict({ { "xmp", (int64_t)target[0] }, { "ymp", (int64_t)target[1] }, { "dt", ms } }) } }));
		count("mold_reaches");
	} else if (arm.state != "attached") {
		arm.state = "homing";
	}
}

void step_arm(MoldArm &arm, double dt) {
	Actor *base = host->actor(arm.base), *end = host->actor(arm.end);
	if (base == nullptr || end == nullptr) {
		return;
	}
	follow(host, arm.base);
	std::array<double, 2> home{ base->pos[0], base->pos[1] };
	if (!arm.active || arm.state == "attached") {
		follow(host, arm.end);
		if (arm.active) {
			arm_choose(arm, home);
		}
	} else if (arm.state == "reaching") {
		double f = arm.duration > 0 ? std::min(1., (now - arm.started) / arm.duration) : 1.;
		end->pos[0] = arm.from[0] + (arm.to[0] - arm.from[0]) * f;
		end->pos[1] = arm.from[1] + (arm.to[1] - arm.from[1]) * f;
		end->pos_int[0] = end->pos_int[1] = false;
		if (f >= 1.) {
			arm_choose(arm, home);
		}
	}
	if (arm.state == "homing") {
		std::array<double, 2> at{ end->pos[0], end->pos[1] };
		double gap = dist(at, home), step = ARM_HOME_SPEED * dt;
		if (gap <= std::max(step, 2048.)) {
			end->pos[0] = home[0];
			end->pos[1] = home[1];
			arm.state = "attached";
			arm_move(arm.end, dict({ { "relativeto", dict({ { "objid", arm.base } }) }, { "to", dict({ { "xmp", (int64_t)0 }, { "ymp", (int64_t)0 } }) } }));
		} else {
			end->pos[0] = at[0] + (home[0] - at[0]) * step / gap;
			end->pos[1] = at[1] + (home[1] - at[1]) * step / gap;
			arm_move(arm.end, dict({ { "to", dict({ { "xmp", py::round(end->pos[0]) }, { "ymp", py::round(end->pos[1]) },
											   { "dt", std::max((int64_t)1, host->slice_ms) } }) } }));
		}
		end->pos_int[0] = end->pos_int[1] = false;
	}
	for (int64_t s : arm.segments) {
		follow(host, s);
	}
}

void step_creeper(int64_t oid, Creeper &c, Actor &body, double dt) {
	Rect r = rect(body);
	std::array<double, 2> mid{ r.x + r.w / 2, r.y + r.h / 2 };
	const PlayerState *close = nearest(host, mid);
	double d = close != nullptr ? dist(center(close), mid) : INF;
	if (!c.awake && d <= MOLD_WAKE) {
		c.awake = true;
		set_prop(host, oid, "pose", (int64_t)5);
		count("mold_wakes");
	}
	if (c.awake) {
		// FIT (5 of 5 recorded turns): toward the player nearest by |dx| + |dy|
		// from the body's centre, judged against the body's left edge
		const PlayerState *target = nullptr;
		double best = INF;
		for (const PlayerState *p : players(host)) {
			auto q = center(p);
			double m = std::fabs(q[0] - mid[0]) + std::fabs(q[1] - mid[1]);
			if (m < best) {
				best = m;
				target = p;
			}
		}
		if (target != nullptr) {
			c.direction = center(target)[0] >= r.x ? 1 : -1;
		}
		std::array<double, 2> end{ r.x + (double)c.direction * MOLD_SPEED * dt, r.y };
		std::vector<int64_t> ignore{ oid };
		auto hit = swept(host, { r.x, r.y }, end, r.w, r.h, ignore);
		if (hit) {
			end[0] = r.x + (end[0] - r.x) * std::max(0., hit->first - 1e-6);
		}
		move(host, oid, end, dt);
		if (!c.engaged && (d <= ARM_ENGAGE || num(body.hp) < c.hp0)) {
			c.engaged = true;
			c.next_arm = now;
		}
	}
	if (c.engaged && now + 1e-9 >= c.next_arm) {
		// the dormant arm nearest a player wakes (the leading arm first)
		MoldArm *pick = nullptr;
		double best = INF;
		for (MoldArm &arm : c.arms) {
			Actor *base = host->actor(arm.base);
			if (arm.active || base == nullptr) {
				continue;
			}
			std::array<double, 2> hub{ base->pos[0] + num(base->props.get("wmp", (int64_t)0)) / 2, base->pos[1] + num(base->props.get("hmp", (int64_t)0)) / 2 };
			const PlayerState *p = nearest(host, hub);
			double gap = p != nullptr ? dist(center(p), hub) : INF;
			if (pick == nullptr || gap < best) {
				pick = &arm;
				best = gap;
			}
		}
		if (pick != nullptr) {
			pick->active = true;
			set_prop(host, pick->base, "hitpoints", ARM_HP);
			count("mold_arms");
			c.next_arm = now + ARM_STAGGER;
		}
	}
	for (MoldArm &arm : c.arms) {
		step_arm(arm, dt);
	}
}

// a zombiespawner's riser (Mechanics::retail_spawner); left/right bound its walk
int64_t add_riser(bool big, std::array<double, 2> position, int64_t spawner, double left, double right) {
	String vid = big ? "lab.bigrisingzombie" : "lab.risingzombie";
	int64_t child = host->create(vid, position[0], position[1], spawner);
	own(child);
	Riser z;
	z.big = big;
	z.dies = now + RISER_LIFE;
	z.walks = now + (big ? .80 : .75);
	z.left = left;
	z.right = std::max(left, right);
	risers.set(child, z);
	// MEASURED: rise animation 0/726 ms (big 1/990 ms) and lab.rise / lab.brise
	presentation_of(host)->attack(child, vid, big ? 1 : 0, big ? 990 : 726, now);
	presentation_of(host)->sound(child, big ? "lab.brise" : "lab.rise", "s:create");
	count("risers");
	return child;
}

void step_riser(int64_t oid, Riser &z, double dt) {
	Actor *row = host->actor(oid);
	if (!z.warned && now + 1e-9 >= z.dies - .07) {
		z.warned = true;
		presentation_of(host)->sound(oid, "lab.risingzombiedeath", "s:sink");
	}
	if (now + 1e-9 >= z.dies) {
		retire(oid, "INTERNAL");
		return;
	}
	if (now < z.walks) {
		return;
	}
	if (!z.walking) {
		z.walking = true;
		set_prop(host, oid, "pose", (int64_t)5);
	}
	// INFERRED: walks toward the nearest player along its spawner (it turned
	// every 0.3-1.6 s in the recordings), never off it
	Rect r = rect(*row);
	const PlayerState *target = nearest(host, { r.x + r.w / 2, r.y + r.h / 2 });
	if (target != nullptr) {
		double dx = center(target)[0] - (r.x + r.w / 2);
		if (std::fabs(dx) > 4096) {
			z.direction = dx > 0 ? 1 : -1;
		}
	}
	double x = std::max(z.left, std::min(z.right, r.x + (double)z.direction * RISER_SPEED * dt));
	move(host, oid, { x, r.y }, dt, Variant(), (int64_t)(z.direction > 0 ? 0 : 180));
}

void retail_step(double dt) {
	retail_step_beams();
	retail_rover_heads();
	retail_trains();
	for (int64_t oid : std::vector<int64_t>(creepers.order)) {
		Creeper *c = creepers.find(oid);
		Actor *body = host->actor(oid);
		if (c == nullptr || body == nullptr) {
			creepers.pop(oid);
			continue;
		}
		step_creeper(oid, *c, *body, dt);
	}
	for (int64_t oid : std::vector<int64_t>(risers.order)) {
		Riser *z = risers.find(oid);
		if (z == nullptr || host->actor(oid) == nullptr) {
			risers.pop(oid);
			continue;
		}
		step_riser(oid, *z, dt);
	}
}

// feedback's first look: hits on arms are absorbed (MEASURED: thousands of
// relayed damage on arm parts, none ever destroyed by it); the body and the
// risers take damage and drop as other units do
bool retail_feedback(const Dictionary &event) {
	if (arm_owner.empty() && risers.size() == 0) {
		return false;
	}
	Variant victim = event.has("victim") ? event["victim"] : event.get("objid", (int64_t)0);
	int64_t oid = py::truthy(victim) ? py::to_int(victim) : 0;
	if (arm_owner.count(oid)) {
		return true;
	}
	if (risers.has(oid) || creepers.has(oid)) {
		return feedback_owned(event, true);
	}
	return false;
}

// retire's first look: a dying mold takes its arms first (MEASURED order per
// arm: end, segments, base, all INTERNAL; then the body, HITPOINTS)
void retail_retire(int64_t oid) {
	Creeper c;
	if (creepers.pop(oid, &c)) {
		for (const MoldArm &arm : c.arms) {
			std::vector<int64_t> parts{ arm.end };
			parts.insert(parts.end(), arm.segments.begin(), arm.segments.end());
			parts.push_back(arm.base);
			for (int64_t part : parts) {
				arm_owner.erase(part);
				if (host->actor(part) != nullptr) {
					retire(part, "INTERNAL");
				}
			}
		}
	}
	risers.pop(oid);
	arm_owner.erase(oid);
	gun_face.erase(oid);
	rover_aim.erase(oid);
	swoop_progress.erase(oid);
}

// status(): only where a mold or riser exists (the reference rooms' status is unchanged)
void retail_status(Dictionary &out) {
	if (creepers.size() == 0 && risers.size() == 0) {
		return;
	}
	Array molds;
	for (int64_t oid : creepers.order) {
		const Creeper &c = *creepers.find(oid);
		Array arms;
		for (const MoldArm &arm : c.arms) {
			arms.push_back(dict({ { "base", arm.base }, { "end", arm.end }, { "active", arm.active }, { "state", py::str(arm.state) } }));
		}
		molds.push_back(dict({ { "body", oid }, { "awake", c.awake }, { "engaged", c.engaged }, { "arms", arms } }));
	}
	out["molds"] = molds;
	out["risers"] = (int64_t)risers.size();
}

// ---- the reference species as retail plays them (game runs only) ----------
// MEASURED over the fresh rooms of the 2026-11-15 captures (33 rooms):
// - every tumble (79), charger (60), shambler (38), rover base (112), stone
//   head (4) and swooping mold (427) starts moving within 1 s of the room's
//   creation, whatever the players' distance; the reference ones wait for a
//   player within 1100-1200 px. Seekers do wake by distance: their first
//   moves came with the nearest player 220k-300k away (median 262k).
// - cadences (gaps between attack animations of one enemy): seeker shots
//   2.05 s (median of 264; p10 2.02; reference 2.355), shambler swings 4.45 s
//   (median of 29; p10 4.43; reference 2.2), pulse turrets 8.85 s (p10 of
//   348 gaps, the median 14.7 s includes idle spells; reference 6.6).
bool retail_game() const { return host->pack != nullptr && host->pack->game; }
double retail_wake(const std::string &family, double reference) const {
	if (!retail_game()) {
		return reference;
	}
	if (family == "tumble" || family == "charger" || family == "shambler" || family == "rover" || family == "stone" || family == "mold") {
		return INF;
	}
	return family == "seeker" ? 265000. : reference;
}
double retail_period(const std::string &family, double reference) const {
	if (!retail_game()) {
		return reference;
	}
	return family == "seeker" ? 2.05 : family == "shambler" ? 4.45 : family == "pulse" ? 8.85 : reference;
}

// The swooping mold's retail cycle (MEASURED, 1,368 perches): it hangs at
// its perch (pose 1, facing 90) for 0.85-1.85 s (median 1.32), drops (pose 3,
// lab.swoopingmolddrop) about 65536 mp (median depth 62k, p90 81k) on a
// steep diagonal, glides (pose 2) at 78,600 mp/s, turns and climbs back to
// its perch height at 45 degrees (79k/79k mp/s), and hangs again; swoop
// direction is independent of the players (toward the nearest: 262 of 470
// within 300k, 343 of 718 farther). INFERRED: it dives toward its home x
// once more than 8192 mp off it (the recorded ones stayed within ~100k), else
// opposite to its last dive; dive vy 130k mp/s and a 0.4 s glide from one
// traced cycle (20261115-141611 object 74).
static constexpr double SWOOP_DEPTH = 65536., SWOOP_VX = 78600., SWOOP_DIVE_VY = 130000., SWOOP_CLIMB_VY = 79000., SWOOP_GLIDE = .4;
void retail_swoop(int64_t oid, Unit &u, double dt) {
	Body &b = u.body;
	if (u.phase == "dormant") {
		u.home = { b.x, b.y };
		u.phase = "perch";
		u.phase_end = now + host->rng.uniform(0., .2); // MEASURED: first moves 0.07-0.21 s after entry
	}
	double vx = 0, vy = 0;
	int64_t pose = 1, facing = 90;
	if (u.phase == "perch" && now + 1e-9 >= u.phase_end) {
		double off = b.x - u.home[0];
		u.direction = std::fabs(off) > 8192 ? (off > 0 ? -1 : 1) : -u.direction;
		u.phase = "dive";
		presentation_of(host)->sound(oid, "lab.swoopingmolddrop", "f:" + repr(now));
	}
	if (u.phase == "dive") {
		vx = (double)u.direction * SWOOP_VX;
		vy = SWOOP_DIVE_VY;
		if (b.y + vy * dt >= u.home[1] + SWOOP_DEPTH) {
			vy = std::max(0., (u.home[1] + SWOOP_DEPTH - b.y) / std::max(dt, 1e-6));
			u.phase = "glide";
			u.phase_end = now + SWOOP_GLIDE;
		}
		pose = 3;
	} else if (u.phase == "glide") {
		vx = (double)u.direction * SWOOP_VX;
		pose = 2;
		if (now + 1e-9 >= u.phase_end) {
			u.phase = "climb";
			u.direction = -u.direction;
		}
	} else if (u.phase == "climb") {
		vx = (double)u.direction * SWOOP_VX;
		vy = -SWOOP_CLIMB_VY;
		if (b.y + vy * dt <= u.home[1]) {
			vy = std::min(0., (u.home[1] - b.y) / std::max(dt, 1e-6));
			u.phase = "perch";
			u.phase_end = now + host->rng.uniform(.85, 1.85);
		}
		pose = 3;
	}
	// USER-REPORTED 2026-11-21: a flyer "was stuck" against a wall. MEASURED
	// (92,327 positions of every retail mold): it is inside terrain 0.1% of
	// the time and keeps moving with no player near (1,064 of 1,116 2-s
	// windows); its moves go toward or away from the nearest player about
	// equally at every range (near 256/222, mid 776/730, far 493/484), so it
	// does not chase. Ours ended a leg at any wall, and a climb blocked from
	// the side perched low, so in a corner it dove, hit, climbed, hit and
	// perched in place. Now each axis is resolved alone: a wall turns it
	// around and the leg goes on; a floor ends a dive (glide), a ceiling ends
	// a climb (it perches there, its new perch height). INFERRED: a mold that
	// makes under 2048 mp of progress in 1 s of moving takes that spot as
	// its perch and next leaves the other way.
	// Found 2026-11-21: a mold perched against its ceiling touches it, and a
	// move that starts in contact counted as blocked at once even leaving it,
	// so a perched mold could never drop (the reported stuck flyer); moves
	// away from a touching wall are free (swept's departing_contact), and so
	// is sliding along one (each axis is tested 1 mp narrower across it); a
	// solid it already overlaps (recorded molds hang inside a lab.bouldergen's
	// box) does not hold it.
	std::array<double, 2> old{ b.x, b.y }, end{ b.x + vx * dt, b.y + vy * dt };
	std::vector<int64_t> ignore{ oid };
	for (const auto &s : solid_rows(host)) {
		if (s.x < b.x + b.w && b.x < s.x + s.w && s.y < b.y + b.h && b.y < s.y + s.h) {
			ignore.push_back(s.oid);
		}
	}
	if (vx != 0) {
		if (auto hx = swept(host, { old[0], old[1] + 1 }, { end[0], old[1] + 1 }, b.w, b.h - 2, ignore, true)) {
			end[0] = old[0] + (end[0] - old[0]) * std::max(0., hx->first - 1e-6);
			u.direction = -u.direction;
		}
	}
	if (vy != 0) {
		if (auto hy = swept(host, { end[0] + 1, old[1] }, { end[0] + 1, end[1] }, b.w - 2, b.h, ignore, true)) {
			end[1] = old[1] + (end[1] - old[1]) * std::max(0., hy->first - 1e-6);
			if (u.phase == "dive") {
				u.phase = "glide";
				u.phase_end = now + SWOOP_GLIDE;
			} else if (u.phase == "climb") {
				u.home[1] = end[1];
				u.phase = "perch";
				u.phase_end = now + host->rng.uniform(.85, 1.85);
			}
		}
	}
	if (u.phase == "perch") {
		swoop_progress.erase(oid);
	} else {
		auto &p = swoop_progress[oid]; // {x, y, since}
		if (std::fabs(end[0] - p[0]) + std::fabs(end[1] - p[1]) >= 2048 || p[2] <= 0) {
			p = { end[0], end[1], now };
		} else if (now - p[2] >= 1.) {
			u.home = { end[0], end[1] }; // the next dive turns it around (on its home: opposite its last leg)
			u.phase = "perch";
			u.phase_end = now + host->rng.uniform(.85, 1.85);
			swoop_progress.erase(oid);
		}
	}
	if (vx != 0) {
		facing = vx > 0 ? 0 : 180;
	}
	b.x = end[0];
	b.y = end[1];
	move(host, oid, end, dt, pose, facing);
}
std::map<int64_t, std::array<double, 3>> swoop_progress; // mold -> last place it made progress, and when

// ---- the roving turret (lab.rovingturretbase + lab.rovingturret; game runs) --
// USER-REPORTED 2026-11-21: "the turret enemies tht shoot yellow bullets are
// moving quite erratically. They should simply move towards the player until
// they lock on, and then stop moving once they lock on. Also, their bullets
// should havea spread/spray." MEASURED (fresh rooms, 116 lock-ons, 691
// bullets traced in the client's own frames): the base walks toward the
// nearest player (58 of 85 walks; USER-STATED too) and stands (pose 4) from
// its gun's lock-on (animation 3/2970, the gun facing the player within
// p10/p90 -14..+14 degrees) until the burst ends; the gun locks with the
// nearest player 67k-132k away (p10/p90; median 110k); its 20 bullets, 0.1 s
// apart, fly at 63,450 mp/s (median) within about +-5 degrees of the locked
// aim (p10 -4.4, p90 +4.5, flat; FIT uniform +-5.6), not re-aimed per shot.
// Ours re-aimed every bullet at the player at 78,000 with no spread and kept
// the base walking (and turning at every ledge) through the burst.
// INFERRED: a chasing base that meets a wall or a ledge waits there instead
// of turning back.
static constexpr double ROVER_LOCK = 132000., ROVER_SHOT_SPEED = 63450., ROVER_SPRAY = 5.6;
std::map<int64_t, double> rover_aim; // gun -> its locked aim, degrees
double retail_range(const std::string &family, double reference) const {
	return retail_game() && family == "mounted" ? ROVER_LOCK : reference;
}
double retail_rover_vx(int64_t oid, Unit &u, const PlayerState *target, double speed, double dt) {
	for (int64_t g : units.order) {
		Unit *gun = units.find(g);
		if (gun == nullptr || gun->family != "mounted" || gun->phase != "rapid") {
			continue;
		}
		Variant parent = parent_of(g);
		if (parent.get_type() != Variant::NIL && py::to_int(parent) == oid) {
			return 0.;
		}
	}
	if (target == nullptr) {
		return (double)u.direction * speed;
	}
	Body &b = u.body;
	double dx = center(target)[0] - body_center(b)[0];
	if (std::fabs(dx) > 8192) {
		u.direction = dx > 0 ? 1 : -1;
	}
	if (b.grounded && !ground.support(b.x + (double)u.direction * speed * dt, b.y, b.w, b.h)) {
		return 0.;
	}
	return (double)u.direction * speed;
}
void retail_rover_shot(int64_t oid) {
	auto aim = rover_aim.find(oid);
	Pending p;
	p.owner = oid;
	p.vid = "lab.bullet";
	p.at = now;
	p.speed = ROVER_SHOT_SPEED;
	p.angle = (aim != rover_aim.end() ? aim->second : 0.) + host->rng.uniform(-ROVER_SPRAY, ROVER_SPRAY);
	pending.push_back(p);
}
// USER-REPORTED 2026-11-21: "the heads of the turret enemies seem to be
// stuck". MEASURED (fresh rooms, 541 idle FACING updates on lab.rovingturret):
// out of its lock / fire / unlock the gun faces as its base does (527 of 541;
// 0 / 180), turning with the base as it walks; it aims at the player only
// from lock-on until its unlock animation ends. Ours set the gun's facing at
// lock-on only, so it kept the last aim while the base walked the other way.
std::map<int64_t, int64_t> gun_face; // gun -> the idle facing last sent
void retail_rover_heads() {
	if (!retail_game()) {
		return;
	}
	for (int64_t g : units.order) {
		Unit *gun = units.find(g);
		if (gun == nullptr || gun->family != "mounted") {
			continue;
		}
		if (gun->phase == "rapid" || gun->phase == "rover-recover") {
			gun_face.erase(g); // aiming: idle facing is sent afresh afterwards
			continue;
		}
		Variant parent = parent_of(g);
		Unit *base = parent.get_type() == Variant::NIL ? nullptr : units.find(py::to_int(parent));
		if (base == nullptr || base->family != "rover") {
			continue;
		}
		int64_t facing = base->direction > 0 ? 0 : 180;
		auto sent = gun_face.find(g);
		if (sent == gun_face.end() || sent->second != facing) {
			set_prop(host, g, "facing", facing);
			gun_face[g] = facing;
		}
	}
}

// ---- tumble trains (game runs) -------------------------------------------------
// USER-REPORTED 2026-11-21: "the snail enemies only come one at a time when
// they shold be in large clusters" (lab.tumble). MEASURED (every tumble
// create, both capture sets): the server makes a room's tumbles at spawn
// points, 8 per point in Elite (50 of 67 points; the rest recorded part-way)
// and 6 in normal TL (26 of 26), one every 0.25 s (median; p10/p90 0.20/0.30)
// from room age ~0.1 s, each rolling off ~0.06 s after it appears, so they
// leave as a train. The recorded rooms hold them as the replayed creates,
// stacked on the point (Elite 41 stacks of 8, TL 26 of 6), and ours rolled
// every stack off at once, the whole cluster moving as one tumble. Now the
// n-th tumble on a shared exact point holds there until n x 0.25 s.
// INFERRED: held on the point rather than created late (the client sees the
// stack for at most 1.75 s).
static constexpr double TUMBLE_TRAIN_GAP = .25;
std::map<std::pair<int64_t, int64_t>, int64_t> train_count; // exact spawn point -> tumbles placed there
void retail_train(int64_t oid) {
	Unit *u = units.find(oid);
	if (!retail_game() || u == nullptr || u->family != "tumble") {
		return;
	}
	int64_t i = train_count[{ (int64_t)u->home[0], (int64_t)u->home[1] }]++;
	if (i > 0) {
		u->recovery = std::max(u->recovery, now + TUMBLE_TRAIN_GAP * (double)i);
	}
}

// The rest of each train (USER-REPORTED again: "the snail guys have come out
// quite strangely", a clump of 8 on the point): held tumbles were created at
// once and only moved late, so the client drew the whole stack. MEASURED: each
// one is created 0.25 s after the one before, its lab.brambleshield created in
// the same update and tied to its front (MOVE relativeto, (16384, 0) facing
// right, (-8192, 0) facing left), and rolls ~0.06 s later. The exporter keeps
// a stack's first tumble and lists the rest (metadata.retail_trains, after_s =
// rank x 0.25); they are made here at that room time.
struct TrainMember {
	double at;
	Dictionary tumble;
	Array components;
};
std::vector<TrainMember> train_queue;
bool trains_loaded = false;
void retail_trains() {
	if (!retail_game()) {
		return;
	}
	if (!trains_loaded) {
		trains_loaded = true;
		Array list = dict_or_empty(host->recipe.get("metadata", Variant())).get("retail_trains", Array());
		for (int64_t i = 0; i < list.size(); i++) {
			Dictionary item = list[i];
			train_queue.push_back({ now + num(item.get("after_s", .25)), item.get("tumble", Dictionary()), item.get("components", Array()) });
		}
	}
	for (size_t i = 0; i < train_queue.size();) {
		if (now + 1e-9 < train_queue[i].at) {
			i++;
			continue;
		}
		TrainMember m = train_queue[i];
		train_queue.erase(train_queue.begin() + (int64_t)i);
		Dictionary props = m.tumble.duplicate(true);
		String vid = props.get("vid", "lab.tumble");
		double x = num(props.get("xmp", (int64_t)0)), y = num(props.get("ymp", (int64_t)0));
		props.erase("vid");
		props.erase("xmp");
		props.erase("ymp");
		int64_t t = host->create(vid, x, y, 0, props);
		add_actor(t);
		if (Unit *u = units.find(t)) {
			u->recovery = now; // made late, not held (retail_train)
		}
		for (int64_t j = 0; j < m.components.size(); j++) {
			Dictionary c = ((Dictionary)m.components[j]).duplicate(true);
			String cv = c.get("vid", "");
			Dictionary to = dict_or_empty(dict_or_empty(c.get("move", Variant())).get("to", Variant()));
			c["move"] = dict({ { "relativeto", dict({ { "objid", t } }) }, { "to", dict({ { "xmp", to.get("xmp", (int64_t)0) }, { "ymp", to.get("ymp", (int64_t)0) } }) } });
			c.erase("vid");
			c.erase("xmp");
			c.erase("ymp");
			add_actor(host->create(cv, x + pnum(to, "xmp"), y + pnum(to, "ymp"), 0, c));
		}
		count("train_members");
	}
}

// ---- the charger's gallop (game runs) -----------------------------------------
// USER-REPORTED 2026-11-21: "the enemies that run from side to side and have 4
// legs are not animated" (lab.charger). MEASURED (fresh rooms, 60 chargers):
// pose 4 standing, pose 3 while running (22,038 steps at |vx| 68k, falling or
// level), pose 5 only at the start of each hop (2,779 steps, vy -78k, ~0.06 s);
// the hops come every ~0.61 s (pose 5 at 3.74, 4.33, 4.97, 5.60, 6.18 s in
// 20261115-142156 object 269) and rise 13,416 mp (p10 13,070, p90 13,474; 29
// hops). Ours ran flat showing pose 5 (its hop frame), so it slid unanimated.
// FIT: a hop of 95,500 mp/s under the runtime's 340,000 mp/s^2 rises 13.4k and
// lasts 0.56 s, so landing and hopping again gives the ~0.6 s gallop.
static constexpr double CHARGER_HOP_VY = 95500., CHARGER_HOP_POSE5 = .065;
std::map<const Unit *, double> charger_hop_at;
void retail_charger_hop(Unit &u) {
	u.body.vy = -CHARGER_HOP_VY;
	u.body.grounded = false;
	charger_hop_at[&u] = now;
}
int64_t retail_charger_gallop(Unit &u, double vx) {
	const Body &b = u.body;
	if (b.grounded && !vx) {
		return 4;
	}
	auto at = charger_hop_at.find(&u);
	if (at != charger_hop_at.end() && now - at->second < CHARGER_HOP_POSE5 && b.vy < 0) {
		return 5;
	}
	return 3;
}

// ---- the pulse turrets' beam (lab.epturret / up / down; game runs) -----------
// USER-REPORTED 2026-11-21: "the enemies who shoot the green large lasers dont
// actually fire properly". MEASURED (fresh rooms, 591 shots): 1.98 s after its
// charge animation (4/2508, unchanged) the turret's beam starts at its muzzle
// and grows one lab.electricity (16384 square, lifetime 2250 ms, damage 30)
// every 0.118 s (median), 8192 mp further along the turret's own facing (not
// toward the player), until it meets a wall: median 30 pieces, at most 63
// (about 3.9 s). The first piece sits at the turret + (23552, 8704) facing 0,
// (-7168, 8704) facing 180, (8192, -6144) up, (8192, 24832) down; each later
// piece at a random 4096-12288 across the line (the crackle). Only the first
// carries the turret as creator. Ours made one electricity at the turret with
// no speed, aimed at the player's side.
static constexpr double BEAM_STEP_S = .118, BEAM_STEP = 8192.;
static constexpr int64_t BEAM_MAX = 63;
struct Beam {
	int64_t owner = 0;
	double next = 0, tx = 0, ty = 0, x = 0, y = 0; // tx, ty: the turret where it fired
	int64_t dx = 1, dy = 0, made = 0;
};
std::vector<Beam> beams;
void retail_queue_beam(int64_t oid, double at) {
	Actor *row = host->actor(oid);
	if (row == nullptr) {
		return;
	}
	Beam beam;
	beam.owner = oid;
	beam.next = at;
	const String &vid = row->vid;
	if (vid.ends_with("up")) {
		beam.dx = 0;
		beam.dy = -1;
	} else if (vid.ends_with("down")) {
		beam.dx = 0;
		beam.dy = 1;
	} else {
		beam.dx = py::eq(row->props.get("facing", (int64_t)0), (int64_t)180) ? -1 : 1;
		beam.dy = 0;
	}
	beams.push_back(beam);
}
void retail_step_beams() {
	std::vector<Beam> kept;
	for (Beam beam : beams) {
		bool alive = true;
		while (alive && now + 1e-9 >= beam.next) {
			double x, y;
			if (beam.made == 0) {
				Actor *turret = host->actor(beam.owner);
				if (turret == nullptr) {
					alive = false;
					break;
				}
				beam.tx = turret->pos[0];
				beam.ty = turret->pos[1];
				x = beam.tx + (beam.dx > 0 ? 23552. : beam.dx < 0 ? -7168. : 8192.);
				y = beam.ty + (beam.dy < 0 ? -6144. : beam.dy > 0 ? 24832. : 8704.);
			} else {
				double across = std::floor(host->rng.uniform(4096., 12288.));
				x = beam.dx ? beam.x + (double)beam.dx * BEAM_STEP : beam.tx + across;
				y = beam.dy ? beam.y + (double)beam.dy * BEAM_STEP : beam.ty + across;
				std::vector<int64_t> ignore{ beam.owner };
				if (beam.made >= BEAM_MAX || swept(host, { beam.x, beam.y }, { x, y }, 16384., 16384., ignore)) {
					alive = false;
					break;
				}
			}
			int64_t piece = host->create("lab.electricity", x, y, beam.made == 0 ? beam.owner : 0);
			if (beam.made == 0) {
				presentation_of(host)->projectile_created(piece, "lab.electricity");
			}
			beam.x = x;
			beam.y = y;
			beam.made += 1;
			beam.next += BEAM_STEP_S;
		}
		if (alive) {
			kept.push_back(beam);
		}
	}
	beams = kept;
}

// ---- the seekers' facing (game runs) -----------------------------------------
// USER-REPORTED 2026-11-21: "It doesn't seem that the flying enemies who follow
// the player funciton properly. They can't cahnge orientation." (lab.seeker)
// MEASURED (fresh rooms, 397 seekers): the server sends FACING 0 / 180 (341
// times) and the new facing points at the nearest player 276 of 293 times;
// ours never sent a seeker's facing. INFERRED: a 4096 mp dead band so a
// player straight above or below does not flip it every tick.
void retail_seeker_face(int64_t oid, Actor &row) {
	Rect r = rect(row);
	const PlayerState *target = nearest(host, { r.x + r.w / 2, r.y + r.h / 2 });
	if (target == nullptr) {
		return;
	}
	double dx = center(target)[0] - (r.x + r.w / 2);
	if (std::fabs(dx) > 4096) {
		set_prop(host, oid, "facing", (int64_t)(dx > 0 ? 0 : 180));
	}
}
