// The Star Cathedral's boss course compiler in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/sc_boss (sc_reference.zip) motion.py (translate,
// profile_position), collision.py, plinko.py, kinematics.py, choreography.py
// and scene.py ScBossPack's precomputed caches. NativeMotion is
// fullrun_snapshot's, at motion_revision 1 for the Cathedral.

#include "fullrun_sc_boss_course.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>
#include <queue>
#include <set>
#include <tuple>

namespace fullrun {
namespace sc {
namespace boss {

namespace {

constexpr double INF = std::numeric_limits<double>::infinity();

Variant pget(const Dictionary &d, const char *k, const Variant &f = Variant()) { return d.has(k) ? d[k] : f; }
bool nil(const Variant &v) { return v.get_type() == Variant::NIL; }
Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}
Array arr(std::initializer_list<Variant> v) {
	Array a;
	for (auto &x : v) {
		a.push_back(x);
	}
	return a;
}
Dictionary sub(const Dictionary &d, const char *k) {
	Variant v = pget(d, k);
	return v.get_type() == Variant::DICTIONARY ? (Dictionary)v : Dictionary();
}
Array list(const Variant &v) { return v.get_type() == Variant::ARRAY ? (Array)v : Array(); }
double dist(Pt a, Pt b) { return py::hypot(a[0] - b[0], a[1] - b[1]); }
Pt pos_of(const Dictionary &props) { return { num(props["xmp"]), num(props["ymp"]) }; }
// dict(p, **changes): a shallow copy, existing keys keep their place
Dictionary with(const Dictionary &p, std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d = p.duplicate(false);
	for (auto &e : kv) {
		d[e.first] = e.second;
	}
	return d;
}
// list.sort(key=lambda c: c['t'])
void sort_commands(Dictionary piece) {
	Array commands = piece["commands"];
	std::vector<Variant> v;
	for (int64_t i = 0; i < commands.size(); i++) {
		v.push_back(commands[i]);
	}
	std::stable_sort(v.begin(), v.end(), [](const Variant &a, const Variant &b) { return num(((Dictionary)a)["t"]) < num(((Dictionary)b)["t"]); });
	commands.clear();
	for (auto &c : v) {
		commands.push_back(c);
	}
}
Dictionary modify41(const Dictionary &decoded) { return dict({ { "property", (int64_t)41 }, { "decoded", decoded } }); }
int64_t property_of(const Dictionary &c) { return py::to_int(pget(sub(c, "modifyprops"), "property", (int64_t)-1)); }

} // namespace

double round_to(double x, int digits) {
	char buffer[64];
	std::snprintf(buffer, sizeof buffer, "%.*f", digits, x);
	return std::strtod(buffer, nullptr);
}

double median(std::vector<double> v) {
	std::sort(v.begin(), v.end());
	size_t n = v.size();
	if (n == 0) {
		return 0;
	}
	return n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2;
}

// ---------------------------------------------------------------- motion.py

Variant translate(const Variant &value, double dx, double dy) {
	if (value.get_type() == Variant::ARRAY) {
		Array a = value, out;
		for (int64_t i = 0; i < a.size(); i++) {
			out.push_back(translate(a[i], dx, dy));
		}
		return out;
	}
	if (value.get_type() != Variant::DICTIONARY) {
		return value;
	}
	Dictionary d = value, out;
	Array keys = d.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		String k = keys[i];
		if (k == "xmp" || k == "ymp") {
			out[keys[i]] = py::round(num(d[keys[i]]) + (k == "xmp" ? dx : dy));
		} else {
			out[keys[i]] = translate(d[keys[i]], dx, dy);
		}
	}
	return out;
}

Pt profile_position(const Dictionary &profile, double at) {
	Dictionary props = profile["props"];
	NativeMotion motion(num(props["xmp"]), num(props["ymp"]));
	Array commands = list(pget(profile, "commands"));
	for (int64_t i = 0; i < commands.size(); i++) {
		Dictionary c = commands[i];
		double t = num(pget(c, "t", 0.));
		if (t > at) {
			break;
		}
		if (!nil(pget(c, "movetoxmp"))) {
			Vec2d s = motion.position(t);
			int64_t dt = std::max((int64_t)1, py::truthy(pget(c, "movetodt")) ? py::to_int(c["movetodt"]) : (int64_t)1);
			motion.set(dict({ { "to", dict({ { "xmp", c["movetoxmp"] }, { "ymp", pget(c, "movetoymp") }, { "dt", dt },
												{ "start", dict({ { "xmp", s.x }, { "ymp", s.y } }) } }) } }),
					t, false);
		}
		Dictionary mp = sub(c, "modifyprops");
		if (py::eq(pget(mp, "property"), (int64_t)41) && py::truthy(pget(mp, "decoded"))) {
			motion.set(mp["decoded"], t, false);
		}
	}
	Vec2d p = motion.position(at);
	return { p.x, p.y };
}

// ---------------------------------------------------------------- collision.py

bool overlaps(const Box &r, const Box &b) { return r[0] < b[0] + b[2] && r[0] + r[2] > b[0] && r[1] < b[1] + b[3] && r[1] + r[3] > b[1]; }

std::optional<std::pair<double, std::array<int, 2>>> sweep(Pt start, Pt end, std::array<double, 2> size, const Box &box) {
	double x = start[0], y = start[1], w = size[0], h = size[1];
	double bx = box[0], by = box[1], bw = box[2], bh = box[3];
	if (overlaps({ x, y, w, h }, box)) {
		std::pair<double, std::array<int, 2>> c[4] = { { x + w - bx, { -1, 0 } }, { bx + bw - x, { 1, 0 } }, { y + h - by, { 0, -1 } }, { by + bh - y, { 0, 1 } } };
		auto best = *std::min_element(std::begin(c), std::end(c));
		return std::make_pair(0., best.second);
	}
	double enter = 0., leave = 1.;
	std::optional<std::array<int, 2>> normal;
	struct Axis {
		double origin, delta, lo, hi;
		std::array<int, 2> nlo, nhi;
	} axes[2] = { { x, end[0] - x, bx - w, bx + bw, { -1, 0 }, { 1, 0 } }, { y, end[1] - y, by - h, by + bh, { 0, -1 }, { 0, 1 } } };
	for (auto &a : axes) {
		if (std::fabs(a.delta) < 1e-12) {
			if (a.origin <= a.lo || a.origin >= a.hi) {
				return std::nullopt;
			}
			continue;
		}
		double near_ = (a.lo - a.origin) / a.delta, far_ = (a.hi - a.origin) / a.delta;
		auto face = a.delta > 0 ? a.nlo : a.nhi;
		if (near_ > far_) {
			std::swap(near_, far_);
		}
		if (near_ >= enter) {
			enter = near_;
			normal = face;
		}
		leave = std::min(leave, far_);
		if (enter > leave) {
			return std::nullopt;
		}
	}
	if (!normal || enter < 0. || enter > 1. || leave <= 0.) {
		return std::nullopt;
	}
	return std::make_pair(enter, *normal);
}

Pt stop_at_face(Pt point, std::array<double, 2> size, const Box &box, std::array<int, 2> normal) {
	double x = point[0], y = point[1];
	if (normal[0] < 0) {
		x = box[0] - size[0];
	} else if (normal[0] > 0) {
		x = box[0] + box[2];
	} else if (normal[1] < 0) {
		y = box[1] - size[1];
	} else {
		y = box[1] + box[3];
	}
	return { x, y };
}

// ---------------------------------------------------------------- plinko.py

std::vector<std::array<int64_t, 2>> balanced_targets(const Array &pieces, std::vector<Pt> targets, const Box &head, const Dictionary &bounds) {
	auto wmp = [&](int64_t i) { return num(((Dictionary)((Dictionary)pieces[i])["props"])["wmp"]); };
	auto hmp = [&](int64_t i) { return num(((Dictionary)((Dictionary)pieces[i])["props"])["hmp"]); };
	double cx = head[0] + head[2] / 2.;
	double left = targets[0][0], right = targets[0][0] + wmp(0);
	for (size_t i = 0; i < targets.size(); i++) {
		left = std::min(left, targets[i][0]);
		right = std::max(right, targets[i][0] + wmp((int64_t)i));
	}
	double shift = cx - (left + right) / 2.;
	double room_left = (num(bounds["x"]) + 32) * 256., room_right = (num(bounds["x"]) + num(bounds["w"]) - 32) * 256.;
	shift = std::max(room_left - left, std::min(room_right - right, shift));
	std::vector<Pt> result;
	for (auto &t : targets) {
		result.push_back({ t[0] + shift, t[1] });
	}
	double board_left = left + shift, board_right = right + shift;
	int64_t n = (int64_t)pieces.size();
	auto side = [&](int64_t i) { return result[i][0] + wmp(i) / 2. < cx ? -1 : 1; };
	auto free_at = [&](int64_t index, double x) {
		double y = result[index][1], w = wmp(index), h = hmp(index), gap = 8 * 256.;
		for (int64_t j = 0; j < n; j++) {
			double ox = result[j][0], oy = result[j][1];
			if (j != index && y < oy + hmp(j) + gap && y + h + gap > oy && x < ox + wmp(j) + gap && x + w + gap > ox) {
				return false;
			}
		}
		return true;
	};
	for (int64_t round_ = 0; round_ < n; round_++) {
		int64_t left_count = 0;
		for (int64_t i = 0; i < n; i++) {
			left_count += side(i) < 0;
		}
		int64_t difference = n - 2 * left_count;
		if (std::llabs(difference) <= 1) {
			break;
		}
		int dense = difference > 0 ? 1 : -1;
		std::vector<int64_t> candidates;
		for (int64_t i = 0; i < n; i++) {
			if (side(i) == dense) {
				candidates.push_back(i);
			}
		}
		auto density = [&](int64_t index) {
			int64_t count = 0;
			for (int64_t j = 0; j < n; j++) {
				if (j != index && std::fabs(result[index][0] - result[j][0]) < 192 * 256. && std::fabs(result[index][1] - result[j][1]) < 160 * 256.) {
					count += 1;
				}
			}
			return count;
		};
		std::stable_sort(candidates.begin(), candidates.end(), [&](int64_t a, int64_t b) {
			return std::make_tuple(-density(a), std::fabs(result[a][0] - cx), a) < std::make_tuple(-density(b), std::fabs(result[b][0] - cx), b);
		});
		bool changed = false;
		for (int64_t index : candidates) {
			double w = wmp(index);
			double mirror = 2 * cx - result[index][0] - w;
			double lo = std::max(room_left, board_left), hi = std::min(room_right - w, board_right - w);
			if (dense > 0) {
				hi = std::min(hi, cx - w - 8 * 256.);
			} else {
				lo = std::max(lo, cx + 8 * 256.);
			}
			if (hi < lo) {
				continue;
			}
			mirror = std::max(lo, std::min(hi, mirror));
			std::vector<double> positions = { mirror };
			for (int offset = 1; offset < 50; offset++) {
				positions.push_back(mirror - offset * 24 * 256.);
				positions.push_back(mirror + offset * 24 * 256.);
			}
			std::optional<double> location;
			for (double x : positions) {
				if (lo <= x && x <= hi && free_at(index, x)) {
					location = x;
					break;
				}
			}
			if (location) {
				result[index][0] = *location;
				changed = true;
				break;
			}
		}
		if (!changed) {
			break;
		}
	}
	std::vector<std::array<int64_t, 2>> out;
	for (auto &r : result) {
		out.push_back({ py::round(r[0]), py::round(r[1]) });
	}
	return out;
}

double roll_velocity(double x, double width, double vx, const std::vector<Surface> &surfaces, double top, double speed) {
	std::vector<std::pair<double, double>> intervals;
	for (auto &s : surfaces) {
		if (std::fabs(s.box[1] - top) <= 512) {
			intervals.push_back({ s.box[0], s.box[0] + s.box[2] });
		}
	}
	std::sort(intervals.begin(), intervals.end());
	std::vector<std::pair<double, double>> merged;
	for (auto &[lo, hi] : intervals) {
		if (!merged.empty() && lo - merged.back().second < width) {
			merged.back().second = std::max(hi, merged.back().second);
		} else {
			merged.push_back({ lo, hi });
		}
	}
	std::optional<std::pair<double, double>> band;
	for (auto &m : merged) {
		if (x + width > m.first && x < m.second) {
			band = m;
			break;
		}
	}
	if (!band) {
		return vx;
	}
	double left = x + width - band->first + 256., right = band->second - x + 256.;
	double direction = std::fabs(vx) <= 6000. * speed ? (left < right ? -1. : 1.) : std::copysign(1., vx);
	double distance = direction < 0 ? left : right;
	double magnitude = std::max({ std::fabs(vx), 23000. * speed, std::min(76000. * speed, distance / (.35 / speed)) });
	return direction * magnitude;
}

// ---------------------------------------------------------------- kinematics.py

std::vector<Lane> lanes(const Dictionary &profile, const Dictionary &course) {
	double start_s = num(pget(course, "start_s", (int64_t)0));
	double offset = num(pget(profile, "source_born", start_s)) - start_s;
	Dictionary props = profile["props"];
	NativeMotion m(num(props["xmp"]), num(props["ymp"]));
	std::vector<Lane> result;
	Array commands = list(profile["commands"]);
	for (int64_t i = 0; i < commands.size(); i++) {
		Dictionary c = commands[i];
		double t = num(c["t"]) + offset;
		Dictionary mp = sub(c, "modifyprops");
		if (!nil(pget(c, "movetoxmp"))) {
			if (py::truthy(pget(c, "movetodt"))) {
				Vec2d s = m.position(t);
				m.set(dict({ { "to", dict({ { "xmp", c["movetoxmp"] }, { "ymp", pget(c, "movetoymp") }, { "dt", c["movetodt"] },
										 { "start", dict({ { "xmp", s.x }, { "ymp", s.y } }) } }) } }),
						t, false);
			} else {
				m.correct(c["movetoxmp"], pget(c, "movetoymp"), t);
			}
		} else if (py::eq(pget(mp, "property"), (int64_t)41)) {
			Variant d = pget(mp, "decoded");
			m.set(py::truthy(d) ? (Dictionary)d : Dictionary(), t, false);
		} else {
			continue;
		}
		Lane lane;
		lane.t = t;
		lane.motion = NativeMotion(m.origin.x, m.origin.y);
		lane.motion.move = m.move;
		lane.motion.at = m.at;
		lane.command = c;
		result.push_back(lane);
	}
	return result;
}

Array lane_points(const Lane &lane) {
	const Dictionary &move = lane.motion.move;
	Array p = list(pget(sub(move, "waypoint"), "points"));
	if (!p.is_empty()) {
		return p;
	}
	if (py::truthy(pget(move, "to"))) {
		return arr({ move["to"] });
	}
	return Array();
}
static bool elliptical(const Lane &lane) { return py::truthy(pget(lane.motion.move, "elliptical")); }

std::vector<std::pair<double, double>> curve(const Lane &lane, double until) {
	double x = lane.motion.origin.x, y = lane.motion.origin.y, at = lane.t;
	std::vector<std::pair<double, double>> result;
	Array points = lane_points(lane);
	for (int64_t i = 0; i < points.size(); i++) {
		Dictionary p = points[i];
		double dt = std::max(1., num(pget(p, "dt", (int64_t)1))) / 1000.;
		double nx = p.has("xmp") ? num(p["xmp"]) : x, ny = p.has("ymp") ? num(p["ymp"]) : y;
		double used = std::max(0., std::min(at + dt, until) - at);
		double distance = py::hypot(nx - x, ny - y);
		if (dt >= .02 && used > 0 && distance > 1) {
			result.push_back({ distance / 256. / dt, used });
		}
		at += dt;
		x = nx;
		y = ny;
		if (at >= until) {
			break;
		}
	}
	return result;
}

// kinematics._raw over a course's index (its lanes, in platform order)
static KinMap raw(const CourseIndex &course, double first) {
	KinMap result;
	for (const CourseIndex::Platform &p : course.platforms) {
		const std::vector<Lane> &ls = p.lanes;
		std::vector<size_t> candidates;
		for (size_t i = 0; i < ls.size(); i++) {
			if (ls[i].t <= first && (p.points[i] != 0 || p.elliptical[i])) {
				candidates.push_back(i);
			}
		}
		if (candidates.empty()) {
			continue;
		}
		size_t i = candidates.back();
		if (p.elliptical[i]) {
			std::vector<size_t> before;
			for (size_t c = 0; c + 1 < candidates.size(); c++) {
				if (p.points[candidates[c]] != 0) {
					before.push_back(candidates[c]);
				}
			}
			if (!before.empty()) {
				i = before.back();
			}
		}
		const Lane &incoming = ls[i];
		double until = i + 1 < ls.size() ? ls[i + 1].t : INF;
		std::optional<size_t> predecessor;
		for (size_t q = 0; q < i; q++) {
			if (p.points[q] >= 12) {
				predecessor = q;
			}
		}
		Kin kin;
		kin.entry = { incoming.motion.origin.x, incoming.motion.origin.y };
		kin.shape = curve(incoming, until);
		kin.transfer = predecessor ? curve(ls[*predecessor], incoming.t) : curve(incoming, until);
		kin.shape_t = incoming.t;
		result.push_back({ p.source_id, kin });
	}
	return result;
}

static const char *PRIMARY_LIST[5] = { "scboss.dshot", "scboss.rshot", "scboss.gshot", "scboss.vortex", "scboss.plinkos" };
static double first_attack(const CourseIndex &course, double lo, double hi) {
	double first = INF;
	for (const CourseIndex::Attack &a : course.attacks) {
		if (lo <= a.t && a.t < hi && a.primary >= 0) {
			first = std::min(first, a.t);
		}
	}
	return first;
}

// the course's platform k
static CourseIndex::Platform index_platform(const Dictionary &course, int64_t k) {
	Array platforms = course["platforms"];
	Dictionary p = platforms[k];
	CourseIndex::Platform row;
	row.source_id = p["source_id"];
	row.lanes = lanes(p, course);
	for (const Lane &lane : row.lanes) {
		row.points.push_back(lane_points(lane).size());
		row.elliptical.push_back(elliptical(lane));
	}
	Array commands = p["commands"];
	for (int64_t j = 0; j < commands.size(); j++) {
		Dictionary c = commands[j];
		Dictionary mp = sub(c, "modifyprops");
		if (!py::eq(pget(mp, "property"), (int64_t)41)) {
			continue;
		}
		Array points = list(pget(sub(sub(mp, "decoded"), "waypoint"), "points"));
		double sum = 0;
		for (int64_t q = 0; q < points.size(); q++) {
			sum += num(((Dictionary)points[q])["dt"]);
		}
		row.waypoints.push_back({ num(c["t"]), sum, points.size() });
	}
	return row;
}

static std::vector<CourseIndex::Attack> index_attacks(const Dictionary &course) {
	std::vector<CourseIndex::Attack> out;
	Array attacks = course["attacks"];
	for (int64_t i = 0; i < attacks.size(); i++) {
		Dictionary a = attacks[i];
		Variant vid = a["vid"];
		int primary = -1;
		for (int k = 0; k < 5; k++) {
			if (vid == Variant(PRIMARY_LIST[k])) {
				primary = k;
				break;
			}
		}
		out.push_back({ num(a["t"]), vid == Variant("scboss.scream"), primary, a });
	}
	return out;
}

CourseIndex index_course(const Dictionary &course) {
	CourseIndex index;
	Array platforms = course["platforms"];
	for (int64_t k = 0; k < platforms.size(); k++) {
		index.platforms.push_back(index_platform(course, k));
	}
	index.attacks = index_attacks(course);
	return index;
}

const CourseIndex &Pack::course_index(int64_t i) {
	static const CourseIndex none; // course_by_pattern found nothing: {}
	if (i < 0) {
		return none;
	}
	if (shared_indices != nullptr) {
		auto made = shared_indices->find(i);
		if (made != shared_indices->end()) {
			return made->second;
		}
	}
	auto f = course_indices.find(i);
	if (f == course_indices.end()) {
		f = course_indices.emplace(i, index_course(courses_at(i))).first;
	}
	return f->second;
}

// choreography's course_by_pattern, as the course's index
int64_t Pack::pattern_course(const Variant &pattern) const {
	Array cs = courses();
	for (int64_t i = 0; i < cs.size(); i++) {
		Dictionary c = cs[i];
		if (!py::truthy(pget(c, "synthesized")) && c["pattern_id"] == pattern) {
			return i;
		}
	}
	return -1;
}

std::string slot_key(int64_t course, double lo, double hi, const String &mode) {
	return std::to_string(course) + "|" + py::float_repr(lo) + "|" + py::float_repr(hi) + "|" + py::utf8(mode);
}

const KinMap &slot_kinematics(Pack &pack, const Dictionary &slot) {
	int64_t ci = py::to_int(slot["course"]);
	std::string key = slot_key(ci, num(slot["start"]), num(slot["end"]), slot["mode"]);
	auto f = pack.kinematics_cache.find(key);
	if (f != pack.kinematics_cache.end()) {
		return f->second;
	}
	Dictionary course = pack.courses_at(ci);
	Dictionary synth = sub(course, "synthesized");
	KinMap result;
	if (synth.has("mode") && synth["mode"] == slot["mode"] && py::eq(pget(synth, "slot"), pget(slot, "slot")) &&
			nil(pget(synth, "slot")) == nil(pget(slot, "slot"))) {
		const CourseIndex &base = pack.course_index(pack.pattern_course(synth["base"]));
		int64_t di = pack.pattern_course(synth["donor"]);
		Dictionary donor = di < 0 ? Dictionary() : pack.courses_at(di);
		result = raw(base, first_attack(base, num(slot["start"]), num(slot["end"])));
		int64_t n = py::to_int(synth["donor_slot"]);
		Array forms = donor["formations"];
		double lo = num(((Dictionary)forms[n])["t"]), hi = num(((Dictionary)forms[n + 1])["t"]);
		const CourseIndex &donor_index = pack.course_index(di);
		KinMap borrowed = raw(donor_index, first_attack(donor_index, lo, hi));
		for (size_t i = 0; i < result.size(); i++) {
			result[i].second.shape = borrowed[i % borrowed.size()].second.shape;
		}
	} else {
		result = raw(pack.course_index(ci), pack.timing_cache.at(key).first);
	}
	return pack.kinematics_cache.emplace(key, result).first->second;
}

std::pair<Array, double> paced_points(Pt start, const std::vector<Pt> &path, std::vector<std::pair<double, double>> envelope, double minimum_s) {
	std::vector<Pt> vertices = { start };
	vertices.insert(vertices.end(), path.begin(), path.end());
	std::vector<double> lengths;
	for (size_t i = 0; i + 1 < vertices.size(); i++) {
		lengths.push_back(dist(vertices[i], vertices[i + 1]));
	}
	double total = py::sum(lengths);
	if (total < 1) {
		return { arr({ dict({ { "xmp", (int64_t)path.back()[0] }, { "ymp", (int64_t)path.back()[1] }, { "dt", std::max((int64_t)1, (int64_t)(minimum_s * 1000)) } }) }),
			minimum_s };
	}
	if (envelope.empty()) {
		envelope = { { 146.6, total / 256. / 146.6 } };
	}
	std::vector<double> distances, spans;
	for (auto &[v, dt] : envelope) {
		distances.push_back(v * dt * 256.);
		spans.push_back(dt);
	}
	double native_distance = py::sum(distances), sum_dt = py::sum(spans);
	double duration = sum_dt * total / native_distance;
	double scale = std::max(1., minimum_s / std::max(.001, duration));
	duration *= scale;
	double distance = 0., time = 0.;
	struct Break {
		double arc, span, t, dt;
	};
	std::vector<Break> breaks;
	for (auto &[v, dt] : envelope) {
		double d = v * dt * 256. * total / native_distance;
		breaks.push_back({ distance, d, time, dt * total / native_distance * scale });
		distance += d;
		time += breaks.back().dt;
	}
	std::vector<double> arcs;
	distance = 0.;
	for (double l : lengths) {
		distance += l;
		arcs.push_back(distance);
	}
	std::set<double> cut_set(arcs.begin(), arcs.end());
	for (auto &b : breaks) {
		cut_set.insert(b.arc + b.span);
	}
	Array out;
	double previous = 0.;
	size_t edge = 0;
	for (double d : cut_set) {
		while (edge < arcs.size() - 1 && d > arcs[edge] + 1e-7) {
			edge += 1;
		}
		double origin = edge == 0 ? 0. : arcs[edge - 1];
		double f = (d - origin) / std::max(1e-9, lengths[edge]);
		Pt a = vertices[edge], b = vertices[edge + 1];
		double x = a[0] + (b[0] - a[0]) * f, y = a[1] + (b[1] - a[1]) * f;
		const Break *entry = &breaks.back();
		for (auto &q : breaks) {
			if (d <= q.arc + q.span + 1e-7) {
				entry = &q;
				break;
			}
		}
		double now = entry->t + entry->dt * std::min(1., std::max(0., (d - entry->arc) / entry->span));
		out.push_back(dict({ { "xmp", py::round(x) }, { "ymp", py::round(y) }, { "dt", std::max((int64_t)1, (int64_t)std::ceil((now - previous) * 1000)) } }));
		previous = now;
	}
	return { out, duration };
}

Terminal terminal_lanes(Pack &pack, int64_t ci, bool synthesized, std::string *error) {
	const Dictionary course = ci < 0 ? Dictionary() : pack.courses_at(ci);
	if (py::truthy(pget(course, "synthesized")) && synthesized) {
		return terminal_lanes(pack, pack.pattern_course(((Dictionary)course["synthesized"])["base"]), false, error);
	}
	Terminal out;
	std::vector<double> departures, splits;
	double duration = num(course["duration_s"]);
	const CourseIndex &index = pack.course_index(ci);
	for (const CourseIndex::Platform &p : index.platforms) {
		const std::vector<Lane> &ls = p.lanes;
		std::optional<size_t> final_index;
		for (size_t i = 0; i < ls.size(); i++) {
			if (p.points[i] == 11 && duration - 13 < ls[i].t && ls[i].t < duration) {
				final_index = i;
			}
		}
		if (!final_index) {
			continue;
		}
		std::optional<size_t> previous;
		for (size_t q = 0; q < *final_index; q++) {
			if (p.points[q] >= 12) {
				previous = q;
			}
		}
		if (!previous) {
			continue;
		}
		departures.push_back(ls[*previous].t);
		splits.push_back(ls[*final_index].t);
		out.lanes.push_back({ p.source_id, { ls[*previous], ls[*final_index] } });
	}
	if ((double)out.lanes.size() < (double)index.platforms.size() / 2) {
		*error = "incomplete terminal native lanes";
	}
	out.departure = median(departures);
	out.split = median(splits);
	return out;
}

// ---------------------------------------------------------------- choreography.py

// the mode's primary attack vid (scboss.dshot ...), as its PRIMARY_LIST index
static int primary_of(const String &mode) {
	if (mode == "normal") {
		return 0; // scboss.dshot
	}
	if (mode == "triangle") {
		return 1; // scboss.rshot
	}
	if (mode == "nova") {
		return 2; // scboss.gshot
	}
	if (mode == "pachinko") {
		return 4; // scboss.plinkos
	}
	return 3; // scboss.vortex
}

Timing mode_timing(Pack &pack, int64_t ci, double lo, double hi, const String &mode, bool synthesized) {
	const Dictionary course = ci < 0 ? Dictionary() : pack.courses_at(ci);
	const CourseIndex &index = pack.course_index(ci);
	Dictionary synth = sub(course, "synthesized");
	if (synthesized && synth.has("mode") && synth["mode"] == Variant(mode) && !nil(pget(synth, "slot")) &&
			std::fabs(num(((Dictionary)((Array)course["formations"])[py::to_int(synth["slot"])])["t"]) - lo) < 1e-6) {
		int64_t di = pack.pattern_course(synth["donor"]);
		Dictionary donor = di < 0 ? Dictionary() : pack.courses_at(di);
		int64_t n = py::to_int(synth["donor_slot"]);
		Array forms = donor["formations"];
		double dlo = num(((Dictionary)forms[n])["t"]);
		double dhi = n + 1 < forms.size() ? num(((Dictionary)forms[n + 1])["t"]) : num(donor["duration_s"]);
		Timing original = mode_timing(pack, di, dlo, dhi, mode, false);
		double shift = lo - dlo;
		std::set<std::string> expected;
		for (int64_t i = 0; i < original.attacks.size(); i++) {
			Dictionary a = original.attacks[i];
			expected.insert(py::utf8(py::to_str(a["source_id"])) + "|" + py::utf8(a["vid"]) + "|" + py::float_repr(round_to(num(a["t"]) + shift, 5)));
		}
		Timing result = original;
		result.first += shift;
		result.last += shift;
		result.finish += shift;
		result.outgoing += shift;
		result.assembled += shift;
		result.attacks = Array();
		for (const CourseIndex::Attack &entry : index.attacks) {
			Dictionary a = entry.attack;
			if (expected.count(py::utf8(py::to_str(a["source_id"])) + "|" + py::utf8(a["vid"]) + "|" + py::float_repr(round_to(entry.t, 5)))) {
				result.attacks.push_back(a);
			}
		}
		return result;
	}
	Timing out;
	int primary = primary_of(mode);
	std::vector<const CourseIndex::Attack *> main;
	for (const CourseIndex::Attack &a : index.attacks) {
		if (lo <= a.t && a.t < hi && !a.scream) {
			out.attacks.push_back(a.attack);
			if (a.primary == primary) {
				main.push_back(&a);
			}
		}
	}
	double first = INF, last = -INF;
	for (auto *a : main) {
		first = std::min(first, a->t);
		last = std::max(last, a->t);
	}
	std::vector<double> outgoing;
	std::vector<double> assembled;
	for (const CourseIndex::Platform &p : index.platforms) {
		std::optional<std::pair<double, double>> before;
		for (const CourseIndex::Platform::Waypoint &c : p.waypoints) {
			double t = c.t;
			if (last < t && t < hi + 2 && c.points >= 12) {
				outgoing.push_back(t);
			}
			if (t <= first) {
				std::pair<double, double> b{ t, t + c.dt_sum / 1000. };
				if (!before || b > *before) {
					before = b;
				}
			}
		}
		if (before) {
			assembled.push_back(before->second);
		}
	}
	double out_t = outgoing.empty() ? hi : median(outgoing);
	double finish = out_t;
	if (mode == "nova") {
		finish = -INF;
		for (auto *entry : main) {
			Dictionary a = entry->attack;
			finish = std::max(finish, num(a["t"]) + std::max(0., num(pget((Dictionary)a["props"], "lifetime", (int64_t)0))) / 1000.);
		}
	}
	double assembled_at = first;
	if (!assembled.empty()) {
		assembled_at = std::min(first, *std::max_element(assembled.begin(), assembled.end()));
	}
	out.first = first;
	out.last = last;
	out.finish = finish;
	out.outgoing = out_t;
	out.assembled = assembled_at;
	out.lead_s = std::max(.32, std::min(1.7, first - assembled_at));
	out.lead_s_measured = std::max(0., first - assembled_at);
	out.attack_s = finish - first;
	return out;
}

std::pair<Array, double> snapshot_geometry(const Dictionary &course, double lo, double hi, const String &mode) {
	double span = hi - lo, at = lo + span * .45;
	Array platforms = course["platforms"];
	if (mode == "pachinko") {
		double best = 0;
		bool any = false;
		for (double frac : { .25, .35, .45, .55 }) {
			double t = lo + span * frac;
			double left = INF, right = -INF;
			for (int64_t k = 0; k < platforms.size(); k++) {
				Dictionary p = platforms[k];
				Pt q = profile_position(p, t);
				left = std::min(left, q[0]);
				right = std::max(right, q[0] + num(((Dictionary)p["props"])["wmp"]));
			}
			double width = right - left;
			if (!any || width > best) {
				best = width;
				at = t;
				any = true;
			}
		}
	}
	Array refs;
	for (int64_t k = 0; k < platforms.size(); k++) {
		Dictionary p = platforms[k];
		Dictionary props = ((Dictionary)p["props"]).duplicate(false);
		Pt q = profile_position(p, at);
		props["xmp"] = (int64_t)q[0];
		props["ymp"] = (int64_t)q[1];
		refs.push_back(with(p, { { "props", props }, { "commands", Array() } }));
	}
	return { refs, at };
}

std::vector<Pack::Window> Pack::windows() {
	std::vector<Window> out;
	Dictionary payloads = programs["slot_payloads"];
	Array indices = payloads.keys();
	for (int64_t i = 0; i < indices.size(); i++) {
		Dictionary modes = payloads[indices[i]];
		Array mk = modes.keys();
		for (int64_t m = 0; m < mk.size(); m++) {
			Array windows_ = modes[mk[m]];
			for (int64_t w = 0; w < windows_.size(); w++) {
				out.push_back({ indices[i], mk[m], windows_[w] });
			}
		}
	}
	return out;
}

void Pack::prepare_timing(const Window &window) {
	Array win = window.win;
	int64_t ci = py::to_int(win[0]);
	double lo = num(win[1]), hi = num(win[2]);
	timing_cache[slot_key(ci, lo, hi, window.mode)] = mode_timing(*this, ci, lo, hi, window.mode, true);
}

void Pack::prepare_kinematics(const Window &window) {
	Array win = window.win;
	slot_kinematics(*this, dict({ { "slot", String(window.slot).to_int() }, { "course", win[0] }, { "start", win[1] }, { "end", win[2] }, { "mode", window.mode } }));
}

std::string Pack::adopt(std::shared_ptr<SharedPrograms> from) {
	const Programs &made = from->get();
	if (!made.error.empty()) {
		return "maps/sc_boss/programs.json: " + made.error;
	}
	programs = made.programs;
	timing_cache = made.timing;
	kinematics_cache = made.kinematics;
	shared_indices = &made.indices;
	shared = std::move(from);
	return std::string();
}

namespace {

// json.loads of a document in pieces: py::json_loads (fullrun_py.cpp) of each
// value below the top SPLIT levels, and of each scalar; the containers of
// those levels are put together here as py::Parser does (a member is added
// once its value is complete, in the document's order). programs.json at
// depth 4: ~30,000 pieces, none over 16 kB (MEASURED), against one 14 MB parse.
class JsonPieces {
public:
	static constexpr size_t SPLIT = 4;
	explicit JsonPieces(PackedByteArray text) : bytes(std::move(text)) {
		p = (const char *)bytes.ptr();
		end = p + bytes.size();
	}
	bool finished() const { return done; }
	Variant result;
	std::string error;

