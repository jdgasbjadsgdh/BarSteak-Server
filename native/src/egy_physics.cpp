// Lane W module G1: see egy_physics.h. Each function names the engine
// function it follows (Godot 4.7.1); the comments in quotes are the engine's.
#include "egy_physics.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace egyphys {

namespace {

// the engine's #defines are double literals: an expression that mixes one
// with real_t is evaluated in double, as there
constexpr double CMP_EPSILON = 0.00001;
constexpr double FLOOR_ANGLE_THRESHOLD = 0.01;
constexpr double TEST_MOTION_MARGIN_MIN_VALUE = 0.0001;
constexpr double TEST_MOTION_MIN_CONTACT_DEPTH_FACTOR = 0.05;
constexpr double PI_D = 3.1415926535897932384626433833;
// GodotShape2D
const double segment_is_valid_support_threshold = 0.99998;
const double segment_is_valid_support_threshold_lower = std::sqrt(1.0 - segment_is_valid_support_threshold * segment_is_valid_support_threshold);

// ---- the engine's math (core/math), in real_t

inline real_t dot(const Vector2 &a, const Vector2 &b) { return a.x * b.x + a.y * b.y; }
inline real_t length_squared(const Vector2 &v) { return v.x * v.x + v.y * v.y; }
inline real_t length(const Vector2 &v) { return std::sqrt(v.x * v.x + v.y * v.y); }
inline bool is_finite(const Vector2 &v) { return std::isfinite(v.x) && std::isfinite(v.y); }
// Vector2::normalize
inline Vector2 normalized(const Vector2 &p) {
	if (!is_finite(p)) return Vector2();
	real_t l = length_squared(p);
	if (l == 0) return Vector2();
	l = std::sqrt(l);
	return Vector2(p.x / l, p.y / l);
}
inline Vector2 orthogonal(const Vector2 &v) { return Vector2(v.y, -v.x); }
inline Vector2 mul(const Vector2 &v, real_t s) { return Vector2(v.x * s, v.y * s); }
inline Vector2 slide(const Vector2 &v, const Vector2 &n) { return v - mul(n, dot(v, n)); }
inline Vector2 plane_project(const Vector2 &n, real_t d, const Vector2 &vec) { return vec - mul(n, dot(n, vec) - d); }
inline bool is_zero_approx(real_t s) { return std::abs(s) < (float)CMP_EPSILON; }
inline bool is_zero_approx(const Vector2 &v) { return is_zero_approx(v.x) && is_zero_approx(v.y); }
inline bool is_equal_approx(real_t a, real_t b) {
	if (a == b) return true;
	float tolerance = (float)CMP_EPSILON * std::abs(a);
	if (tolerance < (float)CMP_EPSILON) tolerance = (float)CMP_EPSILON;
	return std::abs(a - b) < tolerance;
}
inline real_t acos_g(real_t x) { return x < -1 ? (float)PI_D : (x > 1 ? 0 : std::acos(x)); }
inline real_t distance_squared(const Vector2 &a, const Vector2 &b) { return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y); }
inline real_t MINr(real_t a, real_t b) { return a < b ? a : b; }
inline real_t MAXr(real_t a, real_t b) { return a > b ? a : b; }

// Rect2 (core/math/rect2.h)
inline Rect2 rect_merge(const Rect2 &a, const Rect2 &p) {
	Rect2 r;
	r.position = Vector2(MINr(p.position.x, a.position.x), MINr(p.position.y, a.position.y));
	const Vector2 pe = p.position + p.size, ae = a.position + a.size;
	r.size = Vector2(MAXr(pe.x, ae.x), MAXr(pe.y, ae.y));
	r.size = r.size - r.position;
	return r;
}
inline Rect2 rect_grow(const Rect2 &a, real_t by) {
	Rect2 g = a;
	g.position.x -= by;
	g.position.y -= by;
	g.size.x += by * 2;
	g.size.y += by * 2;
	return g;
}
inline void rect_expand_to(Rect2 &r, const Vector2 &v) {
	Vector2 begin = r.position;
	Vector2 end = r.position + r.size;
	if (v.x < begin.x) begin.x = v.x;
	if (v.y < begin.y) begin.y = v.y;
	if (v.x > end.x) end.x = v.x;
	if (v.y > end.y) end.y = v.y;
	r.position = begin;
	r.size = end - begin;
}
inline bool rect_intersects(const Rect2 &a, const Rect2 &p) {
	if (a.position.x >= (p.position.x + p.size.x)) return false;
	if ((a.position.x + a.size.x) <= p.position.x) return false;
	if (a.position.y >= (p.position.y + p.size.y)) return false;
	if ((a.position.y + a.size.y) <= p.position.y) return false;
	return true;
}
// Transform2D::xform(Rect2) for a translation by `origin`
inline Rect2 rect_xform(const Rect2 &r, const Vector2 &origin) {
	const Vector2 x(r.size.x * 1.0f, r.size.x * 0.0f);
	const Vector2 y(r.size.y * 0.0f, r.size.y * 1.0f);
	const Vector2 pos = Vector2(r.position.x * 1.0f + r.position.y * 0.0f, r.position.x * 0.0f + r.position.y * 1.0f) + origin;
	Rect2 n;
	n.position = pos;
	rect_expand_to(n, pos + x);
	rect_expand_to(n, pos + y);
	rect_expand_to(n, pos + x + y);
	return n;
}
// Transform2D::xform(Vector2) for a translation
inline Vector2 xf(const Vector2 &v, const Vector2 &origin) {
	return Vector2(1.0f * v.x + 0.0f * v.y, 0.0f * v.x + 1.0f * v.y) + origin;
}
// the inverse translation's origin (Transform2D::affine_inverse: basis_xform(-origin))
inline Vector2 inv_origin(const Vector2 &origin) {
	const Vector2 m = -origin;
	return Vector2(1.0f * m.x + -0.0f * m.y, -0.0f * m.x + 1.0f * m.y);
}
// Rect2::intersects_segment
bool rect_intersects_segment(const Rect2 &box, const Vector2 &p_from, const Vector2 &p_to, Vector2 *r_pos, Vector2 *r_normal) {
	real_t min = 0, max = 1;
	int axis = 0;
	real_t sign = 0;
	for (int i = 0; i < 2; i++) {
		real_t seg_from = p_from[i];
		real_t seg_to = p_to[i];
		real_t box_begin = box.position[i];
		real_t box_end = box_begin + box.size[i];
		real_t cmin, cmax;
		real_t csign;
		if (seg_from < seg_to) {
			if (seg_from > box_end || seg_to < box_begin) return false;
			real_t length = seg_to - seg_from;
			cmin = (seg_from < box_begin) ? ((box_begin - seg_from) / length) : 0;
			cmax = (seg_to > box_end) ? ((box_end - seg_from) / length) : 1;
			csign = -1.0;
		} else {
			if (seg_to > box_end || seg_from < box_begin) return false;
			real_t length = seg_to - seg_from;
			cmin = (seg_from > box_end) ? (box_end - seg_from) / length : 0;
			cmax = (seg_to < box_begin) ? (box_begin - seg_from) / length : 1;
			csign = 1.0;
		}
		if (cmin > min) {
			min = cmin;
			axis = i;
			sign = csign;
		}
		if (cmax < max) max = cmax;
		if (max < min) return false;
	}
	Vector2 rel = p_to - p_from;
	if (r_normal) {
		Vector2 normal;
		normal[axis] = sign;
		*r_normal = normal;
	}
	if (r_pos) *r_pos = p_from + mul(rel, min);
	return true;
}
// Geometry2D::segment_intersects_segment
bool segment_intersects_segment(const Vector2 &p_from_a, const Vector2 &p_to_a, const Vector2 &p_from_b, const Vector2 &p_to_b, Vector2 *r_result) {
	Vector2 B = p_to_a - p_from_a;
	Vector2 C = p_from_b - p_from_a;
	Vector2 D = p_to_b - p_from_a;
	real_t ABlen = dot(B, B);
	if (ABlen <= 0) return false;
	Vector2 Bn = Vector2(B.x / ABlen, B.y / ABlen);
	C = Vector2(C.x * Bn.x + C.y * Bn.y, C.y * Bn.x - C.x * Bn.y);
	D = Vector2(D.x * Bn.x + D.y * Bn.y, D.y * Bn.x - D.x * Bn.y);
	if ((C.y < (real_t)-CMP_EPSILON && D.y < (real_t)-CMP_EPSILON) || (C.y > (real_t)CMP_EPSILON && D.y > (real_t)CMP_EPSILON)) return false;
	if (is_equal_approx(C.y, D.y)) return false;
	real_t ABpos = D.x + (C.x - D.x) * D.y / (D.y - C.y);
	if ((ABpos < 0) || (ABpos > 1)) return false;
	if (r_result) *r_result = p_from_a + mul(B, ABpos);
	return true;
}
// Geometry2D::get_closest_point_to_segment_uncapped
Vector2 closest_point_to_segment_uncapped(const Vector2 &p_point, const Vector2 &a, const Vector2 &b) {
	Vector2 p = p_point - a;
	Vector2 n = b - a;
	real_t l2 = length_squared(n);
	if (l2 < 1e-20f) return a;
	real_t d = dot(n, p) / l2;
	return a + mul(n, d);
}

