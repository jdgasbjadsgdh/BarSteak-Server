# Windows Defender false positive: BarSteakLaunch.exe

USER-REPORTED 2026-11-10 (player ArthurLu, package 2026.11.10.1527): INSTALL.cmd
stopped at install.ps1's `Start-Process $launcher --steam-setup` with "Operation
did not complete successfully because the file contains a virus or potentially
unwanted software". On the next run `BarSteakLaunch.exe` was gone from the
unzipped folder: Microsoft Defender had quarantined the launcher itself.

## What was checked (Windows 11 VM, 2026-11-10)

- Defender: real-time on, tamper protection on, cloud protection (MAPS) on,
  signatures 1.463.229.0 (updated just before the test).
- The 1527 package unzipped, a custom scan of it and of `%LOCALAPPDATA%\BarSteak`,
  `MpCmdRun -Scan -ScanType 3` of `BarSteakLaunch.exe` and `barsteak_client.dll`,
  and running the launcher: **no detection**. So the player's block was a
  cloud machine-learning verdict for a new, unsigned, rarely seen file on
  that PC (typical names: `Trojan:Win32/Wacatac.B!ml`, `Trojan:Win32/Sabsik`).
  The exact name is in the player's Protection history; ask for it.
- A copy marked as downloaded from the internet (Mark of the Web, as a
  browser download is) did not report back in time: the run seems to wait
  on a Windows prompt in the VM. Not concluded.

Files in package 2026.11.10.1527 (SHA-256):

| File | SHA-256 |
| --- | --- |
| `BarSteakLaunch.exe` (root and `app\`) | `15E459F4BBC8733004CC35A2F411CDEE6AD622B4DFE8D632D9BA08200B312D03` |
| `app\barsteak_client.dll` | `EF2CA81030E9E10E4A694C732CFACB61F6392A15B0D28E02E257C2616AF6BA7F` |

## Why the launcher looks suspicious to a heuristic

It is an unsigned, stripped, statically linked MinGW executable that:
- starts `mvmmoclient.exe` suspended and loads `barsteak_client.dll` into it
  (`VirtualAllocEx`, `WriteProcessMemory`, `CreateRemoteThread` on
  `LoadLibraryW`): the standard way to load a module into a program that has
  no plugin system, and also what malware does;
- downloads files over HTTPS (WinHTTP) and replaces itself (the signed
  auto-update);
- had no version information or manifest;
- got a new hash with every build (PE timestamp), so every release was a
  new, never-seen file.

StarBreak has no plugin mechanism, so the module cannot be loaded "the way the
game loads plugins". Placing a proxy DLL in the game folder would change the
installed game and is the same kind of trick.

## What changed (ships with the next Windows build)

- `native/client/windows/barsteak_version.rc`, `barsteak_launch.manifest`:
  version information (CompanyName BarSteak, product and file descriptions)
  for the launcher and the module, and an `asInvoker` manifest for the
  launcher.
- `build.sh`: `-Wl,--no-insert-timestamp`. An unchanged source now builds to
  a byte-identical file (checked: two builds, same SHA-256), so the updater
  does not ship a "new" launcher each release, and a whitelisted file stays
  whitelisted.
- `installer/install.ps1`: a missing or blocked launcher or module (unzipped
  package, the install folder, or `Start-Process` refused) now prints what
  happened and how to restore just that file, instead of failing on
  `Copy-Item`. `installer/README.txt` has the same steps.

Nothing here hides from or evades antivirus. The lasting fix is a **code
signing certificate** (for example Azure Trusted Signing, or SignPath's free
plan for open-source projects): signed files build reputation under the
publisher instead of per file. That is the user's decision (cost, identity
verification).

## Microsoft false-positive submission (the user submits it)

1. Open https://www.microsoft.com/en-us/wdsi/filesubmission and sign in with a
   Microsoft account (choose **Software developer** to be able to follow the
   result).
2. Product: **Microsoft Defender Antivirus (Windows 10/11)**.
3. Upload `BarSteakLaunch.exe` from the package the player used (SHA-256
   above). Submit `app\barsteak_client.dll` as a second submission if it is
   ever flagged too.
4. "What do you believe this file is?": **Incorrectly detected as malware/malicious**.
5. Detection name: the one shown in the player's Protection history.
6. Additional information, paste:

> BarSteakLaunch.exe is the launcher of BarSteak, a free fan-made add-on for the
> game StarBreak (Steam app 420790) that adds a singleplayer mode and a
> community multiplayer server. Steam starts it through the game's Launch
> Options. It starts the unmodified game executable (mvmmoclient.exe), loads the
> BarSteak module barsteak_client.dll into that process with LoadLibraryW (the
> game has no plugin system), and starts a local game server for singleplayer.
> It also downloads updates for itself from the BarSteak server; every update
> is signed (Ed25519) and verified before use. It installs per user to
> %LOCALAPPDATA%\BarSteak without administrator rights and never modifies the
> game's files. The file was quarantined on a player's PC immediately after the
> download was unzipped (the installer then could not start it, and the file was
> gone on the next run). No other security product flags it. Package version
> 2026.11.10.1527; SHA-256 15E459F4BBC8733004CC35A2F411CDEE6AD622B4DFE8D632D9BA08200B312D03.

Microsoft usually answers within a few days; when a detection is removed, the
fix reaches players with the next signature update (or `Update-MpSignature`).

## Player steps (allow just this file)

Leave Windows Security and real-time protection on.

1. Open **Windows Security** > **Virus & threat protection** > **Protection history**.
2. Click the entry that names `BarSteakLaunch.exe`.
3. Choose **Actions** > **Allow on device** (or **Restore** if it says quarantined).
4. If the file is no longer in the unzipped folder, unzip the BarSteak ZIP again.
5. Run `INSTALL.cmd` again.

If Windows shows "Windows protected your PC" (SmartScreen) when starting it,
click **More info** > **Run anyway**: that is the warning for unsigned
programs, not a detection.
