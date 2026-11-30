#include "mission_kernel.h"

#include "mission_grid.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/templates/sort_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector2i.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace godot;

namespace {

// JungleCommon.slab_key
String slab_key(const Array &p) {
	return String::num_int64((int64_t)p[0]) + "," + String::num_int64((int64_t)p[1]) + ","
			+ String::num_int64((int64_t)p[2]) + "," + String::num_int64((int64_t)p[3]);
}

} // namespace

void MissionKernel::_bind_methods() {
	ClassDB::bind_method(D_METHOD("has_slab", "platforms", "p"), &MissionKernel::has_slab);
	ClassDB::bind_method(D_METHOD("platform_of", "platforms", "protected_platforms", "x", "y", "pad"),
			&MissionKernel::platform_of);
	ClassDB::bind_method(D_METHOD("sync_actor", "row", "at", "interval"), &MissionKernel::sync_actor);
	ClassDB::bind_method(D_METHOD("city_cargo_step", "actors", "fixed_grid", "dt"), &MissionKernel::city_cargo_step);
	ClassDB::bind_method(D_METHOD("lab_bullet_hit", "surfaces", "start", "end"), &MissionKernel::lab_bullet_hit);
	ClassDB::bind_method(D_METHOD("forest_platforms", "actors", "rules", "time"), &MissionKernel::forest_platforms);
	ClassDB::bind_method(D_METHOD("forest_ground", "a", "dt", "solids", "platform_boxes", "actors"),
			&MissionKernel::forest_ground);
	ClassDB::bind_method(D_METHOD("forest_embedded", "pos", "w", "h", "solids"), &MissionKernel::forest_embedded);
	ClassDB::bind_method(D_METHOD("forest_sweep", "start", "end", "size", "boxes"), &MissionKernel::forest_sweep);
	ClassDB::bind_method(D_METHOD("lab_sweep", "x", "y", "tx", "ty", "rows", "radius"), &MissionKernel::lab_sweep);
	ClassDB::bind_method(D_METHOD("city_boxes", "actors"), &MissionKernel::city_boxes);
	ClassDB::bind_method(D_METHOD("city_wire", "controller"), &MissionKernel::city_wire);
	ClassDB::bind_method(D_METHOD("city_target", "players", "a", "distance"), &MissionKernel::city_target);
}

bool MissionKernel::has_slab(const Array &platforms, const Array &p) const {
	int64_t a = p[0], b = p[1], c = p[2], d = p[3];
	for (int64_t i = 0; i < platforms.size(); i++) {
		Array q = platforms[i];
		if ((int64_t)q[0] == a && (int64_t)q[1] == b && (int64_t)q[2] == c && (int64_t)q[3] == d) {
			return true;
		}
	}
	return false;
}

Variant MissionKernel::platform_of(const Array &platforms, const Dictionary &protected_platforms, double x, double y,
		double pad) const {
	Variant best;
	double best_score = std::numeric_limits<double>::infinity();
	bool check_protected = !protected_platforms.is_empty();
	for (int64_t i = 0; i < platforms.size(); i++) {
		Array plat = platforms[i];
		if (check_protected && protected_platforms.has(slab_key(plat))) {
			continue;
		}
		double px = plat[0];
		double py = plat[1];
		double pw = plat[2];
		if (px - pad <= x && x <= px + pw + pad && py - 200000.0 <= y && y <= py + 200000.0) {
			double score = std::abs(py - y) + std::abs(px + pw / 2.0 - x);
			if (best.get_type() == Variant::NIL || score < best_score) {
				best_score = score;
				best = platforms[i];
			}
		}
	}
	return best;
}

Array MissionKernel::sync_actor(Dictionary row, double at, const Variant &interval) const {
	Array out;
	if ((bool)row.get("native_motion", false)) {
		return out;
	}
	if (at < (double)row["send_at"]) {
		return out;
	}
	Array pos = row["pos"];
	Array sent = row["sent"];
	double x = pos[0], y = pos[1];
	if (std::abs(x - (double)sent[0]) < 256.0 && std::abs(y - (double)sent[1]) < 256.0) {
		return out;
	}
	int64_t dt_ms = std::max<int64_t>(1, (int64_t)Math::round((at - (double)row["sent_at"]) * 1000.0));
	out.push_back(Math::round(x));
	out.push_back(Math::round(y));
	out.push_back(dt_ms);
	row["sent"] = pos.duplicate();
	row["sent_at"] = at;
	double next = interval.get_type() != Variant::NIL ? (double)interval
													  : (String(row["kind"]) == "projectile" ? 0.05 : 0.08);
	row["send_at"] = at + next;
	return out;
}

