# Relog persistence: chests and inventory lost at log-in (2026-11-14)

USER-REPORTED 2026-11-14 (relayed by the main session): "the stuff in the home
chests or inventory being gone once they log off and log back in".

Evidence: the live journal of `barsteak` (2026-11-13 00:00 to 2026-11-14 21:03
UTC, 152,113 lines) and a copy of every profile, both read-only.

## Cause 1: the web client's starting-character reports replaced the save

A multiplayer login starts on the starting character (`send_player`). The save
is attached when the account name (report 135) arrives (`attach_profile`), and
`set_character` sends it to the client with a CreatePlayer. Reports the client
sent about the character it had before (MT128/129/132) are ignored until the
client acknowledges that CreatePlayer (MT131, the "sync" control). That was
only done when the session had already sent a report
(`character_sync_pending = character_reports > 0`).

The web client bridge (`game/server/web_bridge.gd`) sends report 135 as soon
as it sees the server's "accountname" request pass on the way to the browser,
before the browser has even processed the starting CreatePlayer. So the save
was attached with no report counted and nothing held back. The browser then
reported the starting character it had just been given, and the server took
it: the record's kit, stash, bays and UC became the starting character's. A UC
change is saved at once (`STARBREAK_UC_REPORT`), so the file was overwritten
too. The browser's next report, once it had processed the save's
CreatePlayer, put things back, unless something came first:

- the rejoin trip (`RETAIL_REJOIN`, run as soon as the name is known) sent the
  next room's CreatePlayer from the record, which by then held the starting
  character;
- a trip to another room, for the same reason;
- a disconnect, or a server restart.

MEASURED in the journal: right after `STARBREAK_PROFILE_LOADED`, 238 logins
logged `STARBREAK_UC_REPORT <id> <saved UC>->20`, where 20 is the starting
character's UC. 173 were corrected by the browser's next report. In the other
65 the save was replaced for good:

| What came first | Logins |
|---|---|
| rejoin trip | 47 |
| trip to another room | 15 |
| disconnect | 3 |

These are 31 web accounts, for example `spark58394` (100,000,044 UC to 20, and
its EC 0 now), `v9onix` and `spark85358`. A save whose UC already was 20 leaves
no such line, so the true count is higher.

By `STARBREAK_CLIENT_MODULE`, 224 of the 238 were web sessions. 13 logged no
module line (3 of them lost). One was a Windows client, and it was corrected.
The desktop modules send their reports on the CreatePlayer itself, before they
answer the name request, so the guard was nearly always set for them.

Fix (`native/src/starbreak_server.cpp`, `set_character`): every refresh now
holds back reports until its MT131, also before the first report. A client
without the compatibility module sends no reports, so this holds nothing back
for it.

## Cause 2: a login while the save was in use played unsaved

`attach_profile` made a login wait while another session of the account held
the save, for up to 60 s, on the starting character. After that it played
unsaved (`STARBREAK_PROFILE_STILL_IN_USE`). The player saw an empty kit and
empty chests, and lost whatever they did there.

MEASURED: 15 waits, 7 freed within 20 s, 8 played unsaved. Example:
`spark05634` (Kind2u) on 2026-11-14 04:09-04:31. Session 17 played (pickups,
chest) while sessions 16, 18, 20, 26 and 27 of the same guest each waited a
minute and then played unsaved.

Fix (`attach_profile`), so that no login plays without its save:

- If the holder is already closing, or has sent nothing for `REJOIN_SILENT_MS`
  (8 s: a crashed client, a lost network, a page left open), it is saved,
  gives up the save and is ended. The new login loads the save at once
  (`STARBREAK_PROFILE_TAKEN_OVER`).
- If the holder is still playing, the new login is refused with FATAL_ERROR
  and `RC_ACCOUNT_IN_USE` (13) (`STARBREAK_PROFILE_IN_USE ... refused`). It is
  not ended in favour of the newcomer, because the web client reconnects by
  itself about once a second after any refusal (MEASURED in the bridge
  journal on 2026-11-14: one browser was refused every 1-2 s for minutes), so
  two open tabs would keep taking the save from each other.

  INFERRED, not seen: the original client shows its own text for code 13, as
  it does for code 12 (`RC_SERVER_FULL`).
- If the holder's save cannot be written, the login waits as before.

## Save ownership (the rules after this fix, for work that builds on them)

- One session owns a save: `Client::profile_file` (`<profiles>/<key>.json`,
  read and written as `<key>.sav`). Only the owner writes it (`save_profile`).
  It writes when the record is dirty: at most once a second, at once on a UC
  change, on its disconnect, and on `stop()`.
- The key comes from the first name the session hears (report 135,
  `save_key`), or the save it is `/link`ed to.