	// the next piece: a container opened or closed, or one value parsed
	void piece() {
		if (done) {
			return;
		}
		ws();
		if (stack.empty()) {
			if (started) {
				return fail("unexpected end");
			}
			started = true;
			if (p < end && (*p == '{' || *p == '[')) {
				return open(Variant());
			}
			Variant v = leaf();
			return error.empty() ? finish(v) : fail(error);
		}
		Frame &f = stack.back();
		char close = f.object ? '}' : ']';
		if (p >= end) {
			return fail("unexpected end");
		}
		if (f.after_value) {
			if (*p == ',') {
				p++;
				f.after_value = false;
				return;
			}
			if (*p == close) {
				p++;
				return close_frame();
			}
			return fail(f.object ? "expected , or }" : "expected , or ]");
		}
		if (f.empty && *p == close) {
			p++;
			return close_frame();
		}
		f.empty = false;
		Variant key;
		if (f.object) {
			if (*p != '"') {
				return fail("expected key");
			}
			const char *k = p;
			skip_string();
			key = py::json_loads(k, (size_t)(p - k), &error);
			if (!error.empty()) {
				return fail(error);
			}
			ws();
			if (p >= end || *p != ':') {
				return fail("expected :");
			}
			p++;
			ws();
		}
		if (p < end && (*p == '{' || *p == '[') && stack.size() < SPLIT) {
			return open(key);
		}
		Variant v = leaf();
		if (!error.empty()) {
			return fail(error);
		}
		add(stack.back(), key, v);
	}

private:
	struct Frame {
		Variant container;
		bool object;
		Variant key; // its key in the parent object
		bool empty = true, after_value = false;
	};
	PackedByteArray bytes;
	const char *p = nullptr, *end = nullptr;
	std::vector<Frame> stack;
	bool started = false, done = false;

