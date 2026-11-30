#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/rect2.hpp>

// Shared map-pack normalization and room geometry. The caller supplies the
// BPB lookup and owns the scene nodes. A null answer defers to GDScript when
// a map value cannot be evaluated by the same typed conversions.
class WorldRoomData : public godot::RefCounted {
	GDCLASS(WorldRoomData, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant ints(const godot::Variant &value);
	static godot::Dictionary with_defaults(godot::Dictionary props);
	static godot::Variant object_rows(const godot::Variant &objects);
	static godot::Variant template_rows(const godot::Dictionary &templates);
	static godot::Variant partition(const godot::Array &objects, const godot::Variant &spawn_id,
			const godot::Dictionary &spawn, const godot::Dictionary &dynamic_ids,
			const godot::Array &extra_dynamic, const godot::Callable &is_tiles);
	static godot::Variant player_bounds(const godot::Array &objects, const godot::Rect2 &fallback);
	static godot::PackedVector2Array shape_polygon(const godot::Rect2 &rect, int64_t shape);
};