namespace {

inline int64_t grid_key(int64_t x, int64_t y) {
	return (int64_t)(((uint64_t)(uint32_t)x << 32) | (uint64_t)(uint32_t)y);
}

struct Crate {
	Dictionary row;
	double y;
};

// the cargo sort's comparator: `float(x.pos[1]) > float(y.pos[1])`
struct HigherY {
	bool operator()(const Crate &a, const Crate &b) const { return a.y > b.y; }
};

} // namespace

const MissionKernel::BoxGrid &MissionKernel::grid_of(Object *grid) const {
	uint64_t id = grid->get_instance_id();
	auto it = grids.find(id);
	if (it != grids.end()) {
		return it->second;
	}
	BoxGrid out;
	// a native Grid (CityMission.Grid._native): its own boxes
	MissionGrid *native = Object::cast_to<MissionGrid>((Object *)grid->get("_native"));
	if (native != nullptr) {
		for (const auto &cell : native->cell_map()) {
			std::vector<std::array<double, 4>> &boxes = out.cells[cell.first];
			for (int64_t idx : cell.second) {
				boxes.push_back(native->all_entries()[idx].box);
			}
		}
		return grids.emplace(id, std::move(out)).first->second;
	}
	Dictionary cells = grid->get("cells");
	Array keys = cells.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Vector2i at = keys[i];
		Array list = cells[keys[i]];
		std::vector<std::array<double, 4>> &boxes = out.cells[grid_key(at.x, at.y)];
		for (int64_t j = 0; j < list.size(); j++) {
			Array box = ((Array)list[j])[0];
			boxes.push_back({ (double)box[0], (double)box[1], (double)box[2], (double)box[3] });
		}
	}
	return grids.emplace(id, std::move(out)).first->second;
}