	void ws() {
		while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) {
			p++;
		}
	}
	void skip_string() {
		p++;
		while (p < end && *p != '"') {
			p += *p == '\\' && p + 1 < end ? 2 : 1;
		}
		if (p < end) {
			p++;
		}
	}
	void skip_value() {
		if (p >= end) {
			return;
		}
		if (*p == '"') {
			return skip_string();
		}
		if (*p == '{' || *p == '[') {
			int64_t depth = 0;
			while (p < end) {
				char c = *p;
				if (c == '"') {
					skip_string();
					continue;
				}
				p++;
				if (c == '{' || c == '[') {
					depth++;
				} else if ((c == '}' || c == ']') && --depth == 0) {
					return;
				}
			}
			return;
		}
		while (p < end && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') {
			p++;
		}
	}
	Variant leaf() {
		const char *start = p;
		skip_value();
		return py::json_loads(start, (size_t)(p - start), &error);
	}
	void open(const Variant &key) {
		bool object = *p == '{';
		p++;
		Frame f;
		f.container = object ? Variant(Dictionary()) : Variant(Array());
		f.object = object;
		f.key = key;
		stack.push_back(std::move(f));
	}
	static void add(Frame &f, const Variant &key, const Variant &value) {
		if (f.object) {
			Dictionary d = f.container;
			d[key] = value;
		} else {
			Array a = f.container;
			a.push_back(value);
		}
		f.after_value = true;
	}
	void close_frame() {
		Frame f = std::move(stack.back());
		stack.pop_back();
		if (stack.empty()) {
			return finish(f.container);
		}
		add(stack.back(), f.key, f.container);
	}
	void finish(const Variant &value) {
		result = value;
		done = true;
		bytes = PackedByteArray();
	}
	void fail(const std::string &message) {
		error = message.empty() ? "malformed JSON" : message;
		result = Variant();
		stack.clear();
		done = true;
		bytes = PackedByteArray();
	}
};

} // namespace

