// Included inside class Mechanics (fullrun_etl_live.cpp): the retail ETL
// barricades and zombiespawners, from the 2026-11-15 elite captures
// (research/docs/ETL_RETAIL_MECHANICS_2026-11-21.md). Game runs only
// (Pack::game): the worker transcripts keep the reference's generators.
//
// Barricades (MEASURED, 120 barricades in 33 fresh rooms):
// - an invisible trigger (no vid, trigger 1) turns to 0 as a player enters it,
//   and in that tick the barricade(s) beside it start;
// - lab.bulkgen (vertical) drops a column of lab.bulkhead (32768x24576) from
//   its underside to the floor, the last one lab.bbulkhead; lab.bulkgenh
//   (horizontal) pushes lab.bulkheadh (26624x32768) toward the facing
//   bulkgenh across the gap. Each block is created one step back and slides
//   into place over 80 ms; the next follows 0.13-0.22 s later. A block is laid
//   while the edge it shares with the previous one is clear of terrain (the
//   last horizontal one overlaps the facing gen by 6144 mp);
// - from 0.57-0.75 s after the first block, a pair of 1-hp, removetype-0
//   turrets per block, 0.15-0.22 s apart: lab.turretv on its left and right
//   faces (facing 180/0, sliding out 8192 mp over 500 ms), or lab.turreth on
//   its top and bottom (facing 270/90, the bottom one lab.turrethceiling),
//   each a pulse variant (...p) about half the time;
// - the turrets share one pool: the barricade (turrets and blocks) is removed
//   in one update when about 5000 damage has landed on its turrets (client
//   copies at 5000-5876 in all 8 one-player bulkhead-room recordings), turrets
//   and blocks HITPOINTS, the first block INTERNAL.
// The bulkhead room's switch starts the same barricade on its bulkgen, with
// its turret table (native challenge_spawns).

static constexpr double BARRICADE_BLOCK_PERIOD = .17;  // MEASURED mean 0.17 s
static constexpr double BARRICADE_TURRET_DELAY = .67;  // MEASURED 0.57-0.75 s
static constexpr double BARRICADE_TURRET_PERIOD = .19; // MEASURED mean 0.19 s
static constexpr int64_t BARRICADE_POOL = 5000;
static constexpr int64_t BARRICADE_MAX_BLOCKS = 12;
static constexpr int64_t BARRICADE_MIN_BLOCKS = 4, BARRICADE_MAX_COLUMN = 6; // MEASURED, retail_prepare
// INFERRED: a trigger starts the barricades within this of it (measured
// trigger-to-gen gaps 0-99k; the far gen of a horizontal pair up to 146k)
static constexpr double BARRICADE_LINK = 106496.;
// Zombiespawners (MEASURED, 176 risers in 6 fresh rooms): a riser every
// 2.10-2.16 s at a random x along the spawner's top; a 24576-wide spawner
// keeps one at a time (the next 0.35-0.5 s after it sinks), an 81920-wide one
// three; 19 of 176 were lab.bigrisingzombie.
static constexpr double SPAWNER_PERIOD = 2.13, SPAWNER_REFILL = .4, SPAWNER_BIG = 19. / 176.;
// INFERRED: first risers came with the nearest player 163k-362k away (not a
// clean threshold); 1000 px as the reference generators use
static constexpr double SPAWNER_WAKE = 1000. * 256;

struct BarricadeSite {
	int64_t gen = 0, partner = 0; // partner: the facing bulkgenh a horizontal barricade closes on
	bool vertical = true;
	std::array<double, 4> region{ 0, 0, 0, 0 };
	bool fired = false;
};
struct Barricade {
	int64_t builder = 0, direction = 1; // +1: right (horizontal) / down (vertical)
	bool vertical = true, building = true, done = false;
	double next_block = 0, next_turret = 0;
	std::vector<int64_t> blocks, turrets;
	std::vector<std::array<double, 2>> finals;
	size_t rows = 0;
	int64_t pool = 0;
	Array table; // the bulkhead room's turret rows (native challenge_spawns)
};
struct Trigger {
	int64_t oid = 0;
	std::array<double, 4> rect{ 0, 0, 0, 0 };
	std::vector<size_t> sites;
	bool fired = false;
};
struct Spawner {
	int64_t oid = 0;
	std::array<double, 4> rect{ 0, 0, 0, 0 };
	bool active = false, full = false;
	double next = 0;
	int64_t capacity = 1;
	std::vector<int64_t> alive;
};
bool retail = false;
std::vector<BarricadeSite> sites;
std::vector<Trigger> triggers;
// USER-REPORTED (2026-11-21, relayed): "It seems as though warping through traps
// doesn't activate them, as it should." A box also fires when a player's box
// went through it since the last step (fullrun_trap_triggers.h PlayerSweep).
fullrun::PlayerSweep sweep;
std::vector<Barricade> barricades;
std::map<int64_t, size_t> barricade_of; // turret -> barricade
std::vector<Spawner> spawners;

