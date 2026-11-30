# Browser multiplayer from a Windows host

Requested 2026-10-15: itch.io players join the user's Windows game, with as much
setup as possible done in the project. Network protocol 11 (enemy shots
flown on each player's game, `DEDICATED_SERVER.md`; missions are per-portal
instances, `MISSION_INSTANCES.md`); the host and the browser upload must be on
the same network version.

Inside full missions, doors move only their user; players can occupy different
rooms, share switches/progression, and reunite without resetting rooms. Restart
the Windows host and replace the itch.io upload after this protocol update.

## Hosting straight from Godot (no Windows export)

Requested 2026-10-15: host without exporting. On Windows, open
`game/project.godot`, press **Run** (F5), press Enter, type `/hostweb`, then
`/copyjoin` -- exactly as in the exported game. The editor run uses the same
bundled, hash-checked helper (`net/web_host`), unpacked to the project's user
data. Only the itch.io upload has to be exported, and only when the network
version changes; guests' browser builds must match the network version of the
game you run in Godot.

Godot's **Stop** button ends the game without letting it close its helper
(seen 2026-10-15: a helper kept its tunnel open after its game was stopped).
The game records the helper it starts (`user://bin/cloudflared.pid`), and the
next `/hostweb` on the same port stops that leftover first
(`WebHostLink._stop_leftover`: only a process with that id that is still the
bundled cloudflared). Quitting the game normally, or `/leave`, stops it as
before. Verified: a planted leftover for the same port is stopped; an
unrelated process under the recorded id, and a helper for another port, are
left alone.

## Playing

1. Replace the itch.io HTML5 upload with the newly exported **BrowserUpload.zip**.
2. Run the updated Windows game, press Enter, type `/hostweb`, and wait for
   **Browser host ready**. The first launch extracts the bundled helper.
3. Type `/copyjoin` and send the copied command to friends.
4. Friends open the itch.io game, paste the command into **Join game** on its
   opening screen, and click the button. In-game chat also accepts the command.
5. Keep the Windows game and computer running. `/leave` closes the session/link.

Up to 20 players, including the owner, can join. Guests need only a browser. The generated
link changes on each host launch. No account, domain, router forwarding, Python,
extension or executable is needed on a guest's device. The Windows build needs
outbound internet access to Cloudflare. This does not override website or device
policy blocks. Do not send friends an old `/join name` or Tailscale IP for the
browser: send the complete current `/copyjoin` command.

The updated Windows export includes its hosting helper; hosts do not download
or install it separately. Press **E** to show/hide player names, or rebind
**Player Names** in Settings → Hot Keys. Both the binding and visibility are
saved. Names and ally health bars scale with the shell when zooming.

`/hostweb [port]` chooses a different local TCP port (default 24681). The listener
binds only 127.0.0.1. `/host [port]` keeps the existing desktop ENet/Tailscale mode
on UDP 24680. A host uses one transport at a time; desktop guests can use the
browser join link too. Host migration and persistent public servers are not
implemented. If the link stops working, restart `/hostweb` and share `/copyjoin`
again. `/netinfo` shows connection status and snapshot sizes without the key.

## Connection and packaging

`WebSocketMultiplayerPeer` carries the existing game RPCs. Windows still owns
enemy AI, boss logic and shared travel; clients own their shell movement and
save. Homes, dropped items, damage feedback and inventories keep their existing
privacy rules. Full-map clients need only their bundled room recipes and art;
`WorldMissions.ready` accepts a connected client without a native AI worker.

`web_host_link.gd` extracts the official Windows amd64 **cloudflared 2026.10.1**
from `net/web_host`, checks its SHA-256 against the manifest, and runs it without
installing a service. It requests a temporary Cloudflare Quick Tunnel using
HTTP/2, then publishes the WSS URL only after a tunnel connection registers.
Normal `/leave`, restart and exit terminate the helper process owned by the game.
The helper never starts during offline play or in SBPE/the real StarBreak game.

The host generates a new 192-bit random session key. `/copyjoin` appends it as a
fragment; `join_web` strips the fragment before connecting and sends the key in
the game hello. Unaccepted clients cannot send game-changing RPCs, enter the
roster or receive periodic world snapshots. Wrong keys, old keys, mismatched
protocols and a 21st player receive rejection messages. This is an invite-only
friends session, not a hardened public game service. Quick Tunnels are temporary
and provide no availability guarantee; a host crash/forced termination can leave
the helper running until that process is stopped or Windows restarts.

The existing export plugin adds the helper, manifest and license **only to
Windows**. The browser ZIP contains website files, runtime scripts, maps, art
and all 630 audio clips; it contains no native helper or tailnet configuration.
The opening screen's Join form invokes the same `/join` parser as chat through
a Godot JavaScriptBridge callback. Browser pages on HTTPS require `wss://`.

Browser chat uses a native HTML text input for editing, while Godot draws the
chat in the game's font. This supports Ctrl/Cmd+V, selection, caret movement and
undo without requiring asynchronous clipboard-read permission from the iframe.
Pasting never submits a command; Enter submits and Escape cancels. Chat keydowns
are kept out of gameplay, while key releases still reach the engine so a held
movement key cannot become stuck when chat opens. Desktop editing is unchanged.

## Backpressure

World snapshots are serialized, Zstandard-compressed, bounded to 8 MiB before
inflation and sent at up to 30 Hz. Each guest may have at most three unacknowledged
snapshots. When full, the host skips captures/sends and resumes with current world
state when acknowledgments arrive. Client presences have the same three-message
window. Additional native socket buffering is bounded; TCP_NODELAY/heartbeats
are configured only on native sockets. Browser WebSocket handles its own TCP
settings. Handshakes time out after 20 seconds; unacknowledged world updates time
out after 45 seconds. Brief lost intermediate sound events during stalls are
possible. Reliable interactions and combat notifications still use game RPCs.