// the work in progress: read, parse (in pieces), index each course (a
// platform at a time), then each slot window's timing and kinematics, in
// ScBossPack.__init__'s order
struct SharedPrograms::Build {
	enum Phase { READ, PARSE, INDEX, TIMING, KINEMATICS } phase = READ;
	std::unique_ptr<JsonPieces> json;
	Pack pack;
	std::vector<Pack::Window> windows;
	size_t window = 0;
	int64_t course = 0, platform = 0;
	CourseIndex index;
};

SharedPrograms::SharedPrograms(std::shared_ptr<Archive> archive) : archive(std::move(archive)), build(std::make_unique<Build>()) {}

SharedPrograms::~SharedPrograms() = default;

void SharedPrograms::unit() {
	Build &b = *build;
	switch (b.phase) {
		case Build::READ:
			b.json = std::make_unique<JsonPieces>(archive->read("maps/sc_boss/programs.json"));
			b.phase = Build::PARSE;
			return;
		case Build::PARSE:
			b.json->piece();
			if (!b.json->finished()) {
				return;
			}
			if (!b.json->error.empty()) {
				result.error = b.json->error;
				build.reset();
				done = true;
				return;
			}
			b.pack.programs = b.json->result;
			b.json.reset();
			b.windows = b.pack.windows();
			b.phase = Build::INDEX;
			return;
		case Build::INDEX: {
			Array courses = b.pack.courses();
			if (b.course >= courses.size()) {
				b.phase = Build::TIMING;
				return;
			}
			const Dictionary course = courses[b.course];
			Array platforms = course["platforms"];
			if (b.platform < platforms.size()) {
				b.index.platforms.push_back(index_platform(course, b.platform));
				b.platform += 1;
				return;
			}
			b.index.attacks = index_attacks(course);
			b.pack.course_indices.emplace(b.course, std::move(b.index));
			b.index = CourseIndex();
			b.course += 1;
			b.platform = 0;
			return;
		}
		case Build::TIMING:
			if (b.window < b.windows.size()) {
				b.pack.prepare_timing(b.windows[b.window++]);
				return;
			}
			b.window = 0;
			b.phase = Build::KINEMATICS;
			return;
		case Build::KINEMATICS:
			if (b.window < b.windows.size()) {
				b.pack.prepare_kinematics(b.windows[b.window++]);
				return;
			}
			result.programs = b.pack.programs;
			result.indices = std::move(b.pack.course_indices);
			result.timing = std::move(b.pack.timing_cache);
			result.kinematics = std::move(b.pack.kinematics_cache);
			build.reset();
			done = true;
			return;
	}
}

