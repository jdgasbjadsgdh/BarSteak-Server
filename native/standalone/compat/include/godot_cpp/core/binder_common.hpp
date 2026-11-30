#pragma once
// Standalone (no-Godot) build: see native/standalone/README.md
// godot-cpp's binder_common.hpp is engine-bound (method binds). Ported code
// uses VARIANT_ENUM_CAST only to let ClassDB bind an enum argument; the
// standalone binds nothing, and an enum converts to and from Variant as its
// integer already. (Reported missing by lane MA, 2026-11-22.)
#include <bs_compat/engine.hpp>
#ifndef VARIANT_ENUM_CAST
#define VARIANT_ENUM_CAST(m_enum)
#endif
#ifndef VARIANT_BITFIELD_CAST
#define VARIANT_BITFIELD_CAST(m_enum)
#endif
