# Hosting the BarSteak Multiplayer server on Oracle Cloud (2026-11-09)

USER-REQUESTED (2026-11-09): "I created an oracle cloud account what do I do
next?", then "can u just take control of my pc and do everything for me" and
"yes do the trial credits, just make sure I don't get charged for anything".

The original client's MULTIPLAYER button connects to `BARSTEAK_MULTIPLAYER`
(`host:port`, `native/client/retail_menu.cpp` `initialize`; default port
2048). This document covers the server that button reaches.

## What is running

| Item | Value |
| --- | --- |
| Account | Oracle Cloud Free Trial, tenancy `user`, home region US East (Ashburn) |
| Network | `barsteak-vcn` (VCN wizard "with internet connectivity": public and private subnet, internet, NAT and service gateways) |
| Firewall (Oracle) | Default Security List: ingress TCP 22 (SSH, default), **TCP 2048**, TCP 80 and 443 (browser build, wss) from `0.0.0.0/0` |
| VM | `barsteak`, **VM.Standard.E5.Flex, 8 OCPUs (16 threads), 24 GB** (resized 2026-11-17 ~20:47 UTC from 4 OCPUs / 16 GB, USER-APPROVED "Let's do 8ocu's 24gb"; Oracle's list rates about $0.039 per OCPU-hour + $0.0026 per GB-hour, about $0.38 an hour; Cost Analysis showed $23.77 spent 2026-11-09..17, so about $215 of the $300 by 2026-12-08; room hosts 7 -> 8 (the code's cap, retail_game.gd mini(count, 8)). Earlier: resized 2026-11-11 18:57 UTC from 1 OCPU / 8 GB, USER-APPROVED "let's do it"; about $0.15 an hour from the $300 trial credits, which run to 2026-12-08), Ubuntu 24.04 x86_64, AD-3, 46.6 GB boot volume |
| Public IP | `150.136.45.125` (ephemeral: it changes if the VM is terminated, not on reboot) |
| Reserved public IP | `193.122.239.245` (`barsteak-ip`, reserved 2026-11-10, free), on the secondary private IP 10.0.0.45 since 2026-11-10 18:45 UTC: **both addresses serve** (see "Reserved public IP"); `builds/oracle/host` is the new one |
| Firewall (VM) | iptables: TCP 2048 accepted before Oracle's default REJECT, saved with netfilter-persistent |
| Server | `barsteak.service` (systemd): Godot 4.7.1 (official build, SHA-512 checked) headless, `res://server/starbreak_server.tscn -- --port=2048 --bind=0.0.0.0 --max-clients=20 --profiles=/home/ubuntu/barsteak-data/profiles` |
| SSH | `ssh -i builds/oracle/barsteak-oracle -o UserKnownHostsFile=builds/oracle/known_hosts ubuntu@150.136.45.125` (the key is git-ignored, made for this server only) |

## Why not the free Arm server