// ---- shapes (godot_shape_2d)

void project_range(const Shape &s, const Vector2 &p_normal, const Vector2 &origin, real_t &r_min, real_t &r_max) {
	if (s.type == Shape::RECTANGLE) {
		// "no matter the angle, the box is mirrored anyway"
		r_max = -1e20;
		r_min = 1e20;
		for (int i = 0; i < 4; i++) {
			real_t d = dot(p_normal, xf(Vector2(((i & 1) * 2 - 1) * s.half_extents.x, ((i >> 1) * 2 - 1) * s.half_extents.y), origin));
			if (d > r_max) r_max = d;
			if (d < r_min) r_min = d;
		}
		return;
	}
	if (s.points.empty()) {
		r_min = r_max = 0;
		return;
	}
	r_min = r_max = dot(p_normal, xf(s.points[0], origin));
	for (size_t i = 1; i < s.points.size(); i++) {
		real_t d = dot(p_normal, xf(s.points[i], origin));
		if (d > r_max) r_max = d;
		if (d < r_min) r_min = d;
	}
}

void project_range_cast(const Shape &s, const Vector2 &p_cast, const Vector2 &p_normal, const Vector2 &origin, real_t &r_min, real_t &r_max) {
	real_t mina, maxa, minb, maxb;
	const Vector2 ofsb = origin + p_cast;
	project_range(s, p_normal, origin, mina, maxa);
	project_range(s, p_normal, ofsb, minb, maxb);
	r_min = MINr(mina, minb);
	r_max = MAXr(maxa, maxb);
}

void get_supports(const Shape &s, const Vector2 &p_normal, Vector2 *r_supports, int &r_amount) {
	if (s.type == Shape::RECTANGLE) {
		for (int i = 0; i < 2; i++) {
			Vector2 ag;
			ag[i] = 1.0;
			real_t dp = dot(ag, p_normal);
			if (std::abs(dp) <= segment_is_valid_support_threshold) continue;
			real_t sgn = dp > 0 ? 1.0 : -1.0;
			r_amount = 2;
			r_supports[0][i] = s.half_extents[i] * sgn;
			r_supports[0][i ^ 1] = s.half_extents[i ^ 1];
			r_supports[1][i] = s.half_extents[i] * sgn;
			r_supports[1][i ^ 1] = -s.half_extents[i ^ 1];
			return;
		}
		r_amount = 1;
		r_supports[0] = Vector2((p_normal.x < 0) ? -s.half_extents.x : s.half_extents.x, (p_normal.y < 0) ? -s.half_extents.y : s.half_extents.y);
		return;
	}
	int support_idx = -1;
	real_t d = -1e10;
	r_amount = 0;
	const int count = (int)s.points.size();
	for (int i = 0; i < count; i++) {
		real_t ld = dot(p_normal, s.points[i]);
		if (ld > d) {
			support_idx = i;
			d = ld;
		}
		if (dot(s.normals[i], p_normal) > segment_is_valid_support_threshold) {
			r_amount = 2;
			r_supports[0] = s.points[i];
			r_supports[1] = s.points[(i + 1) % count];
			return;
		}
	}
	if (support_idx == -1) return;
	r_amount = 1;
	r_supports[0] = s.points[support_idx];
}

void get_supports_transformed_cast(const Shape &s, const Vector2 &p_cast, const Vector2 &p_normal, const Vector2 &origin, Vector2 *r_supports, int &r_amount) {
	get_supports(s, normalized(Vector2(1.0f * p_normal.x + 0.0f * p_normal.y, 0.0f * p_normal.x + 1.0f * p_normal.y)), r_supports, r_amount);
	for (int i = 0; i < r_amount; i++) r_supports[i] = xf(r_supports[i], origin);
	if (r_amount == 1) {
		if (std::abs(dot(p_normal, normalized(p_cast))) < segment_is_valid_support_threshold_lower) {
			// "make line because they are parallel"
			r_amount = 2;
			r_supports[1] = r_supports[0] + p_cast;
		} else if (dot(p_cast, p_normal) > 0) {
			r_supports[0] += p_cast;
		}
	} else {
		if (std::abs(dot(p_normal, normalized(p_cast))) < segment_is_valid_support_threshold_lower) {
			if (dot(r_supports[1] - r_supports[0], p_cast) > 0) r_supports[1] += p_cast;
			else r_supports[0] += p_cast;
		} else if (dot(p_cast, p_normal) > 0) {
			r_supports[0] += p_cast;
			r_supports[1] += p_cast;
		}
	}
}

bool contains_point(const Shape &s, const Vector2 &p_point) {
	if (s.type == Shape::RECTANGLE) {
		real_t x = p_point.x, y = p_point.y;
		real_t edge_x = s.half_extents.x, edge_y = s.half_extents.y;
		return (x >= -edge_x) && (x < edge_x) && (y >= -edge_y) && (y < edge_y);
	}
	bool out = false, in = false;
	for (size_t i = 0; i < s.points.size(); i++) {
		real_t d = dot(s.normals[i], p_point) - dot(s.normals[i], s.points[i]);
		if (d > 0) out = true;
		else in = true;
	}
	return in != out;
}

bool intersect_segment(const Shape &s, const Vector2 &p_begin, const Vector2 &p_end, Vector2 &r_point, Vector2 &r_normal) {
	if (s.type == Shape::RECTANGLE) return rect_intersects_segment(s.aabb, p_begin, p_end, &r_point, &r_normal);
	Vector2 n = normalized(p_end - p_begin);
	real_t d = 1e10;
	bool inters = false;
	const int count = (int)s.points.size();
	for (int i = 0; i < count; i++) {
		Vector2 res;
		if (!segment_intersects_segment(p_begin, p_end, s.points[i], s.points[(i + 1) % count], &res)) continue;
		real_t nd = dot(n, res);
		if (nd < d) {
			d = nd;
			r_point = res;
			r_normal = s.normals[i];
			inters = true;
		}
	}
	return inters;
}

// GodotRectangleShape2D::get_circle_axis / get_box_axis (translations)
Vector2 circle_axis(const Shape &rect, const Vector2 &origin, const Vector2 &inv, const Vector2 &p_circle) {
	Vector2 local_v = xf(p_circle, inv);
	Vector2 he((local_v.x < 0) ? -rect.half_extents.x : rect.half_extents.x, (local_v.y < 0) ? -rect.half_extents.y : rect.half_extents.y);
	return normalized(xf(he, origin) - p_circle);
}
Vector2 box_axis(const Shape &a, const Vector2 &a_origin, const Vector2 &a_inv, const Shape &b, const Vector2 &b_origin, const Vector2 &b_inv) {
	Vector2 pa, pb;
	{
		Vector2 local_v = xf(b_origin, a_inv);
		Vector2 he((local_v.x < 0) ? -a.half_extents.x : a.half_extents.x, (local_v.y < 0) ? -a.half_extents.y : a.half_extents.y);
		pa = xf(he, a_origin);
	}
	{
		Vector2 local_v = xf(a_origin, b_inv);
		Vector2 he((local_v.x < 0) ? -b.half_extents.x : b.half_extents.x, (local_v.y < 0) ? -b.half_extents.y : b.half_extents.y);
		pb = xf(he, b_origin);
	}
	return normalized(pa - pb);
}

