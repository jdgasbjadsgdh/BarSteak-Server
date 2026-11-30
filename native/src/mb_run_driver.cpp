// FullRun's kernel driver with plain inputs and outputs: lane MB module MB12.
// See mb_run_driver.h. Each function follows the script's of the same name
// (or the inline code it names), statement for statement.

#include "mb_run_driver.h"
#include "mb_run_driver_live.h"

#include "gds_rules.h"

#include <godot_cpp/core/class_db.hpp>

using namespace godot;

namespace {

inline bool is_null(const Variant &v) { return v.get_type() == Variant::NIL; }

Array op(std::initializer_list<Variant> items) {
	Array out;
	for (const Variant &v : items) {
		out.push_back(v);
	}
	return out;
}

// WorldData.with_defaults (CLIENT_DEFAULTS, in their order)
void with_defaults(Dictionary props) {
	static const char *const KEYS[] = { "draw", "decorate", "boundsworld", "knockback", "removetype", "pose", "isinternal" };
	const Variant VALUES[] = { true, true, true, true, (int64_t)1, (int64_t)1, false };
	for (int n = 0; n < 7; n++) {
		if (!props.has(KEYS[n])) {
			props[KEYS[n]] = VALUES[n];
		}
	}
}

// WorldHost._without_prompt_script
Dictionary without_prompt(Dictionary values) {
	for (const char *key : { "INTERACT", "interact" }) {
		if (int64_t(values.get(key, (int64_t)0)) != 0) {
			values = values.duplicate();
			values[key] = (int64_t)0;
		}
	}
	return values;
}

} // namespace

Variant RunDriver::run_props(const Variant &raw) {
	const Variant v = mb::ints(raw);
	if (!gds::is_dict(v)) {
		return Variant(); // with_defaults(props: Dictionary) stops on it
	}
	Dictionary props = v;
	with_defaults(props);
	// FullRun._hurting_volume
	if (!props.has("ownertype") && String(props.get("vid", "")) == "" && !bool(props.get("draw", true)) &&
			int64_t(props.get("damage", (int64_t)0)) > 0) {
		props["ownertype"] = (int64_t)2;
	}
	return props;
}

Dictionary RunDriver::step_command(const String &role, double waiting, const Array &rows, const Array &feedback, const Array &interact,
		const Variant &progress) {
	Dictionary command;
	command["op"] = "step";
	command["role"] = role;
	command["dt"] = mb::minf(waiting, 0.25);
	command["players"] = rows;
	command["feedback"] = feedback.duplicate();
	command["interact"] = interact.duplicate();
	if (!is_null(progress)) {
		command["progress"] = progress;
	}
	return command;
}

Array RunDriver::step_send(double waiting, double interval, int64_t in_flight) {
	const bool send = in_flight < 2 && waiting >= interval - 0.0001;
	return op({ send, send ? mb::maxf(0.0, waiting - 0.25) : waiting });
}

Variant RunDriver::snapshot_ops(const Array &rows, const Dictionary &existing, const Dictionary &local_ids, const Dictionary &replaced,
		const Dictionary &walk_in, const Dictionary &static_ids, bool sc) {
	// every row read first: one the script would stop on leaves it to the
	// script
	for (int64_t n = 0; n < rows.size(); n++) {
		if (!gds::is_array(rows[n]) || Array(rows[n]).size() < 2 || !gds::num_ok(Array(rows[n])[0]) || !gds::is_dict(Array(rows[n])[1])) {
			return Variant();
		}
	}
	Array ops;
	Dictionary present;
	Array order = existing.keys();
	Dictionary held = existing.duplicate();
	for (int64_t n = 0; n < rows.size(); n++) {
		const Array row = rows[n];
		const int64_t oid = gds::as_int(row[0]);
		present[oid] = true;
		if (local_ids.has(oid)) {
			continue;
		}
		const bool exists = held.has(oid);
		if (exists && replaced.has(oid)) {
			continue;
		}
		if (exists) {
			Dictionary values = sc ? Dictionary(run_props(row[1])) : Dictionary(mb::ints(row[1]));
			if (sc) {
				Array missing;
				const Array keys = Dictionary(held[oid]).keys();
				for (int64_t k = 0; k < keys.size(); k++) {
					if (!values.has(keys[k])) {
						missing.push_back(keys[k]);
					}
				}
				ops.push_back(op({ "clear", oid, missing }));
			}
			if (walk_in.has(oid)) {
				values = without_prompt(values);
			}
			ops.push_back(op({ "set", oid, values }));
		} else if (!static_ids.has(oid)) {
			ops.push_back(op({ "create", oid, run_props(row[1]) }));
			held[oid] = Dictionary();
			order.push_back(oid);
		}
	}
	for (int64_t n = 0; n < order.size(); n++) {
		const Variant oid = order[n];
		ops.push_back(present.has(oid) ? op({ "friendly", oid }) : op({ "destroy", oid }));
	}
	return ops;
}

