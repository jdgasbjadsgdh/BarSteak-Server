# Windows client port — feasibility (2026-11-09)

Goal: the Windows StarBreak client gets SINGLEPLAYER and MULTIPLAYER on its
title and does what the Mac module `native/client/retail_menu.cpp` does on our
servers, with official PLAY exactly as shipped. Then a Windows installer for
Steam and Windows SBPE launches. Built and tested in the Windows 11 VM:
phase A (title, MULTIPLAYER, Steam and SBPE launch, §11) and phase B (the
bundled SINGLEPLAYER server, §12).

Labels: **VERIFIED** (checked in this session with the named tool),
**DERIVED** (computed from recovered declarations, needs one check against the
real executable), **OPEN**.

## Verdict

Feasible, and mostly mechanical. The Windows client is a 32-bit GCC (MinGW)
build that uses the same Itanium C++ names as the Mac build. Every address
the Mac module uses has a symbol name, so it can be found by name rather than
by byte pattern. SBPE's struct declarations come from the Windows client's
own DWARF. Under Mac ABI rules they reproduce the Mac module's measured
offsets, so the Windows offsets follow from the same declarations.

Update (same day): both earlier blockers are resolved. The real Windows
executable was copied out of the user's Windows 11 Arm VM, and the user chose
that VM for testing. All hook targets were then measured; see §10. Building
followed; see §11 and §12.

## 1. The Windows client is 32-bit

VERIFIED from existing project evidence (no executable was on hand to
re-read):

- Windows SBPE 1.7.0 runs a bundled **32-bit PyPy** inside the game.
  `research/tools/sbpe_windows_maps/maps_runtime.py` refuses any other.
- `maps_pe.py` accepts only PE machine `0x14c` (i386) with a PE32 optional
  header. Process names it looks for: `mvmmoclient.exe`, `starbreak.exe`.
- Symbols are GCC/Itanium (`_ZN15MessageHandlers3runE11MessageTypePKci`), so
  this is a MinGW build. COFF symbols are the primary source and DWARF is the
  fallback.
- It uses the old libstdc++ ABI: `std::string` is a 4-byte copy-on-write
  pointer, and `std::function` is 16 bytes (`native/internals.h`).
  `native-layouts.json` (14 structures, `WorldObject` = 216 bytes) is the
  32-bit layout.

Consequences:

- Every Mac pointer offset changes.
- Member functions use `thiscall` (`this` in ECX, callee pops). Free
  functions such as `XDL_*` use `cdecl`. The map recorder already relies on
  both conventions.
- Objects passed to the game can't use MSVC types. Its `std::string`,
  `std::function` and `std::vector` must be libstdc++'s old ABI.

## 2. Mac hooks and their Windows equivalents

VERIFIED: all 65 fixed addresses in `retail_menu.cpp` resolve to named
symbols in the installed Mac client (SHA `8ab9adf4…`, `nm`, read-only). The
Windows build has the same functions. Each Windows address comes from that
name in the Windows executable's COFF symbol table or DWARF, using the
existing `maps_pe.py` and `maps_dwarf.py`.

| Area | Mac address → symbol | Windows approach |
|---|---|---|
| Title buttons | `0x1000c2330` `MainMenu::refresh`, `0x1000c14c0` `positionElements`, `0x1000c0a00` `setSelected`, `0x1000c17c0`/`0x1000c1870` `selectedDown`/`selectedUp` | Prologue hooks by name |
| Title buttons | `0x1001ecce0` vtable slot `MainMenu::handleAddedToStage` (slot 4) | Same slot: `_ZTV8MainMenu` + 8 + 4×4 |
| Title buttons | `TextButton::TextButton(const char*,int,unsigned,const char*)`, `TextButton::setSelected`, `UIElementContainer::addChild`, `Label::setText`, `MainMenu::showError` | Called by name (thiscall) |
| Official PLAY untouched | `0x1000c0a80` `MainMenu::handlePlayButton` | Prologue hook; restores encryption, then calls the original |
| Connect bypass | `0x100085e23` = `ServerConnection::sendMessage(MessageType, const MessageLite&)` + 0x73: `cmp r15d,3; jne` | Same one-byte toggle of the `cmp …,3` immediate. Its offset inside that function is read from the Windows disassembly and pinned. |
| Control channel (`sync`, `accountname`, `chatname`, `enemyhit`, `hurt`, `heal`, `refill`, `nohit`, `clear`, `clipboard`, `leave`) | `0x1000f360b` = the `lea` in `WorldClient::WorldClient` binding `handleServerDelta` into a `std::function` | On 32-bit the binding stores an absolute 32-bit address. Patch that immediate (scan the constructor for `handleServerDelta`'s address), not the prologue, so SBPE can hook the prologue too. |
| Reports 128/129/132 | `PlayerCharacter::updateProps`, `Player::slottedCharProps`, `CharacterProperties`/`AccountProperties` ctor and dtor, `ServerConnection::sendMessage` | Called by name |
| 131 (sync ack) | `TimePasses` ctor and dtor | Called by name |
| 133 (interact pose) | `0x1000f5340` `WorldClient::updateInput` | Prologue hook |
| 134 (death) | `0x1000f3d10` `WorldClient::handlePlayerCharacterKilled` | Prologue hook |
| 135 (account name) | `GameService::get`, `SteamGameService` username field, `PlayerText` ctor, `MessageLite::ParseFromArray`, `SteamGameService::setUsername` | By name. Steam persona: `GetProcAddress(steam_api.dll, "SteamFriends")`, then the MSVC `thiscall` virtual `GetPersonaName`. |
| Commands kept local | `GameClient::doClientPlayerCommand` | Prologue hook |
| Damage rules | `PlayerCharacter::doDamage`, `canBeDamaged`, `WorldObject::getBoxes`, `modifyHitpoints`, `modifyAmmo` | Hook `doDamage`; call the rest |
| Drawing and layering | `WorldView::draw`, `getObjectZ`, `drawObject`, `drawAnimatedImage`, `FrameElement::draw`, `MapInfo::getTouching`, `ClientWorld::writeState` | Prologue hooks |
| Drawing helpers | `ClientWorld::getObjs`, `ClientWorld::player`, `TextureManager::get`/`find`, `FrameElement` ctor, `Image::drawRect`/`AnimatedImage::drawRect`, `XDL_FillTri`/`XDL_DrawTexture`/`XDL_QueryTexture`, `Label::setColor` | Called by name. `drawRect` returns `Rectangle` through a hidden result pointer; check the 32-bit `thiscall`+sret convention. |
| Layer classes | vtables `_ZTV4Loot`, `_ZTV5Chest`, `_ZTV15PlayerCharacter`, `_ZTV8Wildfire`, `_ZTV8Duskwing`, `_ZTV8Ironclad`, `_ZTV10Fabricator` (Mac address point +0x10) | By name, address point +0x8 on 32-bit |
| Chat name colour | `ChatWindow::ChatLine::ChatLine(const ChatLogEntry&)` | Prologue hook |
| `/clear` | `ChatWindow::clearChatLines`/`redraw`, `ChatLog` ctor/dtor, `ChatLog::addMessage` | Called by name |
| Hidden official login (`BARSTEAK_OFFICIAL=0`) | `MainMenu::sendLoginRequest`, `MainMenu::showWarnings` (patched to `ret`) | Same, with a 32-bit `ret` sized for `thiscall` arguments (`ret 4` for `sendLoginRequest`) |

Left out of v1 (development or diagnostic only): the official-session
recorder (`ServerConnection::doRead` call site, `deltaUtil`), frame capture
and UI scripts (Mac lazy pointer for `SDL_GL_SwapWindow`, `_ZL7window_`), the
sound trace, the latency/motion/atlas probes, and the `verify-*` controls.

## 3. Finding addresses and offsets

**Functions and vtables:** resolve the names above with `maps_pe.functions`
(COFF first, DWARF fallback). Record each one's RVA and its first bytes.
Like the Mac module, the DLL only hooks when the executable's SHA-256 is one
it knows and the entry bytes match. Otherwise it installs nothing and the
client runs as shipped. The game may have relocations (ASLR):
`maps_pe.image_relocations`/`expected_entry` already handle that.

**Field offsets:** DERIVED. Compiled SBPE's `generated.h` (from the Windows
DWARF) twice with `clang -fdump-record-layouts`:

- with x86_64/libc++ container sizes, it reproduces the Mac module's
  measured offsets. All of the 50+ checked land exactly on a named field.
- with i686 MinGW sizes, it gives the Windows offsets.

Selection:

| Field | Mac | Windows |
|---|---|---|
| `MainMenu` children / `onPlay` / `loading` / `playButton` / `optionsButton` / `exitButton` / `selected` | 0x30 / 0x48 / 0xb0 / 0xb8 / 0xc0 / 0xc8 / 0xf0 | 0x20 / 0x2c / 0x68 / 0x6c / 0x70 / 0x74 / 0x88 |
| `TextButton` size / `onMouseOver` / `onClick` / `cursor` / `text` | 0xb8 / 0x48 / 0x68 / 0x88 / 0x90 | 0x5c / 0x2c / 0x3c / 0x4c / 0x50 |
| `Handler` callbacks vector; `Callback` size | 0x08; 64 | 0x04; 20 |
| `SteamGameService::username` | 0x78 | 0x28 |
| `WorldClient` parent (`GameClient`) / `serverConnection` / `clientWorld` | 0x10 / 0x68 / 0x78 | 0x08 / 0x3c / 0x48 |
| `GameClient` `chatLog` / `chatWindow` / `chatInput` / `sinceKeypress` (idle) | 0x90 / 0x98 / 0xa0 / 0xd4 | 0x50 / 0x54 / 0x58 / 0x6c |
| `ClientWorld` `World::id` / `props.safe` / input bits (`total`) / `targetBuffer` | 0x148 / 0x188 / 0x4e8 / 0x514 | 0xa4 / 0xd4 / 0x2a8 / 0x2c0 |
| `WorldObject` `objId` / `xmp` / `z` / `ownertype` / `damage` / `hitpoints` / `playerdata` | 0x0c / 0x18 / 0x28 / 0x3c / 0x40 / 0x48 / 0x70 | 0x08 / 0x10 / 0x20 / 0x34 / 0x38 / 0x40 / 0x60 |
| `WorldObject` `draw` / `armor` (flash tag) / `armorpierce` (scale tag) / `vid` / `animprops` / `_has_bits` / `lastDamageT` | 0x78 / 0x7c / 0x80 / 0x98 / 0xb8 / 0xf4 / 0x118 | 0x64 / 0x68 / 0x6c / 0x84 / 0x9c / 0xbc / 0xd4 |
| `NativeObject` x/y velocity | 0x120 / 0x124 | 0xdc / 0xe0 |
| `PlayerCharacter` `adminInvul` / `teleport` / `createT` | 0x210 / 0x211 / 0x214 | 0x174 / 0x175 / 0x178 |
| `WorldView` `world` / camera `offset.x`/`.y` | 0x30 / 0xbc / 0xc0 | 0x20 / 0x90 / 0x94 |
| `ChatLogEntry` username / has_bits | 0x08 / 0x38 | 0x04 / 0x20 |
| `SubWorld` id; `SubWorldImpl` time; `WorldState` server rows | 0x08; 0x0c; 0x08 | 0x04; 0x08; 0x04 |
| `Texture` name / sheets / uiids | 0x08 / 0x40 / 0x58 | 0x04 / 0x28 / 0x34 |

Caveats:

- The Mac build reuses `WorldObject`'s tail padding for `NativeObject`.
  i686 has 4-byte alignment and no tail padding, so the C layout applies
  directly on Windows.
- Container internals differ, not only their size. libstdc++
  `unordered_set<WorldObject*>` nodes are `{next, value}`, without libc++'s
  cached hash. So `MapInfo`'s node walk in `overlapping()` reads the object
  at +4, not +16.
- `Image`/`Animation`/`Frame` (the `nuscportal` pivot repair) and the 80-byte
  `FrameElement` copy are not in `generated.h`. Take them from the
  executable's DWARF.
- `maps_dwarf.scan` already validates layouts against the executable.
  Extend its list to every structure above.

## 4. Windows-specific code differences

- **Hook engine.** The Steam path has no SBPE, so the DLL patches functions
  itself: a 5-byte `jmp rel32` over whole, pinned, relocation-free
  instructions, a trampoline, `VirtualProtect`, `FlushInstructionCache`.
  The Mac `hook()` already works this way.
- **Game-owned C++ objects.** Build with `-D_GLIBCXX_USE_CXX11_ABI=0`.
  VERIFIED with the installed mingw g++: `std::string` = 4 bytes,
  `std::function` = 16 bytes.
  - The DLL and the game must use the same C runtime heap. The mingw default
    is `msvcrt.dll`; check the executable's imports.
  - Never hand the game an empty `std::string` built by the DLL. The empty
    representation is a per-module static. Use the game's own string
    constructor by symbol, or a non-empty value.
  - Pushing a `Callback` into a button's `Handler` (the Mac `add_button`) is
    safe with a matching `std::function` layout. The DLL stays loaded for
    the process's lifetime.
- **The `onPlay` call** passes `(std::string host, unsigned short port)`
  by value under the old ABI. Build the string with the game's own
  constructor.