// convex: get_xformed_segment_normal
Vector2 xformed_segment_normal(const Shape &s, const Vector2 &origin, int p_idx) {
	Vector2 a = s.points[p_idx];
	p_idx++;
	Vector2 b = s.points[p_idx == (int)s.points.size() ? 0 : p_idx];
	return orthogonal(normalized(xf(b, origin) - xf(a, origin)));
}

// ---- the solver (godot_collision_solver_2d_sat.cpp)

struct Callback {
	virtual ~Callback() = default;
	virtual void call(const Vector2 &a, const Vector2 &b) = 0;
};

struct Collector {
	Callback *callback = nullptr;
	bool swap = false;
	bool collided = false;
	Vector2 normal;
	Vector2 *sep_axis = nullptr;
	void call(const Vector2 &a, const Vector2 &b) {
		if (swap) callback->call(b, a);
		else callback->call(a, b);
	}
};

struct ContactPair {
	bool a = false;
	int idx = 0;
	real_t d = 0;
	bool operator<(const ContactPair &l) const { return d < l.d; }
};

void contacts_point_point(const Vector2 *A, int, const Vector2 *B, int, Collector *c) { c->call(*A, *B); }
void contacts_point_edge(const Vector2 *A, int, const Vector2 *B, int, Collector *c) {
	Vector2 closest_B = closest_point_to_segment_uncapped(*A, B[0], B[1]);
	c->call(*A, closest_B);
}
void contacts_edge_edge(const Vector2 *A, int, const Vector2 *B, int, Collector *c) {
	Vector2 n = c->normal;
	Vector2 t = orthogonal(n);
	real_t dA = dot(n, A[0]);
	real_t dB = dot(n, B[0]);
	ContactPair dvec[4];
	dvec[0].d = dot(t, A[0]);
	dvec[0].a = true;
	dvec[0].idx = 0;
	dvec[1].d = dot(t, A[1]);
	dvec[1].a = true;
	dvec[1].idx = 1;
	dvec[2].d = dot(t, B[0]);
	dvec[2].a = false;
	dvec[2].idx = 0;
	dvec[3].d = dot(t, B[1]);
	dvec[3].a = false;
	dvec[3].idx = 1;
	// SortArray on 4: its insertion sort (below its introsort threshold)
	for (int i = 1; i < 4; i++) {
		ContactPair v = dvec[i];
		int j = i;
		if (v < dvec[0]) {
			for (; j > 0; j--) dvec[j] = dvec[j - 1];
			dvec[0] = v;
		} else {
			while (v < dvec[j - 1]) {
				dvec[j] = dvec[j - 1];
				j--;
			}
			dvec[j] = v;
		}
	}
	for (int i = 1; i <= 2; i++) {
		if (dvec[i].a) {
			Vector2 a = A[dvec[i].idx];
			Vector2 b = plane_project(n, dB, a);
			if (dot(n, a) > dot(n, b) - CMP_EPSILON) continue;
			c->call(a, b);
		} else {
			Vector2 b = B[dvec[i].idx];
			Vector2 a = plane_project(n, dA, b);
			if (dot(n, a) > dot(n, b) - CMP_EPSILON) continue;
			c->call(a, b);
		}
	}
}
void contacts_from_supports(const Vector2 *pA, int cA, const Vector2 *pB, int cB, Collector *c) {
	int pointcount_B, pointcount_A;
	const Vector2 *points_A, *points_B;
	if (cA > cB) {
		c->swap = !c->swap;
		c->normal = -c->normal;
		pointcount_B = cA;
		pointcount_A = cB;
		points_A = pB;
		points_B = pA;
	} else {
		pointcount_B = cB;
		pointcount_A = cA;
		points_A = pA;
		points_B = pB;
	}
	int version_A = (pointcount_A > 2 ? 2 : pointcount_A) - 1;
	int version_B = (pointcount_B > 2 ? 2 : pointcount_B) - 1;
	if (version_A == 0 && version_B == 0) contacts_point_point(points_A, pointcount_A, points_B, pointcount_B, c);
	else if (version_A == 0 && version_B == 1) contacts_point_edge(points_A, pointcount_A, points_B, pointcount_B, c);
	else if (version_A == 1 && version_B == 1) contacts_edge_edge(points_A, pointcount_A, points_B, pointcount_B, c);
}

// SeparatorAxisTest2D<Rectangle, B, castA, false, withMargin> (B: never cast, no margin)
struct Separator {
	const Shape *A, *B;
	Vector2 oA, oB;
	bool castA, with_margin;
	real_t best_depth = 1e15;
	Vector2 best_axis;
	Vector2 motion_A;
	real_t margin_A = 0, margin_B = 0;
	Collector *callback;

	bool test_previous_axis() {
		if (callback && callback->sep_axis && *callback->sep_axis != Vector2()) return test_axis(*callback->sep_axis);
		return true;
	}
	bool test_cast() {
		if (castA) {
			Vector2 na = normalized(motion_A);
			if (!test_axis(na)) return false;
			if (!test_axis(orthogonal(na))) return false;
		}
		return true;
	}
	bool test_axis(const Vector2 &p_axis) {
		Vector2 axis = p_axis;
		if (is_zero_approx(axis.x) && is_zero_approx(axis.y)) axis = Vector2(0.0, 1.0); // "strange case, try an upwards separator"
		real_t min_A = 0.0, max_A = 0.0, min_B = 0.0, max_B = 0.0;
		if (castA) project_range_cast(*A, motion_A, axis, oA, min_A, max_A);
		else project_range(*A, axis, oA, min_A, max_A);
		project_range(*B, axis, oB, min_B, max_B);
		if (with_margin) {
			min_A -= margin_A;
			max_A += margin_A;
			min_B -= margin_B;
			max_B += margin_B;
		}
		min_B -= (max_A - min_A) * 0.5;
		max_B += (max_A - min_A) * 0.5;
		real_t dmin = min_B - (min_A + max_A) * 0.5;
		real_t dmax = max_B - (min_A + max_A) * 0.5;
		if (dmin > 0.0 || dmax < 0.0) {
			if (callback && callback->sep_axis) *callback->sep_axis = axis;
			return false; // "doesn't contain 0"
		}
		dmin = std::abs(dmin);
		if (dmax < dmin) {
			if (dmax < best_depth) {
				best_depth = dmax;
				best_axis = axis;
			}
		} else {
			if (dmin < best_depth) {
				best_depth = dmin;
				best_axis = -axis; // "keep it as A axis"
			}
		}
		return true;
	}
	void generate_contacts() {
		if (best_axis == Vector2(0.0, 0.0)) return;
		if (callback) {
			callback->collided = true;
			if (!callback->callback) return; // "only collide, no callback"
		}
		Vector2 supports_A[2];
		int support_count_A = 0;
		if (castA) {
			get_supports_transformed_cast(*A, motion_A, -best_axis, oA, supports_A, support_count_A);
		} else {
			get_supports(*A, normalized(-best_axis), supports_A, support_count_A);
			for (int i = 0; i < support_count_A; i++) supports_A[i] = xf(supports_A[i], oA);
		}
		if (with_margin)
			for (int i = 0; i < support_count_A; i++) supports_A[i] += mul(-best_axis, margin_A);
		Vector2 supports_B[2];
		int support_count_B = 0;
		get_supports(*B, normalized(best_axis), supports_B, support_count_B);
		for (int i = 0; i < support_count_B; i++) supports_B[i] = xf(supports_B[i], oB);
		if (with_margin)
			for (int i = 0; i < support_count_B; i++) supports_B[i] += mul(best_axis, margin_B);
		if (callback) {
			callback->normal = best_axis;
			contacts_from_supports(supports_A, support_count_A, supports_B, support_count_B, callback);
			if (callback->sep_axis && *callback->sep_axis != Vector2()) *callback->sep_axis = Vector2(); // "invalidate previous axis (no test)"
		}
	}
};