Array MissionKernel::city_cargo_step(const Dictionary &actors, Object *fixed_grid, double dt) const {
	Array out;
	std::vector<Crate> cargo;
	Array rows = actors.values();
	for (int64_t i = 0; i < rows.size(); i++) {
		Dictionary a = rows[i];
		if (String(a["kind"]) == "cargo") {
			cargo.push_back({ a, (double)((Array)a["pos"])[1] });
		}
	}
	if (!cargo.empty()) {
		SortArray<Crate, HigherY> sorter;
		sorter.sort(cargo.data(), (int64_t)cargo.size());
	}
	// crates by 64 px column
	std::unordered_map<int64_t, std::vector<size_t>> columns;
	for (size_t i = 0; i < cargo.size(); i++) {
		Array pos = cargo[i].row["pos"];
		Array size = cargo[i].row["size"];
		double bx = pos[0];
		int64_t from = (int64_t)std::floor(bx / 64.0);
		int64_t to = (int64_t)std::floor((bx + (double)size[0]) / 64.0);
		for (int64_t k = from; k <= to; k++) {
			columns[k].push_back(i);
		}
	}
	const BoxGrid *grid = fixed_grid != nullptr ? &grid_of(fixed_grid) : nullptr;
	const double cell = 256.0;
	for (size_t i = 0; i < cargo.size(); i++) {
		Dictionary a = cargo[i].row;
		Array pos = a["pos"];
		Array size = a["size"];
		Array vel = a["vel"];
		double x = pos[0];
		double y = pos[1];
		double w = size[0];
		double h = size[1];
		double bottom = y + h;
		vel[1] = (double)vel[1] + 781.25 * dt;
		double end = y + (double)vel[1] * dt;
		double top = std::numeric_limits<double>::infinity();
		double low = std::min(bottom - 0.05, end + h);
		double band[4] = { x, low, w, std::max(bottom - 0.05, end + h) - low };
		if (grid != nullptr) {
			int64_t gx0 = (int64_t)std::floor(band[0] / cell), gx1 = (int64_t)std::floor((band[0] + band[2]) / cell);
			int64_t gy0 = (int64_t)std::floor(band[1] / cell), gy1 = (int64_t)std::floor((band[1] + band[3]) / cell);
			for (int64_t gx = gx0; gx <= gx1; gx++) {
				for (int64_t gy = gy0; gy <= gy1; gy++) {
					auto it = grid->cells.find(grid_key(gx, gy));
					if (it == grid->cells.end()) {
						continue;
					}
					for (const std::array<double, 4> &box : it->second) {
						if (std::min(x + w, box[0] + box[2]) - std::max(x, box[0]) > 1.0 && bottom <= box[1] + 0.05
								&& end + h >= box[1]) {
							top = std::min(top, box[1]);
						}
					}
				}
			}
		}
		int64_t k0 = (int64_t)std::floor(x / 64.0), k1 = (int64_t)std::floor((x + w) / 64.0);
		Variant id = a["id"];
		for (int64_t k = k0; k <= k1; k++) {
			auto col = columns.find(k);
			if (col == columns.end()) {
				continue;
			}
			for (size_t j : col->second) {
				Dictionary b = cargo[j].row;
				Variant bid = b["id"];
				if (bid == id || !actors.has(bid)) {
					continue;
				}
				Array bpos = b["pos"];
				double bx = bpos[0];
				double by = bpos[1];
				double bw = ((Array)b["size"])[0];
				if (std::min(x + w, bx + bw) - std::max(x, bx) > 1.0 && bottom <= by + 0.05 && end + h >= by) {
					top = std::min(top, by);
				}
			}
		}
		bool rests = top < std::numeric_limits<double>::infinity();
		if (rests) {
			end = top - h;
			vel[1] = 0.0;
		}
		int64_t event = 0;
		double ey = 0.0;
		if (std::abs(end - y) > 0.001) {
			if (!(bool)a.get("falling", false)) {
				event = 1;
				ey = y;
			}
			a["falling"] = true;
			pos[1] = end;
		} else if ((bool)a.get("falling", false)) {
			a["falling"] = false;
			event = 2;
			ey = end;
		}
		Array result;
		result.push_back(a);
		result.push_back(rests ? 4 : 1);
		result.push_back(event);
		result.push_back(ey);
		out.push_back(result);
	}
	return out;
}

bool MissionKernel::lab_bullet_hit(const Array &surfaces, const Array &start, const Array &end) const {
	const double w = 5120.0;
	const double h = 5120.0;
	double sx = start[0], sy = start[1];
	double dx = (double)end[0] - sx;
	double dy = (double)end[1] - sy;
	for (int64_t i = 0; i < surfaces.size(); i++) {
		Array s = surfaces[i];
		if ((int64_t)s[2] != 1) {
			continue;
		}
		Array r = s[1];
		double r0 = r[0], r1 = r[1], r2 = r[2], r3 = r[3];
		double enter = 0.0;
		double leave = 1.0;
		bool miss = false;
		const double pairs[2][4] = { { sx, dx, r0 - w, r0 + r2 }, { sy, dy, r1 - h, r1 + r3 } };
		for (int k = 0; k < 2; k++) {
			const double *p = pairs[k];
			if (std::abs(p[1]) < 1e-12) {
				if (p[0] < p[2] || p[0] > p[3]) {
					miss = true;
					break;
				}
			} else {
				double a = (p[2] - p[0]) / p[1];
				double b = (p[3] - p[0]) / p[1];
				enter = std::max(enter, std::min(a, b));
				leave = std::min(leave, std::max(a, b));
			}
		}
		if (!miss && enter <= leave) {
			return true;
		}
	}
	return false;
}