- **Steam persona:** `steam_api.dll` is MSVC-built. Call `GetPersonaName`
  as a `thiscall` virtual.
- **Connect bypass:** same idea as Mac (flip the compare immediate). Find
  the exact instruction once in the disassembly and pin it with its
  surrounding bytes.

Core size: about 800 of the module's ~1,550 lines carry over. The rest is
diagnostics.

## 5. Loading without modifying the client

Nothing is written into the Steam game folder, and the executable is never
changed.

- **Steam.** A small 32-bit `BarSteakLaunch.exe` set as the launch option
  `"C:\…\BarSteak\BarSteakLaunch.exe" %command%`. It starts the game
  suspended, loads `barsteak.dll` into it before the game's first
  instruction, then resumes it. It also passes `BARSTEAK_MULTIPLAYER`
  (default `193.122.239.245:2048`, the reserved address, since the 2026-11-10 rebuild; `150.136.45.125:2048` before) and, for SINGLEPLAYER, starts and stops
  the local server, as `Play Original Client Local.command` does on Mac.
  - The suspended-start mechanism is a remote `LoadLibraryW`, or an early
    APC as fallback.
  - OPEN: that Windows Steam substitutes `%command%` in launch options
    (the Mac equivalent is also still unconfirmed). Fallback: a shortcut
    that starts the launcher directly, with Steam running and
    `SteamAppId=420790`.
- **Windows SBPE.** SBPE attaches its PyPy to the running game (its
  `remote.log`), and its plugins load native DLLs with ctypes, as the map
  recorder does. A `plugins/barsteak.py` loads the same `barsteak.dll`.
  - The title may already be on screen when the plugin loads. The DLL then
    needs a late-attach entry: a `MainMenu` vtable slot called every frame
    installs the buttons on its first call.
  - The DLL must not initialise twice when both paths load it.
  - OPEN: which functions SBPE 1.7.0's own plugins hook. Two prologue hooks
    on one function collide, so shared targets must use the call-site,
    vtable or `std::function` route (§2). The SBPE copy the docs cite
    (`~/Downloads/sbpe-windows-1.7.0`) is no longer on this Mac.

## 6. Toolchain

- **mingw-w64 is already installed** (Homebrew, `i686-w64-mingw32-gcc`/`g++`
  GCC 16.2.0, with binutils `objdump`/`nm`/`c++filt`). It built
  `maps_capture.dll`. Nothing needs installing to compile on this Mac.
- **MSVC is not an option.** It is a different C++ ABI from the GCC-built
  game: no shared `std::string`/`std::function`. It would also need a Windows
  machine.
- Optional, each only with the user's OK:
  - `pip install unicorn`, to run the shipped DLL's hook stubs offline as the
    map recorder's tests did. Not installed in the current Python.
  - Wine, as a weak smoke test.

## 7. Testing without a Windows PC

- **Available:** VMware Fusion 26 with a **Windows 11 64-bit Arm** VM
  (`~/Virtual Machines.localized`, suspended since 2026-10-30; 6 vCPU, 12 GB,
  3D on). Windows on Arm emulates 32-bit x86 programs, including the game,
  `BarSteakLaunch.exe` and the DLL.
  - OPEN, the main risk: whether StarBreak, a 32-bit OpenGL game, renders
    there. Its OpenGL may need Microsoft's OpenCL/OpenGL Compatibility Pack.
  - First test: install Steam and StarBreak in the VM, and check that the
    stock game reaches its title.
- **Offline on the Mac** (no Windows needed):
  - executable SHA, PE and import checks;
  - symbol, prologue and layout pinning;
  - building the DLL;
  - optionally, emulating its hook stubs.
- **A real Windows PC**, if available, is better evidence than the Arm VM.
  An x86 PC runs the game natively.

## 8. Installer outline

A ZIP with `INSTALL.cmd`, like the recorder packages:

- No admin rights. Files go to `%LOCALAPPDATA%\BarSteak`.
- It hashes the configured game executable and refuses unknown builds.
- Steam: it edits `localconfig.vdf` only while Steam is closed, with a
  backup. Otherwise it prints the launch-option line to paste.
- SBPE: it adds the plugin to a chosen SBPE folder, with backups.
- It writes `UNINSTALL.cmd`.
- The binaries are unsigned. Expect a SmartScreen prompt, and possibly
  Defender heuristics against an injecting launcher.

Phase A: MULTIPLAYER to the Oracle server, plus official PLAY untouched.

Phase B: SINGLEPLAYER. This bundles a Windows x86_64 BarSteak server: a
Godot 4.7.1 headless export plus `game/bin/libbarsteak.windows.template_release.x86_64.dll`,
which already exists.

## 9. Needed before building

1. **The Windows game executable** (and the DLLs beside it, e.g.
   `steam_api.dll`), copied to the Mac. Two ways:
   - from a Windows install, such as the VM;
   - with Steam's console on this Mac:
     `download_depot 420790 <Windows depot id>`. This writes into Steam's
     content folder, not the Mac install. The user runs it from their own
     Steam session.
2. **A test machine.** The VM above, after a stock-game check, or a Windows
   PC.
3. **The user's Windows SBPE 1.7.0 folder** (or its `plugins/`), for the
   SBPE path and hook collisions.

Working files from this report (layout dumps, address-to-symbol map) are in
the session notes folder `…/side-session-notes/local_f2a9d17d-…/windows-client-port/`.

## 10. Measured from the real Windows client (2026-11-09)

Source: the user's Windows 11 Arm VM (VMware Fusion). A read-only collection
script copied the Steam install's binaries and the SBPE 1.7.0 folder (without
PyPy) to `builds/windows-client/` (git-ignored):

- `game/`: `mvmmoclient.exe` and its DLLs;
- `sbpe/`: SBPE 1.7.0;
- `from-vm/vm-report.txt`: file list and hashes.

Nothing in the VM was changed apart from `%TEMP%\barsteak-collect`.

### The executable

VERIFIED (`objdump -p`, `nm`):

- `mvmmoclient.exe`, SHA-256 `704846172eefa3d91c94d184df927533a54b55c4dce2ebaf37b50439825807f6`,
  119.7 MB. It lives in `C:\Program Files (x86)\Steam\steamapps\common\StarBreak`.
- PE32 i386, GUI. ImageBase `0x400000`, `DllCharacteristics` 0, so **no
  ASLR**: addresses are fixed.
- 53,964 COFF symbols plus full DWARF (`.debug_info`, `.debug_line`, …).
- Imports `msvcrt.dll`, `libprotobuf-lite-8.dll`, `SDL2*.dll` and
  `SteamWrapper.dll`, all beside the executable. libstdc++ is linked
  statically.
