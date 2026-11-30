#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include <cstdint>

// The recorded secret rooms' run rules (research/docs/SECRETS_2026-11-21.md).
// USER-REQUESTED 2026-11-21 (via the coordinating session): "Did the data
// record any secrets for maps? Try to implement them if there is data."
//
// The Elite Fungus Cave builds its floors from recorded parts, and no part
// carries the secret door. MEASURED (the user's 22 distinct EFC floor-6 rooms):
// one, 20261024-164227, had the `cave.sd` door to the secret room. A run whose
// seed draws it plays that recorded floor 6 whole, door included, with the
// recorded secret room behind it. INFERRED: the live chance per run is that
// share, 1 in 22 (n = 1). (fc_run draws its floor 6 from its two recorded
// ones, one with the door: its own rule. eub_run's door is a recorded chamber:
// fullrun_eub_gen.cpp.)
class SecretRooms : public godot::RefCounted {
	GDCLASS(SecretRooms, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static constexpr int64_t EFC_DOOR_IN = 22;
	// Whether the efc_run of `run_seed` plays the recorded floor 6 with the
	// secret door (a pure function of the seed: every machine of the run
	// agrees).
	static bool efc_door(int64_t run_seed);
	// {floor6, secret}: the recorded recipes' WorldData paths under efc_run.
	static godot::Dictionary efc_rooms();
};
