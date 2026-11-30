# BarSteak client updates (2026-11-10)

USER-REQUESTED (2026-11-10): "Can we just make it so that the server updates
their clients?" Players' Mac and Windows launchers now fetch signed client
updates from our Oracle server at every start. After one manual install of a
package that has the updater (Mac DMG from 2026.11.10, Windows ZIP from
2026.11.10 with `app\` in it), new client builds reach players without
anyone sending installers.

## Final packages (2026-11-10)

| | Package | Version | Update serial |
| --- | --- | --- | --- |
| Mac | `builds/mac-installer/BarSteak-Mac.dmg` | 2026.11.10.1420 | 20261110192037 |
| Windows | `builds/windows-client/BarSteak-Windows-20261110.zip` | 2026.11.10.1433 | 20261110193335 |

Both are full builds with the Singleplayer server exported from the current
game (14:21 Mac, 14:33 Windows), the reserved address 193.122.239.245
everywhere (the old address only in the MULTIPLAYER migration), and save
backups. Their signed releases are in `builds/client-update/release`;
`research/tools/client_update/publish.sh` publishes both. The Mac module has
the key master window (tested in the real client by the key master session);
the Windows module carries its untested port gated off
(`BARSTEAK_KEYMASTER_WINDOW`), so the server keeps the chat menu there.
Tested on these exact builds: Mac update test 24/24, Singleplayer gear test
15/15, Windows offline checks (hooks, symbols, manifest, addresses), and the
Windows VM update test **20/20** (14:48-14:53, the VM's real StarBreak with
stock textures; the module loaded on all 8 starts): an old `barsteak.ini`
moved to the new address with the player's own setting kept, update before
the game, launcher self-update, damaged file and forged manifest rejected,
rollback with the previous version started at once, 60 MB downloaded during
the game, the Singleplayer save untouched by every update and backed up
before each swap, offline start, uninstall keeping the save. VM cleaned up
and suspended; its own BarSteak install (1408) untouched.

Players who installed an earlier updater build from today (Mac up to
2026.11.10.1325, Windows 1248-1304) look for updates at 150.136.45.125: the
VM answers on both addresses (the reserved one added alongside), so they
update too, and their MULTIPLAYER address is moved to the new one by the
update. Builds without the updater (Mac 2026.11.09.2128, Windows zips of
2026-11-09 and the 09:51 one) need this manual install.

## Faster, smaller, announced Mac updates (2026-11-13)

USER-APPROVED 2026-11-12 ("Yes, all fixes"), after players (oaqron among
them) reported not getting the Mac update. Cause: every Mac release was a
~480 MB download (the Singleplayer server changes each time), over the 48 MB
pre-start limit, so it downloaded in the background without a word and was
only used at the next start; the server sent it at ~1-2.7 MB/s per
connection, so that took about 8 minutes.

1. **Server TCP: BBR** (`research/tools/oracle/90-barsteak-tcp.conf`, with
   `barsteak-bbr.conf` loading the module at boot; installed on the VM
   2026-11-13 04:1x UTC without restarting anything, and by `deploy.sh`
   whenever it differs). One update download from this Mac: **1.1-2.7 MB/s
   before** (cubic, about 2% loss on the path, cwnd 26, RTT 16 ms; four
   parallel downloads got 4.2 MB/s together) and **17-20 MB/s after** (HTTP;
   16.8 MB/s HTTPS). A 480 MB release now takes about 30 s here.
2. **The Mac launcher tells the player** (Notification Center, from
   `barsteak-update`): when an update is too large to fetch before the game,
   "Downloading BarSteak update <version> (<N> MB) in the background. Keep
   playing: it is used the next time you start StarBreak."; when the
   background download has installed it, "BarSteak update <version> is
   ready. Start StarBreak again to use it." The start-time message does not
   wait for `osascript`. Every message is also written to `update.log`
   (`notify: ...`); `BARSTEAK_NOTIFY=0` keeps it to the log (the tests).
   The helper is a launcher file, so it replaces itself with the first
   release that carries it; players see the messages from the update after
   that. Windows has no equivalent yet (its download pauses with the game,
   and a message there needs a tray icon tested in the VM).
3. **Smaller Mac releases.** The ad-hoc bundle signature of
   `BarSteak Server.app` sealed the data file and the library, so the 177 MB
   program changed with every release. The installer build
   (`research/tools/mac_installer/build.sh`) now takes the export apart into
   `versions/<serial>/server/`: `BarSteak Server` (signed on its own, ad hoc,
   identifier `io.barsteak.singleplayer-server`), `BarSteak Server.pck`
   beside it (Godot opens the pack named after the program; 4.7 export
   templates refuse `--main-pack`) and the library framework (Godot also
   looks beside the program). Same `user://` folder, same saves, no Dock icon,
   ready in 2-5 s on Intel and Apple silicon. The 14:01 and 17:48 exports
   give byte-identical programs this way, so from the release after
   2026.11.12.2320 a Mac update is the pack and library (~292 MB) plus small
   files instead of ~480 MB. (2320 itself still downloads the program once:
   470 MB.) `launch.sh` falls back to `BarSteak Server.app` for older
   versions. The Windows server still embeds its pack (`embed_pck=true`,
   ~400 MB per release).

Packages built 2026-11-12 23:20 local (game/bin from MapWork: the SC
three-door rooms, no Derelict): **Mac 2026.11.12.2320 (serial
20261113042021)**, DMG 333 MB, update test **30/30** (the new checks: server
as plain files, the server starts from `server/`, the three messages) and
Singleplayer gear test **PASS** (15 checks: save outside the program, kept
across the update, a reinstall and an uninstall);
**Windows 2026.11.12.2321 (serial 20261113042109)**, offline checks 29 hooks
/ 100 symbols, not run on Windows. Over the live 1748 / 1754 they download
470 MB (Mac) and 405 MB (Windows). **Published 2026-11-13 ~04:27 UTC with the
owner's OK ("Publish both")**: both manifests live on both addresses and the
old one, signatures accepted by the players' verifier.

**Mac 2026.11.13.2113 (serial 20261114021316) and Windows 2026.11.13.2111
(serial 20261114021115)**, published 2026-11-14 ~02:20 UTC (main session; the
user: "publish the update as soon as it's ready"; the Toaster gear-reset fix
is in the new client modules). Built from the deploy-snap7 snapshot (the
code live on the server since 01:14 UTC), not the checkout, with MapWork's
batch-20 libraries (no `fullrun_derelict.cpp`; sha256 starts Mac debug
a72e4471368af133, Windows debug 5f292deac6c054b7). The snapshot's Mac build
had gained a Derelict art add-on (`client-addons/derelict_surfaces`); it was
turned off for this build (`BARSTEAK_DERELICT_ART=1` in the snapshot copy
only), so neither manifest names anything Derelict. Mac update test 30/30;
Windows offline checks 29 hooks / 100 symbols. Over 0106 / 0109 players
download 340 MB (Mac: pack 328 MB + library 10.5 MB; the 177 MB program is
unchanged, as planned) and 452 MB (Windows: the pack-embedded server exe).
Both manifests verified on all four addresses (both sslip.io names, both IPs).

**Mac 2026.11.13.2131 (serial 20261114023107) and Windows 2026.11.13.2132
(serial 20261114023234)**, published 2026-11-14 ~02:40 UTC (main session,
pre-approved): the Toaster's Ember/Amethyst tiers, range and instant kick
sound in the client modules, matching the server deployed from the
deploy-snap8 snapshot (21:28 EST). Same method: built in the snapshot with
MapWork's batch-21 libraries (no Derelict map code; Mac debug
616420a7f5b62f4f, Windows debug ff2fc895ba28a827), Derelict art off (now the
project's default). Mac update test 30/30; Windows offline checks 32 hooks /
100 symbols. Over 2113 / 2111 players download 341 MB (Mac) and 453 MB
(Windows); DMG 377 MB, zip 353 MB. Verified on all four addresses.

**Mac 2026.11.13.2245 (serial 20261114034542) and Windows 2026.11.13.2246
(serial 20261114034658)**, published 2026-11-14 ~03:50 UTC (main session,
pre-approved): the Singleplayer bay-swap crash fix ("Can not clear property
35"), the 1:1 Toaster in the storage bay and /toaster items, and the drawn
Ember/Amethyst Kick and Star art (toaster_tier2/3.m0.0.png). Built in the
deploy-snap9 snapshot (21:42 EST) with MapWork's batch-22 no-Derelict
libraries (Mac debug 2eae108deb20732f, Windows debug 8aa364f930935046; the
Mac library's code matches by `otool -t`), Derelict art off. Both packages
carry the same add-on overlay (678 sprites, 29 clips with the kick2/star2/
kick3/star3 amendments; overlay.png 85f50161a49b2c09, overlay.bpb
08102fb6987d3be9), equal to an independent rebuild from snap9;
verify_addon_overlay.py passed. Mac update test 30/30; Windows offline
checks 32 hooks / 100 symbols. The Mac Singleplayer program is unchanged
(c05ffa325a065920). Over 2131 / 2132 players download 358 MB (Mac) and
475 MB (Windows); DMG 377 MB. Verified on all four addresses.

**Mac 2026.11.14.0312 (serial 20261114081243) and Windows 2026.11.14.0313
(serial 20261114081338)**, published 2026-11-14 ~08:20 UTC (main session,
pre-approved): Singleplayer gets what went live on the server at 07:32 UTC
(deploy-snap15): the Vanquished boss portal opens Elite Vanquished
(evq_run), EGY /set turrets up to 9 20 19 9, the Toaster's typed-only Kick
modifiers, Extra Hit/Leech with the delayed second number, no interacting
while the Star is active, and /roomlock. Libraries: MapWork's batch 23 from
deploy-snap15/native (source tree hash matches the batch's MANIFEST), no
Derelict; Windows debug feb8405c110fc24c in the package, Mac debug
bb12ca4ce3adab59 matched by `otool -t`. game/ checked against snap15: both
staged copies equal snap15/game but for the documented project.godot edits
and files Godot generated (.uid, .import); in both exported packs every file
stored as is equals snap15's (Mac 2319, Windows 2338, none different) and all
241 scripts are in them. Same add-on overlay as 2245/2246. Mac update test
30/30; Windows offline checks 32 hooks / 100 symbols. Over 2245 / 2246
players download 356 MB (Mac) and 473 MB (Windows). Verified on all four
addresses. snap15's own game/bin was restored afterwards.

**Mac 2026.11.14.1308 (serial 20261114180858) and Windows 2026.11.14.1310
(serial 20261114181001)**, published 2026-11-14 ~18:15 UTC (main session,
pre-approved; replaces the held, never-published snap16 builds 1215/1216):
from deploy-snap17. Round 20 (the server marks extra-hit numbers
`barsteak.ownhit`, the modules draw them as the viewer's own hit), round 21
(the module shows the extra-hit number together with the kick's own, from the
server's `extrahit` / `noextra` controls), and every Toaster Star lasts the
stock 3 s (tier_range.h). Libraries: batch 23 again (snap17 native/src tree
hash = the batch's), no Derelict. Client modules: Mac
libbarsteak-client.dylib 55ee58a05ebc50cc, Windows barsteak_client.dll
bb0e360b81449d6b. Both embed their build time (`__DATE__ __TIME__`), so their
hashes differ from any other build of the same source. Rebuilt from
snap17/native/client with the same time stamp, the DLL comes out
byte-identical (at the packaged image base) and the dylib has identical code
(`otool -t`). game/ checked against snap17 the same way as 0312/0313 (Mac
2319, Windows 2338 stored files identical; 241 scripts, none missing). Same
add-on overlay. Mac update test 30/30; Windows offline checks 33 hooks / 100
symbols. Over 0312 / 0313 players download 345 MB (Mac) and 465 MB (Windows).
Verified on all four addresses.

**Mac 2026.11.14.1357 (serial 20261114185742) and Windows 2026.11.14.1358
(serial 20261114185848)**, published 2026-11-14 ~19:05 UTC (main session,
pre-approved): from deploy-snap18. Round 22, the combo air-jump refill (Mac
hook "combojumps" on KickAction::update 0x1000475c0, Windows "kickUpdate"
0x5859e0). Libraries: batch 23 again, no Derelict. Client modules: Mac
c5b19d4b09bb94b2, Windows 935988e3805bda3a; rebuilt from snap18/native/client
with the packaged time stamp, the DLL comes out byte-identical (built at the
packaged image base and under its own file name, which goes into the export
table) and the dylib has identical code. game/ checked against snap18 as
before (2319 / 2338 stored files identical, 241 scripts). Same overlay. Mac
update test 30/30; Windows offline checks 34 hooks / 100 symbols. Over 1308 /
1310 players download 345 MB (Mac) and 465 MB (Windows). Verified on all four
addresses.

**Mac 2026.11.14.1845 (serial 20261114234554) and Windows 2026.11.14.1846
(serial 20261114234650)**, published 2026-11-14 ~23:50 UTC (main session,
pre-approved): from deploy-snap20. Toaster rounds 23-25 (late extra hit drawn
once, Leech heals, Toaster perf chest, stat cards on Toaster items, Boosters on
the Toaster), the Duskwing/looped-anim clear fix, the relog save fix, server
frame performance work, room hosts (inactive in Singleplayer). Libraries:
MapWork's batch 24 from deploy-snap20/native (tree hash 4b4a31756bbd189a and
all 170 per-file hashes match the batch's lists), no Derelict; Windows debug
c2e3d77483344b26 in the package, Mac debug 876e0f4eb62a2f24 matched by
`otool -t`. Client modules from snap20/native/client: Mac 7c5fbb922d18947b,
Windows 8350de95685011db (DLL byte-identical to a rebuild with the packaged
time stamp; dylib code identical). game/ checked against snap20 (2319 / 2338
stored files identical, 242 scripts, none missing). Same overlay. Mac update
test 30/30; Windows offline checks 38 hooks / 100 symbols. Over 1357 / 1358
players download 356 MB (Mac) and 473 MB (Windows). Verified on all four
addresses.

**Mac 2026.11.15.1545 (serial 20261115204559)**, published 2026-11-15 ~20:50
UTC (main session; the user: "Publish Mac update", after choosing to ship the
Derelict's art to Mac players, which ends the earlier "Derelict stays out of
player packages" rule for Mac). Built in deploy-snap24, the code live on the
server since 20:25 UTC (the Derelict and admin /roomlock), with
`BARSTEAK_DERELICT_ART=1`: the manifest names 113 Derelict files
(client-addons/derelict_surfaces). The Singleplayer libraries were rebuilt
locally from snap24/native (universal, debug sha256 97a57ecf39161503, release
c31ef15131c7c4f9; Derelict included; the packaged debug framework's code
matches by `otool -t` on both architectures), replacing MapWork's batch 24,
which predated the lag work's native changes. SBPE is the pinned Nov 9 build
(b6fc8430...), not the local SBPE with the Ironclad swap. The snapshot also
needed builds/minimal-textures-stock-source and
builds/starbreak-minimal-textures-v11-* for the overlay check. Mac update test
30/30. DMG 400 MB. Verified on all four addresses; a Derelict file downloads.
Windows was not updated: its module has no Derelict draw path yet.

**Mac 2026.11.15.1737 (serial 20261115223756) and Windows 2026.11.15.1736
(serial 20261115223640)**, published 2026-11-15 ~22:45 UTC (main session; the
user: "make the new windows versions and mac versions with all the new
textures"). Built in deploy-snap26, the code live on the server since 22:33
UTC: the consolidated Derelict (ChatGPT's combat and wall work, the gate-sized
animated portal `derelictportal`, the mission card with its `gatedesc`
description, the sealed press and Unknown-key refund), the live boss and
midboss drops, and Avella as an admin. Mac: `BARSTEAK_DERELICT_ART=1` (138
Derelict manifest entries); the overlay has 691 sprites and 30 clips; the
module comes from native/client/retail_menu.cpp (16:49, the gate
description). Its description insert was checked in the user's own client
(log: "Gate description for The Derelict: added", then a /map derelict trip,
no crash). Singleplayer libraries were rebuilt locally from snap26/native and
match by `otool -t` on both architectures; SBPE is the pinned b6fc8430...
build. Mac update test 30/30. Windows: the same overlay (the portal clip and
card, not the description or the rooms' art); its server was exported by
build_server.sh from snap26 (the known `res://net/web_host` export message,
as on 11-13); offline checks 38 hooks / 100 symbols. Both verified on all four
addresses. Web: no Derelict art yet (a web session is working on it).

**Windows 2026.11.15.2255 (serial 20261116035502), Windows 2026.11.15.2358
(serial 20261116045801) and Mac 2026.11.15.2354 (serial 20261116045412)**,
published 2026-11-16 ~04:45-05:20 UTC (main session; the user: "Push/deploy
everything when it is done", then "Ship now", "redeploy the server WITH the new
windows build"). Server deploy-snap31 live 04:46:34 UTC (Derelict hitbox fit,
locked doors, wall decor slots, stage-10 fire rates and Bulwark-only solidity;
the Toaster old-client refusal; BARSTEAK_DERELICT_PORTAL=1,
BARSTEAK_DERELICT_TRAP_ART=0).
- Windows 2255: the Windows module's first Derelict draw path
  (`barsteak_client.cpp`, web-art session) and the 165-image derelict_surfaces
  pack, plus the Toaster session's add-on report (`addon-state=`). Offline and
  draw checks passed; not run on real Windows. Every image matched the server
  pack by SHA-256.
- 2255 broke Windows SBPE: SBPE's `hook_textureCallback` (remote.py line 139)
  splits each XDL_LoadTextureFile name as `name.split('/')[1].split('.', 1)`,
  and the Derelict token had no `/`, so a PyPy IndexError dialog showed once
  per image (USER-REPORTED, screenshot). 2358 names it
  `barsteak/derelict.surface`, which that function skips (simulated). Same
  pack, published within ~25 min.
- Every 2255 client reported `addon-state=late`: players starting through
  SBPE's loader get barsteak_init after the game read dataVersion and `base`,
  so the overlay (Superior implant art such as ultrites, Toaster clips,
  `derelictportal`) never merges on Windows. Steam launch options
  (BarSteakLaunch.exe, suspended start) are early enough. A run-time merge
  for SBPE starts is being designed; nothing shipped for it.
- Mac 2354: built from deploy-snap31 (`BARSTEAK_DERELICT_ART=1`, pinned SBPE),
  release library rebuilt from snap31/native; packaged library matches by
  `otool -t` on both architectures. The update test needs
  `BARSTEAK_UPDATE_KEY` when run in a snapshot (it signs N+1.. with
  make_release.sh, whose default key path is inside the checkout): without it
  23 checks fail; with it 30/30.
- All three verified on all four addresses.

**Mac 2026.11.17.1525 (serial 20261117202549)**, published 2026-11-17 ~20:50
UTC (main session; the user: "Deploy what is done so far please", then
"deploy without the checks"). It follows Windows 2026.11.16.2042 (serial
20261117014250) and Mac 2026.11.16.2323 (serial 20261117042335).
- Built from deploy-snap43, which has been live on the server since 20:24:07 UTC.
  It holds only verified work: Wildfire mid-Blast press gate (BlastGate),
  repeat modifiers one line per roll (save-load split), faction-key portals
  (FactionPortal, Gemini textures), Cathedral hosts at 20 Hz, and the
  headless-server sound/art skip. Per-room host parts (perf phase 2), the
  web-buffer fix, the shared boss guard and the package trim were held back.
- The client change: the add-on overlay grows to 2048x2048 with the
  `factionportal` clip. The packaged library matches deploy-snap43's on both
  architectures (`otool -t`). Update test 32/32 with `BARSTEAK_UPDATE_KEY`.
  The server suites were skipped at the user's request.
- Verified on all four addresses.
- **Windows 2026.11.17.1527 (serial 20261117202705)**, published ~21:00 UTC.
  The faction-portal session built it in `builds/windows-faction-stage`: 2042
  plus `barsteak_client.dll` rebuilt from snap43 (adds the Toaster
  finisher-leech module change), `VERSION`, and the 2048x2048 overlay with
  `factionportal`. The other 169 files are byte-identical to 2042. All offline
  Windows checks passed (symbols/hooks, overlay, late SBPE add-on, Derelict
  draw incl. the SBPE name rule). It was not run on a Windows VM. Verified on
  all four addresses.

**Mac 2026.11.17.2023 (serial 20261118012344)**, published 2026-11-18 ~01:45
UTC (main session; the user: "Yes, publish it"). Built from deploy-snap44,
live on the server since 01:22:09 UTC. That snapshot added: Cathedral runs
split over up to 4 room hosts, 20 Hz for most missions, faster room builds,
10 room hosts on the 8-OCPU VM, the web-buffer fix, the shared boss guard, and
the server package trim. The singleplayer server `.pck` is 139 MB (was 359 MB),
and the installer is 210 MB (was 418 MB). The packaged library matches
snap44's (`otool -t`, both architectures). Update test 32/32. The server suites
were skipped at the user's request. Verified on all four addresses. Windows
is unchanged (no client-side change in this batch).

## How it works

```
publish (this Mac)                     Oracle VM (Caddy, port 443 and 80)        player
mac_installer/build.sh  ─┐             /srv/barsteak/update/                    launcher at every start:
windows/build.sh        ─┼─ release ─► files/<sha256>         ◄── GET manifest ── 1. manifest + signature (≤ 6 s)
  make_release.sh (sign) │  publish.sh  mac -> mac.<serial>/       (no-cache)      2. verify Ed25519, serial
                         │              windows -> windows.<serial>/               3. download changed files,
signing key stays here ──┘                                                            check SHA-256 + size
                                                                                   4. assemble versions/<serial>,
                                                                                      check every file again
                                                                                   5. swap: rewrite update/state
                                                                                   6. start the game; watch it
```

- **Server side.** Static files behind the Caddy that already serves wss
  for the web bridge: `https://193-122-239-245.sslip.io/update/` and
  `http://193.122.239.245/update/` (the reserved address; ports 443 and 80
  were already open, so no
  Oracle network change was needed). `research/tools/oracle/Caddyfile` adds
  the route; `deploy.sh` installs it like before, and `publish.sh` does too.
  The transport is not trusted (plain HTTP is fine): only the signature is.
- **Signing.** Ed25519. The private key is
  `builds/client-update/signing-key.pem` (mode 600, git-ignored, made by
  `research/tools/client_update/keygen.sh`); it never leaves this Mac. The
  public key is compiled into the Mac helper and the Windows launcher
  (`native/client/updater/update_key.h`, key id `5d6e6d4065b543d8`).
  **Back the key up** (e.g. a password manager): without it no update can be
  published, and a new key means a new manual install for every player.
- **Verifier.** `native/client/updater/bs_crypto.h`: SHA-256, SHA-512 and
  TweetNaCl-style Ed25519 verification, no dependencies, with the curve
  constants derived at start-up (they match TweetNaCl's) and RFC 8032's
  canonical-S check. `research/tools/client_update/test_crypto.sh` checks it
  against OpenSSL 3: 300 fresh keys and signatures verified, 901 tampered
  signatures, messages and keys rejected, a non-canonical S rejected, RFC 8032
  test 1.
- **Update logic.** `native/client/updater/bs_update.h`, shared by both
  platforms: manifest parsing (strict relative paths, no links), state,
  downloads (resumable with HTTP ranges, size-capped), assembly, swap,
  rollback, launcher self-update, cleanup. HTTP is the system's own: libcurl
  on the Mac (`/usr/lib/libcurl.4.dylib`), WinHTTP on Windows.

### Manifest

`<base>/<platform>/manifest`, signed byte for byte by
`<base>/<platform>/manifest.sig` (hex):

```
barsteak-update 1
platform mac
serial 20261110173838              <- UTC yyyymmddHHMMSS, larger is newer
version 2026.11.10.1238
url https://193-122-239-245.sslip.io/update/
url http://193.122.239.245/update/
file <sha256> <size> <644|755> server/BarSteak Server   <- before 2026-11-13: BarSteak Server.app/...
file ... launch.sh
file ... libbarsteak-client.dylib
boot <sha256> <size> 755 BarSteak Steam Launch.command
boot ... barsteak-update
```

`file` lines make up `versions/<serial>/`; `boot` lines are the launcher
files in the install root. Contents are served by hash from `files/`.

### On the player's machine

| | Mac `~/Library/Application Support/BarSteak` | Windows `%LOCALAPPDATA%\BarSteak` |
| --- | --- | --- |
| Launcher Steam starts (boot) | `BarSteak Steam Launch.command` (bash) + `barsteak-update` (universal, macOS 10.13+) | `BarSteakLaunch.exe` |
| One version | `versions/<serial>/`: `launch.sh`, `libbarsteak-client.dylib`, `server/` (the Singleplayer server's program, `BarSteak Server.pck` and library framework; `BarSteak Server.app` before 2026-11-13), `VERSION` | `versions\<serial>\`: `BarSteakLaunch.exe` (launch logic), `barsteak_client.dll`, `server\`, `VERSION` |
| State | `update/state`: `current`, `previous`, `trial`, `highest`, `bad`, `urls` | same |
| Progress (2026-11-16) | `update/progress` while an update downloads or installs: `version`, `serial`, `phase` (`downloading`/`installing`), `done`, `total` (bytes), `updated` (Unix s, renewed about once a second); removed when the fetch ends | same |
| Settings | `steam-launch.conf` / `steam-launch.local.conf`: `BARSTEAK_UPDATE=0`, `BARSTEAK_UPDATE_URL=`, `BARSTEAK_UPDATE_URL_ONLY=1` | `barsteak.ini`: `update=0`, `update_url=`, `update_url_only=1` |
| Log | `update/update.log` | `launcher.log` (`[update]` lines) |

Settings, saves and logs stay in the root, outside the versions. The Windows
DLL finds `barsteak.ini` in the root (`BARSTEAK_ROOT`, else `..\..\`).

### A start, step by step

1. **Check** (both): fetch the manifest and signature from the configured
   URL, then the URLs the newest installed manifest listed, then the
   built-in two. 3 s to connect, 6 s for all attempts. No server (offline,
   down, 404, bad certificate): the installed version starts at once (under
   1 s on the Mac test when the connection is refused).
2. **Accept** only a manifest with a valid signature from the built-in key,
   for this platform, with a serial above `current`, not below `highest`
   (no replay of older releases) and not in `bad`.
3. **Download** the files no installed version already has (by hash), into
   `update/cache/`, each checked against the manifest's size and SHA-256. A
   bad file is deleted and the update abandoned (`REJECTED` in the log); the
   installed version starts. Up to 48 MB (or 60 s) is fetched before the
   game starts; a larger download (a new Singleplayer server, ~280-400 MB)
   continues in the background (Mac: a detached `barsteak-update fetch`;
   Windows: a thread in `BarSteakLaunch.exe` while the game runs, paused when
   the game exits and resumed next time with an HTTP range) and is used from
   the next start.
4. **Assemble** `versions/<serial>.partial/` from the cache and hard links
   to identical files of the installed version, hash every file again, then
   rename it to `versions/<serial>/`.
5. **Swap**: `update/state` is rewritten (temporary file + rename), with
   `current=<new>`, `previous=<old>`, `trial=<new>`. This single rename is
   the switch; a crash before it leaves the old version current.
6. **Launcher files** (`boot`): each changed one is downloaded, checked, and
   for programs self-tested before it replaces the old one: the new helper
   or `BarSteakLaunch.exe` must run `--self-test` (which checks its own
   SHA-256 and Ed25519 against known answers) and report the same key id;
   a bash script must pass `bash -n`. The Mac renames over the old file; a
   running Windows `.exe` is first renamed to `BarSteakLaunch.old.exe`
   (deleted at the next start).
7. **Trial and rollback.** A new version is on trial until it has started
   the game once:
   - Mac: a detached watcher follows the game's PID (the bootstrap and
     `launch.sh` `exec` into the game). Alive after 15 s: kept. Gone sooner:
     `fail` → `current=previous`, the serial goes to `bad` (never installed
     again), and a notification asks the player to start again. A launch
     that ran the game without BarSteak (unknown StarBreak build) leaves the
     trial open.
   - Windows: the bootstrap starts `versions\<serial>\BarSteakLaunch.exe`
     (a launch where that launcher deliberately does not start the game,
     e.g. the player chose Steam's verify for the original textures, writes
     `skipped <reason>` and leaves the trial alone)
     and reads its progress file (`started`, `module <barsteak_init result>`
     or `module error`, `exit <code> <seconds>`). Module running for 15 s:
     kept. The version's launcher exited before starting the game: rolled
     back **and the previous version started at once**. Module failed to
     load, or the game crashed (exception code) within 15 s: rolled back
     for the next start. `module -1` (unsupported StarBreak build) leaves
     the trial open.
8. **Cleanup**: versions other than current and previous, unfinished
   folders, and cached files no pending release needs.

### The title screen's version line (2026-11-16)

Asked by the owner for Windows players ("shows if a new version is
installing and the current version"); the Mac module has the same line.
Bottom left of the title menu, just above the game's own `1.14.6 (OpenGL)`
label, TenbyFive 14, grey; a child of the title menu only, so it never
appears over a game or its HUD and never blocks a button:

| When | Line |
| --- | --- |
| Normally | `BarSteak 2026.11.16.2001` |
| A download is under way (fresh `update/progress`, newer serial) | `BarSteak 2026.11.16.2001 - Downloading update 2026.11.16.2100: 45%` |
| The new version is being assembled and checked | `BarSteak 2026.11.16.2001 - Installing update 2026.11.16.2100 ...` |
| `update/state` `current` is newer than the running version | `BarSteak 2026.11.16.2001 - Update 2026.11.16.2100 ready: restart StarBreak to install` |

`native/client/update_status.h` (shared): the module finds its own folder
(`versions/<serial>/`, so its serial and `VERSION`) and reads only local
files, at most once a second, from the title menu's update (Windows
`menu_update`; Mac: MainMenu's inherited `UIElement::update` vtable slot
0x1001eccd0). So it works for every start: Steam launcher, SBPE plugin
(`BarSteakLaunch.exe --update-only` writes the same file), Mac background
`barsteak-update fetch`. A progress file older than 45 s (the updater gives
up after a 30 s stall) is ignored. Developer builds outside `versions/`
show their `VERSION`, if any, and no update text. The percentage needs a
launcher with this updater: the first download after this release is still
fetched by the previous launcher, so it shows the version and then
"ready" without a percentage.

Checked: `update_status.h` against a stand-in install (8 cases);
`test_mac_updates.sh` watches `update/progress` count up during the 120 MB
background download (test server `.slow`) and vanish after the install; the
real Mac client (prepared test app, isolated data) with a stand-in
`versions/<serial>/` showed every state on its title screen (frame
captures); Windows `verify_offline.py`.

### What can update itself

Everything players run: the client module, the Singleplayer server, the
launch logic (`launch.sh`; the Windows version launcher), and the launchers
Steam starts (Mac bootstrap and helper, Windows bootstrap), plus the Mac
uninstall scripts and `VERSION`.

Still needs a manual install:

- a new signing key (lost or compromised key);
- a launcher that passes its self-test yet breaks before it can update
  again (the bootstrap and helper are kept small for that reason; the Windows
  bootstrap keeps `BarSteakLaunch.old.exe` until the next start);
- moving the install folder, or Steam launch options and the SBPE hook
  (their paths do not change with updates);
- Windows SBPE: the `plugins\barsteak.py` copied into the player's SBPE
  folder is not updated (it follows `update\state` to the current version
  and asks `BarSteakLaunch.exe --update-only` to fetch updates, so it should
  not need to change); SBPE launches pick up updates downloaded at the
  previous start.

## Singleplayer saves

USER-REQUESTED (2026-11-10): "make it so that the gear saves in singleplayer
for windows and mac, make it so that it saves it somewhere besides the game
itself, so that it can persist across updates".

Where they are (unchanged by this work, checked in every launcher):

| | Save | Written by |
| --- | --- | --- |
| Mac | `~/Library/Application Support/BarSteak/saves/server-profile.sav` | `launch.sh`: `--profile=$support/saves/server-profile.json` (the server writes the compact `.sav` beside it; an old `.json` is read once and migrated, `COMPACT_SAVES.md`) |
| Windows (Steam) | `%LOCALAPPDATA%\BarSteak\saves\server-profile.sav` | `BarSteakLaunch.exe` (`app_data_dir()\saves`; the version launcher gets the BarSteak folder from `BARSTEAK_ROOT`) |
| Windows (SBPE) | same file | `plugins\barsteak.py` (`home\saves`) |

That folder is the player's, beside the program but not part of it: the
program is in `versions/<serial>/`. Updates only add and remove version
folders, installers never write `saves/`, and uninstalling keeps it (the Mac
uninstaller deletes it only when the player chooses to). Packages since the
first manual install already used this path, so nothing has to be moved or
migrated. (The developer launcher in the project, `Play Original Client
Local.command`, keeps its own test save in `builds/starbreak-compat/client-data`;
not part of the packages, left as it is.)

The server saves the character (gear, stash, shells, currencies) at most a
second after a change the client reports, when the client disconnects, and
when the game exits (`--parent-pid`; `starbreak_server.cpp` `save_profile`).

Added: **a backup before every version swap.** The updater copies the plain
files in `saves/` to `saves/backups/before-<serial>/` (real copies; the last 5
kept), so a new server that misread a save could not lose it.

Tested (`research/tools/client_update/test_sp_gear_persistence.py`, Mac
package 2026.11.10.1325 in a stand-in home, its own exported Singleplayer
server started as `launch.sh` starts it, a synthetic native-protocol client
moving gear with MT18 ModifyInv and kit reports as the module does): 15 of 15
passed. An equipped item moved to the stash and another item equipped into
its slot were in the save after quitting the game and in the character after
relaunching; the updater installed N+1 without touching the save and backed
it up first; N+1's server loaded the same gear; gear changed on N+1 survived
reinstalling N; uninstalling kept the save byte for byte. Windows: the VM test now
also plants a save and checks it is unchanged by every update, backed up
before each swap, and kept by uninstall (the server code that writes it is
the same); NOT RUN YET, it runs with the final rebuild.

## Published since the final packages

Mac 2026.11.10.1506 (serial 20261110200628) and Windows 2026.11.10.1527
(serial 20261110202751) were published at about 20:33 UTC (15:33 local) on
2026-11-10, with the owner's OK (main session); a Windows 1527 client has
connected since.

## Next releases (held until the owner okays publishing)

Mac 2026.11.10.1638 was published at about 21:45 UTC with the owner's OK.
Windows 1607 is live too (published about 22:05 UTC with the owner's OK).
Next pair (held for the owner's OK):
**Windows 2026.11.10.1731 (serial 20261110223116)**: everything in 1607 plus
the scene-texture fix and the original textures (off by default,
`stock_textures=1`); offline checks 23 hooks / 82 symbols; **VM update test
20/20** (17:52; the first try lost its package download to PowerShell 5.1's
progress bar, now switched off in the test). And
Next Mac: **2026.11.10.1747 (serial 20261110224704)**, which supersedes 1725:
the scene-texture fix plus net-smoothness's reworked `disarm` (zeroes the
vid-less damage boxes 4000000+16n+k of dead enemies); update test 24/24,
SBPE checks 10/10. (1725, now superseded:)
Mac **2026.11.10.1725 (serial 20261110222521)**: the Windows session's
scene-texture fix in the module (sprites found by name in the pack's own
descriptor; the EGY boss backdrop with texture packs); over the live 1638
only the module and VERSION change; update test 24/24, SBPE checks 10/10;
not run in the real client (a StarBreak was open). Held for the owner's OK.
The matching Windows build waits: building it would replace the held Windows
1607 in `builds/client-update/release`, and its VM test needs the owner's
screen.
Previously next: **Mac 2026.11.10.1638 (serial 20261110213810)**: the client module with
net-smoothness's `disarm` fix (a dead enemy's damage stops when its art goes;
`BARSTEAK_SKIP_HOOKS=disarm` turns it off); over the live 1506 only the
module and VERSION change; update test 24/24, SBPE checks 10/10. And
**Windows 2026.11.10.1607** below (its VM test was cut off when VMware quit).
The Mac 1506 and Windows 1527 rows are live.

| | Version | Serial | What changes for players |
| --- | --- | --- | --- |
| Mac | 2026.11.10.1506 | 20261110200628 | SBPE for Mac offered by the installer (below), the Windows session's texture-pack port in the module |
| Windows | 2026.11.10.1607 | 20261110210713 | key master window enabled (it passed in the VM, the owner: "done, all good"); the Windows session's Defender false-positive work (version info and manifest in the exe and DLL, `--no-insert-timestamp` so an unchanged launcher stays byte-identical across releases, `install.ps1` help when Windows Security removes a file); supersedes 1527. Offline checks pass; VM update test **20/20** (17:43, after a Windows Update had restarted the VM and the owner logged it back in), including the new `install.ps1` install and uninstall |

USER-STATED 2026-11-10: "don't redeploy without asking me again".

## SBPE for Mac (2026-11-10)

USER-REQUESTED: "Can u make the mac installer install the proper version of
sbpe too for mac". USER-DECIDED: opt-in ("Only when chosen").

- **Which SBPE:** `sbpe-mac.dylib` of 2026-11-09 14:57 ("SBPE Mac 0.19
  gameplay", Windows-gameplay parity, the capture recorders removed), SHA-256
  `b6fc8430…ad9a87`: the build the owner's own Steam launch loads
  (`~/Downloads/SBPE-Mac-Windows-Parity`, `builds/starbreak-compat/steam-launch.conf`)
  and the one in the Mac installer session's clean share copy
  (`builds/mac-installer/share/stage`), whose `config.ini` is the owner's with
  the personal highlight lists emptied and the lab features off. `build.sh`
  takes it from there and refuses any other hash (`BARSTEAK_SBPE_SHA256` is
  the deliberate way to change it).
- **Emergency hold removed (2026-11-16).** USER-REQUESTED: "can u remove teh
  hold plugin completely, and make it removed from mac player if they have it
  installed", "the plugin that intentionally disconnects the player". The
  pinned build's source was recovered (rebuilt to `b6fc8430…` byte for byte;
  `builds/mac-installer/sbpe-src/SOURCE.txt`) and only the Emergency hold was
  taken out (`emergency-hold-removal.patch`: the reconnect lab
  `reconnect_lab.h` / `[plugin_reconnect_lab]`, the "Emergency hold" control
  `disconnect_hold` (F4), the loading panel's "Disconnect + hold" button, the
  multibox emergency command and capability). Now pinned: `b1a73a39…08fe72c`.
  The local SBPE's newer additions (Ironclad swap, swap probe) are not in it.
  The shipped `config.ini` has no lab section or `disconnect_hold` keys
  (`build.sh` refuses one that does). Players' own settings
  (`BarSteak/sbpe/config.ini`, or their own SBPE folder's) are cleaned by
  `launch.sh` at the first start of the new version, with a copy
  (`config.ini.before-hold-removal-<time>`); without its section the lab is
  off even in an older SBPE. Test: `test_mac_hold_removal.sh <payload N>
  <payload N+1>`. Published as Mac 2026.11.16.2045.
- **Loading controls removed too (2026-11-16, Mac 2026.11.16.2112).**
  USER-ANSWERED, asked whether F10 Connect should go: "Yes, remove it". On
  top of b1a73a39 (`loading-controls-removal.patch`,
  `sbpe-src/no-deliberate-disconnect`): the F8 Connection panel and every
  button on it, F9 Rush (it could reopen the connection: its own "one fresh
  connection" retry, and a manual world-ready hold always ended in a
  reconnect), F10 Connect (a forced reconnect during ordinary play), Preview,
  Cancel (also ended in a reconnect), arming, the hold-release reconnect, the
  probe's reconnect hook (`network_guard` no longer hands it over), and
  multibox Reconnect, Reconnect all and Apply to all (these called the same
  manual reconnect / armed Rush on every client) with their command channel.
  Kept: automatic recovery after a real loss or stall, multibox mirroring,
  Sync and Keep synced. Now pinned: `b59de71e…a2ee7c31`. `launch.sh` also
  removes `[plugin_loading_probe]` and multibox `apply_to_all` from players'
  configs (copy `config.ini.before-disconnect-removal-<time>`); without the
  section SBPE installs none of the probe's hooks. `test_mac_hold_removal.sh`
  covers both removals (18/18 from 2026.11.13.0106 and from 2045).
- **Multibox removed (2026-11-16, Mac 2026.11.16.2127).** USER-REQUESTED:
  the owner still saw the multibox panel ("I want it gone asap"), then "Yes,
  remove it". On top of b59de71e (`multibox-removal.patch`,
  `sbpe-src/no-multibox`): `multibox.h` deleted (the Clients list, the
  Multibox panel with Sync, ON/OFF and Keep synced, mirrored input, its UDP
  socket, `[plugin_multibox]`). App Nap protection (`[native]
  prevent_app_nap`), which ran in multibox's first-frame setup for every
  client, moved into `sbpe.c` unchanged. Now pinned: `03478820…39fc89eb`.
  `launch.sh`: for BarSteak's SBPE the `[plugin_multibox]` section is
  removed; for a player's own, older SBPE that still has multibox (on by
  default there) it becomes `role = off`, `enabled = no` instead (no panel,
  no socket), since removing it would turn multibox back on.
- **Windows (checked 2026-11-16, unchanged):** BarSteak's Windows release
  ships no SBPE, and its `plugins\barsteak.py` has none of these. The
  owner's own Windows add-on (`~/Downloads/SBPE-Mac-Windows-Parity/windows-loading-port`,
  shipped to friends as "SBPE Emergency Hold for Windows" 2026.10.24) adds
  both Emergency hold and the loading controls (Rush/Boss holds, room
  preview, "Resume / reconnect"); Windows players who installed it still
  have them.
- **Licence:** ISC, "Copyright 2018 atomizer": use, copy, modify and
  distribute for any purpose, provided the copyright and permission notice
  appear in all copies. `LICENSE.txt` ships beside the dylib (and is copied
  into the player's `sbpe/` folder). The README credits the authors of the
  original Python plugins; it ships too.
- **Install:** the installer's question "Install SBPE for Mac too?" (Install
  SBPE / Use My SBPE Folder… / No SBPE; default Install) →
  `barsteak-setup.sh install --sbpe-bundled` writes `BARSTEAK_SBPE=bundled`
  to `steam-launch.conf` and remembers it for later installs.
- **Files:** the program in `versions/<serial>/sbpe/` (`sbpe-mac.dylib`,
  `config.ini` default, `LICENSE.txt`, `README.md`), so every release keeps
  it current. Its settings and logs (`SBPE_ROOT`) in `BarSteak/sbpe/`:
  `config.ini` copied there once, never overwritten.
- **Loading:** `launch.sh` adds it to `DYLD_INSERT_LIBRARIES` after
  BarSteak's module with `SBPE_ROOT` and `SDL_VIDEO_HIGHDPI_DISABLED=0`,
  exactly as the owner's setup and SBPE's own `START_GAME.sh` do. SBPE stays
  a separate library: nothing of it is in BarSteak's module; the Steam game
  is not modified.
- **Opt-in:** an update never switches it on; `BARSTEAK_SBPE=0` in
  `steam-launch.local.conf` turns it off; a player's own SBPE (installer's
  folder choice, or SBPE's own hooked `RUN.command`) takes precedence.
- **Uninstall:** removes the program (with `versions/`), keeps
  `BarSteak/sbpe/` (the player's SBPE settings) unless `--purge`; a player's
  own SBPE folder is only unhooked, as before.

Tested (`research/tools/client_update/test_mac_sbpe.sh`, Mac 2026.11.10.1506, serial 20261110200628, the next Mac release; update test 24/24 on it too;
stand-in home, stub game): 10/10. Without choosing, only BarSteak's module is
injected; the SBPE files ship in the version folder; `--sbpe-bundled` injects
`libbarsteak-client.dylib:sbpe-mac.dylib` with `SBPE_ROOT` = `BarSteak/sbpe`
seeded with the shipped `config.ini`; reinstalling keeps the choice and the
player's edited `config.ini`; `BARSTEAK_SBPE=0` turns it off; an own SBPE
folder wins; uninstall keeps the settings. Real client (`test_mac_sbpe.sh --real <test app>`, 15:15, the prepared
`BarSteak Retail Test.app` with its own settings folder, run alongside the
owner's open StarBreak at their word, `BARSTEAK_TEST_ALONGSIDE=1`): passed.
Both modules initialised (`[BarSteak] Title compatibility hooks ready`;
`sbpe-mac.log`: "Mac SBPE Windows gameplay parity (based on beta 0.19)",
"Configuration loaded, 11 native gameplay bindings", its network hooks
installed, no crash lines), the title was "Official / Singleplayer /
Multiplayer" (official PLAY kept; PLAY was not clicked, so no official
login), the game ran 20 s, and closed with the test. The owner's own game
was not touched.

## Publishing

1. Build: `research/tools/mac_installer/build.sh` and/or
   `native/client/windows/build.sh`. Each writes its package and the signed
   release of the same version into `builds/client-update/release/`
   (`make_release.sh` signs with OpenSSL, then checks the signature with
   OpenSSL and with the players' own verifier). The installers keep the
   manifest, so a fresh install reuses its own files on the first update.
2. Publish: `research/tools/client_update/publish.sh` (both platforms found
   in the release folder; `--platform mac|windows` for one). It uploads only
   the files the manifests name (never the key), copies new contents into
   `/srv/barsteak/update/files/` (checking each hash), then switches
   `mac` / `windows` to the new `<platform>.<serial>/` with one atomic
   symlink rename, keeps the last 3 releases per platform, deletes files no
   kept release names, installs the Caddyfile if it changed, and finally
   fetches the manifest over HTTPS and HTTP to confirm it is live.
3. Players get it at their next start (small changes) or the start after
   (when the Singleplayer server changed).

A manifest is published only after all its files are in place; a player who
reads a new manifest with an old signature (a moment during the switch)
rejects it and tries again next start.

Not to do: publish a release whose serial is lower than the current one
(clients ignore it); edit a manifest after signing (clients reject it).

## The server's address

USER-APPROVED (2026-11-10): "Yes, reserve an IP". The server's address is the
reserved Oracle public IP **193.122.239.245** (it stays with the account when
the instance is stopped or recreated; `research/tools/oracle/swap-ip.sh` and
ORACLE_HOSTING.md). The packages from the final rebuild carry it everywhere:
the updater's built-in URLs (`https://193-122-239-245.sslip.io/update/`,
`http://193.122.239.245/update/`), MULTIPLAYER (`193.122.239.245:2048`:
Mac `launch.sh` default and the `steam-launch.conf` the installer writes;
Windows `barsteak.ini` and the DLL's default). The Windows installer moves an
existing `barsteak.ini` that still names the old default (150.136.45.125:2048)
to the new address and leaves any other address alone; the Mac installer
rewrites `steam-launch.conf` on every install. The old ephemeral address is
in none of them: once released, it may belong to someone else, and clients
must only ever contact our server.

Clients look for updates, in order, at a URL from their settings, the `url`
lines of the newest manifest they installed, and the two built-in URLs. If
the address ever has to change again: publish a release whose `url` lines
include the new address while the old one still works (clients remember it at
their next start); MULTIPLAYER's address then needs a client update that
changes the defaults (and, on Windows, an ini migration like the one above).

## The web client

The browser client already updates whenever the web build is re-uploaded
(itch.io). Serving the web build from this same Caddy (like `/play/`) would
make each `deploy.sh` run update it with no separate upload; not built.

## Tests (2026-11-10)

### Mac (this Mac)

`research/tools/client_update/test_mac_updates.sh [payload]`: a stand-in
home, a local test server (`test_server.py`: byte ranges, a one-shot dropped
connection), a stub game that prints the module's start line (the real
Singleplayer server still starts with it). Releases N+1..N+4 are signed with
the real key and served only locally.

| Check | Result |
| --- | --- |
| Install N from the payload (`barsteak-setup.sh install`) | versions/N, update/state, manifest kept |
| Publish N+1 (new `launch.sh`, bootstrap and helper); next start | installed before the game, N+1's `launch.sh` ran, 2 files / 0.0 MB downloaded (server reused), bootstrap and helper replaced, watcher kept N+1 after 15 s |
| N+2 with one file altered on the server | `REJECTED launch.sh ... SHA-256 mismatch`; N+1 kept and started |
| N+2's manifest edited after signing | `REJECTED ... bad signature`; N+1 kept |
| N+3 whose `launch.sh` exits at once | installed, launch failed, rolled back to N+1 within a second, marked bad; next start: not reinstalled, N+1 starts |
| N+4 with a 120 MB file; the connection drops halfway | deferred to the background; partial kept; next start still deferred (60 MB left), background resumed with `206`; installed; the start after used N+4 and kept it |
| Old versions | only current and previous remain |
| Server offline | N+4 starts; updater done in < 1 s (the rest is `launch.sh`'s existing ≤ 6 s Singleplayer wait) |

With the real client (`test_mac_real_client.sh`, 13:28, no other StarBreak
running): the prepared `BarSteak Retail Test.app` started through the
installed bootstrap (as Steam does, own settings folder, official PLAY
hidden). N+1 was installed before the game opened, the game loaded N+1's
module (`[BarSteak] Title compatibility hooks ready`, `Native title menu:
Singleplayer / Multiplayer`), the Singleplayer server started from N+1 and
reported ready, the watcher kept N+1 after 15 s, and the game, server and
watcher all exited when the test closed the game.

Before the Caddyfile is deployed, the live URLs answer 502 (HTTPS, the
bridge) and 308 (HTTP) at once, so installed clients simply start.

### Windows (2026-11-10 13:16-13:19, the Windows 11 Arm test VM)

`research/tools/client_update/run_windows_vm_test.sh` (Mac side; the VM
agent from the Windows client session) ran `test_windows_updates.ps1` on
package 2026.11.10.1304 (serial 20261110180403): installed with
`install.ps1 -Dest %TEMP%\BarSteakUpdateTest -NoSteam` (the VM's own
BarSteak, Steam and SBPE untouched), the VM's real StarBreak started by the
bootstrap each time (official PLAY and Singleplayer off), test releases
from `prepare_windows_test.sh` served on the host-only network. **16 of 16
passed:**

| Check | Result |
| --- | --- |
| Install N | `versions\N`, state, manifest kept |
| N+1 (new launcher build as version and bootstrap) | installed before the game, `barsteak_init returned 1`, kept after 15 s; the running bootstrap renamed itself to `BarSteakLaunch.old.exe` and put the new one in place; only the small files downloaded |
| N+2 with a damaged file / a forged manifest | `REJECTED VERSION ... SHA-256 mismatch` / `REJECTED the manifest ... bad signature`; N+1 kept and started; the old bootstrap copy deleted at that start |
| N+3 whose launcher exits (3) at once | installed, failed, rolled back, **the previous version started in the same launch**; marked bad, not reinstalled at the next start |
| N+4 with 60 MB more | deferred, downloaded in the bootstrap's thread while the game ran, installed; used and kept at the next start |
| Old versions | removed (current + previous only) |
| Server offline | N+4 started (6 s including the test's 2 s) |
| `install.ps1 -Uninstall` | program files, `versions\` and `update\` removed |

Server side, without going live: the new Caddyfile passes `caddy validate`
on the VM's Caddy 2.6.2; `publish.sh --dest /tmp/...` (test mode: no sudo,
no Caddy) published five small signed releases on the VM: each switch was
one symlink rename, the last three were kept, and files no kept release
names were deleted (on the VM and in its upload cache). Removed afterwards.
Not yet run: a real `publish.sh` to `/srv/barsteak/update` (the main
session deploys).

**Mac and Windows 2026.11.18.1847 (serial 20261118234746)**, published 2026-11-18 ~23:55 UTC from snap48 (server live since 23:46:45 UTC). Admin names: full admins (not the owner) rose #FF8FB1 in chat and over the character; semi-admins keep normal names (USER-REQUESTED 2026-11-18, replacing the same day's orange #FF9B00 for all admins). Also carries the snap47 changes. Web runtime 21 (extension 1.21.0). Built with `research/tools/mac_installer/build.sh` and `native/client/windows/build.sh` (Windows offline verification passed). Released WITHOUT the update test suites or a real-client run, at the user's request ("do it quickly and redeploy, no test"). Live on all four addresses.

**Mac and Windows 2026.11.18.2047 (serial 20261119014721)**, published 2026-11-19 ~01:50 UTC from snap49. Disclosed, opt-out crash reporting (USER-REQUESTED 2026-11-18; native/client/crash_report.h): a crash writes crash/pending.txt; the next MULTIPLAYER join sends a scrubbed report as message 145 after the account report (135), and the record is removed only on the server's "crashreport" control. Off: barsteak.ini crash_reports=0 (Windows), BARSTEAK_CRASH_REPORTS=0 (Mac). Published BEFORE the matching server (the user asked to deploy the server later): the live snap48 server asks for 135 only once the player is PLAYING, so 145 reaches its unknown-report branch and is ignored (STARBREAK_IGNORED_MESSAGE 145), not a disconnect; records wait on players' machines until the snap49 server is deployed. Mac real-client test passed in the crash-reporting session; Windows offline verification passed (not run). Live on all four addresses.
