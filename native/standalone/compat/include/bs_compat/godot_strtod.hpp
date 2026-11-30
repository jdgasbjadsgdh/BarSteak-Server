#pragma once

// Godot's own strtod lives with the module sources (native/src/godot_strtod.h)
// so the Godot build's WorldJson and the standalone compat layer share it.
#include <godot_strtod.h>

namespace bs::compat {
using barsteak::godot_strtod;
} // namespace bs::compat
