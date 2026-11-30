# BarSteak for StarBreak (browser extension)

Plays the official StarBreak web client at https://www.starbreak.com on the
BarSteak server. Nothing of Crunchy's is copied or re-hosted: the extension
changes the official page in your own browser, as the desktop compatibility
library changes your own installed client.

## Install (Chrome, Edge, Brave, Opera)

1. Open `chrome://extensions` (or `edge://extensions`).
2. Turn on **Developer mode**.
3. Click **Load unpacked** and choose this folder: the one with
   `manifest.json` directly inside it. ("Manifest file is missing or
   unreadable" means the folder chosen was one level too high.)
4. Open https://www.starbreak.com. The title says **SERVER: BarSteak**.

To play on the official servers again, switch the extension off in the
extensions page and reload starbreak.com. Your official login is untouched:
the BarSteak login is saved separately (`barsteak:` keys).

Firefox 128 or newer: `about:debugging` > This Firefox > Load Temporary Add-on >
choose `manifest.json` (temporary: it is removed when Firefox closes).

## What it does

`inject.js` runs before the page's own scripts:

- the client's Connect goes unencrypted (the BarSteak server cannot read
  Connect encrypted to Crunchy's key), the same one-byte change the desktop
  library makes;
- its saved login lives under `barsteak:` keys in the page's storage;
- its connections to Crunchy's servers (`*.sbmach.com`) go to the BarSteak
  bridge (`wss://193-122-239-245.sslip.io/`, or the old address
  `150-136-45-125.sslip.io` while the new one does not answer;
  game/server/web_bridge.gd).

- the desktop compatibility library's side, in JavaScript: the server's control
  messages (enemy hits, /hurt, /heal, refills, /nohit, sync, clipboard) and the
  reports it keeps characters by (character, account and bays every 100 ms,
  death, sync). Not yet: the warp/spin dodge test on enemy hits and the
  interaction pose;
- its drawing: the server's room art, draw order (you in front of portals and
  chests), enemy sprites, hit flashes, and the texture packs a room needs.
  From 1.18.0 (runtime 18) also the Derelict: its rooms, doors and enemies
  (images from the server's `/play/client-addons/derelict_surfaces/`, loaded
  as a room needs them) and its animated Eschaton portal (the server's `base`
  add-on). From 1.19.0 (runtime 19) the Toaster's third kick connecting
  tells the server, which pays its Leech then, once a combo. From 1.20.0
  (runtime 20) admins who are not the owner have an orange name;
- smooth motion, as the desktop library: game steps of exactly 10 ms, and
  everything drawn where it is between steps at your screen's frame rate.
  Graphics menu > **BarSteak Smooth Motion** (on unless unticked) switches it
  (research/docs/FRAME_CAP.md).
- motion blur (not yet released, nor tested in a browser): Graphics menu >
  **BarSteak Motion Blur**, **-** and **+** in steps of 10 %, Off by default
  and after Reset to defaults. Moving things leave a short fading trail; the
  HUD and menus stay sharp. It needs the WebGL renderer and turns itself off
  (with a console line) if the page's renderer does not draw the way it
  expects (research/docs/MOTION_BLUR.md).
- a key of this browser's own (random, kept beside the saved login, sent to the
  BarSteak bridge only), so a guest account comes back to the browser that
  made it even when its saved login is lost or refused;
- when something goes wrong in the page (the client's own error lines, a loop
  that stopped), a line about it goes to the BarSteak bridge's log.

## Accounts

You start as a guest that belongs to this browser. **REGISTER** on the title
makes an account you can use on any device, and keeps the character you have
been playing. The **Email Address** you type is only your login name: no mail
is ever sent to it and the address itself is not stored, so remember what you
typed. **LOGIN** asks for that address and your password.

## Updating

From version 1.5.0 the extension updates itself: `loader.js` fetches the
current BarSteak code from the BarSteak server on every visit and keeps it;
when it is newer, an orange note asks you to reload once. Offline, the copy
that came with the extension runs.

An extension from before 1.5.0 cannot do that. When the title says
**SERVER: BarSteak - UPDATE YOUR EXTENSION**, install the new zip
(https://193-122-239-245.sslip.io/play/barsteak-web-extension.zip, rebuilt by
every server deploy) or use the Play BarSteak bookmark. The old extension does
not need removing: the newest copy in the page takes over from any older one,
whichever loads first (tested 2026-11-10 in Brave and Chrome with 1.2.0 and
1.4.0 installed beside it, in both install orders, and under the bookmark).

## Browsers

The Play BarSteak bookmark works in every current browser (Chrome, Edge,
Brave, Opera, Vivaldi, Firefox, Safari): it opens the game's tab during the
click, and where a browser refuses the tab anyway, the page switches to
starbreak.com/tou.html and one more click plays there. The extension is for the
Chromium browsers; Firefox keeps it only until it restarts.

The title's server list has **BarSteak** (everyone together, with the desktop
Mac and Windows clients) and **Singleplayer** (a private server of your own,
with your own save, your starting gear and every command).

If starbreak.com ever serves a client version the extension does not know,
it changes nothing and the page plays on the official servers.

## WebBreak (SBPE plugins)

[WebBreak](https://github.com/pjrje4/WebBreak), by Dr. Jekyll, is SBPE's
plugins (zoom, map, HUD, fps, player list, ...) for the web client: a patched
copy of the client file. From version 1.17.0 (runtime 17) BarSteak plays it:
BarSteak's edits go under WebBreak's hooks. Nothing of WebBreak's is part of
BarSteak.

The easy way is the **Play BarSteak + WebBreak** bookmark on the BarSteak
itch.io page (game/web/multiplayer.html): clicked on starbreak.com, it plays
as Play BarSteak, with the client downloaded from WebBreak's GitHub page
(its newest file, every time). It works with or without this extension, in
the same browsers as the bookmark. WebBreak's own DevTools-overrides way
works too. Tested 2026-11-15 with WebBreak beta 2 (research/tools/web_coexist:
run.py --bm=webbreak / --bm=webbreak-tou, wk.py webbreak-tou).
