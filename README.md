# BarSteak

BarSteak is a fan-made StarBreak server, rewritten from scratch in C++ with no
Godot and no GDScript. Players connect with the original StarBreak clients.

- `native/standalone/`: the server (`barsteak_server`) and the web client bridge
  (`barsteak_web_bridge`). Build:
  ```
  cd native/standalone && scons -Q -j4
  ```
  It needs a C++17 compiler, SCons and zlib headers (on Ubuntu:
  `sudo apt-get install g++ scons zlib1g-dev`). The binaries end up in
  `native/standalone/build/linux-release/`.
- `native/src/`: the game rules, rooms, missions and enemies the server
  compiles in.
- `game/`: the data the server reads at run time (maps, rooms, tables).
- `StarBreak-Research/`: what was learned while rebuilding StarBreak, sorted
  by topic. Start with `StarBreak-Research/INDEX.md`.

## Game files are not included

StarBreak's own art, sound and animation files (`.png`, `.ogg`, `.bpb` and
similar) are left out of this repository; they belong to the game's owners. To
run the server, copy the `game/assets` folder from an existing BarSteak or
StarBreak installation into `game/assets`.

## Running

```
native/standalone/build/linux-release/barsteak_server --path=game --port=2048 --profiles=./profiles --map=eschaton
```

StarBreak is a trademark of its owners. This project is not affiliated with or
endorsed by them.