void collision_rectangle_rectangle(Separator &s) {
	if (!s.test_previous_axis()) return;
	if (!s.test_cast()) return;
	// "box faces A": columns[0].normalized() = (1, 0), columns[1] = (0, 1)
	if (!s.test_axis(normalized(Vector2(1, 0)))) return;
	if (!s.test_axis(normalized(Vector2(0, 1)))) return;
	if (!s.test_axis(normalized(Vector2(1, 0)))) return;
	if (!s.test_axis(normalized(Vector2(0, 1)))) return;
	if (s.with_margin) {
		const Vector2 invA = inv_origin(s.oA), invB = inv_origin(s.oB);
		if (!s.test_axis(box_axis(*s.A, s.oA, invA, *s.B, s.oB, invB))) return;
		if (s.castA) {
			const Vector2 aofs = s.oA + s.motion_A;
			const Vector2 aofsinv = inv_origin(aofs);
			if (!s.test_axis(box_axis(*s.A, aofs, aofsinv, *s.B, s.oB, invB))) return;
		}
	}
	s.generate_contacts();
}

void collision_rectangle_convex(Separator &s) {
	if (!s.test_previous_axis()) return;
	if (!s.test_cast()) return;
	if (!s.test_axis(normalized(Vector2(1, 0)))) return;
	if (!s.test_axis(normalized(Vector2(0, 1)))) return;
	Vector2 boxinv;
	if (s.with_margin) boxinv = inv_origin(s.oA);
	for (int i = 0; i < (int)s.B->points.size(); i++) {
		if (!s.test_axis(xformed_segment_normal(*s.B, s.oB, i))) return;
		if (s.with_margin) {
			if (!s.test_axis(circle_axis(*s.A, s.oA, boxinv, xf(s.B->points[i], s.oB)))) return;
			if (s.castA)
				if (!s.test_axis(circle_axis(*s.A, s.oA, boxinv, xf(s.B->points[i], s.oB) - s.motion_A))) return;
		}
	}
	s.generate_contacts();
}

// GodotCollisionSolver2D::solve for a rectangle A against B (A's motion only,
// A's margin only)
bool solve(const Shape &A, const Vector2 &oA, const Vector2 &motion_A, const Shape &B, const Vector2 &oB, Callback *cb, Vector2 *sep_axis, real_t margin_A) {
	Collector c;
	c.callback = cb;
	c.swap = false;
	c.sep_axis = sep_axis;
	Separator s;
	s.A = &A;
	s.B = &B;
	s.oA = oA;
	s.oB = oB;
	s.castA = motion_A != Vector2();
	s.with_margin = margin_A != 0;
	s.motion_A = motion_A;
	s.margin_A = margin_A;
	s.margin_B = 0;
	s.callback = &c;
	if (B.type == Shape::RECTANGLE) collision_rectangle_rectangle(s);
	else collision_rectangle_convex(s);
	return c.collided;
}

// GodotPhysicsServer2D::CollCbkData / _shape_col_cbk
struct CollCbk : Callback {
	Vector2 valid_dir;
	real_t valid_depth = 0;
	int max = 0, amount = 0, passed = 0, invalid_by_dir = 0;
	Vector2 *ptr = nullptr;
	void call(const Vector2 &p_point_A, const Vector2 &p_point_B) override {
		if (max == 0) return;
		Vector2 rel_dir = (p_point_A - p_point_B);
		real_t rel_length2 = length_squared(rel_dir);
		if (valid_dir != Vector2()) {
			if (valid_depth < 10e20) {
				if (rel_length2 > valid_depth * valid_depth || (rel_length2 > CMP_EPSILON && dot(valid_dir, normalized(rel_dir)) < CMP_EPSILON)) {
					invalid_by_dir++;
					return;
				}
			} else {
				if (rel_length2 > 0 && dot(valid_dir, normalized(rel_dir)) < CMP_EPSILON) return;
			}
		}
		if (amount == max) {
			// "find least deep"
			real_t min_depth = 1e20;
			int min_depth_idx = 0;
			for (int i = 0; i < amount; i++) {
				real_t d = distance_squared(ptr[i * 2 + 0], ptr[i * 2 + 1]);
				if (d < min_depth) {
					min_depth = d;
					min_depth_idx = i;
				}
			}
			if (rel_length2 < min_depth) return;
			ptr[min_depth_idx * 2 + 0] = p_point_A;
			ptr[min_depth_idx * 2 + 1] = p_point_B;
			passed++;
		} else {
			ptr[amount * 2 + 0] = p_point_A;
			ptr[amount * 2 + 1] = p_point_B;
			amount++;
			passed++;
		}
	}
};

// _RestCallbackData2D / _rest_cbk_result
struct RestCbk : Callback {
	int object = -1, best_object = -1;
	Vector2 best_contact, best_normal;
	real_t best_len = 0, min_allowed_depth = 0;
	Vector2 valid_dir;
	real_t valid_depth = 0;
	void call(const Vector2 &p_point_A, const Vector2 &p_point_B) override {
		Vector2 contact_rel = p_point_B - p_point_A;
		real_t len = length(contact_rel);
		if (len < min_allowed_depth) return;
		if (len <= best_len) return;
		Vector2 normal = Vector2(contact_rel.x / len, contact_rel.y / len);
		if (valid_dir != Vector2()) {
			if (len > valid_depth) return;
			if (dot(valid_dir, normal) > -CMP_EPSILON) return;
		}
		best_len = len;
		best_contact = p_point_B;
		best_normal = normal;
		best_object = object;
	}
};

} // namespace

// ---- shapes

Shape Shape::rectangle(const Vector2 &p_half_extents) {
	Shape s;
	s.type = RECTANGLE;
	s.half_extents = p_half_extents;
	s.aabb = Rect2(-p_half_extents, mul(p_half_extents, 2));
	return s;
}

Shape Shape::convex(const std::vector<Vector2> &p_points) {
	Shape s;
	s.type = CONVEX_POLYGON;
	s.points = p_points;
	const int count = (int)p_points.size();
	s.normals.resize(count);
	for (int i = 0; i < count; i++) {
		Vector2 p = s.points[i];
		Vector2 pn = s.points[(i + 1) % count];
		s.normals[i] = normalized(orthogonal(pn - p));
	}
	if (count > 0) {
		Rect2 aabb_new;
		aabb_new.position = s.points[0];
		for (int i = 1; i < count; i++) rect_expand_to(aabb_new, s.points[i]);
		s.aabb = aabb_new;
	}
	return s;
}

real_t MotionResult::get_angle(const Vector2 &p_up_direction) const {
	return acos_g(dot(collision_normal, p_up_direction));
}

// ---- the space

int Space::add(int64_t id, const Shape &shape, const Vector2 &body_origin, const Vector2 &shape_offset, uint32_t layer, bool one_way,
		real_t one_way_margin, bool kinematic) {
	Collider c;
	c.id = id;
	c.shape = shape;
	c.body_origin = body_origin;
	// body transform * shape transform: basis_xform(offset) + body origin
	c.origin = xf(shape_offset, body_origin);
	c.layer = layer;
	c.one_way = one_way;
	c.one_way_margin = one_way_margin;
	c.kinematic = kinematic;
	c.aabb_cache = rect_xform(shape.aabb, c.origin);
	colliders.push_back(c);
	return (int)colliders.size() - 1;
}

int Space::find(int64_t id) const {
	for (size_t i = 0; i < colliders.size(); ++i)
		if (colliders[i].id == id) return (int)i;
	return -1;
}

void Space::remove(int64_t id) {
	const int i = find(id);
	if (i >= 0) colliders.erase(colliders.begin() + i);
}

void Space::set_enabled(int64_t id, bool enabled) {
	const int i = find(id);
	if (i >= 0) colliders[i].enabled = enabled;
}

void Space::set_layer(int64_t id, uint32_t layer) {
	const int i = find(id);
	if (i >= 0) colliders[i].layer = layer;
}

void Space::set_kinematic(int64_t id, const Vector2 &body_origin) {
	const int i = find(id);
	if (i < 0) return;
	colliders[i].pending = true;
	colliders[i].pending_body_origin = body_origin;
}

void Space::step(real_t p_step) {
	last_step = p_step;
	for (Collider &c : colliders) {
		if (!c.kinematic) continue;
		if (!c.pending) {
			c.linear_velocity = Vector2();
			continue;
		}
		// GodotBody2D::integrate_forces (KINEMATIC): linear_velocity from the
		// new transform; integrate_velocities: the new transform taken
		const Vector2 shape_offset = c.origin - c.body_origin;
		c.linear_velocity = Vector2((c.pending_body_origin.x - c.body_origin.x) / p_step, (c.pending_body_origin.y - c.body_origin.y) / p_step);
		c.body_origin = c.pending_body_origin;
		c.origin = xf(shape_offset, c.body_origin);
		c.aabb_cache = rect_xform(c.shape.aabb, c.origin);
		c.pending = false;
	}
}

