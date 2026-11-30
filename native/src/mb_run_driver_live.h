#pragma once

// RunDriver::event_ops over a room's live objects (mb_run_driver.cpp): the
// same ops as event_ops(events, local_ids, existing) given `existing` = a
// top-level copy of every object in `objects`, without making those copies.
// `objects` is never changed: an entry an event changes is copied first.
// For the standalone run room's poll (perf-20-clients session, 2026-11-29).

#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace run_driver {
godot::Variant event_ops_live(const godot::Variant &events, const godot::Dictionary &local_ids, const godot::Dictionary &objects);
} // namespace run_driver