namespace {

// event_ops' `existing` as the script keeps it: a shallow copy of the map,
// whose entries (the caller's own copies) are changed in place
struct HeldInPlace {
	Dictionary existing;
	bool has(int64_t id) const { return existing.has(id); }
	Dictionary props(int64_t id) { return existing[id]; }
	void create(int64_t id, const Variant &props) { existing[id] = Dictionary(props).duplicate(); }
	void erase(int64_t id) { existing.erase(id); }
	Dictionary own(int64_t id) { return existing[id]; }
};

// event_ops_live's: the caller's live objects, never changed; an entry is
// copied the first time an event changes it (then that copy is read), and a
// create or destroy is kept beside them. What it reads is what HeldInPlace
// reads given a copy of every object taken at the call.
struct HeldOverLive {
	Dictionary base, over; // over: id -> its own copy, or null once destroyed
	bool has(int64_t id) const { return over.has(id) ? over[id].get_type() == Variant::DICTIONARY : base.has(id); }
	Dictionary props(int64_t id) const { return over.has(id) ? Dictionary(over[id]) : Dictionary(base.get(id, Variant())); }
	void create(int64_t id, const Variant &props) { over[id] = Dictionary(props).duplicate(); }
	void erase(int64_t id) { over[id] = Variant(); }
	Dictionary own(int64_t id) {
		if (!over.has(id)) over[id] = Dictionary(base.get(id, Variant())).duplicate();
		return over[id];
	}
};

template <typename Held>
Variant event_ops_with(const Array &list, const Dictionary &local_ids, Held &existing);

} // namespace

Variant RunDriver::event_ops(const Variant &events, const Dictionary &local_ids, Dictionary existing) {
	if (!gds::is_array(events)) {
		return Variant();
	}
	const Array list = events;
	for (int64_t n = 0; n < list.size(); n++) {
		if (!gds::is_dict(list[n])) {
			return Variant();
		}
	}
	HeldInPlace held{ existing.duplicate() };
	return event_ops_with(list, local_ids, held);
}

// The standalone run room's event_ops over its store's objects as they are
// (mb_run_driver_live.h): the same ops, without a copy of every object for
// every kernel reply (RetailRunRoom::existing, MEASURED 2026-11-29: 8% of
// the main thread with one player in etl_run@mid, ~1,700 objects).
Variant run_driver::event_ops_live(const Variant &events, const Dictionary &local_ids, const Dictionary &objects) {
	if (!gds::is_array(events)) {
		return Variant();
	}
	const Array list = events;
	for (int64_t n = 0; n < list.size(); n++) {
		if (!gds::is_dict(list[n])) {
			return Variant();
		}
	}
	HeldOverLive held{ objects, Dictionary() };
	return event_ops_with(list, local_ids, held);
}