void Space::cull_aabb(const Rect2 &aabb, std::vector<int> &r_out) const {
	r_out.clear();
	if (!cull_order.empty()) {
		for (int64_t id : cull_order) {
			const int i = find(id);
			if (i < 0 || !colliders[i].enabled) continue;
			if (rect_intersects(colliders[i].aabb_cache, aabb)) r_out.push_back(i);
		}
		for (size_t i = 0; i < colliders.size(); ++i) {
			const Collider &c = colliders[i];
			if (!c.enabled || std::find(cull_order.begin(), cull_order.end(), c.id) != cull_order.end()) continue;
			if (rect_intersects(c.aabb_cache, aabb)) r_out.push_back((int)i);
		}
		return;
	}
	for (size_t i = 0; i < colliders.size(); ++i) {
		const Collider &c = colliders[i];
		if (!c.enabled) continue;
		if (rect_intersects(c.aabb_cache, aabb)) r_out.push_back((int)i);
	}
}

// GodotSpace2D::test_body_motion (one body shape)
bool Space::test_body_motion(const BodyShape &body, const Vector2 &server, const Vector2 &from, const Vector2 &motion, real_t margin_in,
		bool recovery_as_collision, MotionResult *r_result) const {
	if (r_result) {
		r_result->collider = -1;
		r_result->collider_id = 0;
	}
	// the body's shape AABB as the server keeps it (_update_shapes at its
	// server transform)
	Rect2 body_aabb = rect_xform(body.shape.aabb, xf(body.shape_offset, server));
	real_t margin = (real_t)std::max((double)margin_in, TEST_MOTION_MARGIN_MIN_VALUE);
	// "Undo the currently transform the physics server is aware of and apply the provided one"
	body_aabb = rect_xform(rect_xform(body_aabb, inv_origin(server)), from);
	body_aabb = rect_grow(body_aabb, margin);

	auto cull = [&](const Rect2 &aabb, std::vector<int> &out) {
		cull_aabb(aabb, out);
		// _cull_aabb_for_body: the body itself, layers it does not collide
		// with, exceptions; each removed one swapped with the last
		int amount = (int)out.size();
		for (int i = 0; i < amount; i++) {
			const Collider &c = colliders[out[i]];
			bool keep = true;
			if (c.id == body.self_id) keep = false;
			else if (!(c.layer & body.mask)) keep = false;
			else if (body.exceptions.count(c.id)) keep = false;
			if (!keep) {
				if (i < amount - 1) std::swap(out[i], out[amount - 1]);
				amount--;
				i--;
			}
		}
		out.resize(amount);
	};

	struct Excluded {
		int against = -1;
	};
	Excluded excluded_shape_pairs[32];
	int excluded_shape_pair_count = 0;

	real_t min_contact_depth = margin * TEST_MOTION_MIN_CONTACT_DEPTH_FACTOR;
	real_t motion_length = length(motion);
	Vector2 motion_normal = Vector2(motion.x / motion_length, motion.y / motion_length);

	Vector2 body_transform = from;
	bool recovered = false;
	std::vector<int> results;

	{
		// "STEP 1, FREE BODY IF STUCK"
		const int max_results = 32;
		int recover_attempts = 4;
		Vector2 sr[max_results * 2];
		real_t priorities[max_results];
		do {
			CollCbk cbk;
			cbk.max = max_results;
			cbk.amount = 0;
			cbk.passed = 0;
			cbk.ptr = sr;
			cbk.invalid_by_dir = 0;
			excluded_shape_pair_count = 0; // "last step is the one valid"
			int priority_amount = 0;
			bool collided = false;
			cull(body_aabb, results);
			const Vector2 body_shape_xform = xf(body.shape_offset, body_transform);
			for (int i : results) {
				const Collider &col = colliders[i];
				const Vector2 col_obj_shape_xform = col.origin;
				if (col.one_way) {
					cbk.valid_dir = normalized(Vector2(1.0f * col.one_way_direction.x + 0.0f * col.one_way_direction.y,
							0.0f * col.one_way_direction.x + 1.0f * col.one_way_direction.y));
					real_t owc_margin = col.one_way_margin;
					cbk.valid_depth = MAXr(owc_margin, margin); // "user specified, but never less than actual margin or it won't work"
					cbk.invalid_by_dir = 0;
					if (col.kinematic) {
						// "fix for moving platforms (kinematic and dynamic), margin is increased by how much it moved in the given direction"
						Vector2 lv = col.linear_velocity;
						Vector2 m = mul(lv, last_step);
						real_t motion_len = length(m);
						m = normalized(m);
						cbk.valid_depth += motion_len * (double)MAXr(dot(m, -cbk.valid_dir), 0.0);
					}
				} else {
					cbk.valid_dir = Vector2();
					cbk.valid_depth = 0;
					cbk.invalid_by_dir = 0;
				}
				int current_passed = cbk.passed;
				bool did_collide = false;
				if (solve(body.shape, body_shape_xform, Vector2(), col.shape, col_obj_shape_xform, &cbk, nullptr, margin))
					did_collide = cbk.passed > current_passed; // "more passed, so collision actually existed"
				while (cbk.amount > priority_amount) {
					priorities[priority_amount] = 1.0; // collision_priority (default 1)
					priority_amount++;
				}
				if (!did_collide && cbk.invalid_by_dir > 0) {
					if (excluded_shape_pair_count < 32) excluded_shape_pairs[excluded_shape_pair_count++].against = i;
				}
				if (did_collide) collided = true;
			}
			if (!collided) break;
			real_t inv_total_weight = 0.0;
			for (int i = 0; i < cbk.amount; i++) inv_total_weight += priorities[i];
			inv_total_weight = is_zero_approx(inv_total_weight) ? 1.0 : (real_t)cbk.amount / inv_total_weight;
			recovered = true;
			Vector2 recover_motion;
			if (trace) {
				char line[256];
				for (int i = 0; i < cbk.amount; i++) {
					snprintf(line, sizeof line, "contact %d a (%.9g, %.9g) b (%.9g, %.9g)\n", i, sr[i * 2].x, sr[i * 2].y, sr[i * 2 + 1].x, sr[i * 2 + 1].y);
					*trace += line;
				}
				for (int i : results) {
					snprintf(line, sizeof line, "  culled %lld\n", (long long)colliders[i].id);
					*trace += line;
				}
			}
			for (int i = 0; i < cbk.amount; i++) {
				Vector2 a = sr[i * 2 + 0];
				Vector2 b = sr[i * 2 + 1];
				// "Compute plane on b towards a."
				Vector2 n = normalized(a - b);
				real_t d = dot(n, b);
				// "Compute depth on recovered motion."
				real_t depth = dot(n, a + recover_motion) - d;
				if (depth > min_contact_depth + CMP_EPSILON) {
					// "Only recover if there is penetration."
					// Vector2 * real_t, one after the other, as the engine's expression
					recover_motion -= mul(mul(mul(mul(n, depth - min_contact_depth), (real_t)0.4), priorities[i]), inv_total_weight);
				}
			}
			if (recover_motion == Vector2()) {
				collided = false;
				break;
			}
			if (trace) {
				char line[160];
				snprintf(line, sizeof line, "recover (%.9g, %.9g) from (%.9g, %.9g)\n", recover_motion.x, recover_motion.y, body_transform.x, body_transform.y);
				*trace += line;
			}
			body_transform += recover_motion;
			body_aabb.position += recover_motion;
			recover_attempts--;
		} while (recover_attempts);
	}

	real_t safe = 1.0;
	real_t unsafe = 1.0;
	int best_shape = -1;
	auto is_excluded = [&](int i) {
		for (int k = 0; k < excluded_shape_pair_count; k++)
			if (excluded_shape_pairs[k].against == i) return true;
		return false;
	};

	{
		// "STEP 2 ATTEMPT MOTION"
		Rect2 motion_aabb = body_aabb;
		motion_aabb.position += motion;
		motion_aabb = rect_merge(motion_aabb, body_aabb);
		cull(motion_aabb, results);
		const Vector2 body_shape_xform = xf(body.shape_offset, body_transform);
		bool stuck = false;
		real_t best_safe = 1;
		real_t best_unsafe = 1;
		for (int i : results) {
			const Collider &col = colliders[i];
			if (is_excluded(i)) continue;
			const Vector2 col_obj_shape_xform = col.origin;
			// "test initial overlap, does it collide if going all the way?"
			if (!solve(body.shape, body_shape_xform, motion, col.shape, col_obj_shape_xform, nullptr, nullptr, 0)) continue;
			// "test initial overlap"
			if (solve(body.shape, body_shape_xform, Vector2(), col.shape, col_obj_shape_xform, nullptr, nullptr, 0)) {
				if (col.one_way) {
					Vector2 direction = normalized(Vector2(1.0f * col.one_way_direction.x + 0.0f * col.one_way_direction.y,
							0.0f * col.one_way_direction.x + 1.0f * col.one_way_direction.y));
					if (dot(motion_normal, direction) < 0) continue;
				}
				stuck = true;
				break;
			}
			// "just do kinematic solving"
			real_t low = 0.0;
			real_t hi = 1.0;
			real_t fraction_coeff = 0.5;
			for (int k = 0; k < 8; k++) {
				real_t fraction = low + (hi - low) * fraction_coeff;
				Vector2 sep = motion_normal; // "important optimization for this to work fast enough"
				bool collided = solve(body.shape, body_shape_xform, mul(motion, fraction), col.shape, col_obj_shape_xform, nullptr, &sep, 0);
				if (collided) {
					hi = fraction;
					if ((k == 0) || (low > 0.0)) fraction_coeff = 0.5;
					else fraction_coeff = 0.25;
				} else {
					low = fraction;
					if ((k == 0) || (hi < 1.0)) fraction_coeff = 0.5;
					else fraction_coeff = 0.75;
				}
			}
			if (col.one_way) {
				Vector2 cd[2];
				CollCbk cbk;
				cbk.max = 1;
				cbk.amount = 0;
				cbk.passed = 0;
				cbk.ptr = cd;
				cbk.valid_dir = normalized(Vector2(1.0f * col.one_way_direction.x + 0.0f * col.one_way_direction.y,
						0.0f * col.one_way_direction.x + 1.0f * col.one_way_direction.y));
				cbk.valid_depth = 10e20;
				Vector2 sep = motion_normal;
				bool collided = solve(body.shape, body_shape_xform, mul(motion, hi + contact_max_allowed_penetration), col.shape, col_obj_shape_xform, &cbk, &sep, 0);
				if (!collided || cbk.amount == 0) continue;
			}
			if (low < best_safe) {
				best_safe = low;
				best_unsafe = hi;
			}
		}
		if (stuck) {
			safe = 0;
			unsafe = 0;
			best_shape = 0; // "sadly it's the best"
		} else if (best_safe != 1.0) {
			if (best_safe < safe) {
				safe = best_safe;
				unsafe = best_unsafe;
				best_shape = 0;
			}
		}
	}

	bool collided = false;
	if ((recovery_as_collision && recovered) || (safe < 1)) {
		if (safe >= 1) best_shape = -1; // "no best shape with cast, reset to -1"
		// "it collided, let's get the rest info in unsafe advance"
		Vector2 ugt = body_transform + mul(motion, unsafe);
		RestCbk rcd;
		// "Allowed depth can't be lower than motion length, in order to handle contacts at low speed."
		rcd.min_allowed_depth = MINr(motion_length, min_contact_depth);
		body_aabb.position += mul(motion, unsafe);
		cull(body_aabb, results);
		const Vector2 body_shape_xform = xf(body.shape_offset, ugt);
		for (int i : results) {
			const Collider &col = colliders[i];
			if (is_excluded(i)) continue;
			const Vector2 col_obj_shape_xform = col.origin;
			if (col.one_way) {
				rcd.valid_dir = normalized(Vector2(1.0f * col.one_way_direction.x + 0.0f * col.one_way_direction.y,
						0.0f * col.one_way_direction.x + 1.0f * col.one_way_direction.y));
				real_t owc_margin = col.one_way_margin;
				rcd.valid_depth = MAXr(owc_margin, margin);
				if (col.kinematic) {
					Vector2 lv = col.linear_velocity;
					Vector2 m = mul(lv, last_step);
					real_t motion_len = length(m);
					m = normalized(m);
					rcd.valid_depth += motion_len * (double)MAXr(dot(m, -rcd.valid_dir), 0.0);
				}
			} else {
				rcd.valid_dir = Vector2();
				rcd.valid_depth = 0;
			}
			rcd.object = i;
			if (!solve(body.shape, body_shape_xform, Vector2(), col.shape, col_obj_shape_xform, &rcd, nullptr, margin)) continue;
		}
		if (rcd.best_len != 0) {
			if (r_result) {
				const Collider &best = colliders[rcd.best_object];
				r_result->collider = rcd.best_object;
				r_result->collider_id = best.id;
				r_result->collision_normal = rcd.best_normal;
				r_result->collision_point = rcd.best_contact;
				r_result->collision_depth = rcd.best_len;
				r_result->collision_safe_fraction = safe;
				r_result->collision_unsafe_fraction = unsafe;
				// angular velocity 0: the collider's linear velocity
				r_result->collider_velocity = Vector2(-0.0f * 0, 0.0f * 0) + best.linear_velocity;
				r_result->travel = mul(motion, safe);
				r_result->remainder = motion - mul(motion, safe);
				r_result->travel += (body_transform - from);
			}
			collided = true;
		}
	}
	if (!collided && r_result) {
		r_result->travel = motion;
		r_result->remainder = Vector2();
		r_result->travel += (body_transform - from);
	}
	(void)best_shape;
	return collided;
}