static std::array<double, 4> actor_rect(const Actor *row) {
	return { row->pos[0], row->pos[1], num(row->props.get("wmp", (int64_t)0)), num(row->props.get("hmp", (int64_t)0)) };
}
static double rect_gap(const std::array<double, 4> &a, const std::array<double, 4> &b) {
	double dx = std::max({ b[0] - (a[0] + a[2]), a[0] - (b[0] + b[2]), 0. });
	double dy = std::max({ b[1] - (a[1] + a[3]), a[1] - (b[1] + b[3]), 0. });
	return py::hypot(dx, dy);
}
static std::array<double, 4> rect_union(const std::array<double, 4> &a, const std::array<double, 4> &b) {
	double x0 = std::min(a[0], b[0]), y0 = std::min(a[1], b[1]);
	double x1 = std::max(a[0] + a[2], b[0] + b[2]), y1 = std::max(a[1] + a[3], b[1] + b[3]);
	return { x0, y0, x1 - x0, y1 - y0 };
}
static bool barricade_block(const String &vid) { return vid == "lab.bulkhead" || vid == "lab.bbulkhead" || vid == "lab.bulkheadh"; }

// a point strictly inside static terrain other than `skip` and barricade blocks
bool terrain_at(double x, double y, int64_t skip) {
	for (const auto &s : solid_rows(host)) {
		if (s.oid == skip) {
			continue;
		}
		Actor *row = host->actor(s.oid);
		if (row == nullptr || barricade_block(row->vid)) {
			continue;
		}
		if (x > s.x && x < s.x + s.w && y > s.y && y < s.y + s.h) {
			return true;
		}
	}
	return false;
}

// block k's resting top-left, and the point on the edge it shares with block k-1
std::array<double, 2> block_final(const Barricade &b, int64_t k) {
	Actor *gen = host->actor(b.builder);
	auto g = actor_rect(gen);
	if (b.vertical) {
		return { g[0] + g[2] / 2 - 16384, g[1] + g[3] + 24576. * (double)k };
	}
	double y = g[1] + 5632;
	return b.direction > 0 ? std::array<double, 2>{ g[0] + g[2] - 2048 + 26624. * (double)k, y }
						   : std::array<double, 2>{ g[0] + 2048 - 26624. * (double)(k + 1), y };
}
bool block_blocked(const Barricade &b, int64_t k) {
	if (k >= BARRICADE_MAX_BLOCKS) {
		return true;
	}
	auto f = block_final(b, k);
	if (b.vertical) {
		return terrain_at(f[0] + 16384, f[1] + 1, b.builder);
	}
	return b.direction > 0 ? terrain_at(f[0] + 1, f[1] + 16384, b.builder) : terrain_at(f[0] + 26624 - 1, f[1] + 16384, b.builder);
}