namespace {

template <typename Held>
Variant event_ops_with(const Array &list, const Dictionary &local_ids, Held &existing) {
	Array ops;
	for (int64_t n = 0; n < list.size(); n++) {
		const Dictionary e = list[n];
		const Variant idv = e.get("id", e.get("objid", (int64_t)0));
		if (!gds::num_ok(idv)) {
			return Variant();
		}
		const int64_t id = gds::as_int(idv);
		if (local_ids.has(id)) {
			continue;
		}
		const Variant kv = e.get("kind", "");
		if (!gds::str_ok(kv)) {
			return Variant();
		}
		const String kind = kv;
		if (kind == "create") {
			const Variant props = RunDriver::run_props(e.get("props", Variant()));
			if (is_null(props)) {
				return Variant();
			}
			ops.push_back(op({ "create", id, props }));
			ops.push_back(op({ "friendly", id }));
			existing.create(id, props);
		} else if (kind == "destroy") {
			ops.push_back(op({ "boss_fall", id }));
			ops.push_back(op({ "destroy", id, gds::as_int(e.get("reason", (int64_t)1)) }));
			existing.erase(id);
		} else if (kind == "clear_props") {
			if (existing.has(id)) {
				const Array fields = e.get("fields", Array());
				ops.push_back(op({ "clear", id, fields }));
				Dictionary held = existing.own(id);
				for (int64_t k = 0; k < fields.size(); k++) {
					held.erase(String(fields[k]));
				}
			}
		} else if (kind == "props") {
			const Variant values = mb::ints(e.get("values", Variant()));
			if (!gds::is_dict(values)) {
				return Variant();
			}
			ops.push_back(op({ "set", id, values }));
			ops.push_back(op({ "friendly", id }));
			if (existing.has(id)) {
				existing.own(id).merge(values, true);
			}
		} else if (kind == "move") {
			if (existing.has(id)) {
				const Dictionary props = existing.props(id);
				const double x = !is_null(e.get("x", Variant())) ? gds::as_float(e["x"]) : gds::as_float(props.get("xmp", (int64_t)0));
				const double y = !is_null(e.get("y", Variant())) ? gds::as_float(e["y"]) : gds::as_float(props.get("ymp", (int64_t)0));
				ops.push_back(op({ "move", id, x, y, gds::as_int(e.get("dt", (int64_t)50)) }));
			}
		} else if (kind == "playsound") {
			ops.push_back(op({ "sound", id, String(e.get("soundname", "")) }));
		} else if (kind == "screenshake") {
			ops.push_back(op({ "shake", gds::as_int(e.get("magnitude", (int64_t)0)), gds::as_int(e.get("duration", (int64_t)0)) }));
		} else if (kind == "screenflash") {
			ops.push_back(op({ "flash", gds::as_int(e.get("start", (int64_t)0)), gds::as_int(e.get("hold", (int64_t)0)),
					gds::as_int(e.get("end", (int64_t)0)), gds::as_int(e.get("color", (int64_t)0xffffffff)) }));
		} else if (kind == "worldtitle") {
			ops.push_back(op({ "title", String(e.get("text", e.get("title", ""))), gds::as_float(e.get("x", 50.0)), gds::as_float(e.get("y", 20.0)) }));
		} else if (kind == "announcement") {
			ops.push_back(op({ "announce", String(e.get("text", "")) }));
		} else if (kind == "npc_say") {
			ops.push_back(op({ "say", String(e.get("speaker", "")), String(e.get("text", "")) }));
		} else if (kind == "damage") {
			ops.push_back(op({ "damage", id, gds::as_int(e.get("val", (int64_t)0)) }));
		}
	}
	return ops;
}

} // namespace

void RunDriver::_bind_methods() {
	ClassDB::bind_static_method("RunDriver", D_METHOD("run_props", "raw"), &RunDriver::run_props);
	ClassDB::bind_static_method("RunDriver", D_METHOD("step_command", "role", "waiting", "rows", "feedback", "interact", "progress"),
			&RunDriver::step_command);
	ClassDB::bind_static_method("RunDriver", D_METHOD("step_send", "waiting", "interval", "in_flight"), &RunDriver::step_send);
	ClassDB::bind_static_method("RunDriver", D_METHOD("snapshot_ops", "rows", "existing", "local_ids", "replaced", "walk_in", "static_ids", "sc"),
			&RunDriver::snapshot_ops);
	ClassDB::bind_static_method("RunDriver", D_METHOD("event_ops", "events", "local_ids", "existing"), &RunDriver::event_ops);
}
