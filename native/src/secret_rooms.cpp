#include "secret_rooms.h"

#include <godot_cpp/core/class_db.hpp>

using namespace godot;

namespace {

// splitmix64: a well-mixed draw from the seed alone
uint64_t mix(uint64_t x) {
	x += 0x9e3779b97f4a7c15ULL;
	x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
	x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
	return x ^ (x >> 31);
}

} // namespace

void SecretRooms::_bind_methods() {
	ClassDB::bind_static_method("SecretRooms", D_METHOD("efc_door", "run_seed"), &SecretRooms::efc_door);
	ClassDB::bind_static_method("SecretRooms", D_METHOD("efc_rooms"), &SecretRooms::efc_rooms);
}

bool SecretRooms::efc_door(int64_t run_seed) {
	return mix((uint64_t)run_seed ^ 0x5ec7e7efc0000000ULL) % (uint64_t)EFC_DOOR_IN == 0;
}

Dictionary SecretRooms::efc_rooms() {
	Dictionary out;
	// research/tools/secrets/export_efc_secret.py
	out["floor6"] = "fullrun/20261024-164227-55059000-76998/floor6";
	out["secret"] = "fullrun/20261024-164322-772810000-76998/secret";
	return out;
}