- A session takes ownership in `attach_profile`, only when no other session
  holds that path. If one does:
  - holder closing (`error` set) or silent for `REJOIN_SILENT_MS`: its record
    is written, its `profile_file` is cleared (so its own disconnect save
    writes nothing) and it is ended. The newcomer reads the file just written
    and owns it.
  - holder playing: the newcomer is ended with FATAL_ERROR 13 and never owns
    the save.
  - holder's write failed: the newcomer waits (`save_waiting`; retried in
    `poll_once` for up to 60 s, then `STILL_IN_USE`, unsaved).
- The record (`Client::character`) changes from client reports
  (MT128/129/132, plus MT18 moves) and from `set_character`. After a
  `set_character(..., refresh=true)` no report is taken until the client's
  MT131 acknowledges that revision. A trip (`enter_world`) clears the wait:
  reports are not taken outside PLAYING anyway, and the trip's CreatePlayer
  comes from the record.

## Checked and not a cause

- Restarts: each of the 20 stops (12 on 2026-11-14 UTC) logged
  `STARBREAK_SERVER_SIGNAL 15 saving N profiles` before systemd's `Stopped`,
  and `stop()` saves every dirty session.
- An account whose UC dropped between sessions, `spark13523` (81 to 66): hat
  purchases (`RETAIL_HAT`, made on the server), not a loss.
- Home bay 4: the client modules report bays 0-3 only (MT132). A shell switch
  is done on the server (`retail_game.gd _switch_shell`) and sent as a refresh,
  so bay 4 never depends on a report (`home_stash_persist_wire_check`).
- The save codec (`compact_save.cpp`) stores any integer, so custom types such
  as Toaster gear 10601-10607 and Superior implants 10501+ round-trip, in the
  kit, the stash and a bay (`relog_persist_wire_check`, which decodes the file
  itself).
- The 960 `Refused: Only 2 players per network` connections end at Connect,
  before any save is attached. They cost no data.

## Recovery

No restore was made or proposed. What was lost cannot be shown exactly:

- The profiles are rewritten every second, so the clobbered saves left no
  older copy.
- The only backups, `~/barsteak-data/backup-20261110-003731` and
  `profiles-backup` (2026-11-09 and 10), hold none of the 31 accounts.
- The journal records gains (`RETAIL_CHEST_OPENED`, `RETAIL_DROP_SEEN`), not
  whole kits or stashes. Of the account values, only UC shows: the UC each
  login lost is the `<saved>` of its `STARBREAK_UC_REPORT <id> <saved>->20`
  line. Even that is not a safe amount to give back. Several accounts were
  hit more than once, and their UC in between came partly from other sources
  (for example, `spark58394` went from 20 back to 9,999,999 between two
  clobbers).

The 65 events (time, account, UC before, what made the loss permanent) are
in the side-session notes, `relog-persistence-losses.tsv`. They can answer
players' reports by hand.

## Check

`research/tools/wire/relog_persist_wire_check.py ROOT OUT [PORT] [GAME]` runs
the real server with synthetic clients. It covers a desktop relog and a quick
reconnect; the web login order (135 first, then the starting reports, a
0.3 s browser round trip and the rejoin trip); a drop right after those
reports; a second login while the first plays; a crashed session (taken over
after 8 s); and a SIGTERM restart. Each phase checks Home stash chests 0, 8
and 9, the kit, bay 1 and custom types, in the client's CreatePlayer and in
the decoded save file.

`--room-hosts N` adds phase H, with Dee in a Star Cathedral instance played
by a room host (research/docs/ROOM_PROCESSES_DESIGN.md):
- a gain there comes back with her;
- logging off there keeps it;
- a second login while she plays there is refused (13);
- the race (H4):
  - She gains two stash items 0.4 s apart. The host saves the first at once;
    the second falls inside its one-second save interval.
  - The host is paused (SIGSTOP) with that second item unsaved, and she goes
    silent.
  - While the host is paused, every login must be refused, because the
    newest copy of the save is still on the host.
  - After SIGCONT, a login must get in with both items, and they and the new
    session's next gain must survive a relog.

The hub's fix (server-lag session): `released_pending` holds the path of a
relayed session that ended at the hub. Logins for that path are refused
("a room host is still writing it") until the host answers GONE with SAVED
after its final write. The hold is also dropped when the link is lost, or
after 60 s.

Results:

| Library | Room hosts | Result |
|---|---|---|
| Checkout, 2026-11-14 17:30 | 2 | 42/42 PASS |
| Same | off | 27/27 PASS |
| Same, with only the `released_pending` refusal disabled (negative control) | 2 | H4 fails 4 checks |

In the negative control a login got in while the host was paused and lost
the second item (the first had been saved). Its saves then overwrote the
host's late write.

Before the fix it fails 11 of 27 checks, all in phases B to E. In B, the
rejoin trip's CreatePlayer had lost every added stash, kit and bay item and the
UC, and the next relog showed the loss was permanent, as on the live server.
With the fix it passes 27/27 (2026-11-14, macOS template_debug).