// The Cathedral's motion arithmetic (fullrun_snapshot.h motion_revision),
// which FullRunKernel sets for sc_run's requests, whoever asks.
bool SharedPrograms::advance(int64_t budget_usec) {
	std::lock_guard<std::mutex> guard(lock);
	if (done) {
		return true;
	}
	int revision = motion_revision;
	motion_revision = 1;
	auto start = std::chrono::steady_clock::now();
	do {
		unit();
	} while (!done && std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count() < budget_usec);
	motion_revision = revision;
	return done;
}

const Programs &SharedPrograms::get() {
	std::lock_guard<std::mutex> guard(lock);
	int revision = motion_revision;
	motion_revision = 1;
	while (!done) {
		unit();
	}
	motion_revision = revision;
	return result;
}

std::shared_ptr<SharedPrograms> shared_programs(const std::shared_ptr<Archive> &archive) {
	static std::mutex registry_lock;
	static std::map<const Archive *, std::weak_ptr<SharedPrograms>> registry;
	std::lock_guard<std::mutex> guard(registry_lock);
	for (auto it = registry.begin(); it != registry.end();) {
		it = it->second.expired() ? registry.erase(it) : std::next(it);
	}
	std::weak_ptr<SharedPrograms> &slot = registry[archive.get()];
	std::shared_ptr<SharedPrograms> alive = slot.lock();
	if (!alive) {
		alive = std::make_shared<SharedPrograms>(archive);
		slot = alive;
	}
	return alive;
}

Dictionary Pack::wire_props(const Variant &identity, std::string *error, const Layouts &layouts) const {
	Variant source = identity.get_type() == Variant::INT ? templates[String::num_int64((int64_t)identity)] : dynamic_templates[identity];
	return gen::normalize(layouts, "Properties", py::deepcopy(source), error);
}

std::vector<Pt> route(Pt start, Pt end, std::array<double, 2> size, const Box &head) {
	if (!sweep(start, end, size, head)) {
		return { end };
	}
	double x = head[0], y = head[1], w = head[2], h = head[3], pw = size[0], ph = size[1], gap = 32 * 256.;
	std::vector<Pt> points = { start, end, { x - pw - gap, y - ph - gap }, { x + w + gap, y - ph - gap }, { x - pw - gap, y + h + gap }, { x + w + gap, y + h + gap } };
	using Q = std::tuple<double, int, std::vector<int>>;
	std::priority_queue<Q, std::vector<Q>, std::greater<Q>> queue;
	queue.push({ 0., 0, {} });
	std::set<int> seen;
	while (!queue.empty()) {
		auto [d, i, path] = queue.top();
		queue.pop();
		if (seen.count(i)) {
			continue;
		}
		seen.insert(i);
		if (i == 1) {
			std::vector<Pt> out;
			for (int j : path) {
				out.push_back(points[j]);
			}
			return out;
		}
		for (int j = 0; j < (int)points.size(); j++) {
			if (j == i || seen.count(j)) {
				continue;
			}
			if (!sweep(points[i], points[j], size, head)) {
				std::vector<int> next = path;
				next.push_back(j);
				queue.push({ d + dist(points[i], points[j]), j, next });
			}
		}
	}
	return { end };
}

std::vector<Pt> clockwise_route(Pt start, Pt end, std::array<double, 2> size, const Box &head, const String &previous, const String &following) {
	bool clockwise = (previous == "U" && following == "R") || (previous == "R" && following == "D") || (previous == "D" && following == "L") ||
			(previous == "L" && following == "U");
	if (!clockwise) {
		return route(start, end, size, head);
	}
	double x = head[0], y = head[1], w = head[2], h = head[3], pw = size[0], ph = size[1], gap = 32 * 256.;
	double sx = start[0], sy = start[1], ex = end[0], ey = end[1];
	std::vector<Pt> path;
	if (previous == "U") {
		double top = std::min({ sy, ey, y - ph - gap }), right = std::max(ex, x + w + gap);
		path = { { sx, top }, { right, top }, { right, ey }, { ex, ey } };
	} else if (previous == "R") {
		double right = std::max({ sx, ex, x + w + gap }), bottom = std::max(ey, y + h + gap);
		path = { { right, sy }, { right, bottom }, { ex, bottom }, { ex, ey } };
	} else if (previous == "D") {
		double bottom = std::max({ sy, ey, y + h + gap }), left = std::min(ex, x - pw - gap);
		path = { { sx, bottom }, { left, bottom }, { left, ey }, { ex, ey } };
	} else {
		double left = std::min({ sx, ex, x - pw - gap }), top = std::min(ey, y - ph - gap);
		path = { { left, sy }, { left, top }, { ex, top }, { ex, ey } };
	}
	std::vector<Pt> result;
	Pt last = start;
	for (auto &p : path) {
		if (dist(last, p) > 1) {
			result.push_back(p);
			last = p;
		}
	}
	if (result.empty()) {
		result.push_back(end);
	}
	return result;
}

Pt side_entry(Pt point, std::array<double, 2> size, const Box &head, const String &side) {
	double gap = 32 * 256.;
	if (side == "R") {
		point[0] = std::max(point[0], head[0] + head[2] + gap);
	} else if (side == "L") {
		point[0] = std::min(point[0], head[0] - size[0] - gap);
	} else if (side == "D") {
		point[1] = std::max(point[1], head[1] + head[3] + gap);
	} else {
		point[1] = std::min(point[1], head[1] - size[1] - gap);
	}
	return point;
}

Pt CourseHost::ellipse_entry_point(const Dictionary &e) {
	auto f = [&](const char *k, double d) {
		Variant v = pget(e, k);
		return py::truthy(v) ? num(v) : d;
	};
	double period = std::max(1., (double)(int64_t)f("period", 10000));
	double rad = 2 * 3.141592653589793 * f("pos", 0) / period;
	double a = f("radiusamp", 0) * std::cos(rad), b = f("radiusbmp", 0) * std::sin(rad);
	double ang = radians(f("angle", 0));
	return { f("xmp", 0) + a * std::cos(ang) - b * std::sin(ang), f("ymp", 0) + a * std::sin(ang) + b * std::cos(ang) };
}