Array MissionKernel::forest_platforms(const Dictionary &actors, const Dictionary &r, double time) const {
	Array out;
	double ia = r["initial_accel_px_s2"];
	double acc = r["accel_px_s2"];
	Array rows = actors.values();
	for (int64_t i = 0; i < rows.size(); i++) {
		Dictionary a = rows[i];
		if (String(a["kind"]) != "platform") {
			continue;
		}
		double age = time - (double)a["born"];
		Array pos = a["pos"];
		a["previous_y"] = pos[1];
		double first = std::min(age, 2.0);
		double y = (double)a["origin_y"] + ia * first * first / 2.0;
		double v = ia * first;
		bool accelerated_now = false;
		bool removed = false;
		if (age >= 2.0) {
			double t = age - 2.0;
			double rise = a["rise_speed"];
			double reach = std::max(0.0, (-rise - v) / acc);
			double t1 = std::min(t, reach);
			y += v * t1 + acc * t1 * t1 / 2.0 - rise * std::max(0.0, t - reach);
			if (!(bool)a["accelerated"]) {
				a["accelerated"] = true;
				accelerated_now = true;
			}
			if (y <= (double)a["ceiling"]) {
				removed = true;
			}
		}
		if (!removed) {
			pos[1] = y;
		}
		Array rec;
		rec.push_back(a);
		rec.push_back(accelerated_now);
		rec.push_back(removed);
		out.push_back(rec);
	}
	return out;
}

bool MissionKernel::forest_ground(Dictionary a, double dt, const Array &solids, const Array &platform_boxes,
		const Dictionary &actors) const {
	Array pos = a["pos"];
	Array size = a["size"];
	Array vel = a["vel"];
	double x = pos[0], y = pos[1], w = size[0], h = size[1], vx = vel[0], vy = vel[1];
	double nx = x + vx * dt;
	Variant riding = a.get("riding", Variant());
	if (riding.get_type() != Variant::NIL) {
		Variant support_v = actors.get(a["riding"], Variant());
		bool on = false;
		if (support_v.get_type() != Variant::NIL) {
			Dictionary support = support_v;
			Array sp = support["pos"];
			Array ss = support["size"];
			on = x + w > (double)sp[0] && x < (double)sp[0] + (double)ss[0];
			if (on) {
				y += (double)sp[1] - (double)support["previous_y"];
			}
		}
		if (!on) {
			a["riding"] = Variant();
		}
	}
	for (int64_t i = 0; i < solids.size(); i++) {
		Array s = solids[i];
		double s0 = s[0], s1 = s[1], s2 = s[2], s3 = s[3];
		if (y + h > s1 + 0.01 && y < s1 + s3 - 0.01) {
			if (vx > 0 && x + w <= s0 + 0.01 && nx + w > s0) {
				nx = s0 - w;
			}
			if (vx < 0 && x >= s0 + s2 - 0.01 && nx < s0 + s2) {
				nx = s0 + s2;
			}
		}
	}
	vy += (double)a["gravity"] * dt;
	double ny = y + vy * dt;
	bool was_grounded = a["grounded"];
	a["grounded"] = false;
	const double inf = std::numeric_limits<double>::infinity();
	if (vy >= 0) {
		double floor_y = inf;
		for (int64_t i = 0; i < solids.size(); i++) {
			Array s = solids[i];
			double s0 = s[0], s1 = s[1], s2 = s[2];
			if (nx + w > s0 + 0.01 && nx < s0 + s2 - 0.01 && y + h <= s1 + 0.1 && ny + h >= s1) {
				floor_y = std::min(floor_y, s1);
			}
		}
		double plat_y = inf;
		Variant plat_id;
		for (int64_t i = 0; i < platform_boxes.size(); i++) {
			Array pb = platform_boxes[i];
			double b1 = pb[1], b2 = pb[2], b3 = pb[3], b5 = pb[5];
			if (nx + w > b1 + 0.01 && nx < b1 + b3 - 0.01 && y + h <= b5 + 0.5 && ny + h >= b2) {
				if (b2 < plat_y) {
					plat_y = b2;
					plat_id = pb[0];
				}
			}
		}
		if (plat_id.get_type() != Variant::NIL && (floor_y == inf || plat_y <= floor_y)) {
			floor_y = plat_y;
			a["riding"] = plat_id;
		}
		if (floor_y < inf) {
			ny = floor_y - h;
			vy = 0.0;
			a["grounded"] = true;
		}
	} else {
		double ceil_y = -inf;
		for (int64_t i = 0; i < solids.size(); i++) {
			Array s = solids[i];
			double s0 = s[0], s1 = s[1], s2 = s[2], s3 = s[3];
			if (nx + w > s0 + 0.01 && nx < s0 + s2 - 0.01 && y >= s1 + s3 - 0.1 && ny <= s1 + s3) {
				ceil_y = std::max(ceil_y, s1 + s3);
			}
		}
		if (ceil_y > -inf) {
			ny = ceil_y;
			vy = 0.0;
		}
	}
	Array next;
	next.push_back(nx);
	next.push_back(ny);
	a["pos"] = next;
	((Array)a["vel"])[1] = vy;
	return was_grounded;
}