void retail_prepare() {
	retail = host->pack != nullptr && host->pack->game;
	if (!retail) {
		return;
	}
	std::vector<std::array<double, 4>> doors;
	std::vector<int64_t> vertical, horizontal;
	for (int64_t oid : host->actors.order) {
		Actor *row = host->actor(oid);
		std::string vid = py::utf8(row->vid);
		if (vid.find("door") != std::string::npos || vid.find("gate") != std::string::npos || vid == "lobbyportal") {
			doors.push_back(actor_rect(row));
		} else if (vid == "lab.bulkgen") {
			vertical.push_back(oid);
		} else if (vid == "lab.bulkgenh") {
			horizontal.push_back(oid);
		} else if (vid == "lab.zombiespawner") {
			Spawner s;
			s.oid = oid;
			s.rect = actor_rect(row);
			s.capacity = std::max((int64_t)1, (int64_t)std::floor(s.rect[2] / 24576.)); // INFERRED: 24576 -> 1, 81920 -> 3 MEASURED
			spawners.push_back(s);
		}
	}
	for (int64_t oid : vertical) {
		BarricadeSite site;
		site.gen = oid;
		site.vertical = true;
		Barricade probe;
		probe.builder = oid;
		probe.vertical = true;
		int64_t n = 0;
		while (!block_blocked(probe, n)) {
			n += 1;
		}
		// USER-REPORTED 2026-11-21 (tl_run): "the extending traps like that above
		// very long drops just never activate". MEASURED (ETL 32 and normal TL 12
		// fresh rooms): a column is built exactly to the solid floor below (4, 5
		// or 6 blocks, 50 of 50; through lab.ledge platforms), and no bulkgen
		// whose drop holds 7+ blocks (17) or 3 or fewer (22) ever fired, though
		// a trigger beside 13 of them did. Those gens stay idle.
		if (n < BARRICADE_MIN_BLOCKS || n > BARRICADE_MAX_COLUMN) {
			continue;
		}
		auto f = block_final(probe, 0);
		site.region = rect_union(actor_rect(host->actor(oid)), { f[0], f[1], 32768., 24576. * (double)std::max((int64_t)1, n) });
		sites.push_back(site);
	}
	// USER-REPORTED 2026-11-21: "the horizontal traps like that don't exist in
	// regular tl". MEASURED: normal TL's 12 fresh rooms hold 62 lab.bulkgenh and
	// never built a lab.bulkheadh; ETL's built 240. So they build only in the
	// Elite run (Pack::elite, set by ETL's pack; tl_run's is not).
	if (!host->pack->elite) {
		horizontal.clear();
	}
	std::set<int64_t> paired;
	for (int64_t oid : horizontal) {
		Actor *row = host->actor(oid);
		if (py::eq(row->props.get("facing", (int64_t)0), (int64_t)180)) {
			continue;
		}
		// the facing (180) bulkgenh to its right on the same row
		int64_t partner = 0;
		double best = INF;
		for (int64_t other : horizontal) {
			Actor *o = host->actor(other);
			if (other == oid || !py::eq(o->props.get("facing", (int64_t)0), (int64_t)180) || std::fabs(o->pos[1] - row->pos[1]) > 8192 ||
					o->pos[0] <= row->pos[0] || o->pos[0] - row->pos[0] >= best) {
				continue;
			}
			partner = other;
			best = o->pos[0] - row->pos[0];
		}
		BarricadeSite site;
		site.gen = oid;
		site.partner = partner;
		site.vertical = false;
		site.region = actor_rect(row);
		if (partner) {
			paired.insert(partner);
			site.region = rect_union(site.region, actor_rect(host->actor(partner)));
		}
		sites.push_back(site);
	}
	for (int64_t oid : horizontal) {
		Actor *row = host->actor(oid);
		if (py::eq(row->props.get("facing", (int64_t)0), (int64_t)180) && !paired.count(oid)) {
			BarricadeSite site;
			site.gen = oid;
			site.vertical = false;
			site.region = actor_rect(row);
			sites.push_back(site);
		}
	}
	for (int64_t oid : host->actors.order) {
		Actor *row = host->actor(oid);
		if (!row->vid.is_empty() || !py::eq(row->props.get("trigger", Variant()), (int64_t)1)) {
			continue;
		}
		Trigger t;
		t.oid = oid;
		t.rect = actor_rect(row);
		if (t.rect[2] <= 0 || t.rect[3] <= 0) {
			continue;
		}
		bool door = false;
		for (const auto &d : doors) {
			if (rect_gap(d, t.rect) <= 0) {
				door = true;
			}
		}
		if (door) {
			continue; // the doors' own triggers
		}
		for (size_t i = 0; i < sites.size(); i++) {
			if (rect_gap(sites[i].region, t.rect) <= BARRICADE_LINK) {
				t.sites.push_back(i);
			}
		}
		// USER-REPORTED 2026-11-21: "When they walk over a trap trigger (which
		// they can see with sbpe) in the real game, the trap trigger and the
		// purple box which identify it dissapear". MEASURED (every invisible
		// trigger, both capture sets): none is ever removed; a walked-into one
		// goes TRIGGER 1 -> 0 (Elite 117, TL 26), a door's own 1 -> 255 (Elite
		// 29, TL 12); nothing else is sent for them. Ours cleared only the
		// barricades' triggers; now every non-door trigger clears on entry
		// (TRIGGER reaches the client since fullrun_wire.cpp's property 27).
		triggers.push_back(t);
	}
}