namespace {

// difficulty.nova_groups (r4's Elite): a nova slot's gshots as whole bursts,
// each its launch, its bloom and its four expanding rings, 130 objects; the
// bursts in launch order with their launch times. Empty when the slot's shots
// do not form whole bursts (r4 refuses the pack then; here the slot keeps the
// normal payload).
std::vector<std::pair<double, Array>> nova_groups(const Array &attacks) {
	std::vector<Dictionary> launches, remaining;
	std::vector<std::pair<double, std::vector<Dictionary>>> packets;
	for (int64_t i = 0; i < attacks.size(); i++) {
		Dictionary a = attacks[i];
		if (a["vid"] != Variant("scboss.gshot")) {
			continue;
		}
		Dictionary props = a["props"];
		Dictionary move = sub(props, "move");
		if (py::truthy(pget(move, "to"))) {
			launches.push_back(a);
		} else if (!py::truthy(pget(props, "move")) && !py::truthy(pget(props, "lifetime"))) {
			remaining.push_back(a);
		}
		if (py::truthy(pget(props, "lifetime"))) {
			double key = std::round(num(a["t"]) * 1e6) / 1e6;
			auto found = std::find_if(packets.begin(), packets.end(), [&](const auto &p) { return p.first == key; });
			if (found == packets.end()) {
				packets.push_back({ key, { a } });
			} else {
				found->second.push_back(a);
			}
		}
	}
	std::stable_sort(launches.begin(), launches.end(), [](const Dictionary &x, const Dictionary &y) { return num(x["t"]) < num(y["t"]); });
	struct Group {
		Dictionary launch, bloom;
		Array attacks;
	};
	std::vector<Group> groups;
	for (const Dictionary &launch : launches) {
		Dictionary target = sub(sub(launch["props"], "move"), "to");
		int best = -1;
		for (size_t j = 0; j < remaining.size(); j++) {
			Dictionary bp = remaining[j]["props"];
			if (py::eq(bp["xmp"], target["xmp"]) && py::eq(bp["ymp"], target["ymp"]) && num(remaining[j]["t"]) >= num(launch["t"]) &&
					(best < 0 || num(remaining[j]["t"]) < num(remaining[best]["t"]))) {
				best = (int)j;
			}
		}
		if (best < 0) {
			return {};
		}
		Dictionary bloom = remaining[best];
		remaining.erase(remaining.begin() + best);
		groups.push_back({ launch, bloom, arr({ launch, bloom }) });
	}
	for (auto &[key, packet] : packets) {
		double cx = 0., cy = 0.;
		for (const Dictionary &a : packet) {
			cx += num(((Dictionary)a["props"])["xmp"]);
			cy += num(((Dictionary)a["props"])["ymp"]);
		}
		cx /= (double)packet.size();
		cy /= (double)packet.size();
		Group *chosen = nullptr;
		double nearest = 0.;
		for (Group &g : groups) {
			double gap = num(packet[0]["t"]) - num(g.bloom["t"]);
			if (gap < 0. || gap > 1.5) {
				continue;
			}
			Dictionary bp = g.bloom["props"];
			double d = py::hypot(cx - num(bp["xmp"]), cy - num(bp["ymp"]));
			if (chosen == nullptr || d < nearest) {
				chosen = &g;
				nearest = d;
			}
		}
		if (chosen == nullptr) {
			return {};
		}
		for (const Dictionary &a : packet) {
			chosen->attacks.push_back(a);
		}
	}
	std::vector<std::pair<double, Array>> out;
	for (Group &g : groups) {
		if (g.attacks.size() != 130) {
			return {};
		}
		out.push_back({ num(g.launch["t"]), g.attacks });
	}
	return out;
}

// difficulty.nova_payload (r4's Elite nova_rate): the same window, its bursts
// launched nova_rate times as often and each burst's clock projectile_speed
// times as fast. Empty (ok false) when the slot has no whole bursts.
Array nova_payload(Pack &pack, const Timing &timing, double attack_at, double end, bool *ok) {
	Dictionary d = sub(pack.entities, "difficulty");
	double rate = d.has("nova_rate") ? num(d["nova_rate"]) : 1.;
	double speed = d.has("projectile_speed") ? num(d["projectile_speed"]) : 1.;
	auto groups = nova_groups(timing.attacks);
	*ok = !groups.empty();
	Array payload;
	if (!*ok) {
		return payload;
	}
	std::vector<double> gaps;
	for (size_t i = 1; i < groups.size(); i++) {
		gaps.push_back(groups[i].first - groups[i - 1].first);
	}
	double cadence = gaps.empty() ? 1.8 : median(gaps);
	double cursor = attack_at;
	size_t index = 0, n = groups.size();
	while (cursor < end) {
		auto &[origin, attacks] = groups[index % n];
		double duration = 0.;
		for (int64_t j = 0; j < attacks.size(); j++) {
			Dictionary a = attacks[j];
			double life = std::max(0., num(pget(a["props"], "lifetime", (int64_t)0)));
			duration = std::max(duration, (num(a["t"]) - origin) / speed + life / 1000.);
		}
		if (cursor + duration > end + 1e-9) {
			break;
		}
		for (int64_t j = 0; j < attacks.size(); j++) {
			Dictionary q = py::deepcopy(attacks[j]);
			q["t"] = cursor + (num(q["t"]) - origin) / speed;
			payload.push_back(q);
		}
		index += 1;
		double interval = groups[index % n].first - groups[(index - 1) % n].first;
		cursor += (interval > 0. ? interval : cadence) / rate;
	}
	return payload;
}

// choreography.nova_for_side
Array nova_for_side(Pack &pack, const Dictionary &course, const Dictionary &slot, const Array &payload) {
	Dictionary synth = sub(course, "synthesized");
	Variant index = pget(synth, "slot");
	if (pget(synth, "mode") != Variant("nova") || nil(index) ||
			std::fabs(num(((Dictionary)((Array)course["formations"])[py::to_int(index)])["t"]) - num(slot["start"])) > 1e-6) {
		return payload;
	}
	int64_t di = pack.pattern_course(synth["donor"]);
	Dictionary donor = di < 0 ? Dictionary() : pack.courses_at(di);
	String side =((Dictionary)((Array)donor["formations"])[py::to_int(synth["donor_slot"])])["side"];
	const String order = "URDL";
	int turns = (int)py::mod((int64_t)(order.find(slot["side"]) - order.find(side)), (int64_t)4);
	if (!turns) {
		return payload;
	}
	std::vector<double> xs, ys;
	for (int64_t i = 0; i < payload.size(); i++) {
		Dictionary a = payload[i];
		Dictionary props = a["props"];
		if (a["vid"] == Variant("scboss.gshot") && py::truthy(pget(sub(props, "move"), "to"))) {
			xs.push_back(num(props["xmp"]));
			ys.push_back(num(props["ymp"]));
		}
	}
	double cx = (double)py::round(median(xs)), cy = (double)py::round(median(ys));
	auto vector = [&](Variant x, Variant y) -> std::pair<Variant, Variant> {
		auto neg = [](const Variant &v) { return v.get_type() == Variant::INT ? Variant(-(int64_t)v) : Variant(-num(v)); };
		switch (turns) {
			case 1: return { neg(y), x };
			case 2: return { neg(x), neg(y) };
			case 3: return { y, neg(x) };
			default: return { x, y };
		}
	};
	auto shifted = [&](const Variant &v, double c) { return v.get_type() == Variant::INT ? Variant((int64_t)v - (int64_t)c) : Variant(num(v) - c); };
	auto unshift = [&](const Variant &v, double c) { return v.get_type() == Variant::INT ? Variant((int64_t)c + (int64_t)v) : Variant(c + num(v)); };
	std::function<Variant(const Variant &)> rotate = [&](const Variant &value) -> Variant {
		if (value.get_type() == Variant::ARRAY) {
			Array a = value, out;
			for (int64_t i = 0; i < a.size(); i++) {
				out.push_back(rotate(a[i]));
			}
			return out;
		}
		if (value.get_type() != Variant::DICTIONARY) {
			return value;
		}
		Dictionary d = value, result;
		Array keys = d.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			result[keys[i]] = rotate(d[keys[i]]);
		}
		for (auto &[xk, yk] : { std::make_pair("xmp", "ymp"), std::make_pair("movetoxmp", "movetoymp") }) {
			if (d.has(xk) && d.has(yk)) {
				auto r = vector(shifted(d[xk], cx), shifted(d[yk], cy));
				result[xk] = unshift(r.first, cx);
				result[yk] = unshift(r.second, cy);
			}
		}
		for (const char *suffix : { "vel", "accel" }) {
			String xk = String("x") + suffix, yk = String("y") + suffix;
			if (d.has(xk) || d.has(yk)) {
				auto r = vector(pget(d, String(xk).utf8().get_data(), (int64_t)0), pget(d, String(yk).utf8().get_data(), (int64_t)0));
				result[xk] = r.first;
				result[yk] = r.second;
			}
		}
		return result;
	};
	Array out;
	for (int64_t i = 0; i < payload.size(); i++) {
		Dictionary a = payload[i];
		out.push_back(a["vid"] == Variant("scboss.gshot") ? rotate(a) : Variant(a));
	}
	return out;
}

std::array<double, 2> size_of(const Dictionary &piece) {
	Dictionary p = piece["props"];
	return { num(p["wmp"]), num(p["hmp"]) };
}

// choreography.append_layout; returns arrival or the per-piece arrivals
std::vector<double> append_layout(const Array &pieces, const std::vector<Pt> &targets, const std::vector<double> &starts, const Box &head, double minimum_s,
		const std::vector<std::vector<std::pair<double, double>>> *envelopes, const String &previous, const String &following, bool limit_speed,
		double *arrival_out) {
	struct Path {
		Pt start;
		std::vector<Pt> path;
		double length;
	};
	std::vector<Path> paths;
	double longest = 0.;
	for (int64_t n = 0; n < pieces.size(); n++) {
		Dictionary piece = pieces[n];
		sort_commands(piece);
		Pt start = profile_position(piece, starts[n]);
		auto size = size_of(piece);
		std::vector<Pt> path = previous.is_empty() ? route(start, targets[n], size, head) : clockwise_route(start, targets[n], size, head, previous, following);
		std::vector<double> legs;
		Pt last = start;
		for (auto &p : path) {
			legs.push_back(dist(last, p));
			last = p;
		}
		double length = py::sum(legs);
		paths.push_back({ start, path, length });
		longest = std::max(longest, length);
	}
	double duration = std::max(minimum_s, longest / (MAX_PLATFORM_SPEED_PX_S * 256.));
	double arrival = envelopes == nullptr ? duration : 0.;
	std::vector<double> arrivals;
	for (int64_t n = 0; n < pieces.size(); n++) {
		Dictionary piece = pieces[n];
		Path &p = paths[n];
		Array commands = piece["commands"];
		if (envelopes != nullptr) {
			auto paced = paced_points(p.start, p.path, (*envelopes)[n], minimum_s);
			Array native_points = paced.first;
			if (limit_speed) {
				double x = p.start[0], y = p.start[1];
				for (int64_t i = 0; i < native_points.size(); i++) {
					Dictionary point = native_points[i];
					double tx = num(point["xmp"]), ty = num(point["ymp"]);
					point["dt"] = std::max(py::to_int(point["dt"]), (int64_t)std::ceil(py::hypot(tx - x, ty - y) / (MAX_PLATFORM_SPEED_PX_S * 256.) * 1000.));
					x = tx;
					y = ty;
				}
			}
			commands.push_back(dict({ { "t", round_to(starts[n], 6) }, { "modifyprops", modify41(dict({ { "waypoint", dict({ { "points", native_points } }) } })) } }));
			double sum = 0;
			for (int64_t i = 0; i < native_points.size(); i++) {
				sum += num(((Dictionary)native_points[i])["dt"]);
			}
			arrival = std::max(arrival, sum / 1000.);
			arrivals.push_back(starts[n] + sum / 1000.);
			continue;
		}
		Array points;
		Pt last = p.start;
		for (auto &q : p.path) {
			double dt = duration * dist(last, q) / std::max(1., p.length);
			points.push_back(dict({ { "xmp", (int64_t)q[0] }, { "ymp", (int64_t)q[1] }, { "dt", std::max((int64_t)1, (int64_t)std::ceil(dt * 1000.)) } }));
			last = q;
		}
		commands.push_back(dict({ { "t", round_to(starts[n], 6) }, { "modifyprops", modify41(dict({ { "waypoint", dict({ { "points", points } }) } })) } }));
		double sum = 0;
		for (int64_t i = 0; i < points.size(); i++) {
			sum += num(((Dictionary)points[i])["dt"]);
		}
		arrivals.push_back(starts[n] + sum / 1000.);
	}
	if (arrival_out != nullptr) {
		*arrival_out = arrival;
	}
	return arrivals;
}