bool MissionKernel::forest_embedded(const Array &pos, double w, double h, const Array &solids) const {
	double px = pos[0], py = pos[1];
	for (int64_t i = 0; i < solids.size(); i++) {
		Array box = solids[i];
		double b0 = box[0], b1 = box[1], b2 = box[2], b3 = box[3];
		if (px + w > b0 + 0.05 && px < b0 + b2 - 0.05 && py + h > b1 + 0.05 && py < b1 + b3 - 0.05) {
			return true;
		}
	}
	return false;
}

double MissionKernel::forest_sweep(const Array &start, const Array &end, const Array &size, const Array &boxes) const {
	double u = -1.0;
	for (int64_t i = 0; i < boxes.size(); i++) {
		Array rect = boxes[i];
		// ForestMission.swept_box
		double lo = 0.0;
		double hi = 1.0;
		bool miss = false;
		for (int j = 0; j < 2; j++) {
			double p = start[j];
			double q = end[j];
			double w = size[j];
			double a = (double)rect[j] - w;
			double b = (double)rect[j] + (double)rect[j + 2];
			double delta = q - p;
			if (std::abs(delta) < 1e-9) {
				if (p <= a || p >= b) {
					miss = true;
					break;
				}
			} else {
				double uu = (a - p) / delta;
				double vv = (b - p) / delta;
				lo = std::max(lo, std::min(uu, vv));
				hi = std::min(hi, std::max(uu, vv));
				if (hi < lo) {
					miss = true;
					break;
				}
			}
		}
		double hh = (!miss && hi >= 0.0 && lo <= 1.0) ? lo : -1.0;
		if (hh >= 0.0 && (u < 0.0 || hh < u)) {
			u = hh;
		}
	}
	return u;
}

double MissionKernel::lab_sweep(double x, double y, double tx, double ty, const Array &rows, double radius) const {
	double best = std::numeric_limits<double>::infinity();
	for (int64_t i = 0; i < rows.size(); i++) {
		Array box = ((Array)rows[i])[1];
		// LabHardMission.swept_hit
		const double axes[2][4] = { { x, tx - x, (double)box[0] - radius, (double)box[2] + radius },
			{ y, ty - y, (double)box[1] - radius, (double)box[3] + radius } };
		double lo = 0.0;
		double hi = 1.0;
		bool miss = false;
		for (int k = 0; k < 2; k++) {
			double origin = axes[k][0];
			double delta = axes[k][1];
			if (std::abs(delta) < 1e-12) {
				if (origin < axes[k][2] || origin > axes[k][3]) {
					miss = true;
					break;
				}
				continue;
			}
			double a = (axes[k][2] - origin) / delta;
			double b = (axes[k][3] - origin) / delta;
			lo = std::max(lo, std::min(a, b));
			hi = std::min(hi, std::max(a, b));
			if (lo > hi) {
				miss = true;
				break;
			}
		}
		if (!miss && lo >= 0.0 && lo <= 1.0 && lo < best) {
			best = lo;
		}
	}
	return best;
}

