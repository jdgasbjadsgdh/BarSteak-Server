#pragma once

#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/variant.hpp>

// Dictionary keys and member names, made once the library initializes (a
// static String built before that, or freed after Godot shuts down, crashes).
struct Names {
	// props keys
	godot::Variant xmp, ymp, wmp, hmp, move, lifetime, animprops, animid, time, loop, pos;
	godot::Variant relativeto, objid, to, dt, start, vel, waypoint, points, elliptical, follow, lerp, sin;
	godot::Variant xvel, yvel, xaccel, yaccel, minxvel, maxxvel, minyvel, maxyvel;
	godot::Variant period, ravel, rbvel, radiusamp, radiusbmp, angle, maxdist, target, percentage, center;
	godot::Variant amp, offset;
	// WorldObject members and methods
	godot::StringName id, props, _tick_enemy, _tick_block, _tick_trigger, _tick_box_damage, _tick_contact,
			_tick_lifetime, _tick_blinks, _portal, _art_shown, _pose_single, _pose_transition,
			_pose_transition_ms, _pose_state, _pose_extra_ms, _sprite, _visual, _body, clip, states,
			duration_ms, frames, time_ms, boxes, _time_ms, _frame_index, _finished_emitted,
			remove, _check_blocked, _hurt_players, _check_trigger, _place_art_props, _flash_tick,
			_reach_radius, _tick_players, current_state_index, play_state_index, seek_time_ms, loop_name;
	// SCShot's surface keys (ScShotKernel)
	godot::Variant box, old, one_way, id_key;
	// EgyProjectile members and methods (EgyShotStepper)
	godot::StringName _spent, attached_to, charge_left, _age, velocity, _damage, player_owned, step, _finish,
			_touch, _native_hit, _native_info, touch_reaches;
	// intersect_ray's keys
	godot::Variant position, normal, collider;
	// WorldHost / WorldRoom members and props keys (WorldStepper's terrain)
	godot::StringName world_room, solid_rects, ledge_rects, solid_polygons, ledge_polygons, _terrain_dirty,
			objects, alive;
	godot::Variant terraintype, shapetype, blocktype;
	godot::StringName _hit_reach, _hurtbox, hurt_reach, hurt_rects, current_size, standing_size, take_damage,
			is_enemy_targetable, _hurt_key, start_ms, left, top, width, height, _tick_solid_hazard;
	godot::Variant removetype, armorpierce;
	// EgyProjectile members and methods, EgyFight's (EgyShotStepper, all kinds)
	godot::StringName attach_offset, _landed, _rest_on, _rest_offset, _speed, _boosting, _next_pulse, _mean_vy, _mean_v,
			missile_target, _on_launch, _spawn_child, remotes, fight_normal, facing, _hurt_serial;
	// BpbSprite members, methods and signals; BpbState's (BpbSpriteClock)
	godot::StringName _dirty, _resolve, _state, playing, speed_scale, sprite_loop, animation_finished, frame_changed,
			state_name, state_index, _state_key, _animation, flags;

	static Names *singleton;
	static void create() { singleton = new Names(); }
	static void destroy() {
		delete singleton;
		singleton = nullptr;
	}

private:
	Names();
};

inline const Names &N() {
	return *Names::singleton;
}
