# Windows export key assembly

The Windows release template is built from the user's Godot 4.7.1 source tree
at `~/godot-4.7.1-secure-source`. The source change is saved as
`../tools/godot_4_7_1_key_assembly.patch` so it can be applied to a fresh
4.7.1 source checkout. It changes Godot's generated key definition: two
randomized, shuffled byte tables reconstruct the existing 32-byte PCK key
before the engine loads a pack. The tables are cleared after initialization.
The PCK format and the project's encryption key do not change.

For a fresh source checkout, apply the patch from the source root:

```sh
git apply /absolute/path/to/research/tools/godot_4_7_1_key_assembly.patch
```

Then rebuild from this project:

```sh
python3 research/tools/build_key_assembled_template.py
```

The script reads `~/.starbreak-secrets/starbreak.gdkey`, checks it against the
private `game/.godot/export_credentials.cfg`, compiles the Windows x86-64
release template, checks that the raw and hexadecimal keys do not occur in the
binary, and copies the result to
`~/Documents/Starbreak Build Tools/Godot 4.7.1/windows_release_x86_64_key_assembled.exe`.
The old `windows_release_x86_64_encrypted.exe` is preserved. The generated C++
file with encoded tables remains in the ignored Godot source build files;
neither it nor the private key belongs in version control.

This raises the cost of static key scanning. A person or tool that traces the
running executable can still recover the key when it is reconstructed in
memory. The Windows executable still needs a real run on Windows before it is
distributed.

## Verification on 2026-09-26

- The Godot 4.7.1 Windows x86-64 release template compiled successfully. The
  finished template has no symbol table and contains no contiguous copy of the
  existing raw or hexadecimal key.
- A native test of the final generated C++ initializer reconstructed the exact
  existing key.
- A temporary encrypted Windows smoke project exported successfully. Its
  executable contained neither the contiguous key nor the test script's
  plaintext marker.
- The real `game/` project exported successfully to a temporary Windows
  executable using the new template; the contiguous key was absent there too.
  The project preset now selects `windows_release_x86_64_key_assembled.exe`.
- Windows runtime behavior remains untested on this macOS host.