- Exceptions are SjLj (`_Unwind_SjLj_Register`), which indicates an older
  MinGW GCC.
- Consequences:
  - The game's own `std::string(const char*)` (`0x5dde00`), `assign`
    (`0x5dce80`), `operator new`/`delete` (`0x637a30`/`0x637970`) and
    `_S_empty_rep_storage` (`0x64c640`) are all available. The DLL builds
    game-owned strings with those.
  - Protobuf's `ParseFromArray` comes from `libprotobuf-lite-8.dll`
    through `GetProcAddress`.
  - `SDL_SetClipboardText` comes from `SDL2.dll`.

### Symbols

VERIFIED: all 84 functions and vtables the Mac module uses resolve by name
(the 85th Mac address is a lazy pointer used only for development capture).
Table with RVAs and entry bytes: `windows-symbols.json` in the notes folder.

- Every function starts with `push ebp; mov ebp,esp`, followed by
  `push`/`sub esp`/`mov` instructions: whole instructions of 5 or more bytes
  with no relocations, so a 5-byte `jmp` hook fits everywhere.
- Member functions read `this` from ECX (`thiscall` confirmed).

The code also confirms DERIVED offsets from §3:

| Code | Confirms |
|---|---|
| `TextButton::setSelected` reads `[ecx+0x4c]` | `cursor` = 0x4c |
| `MainMenu::selectedDown` reads `[ecx+0x88]` | `selected` = 0x88 |
| `MainMenu::positionElements` reads `[ecx+0x5c]` | `bg` = 0x5c |
| `GameClient::handleKeyboardEvent` zeroes `[ecx+0x6c]` | idle counter = 0x6c |
| `ClientWorld::player` returns `[ecx+0x2ac]` | `player` = 0x2ac |
| `WorldClient::handlePlayerCharacterKilled` reads `[ecx+0x54]` | `overlay` = 0x54 |
| `ServerConnection::sendMessage` writes the COW `outputBuffer` at `+0x2c` | — |

### Special sites

- **Connect bypass:** `0x472bb7  83 7d 08 03  cmp dword [ebp+8], 3`, then
  `0f 84 … je` (encrypt path) in `ServerConnection::sendMessage(MessageType,
  const MessageLite&)`. The toggle is the immediate byte at `0x472bba`
  (`03` official, `ff` BarSteak), as on Mac.
- **Delta handler:** `WorldClient::WorldClient` stores `handleServerDelta`
  (`0x4e0b70`) into a `std::function` three times:
  `0x4df200`/`0x4df289`/`0x4df312`, each `c7 45 d4 70 0b 4e 00`. Patch those
  three 32-bit immediates to the BarSteak handler; no prologue hook needed.
- **Recorder (optional):** `ServerConnection::doRead` calls
  `MessageHandlers::run` at `0x474bed`.

### SBPE 1.7.0 in the VM

- `run.bat` → `loader.py` starts the game itself (`Popen`, no Steam wrapper;
  `steam_appid.txt` beside the executable covers Steam init). It then
  immediately loads its PyPy into the process (`load_library` and a remote
  thread). So plugins load near startup.
- `remote.log`: SBPE ran the game with every plugin loaded in this VM on
  2026-10-30, so the stock client runs there.
- **Hook collisions: none.**
  - SBPE core hooks only `XDL_DoEvents`/`Clear`/`Present`/`GetWindowSize`/
    `TrackGAEvent`/`LoadTextureFile` and the mouse callbacks.
  - The installed plugins hook `WorldClient::handleWindowEvent` (zoom), plus
    `Stage::handleKeyboardEvent`, `GameClient::handleConnectionError`,
    `InputMapping::get`, `ServerConnection::doIO` and
    `ServerConnection::sendMessage(MessageType)` (loading probe).
  - BarSteak hooks none of these. It only calls
    `sendMessage(MessageType)`, which is safe hooked or not.
- An SBPE plugin that loads `barsteak.dll` with ctypes, as the map recorder
  does, is enough for the SBPE path.

## 11. Built: phase A (2026-11-09)

USER-APPROVED ("Yes, start building"). Source is in `native/client/windows/`.
`build.sh` builds `builds/windows-client/package/` and
`builds/windows-client/BarSteak-Windows-<date>.zip` with the installed mingw.

| File | What it is |
|---|---|
| `barsteak_client.cpp` → `barsteak_client.dll` | Port of `retail_menu.cpp` (see below) |
| `barsteak_launch.cpp` → `BarSteakLaunch.exe` | Steam path, plus `--steam-setup` / `--steam-undo` |
| `vdf_edit.h`, `test_vdf_edit.cpp` | Token-level `localconfig.vdf` edit |
| `sbpe_plugin/barsteak.py` | SBPE plugin |
| `installer/` | `INSTALL.cmd`, `UNINSTALL.cmd`, `install.ps1`, `README.txt` |
| `barsteak.ini` | Default settings |
| `verify_offline.py` | Offline checks against the real executable |

### The DLL

