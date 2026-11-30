#pragma once

// The Star Cathedral's encounters bound to the run's rooms
// (localserver/maps/sc_run/encounters.py), for the full-run port
// (research/docs/FULL_RUN_NATIVE_PORT.md).

#include "fullrun_actors.h"

namespace fullrun {
namespace sc {

// an SC encounter session: encounters.finished asks it
class Encounter : public Runtime {
public:
	// runtime.phase == 'done' and runtime.controller.state == 'done'
	virtual bool done() const = 0;
	// full_map_worker.reply's extra commands (the Patriarch's platform)
	virtual void commands(Array &out) {}
};

// encounters.bound_pack's dynamic templates: the run's catalogue under the
// encounter pack's own
Dictionary merged_templates(const Dictionary &level, const Dictionary &own);

std::unique_ptr<Runtime> patriarch_session(Transport *server, Bridge *bridge, Archive &archive, const Dictionary &level_templates,
		RoomInstance *instance, std::string *error);

std::unique_ptr<Runtime> hive_session(Transport *server, Bridge *bridge, Archive &archive, const Dictionary &level_templates,
		RoomInstance *instance, std::string *error);

std::unique_ptr<Runtime> bonesaw_session(Transport *server, Bridge *bridge, Archive &archive, const Dictionary &level_templates,
		RoomInstance *instance, std::string *error);
// live_hp: the game's own run (Pack::game) -- each platform publishes its
// damage still required instead of the template's 1
std::unique_ptr<Runtime> bonesaw_session(Transport *server, Bridge *bridge, Archive &archive, const Dictionary &level_templates,
		RoomInstance *instance, bool live_hp, std::string *error);

namespace boss {
class SharedPrograms;
}
// The boss's programs.json and its precomputation for this archive, made once
// and shared by the process's boss sessions while one holds it
// (fullrun_sc_boss_course.h SharedPrograms).
std::shared_ptr<boss::SharedPrograms> boss_programs(const std::shared_ptr<Archive> &archive);
// about budget_usec more of that work; true once it is done
bool advance_boss_programs(boss::SharedPrograms &programs, int64_t budget_usec);

// live_hp: the game's own run (Pack::game) -- the head publishes its stage's
// remaining HP instead of the source's `1 - damage`; programs: boss_programs()
// elite: esc_run's boss room (Pack::elite), r4's sc_boss_elite rules
std::unique_ptr<Runtime> boss_session(Transport *server, Bridge *bridge, Archive &archive, const Dictionary &level_templates,
		RoomInstance *instance, bool live_hp, std::shared_ptr<boss::SharedPrograms> programs, std::string *error, bool elite = false);

} // namespace sc
} // namespace fullrun