struct Retraction {
	Array refs;
	std::map<std::string, std::vector<std::pair<double, double>>> curves;
	double delay;
};

std::optional<Retraction> ladder_retraction(Pack &pack, const Dictionary &slot, const String &side) {
	std::vector<Dictionary> candidates = { slot };
	Dictionary payloads = pack.programs["slot_payloads"];
	Array pk = payloads.keys();
	for (int64_t i = 0; i < pk.size(); i++) {
		Array windows = ((Dictionary)payloads[pk[i]]).get("ladder", Array());
		for (int64_t w = 0; w < windows.size(); w++) {
			Array win = windows[w];
			Dictionary course = pack.courses_at(py::to_int(win[0]));
			Array forms = course["formations"];
			Variant fside;
			for (int64_t f = 0; f < forms.size(); f++) {
				if (py::eq(((Dictionary)forms[f])["t"], win[1])) {
					fside = ((Dictionary)forms[f])["side"];
					break;
				}
			}
			if (fside == Variant(side)) {
				candidates.push_back(dict({ { "course", win[0] }, { "start", win[1] }, { "end", win[2] }, { "mode", "ladder" } }));
			}
		}
	}
	for (auto &candidate : candidates) {
		int64_t ci = py::to_int(candidate["course"]);
		Dictionary course = pack.courses_at(ci);
		if (py::truthy(pget(course, "synthesized"))) {
			continue;
		}
		Timing t = mode_timing(pack, ci, num(candidate["start"]), num(candidate["end"]), candidate["mode"], false);
		const CourseIndex &index = pack.course_index(ci);
		Retraction r;
		std::vector<double> times;
		Array platforms = course["platforms"];
		for (int64_t k = 0; k < platforms.size(); k++) {
			Dictionary p = platforms[k];
			const CourseIndex::Platform &row = index.platforms[k];
			const std::vector<Lane> &ls = row.lanes;
			std::optional<size_t> q;
			for (size_t i = 0; i < ls.size(); i++) {
				if (t.first < ls[i].t && ls[i].t < t.outgoing && row.points[i] == 10) {
					q = i;
				}
			}
			if (!q) {
				continue;
			}
			Array pts = lane_points(ls[*q]);
			Dictionary target = pts[pts.size() - 1];
			Dictionary props = ((Dictionary)p["props"]).duplicate(false);
			props["xmp"] = target["xmp"];
			props["ymp"] = target["ymp"];
			r.refs.push_back(with(p, { { "props", props } }));
			r.curves[py::utf8(py::to_str(p["source_id"]))] = curve(ls[*q]);
			times.push_back(ls[*q].t - t.first);
		}
		if ((double)r.refs.size() > (double)platforms.size() * .8) {
			r.delay = median(times);
			return r;
		}
	}
	return std::nullopt;
}

} // namespace