- Two exports:
  - `barsteak_init` (cdecl, for SBPE's ctypes);
  - `barsteak_start` (stdcall thread entry, for the launcher).
- Before writing anything it checks:
  - the executable's TimeDateStamp, SizeOfImage and fixed base;
  - every hook's entry bytes;
  - both vtable slots, the three delta binding sites and the Connect
    compare.
- It is all-or-nothing: on any mismatch nothing is installed and the client
  runs as shipped.
- Other threads are suspended while code is written.
- Ported:
  - the title: SINGLEPLAYER/MULTIPLAYER, up/down navigation, official-PLAY
    restore, `official=0`;
  - the Connect bypass;
  - the control channel (`sync`, `accountname`, `chatname`, `clipboard`,
    `clear`, `hurt`, `enemyhit`, `refill`, `nohit`, `heal`, `leave`);
  - reports 128/129/131/132/133/134/135;
  - local commands;
  - layering, hit flash, sprite scale, the animation clock, the
    `nuscportal` pivot repair, `barsteak.tri`/`barsteak.tex` drawing,
    sprite culling, the server time buffer, state-row filtering and pink
    BarSteak chat names.
- Late attach for SBPE: `MainMenu`'s `update` vtable slot installs the
  buttons on the first frame after loading.
- Not ported (development or diagnostic only): recorder, frame capture, UI
  scripts, the probes and traces, and the `verify-*` controls.
- Game-owned objects (strings, `std::function` callbacks, vectors, the
  touched-object set) are built and freed only with the game's own
  functions: `std::string(const char*)`, `operator new`/`delete`,
  `_Hashtable::_M_insert`, and `onPlay`'s `_M_invoke(const _Any_data&,
  std::string, unsigned short)`.
- Settings: `%LOCALAPPDATA%\BarSteak\barsteak.ini` (`multiplayer`
  defaults to `193.122.239.245:2048` since the 2026-11-10 rebuild). `BARSTEAK_*` environment variables
  override it.
- Log: `client.log` in the same folder.

### Launcher and installer

- `BarSteakLaunch.exe` starts `%command%` suspended. It loads the DLL with
  a remote `LoadLibraryW`, runs `barsteak_start`, then resumes the game and
  waits for it to exit. If injection fails, the game still runs unmodified.
- `install.ps1`:
  - copies files to `%LOCALAPPDATA%\BarSteak`;
  - checks the game's SHA-256;
  - runs `--steam-setup`: with Steam closed, every local account that has
    played StarBreak gets `"…\BarSteakLaunch.exe" %command%`, with a
    backup of each file and an undo record. Otherwise it prints the line
    and copies it to the clipboard;
  - copies the SBPE plugin into SBPE folders found on the Desktop, in
    Downloads or in Documents, or into one dragged onto `INSTALL.cmd`.
- `UNINSTALL.cmd` reverses each step. It restores Launch Options only where
  they are still BarSteak's.

### Verified on the Mac

- `verify_offline.py`: all 18 hook prologues are whole,
  position-independent instructions matching the executable; all 74
  symbols and vtables resolve to the expected names; the delta sites,
  vtable slots, Connect compare and DLL exports are as expected.
- `test_vdf_edit.cpp` on copies of all five local Steam accounts'
  `localconfig.vdf` (macOS Steam, same format):
  - one `LaunchOptions` line is added in the StarBreak block at the right
    indentation;
  - a second run changes nothing;
  - undo restores each file byte for byte.

### Tested in the Windows 11 Arm VM (2026-11-09, 17:05–17:25)

VERIFIED:

- `install.ps1` runs: files copied, game SHA recognised, SBPE plugin added.
  `--steam-setup` set Launch Options on all three VM accounts that have
  StarBreak, and a rerun reports "already set".
- `BarSteakLaunch.exe` starts the game suspended. `barsteak_init` returns 1
  (executable and all pins verified, hooks installed) in about 25 ms.
- The title shows SINGLEPLAYER and MULTIPLAYER under the (login-dependent)
  official PLAY slot, with OPTIONS/EXIT moved down: the Mac layout.
- MULTIPLAYER: account capture, then Connect encryption switched to plain,
  `onPlay` invoked with `150.136.45.125:2048`. The Oracle server answered
  and a world was drawn (the server time buffer was lowered, 153 → 40 ms).

Fixed after these runs:

- In-world crash about 6 s after joining (`mvmmoclient.exe+0x79950`,
  `Animation::drawRect`). For methods returning a struct, this GCC passes
  the hidden result pointer in ECX and `this` on the stack; the sprite-
  culling call had them swapped. Corrected; not yet re-verified in a world.
- The launcher took `--steam-setup` as a game launch (it now logs its
  command line and accepts the option in any form).
- A repeated Enter key started the session many times (now once per 1.5 s).
- `client.log` was locked while the game ran (now opened per line).
- The installer printed "set it by hand" when every account was already set.

Test tooling:

- A crash logger (vectored handler: faulting address, registers, frame
  chain, as module+offset).
- `BARSTEAK_AUTOPLAY=multiplayer` (environment only, testing).
- In the VM: a PowerShell agent polls the Mac's host-only server for
  numbered commands and uploads their output and the BarSteak logs.

Second round (17:30–17:40):

- The user moved the VM's Steam to another account. The VM is `jwopick`
  (690965673) and the Mac is `joe1002983102` (701028092), so Mac and VM
  runs no longer conflict.
- VERIFIED: **Windows Steam passes `%command%`.** Steam started
  `"…\BarSteakLaunch.exe" "C:\program files (x86)\steam\steamapps\common\StarBreak\mvmmoclient.exe"`,
  and the launcher injected and started the game. The earlier
  `--steam-setup` failure was a trailing space Windows added to the
  command line (now trimmed).
- Mirrored from the Mac module:
  - no forced 40 ms server-time buffer on a remote host (`playing_remote`;
    the default ini no longer sets `server_buffer_ms`);
  - `is_shell()`: `/hurt`, `enemyhit` and the reports skip Sparks.
- **FIXED (18:03): the game aborted (exit code 3) a few seconds after the
  automatic official login.** Cause: the late-attach hook on `MainMenu`'s
  `update` vtable slot was declared `void`, but `UIElement::update(int)`
  returns `bool` (`mov $1,%al; ret $4`), and its caller removes the element
  on false. With a garbage AL, the stage deleted the live menu. That is
  also the "Deleting in-use child" check below. Bisection: `update` alone
  skipped → alive; `added` alone skipped → still aborts. The hook now
  returns the original's result. Every other hook's return type was checked
  against DWARF (all `void` except `getObjectZ` int and
  `doClientPlayerCommand` bool, which match). Record of the failure, kept
  for reference: seen twice, 17:32 via Steam and 17:37 via the launcher
  with Steam running.
  - The game's `mvmmoclient.STDERR` says "terminate called without an
    active exception" (once after a `std::bad_alloc`).
  - WER places the abort in `libprotobuf-lite-8.dll+0x21a49` (0x40000015).
  - The unmodified game started the same way stays up past 60 s.
  - Bisection with the test-only `BARSTEAK_SKIP_HOOKS`: with every hook
    skipped, the game apparently stays up 45 s. The "title hooks skipped"
    trial was cut off when the VM went to sleep at 17:39:52; the "world
    hooks skipped" trial never ran.
  - Official PLAY must not change, so this has to be resolved before
    release.
- Also seen once, in the unsupported no-Steam run: `UIElement.cc:15 Check
  failed: parent_ == nullptr Deleting in-use child!` after dismissing the
  Steam warning.

VERIFIED after the fix (DLL SHA-256 `509f0f0b…`, 18:03–18:08, VM Steam
account `jwopick`, Steam running):

- Full hook set, idle at the title through the official login: alive 45 s.
- **Title** (screenshot): official **PLAY** (signed in as `neegy`, server
  USEast), then **SINGLEPLAYER**, **MULTIPLAYER**, OPTIONS, EXIT. Official
  PLAY was not pressed.
- **MULTIPLAYER on 150.136.45.125:2048** (test autoplay, 23:05:06 UTC):
  - in-world screenshot: Eschaton hub with HUD, the player's shell,
    portals and statue drawn correctly;
  - the client stayed connected past 90 s;
  - account name reported: `neegy`;
  - the server log (read by the Oracle session) shows
    `RETAIL_JOIN 5`, `STARBREAK_PROFILE_LOADED 5 neegy`, then phase 3
    (PLAYING) with 696 state updates and no disconnect until the test
    closed the game at about 23:07 UTC.

Mirrored afterwards (offline-verified only, not yet run on Windows): the
Mac fix for "SubWorld.hh:108 Check failed … Duplicate object insertion",
which the user hit on Oracle. The guard:

- hooks `ForeignSubWorld::handleCreate(GeneralUpdate_Create*)` at
  `0x4541c0`;
- in a BarSteak session, skips a create whose `objid_` (+8) the subworld
  already holds, using the game's own
  `SubWorldImpl<ForeignObject>::getObj(unsigned)` (`0x58b8f0`, which
  returns null when the id is absent) instead of a hand-walked map;
- can be turned off with `BARSTEAK_SKIP_HOOKS=create`.

`verify_offline.py` now checks 19 hooks and 76 symbols.

OPEN:

- Steam's own launch (`steam -applaunch`) with the fixed DLL: VERIFIED
  later, with phase B (§12). Before that it was verified only before the
  fix. After the fix the game was started by
  `BarSteakLaunch.exe` directly with Steam running, which is the same
  injection path.
  Steam in the VM reported "Failed to disconnect other session playing"
  while StarBreak was running on the Mac. Other sessions run StarBreak test
  copies there; testing without Steam is unreliable: the game warns
  "Unable to initialize game service: Steam", draws nothing while
  unfocused, and sometimes exits at that warning.
- Phase B, bundling the local server so SINGLEPLAYER works: done, see §12.

### Test VM

- Windows 11 Home 10.0.26100, ARM64, with Steam signed in.
- The VM is encrypted. `vmrun` needs its password; the Fusion app resumes
  it without one.
- Typing into the guest from computer-use works only with single keystrokes,
  and `.`, `/`, `=` and `>` are dropped. Use the host-only HTTP channel
  (`192.168.80.1`) to move builds in and out instead.

## Automatic updates (2026-11-10)

Packages from 2026.11.10 install the client into
`%LOCALAPPDATA%\BarSteak\versions\<serial>\` (`BarSteakLaunch.exe` as the
version's launcher, `barsteak_client.dll`, `server\`); the root
`BarSteakLaunch.exe` that Steam starts is the bootstrap that fetches signed
updates from our server first. `build.sh` writes the signed release of each
build; `research/tools/client_update/publish.sh` makes it live. The DLL reads
`barsteak.ini` from the root (`BARSTEAK_ROOT`, else `..\..\`). See
`research/docs/CLIENT_UPDATES.md`.

## 12. Built: phase B, the bundled SINGLEPLAYER server (2026-11-09)

USER-APPROVED ("Start phase B").

### The server

- `native/client/windows/build_server.sh` builds `builds/windows-client/server/`:
  - `BarSteakServer.exe`: Godot 4.7.1's stock Windows x86_64 debug template
    with the game data embedded (402 MB);
  - `libbarsteak.windows.template_debug.x86_64.dll`, built from current
    `native/src` in an APFS clone of `native/`, so `game/bin` and other
    sessions' SCons state are untouched.
- The recipe is the Mac installer's (`research/tools/mac_installer/build.sh`):
  a staged copy of `game/` whose main scene is
  `res://server/starbreak_server.tscn`, with flushed stdout, user dir
  `BarSteak/server-data`, and that session's `server_export_plugin`
  unchanged. Differences:
  - a Windows preset;
  - `runtime/*` is included (the embedded Windows Python of full-map runs);
  - the macOS debug framework is staged only so the exporting Mac editor
    registers the BarSteak classes. It is not exported. Without it the export
    logged 16 parse errors.