int Space::intersect_ray(const Vector2 &from, const Vector2 &to, uint32_t mask, const std::set<int64_t> &exclude, bool hit_from_inside,
		Vector2 *r_position, Vector2 *r_normal) const {
	Vector2 begin = from, end = to;
	Vector2 normal = normalized(end - begin);
	bool collided = false;
	Vector2 res_point, res_normal;
	int res_obj = -1;
	real_t min_d = 1e10;
	for (size_t i = 0; i < colliders.size(); ++i) {
		const Collider &col = colliders[i];
		if (!col.enabled) continue;
		// cull_segment: the AABB meets the segment
		if (!rect_intersects_segment(col.aabb_cache, begin, end, nullptr, nullptr)) continue;
		if (!(col.layer & mask)) continue;
		if (exclude.count(col.id)) continue;
		// inv_xform = shape inverse * body inverse
		const Vector2 shape_offset = col.origin - col.body_origin;
		const Vector2 inv = xf(inv_origin(col.body_origin), inv_origin(shape_offset));
		Vector2 local_from = xf(begin, inv);
		Vector2 local_to = xf(end, inv);
		Vector2 shape_point, shape_normal;
		if (contains_point(col.shape, local_from)) {
			if (hit_from_inside) {
				min_d = 0;
				res_point = begin;
				res_normal = Vector2();
				res_obj = (int)i;
				collided = true;
				break;
			}
			continue;
		}
		if (intersect_segment(col.shape, local_from, local_to, shape_point, shape_normal)) {
			shape_point = xf(shape_point, col.origin);
			real_t ld = dot(normal, shape_point);
			if (ld < min_d) {
				min_d = ld;
				res_point = shape_point;
				res_normal = normalized(shape_normal);
				res_obj = (int)i;
				collided = true;
			}
		}
	}
	if (!collided) return -1;
	if (r_position) *r_position = res_point;
	if (r_normal) *r_normal = res_normal;
	return res_obj;
}

int Space::intersect_shape(const Shape &shape, const Vector2 &origin, const Vector2 &motion, real_t margin, uint32_t mask, const std::set<int64_t> &exclude,
		int max_results) const {
	if (max_results <= 0) return 0;
	Rect2 aabb = rect_xform(shape.aabb, origin);
	aabb = rect_merge(aabb, Rect2(aabb.position + motion, aabb.size)); // "motion"
	aabb = rect_grow(aabb, margin);
	std::vector<int> results;
	cull_aabb(aabb, results);
	int cc = 0;
	for (int i : results) {
		if (cc >= max_results) break;
		const Collider &col = colliders[i];
		if (!(col.layer & mask)) continue;
		if (exclude.count(col.id)) continue;
		if (!solve(shape, origin, motion, col.shape, col.origin, nullptr, nullptr, margin)) continue;
		cc++;
	}
	return cc;
}

