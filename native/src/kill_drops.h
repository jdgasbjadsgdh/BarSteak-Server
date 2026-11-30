#pragma once

#include <functional>

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

namespace godot {
class RandomNumberGenerator;
}

// Which kills may leave a supply drop (health, ammo, EC, stat boosts, the
// Cathedral's UC: MissionDrops' roll). research/docs/KILL_DROPS_2026-11-21.md.
// USER-REPORTED 2026-11-21: "sometimes things that aren't supposed to drop
// items can drop items. For example, spikes in etl cant drop items like hps
// nad stuff. The enemies in the mazes in sc cannot drop items. The ghosts
// that block the way in sc and spawn forever cannot drop stuff, and they also
// cannot be leeched."
//
// The rule reads the object's own wire properties, as the retail server sent
// them (the runs' templates are the recorded ones), so it covers every run:
// - MEASURED: an object the server marks NOLEECH never drops (Lab brambles,
//   the "spikes"; Lab risers; the Graveyard's force-field generators; the
//   Fire Forest's bomb-crawler bombs and yellow-jumper balls; the Cathedral's
//   wraiths and drop walls).
// - MEASURED: a shot never drops: a shield can destroy it (REMOVETYPE bit 2;
//   the Frozen Blight's thrown axes and snowballs, the Fungus Cave's energy
//   globes, the Lab's falling leaves).
// - MEASURED: the Vanquished's barricades never drop.
// - USER-STATED: the Cathedral maze's sentries (sc.tshot) never drop.
// - MEASURED species rates in every run: the Goblin Mother's goblings 0.16 a
//   kill, health/ammo/EC only; slime splits 0.0065.
class KillDrops : public godot::RefCounted {
	GDCLASS(KillDrops, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// "" when a kill of an object with these properties may roll a drop; else
	// why not: "noleech", "shot", "species" (measured never) or "user"
	// (user-stated never).
	static godot::String no_drop_reason(const godot::Dictionary &props);
	static bool can_drop(const godot::Dictionary &props);
	// A species' own measured chance a kill drops, in every run it is in
	// (`fallback`, the run's chance, for the rest): the Fire Forest's goblings,
	// the Fungus Cave's slime splits.
	static double species_chance(const godot::String &vid, double fallback);
	// What a kill of `vid` may drop, from the run's `mix` ({key: weight}):
	// only health, ammo and EC for a species that drops no stat boosts (the
	// goblings), else `mix` itself.
	static godot::Dictionary species_mix(const godot::String &vid, const godot::Dictionary &mix);
	// The most modifiers a dropped item may carry (its rank: 0 stock,
	// 1 Modified, 2 Custom, 3 Experimental, 4 Prototype) in an Elite mission
	// or a normal one: a normal mission's chests and bosses never drop a
	// Prototype (USER-STATED 2026-11-21, relayed: "regular missions can only
	// drop experimental items, not prototypes").
	static int64_t max_modifiers(bool elite_mission);

	static godot::String mission_family(const godot::String &map_id, const godot::Dictionary &tables);
	static double mission_chance(const godot::String &family, const godot::String &vid, const godot::Dictionary &tables);
	static godot::Dictionary pickup_spec(const godot::String &what, int64_t tier, const godot::Dictionary &tables);
	// roll_mission on any generator: `draw` answers each randf (a full run's
	// kill rolls on Godot's global randf, which is not a
	// RandomNumberGenerator's: MEASURED 4.7.1, one rand() as a float over
	// UINT32_MAX as a float)
	static godot::Array roll_mission_with(const godot::String &map_id, const std::function<double()> &draw, const godot::String &vid,
			const godot::Dictionary &tables);
	static godot::Array roll_mission(const godot::String &map_id, const godot::Ref<godot::RandomNumberGenerator> &rng,
			const godot::String &vid, const godot::Dictionary &tables);
	static godot::Dictionary roll_gear_modifiers(const godot::Dictionary &specs, const godot::Array &count_properties,
			const godot::Ref<godot::RandomNumberGenerator> &rng, int64_t count, bool prototype, double upper_roll);
	static void shuffle_specs(godot::Array specs, const godot::Ref<godot::RandomNumberGenerator> &rng);
	static godot::Array roll_chest_keys(const godot::Dictionary &weights, const godot::Array &count,
			const godot::Ref<godot::RandomNumberGenerator> &rng, int64_t kind);
	static godot::Array roll_chest_contents(const godot::Ref<godot::RandomNumberGenerator> &rng,
			const godot::Dictionary &rules, const godot::Dictionary &drop_tables, const godot::Dictionary &gear);
	// roll_chest_contents with the gear made in C++ (items/player lane IP17:
	// ChestRolls' plain items); `gear` above is these three as Callables
	struct ChestFactory {
		std::function<godot::Variant(const godot::String &, const godot::Ref<godot::RandomNumberGenerator> &)> roll_prototype;
		std::function<godot::Variant(const godot::String &, const godot::Ref<godot::RandomNumberGenerator> &, int64_t)> roll_gear;
		std::function<void(godot::Array, const godot::Ref<godot::RandomNumberGenerator> &)> inferior_only;
	};
	// mission_chests.gd _add_standard (one standard piece of the rules'
	// pool, with its gear tier's Toaster lines) on `factory`'s items: the
	// normal Fungus Cave's King Native bundle (full_run_efc.gd
	// _normal_king_chest) rolls these outside a chest's own contents
	static void add_standard_with(godot::Array out, const godot::Ref<godot::RandomNumberGenerator> &rng, const godot::Dictionary &rules,
			const ChestFactory &factory);
	static godot::Array roll_chest_contents_with(const godot::Ref<godot::RandomNumberGenerator> &rng,
			const godot::Dictionary &rules, const godot::Dictionary &drop_tables, const ChestFactory &gear);
};