void start_barricade(int64_t builder, bool vertical, int64_t direction, const Array &table = Array()) {
	Barricade b;
	b.builder = builder;
	b.vertical = vertical;
	b.direction = direction;
	b.next_block = now;
	b.next_turret = now + BARRICADE_TURRET_DELAY;
	b.table = table;
	barricades.push_back(b);
	count("barricades");
}

void fire_site(BarricadeSite &site, const std::array<double, 4> &trigger) {
	site.fired = true;
	if (site.vertical) {
		start_barricade(site.gen, true, 1);
		return;
	}
	int64_t builder = site.gen;
	int64_t direction = py::eq(host->actor(site.gen)->props.get("facing", (int64_t)0), (int64_t)180) ? -1 : 1;
	if (site.partner && host->actor(site.partner) != nullptr) {
		// INFERRED (2 of 3 recorded pairs): the gen nearer the trigger builds
		if (rect_gap(actor_rect(host->actor(site.partner)), trigger) < rect_gap(actor_rect(host->actor(site.gen)), trigger)) {
			builder = site.partner;
			direction = -1;
		}
	}
	start_barricade(builder, false, direction);
}

void place_turrets(size_t index) {
	Barricade &b = barricades[index];
	if (b.rows >= b.finals.size() || host->actor(b.blocks[b.rows]) == nullptr) {
		b.rows = b.finals.size();
		return;
	}
	auto f = b.finals[b.rows];
	struct Spec {
		String vid, after;
		std::array<double, 2> at, to;
		int64_t facing;
	};
	std::vector<Spec> list;
	// USER-REPORTED 2026-11-21: normal TL's extending traps "should only have
	// the orange trap type not the green ones". MEASURED: normal TL's
	// barricade turrets are all plain lab.turretv (the pulse ...p variants are
	// Elite-only), so outside Elite a pulse variant becomes its plain kind.
	const bool elite = host->pack->elite;
	auto pulse = [&](const char *plain, const char *p) { return String(elite && host->rng.uniform(0., 1.) < .5 ? p : plain); };
	auto plain_kind = [&](const String &vid) { return !elite && vid.ends_with("p") && vid.begins_with("lab.turret") ? vid.substr(0, vid.length() - 1) : vid; };
	if (!b.table.is_empty()) {
		for (int64_t i = 0; i < b.table.size(); i++) {
			Dictionary item = b.table[i];
			Array at = item["position"];
			if (num(at[1]) != f[1]) {
				continue;
			}
			Dictionary to = dict_or_empty(dict_or_empty(item.get("deploy_move", Variant())).get("to", Variant()));
			list.push_back({ (String)((Dictionary)item["props"])["vid"], plain_kind(item["vid_after"]), { num(at[0]), num(at[1]) },
					{ pnum(to, "xmp", num(at[0])), pnum(to, "ymp", num(at[1])) }, py::to_int(item["facing"]) });
		}
	} else if (b.vertical) {
		list.push_back({ "lab.turretv", pulse("lab.turretv", "lab.turretvp"), { f[0], f[1] }, { f[0] - 8192, f[1] }, 180 });
		list.push_back({ "lab.turretv", pulse("lab.turretv", "lab.turretvp"), { f[0] + 24576, f[1] }, { f[0] + 32768, f[1] }, 0 });
	} else {
		list.push_back({ "lab.turreth", pulse("lab.turreth", "lab.turrethp"), { f[0], f[1] }, { f[0], f[1] - 8192 }, 270 });
		list.push_back({ "lab.turreth", pulse("lab.turrethceiling", "lab.turrethceilingp"), { f[0], f[1] + 24576 }, { f[0], f[1] + 32768 }, 90 });
	}
	for (const Spec &s : list) {
		// MEASURED: created at 1 hp, removetype 0, no MAXHITPOINTS, and never
		// sent another hit-point value: the client's own number runs below 0
		// (blue, no health shown). USER-REPORTED 2026-11-21: "ETL and TL
		// barricades shouldn't show their actual health, should just be blue".
		// The hits still reach the pool: the server credits a module's rows
		// below 0 (retail_game.gd, report 136 negative-rows=1).
		int64_t child = host->create(s.vid, s.at[0], s.at[1], b.builder, dict({ { "hitpoints", (int64_t)1 }, { "removetype", (int64_t)0 } }));
		add_actor(child);
		set_prop(host, child, "facing", s.facing);
		attack(child, 3, 594);
		if (s.after != s.vid) {
			set_prop(host, child, "vid", s.after);
		}
		set_move(child, dict({ { "to", dict({ { "xmp", py::round(s.to[0]) }, { "ymp", py::round(s.to[1]) }, { "dt", (int64_t)500 } }) } }));
		states.find(child)->next = now + 1.070;
		b.turrets.push_back(child);
		barricade_of[child] = index;
		if (challenge) {
			challenge->spawned.push_back(child);
		}
	}
	b.rows += 1;
}