// GodotPhysicsDirectSpaceState2D::cast_motion
void Space::cast_motion(const Shape &shape, const Vector2 &origin, const Vector2 &motion, real_t margin, uint32_t mask,
		const std::set<int64_t> &exclude, real_t *r_safe, real_t *r_unsafe) const {
	Rect2 aabb = rect_xform(shape.aabb, origin);
	aabb = rect_merge(aabb, Rect2(aabb.position + motion, aabb.size)); // "motion"
	aabb = rect_grow(aabb, margin);
	std::vector<int> results;
	cull_aabb(aabb, results);
	real_t best_safe = 1;
	real_t best_unsafe = 1;
	for (int i : results) {
		const Collider &col = colliders[i];
		if (!(col.layer & mask)) continue;
		if (exclude.count(col.id)) continue; // "ignore excluded"
		// "test initial overlap, does it collide if going all the way?"
		if (!solve(shape, origin, motion, col.shape, col.origin, nullptr, nullptr, margin)) continue;
		// "test initial overlap, ignore objects it's inside of."
		if (solve(shape, origin, Vector2(), col.shape, col.origin, nullptr, nullptr, margin)) continue;
		Vector2 mnormal = normalized(motion);
		// "just do kinematic solving"
		real_t low = 0.0;
		real_t hi = 1.0;
		real_t fraction_coeff = 0.5;
		for (int j = 0; j < 8; j++) {
			real_t fraction = low + (hi - low) * fraction_coeff;
			Vector2 sep = mnormal; // "important optimization for this to work fast enough"
			bool collided = solve(shape, origin, mul(motion, fraction), col.shape, col.origin, nullptr, &sep, margin);
			if (collided) {
				hi = fraction;
				if ((j == 0) || (low > 0.0)) fraction_coeff = 0.5;
				else fraction_coeff = 0.25;
			} else {
				low = fraction;
				if ((j == 0) || (hi < 1.0)) fraction_coeff = 0.5;
				else fraction_coeff = 0.75;
			}
		}
		if (low < best_safe) {
			best_safe = low;
			best_unsafe = hi;
		}
	}
	*r_safe = best_safe;
	*r_unsafe = best_unsafe;
}

// GodotPhysicsDirectSpaceState2D::rest_info
bool Space::rest_info(const Shape &shape, const Vector2 &origin, const Vector2 &motion, real_t margin_in, uint32_t mask,
		const std::set<int64_t> &exclude, Vector2 *r_point, Vector2 *r_normal, int *r_collider) const {
	real_t margin = (real_t)std::max((double)margin_in, TEST_MOTION_MARGIN_MIN_VALUE);
	Rect2 aabb = rect_xform(shape.aabb, origin);
	aabb = rect_merge(aabb, Rect2(aabb.position + motion, aabb.size)); // "motion"
	aabb = rect_grow(aabb, margin);
	std::vector<int> results;
	cull_aabb(aabb, results);
	RestCbk rcd;
	// "Allowed depth can't be lower than motion length, in order to handle contacts at low speed."
	real_t motion_length = length(motion);
	real_t min_contact_depth = margin * TEST_MOTION_MIN_CONTACT_DEPTH_FACTOR;
	rcd.min_allowed_depth = MINr(motion_length, min_contact_depth);
	for (int i : results) {
		const Collider &col = colliders[i];
		if (!(col.layer & mask)) continue;
		if (exclude.count(col.id)) continue;
		rcd.valid_dir = Vector2();
		rcd.object = i;
		solve(shape, origin, motion, col.shape, col.origin, &rcd, nullptr, margin);
	}
	if (rcd.best_len == 0 || rcd.best_object < 0) return false;
	*r_point = rcd.best_contact;
	*r_normal = rcd.best_normal;
	*r_collider = rcd.best_object;
	return true;
}

// ---- CharacterBody2D

void Body::place(const Vector2 &p_position) {
	position = p_position;
	if (!server_set) synced();
}

Body::Body() {
	// Math::deg_to_rad(float): p_y * (float)(PI / 180.0)
	floor_max_angle = (real_t)45.0 * (float)(PI_D / 180.0);
	wall_min_slide_angle = (real_t)15.0 * (float)(PI_D / 180.0);
}

// PhysicsBody2D::move_and_collide
bool Body::move_and_collide(const Space &space, const Vector2 &motion, MotionResult &r_result, bool test_only, bool cancel_sliding,
		bool recovery_as_collision, const std::set<int> *exclude_colliders) {
	BodyShape query = shape;
	if (exclude_colliders)
		for (int c : *exclude_colliders) query.exceptions.insert(space.colliders[c].id);
	bool colliding = space.test_body_motion(query, server_set ? server_position : position, position, motion, margin, recovery_as_collision, &r_result);
	// "Restore direction of motion to be along original motion, in order to
	// avoid sliding due to recovery, but only if collision depth is low enough
	// to avoid tunneling."
	if (cancel_sliding) {
		real_t motion_length = length(motion);
		real_t precision = 0.001;
		if (colliding) {
			precision += motion_length * (r_result.collision_unsafe_fraction - r_result.collision_safe_fraction);
			if (r_result.collision_depth > margin + precision) cancel_sliding = false;
		}
		if (cancel_sliding) {
			Vector2 motion_normal;
			if (motion_length > CMP_EPSILON) motion_normal = Vector2(motion.x / motion_length, motion.y / motion_length);
			real_t projected_length = dot(r_result.travel, motion_normal);
			Vector2 recovery = r_result.travel - mul(motion_normal, projected_length);
			real_t recovery_length = length(recovery);
			if (recovery_length < margin + precision) {
				r_result.travel = mul(motion_normal, projected_length);
				r_result.remainder = motion - r_result.travel;
			}
		}
	}
	if (!test_only) position = position + r_result.travel;
	return colliding;
}

bool Body::move_and_slide(const Space &space, double delta) {
	Vector2 current_platform_velocity = platform_velocity;
	previous_position = position;
	if ((on_floor || on_wall) && platform >= 0) {
		bool excluded = false;
		if (on_floor) excluded = (platform_floor_layers & platform_layer) == 0;
		else if (on_wall) excluded = (platform_wall_layers & platform_layer) == 0;
		if (!excluded) {
			if (platform < (int)space.colliders.size() && space.colliders[platform].id == platform_id) {
				// get_velocity_at_local_position: the linear velocity (no spin)
				current_platform_velocity = space.colliders[platform].linear_velocity;
			} else {
				current_platform_velocity = Vector2();
				platform = -1;
			}
		} else {
			current_platform_velocity = Vector2();
		}
	}
	motion_results.clear();
	last_motion = Vector2();
	bool was_on_floor = on_floor;
	on_floor = false;
	on_ceiling = false;
	on_wall = false;
	if (!is_zero_approx(current_platform_velocity)) {
		std::set<int> excluded;
		if (platform >= 0) excluded.insert(platform);
		MotionResult floor_result;
		if (move_and_collide(space, mul(current_platform_velocity, (real_t)delta), floor_result, false, false, true, &excluded)) {
			motion_results.push_back(floor_result);
			set_collision_direction(space, floor_result);
		}
	}
	move_and_slide_grounded(space, delta, was_on_floor);
	// "Compute real velocity."
	{
		// get_position_delta() / delta: a Vector2 over a real_t
		const Vector2 pd = position - previous_position;
		real_velocity = Vector2(pd.x / (real_t)delta, pd.y / (real_t)delta);
	}
	if (platform_on_leave != DO_NOTHING) {
		if (!on_floor && !on_wall) {
			if (platform_on_leave == ADD_UPWARD_VELOCITY && dot(current_platform_velocity, up_direction) < 0)
				current_platform_velocity = slide(current_platform_velocity, up_direction);
			velocity += current_platform_velocity;
		}
	}
	return motion_results.size() > 0;
}