Dictionary compile_course(CourseHost *session, const Array &plan, const Variant &live_pieces, bool initial, bool exits, std::string *error) {
	Pack &pack = *session->pack;
	Array courses = pack.courses();
	Dictionary first_course = courses[py::to_int(((Dictionary)plan[0])["course"])];
	Array source = live_pieces.get_type() == Variant::ARRAY ? (Array)live_pieces : (Array)first_course["platforms"];
	Array pieces;
	for (int64_t i = 0; i < source.size(); i++) {
		Dictionary p = source[i];
		Array commands, original = p["commands"];
		if (initial) {
			for (int64_t j = 0; j < original.size(); j++) {
				if (num(((Dictionary)original[j])["t"]) < 1.5) {
					commands.push_back(py::deepcopy(original[j]));
				}
			}
		}
		pieces.push_back(with(p, { { "props", py::deepcopy(p["props"]) }, { "commands", commands } }));
	}
	Array attacks, head_commands, forms;
	Dictionary base = pack.templates["6"];
	Box head{ num(base["xmp"]), num(base["ymp"]), num(base["wmp"]), num(base["hmp"]) };
	double cursor = 0.;
	String fs = session->flow_side;
	String previous_side = initial || !(fs == "U" || fs == "R" || fs == "D" || fs == "L") ? String("U") : fs;
	int64_t n_pieces = pieces.size();
	std::vector<Variant> donor_ids(n_pieces);
	for (int64_t i = 0; i < plan.size(); i++) {
		Dictionary slot = plan[i];
		int64_t ci = py::to_int(slot["course"]);
		Dictionary src = courses[ci];
		String mode = slot["mode"];
		double lo = num(slot["start"]), hi = num(slot["end"]);
		std::string key = slot_key(ci, lo, hi, mode);
		if (!pack.timing_cache.count(key)) {
			pack.timing_cache[key] = mode_timing(pack, ci, lo, hi, mode, true);
		}
		Timing timing = pack.timing_cache[key];
		const KinMap &native = slot_kinematics(pack, slot);
		auto lf = pack.layout_cache.find(key);
		if (lf == pack.layout_cache.end()) {
			lf = pack.layout_cache.emplace(key, snapshot_geometry(src, lo, hi, mode)).first;
		}
		Array refs = lf->second.first;
		double snapshot = lf->second.second;
		Array proxies;
		for (int64_t n = 0; n < n_pieces; n++) {
			Dictionary p = pieces[n];
			Dictionary props = ((Dictionary)p["props"]).duplicate(false);
			Pt q = profile_position(p, cursor);
			props["xmp"] = q[0];
			props["ymp"] = q[1];
			Dictionary proxy = with(p, { { "props", props } });
			proxy["_index"] = n;
			proxies.push_back(proxy);
		}
		if (mode == "nova") {
			session->assign_nova_rings(slot);
		}
		auto pairs = session->match_slot_pieces(proxies, refs, true);
		std::vector<std::optional<Pt>> targets(n_pieces);
		std::vector<Variant> lanes_(n_pieces);
		std::vector<Pt> entries(n_pieces);
		std::vector<std::vector<std::pair<double, double>>> transfer_curves(n_pieces), shape_curves(n_pieces);
		Dictionary orbit_map = sub(slot, "orbit_map");
		for (auto &[ours, theirs] : pairs) {
			int64_t n = ours["_index"];
			Dictionary tp = theirs["props"];
			Pt target{ num(tp["xmp"]), num(tp["ymp"]) };
			const Kin *k = nullptr;
			for (auto &row : native) {
				if (py::eq(row.first, theirs["source_id"])) {
					k = &row.second;
					break;
				}
			}
			if (k == nullptr) {
				*error = "sc_boss course: no native kinematics for a source piece";
				return Dictionary();
			}
			entries[n] = k->entry;
			transfer_curves[n] = k->transfer;
			shape_curves[n] = k->shape;
			donor_ids[n] = theirs["source_id"];
			Variant lane = orbit_map.get(theirs["source_id"], Variant());
			if (py::truthy(lane)) {
				Dictionary l = py::deepcopy(lane);
				lanes_[n] = l;
				target = CourseHost::ellipse_entry_point(dict({ { "xmp", l["xmp"] }, { "ymp", l["ymp"] }, { "radiusamp", l["radius"] }, { "radiusbmp", l["radius"] },
						{ "period", l["period"] }, { "pos", l["pos"] } }));
			}
			targets[n] = target;
		}
		std::vector<Pt> tgt(n_pieces);
		for (int64_t n = 0; n < n_pieces; n++) {
			tgt[n] = targets[n] ? *targets[n] : Pt{ 0, 0 };
		}
		if (mode == "pachinko") {
			auto balanced = balanced_targets(pieces, tgt, head, pack.scene["bounds"]);
			for (int64_t n = 0; n < n_pieces; n++) {
				tgt[n] = { (double)balanced[n][0], (double)balanced[n][1] };
			}
		}
		if (mode == "nova") {
			std::vector<std::pair<std::string, std::vector<int64_t>>> groups;
			std::map<std::string, Array> group_keys;
			for (int64_t n = 0; n < n_pieces; n++) {
				if (!py::truthy(lanes_[n])) {
					continue;
				}
				Dictionary l = lanes_[n];
				std::string gk = py::utf8(py::to_str(l["xmp"])) + "|" + py::utf8(py::to_str(l["ymp"])) + "|" + py::utf8(py::to_str(l["radius"])) + "|" +
						py::utf8(py::to_str(l["period"]));
				auto f = std::find_if(groups.begin(), groups.end(), [&](auto &g) { return g.first == gk; });
				if (f == groups.end()) {
					groups.push_back({ gk, { n } });
					group_keys[gk] = arr({ l["xmp"], l["ymp"], l["radius"], l["period"] });
				} else {
					f->second.push_back(n);
				}
			}
			for (auto &[gk, indices] : groups) {
				Array kv = group_keys[gk];
				for (size_t j = 0; j < indices.size(); j++) {
					int64_t n = indices[j];
					Dictionary l = lanes_[n];
					l["pos"] = (int64_t)(num(kv[3]) * (double)j / (double)indices.size());
					tgt[n] = CourseHost::ellipse_entry_point(dict({ { "xmp", kv[0] }, { "ymp", kv[1] }, { "radiusamp", kv[2] }, { "radiusbmp", kv[2] }, { "period", kv[3] }, { "pos", l["pos"] } }));
				}
			}
		}
		double direction_arrival, travel;
		if (initial && i == 0) {
			direction_arrival = 1.5;
			Array originals = first_course["platforms"];
			for (int64_t n = 0; n < n_pieces && n < originals.size(); n++) {
				Array commands = ((Dictionary)pieces[n])["commands"];
				Array oc = ((Dictionary)originals[n])["commands"];
				for (int64_t j = 0; j < oc.size(); j++) {
					Dictionary c = oc[j];
					double t = num(c["t"]);
					if (1.5 <= t && t < timing.outgoing && (c.has("movetoxmp") || property_of(c) == 41)) {
						commands.push_back(py::deepcopy(c));
					}
				}
			}
			travel = timing.assembled - direction_arrival;
		} else {
			std::vector<Pt> entry_points(n_pieces);
			for (int64_t n = 0; n < n_pieces; n++) {
				entry_points[n] = side_entry(entries[n], size_of(pieces[n]), head, slot["side"]);
			}
			std::vector<double> starts(n_pieces, cursor);
			auto entry_times = append_layout(pieces, entry_points, starts, head, 0., &transfer_curves, previous_side, slot["side"], mode == "nova", nullptr);
			auto shape_times = append_layout(pieces, tgt, entry_times, head, 0., &shape_curves, String(), String(), mode == "nova", nullptr);
			direction_arrival = median(entry_times);
			double arrived;
			if (mode == "pachinko" || mode == "nova") {
				arrived = *std::max_element(shape_times.begin(), shape_times.end());
			} else {
				std::vector<double> sorted = shape_times;
				std::sort(sorted.begin(), sorted.end());
				arrived = sorted[(size_t)((double)(sorted.size() - 1) * .9)];
			}
			travel = arrived - direction_arrival;
		}
		double arrived = direction_arrival + travel;
		double attack_at = arrived + timing.lead_s;
		double end = attack_at + timing.attack_s;
		if (initial && i == 0) {
			end = std::min(end, 43.);
			for (int64_t n = 0; n < n_pieces; n++) {
				Dictionary p = pieces[n];
				Array commands = p["commands"], kept;
				for (int64_t j = 0; j < commands.size(); j++) {
					if (num(((Dictionary)commands[j])["t"]) < end) {
						kept.push_back(commands[j]);
					}
				}
				p["commands"] = kept;
			}
		}
		String role = initial && i == 0 ? String("rise1") : (initial ? String("coarse_") : String("fine_")) + String(slot["side"]) + String::num_int64(i);
		forms.push_back(dict({ { "t", cursor }, { "side", slot["side"] }, { "mode", mode }, { "role", role }, { "settle_t", arrived },
				{ "direction_arrival_t", direction_arrival }, { "attack_t", attack_at }, { "end_t", end }, { "source_attack_s", timing.attack_s },
				{ "layout_source", slot["course"] }, { "snapshot_t", snapshot } }));
		if (mode == "ladder") {
			auto retraction = ladder_retraction(pack, slot, slot["side"]);
			if (retraction) {
				Array rproxies;
				for (int64_t n = 0; n < n_pieces; n++) {
					Dictionary p = pieces[n];
					Dictionary props = ((Dictionary)p["props"]).duplicate(false);
					Pt q = profile_position(p, attack_at + retraction->delay);
					props["xmp"] = q[0];
					props["ymp"] = q[1];
					Dictionary proxy = with(p, { { "props", props } });
					proxy["_index"] = n;
					rproxies.push_back(proxy);
				}
				std::vector<Pt> collapse(n_pieces);
				std::vector<std::vector<std::pair<double, double>>> speeds(n_pieces);
				for (auto &[ours, theirs] : session->match_slot_pieces(rproxies, retraction->refs, true)) {
					int64_t n = ours["_index"];
					Dictionary tp = theirs["props"];
					collapse[n] = { num(tp["xmp"]), num(tp["ymp"]) };
					speeds[n] = retraction->curves[py::utf8(py::to_str(theirs["source_id"]))];
				}
				std::vector<double> starts(n_pieces, attack_at + retraction->delay);
				append_layout(pieces, collapse, starts, head, 0., &speeds, String(), String(), false, nullptr);
				((Dictionary)forms[forms.size() - 1])["retract_t"] = attack_at + retraction->delay;
			}
		}
		for (int64_t n = 0; n < n_pieces; n++) {
			if (!py::truthy(lanes_[n])) {
				continue;
			}
			Dictionary l = lanes_[n];
			Dictionary e = dict({ { "xmp", l["xmp"] }, { "ymp", l["ymp"] }, { "radiusamp", l["radius"] }, { "radiusbmp", l["radius"] }, { "period", l["period"] },
					{ "pos", l["pos"] } });
			((Array)((Dictionary)pieces[n])["commands"]).push_back(dict({ { "t", arrived }, { "modifyprops", modify41(dict({ { "elliptical", e } })) } }));
		}
		Array payload = timing.attacks;
		// r4's Elite (difficulty nova_rate): the window's novas launched faster
		bool elite_nova = mode == "nova" && sub(pack.entities, "difficulty").has("nova_rate") &&
				num(sub(pack.entities, "difficulty")["nova_rate"]) != 1.;
		if (elite_nova) {
			bool ok = false;
			Array bursts = nova_payload(pack, timing, attack_at, end, &ok);
			if (ok) {
				for (int64_t j = 0; j < timing.attacks.size(); j++) {
					if (((Dictionary)timing.attacks[j])["vid"] != Variant("scboss.gshot")) {
						bursts.push_back(timing.attacks[j]);
					}
				}
				payload = bursts;
			} else {
				elite_nova = false;
			}
		}
		if (mode == "nova") {
			payload = nova_for_side(pack, src, slot, payload);
		}
		for (int64_t j = 0; j < payload.size(); j++) {
			Dictionary a = payload[j];
			if (elite_nova && a["vid"] == Variant("scboss.gshot")) {
				// already in this window's time; the head opens its mouth
				// 1.32 s before each launch (choreography.py)
				attacks.push_back(a);
				if (py::truthy(pget(sub(a["props"], "move"), "to"))) {
					head_commands.push_back(dict({ { "t", std::max(arrived, num(a["t"]) - 1.32) },
							{ "modifyprops", dict({ { "property", (int64_t)49 }, { "decoded", dict({ { "animid", (int64_t)1 }, { "time", (int64_t)2112 } }) } }) } }));
				}
				continue;
			}
			double t = num(a["t"]);
			if (timing.first <= t && t <= timing.finish) {
				if (mode == "nova" && (a["vid"] == Variant("scboss.vortex") || a["vid"] == Variant("scboss.hopper"))) {
					continue;
				}
				Dictionary q = py::deepcopy(a);
				q["t"] = attack_at + (t - timing.first);
				if (num(q["t"]) <= end) {
					attacks.push_back(q);
				}
			}
		}
		Array src_head = src["head"];
		for (int64_t j = 0; j < src_head.size(); j++) {
			Dictionary c = src_head[j];
			double t = num(c["t"]);
			if (timing.first - timing.lead_s <= t && t < timing.finish) {
				Dictionary q = py::deepcopy(c);
				q["t"] = attack_at + t - timing.first;
				if (num(q["t"]) < end) {
					head_commands.push_back(q);
				}
			}
		}
		cursor = end;
		previous_side = slot["side"];
	}
	if (!exits) {
		for (int64_t n = 0; n < n_pieces; n++) {
			sort_commands(pieces[n]);
		}
		return dict({ { "source", dict({ { "synthesized", true } }) }, { "duration_s", cursor }, { "platforms", pieces }, { "attacks", attacks },
				{ "head", head_commands }, { "formations", forms }, { "synthesized", dict({ { "tag", "fine-state-owned" }, { "plan", plan } }) } });
	}
	Dictionary last = plan[plan.size() - 1];
	int64_t last_course = py::to_int(last["course"]);
	Dictionary src = courses[last_course];
	Terminal tail = terminal_lanes(pack, last_course, true, error);
	if (!error->empty()) {
		return Dictionary();
	}
	forms.push_back(dict({ { "t", cursor }, { "side", "D" }, { "mode", "exit" }, { "role", "exit_down" }, { "source_departure_s", tail.departure } }));
	double split_at = cursor + tail.split - tail.departure;
	forms.push_back(dict({ { "t", split_at }, { "side", "LR" }, { "mode", "exit" }, { "role", "exit_split" }, { "source_departure_s", tail.departure },
			{ "source_split_s", tail.split } }));
	double end = cursor + num(src["duration_s"]) - tail.departure;
	for (int64_t n = 0; n < n_pieces; n++) {
		Dictionary p = pieces[n];
		const std::pair<Lane, Lane> *own = nullptr;
		for (auto &row : tail.lanes) {
			if (py::eq(row.first, donor_ids[n])) {
				own = &row.second;
				break;
			}
		}
		if (own == nullptr) {
			*error = "sc_boss course: no terminal lane for a piece";
			return Dictionary();
		}
		for (const Lane *lane : { &own->first, &own->second }) {
			double at = cursor + lane->t - tail.departure;
			Dictionary move = py::deepcopy(lane->motion.move);
			Pt start = profile_position(p, at);
			Array wp = ((Dictionary)move["waypoint"])["points"];
			Dictionary first = wp[0];
			Pt firstp{ num(first["xmp"]), num(first["ymp"]) };
			auto path = route(start, firstp, size_of(p), head);
			std::vector<double> legs;
			Pt lastp = start;
			for (auto &q : path) {
				legs.push_back(dist(lastp, q));
				lastp = q;
			}
			double length = py::sum(legs);
			double duration = std::max(num(first["dt"]) / 1000., length / (MAX_PLATFORM_SPEED_PX_S * 256.));
			Array patched;
			lastp = start;
			for (auto &target : path) {
				double dt = duration * dist(lastp, target) / std::max(1., length);
				patched.push_back(dict({ { "xmp", (int64_t)target[0] }, { "ymp", (int64_t)target[1] }, { "dt", std::max((int64_t)1, (int64_t)std::ceil(dt * 1000)) } }));
				lastp = target;
			}
			Array rebuilt = patched;
			for (int64_t k = 1; k < wp.size(); k++) {
				rebuilt.push_back(wp[k]);
			}
			((Dictionary)move["waypoint"])["points"] = rebuilt;
			((Array)p["commands"]).push_back(dict({ { "t", round_to(at, 6) }, { "modifyprops", modify41(move) } }));
		}
	}
	for (int64_t n = 0; n < n_pieces; n++) {
		sort_commands(pieces[n]);
	}
	return dict({ { "source", dict({ { "synthesized", true } }) }, { "duration_s", end }, { "platforms", pieces }, { "attacks", attacks }, { "head", head_commands },
			{ "formations", forms }, { "synthesized", dict({ { "tag", "state-owned" }, { "plan", plan } }) }, { "exit_down_s", cursor }, { "exit_split_s", split_at },
			{ "second_shatter_s", end } });
}

} // namespace boss
} // namespace sc
} // namespace fullrun