Array MissionKernel::city_boxes(const Dictionary &actors) const {
	Array entries, cargo, carts, plat;
	Array rows = actors.values();
	const Variant kind_key = String("kind"), pos_key = String("pos"), size_key = String("size"), id_key = String("id");
	const String s_cargo = "cargo", s_cart = "cart";
	for (int64_t i = 0; i < rows.size(); i++) {
		Dictionary a = rows[i];
		String kind = a[kind_key];
		bool is_cargo = kind == s_cargo;
		if (!is_cargo && kind != s_cart) {
			continue;
		}
		Array pos = a[pos_key];
		Array size = a[size_key];
		Array box;
		box.push_back(pos[0]);
		box.push_back(pos[1]);
		box.push_back(size[0]);
		box.push_back(size[1]);
		Array entry;
		entry.push_back(box);
		if (is_cargo) {
			entry.push_back((int64_t)a[id_key]);
			entries.push_back(entry);
			cargo.push_back(box);
		} else {
			entry.push_back(0);
			carts.push_back(box);
			plat.push_back(entry);
		}
	}
	Array out;
	out.push_back(entries);
	out.push_back(cargo);
	out.push_back(carts);
	out.push_back(plat);
	return out;
}

void MissionKernel::city_wire(Object *controller) const {
	Dictionary actors = controller->get("actors");
	double time = controller->get("time");
	Array events = controller->get("events");
	const Variant kind_key = String("kind"), at_key = String("at"), id_key = String("id"), pos_key = String("pos"),
				  values_key = String("values"), wire_y = String("wire_y"), wire_linear = String("wire_linear"),
				  heading = String("heading"), wire_facing = String("wire_facing"), facing = String("facing"),
				  FACING = String("FACING");
	const String s_move = "move", s_props = "props", s_cargo = "cargo", s_missile = "missile", s_worm = "worm",
				 s_wormpart = "wormpart";
	static const char *still[] = { "sentry", "cargo", "blast", "fx", "cart", "arm", "anchor", "tank_wreck" };
	auto emit = [&](const String &k, const Dictionary &data) {
		// Controller.emit: {"kind", "at"} merged with the data
		Dictionary e;
		e[kind_key] = k;
		e[at_key] = time;
		e.merge(data, true);
		events.push_back(e);
	};
	auto move = [&](const Dictionary &a) {
		Dictionary data;
		data[id_key] = (int64_t)a[id_key];
		data[pos_key] = ((Array)a[pos_key]).duplicate();
		emit(s_move, data);
	};
	auto props = [&](const Dictionary &a, const Variant &value) {
		Dictionary values;
		values[FACING] = value;
		Dictionary data;
		data[id_key] = (int64_t)a[id_key];
		data[values_key] = values;
		emit(s_props, data);
	};
	Array rows = actors.values();
	for (int64_t i = 0; i < rows.size(); i++) {
		Dictionary a = rows[i];
		String k = a[kind_key];
		if (k == s_cargo) {
			Array pos = a[pos_key];
			if ((double)a.get(wire_y, pos[1]) != (double)pos[1]) {
				move(a);
			}
			a[wire_y] = ((Array)a[pos_key])[1];
		}
		bool listed = false;
		for (const char *name : still) {
			if (k == name) {
				listed = true;
				break;
			}
		}
		if (!listed && !(bool)a.get(wire_linear, false)) {
			move(a);
		}
		if (k == s_missile) {
			props(a, (int64_t)Math::round(Math::rad_to_deg((double)a[heading])));
		}
		if ((k == s_worm || k == s_wormpart) && a.get(wire_facing, Variant()) != a[facing]) {
			a[wire_facing] = a[facing];
			props(a, a[facing]);
		}
	}
}

Variant MissionKernel::city_target(const Dictionary &players, const Dictionary &a, double distance) const {
	// CityMission.center
	Array pos = a["pos"];
	Array size = a["size"];
	double cx = (double)pos[0] + (double)size[0] / 2.0;
	double cy = (double)pos[1] + (double)size[1] / 2.0;
	Variant best;
	double bd = std::numeric_limits<double>::infinity();
	String bk;
	Array keys = players.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Array p = players[keys[i]];
		// CityMission.dist: Vector2s
		double d = Vector2((real_t)cx, (real_t)cy).distance_to(Vector2((real_t)(double)p[0], (real_t)(double)p[1]));
		String sk = UtilityFunctions::str(keys[i]);
		if (d < bd || (d == bd && sk < bk)) {
			bd = d;
			bk = sk;
			best = players[keys[i]];
		}
	}
	return best.get_type() != Variant::NIL && bd <= distance ? best : Variant();
}