void Body::move_and_slide_grounded(const Space &space, double p_delta, bool p_was_on_floor) {
	Vector2 motion = mul(velocity, (real_t)p_delta);
	Vector2 motion_slide_up = slide(motion, up_direction);
	Vector2 prev_floor_normal = floor_normal;
	platform = -1;
	platform_id = 0;
	floor_normal = Vector2();
	platform_velocity = Vector2();
	bool sliding_enabled = !floor_stop_on_slope;
	bool can_apply_constant_speed = sliding_enabled;
	bool apply_ceiling_velocity = false;
	bool first_slide = true;
	bool vel_dir_facing_up = dot(velocity, up_direction) > 0;
	Vector2 last_travel;
	for (int iteration = 0; iteration < max_slides; ++iteration) {
		Vector2 prev_position = position;
		MotionResult result;
		bool collided = move_and_collide(space, motion, result, false, !sliding_enabled, true, nullptr);
		last_motion = result.travel;
		if (collided) {
			motion_results.push_back(result);
			set_collision_direction(space, result);
			if (on_ceiling && result.collider_velocity != Vector2() && dot(result.collider_velocity, up_direction) < 0) {
				if (!slide_on_ceiling || dot(motion, up_direction) < 0 || length(result.collision_normal + up_direction) < 0.01) {
					apply_ceiling_velocity = true;
					Vector2 ceiling_vertical_velocity = mul(up_direction, dot(up_direction, result.collider_velocity));
					Vector2 motion_vertical_velocity = mul(up_direction, dot(up_direction, velocity));
					if (dot(motion_vertical_velocity, up_direction) > 0 || length_squared(ceiling_vertical_velocity) > length_squared(motion_vertical_velocity))
						velocity = ceiling_vertical_velocity + slide(velocity, up_direction);
				}
			}
			if (on_floor && floor_stop_on_slope && length(normalized(velocity) + up_direction) < 0.01) {
				if (length(result.travel) <= margin + CMP_EPSILON) position = position - result.travel;
				velocity = Vector2();
				last_motion = Vector2();
				motion = Vector2();
				break;
			}
			if (is_zero_approx(result.remainder)) {
				motion = Vector2();
				break;
			}
			// "Move on floor only checks."
			if (floor_block_on_wall && on_wall && dot(motion_slide_up, result.collision_normal) <= 0) {
				// "Avoid to move forward on a wall if floor_block_on_wall is true."
				if (p_was_on_floor && !on_floor && !vel_dir_facing_up) {
					if (length(result.travel) <= margin + CMP_EPSILON) position = position - result.travel;
					snap_on_floor(space, true, false, true);
					velocity = Vector2();
					last_motion = Vector2();
					motion = Vector2();
					break;
				} else if (!on_floor) {
					motion = mul(up_direction, dot(up_direction, result.remainder));
					motion = slide(motion, result.collision_normal);
				} else {
					motion = result.remainder;
				}
			} else if (floor_constant_speed && is_on_floor_only() && can_apply_constant_speed && p_was_on_floor && dot(motion, result.collision_normal) < 0) {
				can_apply_constant_speed = false;
				Vector2 motion_slide_norm = normalized(slide(result.remainder, result.collision_normal));
				motion = mul(motion_slide_norm, (length(motion_slide_up) - length(slide(result.travel, up_direction)) - length(slide(last_travel, up_direction))));
			} else if ((sliding_enabled || !on_floor) && (!on_ceiling || slide_on_ceiling || !vel_dir_facing_up) && !apply_ceiling_velocity) {
				Vector2 slide_motion = slide(result.remainder, result.collision_normal);
				if (dot(slide_motion, velocity) > 0.0) motion = slide_motion;
				else motion = Vector2();
				if (slide_on_ceiling && on_ceiling) {
					if (vel_dir_facing_up) velocity = slide(velocity, result.collision_normal);
					else velocity = mul(up_direction, dot(up_direction, velocity)); // "Avoid acceleration in slope when falling."
				}
			} else {
				// "No sliding on first attempt to keep floor motion stable when possible."
				motion = result.remainder;
				if (on_ceiling && !slide_on_ceiling && vel_dir_facing_up) {
					velocity = slide(velocity, up_direction);
					motion = slide(motion, up_direction);
				}
			}
			last_travel = result.travel;
		} else if (floor_constant_speed && first_slide && on_floor_if_snapped(space, p_was_on_floor, vel_dir_facing_up)) {
			can_apply_constant_speed = false;
			sliding_enabled = true;
			position = prev_position;
			Vector2 motion_slide_norm = normalized(slide(motion, prev_floor_normal));
			motion = mul(motion_slide_norm, length(motion_slide_up));
			collided = true;
		}
		can_apply_constant_speed = !can_apply_constant_speed && !sliding_enabled;
		sliding_enabled = true;
		first_slide = false;
		if (!collided || is_zero_approx(motion)) break;
	}
	snap_on_floor(space, p_was_on_floor, vel_dir_facing_up);
	// "Scales the horizontal velocity according to the wall slope."
	if (is_on_wall_only() && dot(motion_slide_up, motion_results[0].collision_normal) < 0) {
		Vector2 slide_motion = slide(velocity, motion_results[0].collision_normal);
		if (dot(motion_slide_up, slide_motion) < 0) velocity = mul(up_direction, dot(up_direction, velocity));
		else velocity = mul(up_direction, dot(up_direction, velocity)) + slide(slide_motion, up_direction);
	}
	// "Reset the gravity accumulation when touching the ground."
	if (on_floor && !vel_dir_facing_up) velocity = slide(velocity, up_direction);
}

void Body::apply_floor_snap(const Space &space, bool p_wall_as_floor) {
	if (on_floor) return;
	// "Snap by at least collision margin to keep floor state consistent."
	real_t length_snap = MAXr(floor_snap_length, margin);
	MotionResult result;
	// (collide_separation_ray: no separation ray shapes here)
	if (move_and_collide(space, mul(-up_direction, length_snap), result, true, false, true, nullptr)) {
		if ((result.get_angle(up_direction) <= floor_max_angle + FLOOR_ANGLE_THRESHOLD) ||
				(p_wall_as_floor && result.get_angle(-up_direction) > floor_max_angle + FLOOR_ANGLE_THRESHOLD)) {
			on_floor = true;
			floor_normal = result.collision_normal;
			set_platform_data(space, result);
			if (length(result.travel) > margin) result.travel = mul(up_direction, dot(up_direction, result.travel));
			else result.travel = Vector2();
			position = position + result.travel;
		}
	}
}

void Body::snap_on_floor(const Space &space, bool p_was_on_floor, bool p_vel_dir_facing_up, bool p_wall_as_floor) {
	if (on_floor || !p_was_on_floor || p_vel_dir_facing_up) return;
	apply_floor_snap(space, p_wall_as_floor);
}

bool Body::on_floor_if_snapped(const Space &space, bool p_was_on_floor, bool p_vel_dir_facing_up) {
	if (up_direction == Vector2() || on_floor || !p_was_on_floor || p_vel_dir_facing_up) return false;
	real_t length_snap = MAXr(floor_snap_length, margin);
	MotionResult result;
	if (move_and_collide(space, mul(-up_direction, length_snap), result, true, false, true, nullptr))
		if (result.get_angle(up_direction) <= floor_max_angle + FLOOR_ANGLE_THRESHOLD) return true;
	return false;
}

void Body::set_collision_direction(const Space &space, const MotionResult &p_result) {
	if (p_result.get_angle(up_direction) <= floor_max_angle + FLOOR_ANGLE_THRESHOLD) { // "floor"
		on_floor = true;
		floor_normal = p_result.collision_normal;
		set_platform_data(space, p_result);
	} else if (p_result.get_angle(-up_direction) <= floor_max_angle + FLOOR_ANGLE_THRESHOLD) { // "ceiling"
		on_ceiling = true;
	} else {
		on_wall = true;
		wall_normal = p_result.collision_normal;
		// (the colliders here are bodies, never a CharacterBody2D)
		set_platform_data(space, p_result);
	}
}

void Body::set_platform_data(const Space &space, const MotionResult &p_result) {
	if (p_result.collider < 0) return;
	platform = p_result.collider;
	platform_id = p_result.collider_id;
	platform_velocity = p_result.collider_velocity;
	platform_layer = space.colliders[p_result.collider].layer;
}

} // namespace egyphys