void step_barricade(size_t index) {
	Barricade &b = barricades[index];
	if (b.done || host->actor(b.builder) == nullptr) {
		return;
	}
	if (b.building && now + 1e-9 >= b.next_block) {
		int64_t k = (int64_t)b.blocks.size();
		if (block_blocked(b, k)) {
			b.building = false;
		} else {
			bool last = block_blocked(b, k + 1);
			String vid = !b.vertical ? "lab.bulkheadh" : last ? "lab.bbulkhead" : "lab.bulkhead";
			auto f = block_final(b, k);
			std::array<double, 2> from = b.vertical ? std::array<double, 2>{ f[0], f[1] - 24576 } : std::array<double, 2>{ f[0] - 26624. * (double)b.direction, f[1] };
			Dictionary changes;
			if (!b.vertical && b.direction < 0) {
				changes["facing"] = (int64_t)180;
			}
			int64_t child = host->create(vid, from[0], from[1], b.builder, changes);
			add_actor(child);
			if (vid != "lab.bbulkhead") {
				// MEASURED: lab.bulkhead and lab.bulkheadh play 1/462 as they slide
				// out (504 times); lab.bbulkhead never animates (0 in every
				// recording), and the original client crashes (SIGSEGV in
				// WorldObject::animData) on an animation its sprite lacks
				attack(child, 1, 462);
			}
			presentation_of(host)->sound(child, "lab.bulkhead", "f:" + repr(now));
			set_move(child, dict({ { "to", dict({ { "xmp", py::round(f[0]) }, { "ymp", py::round(f[1]) }, { "dt", (int64_t)80 } }) } }));
			geometry_changed(host);
			b.blocks.push_back(child);
			b.finals.push_back(f);
			b.next_block += BARRICADE_BLOCK_PERIOD;
			if (last) {
				b.building = false;
			}
		}
	}
	if (b.rows < b.finals.size() && now + 1e-9 >= b.next_turret) {
		place_turrets(index);
		b.next_turret += BARRICADE_TURRET_PERIOD;
	}
}

void break_barricade(size_t index) {
	Barricade &b = barricades[index];
	b.done = true;
	b.building = false;
	b.rows = b.finals.size();
	for (auto it = b.turrets.rbegin(); it != b.turrets.rend(); ++it) {
		barricade_of.erase(*it);
		if (host->actor(*it) != nullptr && !retired.count(*it)) {
			retire(*it, "HITPOINTS");
		}
	}
	for (size_t i = b.blocks.size(); i-- > 0;) {
		if (host->actor(b.blocks[i]) != nullptr && !retired.count(b.blocks[i])) {
			retire(b.blocks[i], i == 0 ? "INTERNAL" : "HITPOINTS");
		}
	}
	geometry_changed(host);
	count("barricades_broken");
}

void retail_spawner(Spawner &s) {
	std::vector<int64_t> alive;
	for (int64_t z : s.alive) {
		if (host->actor(z) != nullptr) {
			alive.push_back(z);
		}
	}
	if (s.full && (int64_t)alive.size() < s.capacity) {
		s.full = false;
		s.next = std::max(s.next, now + SPAWNER_REFILL);
	}
	s.alive = alive;
	if (!s.active) {
		const PlayerState *p = nearest(host, { s.rect[0] + s.rect[2] / 2, s.rect[1] + s.rect[3] / 2 });
		if (p == nullptr || rect_gap(s.rect, { center(p)[0], center(p)[1], 0., 0. }) > SPAWNER_WAKE) {
			return;
		}
		s.active = true;
		s.next = now;
	}
	if ((int64_t)s.alive.size() >= s.capacity) {
		s.full = true;
		return;
	}
	if (now + 1e-9 < s.next) {
		return;
	}
	bool big = host->rng.uniform(0., 1.) < SPAWNER_BIG;
	double zw = big ? 24576. : 16384., zh = big ? 40960. : 24576.;
	double left = s.rect[0], right = s.rect[0] + s.rect[2] - zw;
	double x = std::floor(host->rng.uniform(left, std::max(left, right)));
	auto *enemies = static_cast<Enemies *>(host->enemies.get());
	s.alive.push_back(enemies->add_riser(big, { x, s.rect[1] - zh }, s.oid, left, right));
	s.next = now + SPAWNER_PERIOD;
}

