#include "sc_arena_formations.h"

#include <godot_cpp/templates/sort_array.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <tuple>

using namespace godot;

namespace sc_arena {
namespace {

constexpr double pi = 3.14159265358979323846;

String mode(const String &shape) {
	if (shape == "bar" || shape == "bars_t") return "normal";
	if (shape.begins_with("arrow_")) return "triangle";
	if (shape.begins_with("stair_")) return "ladder";
	if (shape == "cloud_b") return "pachinko";
	return shape;
}

struct AngleLess {
	const std::vector<Vector2> *positions = nullptr;
	Vector2 centre;
	bool operator()(size_t a, size_t b) const {
		return ((*positions)[a] - centre).angle() < ((*positions)[b] - centre).angle();
	}
};

std::vector<size_t> angle_order(const std::vector<Vector2> &positions, Vector2 &centre) {
	for (const Vector2 p : positions) centre += p;
	centre /= real_t(positions.size());
	std::vector<size_t> order(positions.size());
	std::iota(order.begin(), order.end(), size_t(0));
	SortArray<size_t, AngleLess> sort;
	sort.compare = {&positions, centre};
	sort.sort(order.data(), order.size());
	return order;
}

} // namespace

String Formations::weighted(const Dictionary &weights, double nova_odds) {
	const Array keys = weights.keys();
	auto weight = [&](int64_t i) { return double(weights[keys[i]]) * (String(keys[i]) == "nova" ? nova_odds : 1.0); };
	double total = 0;
	for (int64_t i = 0; i < keys.size(); ++i) total += weight(i);
	double draw = rng.randf() * total;
	for (int64_t i = 0; i < keys.size(); ++i) {
		draw -= weight(i);
		if (draw < 0) return keys[i];
	}
	return keys.is_empty() ? String() : String(keys[keys.size() - 1]);
}

String Formations::shape(int slot, const String &side, bool elite) {
	const Dictionary weights = bank["weights"];
	// USER-REQUESTED (2026-11-18): nova weight x2 normal, x4 Elite.
	const String pick = weighted(weights[String::num_int64(slot)], elite ? 4.0 : 2.0);
	if (pick == "triangle") return String("arrow_") + side;
	if (pick == "ladder") return String("stair_") + side;
	if (pick == "normal") return "bars_t";
	if (pick == "pachinko") return "cloud_b";
	return pick;
}

Dictionary Formations::layout(int slot, const String &shape) {
	const Dictionary layouts = bank["layouts"];
	const Dictionary modes = layouts[String::num_int64(slot)];
	const Array variants = modes[mode(shape)];
	return variants[rng.randi_range(0, int32_t(variants.size() - 1))];
}

std::vector<std::array<double, 4>> Formations::circles(const Dictionary &layout) {
	const Dictionary rings = layout["rings"], nova = bank["nova"];
	const Array specs = rings[weighted(nova["ring_weights"])];
	std::vector<std::array<double, 4>> out;
	for (int64_t i = 0; i < specs.size(); ++i) {
		const Array r = specs[i];
		out.push_back({double(r[2]) / 512, double(r[3]) / 512, double(r[0]) / 512, double(r[1])});
	}
	return out;
}

std::vector<Vector2> Formations::points(const std::vector<Platforms::Piece> &pieces, const Array &refs, bool pachinko) const {
	if (pieces.empty() || refs.is_empty()) return {};
	std::vector<Vector2> ours, donors, sizes;
	for (const auto &p : pieces) ours.push_back(p.position);
	for (int64_t i = 0; i < refs.size(); ++i) {
		const Array r = refs[i];
		donors.emplace_back(double(r[0]) / 512, double(r[1]) / 512);
		sizes.emplace_back(double(r[2]) / 1024, double(r[3]) / 1024);
	}
	Vector2 oc, dc;
	const auto order = angle_order(ours, oc), other = angle_order(donors, dc);
	std::vector<Vector2> targets(pieces.size());
	for (size_t i = 0; i < order.size(); ++i) {
		const size_t index = order[i];
		size_t chosen;
		if (i < other.size()) chosen = other[i];
		else {
			const double from = (pieces[index].centre() - oc).angle();
			double best = std::numeric_limits<double>::infinity();
			chosen = other[0];
			for (const size_t candidate : other) {
				const double angle = (donors[candidate] + sizes[candidate] - dc).angle();
				const double error = std::abs(Math::wrapf(angle - from, -pi, pi));
				if (error < best) {
					chosen = candidate;
					best = error;
				}
			}
		}
		targets[index] = donors[chosen];
	}
	if (pachinko) balance(pieces, targets);
	return targets;
}

void Formations::balance(const std::vector<Platforms::Piece> &pieces, std::vector<Vector2> &targets) const {
	// SCReference.balance_pegs, in logical px. Keep the footprint centred
	// and move surplus pegs into open space on the sparse side.
	const Array head = bank["head"];
	const double cx = (double(head[0]) + double(head[2]) * 0.5) / 512;
	constexpr double room_left = -240, room_right = 1792;
	double left = targets[0].x, right = left + pieces[0].size.x;
	for (size_t i = 0; i < targets.size(); ++i) {
		left = std::min(left, double(targets[i].x));
		right = std::max(right, double(targets[i].x) + pieces[i].size.x);
	}
	const double shift = std::max(room_left - left, std::min(room_right - right, cx - (left + right) * 0.5));
	for (auto &target : targets) target.x += real_t(shift);
	left += shift;
	right += shift;
	auto left_of_head = [&](size_t i) { return double(targets[i].x) + pieces[i].size.x * 0.5 < cx; };
	auto rank = [&](size_t i) {
		int density = 0;
		for (size_t j = 0; j < targets.size(); ++j) {
			if (i != j && std::abs(double(targets[i].x) - targets[j].x) < 96 &&
					std::abs(double(targets[i].y) - targets[j].y) < 80) ++density;
		}
		return std::make_tuple(-density, std::abs(targets[i].x - cx), i);
	};
	for (size_t attempt = 0; attempt < targets.size(); ++attempt) {
		std::vector<size_t> left_ids, right_ids;
		for (size_t i = 0; i < targets.size(); ++i) (left_of_head(i) ? left_ids : right_ids).push_back(i);
		const int difference = int(right_ids.size()) - int(left_ids.size());
		if (std::abs(difference) <= 1) break;
		auto &dense = difference > 0 ? right_ids : left_ids;
		std::sort(dense.begin(), dense.end(), [&](size_t a, size_t b) { return rank(a) < rank(b); });
		bool moved = false;
		for (const size_t i : dense) {
			const double w = pieces[i].size.x, h = pieces[i].size.y, y = targets[i].y;
			double lo = std::max(room_left, left), hi = std::min(room_right - w, right - w);
			if (difference > 0) hi = std::min(hi, cx - w - 4);
			else lo = std::max(lo, cx + 4);
			if (hi < lo) continue;
			const double mirror = std::clamp(2 * cx - targets[i].x - w, lo, hi);
			for (int step = 0; step < 99; ++step) {
				const double x = mirror + (step % 2 ? -1 : 1) * ((step + 1) / 2) * 12;
				if (x < lo || x > hi) continue;
				bool free = true;
				for (size_t j = 0; j < targets.size(); ++j) {
					if (i == j) continue;
					const double px = targets[j].x, py = targets[j].y;
					if (y < py + pieces[j].size.y + 4 && y + h + 4 > py &&
							x < px + pieces[j].size.x + 4 && x + w + 4 > px) {
						free = false;
						break;
					}
				}
				if (!free) continue;
				targets[i].x = real_t(x);
				moved = true;
				break;
			}
			if (moved) break;
		}
		if (!moved) break;
	}
}

std::array<Vector2, 2> Formations::halves() {
	// MEASURED SCFormations.HALVES_* landing areas in logical px.
	const float lx = rng.randf_range(97, 174.5f), ly = rng.randf_range(835.5f, 961);
	const float rx = rng.randf_range(886, 999), ry = rng.randf_range(859, 958.5f);
	return {Vector2(lx, ly), Vector2(rx, ry)};
}

std::vector<Vector2> Formations::opening_bar(size_t n) {
	// MEASURED opening bar distributions. Drawing x and y independently
	// is INFERRED, as in SCFormationGen.region().
	constexpr double xs[] = {328, 362.5, 394, 435.5, 469.1, 503.6, 536.3, 573.2, 617.2, 657.7, 689,
		721.8, 758.8, 792.3, 824, 861.2, 896.4, 927.5, 963, 1000, 1032};
	constexpr double ys[] = {543, 558, 563.5, 568, 572, 576, 578.6, 582, 585.5, 589, 591.5, 595, 598,
		601.5, 604, 607, 610.5, 615, 619, 625.5, 640};
	std::vector<Vector2> out;
	for (size_t i = 0; i < n; ++i) {
		const real_t x = real_t(quantile(xs, rng)), y = real_t(quantile(ys, rng));
		out.emplace_back(x, y);
	}
	return out;
}

std::vector<Vector2> Formations::line(size_t n) {
	// MEASURED final row under the head: y=1120, x inverse CDF.
	constexpr double xs[] = {464, 544, 603.7, 640.7, 674.9, 704.8, 728.1, 752, 771.6, 791, 816,
		834, 852.4, 876.2, 892.3, 908.2, 921.2, 935, 948.1, 964, 976};
	std::vector<Vector2> out;
	for (size_t i = 0; i < n; ++i) out.emplace_back(real_t(quantile(xs, rng)), 1120);
	return out;
}

} // namespace sc_arena