The plan was the Always Free Ampere A1 (`VM.Standard.A1.Flex`; Oracle's
docs, fetched 2026-11-09: 2 OCPUs and 12 GB in total, 1,500 OCPU hours and
9,000 GB hours a month). Creating it failed with "Out of capacity for shape
VM.Standard.A1.Flex" in all three Ashburn availability domains, at 2/12 and
at 1/6. That shortage is common. The other Always Free shape,
VM.Standard.E2.1.Micro (1/8 OCPU, 1 GB), cannot run the server (0.35-1.7 GB
resident, a core's worth of game logic at 60 fps). The user chose the paid
E5.Flex on the trial's credits instead.

## Costs

- Oracle's Free Tier page: "Your credit card will not be charged unless you
  upgrade your account." Nothing here upgrades it; only the user can.
- E5.Flex, about $0.03 per OCPU-hour and $0.002 per GB-hour (third-party
  figures quoting Oracle's E5 rates; Oracle's own price page did not render):
  1 OCPU + 8 GB is about $0.046 an hour, roughly $34 a month, paid from the
  trial credits.
- The boot volume (46.6 GB of the 200 GB Always Free block storage), the
  VCN and its gateways, the ephemeral public IP and outbound traffic (10 TB
  a month free) cost nothing.
- When the trial ends: "Paid resources that were provisioned with your
  credits during your free trial are reclaimed by Oracle unless you upgrade
  your account." The E5 VM then goes away; the network and saves on the VM
  go with it unless copied off first (see Moving to the free Arm server).

## Capacity (honest)

Measured by the Elite Graveyard session's load test
(`research/tools/perf/load_test.py`, final run 2026-11-09, Apple M3, each
scenario started with the machine quiet; 4 synthetic native clients per
party, in combat). CPU is main-thread CPU as a fraction of one M3 core.

- One server process uses one core (process CPU equals main-thread CPU in
  every run). Players in different processes cannot meet.
- One process takes at most 20 players (`StarBreakServer::start`).
- One party of 4 in one room: city_boss 0.16, jungle_mid 0.13, egy (boss)
  0.22, hive 0.28, egy_run entry 0.46 of a core (49 fps; the heaviest room).
  14-147 KiB/s down per party.
- Several parties on one server: 3 parties (12 players) 0.80, 40 fps, frame
  p99 57 ms; 4 parties 0.81, 35 fps; 5 parties (20) 0.89, 29 fps, updates
  about 8 a second instead of 20; 10 pairs in 10 rooms 0.97, 6 fps, game
  time at 83%: the server collapses.
- 20 idle in Eschaton: 0.29 of a core, 60 fps, 0.78 GB, 5.5 KiB/s in all.
  Memory 1.0-1.6 GB once 4-10 rooms are open.

On this VM (E5.Flex, one Zen 4 core): INFERRED, not measured on the VM. A
cloud Zen 4 thread is roughly 1.5-1.8x slower than an M3 P-core in
published single-core benchmarks, so one party costs about 0.2-0.8 of this
VM's core. Expect smooth play for one or two parties of four in missions
at once plus the lobby (up to 20 idle in Eschaton); three parties will dip
well below 60 fps, and 20 players all in missions is not supported today.
The free Ampere A1 (about 2.5x slower than an M3 per core, the load-test
session's estimate) holds one party per process, and egy_run not at full
speed; its 2 OCPUs allow two processes, i.e. about 8 players in missions.

## Browser multiplayer (wss)

USER-APPROVED 2026-11-09 ("Yes, set it up" to the web-client session, and
"Yes, go ahead" here): the itch.io browser build's Godot Net server runs
standalone on the VM as `barsteak-web.service` (`res://scripts/net_headless.tscn
-- --barsteak-server --transport=web --port=24681`, Nice=5, listening on
127.0.0.1:24681 only, up to 2 mission workers). Caddy 2.6.2
(`research/tools/oracle/Caddyfile` -> `/etc/caddy/Caddyfile`) serves
`150-136-45-125.sslip.io` (a free name that resolves to the IP in it) with a
Let's Encrypt certificate and forwards `wss://` to it. Oracle's Default
Security List and the VM's iptables allow TCP 80 (certificate challenges)
and 443. Browsers join with `/join https://150-136-45-125.sslip.io`; anyone
with the address can join (no accounts yet). VERIFIED: certificate issued
(issuer YE1, expires 2027-02-07; Caddy renews it), a WebSocket upgrade over
TLS answers `101 Switching Protocols` from the game server. Plain HTTPS GETs
answer 502 (the game server only speaks WebSocket). If the VM's IP changes,
the sslip.io name in the Caddyfile changes with it.

Status 2026-11-09 ~22:50 UTC (USER-STATED, via the web-client session: "turn
off the multiplayer server for webs that exists rn"): `barsteak-web.service`
is stopped and disabled; `deploy.sh` restarts it only while it is enabled.
Its accounts and saves stay in `/home/ubuntu/barsteak-data/web-accounts`.
Caddy keeps its site block and certificate for a planned WebSocket bridge
from the StarBreak web client to the original-client server (that session's
work). Re-enable with `sudo systemctl enable --now barsteak-web`.

## StarBreak web client bridge (2026-11-09, USER-APPROVED: "Yes, install it")

`barsteak-bridge.service` (`res://server/web_bridge.tscn -- --port=24700
--bind=127.0.0.1 --target=127.0.0.1:2048 --public=150-136-45-125.sslip.io:443
--accounts=/home/ubuntu/barsteak-data/web-accounts`; the web-client session's
work) lets starbreak.com's own web client (with the BarSteak browser
extension) play on the original-client server, signing in with the web
accounts. Caddy now proxies the sslip.io site to 127.0.0.1:24700. No new port
opened. `deploy.sh` installs or refreshes the unit and restarts it with each
deploy once the git-ignored approval switch `builds/oracle/enable-bridge`
exists (or the unit is installed). VERIFIED 23:39 UTC: "BRIDGE listening
127.0.0.1:24700 -> 127.0.0.1:2048 ... 12 accounts"; a WebSocket upgrade with
`Sec-WebSocket-Protocol: binary` answers 101 (without the subprotocol, or as
plain HTTPS, 502). Limitation: bridged players reach `barsteak` from
127.0.0.1, so owner-by-IP never matches them (no owner gear or admin through
the web client).

Web account storage now also writes one readable credentials row per account
to `<accounts>/accounts.jsonl` (2026-11-14, user-requested; applies after this
change is deployed). Format, legacy-account limits and local verification:
[readable account storage](WEB_ACCOUNT_STORAGE.md).

## Client updates (2026-11-10)

Caddy also serves signed client updates at
`https://150-136-45-125.sslip.io/update/` and `http://150.136.45.125/update/`
from `/srv/barsteak/update` (the Caddyfile's `barsteak_update` snippet; no new
port). `research/tools/client_update/publish.sh` uploads and switches a
release; the signing key stays on the Mac. Players' launchers check it at
every start. See `research/docs/CLIENT_UPDATES.md`, including what an IP
change means for installed clients.

## Owner (admin and the user's gear) by IP

USER-STATED (2026-11-09, main session): "only I should have gear. The only
person with admin so far should be me as well ... just do it through ip".
`--owner-ips=<ip>[,<ip>]` (`game/server/retail_social.gd`, native
`StarBreakServer::get_address`): a client connecting from one of them is
admin and gets the owner's own gear (the starting profile); everyone else
gets the stock kit, empty Home chests and no admin commands. Each join logs
`RETAIL_JOIN <id> from <ip> owner=<bool>`. The service reads the list from
`/etc/barsteak.env` (`BARSTEAK_OWNER_IPS=`), which `deploy.sh` writes from
the git-ignored `builds/oracle/owner-ips`; the owner's IP is kept out of the
repository. It was set to the Mac's public address as the VM saw the deploy
SSH connection. Limits: a home connection's public IP can change (update
`builds/oracle/owner-ips` and redeploy), and everyone behind the same home
router shares it.

## Multiplayer saves

New server option `--profiles=<dir>` (`native/src/starbreak_server.cpp`
`attach_profile`, `game/server/starbreak_host.gd`): one save per account
name, `<dir>/<name>.sav`, attached when the client reports its account name
(report 135, the compatibility module's StarBreak/Steam login name). A saved
character replaces the starting one at once (a CreatePlayer refresh); a new
name keeps the starting character and saves it from then on, at most once a
second while it changes. Two players with the same name at once: the second
is not saved (`STARBREAK_PROFILE_IN_USE`). An unreadable save is never
overwritten (`STARBREAK_PROFILE_UNREADABLE`). The name is whatever the
player's own client reports, so this suits a server for friends, not
strangers.

Where a player comes back (USER-REQUESTED 2026-11-10: "whenever players are
FULLY disconnected, they should respawn at the normal respawn point for the
room they were in. For example, in ecshaton they should spawn at the
starting point in the middle"): every login starts in Eschaton at its spawn
object 8, (1216, 2000) -- MEASURED, the live login spawnobj (key captures:
objid 8 at (1024, 528), the lobby shifted by (192, 1472) like every object)
-- via `native/src/spawn_point.cpp` `SpawnPoint.of_room` from `retail_game.gd`
`_travel`. It used the Home entrance pod (920, 2000). The save's `pos` (where
the last session ended, in whatever room) is no longer put back by the
attach's CreatePlayer refresh: `attach_profile` sends the spawn this session
was given, or the avatar's own place once it has reported (MEASURED before the
fix: Hive coordinates (1364, 321) in Eschaton). There is no grace period: a
new connection is a new client (`next_id`), so any drop is a full one.
Check: `research/tools/wire/reconnect_spawn_wire_check.py`.

Back into the room (USER-REQUESTED 2026-11-10: "when someone crashes or
disconects and relaunches, return them to the room they were in"): a login
still starts in Eschaton (above); once its account name is known and it
plays (the desktop module reports the name when asked, after its first
world), it goes back into the room its last connection was in -- the same
mission instance -- if that room is still open (`retail_game.gd`
`_rejoins`, `native/src/group_arrival.cpp` `GroupArrival.rejoin`; log
`RETAIL_REJOIN <id> <name> <room> -> <map> #<instance>`, or `... closed:
Eschaton`). There it starts at the room's own spawn; in a run's first rooms
beside the group (the group rules), in the Star Cathedral's fight on the
group's platform. A Home is the player's own Home again. The room counts as
gone once its instance has closed (everyone out and its portal shut, a
wipe); then Eschaton. A portal that timed out with players still inside does
not stop the rejoin (live keeps a mission for its players: "After you leave
a mission you have 45 s to go back in", CALLOUT_TRACKER.md; reconnects in
the Mac captures land in the same room instance, e.g. the ETL boss room's
gate every ~26 s). Rooms are remembered by account name in memory only: a
server restart ends every instance, so everyone starts in Eschaton. A new
login whose old connection is still listed (the drop not yet noticed) takes
that connection's room. Check: `research/tools/wire/rejoin_room_wire_check.py`.

Where saves live (USER-STATED 2026-11-09: "saves should be kept on the
server"): only on the VM, in `~/barsteak-data/profiles/<name>.sav`, outside
the deployed `~/barsteak` folder, so redeploys and reboots keep them; the
client stores nothing. A reset moves a save to
`~/barsteak-data/profiles-backup/<name>-<UTC stamp>.sav` (never deleted);
the server then builds that player a fresh character on their next join.
Reset 2026-11-09 with the user's yes: `sniswoeb` and `tajchhabra`, both made
before the owner and per-shell kit rules. Before the VM goes away (trial
end, or the move to the free Arm server), copy `~/barsteak-data` off it.

## Setting up a new VM (once)

Console (done 2026-11-09 through the app's built-in browser, the user signed
in): Networking > Virtual cloud networks > Actions > Start VCN Wizard >
"Create VCN with Internet Connectivity"; its Default Security List > Add
Ingress Rules: source `0.0.0.0/0`, TCP, destination port 2048. Compute >
Instances > Create: Ubuntu 24.04, the shape, "Select existing" VCN and its
public subnet (the public IPv4 switch only unlocks with an existing public
subnet: a VCN created inside the instance form left it greyed out), "Paste
public key" with `builds/oracle/barsteak-oracle.pub`. Then on the VM:

    sudo apt-get update && sudo apt-get install -y scons g++ python3 unzip rsync
    mkdir -p ~/godot && cd ~/godot
    curl -sSLO https://github.com/godotengine/godot/releases/download/4.7.1-stable/Godot_v4.7.1-stable_linux.x86_64.zip   # linux.arm64 on A1
    curl -sSLO https://github.com/godotengine/godot/releases/download/4.7.1-stable/SHA512-SUMS.txt
    grep linux.x86_64.zip SHA512-SUMS.txt | sha512sum -c - && unzip Godot_v4.7.1-stable_linux.x86_64.zip && mv Godot_v4.7.1-stable_linux.x86_64 godot

and put its address in `builds/oracle/host`.

## Deploying an update

    research/tools/oracle/deploy.sh               # upload, build, restart now
    research/tools/oracle/deploy.sh --when-empty  # players on: go live when empty
    research/tools/oracle/deploy.sh --no-build    # scripts/data only

USER-STATED 2026-11-09: "Just reset the server at any time, don't care about
the players on it", then "the protocol now on for resetting the server is do
it whenever, don't worry about players, just make a 30 second announcement
warning in the server". Plain `deploy.sh` builds in `~/barsteak-next`; with
players connected it writes "Server restarting in 30 seconds for an update."
to `/home/ubuntu/barsteak-data/announce.txt` (the original-client server's
`--announce-file`, sent to every player and deleted within a second), waits
30 s, then swaps and restarts both services. Browser players get no warning
until the web server has the same hook. `--when-empty` remains. Web accounts (the
browser build's sign-in, `--accounts=/home/ubuntu/barsteak-data/web-accounts`
in `barsteak-web.service`) went live 2026-11-09 20:52 UTC.

`--when-empty` stages the update in `~/barsteak-next` (uploading over the
live folder could mix old and new scripts in a running game) and starts a
one-shot unit, `barsteak-swap`, that swaps the folders and restarts the
service once no TCP 2048 connection has been open for two checks 15 s
apart. The previous folder stays as `~/barsteak-prev`. A later deploy
replaces a staged one that is still waiting.

It uploads `native/` and `game/` (without other platforms' libraries,
artifacts and editor caches) to `~/barsteak`, builds
`libbarsteak.linux.template_debug.<arch>.so` on the VM (`scons
platform=linux`), installs `research/tools/oracle/barsteak.service`, opens
TCP 2048 in iptables and restarts the service. `game/bin/barsteak.gdextension`
has `linux.*` entries for x86_64 and arm64. Logs: `sudo journalctl -u
barsteak -f` on the VM.

## Reserved public IP (2026-11-10, USER-APPROVED: "Yes, reserve an IP")

`150.136.45.125` is ephemeral: it is lost if the VM is terminated (the A1 move
included), and every installer, the web extension and the itch.io page name
it. `barsteak-ip`, **193.122.239.245** (`193-122-239-245.sslip.io`), is a
reserved IPv4 in the root compartment, made from Oracle's pool in the console
(Networking > IP management > Reserved public IPs). It costs nothing: Oracle
charges nothing for reserved public IPs, and this is the unbilled Free Trial.
It survives the VM and can be moved to another one.

It goes on a **secondary** private IP of the VM's VNIC, so the primary
(10.0.0.44, with 150.136.45.125) stays untouched and both addresses serve
while players move to installers with the new one (today's installs cannot
update themselves). `research/tools/oracle/swap-ip.sh` has the steps and does
the file and VM parts:

- add-files: the Caddyfile's sites answer for both sslip.io names (Caddy fetches
  the second certificate itself), `builds/oracle/host` becomes the new address
  and `known_hosts` gets it with the VM's existing host key.
- Console: the primary VNIC > IP administration > assign a secondary private IP
  with Reserved public IP `barsteak-ip`.
- vm-add: `ip addr add` on enp0s5 (adds only; a reboot forgets it). Then deploy
  and check both addresses (SSH, 2048, /play with a valid certificate, the wss
  bridge, /update).
- vm-persist, only after the checks pass: `/etc/netplan/60-barsteak-secondary.yaml`
  (the same interface id as `50-cloud-init.yaml`, which netplan merges), first
  generated in a scratch root and checked to keep `DHCP=ipv4` and add the
  address, then installed and generated but **not applied**: the address is
  already live, and an apply could bounce the primary's DHCP lease. It is used
  from the next boot. If the VM ever boots without SSH, the console's serial
  connection still reaches it.
- Later, drop-files then deploy, then in the console set 10.0.0.44 to "No public
  IP" (this deletes 150.136.45.125 for good).

Done 2026-11-10 (ADD): 10.0.0.45 assigned with `barsteak-ip`, `vm-add`, the
dual-name Caddyfile installed by hand (no deploy: the checkout held unfinished
game changes; the old one is kept as /etc/caddy/Caddyfile.before-dual-*), the
Let's Encrypt certificate for 193-122-239-245.sslip.io obtained at once, `check`
passing on both addresses (SSH, 2048, /play with a valid certificate, wss 101,
/update answering 404 as nothing is published yet), then `vm-persist`. The old
`builds/oracle/host` and `known_hosts` are kept beside them as
`*.before-reserved-ip`. Reboot test 2026-11-10 19:11 UTC (after the 30 s warning;
two players stayed on for 20 min): enp0s5 came up with 10.0.0.44 (DHCP) and
10.0.0.45 from the netplan file, barsteak, barsteak-bridge and Caddy started on
their own with 0 script errors, and `check` passed on both addresses.

The bridge's `--public=` stays on the old name until the drop: it is the host
the bridge tells each browser to open its game socket on (LoginResponse), and
the extension tags only sockets to the host it was built with (`BRIDGE_HOST`),
so an extension with the other name would play without its runtime. Godot's
`get_requested_url()` carries the browser's Host header
(`wsl_peer.cpp`: `requested_url = "wss://" + requested_host + path`), so the
bridge can answer each browser with the name it used, which serves old and new
extensions at once.
Done in the checkout 2026-11-10 (web-client session; ships with the next
deploy): web_bridge.gd answers PLAY and /single with the Host each browser used
(`host_of(get_requested_url(), --public)`, --public only the fallback), and
extension runtime 6 treats a socket to either name as the bridge's. Extensions
1.4.0 and older know only the old name, so it stays served until they are gone.

## Playing on it

Set `BARSTEAK_MULTIPLAYER=150.136.45.125:2048` for the launcher:
- `builds/starbreak-compat/steam-launch.conf`: the commented
  `BARSTEAK_MULTIPLAYER=` line (Steam and SBPE launches);
- or in the environment of `Play Original Client Local.command`.
Then MULTIPLAYER on the title joins the hosted server.

## Moving to the free Arm server later

When A1 capacity appears (retry the console, or upgrade to Pay As You Go,
which usually frees it; Always Free use stays $0): create the A1 VM on
`barsteak-vcn` with the same key, install Godot 4.7.1 `linux.arm64`, run
`deploy.sh ubuntu@<new ip>` (it builds the arm64 library), copy
`~/barsteak-data/profiles` across, then terminate the E5 VM.

## Verification (2026-11-09)

VERIFIED:
- Godot 4.7.1 Linux x86_64 from the official release, SHA-512 matched
  `SHA512-SUMS.txt`; version string `4.7.1.stable.official.a13da4feb` (same
  build as the Mac editor).
- `libbarsteak.linux.template_debug.x86_64.so` builds on the VM (g++ 13.3,
  scons 4.5). The whole tree had two Linux-only errors, in
  `native/src/fullrun_eff_gen.cpp` (`seed & ...LL` is `long long`, ambiguous
  for `Variant` where `int64_t` is `long`); both now cast to `int64_t`, so
  the Mac build is unchanged.
- `barsteak.service` starts: `STARBREAK_SERVER_READY ... "port":2048`.
  TCP 2048 is reachable from the Mac (`nc -z`).
- The original client joins through MULTIPLAYER
  (`BARSTEAK_OFFICIAL=0 BARSTEAK_MULTIPLAYER=150.136.45.125:2048 "Verify
  Original Client.command" ui research/tools/ui-scripts/multiplayer-join.txt`,
  report `builds/verification/native-play/20261109-144539-31276`): client log
  "Connecting to 150.136.45.125:2048", the server reached PLAYING (2,273
  messages, 139 state reports), captures show the player in Eschaton and
  moving.
- Saves: the first join logged `STARBREAK_PROFILE_NEW 3 sniswoeb` and wrote
  `~/barsteak-data/profiles/sniswoeb.sav`; a second join logged
  `STARBREAK_PROFILE_LOADED 4 sniswoeb`.
- A VM reboot brings everything back on its own: port 2048 answered after
  about 40 s, the service is enabled and active, the iptables rule persists.
- Idle server: 0% CPU, 735 MB resident.
- `builds/starbreak-compat/steam-launch.conf` now sets
  `BARSTEAK_MULTIPLAYER="150.136.45.125:2048"`, so Steam and SBPE launches
  show MULTIPLAYER pointing at this server.

- Redeploy 20:04 UTC with the main session's rules (owner by IP, boss-room
  portals, keyless EFB/EFF, per-player chests and the rest): the Linux
  library rebuilt with `get_address`; joining from the Mac logged
  `RETAIL_JOIN 2 from <owner ip> owner=true` and `STARBREAK_PROFILE_LOADED`
  (report `builds/verification/native-play/20261109-150511-51842`).

- 2026-11-09 21:19 UTC a Super Stat build with five items all named "Super
  Stat" crashed every new original-client join (`ItemLibrary.cc:27 Duplicate
  use of type: 10302`); rolled back to `~/barsteak-prev` at 21:32. The fixed
  build ("Super Stat I".."V") went live 21:37; the user joined through
  MULTIPLAYER and confirmed `/give superstat` works. Lesson: a duplicate item
  name aborts the client at connect, so deploy item changes only after a
  client join test, and keep `~/barsteak-prev` for rollback.

NOT VERIFIED:
- A non-owner join (another IP): stock kit, no admin. Needs a second
  player on another connection.
- Two or more players on it at once, and frame time under load on the E5
  core (the load numbers above are from the Mac).
- That a loaded save's contents (items, EC) show up in the client after the
  CreatePlayer refresh; only the load itself is logged.
- Clean shutdown saving: the server saves each changed character within
  1 s; a `systemctl stop` (SIGTERM) does not run `StarBreakServer::stop`, so
  the last second of changes can be lost.
- The Mac debug library has not been rebuilt with `--profiles`: the option
  works only in builds from these sources (the VM's). Local Singleplayer is
  unaffected (it uses `--profile`).
- The web client's multiplayer (Godot Net, ENet UDP 24680 / WebSocket
  24681, browsers need wss) is not hosted here.