void retail_step() {
	if (!retail) {
		return;
	}
	sweep.update(players(host));
	for (Trigger &t : triggers) {
		if (t.fired) {
			continue;
		}
		for (const PlayerState *p : players(host)) {
			if (sweep.touches(p, t.rect[0], t.rect[1], t.rect[2], t.rect[3])) {
				t.fired = true;
				break;
			}
		}
		if (!t.fired) {
			continue;
		}
		set_prop(host, t.oid, "trigger", (int64_t)0);
		for (size_t i : t.sites) {
			if (!sites[i].fired) {
				fire_site(sites[i], t.rect);
			}
		}
	}
	for (size_t i = 0; i < barricades.size(); i++) {
		step_barricade(i);
	}
	for (Spawner &s : spawners) {
		retail_spawner(s);
	}
}

// the bulkhead room's switch: the barricade on its bulkgen, with its table
bool retail_challenge() {
	if (!retail) {
		return false;
	}
	for (int64_t oid : host->actors.order) {
		if (host->actor(oid)->vid != "lab.bulkgen") {
			continue;
		}
		Dictionary metadata = host->recipe.get("metadata", Dictionary());
		Variant role = metadata.has("source_role") ? metadata["source_role"] : host->recipe.get("role", "bulkhead_1");
		Dictionary spawns = native["challenge_spawns"];
		Array table = spawns.has(role) ? (Array)spawns[role] : (Array)spawns["bulkhead_1"];
		start_barricade(oid, true, 1, table);
		for (BarricadeSite &site : sites) {
			if (site.gen == oid) {
				site.fired = true;
			}
		}
		return true;
	}
	return false;
}

// feedback's first look: a barricade turret's damage goes to its pool
bool retail_feedback(const Dictionary &event) {
	if (barricade_of.empty()) {
		return false;
	}
	Variant victim = event.has("victim") ? event["victim"] : event.get("objid", (int64_t)0);
	int64_t oid = py::truthy(victim) ? py::to_int(victim) : 0;
	auto f = barricade_of.find(oid);
	if (f == barricade_of.end()) {
		return false;
	}
	Variant identity = event.has("event_id") ? event["event_id"] : event.get("seq", Variant());
	if (identity.get_type() != Variant::NIL) {
		auto key = std::make_tuple(py::utf8(py::to_str(event.get("kind", Variant()))), oid, py::utf8(py::to_str(identity)));
		if (seen.count(key)) {
			return true;
		}
		seen.insert(key);
	}
	if (py::to_str(event.get("kind", Variant())) == "damage") {
		Barricade &b = barricades[f->second];
		b.pool += std::max((int64_t)0, py::to_int(event.get("value", (int64_t)0)));
		if (!b.done && b.pool >= BARRICADE_POOL) {
			break_barricade(f->second);
		}
	}
	return true;
}

// status(): only in game runs (the reference rooms' status is unchanged)
void retail_status(Dictionary &out) {
	if (!retail) {
		return;
	}
	Array list;
	for (const Barricade &b : barricades) {
		Array blocks, guns;
		for (int64_t oid : b.blocks) {
			blocks.push_back(oid);
		}
		for (int64_t oid : b.turrets) {
			guns.push_back(oid);
		}
		list.push_back(dict({ { "builder", b.builder }, { "blocks", blocks }, { "turrets", guns }, { "pool", b.pool }, { "done", b.done } }));
	}
	out["barricades"] = list;
	int64_t armed = 0, linked = 0, open_traps = 0;
	for (const Trigger &t : triggers) {
		if (!t.sites.empty()) {
			linked += 1;
			armed += t.fired ? 0 : 1;
		}
		open_traps += t.fired ? 0 : 1;
	}
	out["barricade_triggers"] = dict({ { "armed", armed }, { "total", linked } });
	out["trap_triggers"] = dict({ { "armed", open_traps }, { "total", (int64_t)triggers.size() } });
	int64_t active = 0;
	for (const Spawner &s : spawners) {
		active += s.active ? 1 : 0;
	}
	out["spawners"] = dict({ { "active", active }, { "total", (int64_t)spawners.size() } });
}