## Verification

- `game/tools/web_multiplayer_verify.tscn`: codec types, bounds, URL validation,
  key handling, diagnostics, actual helper extraction/public registration/stop
  with `--public-link`: 26 checks.
- `game/tools/web_multiplayer_security_verify.tscn`: real WebSocket peers,
  unauthenticated game RPC, wrong/expired keys and four-player admission: 18 checks.
- `game/tools/net_verify.tscn`: `--websocket` selects the new transport; the same
  host/client suite also runs unchanged with ENet. Both transports passed 55 host
  and 45 client checks: shell movement/visuals, chat, damage, drops, shared Hive,
  Graveyard and SC, private Homes, death, travel, leaving and rejoining.
- `game/tools/web_browser_host_verify.tscn` plus
  `research/tools/verify_web_browser.mjs` exercise the real exported PCK/WASM in
  isolated headless Chrome through a public WSS Quick Tunnel. The host writes
  control/status files under ignored `builds/verification`; the browser uses the
  actual opening-screen Join form, follows shared maps, tests a paused renderer's
  snapshot window, and rejoins. No test bridge is added to the production game.

Run headless checks with `--no-persistence`. For the two-process suite use
`--role=host --port=24921 --websocket` and `--role=client --port=24921 --websocket`.
Browser test host arguments are `--no-persistence --public-link
--status-prefix=C:/absolute/path/builds/verification/web-browser`.
Serve the actual Web export locally, start Chrome headless with an isolated
profile/debugging port, then run:

```
node research/tools/verify_web_browser.mjs 9259 http://127.0.0.1:8159/index.html C:/absolute/path/builds/verification/web-browser
```

This tests public TLS/WebSocket routing without disabling browser security.
It does not test every friend's network, a school-managed Chromebook, or the
itch.io upload before the owner replaces it.

Final local results, 2026-10-15:

- The actual Web PCK/WASM passed **24/24** checks through a registered public
  Quick Tunnel: opening-screen Join form, movement, normal/Elite SC, Elite Hive,
  full Strands, a three-second renderer pause, socket disconnect and rejoin.
- That pass used the **Windows export's embedded pack**, loaded by the installed
  Godot 4.7 runner from outside the source project. Its bundled helper started
  and exited normally. Direct launching of the exported executable was rejected
  by the tool's automatic approval review (no detailed reason was supplied), so
  the executable wrapper itself has not been launch-tested.
- The largest measured snapshot was 20,788 bytes before compression and 2,566
  bytes compressed; this samples those encounters, not every possible peak.
- Web and Windows packaged-file probes passed: build label/network content
  correct; helper/manifest/private tailnet configuration absent from Web and
  present in Windows. Browser upload: **9 files, 191.92 MiB**, valid ZIP/CRC,
  gzip streams identical to the verified engine/PCK. Largest extracted file
  191,017,153 bytes. Windows host is a standalone embedded-pack executable.
- Exported Web audio catalogue: **630/630 PASS**. Final export logs and security
  probe contain no script errors. All test-owned public helpers shut down.

Clipboard/name follow-up, build `webmultiplayer-20261015-2`:

- `research/tools/verify_web_paste.mjs`: **18/18** on the exported Web game in
  an iframe explicitly denying clipboard-read/write API access. Real trusted
  Ctrl+V events pasted the invite and joined a Windows host, pasted a command
  without executing until Enter, replaced a selected chat message and delivered
  it exactly once. The test uses isolated headless Chromium's in-memory
  clipboard, not the user's clipboard or browser session. This supplements the
  earlier Join-form test, which filled the field directly and missed Ctrl+V.
- `game/tools/chat_paste_verify.tscn`: **8/8** for editing/selection, bounds,
  no submission on edit, closed/menu guards, and Escape cancellation.
- `game/tools/player_names_verify.tscn`: **22/22** for the default E binding,
  chat guard, rebinding, settings persistence and consistent label/shell scale
  across five zooms and three window scales. Run both with `--no-persistence`.

To repeat the clipboard test, copy `research/tools/web_paste_fixture.html` beside
the exported `index.html` (the fixture is not part of BrowserUpload.zip), serve
that folder locally and launch the same headless host without `--public-link`.
Use an isolated headless Chrome profile with a remote debugging port, then run
`node research/tools/verify_web_paste.mjs PORT FIXTURE_URL STATUS_PREFIX`.
The parent test page seeds the headless clipboard; the game iframe remains
denied clipboard API permissions. The harness closes its browser and host.

## Primary references

- [Godot Web networking restrictions](https://docs.godotengine.org/en/4.7/tutorials/export/exporting_for_web.html#networking)
- [Chromium headless in-memory clipboard test](https://chromium.googlesource.com/chromium/src/+/refs/tags/143.0.7495.0/chrome/browser/headless/headless_mode_browsertest.cc)
- [WebSocketMultiplayerPeer](https://docs.godotengine.org/en/4.7/classes/class_websocketmultiplayerpeer.html)
- [WebSocketPeer](https://docs.godotengine.org/en/4.7/classes/class_websocketpeer.html)
- [Cloudflare Quick Tunnels](https://developers.cloudflare.com/tunnel/get-started/quick-tunnels/)
- [Cloudflare WebSocket support](https://developers.cloudflare.com/network/websockets/)
- [Pinned official binary](https://github.com/cloudflare/cloudflared/releases/tag/2026.10.1)
