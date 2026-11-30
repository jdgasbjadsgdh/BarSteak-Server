# godot-cpp files the standalone server compiles (vendored 2026-11-29)

The standalone server (`native/standalone`) keeps godot-cpp's pure math types and
a few constants, so the ported `native/src` modules compile unchanged in the
`godot::` namespace. Godot itself and the rest of godot-cpp were removed from the
source on 2026-11-29 (USER-REQUESTED: "for barsteak source remove all the godot
shit plz"); the full tree is in the git history (`native/godot-cpp/` before that
date).

These are exactly the files the build includes, found with `g++ -M` over every
source SConstruct and the `tools/*_build.sh` scripts compile. They are unmodified
copies of godot-cpp (targeting Godot 4.7.0), under its MIT licence (`LICENSE.md`).

- `include/`: godot-cpp's headers: `core/` (defs, error macros, math), `templates/sort_array.hpp`
  and the `variant/` math types (Vector2/2i/3/3i/4i, Rect2/2i, Basis, Quaternion, Color).
  `compat/include` comes first on the include path and shadows every engine-bound
  header (Variant, String, containers, Object, FileAccess, ...).
- `gen/include/`: three files godot-cpp's binding generator wrote from Godot's API
  JSON: `gdextension_interface.h` (typedefs), `godot_cpp/classes/global_constants.hpp`
  (the `Error` constants) and `godot_cpp/core/version.hpp`. MEASURED 2026-11-29:
  byte-identical when generated for `platform=linux arch=arm64` (the A1) and
  `arch=x86_64`, so no header generation step is needed on any platform.
- `src/variant/`: the math types' sources (`vector2.cpp`, `vector2i.cpp`,
  `rect2i.cpp`, `vector3.cpp`, `vector3i.cpp`, `basis.cpp`, `quaternion.cpp`).
  `rect2.cpp` and `color.cpp` need godot-cpp's allocator; the few methods the
  compat layer uses are in `compat/src/math_extra.cpp`.

If a module starts including another godot-cpp header, copy that file here from
godot-cpp (same version) under the same relative path.
