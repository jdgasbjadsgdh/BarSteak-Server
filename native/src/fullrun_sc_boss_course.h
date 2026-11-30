#pragma once

// The Star Cathedral's boss, its course compiler (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/sc_boss (sc_reference.zip) motion.py translate/
// profile_position, collision.py, plinko.py, kinematics.py, choreography.py
// and scene.py ScBossPack's caches. Shared by fullrun_sc_boss.cpp.

#include "fullrun_actors.h"
#include "fullrun_gen.h"
#include "fullrun_py_random.h"
#include "fullrun_snapshot.h"

#include <array>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace fullrun {
namespace sc {
namespace boss {

using namespace godot;
using gen::num;
using Pt = std::array<double, 2>;
using Box = std::array<double, 4>;

constexpr double MAX_PLATFORM_SPEED_PX_S = 350.;

// motion.translate / profile_position
Variant translate(const Variant &value, double dx, double dy);
Pt profile_position(const Dictionary &profile, double at);

// collision.py
bool overlaps(const Box &rect, const Box &box);
std::optional<std::pair<double, std::array<int, 2>>> sweep(Pt start, Pt end, std::array<double, 2> size, const Box &box);
Pt stop_at_face(Pt point, std::array<double, 2> size, const Box &box, std::array<int, 2> normal);

// plinko.py
struct Surface {
	Variant ident;
	Box box, old;
	int64_t terrain;
};
std::vector<std::array<int64_t, 2>> balanced_targets(const Array &pieces, std::vector<Pt> targets, const Box &head, const Dictionary &bounds);
double roll_velocity(double x, double width, double vx, const std::vector<Surface> &surfaces, double top, double speed);

// choreography.mode_timing
struct Timing {
	double first, last, finish, outgoing, assembled, lead_s, lead_s_measured, attack_s;
	Array attacks;
};
// kinematics._raw's row
struct Kin {
	Pt entry;
	std::vector<std::pair<double, double>> shape, transfer;
	double shape_t;
};
using KinMap = std::vector<std::pair<Variant, Kin>>; // source_id -> row, in platform order

// kinematics.lanes / points / curve
struct Lane {
	double t;
	NativeMotion motion{ 0, 0 };
	Dictionary command;
};
std::vector<Lane> lanes(const Dictionary &profile, const Dictionary &course);

// What the course compiler reads of one programs course, read once. Every
// slot window of a course (6 of them, plus the synthesized courses' bases and
// donors) replays the same kinematics.lanes and scans the same commands and
// attacks; ScBossPack.__init__ did that per window, which made the boss's
// activation take seconds on the server's main thread
// (research/docs/NET_SMOOTHNESS.md). The programs are read-only, so a value
// read here is the value each window read.
struct CourseIndex {
	struct Platform {
		Variant source_id;
		std::vector<Lane> lanes; // lanes(platform, course)
		std::vector<int64_t> points; // lane_points(lane).size()
		std::vector<char> elliptical; // the lane's move is elliptical
		// mode_timing: the platform's property-41 commands
		struct Waypoint {
			double t, dt_sum; // command t; its points' dt summed in order
			int64_t points;
		};
		std::vector<Waypoint> waypoints;
	};
	struct Attack {
		double t;
		bool scream; // vid == scboss.scream
		int primary; // index in kinematics' primary attack vids, -1 when none
		Dictionary attack;
	};
	std::vector<Platform> platforms;
	std::vector<Attack> attacks;
};
CourseIndex index_course(const Dictionary &course);

// maps/sc_boss/programs.json and what ScBossPack.__init__ derives from it alone
// (Pack::prepare's timings and kinematics, and the course indices).
struct Programs {
	Dictionary programs;
	std::map<int64_t, CourseIndex> indices;
	std::map<std::string, Timing> timing;
	std::map<std::string, KinMap> kinematics;
	std::string error;
};

// Programs, made once per archive and shared, read-only, by every boss
// session of the process (the run's AI kernel, room generation, other runs)
// while one of them holds it. It used to be made by each session when the
// boss room was activated, on the server's main thread: ~1.3 s at load 3
// (1.5-2.2 s at load 8). A run's AI kernel now makes it a few milliseconds at
// a time during its steps before the boss (advance()); entering the boss room
// first finishes whatever is left (get()). No threads: kernels are not used
// from more than one (research/docs/NET_SMOOTHNESS.md).
class SharedPrograms {
public:
	explicit SharedPrograms(std::shared_ptr<Archive> archive);
	~SharedPrograms();
	SharedPrograms(const SharedPrograms &) = delete;
	SharedPrograms &operator=(const SharedPrograms &) = delete;
	// about budget_usec more of the work (at least one piece); true once done
	bool advance(int64_t budget_usec);
	// the result, finishing the work first
	const Programs &get();

private:
	struct Build;
	void unit();
	std::shared_ptr<Archive> archive;
	std::unique_ptr<Build> build;
	Programs result;
	bool done = false;
	std::mutex lock;
};
// the archive's SharedPrograms: the one alive, or a new one
std::shared_ptr<SharedPrograms> shared_programs(const std::shared_ptr<Archive> &archive);

// scene.ScBossPack with sc_run/encounters.bound_pack's templates
struct Pack {
	Dictionary scene, entities, templates, dynamic_templates, programs, squid_calibration, fine_directions, spawn_patterns, final_portals;
	std::map<std::string, Timing> timing_cache;
	std::map<std::string, KinMap> kinematics_cache;
	std::map<std::string, std::pair<Array, double>> layout_cache;
	std::map<int64_t, CourseIndex> course_indices; // programs course -> its index, made on first use
	// the process's Programs this pack was made from: its course indices
	std::shared_ptr<SharedPrograms> shared;
	const std::map<int64_t, CourseIndex> *shared_indices = nullptr;
	// programs, timings, kinematics and course indices from `programs` (SharedPrograms)
	std::string adopt(std::shared_ptr<SharedPrograms> programs);
	Dictionary courses_at(int64_t i) const { return ((Array)programs["courses"])[i]; }
	Array courses() const { return programs["courses"]; }
	const CourseIndex &course_index(int64_t i);
	// the unsynthesized course with this pattern_id, -1 when none
	int64_t pattern_course(const Variant &pattern) const;
	// ScBossPack.__init__'s precomputation (SharedPrograms does it): every
	// slot window of programs.slot_payloads, in order; each one's timing,
	// then each one's kinematics
	struct Window {
		Variant slot;
		String mode;
		Array win; // [course, start, end]
	};
	std::vector<Window> windows();
	void prepare_timing(const Window &window);
	void prepare_kinematics(const Window &window);
	Dictionary wire_props(const Variant &identity, std::string *error, const Layouts &layouts) const;
};

std::string slot_key(int64_t course, double lo, double hi, const String &mode);
// choreography.mode_timing of programs course `course`; `synthesized` = the
// caller passed `courses` (a synthesized course's slot is its donor's timing)
Timing mode_timing(Pack &pack, int64_t course, double lo, double hi, const String &mode, bool synthesized);
std::pair<Array, double> snapshot_geometry(const Dictionary &course, double lo, double hi, const String &mode);
const KinMap &slot_kinematics(Pack &pack, const Dictionary &slot);
Array lane_points(const Lane &lane);
std::vector<std::pair<double, double>> curve(const Lane &lane, double until = 1e300);
std::pair<Array, double> paced_points(Pt start, const std::vector<Pt> &path, std::vector<std::pair<double, double>> envelope, double minimum_s = 0.);
struct Terminal {
	std::vector<std::pair<Variant, std::pair<Lane, Lane>>> lanes; // source_id -> (departure, split)
	double departure, split;
};
Terminal terminal_lanes(Pack &pack, int64_t course, bool synthesized, std::string *error);

// choreography.route / clockwise_route / side_entry
std::vector<Pt> route(Pt start, Pt end, std::array<double, 2> size, const Box &head);
std::vector<Pt> clockwise_route(Pt start, Pt end, std::array<double, 2> size, const Box &head, const String &previous, const String &following);
Pt side_entry(Pt point, std::array<double, 2> size, const Box &head, const String &side);

double median(std::vector<double> v);
double round_to(double x, int digits);

// What compile_course asks of the live session (choreography's `session`)
class CourseHost {
public:
	virtual ~CourseHost() = default;
	Pack *pack = nullptr;
	String flow_side = "D";
	// session._match_slot_pieces: (ours index, theirs) pairs
	virtual std::vector<std::pair<Dictionary, Dictionary>> match_slot_pieces(const Array &ours, const Array &theirs, bool repeat) = 0;
	virtual void assign_nova_rings(Dictionary slot) = 0;
	static Pt ellipse_entry_point(const Dictionary &e);
};

// choreography.compile_course
Dictionary compile_course(CourseHost *session, const Array &plan, const Variant &live_pieces, bool initial, bool exits, std::string *error);

} // namespace boss
} // namespace sc
} // namespace fullrun