- `build.sh` copies `server/` into the package. The ZIP is 306 MB.

### Starting it

Each game gets one server: a free loopback port, `--parent-pid` set to the
game's PID, `--max-clients=1`, `--no-persistence`, saves in
`%LOCALAPPDATA%\BarSteak\saves`, log `server.log`.

- Steam path: `BarSteakLaunch.exe`
  - sets `BARSTEAK_SINGLEPLAYER=1` and `BARSTEAK_LOCAL_PORT` for the game;
  - starts the server after injecting;
  - restarts it up to 5 times if it stops while the game runs;
  - ends it 5 s after the game exits, if it has not exited by itself.
  - `barsteak.ini`: `singleplayer=0` turns this off; `local_port=0` picks a
    free port.
- SBPE path: the plugin starts the server from inside the game (so
  `os.getpid()` is the game's PID), then calls the new DLL export
  `barsteak_set_singleplayer(port)`. `[plugin_barsteak]
  singleplayer_server = no` turns this off.
- The DLL offers SINGLEPLAYER only when one of these started a server.
  Before connecting it checks the port (a 500 ms loopback connect). While the
  server is still loading, it shows "The local BarSteak server is still
  starting…" instead of connecting.

### Tested in the Windows 11 Arm VM (2026-11-09, 18:41–18:51)

VERIFIED:

- Install of the new package: server folder installed, game SHA recognised,
  SBPE plugin added.
- Steam path (`BarSteakLaunch.exe` with Steam running,
  `BARSTEAK_AUTOPLAY=singleplayer`):
  - the server logged `STARBREAK_SERVER_READY` on port 50594;
  - the title chose SINGLEPLAYER once the port opened and connected;
  - the server logged `RETAIL_TRAVEL 3 eschaton objects=276`;
  - `vm-test/sp-2.png` shows the player in Eschaton (150/150) on the local
    server.
- SBPE path (SBPE 1.7.0's `run.bat`, with all its installed plugins):
  - the plugin started the server (port 50720) as a child of the game, with
    `--parent-pid` set to the game's PID;
  - the same join; `vm-test/sbpe-1.png` shows Eschaton with SBPE's overlays
    drawn alongside;
  - the session ran about 6.5 minutes: phase 3, 49,573 messages, 7,098
    state updates.
- Closing the game window: the game was gone in about 2 s, and the server
  exited by itself about 3 s later (`RETAIL_ROOM_CLOSED eschaton`).
- Steam's own launch (`steam.exe -applaunch 420790`, 18:53), which closes
  the open item from §11:
  - Steam ran `BarSteakLaunch.exe` with the game path from `%command%`;
  - the launcher started the game and, in the same second, the server
    (port 51289), both as its children;
  - `barsteak_init` returned 1, and the title showed PLAY, SINGLEPLAYER and
    MULTIPLAYER (signed in, `vm-test/steam-1.png`);
  - the server was ready about 27 s after it started;
  - closing the game window: launcher and server were gone within about
    1 s, and the launcher logged `Game exited (0)`.
- The first connection in each server log (`STARBREAK_DISCONNECT 2 …
  phase=0 messages=0`) is the DLL's port check, and is harmless.

Measured costs:

- The server was ready about 50 s after it started on the first run, and
  about 35 s on the second. It runs as x86_64 under Windows-on-Arm
  emulation; a native x64 PC was not tested.
- On the first run, `CreateProcessW` for the server took 10 s, probably an
  antivirus scan of the 402 MB executable. The game was still suspended
  during that time. Later starts took under 1 s.
- The server uses about 850 MB of memory.

OPEN:

- Size: the executable embeds every game resource (`assets/` is 505 MB in
  the stage). A server-only export filter could shrink it; not attempted.
- The launcher starts the server before resuming the game, so that one-time
  scan also delays the game's start. Starting the server after
  `ResumeThread` would avoid it. Not changed, to keep the tested order.
- A native x64 Windows PC: not tested (only the Arm VM).

### Mirrored after phase B (offline-verified only)

The Mac shot-layering correction (USER-REQUESTED: "the player should only be
below their own bullets"):

- In `layer_for`, shots the player does not own go to `Z_OTHER_SHOT`
  (= `Z_BEHIND_PLAYERS`, now −29997) instead of `Z_SHOT` (−30002). These are
  objects with `bits & 0xc00`, and the server's shot band −30001..−30011.
- The player's own shots stay at −30002, in front of the avatar (−30000).
- `BARSTEAK_LAYER_TRACE` (environment only) logs each shot's and avatar's
  layer once to `client.log`, as on the Mac.

The Mac damage-number fix (USER-REPORTED: "damage numbers appear below enemy
textures"):

- `WorldView::handleDamage` makes `HitNumberGraphic` at a fixed Z of −30
  (Windows call site `0x4d1b4e`), so the layers above and the server's Godot
  sprites covered the numbers.
- On Windows the constructor's C1 and C2 are one function, at `0x4c81f0`:
  `HitNumberGraphic(WorldView*, short, WorldObject*, int, bool, bool,
  unsigned, int, int, int)`. It is thiscall: `z` is the second stack
  argument, and it returns with `ret $0x28`. Its prologue is
  `55 89 e5 53 83 ec 74`.
- Hook `hitnumber`: in a BarSteak session, `z` becomes `Z_HIT_NUMBER`
  (−30020), in front of everything.
- The compiled hook rewrites the stack slot in place and tail-jumps to the
  original, so the callee still pops the 40 bytes.

The Mac "own character in front" change (USER-REQUESTED 2026-11-09: "your
character should render over other people's characters"):

- New layer `Z_PEER` (−29998); `Z_BEHIND_PLAYERS` moves to −29997.
- `own_object(object, world)` makes the comparison `WorldView::getObjectZ`
  (`0x4ce6c0`) makes: the object's sub-world (vtable slot 3, thiscall) has
  the client world's id (sub-world +0x04 against world +0xa4). With no
  world it counts as the player's own.
- `layer_for` takes the world. For `owner == 1` objects, the player's own
  give avatar −30000, shot −30002 and other −29999. Another player's give
  avatar `Z_PEER` and shot or other −29997, behind every avatar. Before,
  peers shared −30000 with this player and their shots sat at −30002.
- `object_z` passes the view's world (view +0x20); `world_draw` passes its
  world and keeps the −20 for another player's `owner == 1` object.
- The compiled `layer_for` was read: the five values above, and the
  sub-world call loads `this` into ECX.

The Mac local kills of Godot enemies (USER-REPORTED 2026-11-09: "a good bit
of a delay from when enemies lose all their health and when they die on
screen"), needed since the server publishes REMOVETYPE 1 hurtboxes for
Elite Graveyard scavengers, drones and barrels:

- Hook `localkill` on `ClientWorld::handleRemoveObj(WorldObject*,
  DestroyReason)` at `0x40d1a0` (thiscall, `ret $8`, prologue
  `55 89 e5 56 53`). A reason-2 (hit points) removal of hurtbox
  3500001..3565535 hides the sprites whose 0xF1 armor tag links to it, from
  that frame, for up to 4 s or until the server makes the hurtbox again.
- Control `slowdeath` (`[!]<link>:<ms> ...`): a mech's sprites go that long
  after this client's hits take its hurtbox to 0.
- `local_flashes` now takes the world and forgets kills on a room change.

USER-REPORTED 2026-11-09 (via the Mac session): "EGY sprites are totally not
working in the singleplayer on windwos". What was checked, offline:

- Every `WorldObject` offset the sprite code reads (armor 0x68, armorpierce
  0x6c, ownertype 0x34, damage 0x38, hitpoints 0x40, draw 0x64, vid 0x84,
  animprops 0x9c, _has_bits 0xbc, lastDamageT 0xd4) matches the
  executable's DWARF (`Properties` at `WorldObject`+0x0c), as does the
  `FrameElement` layout the scale tag rewrites (size 0x14, offset 0x1c,
  pivots 0x34..0x40, 0x44 bytes).
- The bundled server packs the `hulk` atlas EGY's sprites use
  (`hulk.m.bpb`, `hulk.m0.0..3.png`); the room asks the client for pvid
  `hulk` (`LoadPVid`), as on the Mac.
- The bundled server was stale: exported 18:35 from a checkout without
  tonight's EGY changes (`egy_enemy.gd`, `egy_drone.gd`, `egy_barrel.gd`,
  `retail_game.gd`). Re-exported 21:33.
- No cause specific to Windows was found; it has not been reproduced. The
  VM was not running.

USER-REPORTED 2026-11-09 (Windows SBPE player on the shared server): no HP
on Elite Graveyard mobs or the dummy, no portal player counts, no key counts.
Cause, from the stock Windows plugins kept with the Mac port
(`~/Downloads/SBPE-Mac-Windows-Parity/reference-plugins`): `extra_info.py`
`onPresent` skips every object whose `vid` is empty (`if len(vid) == 0:
... continue`) before both `show_hp` and `show_uses`. On our servers the
Godot enemies' and the dummy's hurtboxes (3500000+n) and every interact
target (2000000+n: pillars, portals) are `draw: false` with no `vid`; their
art is separate sprites. The Mac SBPE port (`sbpe.c` `draw_hp`,
`native_plugins.h` `draw_uses`) has no such check, so it shows them. Our
DLL changes none of these fields. `advanced_hp.py` has no `vid` check
(server-world objects only, `enemy = True`). Portals send no
`numused`/`totaluses` at all (`interactdescription` type 3 has only
`gatename`/`mk`), so no SBPE can show their population.

Server fix (2026-11-10, `game/server/retail_game.gd`, search `HURTBOX_VID`;
NOT deployed to Oracle, NOT seen in a Windows client yet): every hurtbox
row now carries the vid of its enemy's own first drawn sprite (kept per
enemy so it never changes), each key pillar's target carries its pillar
art (`lobby.keydrop` / `lobby.keydropdone`), each portal target carries its
portal art, and an open portal in Eschaton carries `numused` (players gone
in) and `totaluses` 40. All rows stay `draw: false`, so nothing new is
drawn. DECOMPILED (Mac 1.14.6 `GateInteractElement::create`): with
`numused > 0` the stock client's own portal tooltip prints "Used: N / 40",
as the live `lobby.scportal` does. MEASURED by
`research/tools/wire/sbpe_vid_wire_check.py` (synthetic clients, PASS):
dummy hurtbox `lobby.tdummy` 500,000,000 HP; 8 pillars named; 12 portals
named, shut ones with no count; a player already in Eschaton and a new
arrival both get `numused` 1 then 2, `totaluses` 40; every Elite Graveyard
hurtbox named (`hulk.scavengerloader`, `hulk.standingbarrel`). Known
limits: no `lifetime` is sent on portals (the client removes an object
whose lifetime runs out), so `map_timers2.py` shows "0" for a second and no
countdown; a hurtbox whose enemy has no `soundprefix` now looks for
`<vid>hit`/`<vid>death` sounds, which the client skips when missing.
Full-run kernel objects with 1 HP and no art (Fire Forest shield parts) are
published as the kernel has them and still show nothing.

USER-REPORTED 2026-11-10: "textures still broken for windows users in gy"
(the shared server and Singleplayer). Cause, MEASURED in the Windows 11 VM:

- The Windows client's `data/texture/dataVersion.bpb` names the repacked
  mip packs for every set (`hulk.m.bpb`, `hulk.m0.0..3.png`); the Mac's
  names the original `.d` packs (`hulk.d.<hash>.bpb`, `hulk.0..2.<hash>.png`).
  Steam depot 420792 ships both kinds on Windows; the Mac installs 420791.
- The server sends every scene texture (`barsteak.tex:`, all Elite
  Graveyard and Hive scenery: `egy_decor.gd`/`hive_decor.gd` `scene_draws`)
  as a page and UVs in the `.d` packs (`retail_scene.gd`,
  `BpbLibrary.original_region`). On Windows that page and UVs index the `.m`
  sheets: another part of another sheet was drawn.
- For all 8 sets in `game/assets/texture_layouts.json` the Windows
  `<set>.m.bpb` SHA-256 equals the file's `descriptor_sha256`, and the `.m0`
  pages are the same sizes as the Godot copies.

Fix (DLL only, no server change): `draw_scene` reads the Texture's
`PVidDescription` field 2 (+0x08; `"m"` or `"d.<hash>"`). For `"m"` it maps
the region back through the layout rows (`[d page, d x, d y, w, h, m page,
m x, m y]`), exact enclosure first, then one pixel of slack, cached per vid.
`gen_texture_layouts.py` generates `texture_layouts.h` from the JSON at
build time (`builds/windows-client/gen/`). `BARSTEAK_SCENE_TRACE` logs each
pack's kind, sheet count and first regions.

Verified:

- On the Mac: every one of the 17,410 whole and partial sprite regions,
  converted as the server converts them, maps back to the same `.m` page
  and rectangle.
- In the VM, Singleplayer started in `egy`: the trace shows `hulk kind=m
  sheets=4 size=2048x2048` and `.d` page 0 (0,441) 800x400 mapped to `.m`
  page 0 (1232,520).
- Pixel comparison of that region (`vm-test/gy-texture-fix.png`): the
  mapped `.m` crop equals the Mac's `.d` art (mean difference 0.0000); the
  unmapped crop Windows drew before is unrelated atlas pieces (0.1631).
- Not seen on screen in the VM: the Mac was locked, so VMware drew no
  guest display and both captures were blank.

CORRECTION and follow-up (2026-11-10, afternoon):

- Stock Windows StarBreak loads the original `.d` packs, like the Mac.
  Steam "Verify integrity" in the VM restored `data/texture/dataVersion.bpb`
  to the 2,982-byte `.d` manifest. The 915-byte `.m` manifest (and its copy
  `dataVersion.m.bpb`) was written on 2026-11-09 18:43, during the SBPE
  test: SBPE most likely switches the client to the `.m` packs. The VM's
  `.d` `hulk` sheets had also been modified by an earlier texture tool;
  all 53 stock `.d` files match the Steam originals again.
- Texture packs (USER-REPORTED: a player's "special texture pack"; the
  project's Minimal Textures packs) replace `dataVersion.bpb` and the `.d`
  descriptors and sheets. They keep every stock sprite's index and
  rectangle in all 8 sets, add sprites (hulk 1395 to 1441) and enlarge
  sheets (hulk page 2 and hulk-s page 1: 2048x4096). Scaling the server's
  UVs by the loaded sheet's size landed at double the height there.
- The fix is now descriptor-driven in both modules (Windows
  `barsteak_client.cpp`, Mac `retail_menu.cpp`). Row i of
  `native/client/texture_layouts.h` is stock `.d` sprite i and names its
  stock `.m` index. The module reads the descriptor the client loaded
  (`data/texture/<set>.<kind>.bpb`, kind from PVidDescription field 2:
  Windows Texture+0x08, Mac +0x10) and draws from that sprite's rectangle
  in the file's own pixels. Fallback: the stock `.m` table or the stock
  `.d` rectangle. The header is generated by `windows/gen_texture_layouts.py`
  from `game/assets/texture_layouts.json` in `windows/build.sh`,
  `research/tools/mac_installer/build.sh` and
  `Play Original Client Local.command`; it is a new file to commit with the
  modules.
- Offline (both modules' code): 17,410 regions (every row, whole and
  partial) land on the right sprite with stock `.m`, stock `.d` and the
  Minimal pack's `.d`.
- VM (Windows package 2026.11.10.1408, update serial 20261110190844,
  BARSTEAK_SCENE_TRACE): egy and egy_run@boss@default with the Minimal pack
  on a copy of the game (pack descriptor read, 1441 sprites; page 2 regions
  at file pixels), the boss room with the `.m` packs, and egy on the
  restored stock `.d` install (1395 sprites). 36 regions mapped, none
  unmapped, no crash. Screenshots in `builds/windows-client/vm-test/`:
  `pack-egy-2.png`, `boss-pack-vs-stock.png`, `stock-egy-after-reset.png`.
- The Mac port is compiled and offline-tested only, not run in a Mac client.
- Report 136 (module version, PlayerText "windows <VERSION> built ...
  scene-layout=1") reaches the server: STARBREAK_IGNORED_MESSAGE 136 on
  servers before the 2026-11-10 server change.

The DLL builds without warnings and `verify_offline.py` passes (21 hooks,
78 symbols). None of these four mirrors has been run in the VM; the peer
layer needs two players on one server to see.
