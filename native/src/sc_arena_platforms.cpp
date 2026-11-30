#include "sc_arena_platforms.h"

#include <godot_cpp/templates/sort_array.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <utility>

using godot::Rect2;
using godot::Vector2;
using godot::real_t;

namespace sc_arena {
namespace {

constexpr double tau = 6.28318530717958647692;
constexpr double blast_seconds = 2.4, blast_distance = 110.0;
constexpr double velocity_unit = 131.072, acceleration_unit = 1000.0 / velocity_unit;
constexpr real_t half = 0.5;
const Vector2 ledge_start(352, 1360), ledge_size(736, 64), half_size(368, 64);
const Vector2 corners[] = {{500, 600}, {935, 600}, {935, 1210}, {500, 1210}};

// MEASURED (2026-09-22, SCArena): 3612 paths from the nine recordings.
// Each corner independently draws the offset from the recorded inverse CDF.
constexpr double offset_p[] = {0, .005, .01, .02, .03, .04, .05, .1, .15, .2, .25, .3, .35, .4, .45, .5,
	.55, .6, .65, .7, .75, .8, .85, .9, .95, .96, .97, .98, .99, .995, 1};
constexpr double offset_x[] = {-78.5, -59.9, -55, -49.5, -45, -42.5, -40.5, -33.5, -29, -25, -21.5, -17.5, -14,
	-10.5, -7.5, -4, -.5, 2.5, 6, 9.5, 13, 17, 21, 26, 32.5, 34.5, 37, 41.5, 47.5, 52.5, 70};
constexpr double offset_y[] = {-95.5, -65.5, -61, -54, -48.8, -45, -42, -36, -32, -27.5, -24, -20, -16,
	-12.5, -9, -5.5, -2, 2, 5.5, 9, 13, 17, 21.5, 28.5, 64.8, 73.5, 83.5, 94, 105.5, 112.5, 123};
// MEASURED (SCFormations.SIDES_*): inverse CDFs of the side slots.
constexpr double side_x[2][21] = {
	{384, 407.6, 422.5, 428, 434.5, 440.5, 445, 447.5, 451, 453.9, 457, 461, 464.5, 468.4, 473, 477, 480.5, 483.9, 495.5, 504.5, 528},
	{864, 881.8, 892.6, 899.5, 905, 910.5, 914, 917, 920, 923.2, 927, 930.5, 934, 937.5, 941, 945, 949, 954.1, 958.9, 968.4, 988.5},
};
constexpr double side_y[] = {831, 840.2, 849, 853.6, 860, 867, 872.2, 877.8, 886, 894.5, 901, 906, 915,
	921.1, 926, 932.5, 937.5, 943, 950.5, 954.8, 965.5};

template <size_t N>
double draw(const double (&table)[N], godot::RandomNumberGenerator &rng) {
	const double u = double(rng.randf()) * (N - 1);
	const size_t i = std::min(size_t(u), N - 2);
	return table[i] + (table[i + 1] - table[i]) * (u - double(i));
}

double draw_offset(const double (&table)[std::size(offset_p)], godot::RandomNumberGenerator &rng) {
	const double u = rng.randf();
	const auto upper = std::lower_bound(std::begin(offset_p) + 1, std::end(offset_p), u);
	const size_t i = size_t(upper - std::begin(offset_p) - 1);
	const double f = (u - offset_p[i]) / (offset_p[i + 1] - offset_p[i]);
	return table[i] + (table[i + 1] - table[i]) * f;
}

Vector2 unit(double angle) {
	return Vector2(real_t(std::cos(angle)), real_t(std::sin(angle)));
}

template <typename T>
void shuffle(std::vector<T> &items, godot::RandomNumberGenerator &rng) {
	for (size_t end = items.size(); end > 1; --end) {
		const size_t j = size_t(rng.randi_range(0, int32_t(end - 1)));
		std::swap(items[j], items[end - 1]);
	}
}

struct ByCentreX {
	bool operator()(const Platforms::Piece *a, const Platforms::Piece *b) const {
		return a->centre().x < b->centre().x;
	}
};

} // namespace

Vector2 Platforms::Piece::centre() const { return position + size * half; }

void Platforms::Piece::plan(std::deque<Leg> legs) {
	path = std::move(legs);
	leg_from = position;
	leg_elapsed = 0;
	ring.radius = 0;
	blast_left = 0;
}

void Platforms::Piece::blast(Vector2 velocity, double seconds, bool steady) {
	path.clear();
	ring.radius = 0;
	blast_velocity = velocity;
	blast_left = seconds;
	blast_steady = steady;
}

void Platforms::Piece::step(double dt) {
	previous = position;
	if (ring.radius > 0) {
		ring.angle += ring.omega * dt;
		position = ring.centre + unit(ring.angle) * real_t(ring.radius) - size * half;
		return;
	}
	if (blast_left > 0) {
		const double f = blast_steady ? 1 : std::clamp(blast_left / blast_seconds, 0.0, 1.0);
		position += blast_velocity * real_t(f) * real_t(dt);
		blast_left -= dt;
		return;
	}
	while (dt > 0 && !path.empty()) {
		const Leg &leg = path.front();
		const double seconds = std::max(leg.seconds, 0.0001);
		const double need = seconds - leg_elapsed;
		if (dt < need) {
			leg_elapsed += dt;
			position = leg_from.lerp(leg.to, real_t(leg_elapsed / seconds));
			return;
		}
		dt -= need;
		position = leg_from = leg.to;
		leg_elapsed = 0;
		path.pop_front();
	}
}

Platforms::Platforms(uint64_t seed) {
	rng.instantiate();
	rng->set_seed(seed);
	add(ledge_start, ledge_size, false);
}

Platforms::Piece &Platforms::add(Vector2 at, Vector2 size, bool one_way) {
	bodies.push_back({next_serial++, at, size, at, one_way});
	return bodies.back();
}

bool Platforms::all_arrived() const {
	return std::all_of(bodies.begin(), bodies.end(), [](const Piece &piece) { return piece.arrived(); });
}

Rect2 Platforms::cloud() const {
	if (bodies.empty()) return {};
	Rect2 out = bodies.front().box();
	for (size_t i = 1; i < bodies.size(); ++i) out = out.merge(bodies[i].box());
	return out;
}

double Platforms::speed() const {
	// MEASURED: 76.3 logical px/s, +25% of base for each phase past 1.
	return 76.3 * (1 + 0.25 * double(std::clamp(phase, 1, 5) - 1));
}

void Platforms::step(double dt) {
	for (Piece &piece : bodies) piece.step(dt);
	for (Particle &particle : debris) {
		particle.age += dt;
		if (particle.age >= 10) continue;
		particle.velocity.y = real_t(std::min(particle.velocity.y + particle.gravity * dt, 25000.0 / velocity_unit));
		particle.position += particle.velocity * real_t(dt);
	}
	debris.erase(std::remove_if(debris.begin(), debris.end(), [](const Particle &p) { return p.age >= 10; }), debris.end());
}

void Platforms::burst(const Rect2 &box, int count) {
	// MEASURED (SC_BOSS_MEASURED.md 10, 11.3): scboss.particle, 4x4,
	// 10 s life. Wire vx +/-5000, vy upward 5000-25000, gravity 6-10.
	const Vector2 end = box.get_end() - Vector2(4, 4);
	for (int i = 0; i < count; ++i) {
		const real_t x = rng->randf_range(box.position.x, end.x);
		const real_t y = rng->randf_range(box.position.y, end.y);
		const real_t vx = rng->randf_range(real_t(-5000 / velocity_unit), real_t(5000 / velocity_unit));
		const real_t vy = -rng->randf_range(real_t(5000 / velocity_unit), real_t(25000 / velocity_unit));
		const double gravity = rng->randi_range(6, 10) * acceleration_unit;
		debris.push_back({next_serial++, {x, y}, {vx, vy}, gravity});
	}
	thrown += count;
}

Vector2 Platforms::random_blast() {
	return unit(rng->randf_range(0.0f, real_t(tau))) * real_t(2 * blast_distance / blast_seconds);
}

void Platforms::break_ledge() {
	if (stage != Stage::ledge) return;
	burst(Rect2(ledge_start, ledge_size), 294);
	bodies.clear();
	for (int side = 0; side < 2; ++side) {
		Piece &piece = add(ledge_start + Vector2(half_size.x * side, 0), half_size, false);
		piece.side = side;
		// MEASURED: phase-1 drift 110-117 px; the direction is INFERRED uniform.
		const double a = rng->randf_range(0.0f, real_t(tau));
		const double reach = rng->randf_range(110.1f, 117.5f);
		piece.blast(unit(a) * real_t(76.3), reach / 76.3, true);
	}
	stage = Stage::halves;
}

void Platforms::send_halves(const std::array<Vector2, 2> &targets) {
	for (Piece &piece : bodies) {
		const Vector2 target = targets[piece.side];
		const double dx = rng->randf_range(-30.0f, 29.0f);
		const real_t y = rng->randf_range(1106.5f, 1168.5f);
		plan(piece, {Vector2(real_t(double(target.x) + dx), y), target});
	}
}

void Platforms::shatter_half(size_t index) {
	const Piece broken = std::move(bodies[index]);
	bodies.erase(bodies.begin() + index);
	burst(broken.box(), 146);
	for (int row = 0; row < 4; ++row) {
		// MEASURED: 23 cells per row and four rows. Widths 48 and 32
		// are about equally common; 16 only fits the final lone cell.
		std::vector<int> widths;
		for (int cells = 23; cells > 0;) {
			const int width = cells >= 3 ? 3 - rng->randi_range(0, 1) : cells;
			widths.push_back(width * 16);
			cells -= width;
		}
		double x = broken.position.x;
		const double y = double(broken.position.y) + row * 16;
		for (int width : widths) {
			Piece &piece = add(Vector2(real_t(x), real_t(y)), Vector2(real_t(width), 16), true);
			piece.side = broken.side;
			piece.blast(random_blast(), blast_seconds);
			x += width;
		}
	}
	if (std::none_of(bodies.begin(), bodies.end(), [](const Piece &p) { return p.size.x >= half_size.x; })) {
		stage = Stage::fragments;
	}
}

void Platforms::resplit_piece(size_t index) {
	Piece &piece = bodies[index];
	piece.resplit_done = true;
	if (resplit_rate < 0) {
		double widths = 0;
		for (const Piece &p : bodies) widths += p.size.x;
		resplit_rate = rng->randi_range(460, 546) / std::max(widths, 1.0);
		resplit_carry = 0;
	}
	resplit_carry += piece.size.x * resplit_rate;
	const int count = int(resplit_carry);
	resplit_carry -= count;
	burst(piece.box(), count);
	// MEASURED: 78% of the 48s and 57% of the 32s split.
	const double chance = piece.size.x >= 48 ? 0.78 : 0.57;
	if (piece.size.x <= 16 || rng->randf() > chance) {
		piece.blast(random_blast(), blast_seconds);
		return;
	}
	const Rect2 old = piece.box();
	bodies.erase(bodies.begin() + index);
	const real_t width = old.size.x - 16;
	Piece &first = add(old.position, Vector2(width, 16), true);
	first.resplit_done = true;
	first.blast(random_blast(), blast_seconds);
	Piece &second = add(old.position + Vector2(width, 0), Vector2(16, 16), true);
	second.resplit_done = true;
	second.blast(random_blast(), blast_seconds);
}

int Platforms::scream_contact(const Rect2 &box, bool resplit) {
	std::vector<uint64_t> touching;
	for (const Piece &piece : bodies) {
		if (box.intersects(piece.box())) touching.push_back(piece.serial);
	}
	int broken = 0;
	for (uint64_t serial : touching) {
		const auto it = std::find_if(bodies.begin(), bodies.end(), [serial](const Piece &p) { return p.serial == serial; });
		if (it == bodies.end()) continue;
		const size_t index = size_t(it - bodies.begin());
		if (it->size.x >= half_size.x) shatter_half(index);
		else if (resplit && !it->resplit_done) resplit_piece(index);
		else continue;
		++broken;
	}
	return broken;
}

void Platforms::finish_resplit() {
	std::vector<uint64_t> singles;
	for (const Piece &piece : bodies) {
		if (piece.size.x <= 16) singles.push_back(piece.serial);
	}
	// MEASURED: 15-19 single cells disappear after the second shatter.
	const int lost = std::min(rng->randi_range(15, 19), int(singles.size()));
	for (int i = 0; i < lost; ++i) {
		const size_t victim = size_t(rng->randi_range(0, int32_t(singles.size() - 1)));
		const uint64_t serial = singles[victim];
		singles.erase(singles.begin() + victim);
		bodies.erase(std::find_if(bodies.begin(), bodies.end(), [serial](const Piece &p) { return p.serial == serial; }));
	}
	for (Piece &piece : bodies) piece.resplit_done = false;
	resplit_rate = -1.0;
}

void Platforms::plan(Piece &piece, const std::vector<Vector2> &points) {
	assert(!points.empty());
	// MEASURED: ten sub-legs on the first leg, ramping approach speed.
	constexpr double ramp[] = {.28, .46, .64, .82, 1};
	std::deque<Leg> legs;
	const double cruise = speed();
	Vector2 from = piece.position;
	for (int k = 0; k < 10; ++k) {
		const Vector2 a = from.lerp(points[0], real_t(double(k) / 10));
		const Vector2 b = from.lerp(points[0], real_t(double(k + 1) / 10));
		const double f = k < 5 ? ramp[k] : 1;
		legs.push_back({b, double(a.distance_to(b)) / (cruise * f)});
	}
	from = points[0];
	for (size_t i = 1; i < points.size(); ++i) {
		legs.push_back({points[i], double(from.distance_to(points[i])) / cruise});
		from = points[i];
	}
	piece.plan(std::move(legs));
}

std::vector<Vector2> Platforms::assign(const std::vector<Vector2> &slots, bool ordered) {
	if (ordered) {
		assert(slots.size() == bodies.size());
		return slots;
	}
	if (bodies.empty()) return {};
	assert(!slots.empty());
	std::vector<Vector2> free = slots;
	shuffle(free, *rng.ptr());
	std::vector<Vector2> assignments;
	for (size_t i = 0; i < bodies.size(); ++i) {
		if (free.empty()) {
			assignments.push_back(slots[size_t(rng->randi_range(0, int32_t(slots.size() - 1)))]);
		} else {
			assignments.push_back(free.back());
			free.pop_back();
		}
	}
	return assignments;
}

void Platforms::gather_bar(const std::vector<Vector2> &slots, bool ordered) {
	const auto assigned = assign(slots, ordered);
	for (size_t i = 0; i < bodies.size(); ++i) {
		Piece &piece = bodies[i];
		const Vector2 up(piece.position.x, real_t(corners[0].y + draw_offset(offset_y, *rng.ptr())));
		plan(piece, {up, assigned[i]});
	}
}

void Platforms::route(int from_corner) {
	for (Piece &piece : bodies) {
		std::vector<Vector2> points;
		for (int k = 1; k <= 4; ++k) {
			const real_t dx = real_t(draw_offset(offset_x, *rng.ptr()));
			const real_t dy = real_t(draw_offset(offset_y, *rng.ptr()));
			points.push_back(corners[(from_corner + k) % 4] + Vector2(dx, dy));
		}
		plan(piece, points);
	}
}

void Platforms::form(const std::vector<Vector2> &slots, bool ordered) {
	const auto assigned = assign(slots, ordered);
	for (size_t i = 0; i < bodies.size(); ++i) plan(bodies[i], {assigned[i]});
}

void Platforms::to_sides() {
	std::vector<Piece *> order;
	for (Piece &piece : bodies) order.push_back(&piece);
	godot::SortArray<Piece *, ByCentreX>().sort(order.data(), order.size());
	size_t left_count = order.size() / 2;
	if (order.size() % 2 != 0 && order[left_count]->centre().x < 590.3f + 120) ++left_count;
	for (size_t i = 0; i < order.size(); ++i) order[i]->side = i < left_count ? 0 : 1;
	for (Piece &piece : bodies) {
		const real_t x = real_t(draw(side_x[piece.side], *rng.ptr()));
		const real_t y = real_t(draw(side_y, *rng.ptr()));
		const Vector2 down(piece.position.x, real_t(corners[3].y + draw_offset(offset_y, *rng.ptr())));
		plan(piece, {down, Vector2(x, y)});
	}
}

std::vector<Platforms::Ring> Platforms::rings_entry(const std::vector<std::array<double, 4>> &circles) {
	std::vector<Ring> plan_by_piece;
	std::vector<Piece *> order;
	for (Piece &piece : bodies) order.push_back(&piece);
	shuffle(order, *rng.ptr());
	assert(!circles.empty());
	const size_t k = circles.size(), n = order.size();
	for (size_t i = 0; i < n; ++i) {
		const auto &circle = circles[i % k];
		const size_t on_circle = (n - (i % k) + k - 1) / k;
		const double angle = tau * double(i / k) / double(on_circle) + rng->randf_range(0, 0.0001f);
		const Vector2 centre{real_t(circle[0]), real_t(circle[1])};
		Piece &piece = *order[i];
		const Vector2 at = centre + unit(angle) * real_t(circle[2]) - piece.size * half;
		plan_by_piece.push_back({piece.serial, centre, circle[2], tau / (circle[3] / 1000), angle});
		plan(piece, {at});
	}
	return plan_by_piece;
}

void Platforms::start_rings(const std::vector<Ring> &rings) {
	for (Piece &piece : bodies) {
		const auto ring = std::find_if(rings.begin(), rings.end(), [&](const Ring &r) { return r.piece == piece.serial; });
		if (ring == rings.end()) continue;
		piece.path.clear();
		piece.blast_left = 0;
		piece.ring = *ring;
	}
}

void Platforms::to_line(const std::vector<Vector2> &slots) {
	stage = Stage::line;
	const auto assigned = assign(slots, false);
	const double cruise = speed();
	for (size_t i = 0; i < bodies.size(); ++i) {
		Piece &piece = bodies[i];
		Vector2 at = piece.position;
		std::deque<Leg> legs;
		if (at.y < corners[3].y - 60) {
			const Vector2 down(at.x, corners[3].y - 48);
			legs.push_back({down, double(at.distance_to(down)) / cruise});
			at = down;
		}
		legs.push_back({assigned[i], double(at.distance_to(assigned[i])) / cruise});
		piece.plan(std::move(legs));
	}
}

} // namespace sc_arena
