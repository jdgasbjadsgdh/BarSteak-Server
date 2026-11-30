#pragma once

// The reference's Delta builder (localserver/live/wire.py DeltaBatch) and the
// worker's reading of a sent Delta into reply events
// (game/runtime/full_map_worker.py Transport._send_raw), for the full-run
// port. Messages are Python-shaped values (fullrun_pb.h).

#include "fullrun_pb.h"
#include "fullrun_py.h"

namespace fullrun {

// wire.PROPERTY / DESTROY_REASON
int64_t wire_property(const Variant &name);
int64_t wire_reason(const Variant &reason);
// Whether the original client can clear `property` (a ModifyProps with no
// value). DISASSEMBLED (Windows 1.14.6, WorldObject::clearProperty 0x450100,
// the same source as Mac's WorldObject.cc:313): when the object has the
// property (WorldObject::hasProperty, vtable +0x34) a switch on property - 11
// (jump table 0x652ad8) clears only these 15; every other property it holds
// is a fatal "Can not clear property N" and the client aborts.
bool client_can_clear(int64_t property);

class DeltaBatch {
public:
	explicit DeltaBatch(std::shared_ptr<Layouts> layouts, int64_t worldid = 1, int64_t dt = 0) :
			layouts(std::move(layouts)), worldid(worldid), dt(dt) {}

	struct Vec2i {
		int64_t x, y;
	};

	std::shared_ptr<Layouts> layouts;
	int64_t worldid;
	int64_t dt;
	Array general;
	Array objects;
	Dictionary extra;

	Dictionary create(int64_t objid, const Dictionary &props, int64_t creatorid = 0, int64_t offset = 0,
			const Variant &t = Variant());
	void destroy(int64_t objid, int64_t ownerid = 0, const Variant &reason = "LIFETIME", int64_t offset = 0);
	void damage(int64_t ownerid, int64_t objid, int64_t value, bool iscrit = false, bool mitigated = false,
			int64_t x = 0, int64_t y = 0, const Variant &fx = Variant(), int64_t offset = 0);
	void shake(int64_t magnitude, const Variant &duration = Variant(), int64_t offset = 0);
	void sound(int64_t objid, const String &name, int64_t offset = 0);
	void world_sound(const String &name, int64_t offset = 0);
	// modify(objid, prop, intval=, boolval=, stringval=, message=(type, values))
	Dictionary modify(int64_t objid, const Variant &prop, const Variant &intval = Variant(), const Variant &boolval = Variant(),
			const Variant &stringval = Variant(), const String &message_type = String(), const Variant &message = Variant(),
			int64_t offset = 0);
	Dictionary animprops(int64_t objid, int64_t animid, int64_t time_ms, bool loop = false, int64_t offset = 0);
	void move_to(int64_t objid, const Variant &xmp = Variant(), const Variant &ymp = Variant(), const Variant &dt = Variant(),
			int64_t offset = 0);
	Dictionary linear_motion(int64_t objid, Vec2i start, Vec2i end, double duration_ms, int64_t offset = 0);
	// props(objid, values): each by its Python type
	void props(int64_t objid, const Dictionary &values, int64_t offset = 0);
	int64_t size() const { return general.size() + objects.size(); }
	bool empty() const { return general.is_empty() && objects.is_empty() && extra.is_empty(); }
	Dictionary message() const;
	godot::PackedByteArray encode(std::string *error) const;
	void clear();
};

// Transport._send_raw for kind 12: the events a decoded Delta gives the
// reply, in offset order. `message` is the decode_delta result; it is
// changed as Transport changes it (a cleared message property gets an empty
// messageval) so the snapshot then applies what Python's does.
Array delta_events(const Layouts &layouts, Dictionary &message, std::string *error);

// world_snapshot.plain / run_generation.strip: dict keys without trailing '_'
Variant strip(const Variant &value);

} // namespace fullrun
