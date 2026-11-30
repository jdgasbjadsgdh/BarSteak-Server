# Simulator-only SBPE helpers

User requirement (2026-10-14): plugins we create must stay inactive while
playing the real game.

The shared `_simulator_guard.py` requires all of these:

1. The simulator launch marker `HARDLAB_LIVE_SESSION` is enabled.
2. The actual hosting executable is `mvmmoclient_local.exe` or
   `mvmmoclient_local2.exe`, read from Windows rather than SBPE's config.
3. The process command line contains exactly one `-s` endpoint, pointing
   to a literal loopback address or `localhost` with a valid optional port.

The installed SBPE manager checks marked helpers before importing their
modules. This prevents their module-level code from running in retail.
Known older copies of the live bridge, Volta macro and capture helpers
are protected even without a marker. Ordinary supplied SBPE plugins retain
their existing behavior.

Every authored public `Plugin` class also has an independent decorator:
outside a permitted session it becomes an inert `PluginBase`, so its
constructor, initialization, frame callbacks and destructor are not used.
A missing guard file also selects the inert base. This matters because
SBPE ignores return values from `onInit`; returning early alone is not a
general plugin-disable mechanism.

Builders retain the guard in both their inputs and generated plugins.
`research/tools/sbpe/AGENTS.md` makes this an ongoing requirement for future
helpers. The reference simulator's runtime-file list includes the shared
guard so isolated simulator profiles keep working. No Python dependencies
were added to the Godot game.

Install/update from the BarSteak root with Python 3.10+:

```powershell
python research/tools/sbpe/install_simulator_guard.py --sbpe C:/Users/godma/Desktop/sbpe-windows-1.7.0 --reference C:/Users/godma/Desktop/sbpe-windows-1.7.0/starbreak-singleplayer
```

Changed installed files are backed up under the SBPE folder's
`barsteak-guard-backups`. The installer preserves existing plugin contents
and config, adding guards rather than copying older repository versions
over installed helpers. Existing plugins receive their decorator on SBPE's
normal reload; the manager import gate is used when SBPE next loads the
manager. No running process is stopped or remotely modified by installation.

Validation: `harness/simulator_guard_test.py` exercises retail rejection
with a leftover marker, public/ambiguous server rejection, valid simulator
acceptance, missing-file/read-failure behavior, dormant constructors and
callbacks, all authored plugin/builder sources, and the actual installed
manager's pre-import gate. The Windows process-reading code also passes in
SBPE's bundled 32-bit PyPy. Tests use fake identities and temporary files;
they do not launch a client, install native hooks, access the network or
control the user's screen. All 9 policy/manager tests pass. The existing
three-weapon recorder regression and all 81 callout-tracker checks also
pass using an explicit fake simulator identity in the offline harness.