// ---- the falling blocks (lab.bouldergen; game runs only) --------------------
// USER-REPORTED 2026-11-21: "the trap in etl that drops a big block that
// slowly drops down through the platforms is broken, it drops only part of
// the block". MEASURED (89 drops from 29 bouldergens, 98304x32768, in the
// fresh rooms): a bouldergen keeps one kind — either one lab.boulder
// (98304x28672, the gen's whole width, animation 1/462; 10 of 29 gens) or two
// of the three lab.boulders slots (32768x32768 at +0 / +32768 / +65536;
// pairs {32768, 65536} 45, {0, 32768} 25, {0, 65536} 19 of 89; 19 gens) —
// at the gen's x, y + 9728, with lab.bulkheaddown on the gen. CORRECTED
// 2026-11-21 (USER-REPORTED after the deploy: "the traps that drop heavy
// blocks that slowly fall do not work"; ours left them hanging in the gen):
// the server does move them. MEASURED (194 drops): each holds 5.42 s (p10
// 5.38, p90 5.45), then falls (MOVE steps, ~340,000 mp/s^2), lands on the
// platform below (POSE 4), bounces (POSE 3; ~0.6 of the impact speed, capped
// by a ceiling) and lands again, and after the third landing (1157 of 1323
// passes; 1.0 s after the first, p10/p90 0.97/1.03) drops through it (POSE 1
// and a MOVE 256 mp lower), falling to the next (up to 25 platforms). The
// server removes them (INTERNAL) 12.7 s after the drop (lab.boulder:
// 12.67-12.85 s; lab.boulders 6-14 s, INFERRED the same) and drops again
// 4.2-6.8 s later (BOULDER_REDROP, the middle). Ours dropped one
// lab.boulders, a third of the block, and flew it down itself.
// INFERRED: first drop with a player within 1000 px (the reference generator's
// rule; first drops came 38k-351k from the nearest player).
static constexpr double BOULDER_REMOVE = 12.7, BOULDER_REDROP = 5.5, BOULDER_WHOLE = 10. / 29.;
static constexpr double BOULDER_HOLD = 5.42, BOULDER_G = 340000., BOULDER_E = .6, BOULDER_PASS = 256., BOULDER_MIN_BOUNCE = 30000., BOULDER_SETTLE = 1.;
struct BoulderGen {
	int kind = 0; // 1: lab.boulder, 2: lab.boulders
	std::vector<int64_t> pieces;
	double remove_at = 0, next = 0, falls_at = 0, last = 0;
};
std::map<int64_t, BoulderGen> boulder_gens;
struct BoulderFall {
	double vy = 0, landed_at = -1;
	int landings = 0;
	bool pass = false, resting = false;
};
std::map<int64_t, BoulderFall> boulder_falls;
bool boulder_part(int64_t oid) const {
	for (const auto &kv : boulder_gens) {
		if (kv.first == oid || std::find(kv.second.pieces.begin(), kv.second.pieces.end(), oid) != kv.second.pieces.end()) {
			return true;
		}
	}
	return false;
}
// terrain a falling block lands on or bumps into (walls, ledges, gens), not the boulder traps' own
bool boulder_surface(int64_t oid, const Actor *s) const {
	if (s == nullptr || retired.count(oid) || boulder_part(oid)) {
		return false;
	}
	Variant tt = s->props.get("terraintype", Variant());
	return py::eq(tt, (int64_t)1) || py::eq(tt, (int64_t)2);
}
void step_boulder(int64_t piece, double dt) {
	Actor *row = host->actor(piece);
	if (row == nullptr || retired.count(piece) || dt <= 0) {
		return;
	}
	BoulderFall &f = boulder_falls[piece];
	Rect r = rect(*row);
	if (f.pass) { // through the platform it settled on
		f = BoulderFall();
		move(host, piece, { r.x, r.y + BOULDER_PASS }, dt, (int64_t)1);
		return;
	}
	if (f.resting) { // settled before its second is up
		if (now + 1e-9 >= f.landed_at + BOULDER_SETTLE) {
			f.pass = true;
		}
		return;
	}
	double vy = f.vy + BOULDER_G * dt, y = r.y + vy * dt;
	if (vy < 0) {
		for (int64_t oid : host->actors.order) {
			Actor *s = host->actor(oid);
			if (oid == piece || !boulder_surface(oid, s)) {
				continue;
			}
			Rect q = rect(*s);
			if (q.x < r.x + r.w && r.x < q.x + q.w && q.y + q.h <= r.y && q.y + q.h > y) {
				y = q.y + q.h;
				vy = 0;
			}
		}
	} else {
		double top = INF;
		for (int64_t oid : host->actors.order) {
			Actor *s = host->actor(oid);
			if (oid == piece || !boulder_surface(oid, s)) {
				continue;
			}
			Rect q = rect(*s);
			if (q.x < r.x + r.w && r.x < q.x + q.w && q.y >= r.y + r.h && q.y < y + r.h) {
				top = std::min(top, q.y);
			}
		}
		if (top < INF) {
			f.landings += 1;
			if (f.landed_at < 0) {
				f.landed_at = now;
			}
			double up = vy * BOULDER_E;
			f.vy = 0;
			if (now + 1e-9 >= f.landed_at + BOULDER_SETTLE - .1) {
				f.pass = true; // its second on the platform is up: through on the next step
			} else if (up < BOULDER_MIN_BOUNCE) {
				f.resting = true;
			} else {
				f.vy = -up;
			}
			move(host, piece, { r.x, top - r.h }, dt, (int64_t)4);
			return;
		}
	}
	f.vy = vy;
	move(host, piece, { r.x, y }, dt, vy < 0 ? Variant((int64_t)3) : Variant());
}
void retail_bouldergen(int64_t oid) {
	Actor *row = host->actor(oid);
	BoulderGen &g = boulder_gens[oid];
	double dt = std::max(0., now - g.last);
	g.last = now;
	if (!g.pieces.empty()) {
		if (now + 1e-9 >= g.falls_at && now + 1e-9 < g.remove_at) {
			for (int64_t piece : std::vector<int64_t>(g.pieces)) {
				step_boulder(piece, dt);
			}
		}
		if (now + 1e-9 >= g.remove_at) {
			for (int64_t piece : g.pieces) {
				boulder_falls.erase(piece);
				if (host->actor(piece) != nullptr && !retired.count(piece)) {
					retire(piece, "INTERNAL");
				}
			}
			g.pieces.clear();
			g.next = now + BOULDER_REDROP;
			geometry_changed(host);
		}
		return;
	}
	if (row == nullptr || now + 1e-9 < g.next) {
		return;
	}
	Rect r = rect(*row);
	const PlayerState *target = nearest(host, { r.x + r.w / 2, r.y + r.h / 2 });
	if (target == nullptr || dist(center(target), { r.x + r.w / 2, r.y + r.h / 2 }) > 1000 * 256) {
		return;
	}
	if (g.kind == 0) {
		g.kind = host->rng.uniform(0., 1.) < BOULDER_WHOLE ? 1 : 2;
	}
	double y = r.y + 9728;
	if (g.kind == 1) {
		int64_t piece = host->create("lab.boulder", r.x, y, oid);
		attack(piece, 1, 462);
		g.pieces.push_back(piece);
	} else {
		double roll = host->rng.uniform(0., 89.);
		std::array<double, 2> slots = roll < 45 ? std::array<double, 2>{ 32768., 65536. } : roll < 70 ? std::array<double, 2>{ 0., 32768. } : std::array<double, 2>{ 0., 65536. };
		// MEASURED (89 of 89 pairs): the left piece is mirrored (facing 180), the
		// right one not: the two halves make one block. USER-REPORTED 2026-11-21:
		// "the art for the dropping blocks is wrong. It looks like it is cut off
		// on the left side of the block" (both halves were sent unmirrored)
		for (double dx : slots) {
			Dictionary changes;
			if (dx == slots[0]) {
				changes["facing"] = (int64_t)180;
			}
			g.pieces.push_back(host->create("lab.boulders", r.x + dx, y, oid, changes));
		}
	}
	presentation_of(host)->sound(oid, "lab.bulkheaddown", "f:" + repr(now));
	g.remove_at = now + BOULDER_REMOVE;
	g.falls_at = now + BOULDER_HOLD;
	geometry_changed(host);
	count("boulder_drops");
}
