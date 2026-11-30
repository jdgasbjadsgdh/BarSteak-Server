// BarSteak for StarBreak: plays the official StarBreak web client
// (www.starbreak.com) on the BarSteak server instead of Crunchy's.
// USER-REQUESTED 2026-11-09: "get the web client running perfectly and
// connected to our server"; the extension keeps players on the official page
// (nothing of Crunchy's is re-hosted), as the desktop compatibility library
// (native/client/retail_menu.cpp) patches each player's own installed client.
//
// Runs in the page before its scripts (manifest: world MAIN, document_start).
// The page fetches the client (Emscripten asm.js, 1.14.6) with XMLHttpRequest
// and runs its text; that text gets these edits, each found exactly once (an
// unknown client version gets none, and plays on the official servers):
//  * Connect (message type 3) goes plain: its send function RSA-encrypts it to
//    Crunchy's key (`if((d|0)==3)` -> `==255`, as set_connect_bypass does);
//  * its saved login is kept under "barsteak:" keys, apart from the official
//    one, which is never sent to the BarSteak server;
//  * the BarSteak server's side of the desktop library, in JavaScript
//    (window.BarSteakRuntime below): the functions the library calls by
//    address were found in this build by their code (names from the Mac
//    client's symbols):
//      Nfa WorldClient::handleServerDelta   Afa handlePlayerCharacterKilled
//      cl  PlayerCharacter::updateProps     Xk  PlayerCharacter::doDamage
//      dl  modifyHitpoints   ul modifyAmmo   _k canBeDamaged
//      Oza/wza CharacterProperties ctor/dtor  jya/Uxa AccountProperties
//      rKa/$Ia TimePasses   yw Player::slottedCharProps
//      CM/BM ServerConnection::sendMessage (with / without a message)
//    and the fields: WorldClient +60 connection, +72 world; world +672
//    player, +212 safe; player +64 hit points, +372 god mode; the shells'
//    vtables 17780 PlayerCharacter, 18692 Wildfire, 16784 Duskwing,
//    17448 Ironclad, 17116 Fabricator, 18360 Toaster, 16452 Ancient.
//    It answers the server's control messages (Delta StatBoost subtype
//    0x4253: enemy hits, /hurt, /heal, refills, /nohit, character sync,
//    clipboard) and sends the reports our server keeps characters by:
//    128/129 character and account (every 100 ms), 132 bays (an empty bay as
//    140+slot, which the bridge turns into its 132), 134 death, 131 sync.
//    It also draws as the library does ("drawing" below): the server's
//    room art and triangles, draw order (player in front of portals and
//    chests, items and own shots in front of the player), sprite culling,
//    scale, hit flash and animation clocks, and texture packs the room needs
//    beyond the one this client loads for a zone. State replies carry combat
//    objects only (bs_state). The key master's window (controls
//    "keymaster-hello" / "keymaster", as the desktop library's
//    open_key_master): rY FactionRegisterWindow, bD DialogButton (its click,
//    aD, asks bsButton first), WD Label, bE setText, nC BackgroundVH, hG
//    VisualElement, YF addChild, dG calculateWHFromChildren, iia
//    WorldClient::openWindow, uY the registry's Cancel; Hra/Eoa PlayerText
//    (chat, message 19).
//    Smooth motion (the desktop library's frame-cap section, "smooth motion"
//    below): Cja WorldClient::doTimePasses (last step +68), af
//    TimeUtil::NowMS, Th ClientWorld::getObjs, Bja WorldClient::input (tests
//    only), and GraphicsOptions P$ ctor / O$ refresh / N$ reset with uZ
//    CheckboxLine, H$ the box's handlers, o1 addChild, F9/aaa/baa Settings.
//    NOT ported: the warp/spin vulnerability-box test on enemy hits
//    (WorldObject::getBoxes), the interaction pose (133), hiding a sprite at
//    once when this client kills its hurtbox (remove_object), chat-side
//    extras.
//  * sockets to Crunchy's servers (*.sbmach.com) go to the BarSteak bridge
//    (game/server/web_bridge.gd), and every socket to the bridge says this
//    runtime is here and its version ("bs=" + RUNTIME), so the bridge passes
//    control messages on and can tell an old copy of this file from the
//    current one (an unpacked extension keeps the copy it was installed with).
(() => {
	// The BarSteak server's names, the one to use first first. USER-REQUESTED
	// 2026-11-10 (main session): the server moved to its reserved address
	// 193.122.239.245, and the old one answers for a while after. The first
	// name that answers is used (checked on every visit below and remembered for
	// the next), and a socket to any of them is the bridge's: the bridge sends
	// PLAY to the name the browser came in on. So this copy keeps playing across
	// the move and after the old name is gone. window.BARSTEAK_BRIDGE (tests)
	// fixes one address.
	const HOSTS = ["193-122-239-245.sslip.io", "150-136-45-125.sslip.io"];
	const FIXED = window.BARSTEAK_BRIDGE || "";
	let bridgeHost = HOSTS[0];
	try { const kept = localStorage.getItem("barsteak:server"); if (HOSTS.includes(kept)) bridgeHost = kept; } catch (error) { /* storage blocked */ }
	const bridge = () => FIXED || "wss://" + bridgeHost + "/";
	// This file's version, as web_bridge.gd's CURRENT_RUNTIME: raised with every
	// change the server or the bridge depends on (3: state replies trimmed,
	// drawing; 4: trouble reports, this browser's key; 5: the desktop
	// library's co-op changes of 2026-11-10 -- deaths hidden at once, other
	// players a layer behind your own, kit reports only on change; extension
	// 1.5.0; 6: the server's reserved address with the old one as a fallback,
	// so an installed 1.5.0 takes this copy from the server; extension 1.6.0;
	// 7: the key master's window, so installed loaders take this copy from
	// the server; extension 1.7.0; 8: the player's own StarBreak name for a
	// new web account (message 144), extension 1.8.0; 9: smooth motion and its
	// Graphics row, extension 1.9.0; 10: the Toaster's and the Ancient's
	// vtables in SHELLS, so a web Toaster sends its kit reports, extension
	// 1.10.0. USER-REPORTED 2026-11-13: "gear still resets when u switch rooms
	// on web too" -- the Toaster change went out as 9, so an installed
	// extension kept its bundled 9 (loader.js takes a served copy only when it
	// is newer) and a bookmark copy next to it stepped aside as "the same
	// version": every extension player still ran the copy without them).
	// 11: the server's extra hits drawn as the player's own (qca), extension
	// 1.11.0 (TOASTER_ANCIENT_SHELLS.md "Round 20"); 12: drawn here with the
	// kick's own number (localExtra, controls "extrahit" / "noextra"),
	// extension 1.12.0 ("Round 21"); 13: the Toaster's air jumps back when
	// its kick combo completes (wt), extension 1.13.0 ("Round 22"); 14: no
	// marked copy drawn in a room where the extra hits are drawn here
	// (markedExtra), extension 1.14.0 ("Round 23"); 15: the Toaster's item
	// cards show their damage and range (bs_card), extension 1.15.0
	// ("Round 24"); 16: Boosters fly a Toaster (Cp, bs_pose_anim), extension
	// 1.16.0 ("Round 25"); 17: a WebBreak client takes the edits (editsFor
	// below), extension 1.17.0, so the Play BarSteak + WebBreak bookmark's
	// copy takes over from an installed 1.16.0; 18: the Derelict's art
	// (derelictDraw: its rooms, doors, enemies and the portal's still, from
	// /play/client-addons/derelict_surfaces/) and the add-on's clip list
	// reported again (derelictportal: the animated Eschaton portal), extension
	// 1.18.0. WebBreak's edits (17) are unchanged. 19: the Toaster's third
	// kick connecting tells the server ("/__barsteak finisher", bsFinisher in
	// wt; report 136 "finisher-leech=1"), which pays the Leech then, once a
	// combo ("Round 29"), extension 1.19.0. 20: admins who are not the
	// owner have a rose name (#FF8FB1) in chat lines and over their
	// character, the "adminid" accounts (USER-REQUESTED 2026-11-18), extension
	// 1.20.0. Not yet released (2026-11-29, still 21 here): the Graphics menu's
	// Motion Blur row and frame blending ("motion blur" below,
	// USER-REQUESTED 2026-11-29); its release raises RUNTIME with
	// web_bridge.gd's CURRENT_RUNTIME and the extension's version (manifest.json).
	const RUNTIME = 21; // 21: admin names rose, full admins only (2026-11-18)
	// Another copy may run in the same page: an installed extension with the
	// bookmark clicked on top of it, or an old extension next to a new one.
	// USER-REPORTED 2026-11-10: hive textures, an invisible player at Home and
	// the player under portals, all fixed long before -- the browser playing
	// still had the extension's version 2 installed ("can U make it delete the
	// old extension by itself?": no page or bookmark may remove an extension).
	// So the newest copy wins whatever else runs: it edits the client from the
	// raw download (XMLHttpRequest's `response`, which no copy changes, not the
	// `responseText` an older copy has hooked), and the client calls this
	// runtime by a name older copies never set (window.__BarSteak). An older
	// copy then finds the client already edited and does nothing. A copy of
	// this version or newer that already ran is left to it.
	const before = window.__BarSteak;
	if (before && (before.version | 0) >= RUNTIME) return;
	if (window.BarSteakRuntime && !before) console.info("[BarSteak] An older BarSteak copy is installed too; this version takes over.");
	const FIXED_HOST = FIXED ? new URL(FIXED.replace(/^ws/, "http")).host.replace(/:443$/, "") : "";
	const isBridge = url => FIXED_HOST ? url.includes(FIXED_HOST) : HOSTS.some(host => url.includes(host));
	// Which name answers: the first in HOSTS that does (5 s each).
	if (!FIXED) (async () => {
		for (const host of HOSTS) {
			const stop = typeof AbortController === "function" ? new AbortController() : null;
			const timer = setTimeout(() => stop && stop.abort(), 5000);
			try {
				await fetch("https://" + host + "/play/manifest.json?" + Date.now(),
					{ mode: "no-cors", cache: "no-store", signal: stop ? stop.signal : undefined });
				bridgeHost = host;
				try { localStorage.setItem("barsteak:server", host); } catch (error) { /* storage blocked */ }
				return;
			} catch (error) { /* the next name */ } finally { clearTimeout(timer); }
		}
	})();
	const EDITS = [
		["if((d|0)==3){c[i>>2]=0;c[i+4>>2]=0;c[i+8>>2]=0;EUa(e,i)", "if((d|0)==255){c[i>>2]=0;c[i+4>>2]=0;c[i+8>>2]=0;EUa(e,i)"],
		// A message over 65535 bytes is fatal in this build ("message 13 too
		// long"), and it had already written the message's type byte: the
		// stream broke and the bridge dropped the player. Our server asks for
		// the client's world state with each Delta (Delta.staterequested), and
		// in a big room that answer is larger (MEASURED 2026-11-09: 142943
		// bytes in egy_run@boss, 1310 objects; USER-REPORTED "Going in egy on
		// the web client disconnected me"). The frame's length is four bytes,
		// so the limit becomes the bridge's (StarBreakProtocol, 1 MB).
		["h=sc[c[(c[e>>2]|0)+36>>2]&1023](e)|0;if((h|0)>65535){", "h=sc[c[(c[e>>2]|0)+36>>2]&1023](e)|0;if((h|0)>1048576){"],
		["localStorage.getItem(keyStr)", "localStorage.getItem(\"barsteak:\"+keyStr)"],
		["localStorage.setItem(keyStr,dataStr)", "localStorage.setItem(\"barsteak:\"+keyStr,dataStr)"],
		["Module.asmLibraryArg={\"abort\":abort,",
			"Module.asmLibraryArg={\"bsDelta\":function(a,b,c,d){return window.__BarSteak.delta(a,b,c,d)|0}," +
			"\"bsAfterDelta\":function(a){return window.__BarSteak.afterDelta(a)|0}," +
			"\"bsKilled\":function(a){return window.__BarSteak.killed(a)|0}," +
			"\"bsNoHit\":function(){return window.__BarSteak.noHit|0}," +
			"\"bsWorldDraw\":function(a){return window.__BarSteak.worldDraw(a)|0}," +
			"\"bsDraw\":function(a,b){return window.__BarSteak.drawObject(a,b)|0}," +
			"\"bsCull\":function(a,b,c,d,e,f,g){return window.__BarSteak.cull(a,b,c,d,e,f,g)|0}," +
			"\"bsAnim\":function(a,b,c){return window.__BarSteak.animation(a,b,c)|0}," +
			"\"bsAnimEnd\":function(){return window.__BarSteak.animationEnd()|0}," +
			"\"bsElem\":function(a){return window.__BarSteak.element(a)|0}," +
			"\"bsColor\":function(a){return window.__BarSteak.colour(a)|0}," +
			"\"bsButton\":function(a){return window.__BarSteak.button(a)|0}," +
			"\"bsOwner\":function(a){return window.__BarSteak.owner(a)|0},\"bsServer\":function(a){return window.__BarSteak.serverName(a)|0}," +
			"\"bsAdmin\":function(a){return window.__BarSteak.admin(a)|0}," +
			"\"bsTimePasses\":function(a){return window.__BarSteak.timePasses(a)|0}," +
			"\"bsWorldDrawn\":function(a){return window.__BarSteak.worldDrawn(a)|0}," +
			"\"bsGraphics\":function(a,b){return window.__BarSteak.graphics(a,b)|0}," +
			"\"bsOwnHit\":function(a){return window.__BarSteak.ownHit(a)|0}," +
			"\"bsMarked\":function(a,b){return window.__BarSteak.markedExtra(a,b)|0}," +
			"\"bsLocalExtra\":function(a,b,c,d){return window.__BarSteak.localExtra(a,b,c,d)|0}," +
			"\"bsFinisher\":function(a){return window.__BarSteak.finisher(a)|0},\"abort\":abort,"],
		["\"use asm\";var a=new global.Int8Array(buffer);",
			"\"use asm\";var bsDelta=env.bsDelta;var bsAfterDelta=env.bsAfterDelta;var bsKilled=env.bsKilled;var bsNoHit=env.bsNoHit;" +
			"var bsWorldDraw=env.bsWorldDraw;var bsDraw=env.bsDraw;var bsCull=env.bsCull;var bsAnim=env.bsAnim;var bsAnimEnd=env.bsAnimEnd;" +
			"var bsElem=env.bsElem;var bsColor=env.bsColor;var bsButton=env.bsButton;var bsOwner=env.bsOwner;var bsServer=env.bsServer;var bsAdmin=env.bsAdmin;" +
			"var bsTimePasses=env.bsTimePasses;var bsWorldDrawn=env.bsWorldDrawn;var bsGraphics=env.bsGraphics;var bsOwnHit=env.bsOwnHit;var bsMarked=env.bsMarked;var bsLocalExtra=env.bsLocalExtra;var bsFinisher=env.bsFinisher;var bsDM=0;var bsDA=0;var bsOn=0;var a=new global.Int8Array(buffer);"],
		// Boosters on a Toaster, as the desktop modules' booster_use /
		// get_anim_id (TOASTER_ANCIENT_SHELLS.md "Round 25"; USER-REQUESTED
		// 2026-11-14, relayed: "make toaster able to use booster and make it
		// functional"). Cp is this build's Booster::doUse(booster a, input b):
		// in the air (Kv: attachedTerrainType) it boosts only with an anim for
		// the item's aaid ("booster", desc +72, XB: getGanim) in the wearer's
		// clip (Hx: WorldObject::getAnimId), which the `toaster` clip lacks.
		// For a Toaster (vtable 18360) a failed lookup takes the anim of its
		// current pose, as this build's animData (Jx) picks it: Ix (fullPose),
		// then zf (VidAnimData::getAnimIdForPose) on its anims (+208) with
		// +152, +148 and its id +8 -- its own air pose.
		["a=Hx(g,XB(c[(c[h>>2]|0)+72>>2]|0)|0)|0;if((a|0)==-1){l=b;return}",
			"a=Hx(g,XB(c[(c[h>>2]|0)+72>>2]|0)|0)|0;if((a|0)==-1)if((c[g>>2]|0)==18360)a=bs_pose_anim(g)|0;if((a|0)==-1){l=b;return}"],
		["function Cp(a,b){",
			"function bs_pose_anim(a){a=a|0;var d=0,e=0,f=0;d=c[a+208>>2]|0;if(!d)return -1;f=l;l=l+16|0;c[f>>2]=c[a+148>>2];" +
			"e=zf(d,Ix(a)|0,c[a+152>>2]|0,f,c[a+8>>2]|0)|0;l=f;return e|0}" +
			"function Cp(a,b){"],
		// The Toaster's item cards, as the desktop modules' item_tooltip /
		// key_val (TOASTER_ANCIENT_SHELLS.md "Round 24"; USER-REPORTED
		// 2026-11-14, relayed: "the toaster items in the inventory still don't
		// have the stat descriptions. it should show the damage and stuff and
		// range"). C7 is this build's ItemToolTip::ItemToolTip(tooltip b, ...):
		// after its "Slot" line (V7, ToolTip::addKeyValLabel; "Slot" at
		// 121631) it switches on the item class (desc, at b +52, +28) and has
		// no case for TELEPORTTHROW 15, KICK 17 or STAR 18. bs_card adds their
		// lines there through D7 (ItemToolTip::addBasePropLabel: name, value,
		// second value or -1, bonus; the item's bonuses are C7's per-stat
		// sums k: +36 STAT_DAMAGE 9, +52 STAT_RANGE 13), from the
		// description's obj[0] (+144, count +148; mindamage +20, maxdamage
		// +24, lifetime +28, speed +32): Kick Damage and Range 35 (this build
		// keeps the stock reach for every tier: the desktop modules' 2x / 2.5x
		// reach is not done here), Star Damage and Duration 3000, Teleport
		// Range speed * lifetime / 256 ("Damage" 121636, "Range" 121740,
		// "Duration" 121731).
		["V7(b,121631,r,1,u,u)}u=c[d>>2]|0;switch(c[u+28>>2]|0){",
			"V7(b,121631,r,1,u,u)}bs_card(b,c[d>>2]|0,k);u=c[d>>2]|0;switch(c[u+28>>2]|0){"],
		["function C7(b,d,e,f,g){",
			"function bs_card(b,u,k){b=b|0;u=u|0;k=k|0;var t=0,o=0;if(!u)return;t=c[u+28>>2]|0;" +
			"if((t|0)!=15)if((t|0)!=17)if((t|0)!=18)return;if((c[u+148>>2]|0)<=0)return;o=c[c[u+144>>2]>>2]|0;if(!o)return;" +
			"if((t|0)==15){D7(b,121740,(O(c[o+32>>2]|0,c[o+28>>2]|0)|0)>>8,-1,c[k+52>>2]|0);return}" +
			"D7(b,121636,c[o+20>>2]|0,c[o+24>>2]|0,c[k+36>>2]|0);" +
			"if((t|0)==17)D7(b,121740,35,-1,c[k+52>>2]|0);else D7(b,121731,3000,-1,0)}" +
			"function C7(b,d,e,f,g){"],
		// The Toaster's air jumps back when its kick combo completes, as the
		// desktop modules' kick_update (TOASTER_ANCIENT_SHELLS.md "Round 22";
		// USER-REQUESTED 2026-11-14, relayed: "Can u make it so that when teh
		// toaster fully completes a combo, he gets all of his air jumps
		// back"). wt is this build's KickAction::update(action b, time d, dt e)
		// (KickAction's vtable 27868, slot 4, through table uc): on the third
		// kick's (chain index +152 is 2) first connecting frame it starts the
		// finisher lunge (its timer +160 goes from -1 to 200). Then a Toaster
		// owner's (action +4; vtable 18360) air jumps left (+632) go back to
		// its maximum (+628), as this build's resetAirActions (vl) does on
		// landing. Round 29: and the server is told (bsFinisher -> finisher:
		// "/__barsteak finisher"), which pays the Leech for that hit.
		["function wt(b,d,e){",
			"function wt(b,d,e){b=b|0;d=d|0;e=e|0;var g=0,r=0,o=0;g=c[b+160>>2]|0;r=wt_bs(b,d,e)|0;" +
			"if((g|0)<0)if((c[b+160>>2]|0)>0)if((c[b+152>>2]|0)==2){o=c[b+4>>2]|0;if(o|0)if((c[o>>2]|0)==18360){c[o+632>>2]=c[o+628>>2]|0;bsFinisher(o|0)|0}}" +
			"return r|0}" +
			"function wt_bs(b,d,e){"],
		// The server's extra hits drawn as the player's own, as the desktop
		// modules' damage_view (TOASTER_ANCIENT_SHELLS.md "Round 20" and "Round
		// 21"; USER-APPROVED 2026-11-14, relayed: "Client-module fix"; then
		// "the extra hit comes late it should come at the same time as teh
		// first one"). qca is this build's WorldView::handleDamage(view b,
		// object d, value e, crit f, mitigated g, owner h, x i, y j, effect k):
		// the one function reading the hideAllyHitDamage option (its string at
		// 130013); a number is "mine" when h equals the object's vtable slot 2
		// result +164.
		// * The server's marked copy ("barsteak.ownhit", retail_game.gd
		//   OWN_HIT_MARKER) gets that owner and no effect, and is drawn only
		//   when bsMarked says so (round 23: not in a room where the numbers
		//   are drawn here at the kick).
		// * The player's own hit, when localExtra says it is a Toaster's kick
		//   hit the server deals an extra hit on: that many more numbers at
		//   once, (16, -16) apart, white.
		["function qca(b,d,e,f,g,h,i,j,k){",
			"function qca(b,d,e,f,g,h,i,j,k){b=b|0;d=d|0;e=e|0;f=f|0;g=g|0;h=h|0;i=i|0;j=j|0;k=k|0;var w=0,n=0,q=0;" +
			"if(d|0)if(k|0)if((a[k>>0]|0)==98)if(bsOwnHit(k|0)|0){w=sc[c[(c[d>>2]|0)+8>>2]&1023](d)|0;if(w|0)h=c[w+164>>2]|0;" +
			"e=bsMarked(d|0,e|0)|0;if((e|0)>0)qca_bs(b,d,e,f,g,h,i,j,0);return}" +
			"qca_bs(b,d,e,f,g,h,i,j,k);n=bsLocalExtra(b|0,d|0,e|0,h|0)|0;" +
			"while((q|0)<(n|0)){q=q+1|0;qca_bs(b,d,e,f,g,h,i+(q<<4)|0,j-(q<<4)|0,0)}return}" +
			"function qca_bs(b,d,e,f,g,h,i,j,k){"],
		["function Nfa(b,d,e,f){",
			"function bs_ii(i,a){i=i|0;a=a|0;return sc[i&1023](a)|0}" +
			"function bs_iii(i,a,b){i=i|0;a=a|0;b=b|0;return tc[i&511](a,b)|0}" +
			// write_state in the desktop library: of the server world's rows in
			// a state reply (WorldState +4 -> SubWorldState: rows +4, count +8;
			// row +4 -> Properties: has-bits +176, hit points +52), only the
			// ones with hit points stay (a row below 0 too: only -1, "no hit
			// points", goes; USER-DECIDED 2026-11-11 ("Module update"): the Star Cathedral head, the Elite Underground Base and Elite Temple of the Lost bosses show no HP, as live ("so the players can see how much dmg they've done but not how much hp the boss has"): the server publishes the live placeholder 1 and credits from the client's own number below 0, which the original client writes into its state reply (only -1 means no hit points). Servers read the capability from report 136 (negative-rows=1).); a dropped row is cleared (vtable slot
			// 4) and kept in the list's spare tail, which still owns it.
			// A kept row is compact (report 136 "compact-rows=1"; tl-mid session,
			// 2026-11-29), as the desktop modules' write_state: its Properties
			// cleared (vtable slot 4) but for the hit points +52 and their
			// maximum +56 (has-bits 4096 and 8192), the only fields the server
			// reads from a row, so it can show every zombie of the Temple mid
			// (USER-REQUESTED 2026-11-29).
			"function bs_state(s){s=s|0;var w=0,r=0,n=0,i=0,o=0,p=0,k=0,h=0,m=0,q=0;w=c[s+4>>2]|0;if(!w)return;r=c[w+4>>2]|0;n=c[w+8>>2]|0;" +
			"while((i|0)<(n|0)){o=c[r+(i<<2)>>2]|0;p=c[o+4>>2]|0;k=0;if(p|0)if(c[p+176>>2]&4096|0)if((c[p+52>>2]|0)!=-1)k=1;" +
			"if(k|0){h=c[p+52>>2]|0;m=c[p+56>>2]|0;q=c[p+176>>2]&12288;Dc[c[(c[p>>2]|0)+16>>2]&2047](p);c[p+52>>2]=h;c[p+56>>2]=m;c[p+176>>2]=q;i=i+1|0}" +
			"else{Dc[c[(c[o>>2]|0)+16>>2]&2047](o);n=n+-1|0;k=c[r+(n<<2)>>2]|0;c[r+(n<<2)>>2]=o;c[r+(i<<2)>>2]=k}}" +
			"c[w+8>>2]=n;return}" +
			"function Nfa(b,d,e,f){b=b|0;d=d|0;e=e|0;f=f|0;if(bsDelta(b|0,d|0,e|0,f|0)|0)return;Nfa_bs(b,d,e,f);bsAfterDelta(b|0)|0;return}" +
			"function Nfa_bs(b,d,e,f){"],
		// The state reply (ServerDeltaAck.worldstate, asked for with each Delta)
		// carries combat objects only, as the desktop library's write_state
		// makes it: scenery and draw-only objects made it 142943 bytes in
		// egy_run@boss (MEASURED 2026-11-09), several times a second.
		["Ec[f&1023](i,k);CM(c[b+60>>2]|0,13,h);", "Ec[f&1023](i,k);bs_state(k);CM(c[b+60>>2]|0,13,h);"],
		["function Afa(a){", "function Afa(a){a=a|0;bsKilled(a|0)|0;Afa_bs(a);return}function Afa_bs(a){"],
		["function Xk(b,d,e,f,g,h,i,j,k,l){",
			"function Xk(b,d,e,f,g,h,i,j,k,l){b=b|0;d=d|0;e=e|0;f=f|0;g=g|0;h=h|0;i=i|0;j=j|0;k=k|0;l=l|0;" +
			"if(bsNoHit()|0)if((c[d>>2]|0)>0)c[d>>2]=100000000;Xk_bs(b,d,e,f,g,h,i,j,k,l);return}" +
			"function Xk_bs(b,d,e,f,g,h,i,j,k,l){"],
		// Drawing, as the desktop library hooks it (see "drawing" below):
		// WorldView::draw (wba), WorldView::drawObject (Fba),
		// MapInfo::getTouching (mi), WorldView::drawAnimatedImage (Sba) and
		// FrameElement::draw (GN). bs_add puts an object in getTouching's
		// result (an unordered_set<WorldObject*>; its insert is inlined in mi,
		// and this is that code). bsOn is set while a sprite with a scale or a
		// flash is drawn, so other elements cost no call.
		// bsWorldDrawn: after the world is drawn (smooth motion puts every
		// object back where its steps left it; see "smooth motion" below).
		["function wba(d,e){", "function wba(d,e){d=d|0;e=e|0;bsWorldDraw(d|0)|0;wba_bs(d,e);bsWorldDrawn(d|0)|0;return}function wba_bs(d,e){"],
		// Smooth motion (see "smooth motion" below). WorldClient::doTimePasses
		// (Cja): when the runtime has taken this frame's steps (each one a call
		// of the original, bs_Cja), the original does not run again.
		["function Cja(a){", "function Cja(a){a=a|0;if(bsTimePasses(a|0)|0)return;Cja_bs(a);return}function Cja_bs(a){"],
		// GraphicsOptions: its constructor (P$), refresh (O$) and
		// handleResetToDefaults (N$), each followed by the runtime's row.
		["function P$(b){", "function P$(b){b=b|0;P$_bs(b);bsGraphics(b|0,0)|0;return}function P$_bs(b){"],
		["function O$(b){", "function O$(b){b=b|0;O$_bs(b);bsGraphics(b|0,1)|0;return}function O$_bs(b){"],
		["function N$(b){", "function bs_vi(i,a){i=i|0;a=a|0;Dc[i&2047](a);return}" +
			"function N$(b){b=b|0;N$_bs(b);bsGraphics(b|0,2)|0;return}function N$_bs(b){"],
		["function Fba(b,d){", "function Fba(b,d){b=b|0;d=d|0;if(bsDraw(b|0,d|0)|0)return;Fba_bs(b,d);return}function Fba_bs(b,d){"],
		["function Sba(b,d,e){", "function Sba(b,d,e){b=b|0;d=d|0;e=e|0;bsAnim(b|0,d|0,e|0)|0;Sba_bs(b,d,e);bsAnimEnd()|0;return}function Sba_bs(b,d,e){"],
		["function GN(a,b,e,f,g,h,i,j){",
			"function bs_on(v){v=v|0;bsOn=v;return}" +
			"function GN(a,b,e,f,g,h,i,j){a=a|0;b=b|0;e=e|0;f=f|0;g=g|0;h=h|0;i=i|0;j=j|0;" +
			"if(bsOn|0){a=bsElem(a|0)|0;i=bsColor(i|0)|0}GN_bs(a,b,e,f,g,h,i,j);return}" +
			"function GN_bs(a,b,e,f,g,h,i,j){"],
		["function mi(a,b,d,e,f,h,i,j){",
			"function bs_add(i,t){i=i|0;t=t|0;var a=0,o=0,p=0,q=0,y=0,z=0,C=0,D=0,E=0,F=0,G=0,H=0,I=0,J=0,K=0,L=0.0,M=0.0,P=0,Q=0,R=0,S=0,T=0;" +
			"a=i+4|0;o=i+12|0;p=i+16|0;q=i+8|0;z=O(t,1540483477)|0;y=(O(z>>>24^z,1540483477)|0)^1866966612;z=O(y>>>13^y,1540483477)|0;y=z>>>15^z;" +
			"z=c[a>>2]|0;C=(z|0)==0;d:do if(!C){D=z+-1|0;E=(D&z|0)==0;if(!E)if(y>>>0<z>>>0)F=y;else F=(y>>>0)%(z>>>0)|0;else F=D&y;" +
			"G=c[(c[i>>2]|0)+(F<<2)>>2]|0;if(!G)H=F;else{if(E){E=G;while(1){E=c[E>>2]|0;if(!E){H=F;break d}I=c[E+4>>2]|0;" +
			"if(!((I|0)==(y|0)|(I&D|0)==(F|0))){H=F;break d}if((c[E+8>>2]|0)==(t|0))return}}else J=G;while(1){J=c[J>>2]|0;if(!J){H=F;break d}" +
			"E=c[J+4>>2]|0;if((E|0)!=(y|0)){if(E>>>0<z>>>0)K=E;else K=(E>>>0)%(z>>>0)|0;if((K|0)!=(F|0)){H=F;break d}}" +
			"if((c[J+8>>2]|0)==(t|0))return}}}else H=0;while(0);G=e8a(12)|0;c[G+8>>2]=t;c[G+4>>2]=y;c[G>>2]=0;" +
			"L=+(((c[o>>2]|0)+1|0)>>>0);M=+g[p>>2];do if(C|M*+(z>>>0)<L){E=z<<1|(z>>>0<3|(z+-1&z|0)!=0)&1;D=~~+N(+(L/M))>>>0;" +
			"ji(i,E>>>0<D>>>0?D:E);E=c[a>>2]|0;D=E+-1|0;if(!(D&E)){P=E;Q=D&y;break}if(y>>>0<E>>>0){P=E;Q=y}else{P=E;Q=(y>>>0)%(E>>>0)|0}}" +
			"else{P=z;Q=H}while(0);z=(c[i>>2]|0)+(Q<<2)|0;y=c[z>>2]|0;if(!y){c[G>>2]=c[q>>2];c[q>>2]=G;c[z>>2]=q;z=c[G>>2]|0;" +
			"if(z|0){C=c[z+4>>2]|0;z=P+-1|0;do if(!(z&P))R=C&z;else{if(C>>>0<P>>>0){R=C;break}R=(C>>>0)%(P>>>0)|0}while(0);" +
			"S=(c[i>>2]|0)+(R<<2)|0;T=56}}else{c[G>>2]=c[y>>2];S=y;T=56}if((T|0)==56)c[S>>2]=G;c[o>>2]=(c[o>>2]|0)+1;return}" +
			"function mi(a,b,d,e,f,h,i,j){a=a|0;b=b|0;d=d|0;e=e|0;f=f|0;h=h|0;i=i|0;j=j|0;mi_bs(a,b,d,e,f,h,i,j);" +
			"if((b|0)==2)bsCull(a|0,d|0,e|0,f|0,h|0,i|0,j|0)|0;return}" +
			"function mi_bs(a,b,d,e,f,h,i,j){"],
		// A create of an id the subworld already holds: the client's insert
		// (SubWorld::addObject's Ly/rz, both instances) logs "Duplicate object
		// insertion" and aborts. As the desktop library skips such a create
		// (ForeignSubWorld::handleCreate), the insert returns instead; the
		// object already there stays (the main session: it hit the user on
		// Oracle with the lobby's spawn object 1999999).
		["}while(0);a[f>>0]=a[65707]|0;Vc(J_a(Vc(Vc(Vc(Vc(166216,f,1)|0,156754,1)|0,77083,11)|0,134795,1)|0,108)",
			"}while(0);l=e;return;a[f>>0]=a[65707]|0;Vc(J_a(Vc(Vc(Vc(Vc(166216,f,1)|0,156754,1)|0,77083,11)|0,134795,1)|0,108)", 2],
		// DialogButton's mouse handler (aD): on a release over a pressed
		// button, after its click sound and before its handlers, the key
		// master's buttons (the runtime's own, which have no handlers) act.
		["VM(i,111890,0,d,0.0,0.0);i=c[b+48>>2]|0;h=c[b+52>>2]|0;",
			"VM(i,111890,0,d,0.0,0.0);if(bsButton(b|0)|0){l=e;return 1}i=c[b+48>>2]|0;h=c[b+52>>2]|0;"],
		// Name colours, as the desktop library's chat_line / name_texture:
		// USER-STATED 2026-11-09, the server's own lines (username BarSteak, no
		// accountid) name in hot pink; USER-DECIDED 2026-11-11 ("Yes, magenta"),
		// the server owner's name (the "ownerid" accounts) magenta #FF00FF in
		// chat lines and over their character. MEASURED in this build:
		// ChatWindow::ChatLine is EX(line, entry) (Chat username* +4,
		// accountid* +8, has-bits +32; the name Label is the line's first child,
		// children +32/+36); WorldView::getNameTexture is Iba(view, object)
		// (PlayerData: object +96 ? object+12 : default, +84; accountid* +4,
		// has-bits +20; desaturated by 0.35 (m9) unless object +188 bit 4096;
		// friend green from UserLinks _8/d9; cached by name, level and that bit,
		// so the returned texture is recoloured, and one an earlier owner left
		// magenta goes back). USER-REQUESTED 2026-11-18: admins who are not the
		// owner (the "adminid" accounts, bsAdmin) rose #FF8FB1 (-28751), the
		// client's own CHAT_ANNOUNCE colour, in both; the owner's magenta wins. TextTexture::setColor is _N (colour +16, no-op
		// when unchanged); this build has no Label::setColor, so bs_lblc sets
		// the Label's colour (+60) and _N on each of its textures (+84/+88).
		["function EX(b,d){",
			"function bs_lblc(b,f){b=b|0;f=f|0;var i=0,j=0;c[b+60>>2]=f;i=c[b+84>>2]|0;j=c[b+88>>2]|0;" +
			"while((i|0)!=(j|0)){if(c[i>>2]|0)_N(c[i>>2]|0,f);i=i+4|0}return}" +
			"function EX(b,d){b=b|0;d=d|0;var h=0,k=0;EX_bs(b,d);h=c[d+32>>2]|0;if(!(h&1))return;" +
			"if((c[b+36>>2]|0)==(c[b+32>>2]|0))return;if(!(h&2)){if(bsServer(c[d+4>>2]|0)|0)k=-38476}" +
			"else if(bsOwner(c[d+8>>2]|0)|0)k=-65281;else if(bsAdmin(c[d+8>>2]|0)|0)k=-28751;if(k|0)bs_lblc(c[c[b+32>>2]>>2]|0,k);return}" +
			"function EX_bs(b,d){"],
		["function Iba(b,e){",
			"function Iba(b,e){b=b|0;e=e|0;var t=0,p=0,s=0,g=0,k=0,o=0;t=Iba_bs(b,e)|0;if(!t)return t|0;" +
			"p=c[((c[e+96>>2]|0)?(e+12|0):(c[40702]|0))+84>>2]|0;if(c[p+20>>2]&1){s=c[p+4>>2]|0;o=bsOwner(s|0)|0;if(!o)if(bsAdmin(s|0)|0)o=2}" +
			"g=c[t+16>>2]|0;if(!bsDM){bsDM=m9(-65281,.35)|0;bsDA=m9(-28751,.35)|0}if((o|0)==1)k=-65281;else if((o|0)==2)k=-28751;" +
			"else{if((g|0)!=-65281)if((g|0)!=(bsDM|0))if((g|0)!=-28751)if((g|0)!=(bsDA|0))return t|0;" +
			"k=-1;if(c[p+20>>2]&1)if((d9(_8()|0,(a[s+11>>0]|0)<0?c[s>>2]|0:s)|0)&2)k=-16711936}" +
			"if(!(c[e+188>>2]&4096))k=m9(k,.35)|0;_N(t,k);return t|0}" +
			"function Iba_bs(b,e){"],
		["return{__GLOBAL__I_000101:",
			"return{bs_cl:cl,bs_Oza:Oza,bs_wza:wza,bs_jya:jya,bs_Uxa:Uxa,bs_CM:CM,bs_BM:BM,bs_yw:yw,bs_rKa:rKa,bs_Ia:$Ia," +
			"bs_Xk:Xk,bs_dl:dl,bs_ul:ul,bs_k:_k,bs_ii:bs_ii,bs_iii:bs_iii," +
			"bs_Th:Th,bs_UO:UO,bs_ZM:ZM,bs_JN:JN,bs_wO:wO,bs_mO:mO,bs_fO:fO,bs_add:bs_add,bs_on:bs_on," +
			"bs_rY:rY,bs_bD:bD,bs_cD:cD,bs_WD:WD,bs_bE:bE,bs_nC:nC,bs_hG:hG,bs_YF:YF,bs_dG:dG,bs_iia:iia,bs_uY:uY,bs_Hra:Hra,bs_Eoa:Eoa," +
			"bs_Cja:Cja_bs,bs_af:af,bs_Bja:Bja,bs_e8a:e8a,bs_uZ:uZ,bs_H$:H$,bs_o1:o1,bs_aaa:aaa,bs_baa:baa,bs_F9:F9,bs_vi:bs_vi," +
			"__GLOBAL__I_000101:"],
	];
	let active = false;

	// A client WebBreak has patched. WebBreak (github.com/pjrje4/WebBreak, by
	// Dr. Jekyll: SBPE's plugins for this web client, which a player loads
	// themself) renames each function it hooks to NAME_wbo and calls it
	// through a wrapper it declares right after "use asm" (beta 2: qca and Fba
	// among them). MEASURED 2026-11-15: three of the edits then matched
	// nothing and the client played on the official servers. USER-REQUESTED
	// 2026-11-15 ("can we make the installation process easier? perhaps
	// adding a button to the itch.io to install web sbpe?"): for such a
	// client, an edit of a function WebBreak renamed goes to the renamed
	// original (so WebBreak's wrapper calls BarSteak's, which calls the
	// original), and the imports go after WebBreak's wrappers. Nothing of
	// WebBreak's is in this file; a stock client gets EDITS unchanged.
	function editsFor(text) {
		if (!text.includes("WebBreak._wrap(")) return EDITS;
		return EDITS.map(([from, to, times]) => {
			if (text.includes(from)) return [from, to, times];
			const asm = "\"use asm\";";
			if (from.startsWith(asm) && to.startsWith(asm)) return [from.slice(asm.length), to.slice(asm.length), times];
			const head = /^function ([\w$]+)\(/.exec(from);
			if (!head || !text.includes("function " + head[1] + "_wbo(")) return [from, to, times];
			const name = new RegExp("(^|[^\\w$])" + head[1].replace(/\$/g, "\\$") + "(?=(?:_bs)?\\()", "g");
			return [from.replace(name, "$1" + head[1] + "_wbo"), to.replace(name, "$1" + head[1] + "_wbo"), times];
		});
	}

	function edit(text) {
		const edits = editsFor(text);
		if (edits !== EDITS) console.log("[BarSteak] WebBreak's client: BarSteak's edits go under WebBreak's hooks");
		for (const [from, , times = 1] of edits) {
			if (text.split(from).length !== times + 1) {
				console.warn("[BarSteak] This StarBreak client version is not supported; playing on the official servers.");
				return text;
			}
		}
		for (const [from, to] of edits) text = text.split(from).join(to);
		active = true;
		console.log("[BarSteak] Client ready for the BarSteak server (" + bridge() + ")");
		return text;
	}

	// --- this browser's own key ---------------------------------------------------
	// A guest account has no password: its saved token is all that leads back
	// to it, and a refused or forgotten token left the character behind for a
	// new guest (2026-11-10: the user's Spark91031 became Spark92601). The
	// bridge gives a browser its own guest back for this key (message 137,
	// first on every socket; WebAccounts.guest_for_device). Random, made
	// once, kept beside the saved login, sent to the BarSteak bridge only.
	function device() {
		try {
			let key = localStorage.getItem("barsteak:device");
			if (!/^[0-9a-f]{32}$/.test(key || "")) {
				key = Array.from(crypto.getRandomValues(new Uint8Array(16)), byte => byte.toString(16).padStart(2, "0")).join("");
				localStorage.setItem("barsteak:device", key);
			}
			return key;
		} catch (error) { return ""; }
	}

	// --- why a sign-in or sign-up was refused, on the page -----------------------
	// The client shows its own text for a refusal's code ("Unknown Error 4"),
	// never the reason the bridge gives (LoginResponse.error_). MEASURED on live
	// 2026-11-10: three LOGINs refused, the user: "right now that doesnt
	// twork". The bridge's frames are only read here (a LoginResponse 4 or a
	// RegisterResponse 5 with a code), never changed; the reason shows above
	// the game.
	const REFUSALS = {4: "Names are 3-16 letters, digits or _ (no spaces).", 5: "Passwords are 8-128 characters.",
		6: "Wrong name or password.", 7: "That e-mail already has a BarSteak account.",
		8: "That name is taken: pick another, or LOGIN if it is yours.", 25: "Too many tries: wait a few minutes."};
	function noticeRefusal(data) {
		if (!(data instanceof ArrayBuffer) || data.byteLength < 6) return;
		const bytes = new Uint8Array(data);
		if (bytes[0] !== 4 && bytes[0] !== 5) return;
		const list = fields(bytes, 5, bytes.length);
		const code = (list.find(([n, w]) => n === 1 && w === 0) || [0, 0, 0])[2];
		if (!code) return;
		const said = bytes[0] === 4 ? list.find(([n, w]) => n === 10 && w === 2) : null;
		const words = (said ? new TextDecoder().decode(bytes.subarray(said[2][0], said[2][1])) : "") || REFUSALS[code] || "";
		if (words) notice((bytes[0] === 5 ? "REGISTER: " : "LOGIN: ") + words);
	}
	function notice(words) {
		const show = () => {
			let note = document.getElementById("barsteak-notice");
			if (!note) {
				note = document.createElement("div");
				note.id = "barsteak-notice";
				note.style.cssText = "position:fixed;left:0;right:0;top:0;z-index:99999;padding:10px 16px;background:#ff9b00;color:#111;" +
					"font:15px/1.4 system-ui,sans-serif;text-align:center;cursor:pointer";
				note.onclick = () => note.remove();
				(document.body || document.documentElement).appendChild(note);
			}
			note.textContent = words + "  (click to close)";
			clearTimeout(note.__timer);
			note.__timer = setTimeout(() => note.remove(), 30000);
		};
		if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", show); else show();
	}

	// --- the player's own StarBreak name ----------------------------------------
	// USER-REQUESTED 2026-11-11 (relayed): "ca u make web accounts also use
	// their rela starbreak name? and register them as such?". When this
	// browser has played official StarBreak, the official client keeps its
	// login in this page's storage: "LocalStorage.pb", key/value pairs (MEASURED:
	// accountId, username, secret, settings; BarSteak's own copy is under
	// "barsteak:"). Its "username" is the player's StarBreak name. Only that
	// name is read -- never the login's secret -- and it goes only to the
	// BarSteak bridge (message 144, beside 137), which names a new guest by it
	// when the name is free; it is a suggestion, never a sign-in.
	function officialName() {
		let raw = "";
		try { raw = localStorage.getItem("LocalStorage.pb") || ""; } catch (error) { return ""; }
		if (!raw) return "";
		let bytes;
		try { bytes = Uint8Array.from(atob(raw), c => c.charCodeAt(0)); } catch (error) { return ""; }
		const text = range => new TextDecoder().decode(bytes.subarray(range[0], range[1]));
		for (const [number, wire, value] of fields(bytes, 0, bytes.length)) {
			if (number !== 1 || wire !== 2) continue;
			const entry = fields(bytes, value[0], value[1]);
			const key = entry.find(([n, w]) => n === 1 && w === 2), val = entry.find(([n, w]) => n === 2 && w === 2);
			if (key && val && text(key[2]) === "username") return text(val[2]).trim().slice(0, 32);
		}
		return "";
	}

	// --- what goes wrong in the page, told to the bridge -----------------------
	// A player's console is out of reach, and a client that stops leaves only
	// silence in the servers' logs. The client's own fatal and error lines
	// ("F ServerConnection.cc:136] ..."), uncaught errors, this runtime's
	// failures and a main loop that stopped go to the bridge as message 138
	// (text), which logs them and sends nothing on. Each distinct line three
	// times at most, 60 in all.
	let bridgeSocket = null;
	const trouble = [], told = new Map();
	let toldCount = 0;
	function flushTrouble() {
		while (trouble.length && bridgeSocket && bridgeSocket.readyState === 1) {
			const bytes = new TextEncoder().encode(trouble.shift()).subarray(0, 600), frame = new Uint8Array(5 + bytes.length);
			frame[0] = 138;
			frame[3] = bytes.length >> 8; frame[4] = bytes.length & 255;
			frame.set(bytes, 5);
			try { bridgeSocket.send(frame.buffer); } catch (error) { break; }
		}
	}
	function tell(text) {
		if (!active || toldCount >= 60) return;
		text = String(text).slice(0, 500);
		const seen = (told.get(text) || 0) + 1;
		told.set(text, seen);
		if (seen > 3) return;
		toldCount++;
		trouble.push(text);
		if (trouble.length > 60) trouble.shift();
		flushTrouble();
	}
	for (const level of ["log", "warn", "error"]) {
		const original = console[level];
		console[level] = function (...words) {
			try {
				const line = typeof words[0] === "string" ? words[0] : "";
				if (/^[FE] [\w.]+:\d+\]/.test(line) || line.startsWith("exception thrown") || line.startsWith("[BarSteak] ") && level !== "log")
					tell(words.map(word => word instanceof Error ? word.stack || word.message : String(word)).join(" "));
			} catch (error) { /* reporting must never break the page */ }
			return original.apply(this, words);
		};
	}
	window.addEventListener("error", event => tell("uncaught: " + event.message + " @" + String(event.filename || "").split("/").pop().slice(0, 40) + ":" + event.lineno + ":" + event.colno));
	window.addEventListener("unhandledrejection", event => tell("unhandled: " + (event.reason && (event.reason.stack || event.reason.message) || event.reason)));

	// --- the desktop library's BarSteak side, for this build -------------------
	// + the Toaster 18360 and the Ancient 16452 (their typeinfo names 7Toaster / 7Ancient,
	// found as the five above were; USER-REPORTED 2026-11-13: "when ur a toaster the game thinks ur a spark")
	const SHELLS = new Set([17780, 18692, 16784, 17448, 17116, 18360, 16452]);
	const CHARACTER_BYTES = 124, ACCOUNT_BYTES = 36, TIME_BYTES = 16;
	const REPORT_MS = 100;

	function varint(bytes, at) {
		let value = 0, shift = 0;
		while (at[0] < bytes.length) {
			const byte = bytes[at[0]++];
			value += (byte & 0x7f) * 2 ** shift;
			shift += 7;
			if (!(byte & 0x80)) return value;
		}
		at[0] = -1;
		return 0;
	}
	// [number, wire, value (number, or [start, end] for wire 2)] per field.
	function fields(bytes, start, end) {
		const out = [], at = [start];
		while (at[0] >= 0 && at[0] < end) {
			const tag = varint(bytes, at);
			if (at[0] < 0) break;
			const wire = tag & 7, number = Math.floor(tag / 8);
			if (wire === 0) out.push([number, 0, varint(bytes, at)]);
			else if (wire === 2) {
				const size = varint(bytes, at);
				out.push([number, 2, [at[0], at[0] + size]]);
				at[0] += size;
			} else if (wire === 1) at[0] += 8;
			else if (wire === 5) at[0] += 4;
			else break;
		}
		return out;
	}
	// The control message: [action, argument], or null for an ordinary Delta.
	function control(bytes, start, length) {
		for (const [number, wire, value] of fields(bytes, start, start + length)) {
			if (number !== 6 || wire !== 2) continue;
			const inner = fields(bytes, value[0], value[1]);
			if (!inner.some(([n, w, v]) => n === 5 && w === 0 && v === 0x4253)) return null;
			const text = inner.find(([n, w]) => n === 6 && w === 2);
			const words = text ? new TextDecoder().decode(bytes.subarray(text[2][0], text[2][1])) : "";
			const split = words.indexOf("\n");
			return split < 0 ? ["", ""] : [words.slice(0, split), words.slice(split + 1)];
		}
		return null;
	}

	const R = window.__BarSteak = window.BarSteakRuntime = {
		version: RUNTIME,
		noHit: 0,
		lastReport: 0,
		api() { return window.Module && window.Module.asm; },
		world(wc) { return window.HEAP32[(wc + 72) >> 2]; },
		player(world) { return world ? window.HEAP32[(world + 672) >> 2] : 0; },
		isShell(player) { return !!player && SHELLS.has(window.HEAP32[player >> 2]); },
		// Round 21: the extra hits drawn here, with the kick's own number. The
		// server tells this module the worn Kick's Extra Hit ("extrahit") and
		// the room's objects it deals none on ("noextra": damage pools, hidden
		// bosses). A kick hit: the local player (WorldClient +72 -> world +672)
		// is a Toaster (18360) not in its Star (Toaster::doStar, this build's
		// Am: its countdown at +744 is 0) whose current action (+316, as this
		// build's Kick::doUse ut reads it) is a kick (KickAction, 27868), the
		// number its own (owner = vtable slot 2 +164), the object (its id at
		// +8) not in the list.
		// Round 23 (USER-REPORTED 2026-11-14: the late copy still drawn,
		// "makign the toaster have 3 hits"): round 21 matched each marked copy's
		// value against the numbers drawn here, per object, within 1.5 s; the
		// server's copies are not one per kick (its credit low is set before
		// earlier copies land, so a kick is credited in parts, and a part past
		// KICK_CREDIT_MS gets no extra), the leftovers expired and later copies
		// were drawn whole, late. Now, in a room where this module has drawn an
		// extra hit, no marked copy is drawn (markedExtra returns 0); only when
		// no copy at all arrives within 3 s of a number drawn here does it stop
		// drawing them, and draw copies, until the next copy comes. A new
		// "noextra" list (each room) starts over.
		extraHit: 0, noExtra: new Set(), extraDrawn: false, extraWaiting: 0, extraPaused: false, wc: 0,
		// Round 29 (USER-REQUESTED 2026-11-16, relayed: "Make toaster only
		// leech on the last hit of its combo. And make sure th eleech always
		// gets counted"): wt's third kick connecting, for this client's own
		// Toaster (WorldClient +72 -> world +672): the reserved chat line the
		// server pays the finisher's Leech on, whether or not it credits the
		// hit, as the desktop modules' kick_update.
		finisher(owner) {
			try {
				if (this.wc && owner && this.player(this.world(this.wc)) === owner) this.sendText(this.wc, "/__barsteak finisher");
			} catch (error) {}
			return 0;
		},
		expireExtra(now) {
			if (this.extraWaiting && now - this.extraWaiting > 3000) { this.extraPaused = true; this.extraWaiting = 0; }
		},
		localExtra(view, object, value, owner) {
			try {
				const now = performance.now();
				this.expireExtra(now);
				if (this.extraHit <= 0 || value <= 0 || !object || !this.wc) return 0;
				const I = window.HEAP32, A = this.api();
				if (this.extraPaused || this.noExtra.has(I[(object + 8) >> 2] >>> 0)) return 0;
				const player = this.player(this.world(this.wc));
				if (!player || player === object || I[player >> 2] !== 18360 || I[(player + 744) >> 2] > 0) return 0;
				const action = I[(player + 316) >> 2];
				if (!action || I[action >> 2] !== 27868) return 0;
				const world = A.bs_ii(I[(I[object >> 2] + 8) >> 2], object);
				if (!world || (I[(world + 164) >> 2] >>> 0) !== (owner >>> 0)) return 0;
				const count = Math.min(this.extraHit, 4);
				this.extraDrawn = true;
				if (!this.extraWaiting) this.extraWaiting = now;
				return count;
			} catch (error) { failed("extra hit", error); return 0; }
		},
		markedExtra(object, value) {
			this.expireExtra(performance.now());
			this.extraWaiting = 0;
			const resumed = this.extraPaused;
			this.extraPaused = false;
			return this.extraDrawn && !resumed ? 0 : value;
		},
		// qca's marker test (the server's extra hits): the C string at `p` is "barsteak.ownhit"
		ownHit(p) {
			const U = window.HEAPU8, want = "barsteak.ownhit";
			for (let i = 0; i < want.length; i++) if (U[p + i] !== want.charCodeAt(i)) return 0;
			return U[p + want.length] === 0 ? 1 : 0;
		},
		worldTime(player) {
			const I = window.HEAP32, A = this.api();
			const sub = A.bs_ii(I[(I[player >> 2] + 12) >> 2], player);
			return sub ? I[(sub + 8) >> 2] : 0;
		},
		delta(wc, type, payload, length) {
			if (type !== 12 || length <= 0 || length > 1048576) return 0;
			const found = control(window.HEAPU8, payload, length);
			if (!found) {
				// a CreatePlayer (Delta field 4: travel, a refresh, a respawn):
				// the server has forgotten its copies of the kit reports
				try {
					if (fields(window.HEAPU8, payload, payload + length).some(([n, w]) => n === 4 && w === 2)) this.forgetReports();
				} catch (error) { failed("reading a Delta", error); }
				return 0;
			}
			if (found[0] !== "enemyhit") console.debug("[BarSteak] control " + found[0] + " " + found[1]);
			try { this.control(wc, found[0], found[1]); } catch (error) { console.warn("[BarSteak] control " + found[0], error); }
			return 1;
		},
		control(wc, action, argument) {
			const A = this.api(), I = window.HEAP32, B = window.HEAP8;
			const world = this.world(wc), player = this.player(world);
			const connection = I[(wc + 60) >> 2];
			if (action === "sync") {
				const ack = window.Module._malloc(TIME_BYTES);
				A.bs_rKa(ack);
				I[(ack + 4) >> 2] = parseInt(argument, 10) | 0;
				I[(ack + 12) >> 2] |= 1;
				A.bs_CM(connection, 131, ack);
				A.bs_Ia(ack);
				window.Module._free(ack);
				// the server forgets its copies of the reports at this ack
				this.forgetReports();
			} else if (action === "slowdeath") {
				// "<link>:<ms> ..." (a leading "!": a new room, forget the last one's)
				let words = argument;
				if (words.startsWith("!")) { this.deathDelays.clear(); this.slowScheduled.clear(); this.localKills.clear(); this.serverKills.clear(); words = words.slice(1); }
				for (const word of words.trim().split(/\s+/)) {
					const [link, wait] = word.split(":").map(part => parseInt(part, 10));
					if (link > 0 && link <= 0xffff && wait >= 0 && wait <= 2000 && this.deathDelays.size < 4096) this.deathDelays.set(link, wait);
				}
			} else if (action === "extrahit") {
				this.extraHit = Math.max(0, Math.min(4, parseInt(argument, 10) | 0));
			} else if (action === "noextra") {
				// the room's objects the server deals no extra hit on; a new list (on arrival, on a change)
				this.noExtra = new Set(argument.trim().split(/\s+/).filter(Boolean).map(word => parseInt(word, 10) >>> 0));
				this.extraDrawn = this.extraPaused = false;
				this.extraWaiting = 0;
			} else if (action === "dead") {
				// "<link> ...": enemies the server has just removed
				const now = performance.now();
				if (this.serverKills.size > 2048) this.serverKills.clear();
				for (const word of argument.trim().split(/\s+/)) {
					const link = parseInt(word, 10);
					if (link > 0 && link <= 0xffff) this.serverKills.set(link, now);
				}
			} else if (action === "enemyhit" || action === "hurt") {
				if (!this.isShell(player) || B[player + 372] || I[(player + 64) >> 2] <= 0) return;
				const t = this.worldTime(player);
				if (!A.bs_k(player, t)) return;
				const [damage, crit, pierce] = action === "hurt" ? [parseInt(argument, 10) | 0, 0, 0]
					: argument.split(" ").map(word => parseInt(word, 10) | 0);
				if (damage <= 0) return;
				const scratch = window.Module._malloc(16);
				I[scratch >> 2] = damage;
				I[(scratch + 8) >> 2] = 0;
				I[(scratch + 12) >> 2] = 0;
				A.bs_Xk(player, scratch, crit ? 1 : 0, pierce, scratch + 8, -1, 0, 0, t, 0);
				window.Module._free(scratch);
			} else if (action === "heal") {
				if (player) A.bs_dl(player, Math.max(0, parseInt(argument, 10) | 0), 1, 0);
			} else if (action === "refill") {
				if (!world || !player) return;
				const was = B[world + 212];
				B[world + 212] = 1;
				A.bs_dl(player, 0, 0, 0);
				A.bs_ul(player, 0, 0);
				B[world + 212] = was;
			} else if (action === "nohit") {
				this.noHit = argument === "1" ? 1 : 0;
			} else if (action === "ownerid") {
				// the server owner's account ids (comma separated; empty: none online)
				this.owners = new Set(argument.split(",").filter(Boolean));
			} else if (action === "adminid") {
				// admins who are not the owner (USER-REQUESTED 2026-11-18: orange names)
				this.admins = new Set(argument.split(",").filter(Boolean));
			} else if (action === "clipboard") {
				if (navigator.clipboard) navigator.clipboard.writeText(argument).catch(() => {});
			} else if (action === "keymaster-hello") {
				// the server asks once whether this client draws the key
				// master's window; the answer is a chat line it swallows
				this.sendText(wc, "/__barsteak keymaster-window");
			} else if (action === "keymaster") {
				this.openKeyMaster(wc, argument);
			}
		},
		// --- the key master's window --------------------------------------------
		// USER-REQUESTED 2026-11-10: "for the key master guy it should be a menu
		// like the faction guy". As the desktop library's open_key_master
		// (native/client/retail_menu.cpp): the faction registry's own window
		// (rY, opened by WorldClient::handleFactionRegistrar, Dfa) with its
		// texts replaced, the bench man (lobby.bench) on a dialog frame for the
		// registrar's portrait, and one DialogButton per offer for the dialog's
		// input, price and Register. A button sends "/buy <offer>" as chat and
		// closes the window as the registry's Cancel does (uY); the server
		// answers in chat as it does for a typed /buy. Layout (this build,
		// 32-bit): element show +12, x +16, y +20, w +24, h +28, children
		// +32/+36; window 84 bytes (vendor panel, dialog), DialogButton 80
		// (id string +64), Label 100, BackgroundVH 72 (style 160668, 8 bytes),
		// VisualElement 108.
		keyMasterButtons: new Map(),
		cString(text) {
			const bytes = new TextEncoder().encode(text), at = window.Module._malloc(bytes.length + 1);
			window.HEAPU8.set(bytes, at);
			window.HEAPU8[at + bytes.length] = 0;
			return at;
		},
		withStrings(texts, use) {
			const at = texts.map(text => this.cString(text));
			try { return use(...at); } finally { for (const p of at) window.Module._free(p); }
		},
		// EX / Iba: is the std::string at `at` an owner's account id, or "BarSteak"
		owners: new Set(),
		owner(at) { return this.owners.size && this.owners.has(this.stdString(at)) ? 1 : 0; },
		admins: new Set(),
		admin(at) { return this.admins.size && this.admins.has(this.stdString(at)) ? 1 : 0; },
		serverName(at) { return this.stdString(at) === "BarSteak" ? 1 : 0; },
		// a libc++ std::string's text
		stdString(at) {
			const U = window.HEAPU8, I = window.HEAP32, long = window.HEAP8[at + 11] < 0;
			const data = long ? I[at >> 2] : at, size = long ? I[(at + 4) >> 2] : U[at + 11];
			return size >= 0 && size <= 1024 ? decoder.decode(U.subarray(data, data + size)) : "";
		},
		// the player's chat line (PlayerText, message 19), as the client's
		// own chat (QG) sends it
		sendText(wc, text, type = 19) {
			const A = this.api(), I = window.HEAP32, M = window.Module, connection = I[(wc + 60) >> 2];
			const bytes = new TextEncoder().encode(text);
			// report 136 carries the add-on's clip list: the server keeps 1024
			// (MEASURED 2026-11-15: ~375 bytes, which the chat's 300 dropped unsent)
			if (!connection || !bytes.length || bytes.length > (type === 136 ? 1024 : 300)) return;
			const message = M._malloc(16), string = M._malloc(12), data = M._malloc(bytes.length + 1);
			window.HEAPU8.set(bytes, data);
			window.HEAPU8[data + bytes.length] = 0;
			I[string >> 2] = data;
			I[(string + 4) >> 2] = bytes.length;
			I[(string + 8) >> 2] = ((bytes.length + 16) & -16) | 0x80000000;
			A.bs_Hra(message);
			I[(message + 12) >> 2] |= 1;
			I[(message + 4) >> 2] = string;
			A.bs_CM(connection, type, message);
			A.bs_Eoa(message); // frees the text
			M._free(message);
		},
		uiChildren(container) {
			const I = window.HEAP32, out = [];
			for (let at = I[(container + 32) >> 2], end = I[(container + 36) >> 2]; at && at < end && out.length < 64; at += 4) out.push(I[at >> 2]);
			return out;
		},
		uiAt(element, x, y) {
			window.HEAP32[(element + 16) >> 2] = x;
			window.HEAP32[(element + 20) >> 2] = y;
		},
		uiFrame(w, h) {
			// BackgroundVH(w, h, BackgroundVH::dialogbg), as the registry's dialog (tY)
			const I = window.HEAP32, M = window.Module, frame = M._malloc(72), style = M._malloc(8);
			I[style >> 2] = I[160668 >> 2];
			I[(style + 4) >> 2] = I[160672 >> 2];
			this.api().bs_nC(frame, w, h, style);
			M._free(style);
			return frame;
		},
		uiLabel(text, font, size, colour) {
			const label = window.Module._malloc(100);
			this.withStrings([text, font], (t, f) => this.api().bs_WD(label, t, f, size, colour, 0));
			return label;
		},
		uiButton(text, id, w, h) {
			const button = window.Module._malloc(80);
			this.withStrings([text, id], (t, i) => this.api().bs_bD(button, t, i, w, h));
			return button;
		},
		openKeyMaster(wc, payload) {
			const A = this.api(), I = window.HEAP32, B = window.HEAP8, M = window.Module;
			const lines = payload.split("\n");
			if (lines.length < 3 || !this.world(wc)) return;
			const win = M._malloc(84);
			A.bs_rY(win, 0); // FactionRegisterWindow(ec 0: its Register never sends)
			const parts = this.uiChildren(win);
			if (parts.length < 2) return;
			const [vendor, dialog] = parts, left = this.uiChildren(vendor);
			if (left.length < 4) return;
			// Left: the dialog's own frame and the bench man for the registrar's portrait.
			B[left[0] + 12] = 0;
			const frame = this.uiFrame(I[(left[0] + 24) >> 2] > 0 ? I[(left[0] + 24) >> 2] : 282, I[(left[0] + 28) >> 2] > 0 ? I[(left[0] + 28) >> 2] : 280);
			A.bs_YF(vendor, frame);
			const portrait = M._malloc(108);
			this.withStrings(["lobby.bench"], name => A.bs_hG(portrait, name, 0, 0, 0, 1));
			this.uiAt(portrait, (I[(frame + 24) >> 2] / 2) | 0, 190);
			A.bs_YF(vendor, portrait);
			// frame, portrait, then the hidden portrait and the labels
			const first = I[(vendor + 32) >> 2], kids = this.uiChildren(vendor);
			kids.slice(-2).concat(kids.slice(0, -2)).forEach((kid, n) => { I[(first + 4 * n) >> 2] = kid; });
			this.withStrings(lines.slice(0, 3), (a, b, c) => { A.bs_bE(left[1], a); A.bs_bE(left[2], b); A.bs_bE(left[3], c); });
			// Right: the offers on a frame of the dialog's width.
			for (const child of this.uiChildren(dialog)) B[child + 12] = 0;
			this.keyMasterButtons.clear();
			const width = 420, rows = [];
			let y = 24;
			for (const line of lines.slice(3)) {
				const tab = line.indexOf("\t");
				if (tab < 0) continue;
				const kind = line.slice(0, tab), label = line.slice(tab + 1);
				if (kind === "info") { rows.push([this.uiLabel(label, "TenbyFive", 14, -1), y]); y += 22; }
				else if (kind === "head") { y += 4; rows.push([this.uiLabel(label, "HemiHeadBold", 16, -25856), y]); y += 26; }
				else {
					const disabled = kind.startsWith("-"), offer = disabled ? kind.slice(1) : kind;
					const button = this.uiButton(label, "KeyMaster / " + offer, width - 80, 32);
					if (disabled) A.bs_cD(button, 1); // DialogButton::setDisabled
					this.keyMasterButtons.set(button, { wc, win, offer });
					rows.push([button, y]);
					y += 38;
				}
			}
			y += 10;
			const cancel = this.uiButton("Cancel", "KeyMaster / Cancel", 128, 48);
			this.keyMasterButtons.set(cancel, { wc, win, offer: "" });
			const cancelY = y;
			y += 48 + 28;
			const height = Math.max(I[(dialog + 28) >> 2], y);
			A.bs_YF(dialog, this.uiFrame(width, height));
			for (const [element, at] of rows) { this.uiAt(element, 40, at); A.bs_YF(dialog, element); }
			this.uiAt(cancel, ((width - 128) / 2) | 0, cancelY + (height - y));
			A.bs_YF(dialog, cancel);
			I[(dialog + 24) >> 2] = width;
			I[(dialog + 28) >> 2] = height;
			A.bs_dG(win); // calculateWHFromChildren
			// opened after this Delta, as Dfa opens the registry's next frame
			setTimeout(() => {
				try { A.bs_iia(wc, win); } catch (error) { failed("key master window", error); }
			}, 0);
		},
		// DialogButton's click (aD, edited): 1 for the key master's buttons,
		// whose ids say "KeyMaster / <offer>" (a freed one's address may be
		// another button's later)
		button(button) {
			// the Graphics menu's Motion Blur "-" / "+" (see "motion blur" below)
			if (this.blurButtons && this.blurButtons.has(button)) return this.blurClick(button);
			const entry = this.keyMasterButtons.get(button);
			if (!entry) return 0;
			try {
				if (this.stdString(button + 64) !== "KeyMaster / " + (entry.offer || "Cancel")) {
					this.keyMasterButtons.delete(button);
					return 0;
				}
				this.keyMasterButtons.clear();
				if (entry.offer) this.sendText(entry.wc, "/buy " + entry.offer);
				this.api().bs_uY(entry.win); // closes it next frame, as the registry's Cancel
			} catch (error) { failed("key master button", error); }
			return 1;
		},
		afterDelta(wc) {
			this.wc = wc;
			try { return this.report(wc); } catch (error) { failed("reports", error); }
			return 0;
		},
		report(wc) {
			const A = this.api(), I = window.HEAP32, B = window.HEAP8;
			const world = this.world(wc), player = this.player(world);
			if (!this.isShell(player)) return 0;
			// the client's own setters refill to the maximum in a safe world
			if (B[world + 212]) {
				A.bs_dl(player, 0, 0, 0);
				A.bs_ul(player, 0, 0);
			}
			const now = performance.now();
			if (now - this.lastReport < REPORT_MS) return 0;
			this.lastReport = now;
			const connection = I[(wc + 60) >> 2];
			if (!connection) return 0;
			// Each report goes out only when its bytes differ from the last one
			// sent, as the desktop library's (MEASURED there 2026-11-10: all six
			// every 100 ms were 9.1 of the client's 12.2 KiB/s upload, and the
			// server drops a byte-identical repeat anyway). All six again after
			// a CreatePlayer or a "sync" (the server forgot its copies), on a
			// new connection, and every 2 s as a safety net.
			if (connection !== this.reportConnection) {
				this.forgetReports();
				this.reportConnection = connection;
				// Report 136 (PlayerText), as the desktop modules': this one's
				// state replies keep rows below 0 (bs_state); finisher-leech=1:
				// it tells the server of the Toaster's third kick (finisher);
				// compact-rows=1: its state replies' rows hold only the hit points
				this.sendText(wc, "web negative-rows=1 extra-hits=1 finisher-leech=1 compact-rows=1" + addonClipsWord(), 136);
			}
			const all = now - this.reportAll >= 2000;
			if (all) this.reportAll = now;
			const send = (index, type, message) => {
				const bytes = message ? this.serialized(message) : "empty";
				if (bytes !== null && !all && this.sent[index] === bytes) return;
				if (message) A.bs_CM(connection, type, message);
				else A.bs_BM(connection, type);
				this.sent[index] = bytes;
			};
			const character = window.Module._malloc(CHARACTER_BYTES), account = window.Module._malloc(ACCOUNT_BYTES);
			A.bs_Oza(character);
			A.bs_jya(account);
			A.bs_cl(player, account, character);
			send(0, 128, character);
			send(1, 129, account);
			for (let slot = 0; slot < 4; slot++) {
				const stored = A.bs_yw(player, slot);
				if (stored) send(2 + slot, 132, stored);
				else send(2 + slot, 140 + slot, 0);
			}
			A.bs_wza(character);
			A.bs_Uxa(account);
			window.Module._free(character);
			window.Module._free(account);
			return 0;
		},
		// The bytes a message would be sent as (protobuf lite: ByteSize at
		// vtable slot 9, SerializeWithCachedSizesToArray at 11), as a string to
		// compare; null when they cannot be had.
		sent: [], reportAll: 0, reportConnection: 0,
		forgetReports() { this.sent = []; },
		serialized(message) {
			const A = this.api(), I = window.HEAP32, M = window.Module, vtable = I[message >> 2];
			const size = A.bs_ii(I[(vtable + 36) >> 2], message);
			if (size < 0 || size >= 0x10000) return null;
			if (!size) return "";
			const start = M._malloc(size);
			try {
				if (A.bs_iii(I[(vtable + 44) >> 2], message, start) !== start + size) return null;
				let out = "";
				for (let i = 0; i < size; i += 8192) out += String.fromCharCode.apply(null, window.HEAPU8.subarray(start + i, start + Math.min(size, i + 8192)));
				return out;
			} finally { M._free(start); }
		},
		killed(wc) {
			try {
				const connection = window.HEAP32[(wc + 60) >> 2];
				if (connection) this.api().bs_BM(connection, 134);
			} catch (error) { failed("death report", error); }
			return 0;
		},
	};

	// --- drawing: the desktop library's world_draw, draw_object, draw_scene,
	// overlapping, draw_animation and element_draw, for this build ------------
	// USER-REPORTED 2026-11-09 (web client): "the player art is below portal
	// art", "the home is quite messed up. Some textures are missing, and the
	// player is invisible", "textures are off in most maps". The server sends
	// its rooms as the desktop library draws them, and none of that was here.
	// Fields (asm.js offsets; names from the Mac client): view +32 world,
	// +144/+148 camera, +184 its graphics (z as int16 at +12); world +164 its
	// own sub-world's id, +248 MapInfo (objects from +32, object at node +8);
	// object +8 id, +16..+28 x y w h (1/256 px), +32 z, +52 owner type, +56,
	// +64 hit points, +96 player data, byte +100 draw, +104 armor, +108 armor
	// pierce, +132 visual name, +156 animation (anim +4, position +8, duration
	// +12, loop byte +16), +188 has-bits, +212 last-damage time. Texture
	// manager: textures +0, texture +4 name, +40 sheets; visual kind byte +4;
	// loader +32 textures still loading.
	// USER-REQUESTED 2026-11-09: "your character should render over other
	// people's characters": other players' avatars have their own layer just
	// behind this client's avatar and constructs; their shots and constructs
	// go behind every avatar (the desktop library's layer_for).
	const Z_SHOT = -30002, Z_LOOT = -30001, Z_PLAYER = -30000, Z_PLAYER_OWNED = -29999, Z_PEER = -29998, Z_BEHIND_PLAYERS = -29997;
	const Z_SERVER_SHOT = -30001, Z_OTHER_SHOT = Z_BEHIND_PLAYERS, Z_HIT_NUMBER = -30020;
	const LOOT = 29088, CHEST = 19024, HURTBOX_BASE = 3500000, LOCAL_KILL_MS = 4000, DAMAGE_BOX_BASE = 4000000;
	const decoder = new TextDecoder();
	// A std::string (libc++, 32-bit): long when byte 11 is negative.
	function stringData(pointer) {
		const U = window.HEAPU8, I = window.HEAP32;
		return U[pointer + 11] & 0x80 ? [I[pointer >> 2], I[(pointer + 4) >> 2]] : [pointer, U[pointer + 11]];
	}
	function text(pointer) {
		if (!pointer) return "";
		const [data, size] = stringData(pointer);
		return size > 0 && size <= 1024 ? decoder.decode(window.HEAPU8.subarray(data, data + size)) : "";
	}
	function failed(what, error) {
		if (!failed.seen) failed.seen = new Set();
		if (failed.seen.has(what)) return;
		failed.seen.add(what);
		console.warn("[BarSteak] " + what, error);
	}
	// The Derelict's art (research/docs/DERELICT_PORTAL.md, "Client art"): the
	// server draws its rooms, doors, enemies and the Eschaton portal's still
	// with `barsteak.derelict:<name>:<w>:<h>:<flip>` vids, one image each, which
	// the desktop modules load from client-addons/derelict_surfaces/<name>.png
	// beside them (Mac retail_menu.cpp draw_derelict_image). Here the same
	// pack comes from the server's /play/client-addons/derelict_surfaces/
	// (anonymous CORS, as the base add-on), loaded on first use the way the
	// client loads a page (XDL.loadTexture: new Image, renderEngine.addTexture).
	const derelictBase = () => FIXED ? new URL("/play/client-addons/derelict_surfaces/", FIXED.replace(/^ws/, "http")).href
		: "https://" + bridgeHost + "/play/client-addons/derelict_surfaces/";
	// The whole pack is ~109 M px (437 MB as textures, MEASURED 2026-11-15:
	// 137 images, the largest 6144 x 1920); a room uses a part. Past this many
	// pixels, images not drawn for DERELICT_IDLE_MS are freed (drawn again, they
	// load again, from the browser's cache).
	const DERELICT_BUDGET = 96 * 1024 * 1024, DERELICT_IDLE_MS = 10000;
	const lround = value => Math.sign(value) * Math.round(Math.abs(value));
	Object.assign(R, {
		objects: 0, scratch: 0,
		packs: new Map(), loading: new Set(), asked: new Set(),
		derelict: new Map(), derelictPixels: 0,
		scenes: new Map(), bounds: new Map(), repaired: new Set(),
		flashes: new Map(), hurtboxHits: new Map(), hitLinks: new Set(), clocks: new Map(),
		localKills: new Map(), serverKills: new Map(), deathDelays: new Map(), slowScheduled: new Set(), hurtboxes: new Map(), killWorld: 0,
		disarmed: new Map(),
		// An enemy's touch goes out as vid-less damage boxes (retail_game.gd
		// net_hurt_boxes), ids 4,000,000 + 16 link + k for the enemy whose
		// hurtbox is 3,500,000 + link. The client hurts its player with any
		// object that has a damage field, whatever its hit points (the desktop
		// library's disarm: DISASSEMBLED Mac 1.14.6 findPlayerDamage). Its art
		// went the moment its death was known here (killedArt), but its boxes
		// hurt until the server's destroy came out of the server-time buffer.
		// USER-REPORTED 2026-11-11: "it appears players can get hit by lizards
		// after they die too. If nothing is tehre on their screen, they
		// shouldnt be able to get hit". From the frame its hurtbox's hit points
		// are spent here, it is a local kill or the server said it is dead, its
		// boxes carry no damage (object +56 damage, +60 hitboxdamage, has-bits
		// +188: 0x400, 0x800); hit points above 0 again bring it back.
		disarm(object, id, spent) {
			const I = window.HEAP32, bits = I[(object + 188) >> 2], kept = this.disarmed.get(id);
			if (spent) {
				if (kept !== undefined || !(bits & 0xc00)) return;
				this.disarmed.set(id, [I[(object + 56) >> 2], I[(object + 60) >> 2], bits & 0xc00]);
				I[(object + 56) >> 2] = 0;
				I[(object + 60) >> 2] = 0;
				I[(object + 188) >> 2] = bits & ~0xc00;
			} else if (kept !== undefined) {
				// a damage the server sent since wins (it set the field and its bit)
				if (!(bits & 0x400)) I[(object + 56) >> 2] = kept[0];
				if (!(bits & 0x800)) I[(object + 60) >> 2] = kept[1];
				I[(object + 188) >> 2] = bits | kept[2];
				this.disarmed.delete(id);
			}
		},
		// A Godot enemy's death on screen, as the desktop library shows it
		// (locally_killed and local_flashes; USER-REPORTED 2026-11-09: "a good
		// bit of a delay from when enemies lose all their health and when they
		// die on screen"). The art is separate server sprites linked to the
		// enemy's hurtbox (3,500,000 + link). From the frame its death is
		// known they are not drawn: this client's own hit spent the hit points
		// (REMOVETYPE 1, object +72), a mech's hit points reached 0 (its art
		// after the server's wait, control "slowdeath"), or the server said so
		// (control "dead": a teammate's kill). Hit points back above 0, or
		// LOCAL_KILL_MS without the server's agreement, draw them again.
		kills(object, link) {
			const I = window.HEAP32;
			if (I[(object + 64) >> 2] > 0) {
				this.localKills.delete(link);
				this.slowScheduled.delete(link);
				return;
			}
			if (this.slowScheduled.has(link)) return;
			const wait = this.deathDelays.get(link);
			if (wait !== undefined) {
				this.slowScheduled.add(link);
				this.localKills.set(link, performance.now() + Math.max(0, wait));
			} else if (I[(object + 72) >> 2] & 1) {
				this.slowScheduled.add(link);
				this.localKills.set(link, performance.now());
			}
		},
		killedArt(object) {
			if (!this.localKills.size && !this.serverKills.size) return false;
			const value = this.flashTag(object);
			if (!value) return false;
			const link = (value >>> 8) & 0xffff, now = performance.now();
			const dead = this.serverKills.get(link);
			if (dead !== undefined) {
				if (now - dead < LOCAL_KILL_MS) return true;
				this.serverKills.delete(link);
			}
			const from = this.localKills.get(link);
			if (from === undefined || now < from) return false;
			if (now - from < LOCAL_KILL_MS) return true;
			this.localKills.delete(link);
			return false;
		},
		scale: null, flash: 0, restore: null,
		// 16 bytes for a rectangle, then 80 for one element.
		buffer() { return this.scratch || (this.scratch = window.Module._malloc(96)); },
		// Which shots, items, avatars and chests are in front (layer_for).
		// `mine`: a player-owned object of this client's own sub-world.
		layer(object, mine) {
			const I = window.HEAP32, vtable = I[object >> 2];
			if (vtable === LOOT) return Z_LOOT;
			if (vtable === CHEST) return Z_BEHIND_PLAYERS;
			const bits = I[(object + 188) >> 2];
			if (I[(object + 52) >> 2] === 1) {
				const avatar = I[(object + 96) >> 2] !== 0, shot = (bits & 0xc00) !== 0;
				if (mine) return avatar ? Z_PLAYER : (shot ? Z_SHOT : Z_PLAYER_OWNED);
				return avatar ? Z_PEER : (shot ? Z_OTHER_SHOT : Z_BEHIND_PLAYERS);
			}
			if ((bits & 0xc00) && (!(bits & 0x1000) || I[(object + 64) >> 2] < 0)) return Z_OTHER_SHOT;
			const current = (I[(object + 32) >> 2] << 16) >> 16;
			if (current <= Z_SERVER_SHOT && current >= Z_SHOT - 9) return Z_OTHER_SHOT;
			if (current < Z_BEHIND_PLAYERS) return Z_BEHIND_PLAYERS;
			return null;
		},
		// The server's tags in fields that draw nothing on a plain object.
		flashTag(object) {
			const I = window.HEAP32, value = I[(object + 104) >> 2] >>> 0;
			return (value >>> 24) === 0xF1 && !I[(object + 56) >> 2] && !I[(object + 52) >> 2] ? value : 0;
		},
		spriteScale(object) {
			const I = window.HEAP32, value = I[(object + 108) >> 2] >>> 0;
			if ((value >>> 24) !== 0xB5 || I[(object + 56) >> 2] || I[(object + 52) >> 2]) return null;
			const x = ((value >>> 12) & 0xfff) / 256, y = (value & 0xfff) / 256;
			return x > 0 && y > 0 ? [x, y] : null;
		},
		// Godot's hit flash (132 ms) for a sprite drawn for an enemy.
		spriteFlash(object) {
			const value = this.flashTag(object);
			if (!value) return 0;
			const serial = value & 0xff, now = performance.now();
			if (this.flashes.size > 4096) this.flashes.clear();
			const state = this.flashes.get(object);
			if (!state) { this.flashes.set(object, {serial, started: 0, local: 0}); return 0; }
			if (state.serial !== serial) {
				const own = state.local && now - state.local < 400;
				state.serial = serial;
				if (!own) state.started = now;
			}
			const since = now - state.started;
			return !state.started || since >= 132 ? 0 : Math.floor((132 - since) * 255 / 132);
		},
		// A texture pack the room's art needs and this client has not loaded:
		// it keeps the title's packs and one for the world's zone, the
		// desktop client all of them. Asked for once.
		wantPack(name) {
			if (this.asked.has(name) || this.loading.has(name) || !/^[A-Za-z0-9_]{1,31}$/.test(name)) return;
			this.asked.add(name);
			this.loading.add(name);
			const A = this.api(), I = window.HEAP32, U = window.HEAPU8, M = window.Module;
			const list = M._malloc(24 + name.length + 1), string = list + 12, data = list + 24;
			for (let i = 0; i < name.length; i++) U[data + i] = name.charCodeAt(i);
			U[data + name.length] = 0;
			I[string >> 2] = data; I[(string + 4) >> 2] = name.length; I[(string + 8) >> 2] = ((name.length + 16) & -16) | 0x80000000;
			I[list >> 2] = string; I[(list + 4) >> 2] = string + 12; I[(list + 8) >> 2] = string + 12;
			try { A.bs_mO(A.bs_fO(), list); console.log("[BarSteak] loading texture pack " + name); } catch (error) { failed("texture pack " + name, error); }
			M._free(list);
		},
		// Once a frame, before the world is drawn (world_draw).
		worldDraw(view) {
			this.frames = (this.frames || 0) + 1;
			try {
				const A = this.api(), I = window.HEAP32, world = I[(view + 32) >> 2];
				if (!A || !world) return 0;
				// loaded packs, and the ones on their way
				const manager = A.bs_wO(), loader = A.bs_fO();
				let known = 0;
				this.packs.clear();
				for (let at = I[manager >> 2]; at < I[(manager + 4) >> 2]; at += 4) {
					this.packs.set(text(I[(I[at >> 2] + 4) >> 2]), I[at >> 2]);
					known += I[at >> 2];
				}
				this.loading.clear();
				for (let at = I[(loader + 32) >> 2]; at < I[(loader + 36) >> 2]; at += 4) this.loading.add(text(I[(I[I[at >> 2] >> 2] + 4) >> 2]));
				if (known !== this.knownPacks) { this.knownPacks = known; this.repaired.clear(); }
				if (!this.objects) {
					this.objects = window.Module._malloc(12);
					I[this.objects >> 2] = 0; I[(this.objects + 4) >> 2] = 0; I[(this.objects + 8) >> 2] = 0;
				}
				I[(this.objects + 4) >> 2] = I[this.objects >> 2];
				A.bs_Th(world, this.objects);
				const begin = I[this.objects >> 2], end = I[(this.objects + 4) >> 2], own = I[(world + 164) >> 2];
				this.hitLinks.clear();
				// another room: its links name other objects
				if (world !== this.killWorld) {
					this.killWorld = world;
					this.localKills.clear(); this.serverKills.clear(); this.slowScheduled.clear(); this.hurtboxHits.clear(); this.hurtboxes.clear(); this.disarmed.clear();
				}
				const seen = new Map(), spent = new Set(), boxes = [];
				for (let at = begin; at < end; at += 4) {
					const object = I[at >> 2];
					let mine = true;
					if (I[(object + 52) >> 2] === 1) {
						const sub = A.bs_ii(I[(I[object >> 2] + 12) >> 2], object);
						mine = !sub || I[(sub + 4) >> 2] === own;
					}
					let z = this.layer(object, mine);
					if (z !== null) {
						// the client's draw adds 20 to another player's objects; cancel it
						if (!mine) z -= 20;
						I[(object + 32) >> 2] = z;
						I[(object + 188) >> 2] |= 0x10;
					}
					// the client's own hit on a hurtbox flashes its sprites at once (local_flashes)
					const id = I[(object + 8) >> 2] >>> 0;
					if (id > HURTBOX_BASE && id <= HURTBOX_BASE + 0xffff) {
						const t = I[(object + 212) >> 2], link = id - HURTBOX_BASE;
						if (this.hurtboxHits.has(id) && this.hurtboxHits.get(id) !== t) this.hitLinks.add(link);
						this.hurtboxHits.set(id, t);
						if (I[(object + 52) >> 2] !== 1) {
							seen.set(link, I[(object + 72) >> 2] & 1);
							this.kills(object, link);
						}
						if (I[(object + 64) >> 2] <= 0) spent.add(link);
					} else if (id >= DAMAGE_BOX_BASE && id < DAMAGE_BOX_BASE + 16 * 0x10000) boxes.push(object);
				}
				// A REMOVETYPE 1 hurtbox gone from the world: this client's own hit
				// took its last hit points and the client removed it (the desktop
				// library hooks that removal, DESTROYREASON_HITPOINTS; here it is
				// found missing), or the server destroyed it, and then its art is
				// on its way out too. Either way its art goes now.
				const now = performance.now();
				for (const [link, removetype] of this.hurtboxes)
					if (removetype && !seen.has(link) && !this.localKills.has(link)) this.localKills.set(link, now);
				this.hurtboxes = seen;
				if (this.hurtboxHits.size > 8192) this.hurtboxHits.clear();
				// the dead's damage boxes (disarm), after every hurtbox is known
				for (const object of boxes) {
					const id = I[(object + 8) >> 2] >>> 0, link = Math.floor((id - DAMAGE_BOX_BASE) / 16);
					this.disarm(object, id, spent.has(link) || this.serverKills.has(link) || this.localKills.has(link));
				}
				if (this.disarmed.size > 8192) this.disarmed.clear();
				if (this.hitLinks.size) {
					const now = performance.now();
					for (let at = begin; at < end; at += 4) {
						const value = this.flashTag(I[at >> 2]);
						if (value && this.hitLinks.has((value >>> 8) & 0xffff)) this.flashes.set(I[at >> 2], {serial: value & 0xff, started: now, local: now});
					}
				}
				// damage numbers are made at z -30: in front of everything here
				const H = window.HEAP16;
				for (let at = I[(view + 184) >> 2]; at < I[(view + 188) >> 2]; at += 4)
					if (H[(I[at >> 2] + 12) >> 1] === -30) H[(I[at >> 2] + 12) >> 1] = Z_HIT_NUMBER;
				// last: objects drawn between steps (smooth motion)
				this.smoothApply(world, begin, end);
			} catch (error) { failed("draw order", error); }
			return 0;
		},
		// What a "barsteak." visual name says to draw (draw_scene).
		scene(name) {
			let found = this.scenes.get(name);
			if (found !== undefined) return found;
			const part = name.split(":"), n = part.slice(1).map(Number);
			found = null;
			if (part[0] === "barsteak.tri" && part.length === 9 && n.every(Number.isFinite))
				found = {tri: n.slice(2), colour: n[0] | 0, blend: n[1]};
			else if (part[0] === "barsteak.tex" && part.length === 15 && n.slice(1).every(Number.isFinite))
				found = {pack: part[1], page: n[1], sx: n[2], sy: n[3], sw: n[4], sh: n[5], w: n[6], h: n[7], ox: n[8], oy: n[9],
					angle: n[10], flip: n[11] & 3, colour: n[12] | 0, blend: n[13]};
			if (this.scenes.size > 50000) this.scenes.clear();
			this.scenes.set(name, found);
			return found;
		},
		// One Derelict image as a texture of the client's renderer, or null
		// while it loads (or is missing: asked again after a minute).
		derelictArt(name) {
			const now = performance.now();
			let art = this.derelict.get(name);
			if (!art) {
				// the desktop module's limit on distinct images
				if (this.derelict.size >= 256) return null;
				art = {sheet: 0, pixels: 0, used: now, loading: false, missing: -Infinity};
				this.derelict.set(name, art);
			}
			art.used = now;
			if (art.sheet) return art;
			if (art.loading || now - art.missing < 60000) return null;
			art.loading = true;
			const image = new Image();
			image.crossOrigin = "anonymous";
			image.onload = () => {
				art.loading = false;
				try {
					const engine = window.XDL && window.XDL.renderEngine;
					if (!engine || !image.width || !image.height) return;
					const gl = engine.name === "webgl" && window.Module && window.Module.ctx && window.Module.ctx.texParameteri ? window.Module.ctx : null;
					// a GPU whose textures are smaller than the image: halved until it fits
					let drawable = image, limit = gl ? gl.getParameter(gl.MAX_TEXTURE_SIZE) | 0 : 0;
					if (limit > 0 && (image.width > limit || image.height > limit)) {
						let scale = 1;
						while (image.width * scale > limit || image.height * scale > limit) scale /= 2;
						drawable = document.createElement("canvas");
						drawable.width = Math.max(1, Math.floor(image.width * scale));
						drawable.height = Math.max(1, Math.floor(image.height * scale));
						drawable.getContext("2d").drawImage(image, 0, 0, drawable.width, drawable.height);
					}
					art.sheet = engine.addTexture(drawable);
					// nearest, as the desktop module sets (addTexture leaves the new texture bound)
					if (gl) {
						gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
						gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
					}
					art.pixels = drawable.width * drawable.height;
					this.derelictPixels += art.pixels;
					console.log("[BarSteak] Derelict art loaded: " + name + " (" + drawable.width + "x" + drawable.height + ", texture " + art.sheet + ")");
					// over budget: free the images longest undrawn (between frames: no draw pending)
					if (this.derelictPixels > DERELICT_BUDGET && engine.freeTexture) {
						const idle = [...this.derelict.values()].filter(a => a.sheet && a !== art && performance.now() - a.used > DERELICT_IDLE_MS).sort((a, b) => a.used - b.used);
						for (const old of idle) {
							if (this.derelictPixels <= DERELICT_BUDGET) break;
							engine.freeTexture(old.sheet);
							old.sheet = 0;
							this.derelictPixels -= old.pixels;
							old.pixels = 0;
						}
					}
				} catch (error) { failed("loading the Derelict's art", error); }
			};
			image.onerror = () => {
				art.loading = false;
				art.missing = performance.now();
				console.warn("[BarSteak] Missing Derelict art: " + name);
			};
			image.src = derelictBase() + name + ".png";
			return null;
		},
		// A Derelict image at (x, y), as the Mac module's draw_derelict_image:
		// `sheet-<mob>-<action>-<n>-v3` is n frames in rows of up to 24, frame
		// <flip> >> 1 (bolts on their own clock), placed in the enemy's box.
		derelictImage(words, x, y, alpha) {
			const part = /^barsteak\.derelict:([A-Za-z0-9-]{1,95}):(-?\d+):(-?\d+):(-?\d+)$/.exec(words);
			if (!part) return;
			const name = part[1], w = +part[2], h = +part[3];
			let flip = +part[4];
			if (w <= 0 || h <= 0 || w > 8192 || h > 4096) return;
			const art = this.derelictArt(name);
			if (!art) return;
			const size = window.XDL.renderEngine.getTextureSize(art.sheet);
			const tw = size ? size.width | 0 : 0, th = size ? size.height | 0 : 0;
			if (tw <= 0 || th <= 0) return;
			const animated = name.startsWith("sheet-");
			let frames = 1, frame = 0, cols = 1;
			if (animated) {
				const found = name.lastIndexOf("-v3"), end = found < 0 ? name.length : found, start = name.lastIndexOf("-", end - 1);
				frames = Math.max(1, parseInt(name.slice(start + 1, end), 10) || 0);
				cols = Math.min(frames, 24);
				frame = ((flip >> 1) % frames + frames) % frames;
				flip &= 1;
				const bolt = name.startsWith("sheet-bolt-"), heavy = name.includes("bulwark-"), ground = heavy || name.includes("warden-");
				if (bolt) frame = Math.floor(performance.now() / 66) % frames;
				let bw = bolt ? 16 : heavy ? 112 : 64, bh = bolt ? 16 : heavy ? 128 : ground ? 96 : 64;
				if (name.startsWith("sheet-wallgun-")) bw = bh = 192;
				else if (name.startsWith("sheet-wallnormal-") || name.startsWith("sheet-wallseeker-")) bw = bh = 96;
				else if (name.startsWith("sheet-custodian")) { bw = 184; bh = 304; }
				else if (name.startsWith("sheet-trap")) { bw = w; bh = h; } // traps-v8 sheets centre on their own size, as retail_menu.cpp draws them
				x += Math.trunc((bw - w) / 2);
				y += ground ? bh - h + Math.trunc(h / 16) : Math.trunc((bh - h) / 2);
			}
			const rows = Math.trunc((frames + cols - 1) / cols);
			const sw = animated ? Math.trunc(tw / cols) : tw, sh = animated ? Math.trunc(th / rows) : th;
			const sx = animated ? (frame % cols) * sw : 0, sy = animated ? Math.trunc(frame / cols) * sh : 0;
			// FrameElement::draw (GN) of the module's element: flipped about its
			// far edge (pivot +56 = w), drawn from (x + w, y), so from x here;
			// alpha only (textured RGB is an additive flash)
			const pivot = flip ? w : 0;
			window.__Z15XDL_DrawTextureiiiiiiiiiiiiij9BlendMode(art.sheet, sx, sy, sw, sh, x, y, w, h, 0, pivot, 0, flip ? 1 : 0, (alpha & 255) << 24, 1);
		},
		// draw_derelict_surface: the portal's still breathes with the gates'
		// 21-frame cycle; the scenery's lamps and the hover decks' field rings
		// are drawn over their images.
		derelictDraw(words, x, y) {
			const now = performance.now();
			if (words.startsWith("barsteak.derelict:portal-")) {
				const frame = Math.floor(now / 66) % 21;
				this.derelictImage(words, x, y, lround(255 * (0.88 + 0.12 * (0.5 + 0.5 * Math.sin(frame * 6.283185307179586 / 21)))));
				return;
			}
			this.derelictImage(words, x, y, 255);
			const part = /^barsteak\.derelict:([A-Za-z0-9-]{1,95}):(-?\d+):(-?\d+):(-?\d+)$/.exec(words);
			if (!part) return;
			const w = +part[2], h = +part[3], flip = +part[4];
			if (words.startsWith("barsteak.derelict:scene-")) {
				const t = now / 1000, tri = window.__Z11XDL_FillTriiiiiiij9BlendMode;
				const rgb = /scene-(assembly|approach|cargo)-/.test(words) ? 0xff7a2e : 0x1fccff;
				const point = (px, py, width, colour) => {
					if (flip) px = w - px - width;
					tri(x + px, y + py, x + px + width, y + py, x + px + width, y + py + 1, colour | 0, 1);
					tri(x + px, y + py, x + px + width, y + py + 1, x + px, y + py + 1, colour | 0, 1);
				};
				for (let lane = 0; lane < 2; ++lane) {
					const py = lane === 0 ? 432 : h - 464;
					const colour = (lround(35 + 45 * (0.5 + 0.5 * Math.sin(t * 0.8 + lane))) << 24) | rgb;
					for (let lamp = 0; lamp < 2; ++lamp) { const px = (72 + lamp * 160 + lane * 40) * 2; if (px < w - 48) point(px, py, 6, colour); }
					point(Math.trunc(128 + (t * 24 + lane * 192) % Math.max(128, w - 256)), py + 6, 16, 0x33000000 | rgb);
				}
				for (let i = 0; i < 3; ++i)
					point(Math.trunc((172 + i * 314 + t * 3) % Math.max(1, w - 48) + 24), Math.trunc(h - 800 + i * 114 - (t * 4 + i * 10) % 32), 1, 0x1499bfd9);
				return;
			}
			if (!words.startsWith("barsteak.derelict:hover-")) return;
			// field rings: three staggered per booster, expanding and fading as they fall
			const line = window.__Z12XDL_DrawLineiiiij9BlendMode, t = (Math.floor(now) % 1400) / 1400;
			for (let ring = 0; ring < 3; ++ring) {
				const phase = (t + ring / 3) % 1;
				const rw = lround(8 + 24 * phase), rh = lround(2 + 4 * phase), dy = h + lround(22 * phase);
				const colour = (lround(230 * (1 - phase)) << 24) | 0x20dcff;
				for (const cx of [44, w - 44])
					for (let segment = 0; segment < 16; ++segment) {
						const a = segment * 6.283185307179586 / 16, b = (segment + 1) * 6.283185307179586 / 16;
						line(x + cx + lround(Math.cos(a) * rw / 2), y + dy + lround(Math.sin(a) * rh / 2),
							x + cx + lround(Math.cos(b) * rw / 2), y + dy + lround(Math.sin(b) * rh / 2), colour, 1);
					}
			}
		},
		// 1 when the object is drawn (or not to be drawn) here (draw_object).
		drawObject(view, object) {
			try {
				const I = window.HEAP32, U = window.HEAPU8, id = I[(object + 8) >> 2] >>> 0;
				// the room's collision only: its art comes as separate objects
				if (id >= 5000000 && id < 6000000) return 1;
				// an enemy's art, once its death is known
				if (id >= 3000000 && id < HURTBOX_BASE && this.killedArt(object)) return 1;
				const name = I[(object + 132) >> 2];
				if (!name) return 0;
				const [data, size] = stringData(name);
				if (size < 3) return 0;
				if (size < 9 || U[data] !== 98 || U[data + 8] !== 46 || U[data + 1] !== 97 || U[data + 7] !== 107) {
					// an ordinary visual from a pack that is not here yet
					if (I[(object + 52) >> 2] === 1) return 0;
					let dot = 0;
					while (dot < size && dot < 32 && U[data + dot] !== 46) dot++;
					if (dot === 0 || dot >= size || dot >= 32) return 0;
					const pack = decoder.decode(U.subarray(data, data + dot));
					if (this.packs.has(pack)) return 0;
					this.wantPack(pack);
					return this.loading.has(pack) ? 1 : 0;
				}
				const words = decoder.decode(U.subarray(data, data + size));
				if (!words.startsWith("barsteak.")) return 0;
				if (words.startsWith("barsteak.derelict:")) {
					this.derelictDraw(words, (I[(object + 16) >> 2] >> 8) - I[(view + 144) >> 2], (I[(object + 20) >> 2] >> 8) - I[(view + 148) >> 2]);
					return 1;
				}
				const scene = this.scene(words);
				if (!scene) return 1;
				const x = (I[(object + 16) >> 2] >> 8) - I[(view + 144) >> 2], y = (I[(object + 20) >> 2] >> 8) - I[(view + 148) >> 2];
				if (scene.tri) {
					const p = scene.tri;
					window.__Z11XDL_FillTriiiiiiij9BlendMode(x + p[0], y + p[1], x + p[2], y + p[3], x + p[4], y + p[5], scene.colour, scene.blend);
					return 1;
				}
				const texture = this.packs.get(scene.pack);
				if (!texture) { this.wantPack(scene.pack); return 1; }
				const sheets = I[(texture + 40) >> 2];
				if (scene.page < 0 || scene.page >= (I[(texture + 44) >> 2] - sheets) >> 2) return 1;
				const sheet = I[(sheets + scene.page * 4) >> 2];
				if (!sheet) return 1;
				// the crop is in 1/65536 of the page, right at any size it loads
				const page = window.XDL.renderEngine.getTextureSize(sheet);
				const sw = Math.trunc(scene.sw * page.width / 65536), sh = Math.trunc(scene.sh * page.height / 65536);
				if (!sw && !sh) return 1;
				// FrameElement::draw (GN) for an element with these fields: a
				// flip turns about the far edge
				const px = scene.flip & 1 ? scene.w : 0, py = scene.flip & 2 ? scene.h : 0;
				window.__Z15XDL_DrawTextureiiiiiiiiiiiiij9BlendMode(sheet, Math.trunc(scene.sx * page.width / 65536), Math.trunc(scene.sy * page.height / 65536),
					sw, sh, x + scene.ox - px, y + scene.oy - py, scene.w, scene.h, scene.angle, px, py, scene.flip, scene.colour, scene.blend);
				return 1;
			} catch (error) { failed("drawing an object", error); }
			return 0;
		},
		// The server's sprites have an anchor and no body, so the map's index
		// finds them only while the anchor is on screen: add the ones whose
		// art is (overlapping). Coordinates in 1/256 px.
		cull(map, x, y, w, h, set, ignore) {
			try {
				const A = this.api(), I = window.HEAP32, U = window.HEAPU8;
				const scratch = this.buffer();
				let manager = 0;
				for (let node = I[(map + 32) >> 2]; node; node = I[node >> 2]) {
					const object = I[(node + 8) >> 2], id = I[(object + 8) >> 2] >>> 0;
					// every drawn server object, not only our sprites (USER-REPORTED
					// 2026-11-13: enemies whose body is just off screen were not drawn
					// while their art was on it); not hurtboxes
					if (object === ignore || id >= HURTBOX_BASE || !U[object + 100]) continue;
					const name = I[(object + 132) >> 2];
					if (!name) continue;
					const [data, size] = stringData(name);
					if (size <= 0 || size > 255) continue;
					const words = decoder.decode(U.subarray(data, data + size));
					let box = this.bounds.get(words);
					if (!box) {
						if (!manager) manager = A.bs_wO();
						const visual = A.bs_UO(manager, data);
						if (!visual) {
							const dot = words.indexOf(".");
							if (dot > 0 && !this.packs.has(words.slice(0, dot))) this.wantPack(words.slice(0, dot));
							continue;
						}
						const kind = U[visual + 4];
						if (kind !== 0 && kind !== 4) continue;
						(kind === 4 ? A.bs_ZM : A.bs_JN)(scratch, visual, 0, 0, 0);
						const bx = I[scratch >> 2], by = I[(scratch + 4) >> 2];
						// both facings, and rotated frames
						const ex = Math.max(Math.abs(bx), Math.abs(bx + I[(scratch + 8) >> 2])), ey = Math.max(Math.abs(by), Math.abs(by + I[(scratch + 12) >> 2]));
						box = [-ex, -ey, ex * 2, ey * 2];
						if (this.bounds.size > 4096) this.bounds.clear();
						this.bounds.set(words, box);
					}
					const scale = this.spriteScale(object);
					if (scale) box = [Math.trunc(box[0] * scale[0]), Math.trunc(box[1] * scale[1]), Math.trunc(box[2] * scale[0]) + 1, Math.trunc(box[3] * scale[1]) + 1];
					const ox = I[(object + 16) >> 2] + Math.trunc(I[(object + 24) >> 2] / 2) + box[0] * 256;
					// the art's anchor between the body's top and its bottom (0 tall for a sprite)
					const top = I[(object + 20) >> 2] + box[1] * 256, bottom = I[(object + 20) >> 2] + I[(object + 28) >> 2] + (box[1] + box[3]) * 256;
					if (ox <= x + w && top <= y + h && ox + box[2] * 256 >= x && bottom >= y) A.bs_add(set, object);
				}
			} catch (error) { failed("sprite culling", error); }
			return 0;
		},
		// Around one animated sprite (draw_animation).
		animation(view, object, image) {
			try {
				const A = this.api(), I = window.HEAP32, U = window.HEAPU8;
				// lobby.nuscportal's glass (69 x 136) turns about its centre in
				// the shipped data, the other closed portals' about a corner
				if (!this.repaired.has(image)) {
					this.repaired.add(image);
					if (text(image + 8) === "lobby.nuscportal")
						for (let a = I[(image + 28) >> 2]; a < I[(image + 32) >> 2]; a += 4)
							for (let f = I[(I[a >> 2] + 8) >> 2]; f < I[(I[a >> 2] + 12) >> 2]; f += 4)
								for (let e = I[(I[f >> 2] + 8) >> 2]; e < I[(I[f >> 2] + 12) >> 2]; e += 4) {
									const element = I[e >> 2];
									if (I[(element + 12) >> 2] !== 69 || I[(element + 16) >> 2] !== 136) continue;
									const w = I[(element + 20) >> 2], h = I[(element + 24) >> 2];
									if (Math.abs(I[(element + 52) >> 2] - Math.trunc(w / 2)) > 1 || Math.abs(I[(element + 60) >> 2] - Math.trunc(h / 2)) > 1) continue;
									I[(element + 52) >> 2] = 0; I[(element + 56) >> 2] = w; I[(element + 60) >> 2] = 0; I[(element + 64) >> 2] = h;
								}
				}
				this.scale = this.spriteScale(object);
				this.flash = this.spriteFlash(object);
				if (this.scale || this.flash) A.bs_on(1);
				// a looping animation of the server's runs on this client's
				// clock between its updates
				const id = I[(object + 8) >> 2] >>> 0, props = I[(object + 156) >> 2];
				if (id >= 3000000 && id < HURTBOX_BASE && props && I[(props + 12) >> 2] > 1 && U[props + 16]) {
					const anim = I[(props + 4) >> 2], position = I[(props + 8) >> 2], duration = I[(props + 12) >> 2], now = performance.now();
					if (this.clocks.size > 4096) this.clocks.clear();
					let clock = this.clocks.get(object);
					if (!clock || clock.anim !== anim || clock.position !== position || clock.duration !== duration) {
						clock = {anim, position, duration, started: now};
						this.clocks.set(object, clock);
					}
					I[(props + 8) >> 2] = Math.floor(Math.max(0, position) + now - clock.started) % duration;
					this.restore = [props, position];
				}
			} catch (error) { failed("drawing a sprite", error); }
			return 0;
		},
		animationEnd() {
			try {
				if (this.restore) { window.HEAP32[(this.restore[0] + 8) >> 2] = this.restore[1]; this.restore = null; }
				if (this.scale || this.flash) { this.scale = null; this.flash = 0; this.api().bs_on(0); }
			} catch (error) { failed("after a sprite", error); }
			return 0;
		},
		// One element of a scaled sprite: a copy with its size, offset and
		// pivots scaled about the anchor (element_draw).
		element(element) {
			if (!this.scale) return element;
			try {
				const I = window.HEAP32, copy = this.buffer() + 16, [sx, sy] = this.scale;
				window.HEAPU8.copyWithin(copy, element, element + 68);
				for (const [at, by] of [[20, sx], [24, sy], [28, sx], [32, sy], [52, sx], [56, sx], [60, sy], [64, sy]]) {
					const value = I[(copy + at) >> 2] * by;
					I[(copy + at) >> 2] = Math.sign(value) * Math.round(Math.abs(value));
				}
				return copy;
			} catch (error) { failed("scaling a sprite", error); }
			return element;
		},
		// Vertex colour: alpha is opacity, RGB an additive flash.
		colour(colour) {
			const flash = this.flash;
			if (!flash) return colour;
			return (colour & 0xff000000) | (Math.max((colour >>> 16) & 0xff, flash) << 16) | (Math.max((colour >>> 8) & 0xff, flash) << 8) | Math.max(colour & 0xff, flash);
		},
	});

	// --- smooth motion: the desktop library's smooth_time_passes, smooth_record,
	// smooth_apply, smooth_restore and Graphics row, for this build ---------------
	// USER-REQUESTED 2026-11-12: drawing between game steps ("the right one is
	// better", side by side on the Mac) and its toggle "in the in-game Graphics
	// menu" for Mac, Windows and web (research/docs/FRAME_CAP.md).
	// The client steps once per frame: WorldClient::doTimePasses (Cja; last
	// step +68, TimeUtil::NowMS af() = whole ms of performance.now() since its
	// first call, base at HEAPF64[19826]) busy-waits under 10 ms (_usleep) and
	// otherwise steps the whole time since the last step (pieces of at most
	// 40 ms) and sends it as TimePasses; flags::tmult (HEAPF32[8703]) is 1.0 as
	// shipped. The page's frames come from requestAnimationFrame, so a 60 Hz
	// screen gives steps of 16-17 ms and positions that change every frame by
	// uneven amounts.
	// With smooth motion on, steps are exactly 10 ms on their own timeline
	// (every step due when a frame starts, each the original handed 10 ms by
	// setting +68 10 ms back; none when none is due; after a stall over 60 ms
	// the stock catch-up), and WorldView::draw (wba) runs with every world
	// object moved to where it was at the frame's moment, between the last two
	// steps (10 ms behind the newest), then put back (bsWorldDrawn). The camera
	// (yba, inside wba), names and bars follow. An object that moved since the
	// newest step (a server update), is new, or jumped more than 64 px in a step
	// is drawn where it is. Only the drawn position changes, for the draw only.
	// Graphics row "BarSteak Smooth Motion": GraphicsOptions (P$, 500 x 540)
	// adds its checkboxes inline (addCheckbox: CheckboxLine e8a(52) + uZ, box
	// +48 with its checked byte +52 and change handlers +32 (H$), the handler
	// a std::function of vtable 41400 whose call is Settings::setOption(key,
	// !checked); x 60, y = the row above's y + h + 2; o1 adds it); the last
	// stock row is +112 (hideRArrow). O$ (refresh) ticks each box when its
	// Settings option is unset (aaa getOption, F9 Settings::get, baa setOption
	// and save); N$ (reset) clears the stock options. Ours is stored the same
	// way, Settings option barsteakNoSmoothMotion (set = off): ON unless
	// unticked, back on with Reset to defaults. The page keeps the client's
	// settings under the extension's "barsteak:" keys. Read every 250 ms, so
	// a click applies at once.
	const SMOOTH_OPTION = "barsteakNoSmoothMotion", SMOOTH_LABEL = "BarSteak Smooth Motion";
	const SMOOTH_SNAP = 64 * 256, STEP_MS = 10, STALL_MS = 60, CHECKBOX_HANDLER = 41400;
	Object.assign(R, {
		smooth: true, smoothRead: -Infinity, smoothBroken: false, smoothStrings: null,
		virtual: 0, virtualWritten: 0, virtualClient: 0,
		tracks: new Map(), trackSteps: 0, stepAt: 0, smoothWorld: 0, smoothLive: 0, saved: [],
		smoothRows: new Map(),
		strings() {
			return this.smoothStrings || (this.smoothStrings = {key: this.cString(SMOOTH_OPTION), label: this.cString(SMOOTH_LABEL)});
		},
		// The menu's choice (the option unset = on).
		smoothSetting() {
			const A = this.api();
			return !A.bs_aaa(A.bs_F9(), this.strings().key);
		},
		// The client's NowMS with its fraction (performance.now since its base).
		clientMs() {
			const base = window.HEAPF64 ? window.HEAPF64[19826] : 0;
			return base ? performance.now() - base : this.api().bs_af();
		},
		// One original doTimePasses (a step, or the stock wait without one).
		step(wc) { this.api().bs_Cja(wc); },
		// WorldClient::doTimePasses: 1 when this frame's steps were taken here.
		timePasses(wc) {
			let stepped = false;
			try {
				const now = performance.now();
				if (now - this.smoothRead >= 250) {
					const first = this.smoothRead === -Infinity;
					this.smoothRead = now;
					const wanted = this.smoothSetting();
					if (wanted !== this.smooth || first) console.log("[BarSteak] Smooth motion " + (wanted ? "on" : "off") + " (Graphics menu)");
					this.smooth = wanted;
				}
				if (!this.smooth || this.smoothBroken || window.HEAPF32[8703] !== 1) return 0;
				const A = this.api(), I = window.HEAP32, at = (wc + 68) >> 2;
				// A new world client, or steps taken outside this mode: the
				// timeline starts at its newest step.
				if (wc !== this.virtualClient || I[at] !== this.virtualWritten) { this.virtualClient = wc; this.virtual = I[at]; }
				this.smoothLive = now;
				if (A.bs_af() - this.virtual > STALL_MS) {
					I[at] = this.virtual;
					this.step(wc);
					const dt = I[at] - this.virtual;
					this.virtual = this.virtualWritten = I[at];
					if (dt > 0) { stepped = true; this.stepped(wc); }
					return 1;
				}
				while (A.bs_af() - this.virtual >= STEP_MS) {
					const from = A.bs_af() - STEP_MS;
					I[at] = from;
					this.step(wc);
					this.virtualWritten = I[at];
					const dt = I[at] - from; // 10, or 11 when NowMS ticked in between
					if (dt <= 0) break;
					stepped = true;
					this.virtual += dt;
					this.stepped(wc);
				}
				return 1;
			} catch (error) {
				// stock steps from here on; a step already taken stays this frame's
				this.smoothBroken = true;
				failed("smooth motion steps", error);
				return stepped ? 1 : 0;
			}
		},
		stepped(wc) {
			this.record(wc);
			this.stepAt = this.virtual;
		},
		// Every world object's position after a step (smooth_record).
		record(wc) {
			const A = this.api(), I = window.HEAP32, world = I[(wc + 72) >> 2];
			if (!world) return;
			if (world !== this.smoothWorld) { this.tracks.clear(); this.smoothWorld = world; }
			const steps = ++this.trackSteps;
			if (!this.objects) {
				this.objects = window.Module._malloc(12);
				I[this.objects >> 2] = 0; I[(this.objects + 4) >> 2] = 0; I[(this.objects + 8) >> 2] = 0;
			}
			I[(this.objects + 4) >> 2] = I[this.objects >> 2];
			A.bs_Th(world, this.objects);
			const begin = I[this.objects >> 2], end = I[(this.objects + 4) >> 2];
			for (let p = begin; p < end; p += 4) {
				const object = I[p >> 2], id = I[(object + 8) >> 2], x = I[(object + 16) >> 2], y = I[(object + 20) >> 2];
				const track = this.tracks.get(object);
				if (!track) { this.tracks.set(object, {id, px: x, py: y, cx: x, cy: y, step: steps}); continue; }
				const continuing = track.step + 1 === steps && track.id === id;
				track.px = continuing ? track.cx : x; track.py = continuing ? track.cy : y;
				track.cx = x; track.cy = y; track.id = id; track.step = steps;
			}
			for (const [object, track] of this.tracks) if (track.step !== steps) this.tracks.delete(object);
		},
		// Before the world is drawn: each object where it was at this moment,
		// between its last two steps (smooth_apply). `begin`..`end`: this
		// frame's objects (worldDraw's list).
		smoothApply(world, begin, end) {
			this.saved.length = 0;
			try {
				if (!this.smooth || this.smoothBroken || world !== this.smoothWorld || !this.stepAt || performance.now() - this.smoothLive > 100) return;
				const I = window.HEAP32, steps = this.trackSteps;
				const alpha = Math.min(1, Math.max(0, (this.clientMs() - this.stepAt) / STEP_MS));
				for (let p = begin; p < end; p += 4) {
					const object = I[p >> 2], track = this.tracks.get(object);
					if (!track || track.step !== steps) continue;
					const x = I[(object + 16) >> 2], y = I[(object + 20) >> 2];
					if (track.id !== I[(object + 8) >> 2] || x !== track.cx || y !== track.cy) continue;
					const dx = track.cx - track.px, dy = track.cy - track.py;
					if ((!dx && !dy) || Math.abs(dx) > SMOOTH_SNAP || Math.abs(dy) > SMOOTH_SNAP) continue;
					this.saved.push(object, x, y);
					I[(object + 16) >> 2] = Math.round(track.px + dx * alpha);
					I[(object + 20) >> 2] = Math.round(track.py + dy * alpha);
				}
			} catch (error) { failed("smooth motion drawing", error); }
		},
		// After the world is drawn: every object back (smooth_restore), then the
		// motion blur (before the HUD and menus, which stay sharp).
		worldDrawn(view) {
			const I = window.HEAP32, saved = this.saved;
			for (let i = 0; i < saved.length; i += 3) { I[(saved[i] + 16) >> 2] = saved[i + 1]; I[(saved[i] + 20) >> 2] = saved[i + 2]; }
			saved.length = 0;
			if (this.blurFrame) this.blurFrame(view);
			return 0;
		},
		// GraphicsOptions: 0 constructed, 1 refreshed, 2 reset to defaults.
		graphics(dialog, what) {
			try {
				const A = this.api(), I = window.HEAP32, U = window.HEAPU8, {key, label} = this.strings();
				if (what === 0) {
					const last = I[(dialog + 112) >> 2];
					if (!last) return 0;
					const y = I[(last + 20) >> 2] + I[(last + 28) >> 2] + 2;
					const row = A.bs_e8a(52);
					A.bs_uZ(row, label);
					// the change handler, as addCheckbox makes it (a std::function in
					// its small buffer: vtable, key, then __f_ at +16 pointing at it)
					const handler = window.Module._malloc(24);
					I[handler >> 2] = CHECKBOX_HANDLER; I[(handler + 4) >> 2] = key; I[(handler + 16) >> 2] = handler;
					A.bs_H$(I[(row + 48) >> 2] + 32, handler);
					A.bs_vi(I[(CHECKBOX_HANDLER + 16) >> 2], handler);
					window.Module._free(handler);
					I[(row + 16) >> 2] = 60; I[(row + 20) >> 2] = y;
					A.bs_o1(dialog, row);
					// the menu makes a new dialog each time it opens; old ones are gone
					this.smoothRows.delete(dialog);
					if (this.smoothRows.size >= 8) this.smoothRows.delete(this.smoothRows.keys().next().value);
					this.smoothRows.set(dialog, row);
				} else if (what === 2) {
					A.bs_baa(A.bs_F9(), key, 0);
				}
				const row = this.smoothRows.get(dialog);
				if (row) U[I[(row + 48) >> 2] + 52] = this.smoothSetting() ? 1 : 0;
			} catch (error) { failed("Graphics row", error); }
			// the Motion Blur row under it (see "motion blur" below)
			try {
				if (what === 0) {
					const I = window.HEAP32, above = this.smoothRows.get(dialog) || I[(dialog + 112) >> 2];
					this.blurRows.delete(dialog);
					if (above) this.blurRow(dialog, above);
				} else if (what === 2) this.blurStore(0); // Reset to defaults: off
				this.blurLevel = this.blurStored();
				this.blurShow(dialog);
			} catch (error) { failed("Graphics Motion Blur row", error); }
			return 0;
		},
	});

	// --- motion blur: the desktop library's motion_blur and its Graphics row ---
	// USER-REQUESTED 2026-11-29: "Could u add a motion blur slider into the
	// client as well in graphics. for windows mac and web."
	// (research/docs/MOTION_BLUR.md). NOT RUN: written and checked offline only.
	// Frame blending: once the world is drawn (wba, before the HUD and menus,
	// which stay sharp), the image of the frames before is drawn over it and the
	// result is copied into a texture for the next frame, so a moving thing
	// leaves a fading trail. Strength 0 % (the default) makes no draw and no GL
	// call. The share of the old image left after 10 ms is 0.8 x strength; a
	// frame takes that share to the power of its own length / 10 ms (the same
	// trail at any refresh rate), at most 0.9 a frame.
	// The image is drawn through the client's own XDL_DrawTexture (13 ints, an
	// unsigned colour and a BlendMode, as derelictImage calls it), so it is
	// ordered with the world's draws; the copy is WebGL's copyTexSubImage2D
	// into the texture behind the renderer's own texture for it (addTexture of a
	// 16 x 16 canvas; the WebGLTexture is the engine's record of it when it keeps
	// one there, else the texture addTexture left bound, which derelictArt relies
	// on too). Before the copy everything drawn must have reached WebGL: the
	// desktop renderer flushes its batch when the draw mode changes (MEASURED on
	// Windows, research/docs/DAMAGE_NUMBER_CAPTURE.md), so a textured draw is
	// followed by a one-pixel fill at alpha 0 (XDL_FillTri). INFERRED that this
	// engine does the same, and checked as it runs: WebGL's draw calls are
	// counted, and if that fill makes none (an engine that draws only at the
	// frame's end) motion blur turns itself off and says so in the console. The
	// texture is RGB at the viewport's size (the canvas's alpha is not wanted),
	// drawn from its 16 x 16 as the engine knows it (INFERRED: texture
	// coordinates from the engine's own size), flipped vertically (the copy
	// keeps the bottom row first). The bound texture and active unit are put
	// back; errors are drained.
	// Graphics row "BarSteak Motion Blur": no slider of this client is known (the
	// Sound dialog's ui.sliderbg / ui.slider have no documented function), so,
	// as the key master's window, Labels and DialogButtons "-" / "+" (10 % a
	// click; bD buttons with no handlers, acted on in button() above): the name
	// at x 60, the buttons at x 250 where the stock rows have their boxes
	// (INFERRED layout, research/scripts_commented/settings_ui.gd), the value
	// after them. Stored as Settings options like the stock rows: the strength
	// in tenths as four bits (unset = 0); Reset to defaults turns it off.
	const BLUR_BITS = ["barsteakMotionBlur1", "barsteakMotionBlur2", "barsteakMotionBlur4", "barsteakMotionBlur8"];
	const BLUR_LABEL = "BarSteak Motion Blur", BLUR_ID = "BarSteak / Motion Blur ", BLUR_ROW_H = 28, BLUR_BUTTON_W = 32;
	Object.assign(R, {
		blurLevel: 0, blurLogged: -1, blurRead: -Infinity, blurKeys: null,
		blurRows: new Map(), blurButtons: new Map(),
		blurSheet: 0, blurTex: null, blurSheetW: 0, blurSheetH: 0, blurW: 0, blurH: 0, blurMost: 0,
		blurHave: false, blurBroken: false, blurAspectTold: false, blurWorld: 0, blurLast: 0,
		blurKey() { return this.blurKeys || (this.blurKeys = BLUR_BITS.map(key => this.cString(key))); },
		// The menu's strength in tenths (0-10).
		blurStored() {
			const A = this.api(), settings = A.bs_F9(), keys = this.blurKey();
			let level = 0;
			for (let bit = 0; bit < 4; bit++) if (A.bs_aaa(settings, keys[bit]) | 0) level |= 1 << bit;
			return Math.min(level, 10);
		},
		blurStore(level) {
			const A = this.api(), settings = A.bs_F9(), keys = this.blurKey();
			for (let bit = 0; bit < 4; bit++) A.bs_baa(settings, keys[bit], (level >> bit) & 1);
			this.blurLevel = level;
		},
		blurText() { return this.blurLevel ? this.blurLevel * 10 + "%" : "Off"; },
		blurSetText(label) { this.withStrings([this.blurText()], text => this.api().bs_bE(label, text)); },
		// The row's value, in a dialog the client has open (its own calls, or a click).
		blurShow(dialog) {
			const value = this.blurRows.get(dialog);
			if (value) this.blurSetText(value);
		},
		// The row under `above` (the Smooth Motion row, else the last stock row).
		// The dialog's controls below the rows (RESET TO DEFAULTS, DONE) move
		// down when the row would reach them, as far as the dialog's height allows.
		blurRow(dialog, above) {
			const A = this.api(), I = window.HEAP32;
			const rowsEnd = I[(above + 20) >> 2] + I[(above + 28) >> 2], y = rowsEnd + 2;
			const lower = this.uiChildren(dialog).filter(child => child && I[(child + 20) >> 2] >= rowsEnd);
			if (lower.length) {
				const top = Math.min(...lower.map(child => I[(child + 20) >> 2]));
				const bottom = Math.max(...lower.map(child => I[(child + 20) >> 2] + I[(child + 28) >> 2]));
				const need = y + BLUR_ROW_H + 4 - top, room = I[(dialog + 28) >> 2] - 8 - bottom;
				if (need > 0 && need <= room) {
					for (const child of lower) I[(child + 20) >> 2] += need;
					console.log("[BarSteak] Graphics menu: the dialog's buttons moved down " + need + " px for the Motion Blur row");
				} else if (need > 0) console.warn("[BarSteak] Graphics menu: no room for the Motion Blur row (" + (need - Math.max(room, 0)) + " px short); it overlaps the dialog's buttons");
			}
			const name = this.uiLabel(BLUR_LABEL, "TenbyFive", 15, -1), value = this.uiLabel(this.blurText(), "TenbyFive", 15, -1);
			const minus = this.uiButton("-", BLUR_ID + "-", BLUR_BUTTON_W, BLUR_ROW_H), plus = this.uiButton("+", BLUR_ID + "+", BLUR_BUTTON_W, BLUR_ROW_H);
			const middle = label => y + Math.trunc((BLUR_ROW_H - I[(label + 28) >> 2]) / 2);
			this.uiAt(name, 60, middle(name));
			this.uiAt(minus, 250, y);
			this.uiAt(plus, 250 + BLUR_BUTTON_W + 6, y);
			this.uiAt(value, 250 + 2 * BLUR_BUTTON_W + 18, middle(value));
			for (const element of [name, minus, plus, value]) A.bs_o1(dialog, element);
			if (this.blurRows.size >= 8) this.blurRows.delete(this.blurRows.keys().next().value);
			this.blurRows.set(dialog, value);
			// a freed button's address may be another's later: the id is checked on a click
			while (this.blurButtons.size >= 16) this.blurButtons.delete(this.blurButtons.keys().next().value);
			this.blurButtons.set(minus, {value, step: -1, id: BLUR_ID + "-"});
			this.blurButtons.set(plus, {value, step: 1, id: BLUR_ID + "+"});
		},
		// DialogButton's click (aD): 1 for the row's "-" / "+".
		blurClick(button) {
			const entry = this.blurButtons.get(button);
			try {
				if (this.stdString(button + 64) !== entry.id) { this.blurButtons.delete(button); return 0; }
				this.blurStore(Math.max(0, Math.min(10, this.blurStored() + entry.step)));
				this.blurRead = performance.now();
				this.blurSetText(entry.value);
			} catch (error) { failed("Motion Blur button", error); }
			return 1;
		},
		blurOff(why) {
			this.blurBroken = true; this.blurHave = false;
			console.warn("[BarSteak] Motion blur off for this page: " + why);
			return false;
		},
		blurDrain(gl) {
			let first = 0;
			for (let i = 0; i < 16; i++) { const error = gl.getError(); if (!error) break; if (!first) first = error; }
			return first;
		},
		// The renderer's own texture for the image, and WebGL's draw count.
		blurTexture() {
			if (this.blurSheet) return true;
			if (this.blurBroken) return false;
			const engine = window.XDL && window.XDL.renderEngine, M = window.Module;
			const gl = engine && engine.name === "webgl" && M && M.ctx && M.ctx.copyTexSubImage2D ? M.ctx : null;
			if (!gl || typeof engine.addTexture !== "function" || typeof engine.getTextureSize !== "function" ||
				typeof window.__Z15XDL_DrawTextureiiiiiiiiiiiiij9BlendMode !== "function" || typeof window.__Z11XDL_FillTriiiiiiij9BlendMode !== "function")
				return this.blurOff("this page's renderer is not the WebGL one it was written for (" + (engine && engine.name) + ")");
			const drawable = document.createElement("canvas");
			drawable.width = drawable.height = 16;
			const before = gl.getParameter(gl.TEXTURE_BINDING_2D);
			const sheet = engine.addTexture(drawable);
			const bound = gl.getParameter(gl.TEXTURE_BINDING_2D), size = sheet ? engine.getTextureSize(sheet) : null;
			let texture = null;
			if (size && typeof size === "object") for (const key of Object.keys(size)) if (size[key] instanceof WebGLTexture) { texture = size[key]; break; }
			if (!texture && bound && bound !== before) texture = bound;
			if (!sheet || !texture || !size || !(size.width > 0) || !(size.height > 0)) return this.blurOff("the renderer did not make its texture");
			this.blurMost = gl.getParameter(gl.MAX_TEXTURE_SIZE) | 0;
			this.blurDrain(gl);
			// count WebGL's draw calls (the flush check in blurFrame)
			if (gl.__barsteakDraws === undefined) {
				gl.__barsteakDraws = 0;
				for (const name of ["drawArrays", "drawElements", "drawArraysInstanced", "drawElementsInstanced", "drawRangeElements"]) {
					const original = gl[name];
					if (typeof original !== "function") continue;
					gl[name] = function () { gl.__barsteakDraws++; return original.apply(this, arguments); };
				}
			}
			this.blurSheet = sheet; this.blurTex = texture; this.blurSheetW = size.width | 0; this.blurSheetH = size.height | 0;
			console.log("[BarSteak] Motion blur: texture " + sheet + " (" + this.blurSheetW + "x" + this.blurSheetH + " as the renderer knows it; MAX_TEXTURE_SIZE " + this.blurMost + ")");
			return true;
		},
		// After the world is drawn (worldDrawn, wba): `view` is the WorldView.
		blurFrame(view) {
			if (this.blurBroken || !view) { this.blurHave = false; return; }
			try {
				const now = performance.now();
				if (now - this.blurRead >= 250) { this.blurRead = now; this.blurLevel = this.blurStored(); }
				const level = this.blurLevel;
				if (level !== this.blurLogged) { this.blurLogged = level; console.log("[BarSteak] Motion blur " + (level ? level * 10 + "%" : "off") + " (Graphics menu)"); }
				const I = window.HEAP32, world = I[(view + 32) >> 2];
				if (level <= 0 || !world) { this.blurHave = false; return; }
				if (!this.blurTexture()) return;
				const gl = window.Module.ctx;
				const viewport = gl.getParameter(gl.VIEWPORT), vx = viewport[0] | 0, vy = viewport[1] | 0, vw = viewport[2] | 0, vh = viewport[3] | 0;
				// the canvas (what the world is drawn in): the stage's size (+4), else the view's
				const stage = I[(view + 4) >> 2];
				let cw = I[(view + 24) >> 2], ch = I[(view + 28) >> 2];
				if (stage && I[(stage + 24) >> 2] > 0 && I[(stage + 28) >> 2] > 0) { cw = I[(stage + 24) >> 2]; ch = I[(stage + 28) >> 2]; }
				if (vw <= 0 || vh <= 0 || cw <= 0 || ch <= 0) { this.blurHave = false; return; }
				// the canvas fills the viewport at one scale; anything else is not drawn on
				const across = cw * vh, down = ch * vw;
				if (Math.abs(across - down) * 50 > Math.max(across, down)) {
					if (!this.blurAspectTold) { this.blurAspectTold = true; console.warn("[BarSteak] Motion blur: canvas " + cw + "x" + ch + " does not fit the WebGL viewport " + vw + "x" + vh + "; not drawn"); }
					this.blurHave = false;
					return;
				}
				if (this.blurMost > 0 && (vw > this.blurMost || vh > this.blurMost)) { this.blurOff("the viewport is larger than MAX_TEXTURE_SIZE"); return; }
				const fresh = this.blurHave && world === this.blurWorld && vw === this.blurW && vh === this.blurH && now - this.blurLast <= 100;
				let alpha = 0;
				if (fresh) {
					const share = 0.8 * level / 10, span = Math.min(50, Math.max(1, now - this.blurLast));
					alpha = Math.round(Math.min(0.9, Math.pow(share, span / 10)) * 255);
				}
				// A textured draw (flushes pending fills), then a fill: one pixel's
				// triangle at alpha 0, which changes no pixel (flushes the textured
				// batch, this draw included). Flip 2 is vertical, about (0, h), as
				// drawObject passes FrameElement's flips.
				const draw = window.__Z15XDL_DrawTextureiiiiiiiiiiiiij9BlendMode, fill = window.__Z11XDL_FillTriiiiiiij9BlendMode;
				if (alpha) draw(this.blurSheet, 0, 0, this.blurSheetW, this.blurSheetH, 0, 0, cw, ch, 0, 0, ch, 2, (alpha & 255) << 24, 1);
				else draw(this.blurSheet, 0, 0, this.blurSheetW, this.blurSheetH, 0, 0, 1, 1, 0, 0, 1, 2, 1 << 24, 1);
				const drawn = gl.__barsteakDraws;
				fill(0, 0, 1, 0, 0, 1, 0, 1);
				if (gl.__barsteakDraws === drawn) { this.blurOff("the renderer drew nothing when its draw mode changed (it may draw only at the frame's end)"); return; }
				const unit = gl.getParameter(gl.ACTIVE_TEXTURE);
				gl.activeTexture(gl.TEXTURE0);
				const previous = gl.getParameter(gl.TEXTURE_BINDING_2D);
				gl.bindTexture(gl.TEXTURE_2D, this.blurTex);
				if (vw !== this.blurW || vh !== this.blurH) {
					gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGB, vw, vh, 0, gl.RGB, gl.UNSIGNED_BYTE, null);
					gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
					gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
					gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
					gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
					this.blurW = vw; this.blurH = vh;
				}
				gl.copyTexSubImage2D(gl.TEXTURE_2D, 0, 0, 0, vx, vy, vw, vh);
				gl.bindTexture(gl.TEXTURE_2D, previous);
				gl.activeTexture(unit);
				const error = this.blurDrain(gl);
				if (error) { this.blurW = this.blurH = 0; this.blurOff("WebGL error 0x" + error.toString(16) + " copying the frame"); return; }
				this.blurHave = true; this.blurWorld = world; this.blurLast = now;
			} catch (error) {
				this.blurBroken = true; this.blurHave = false;
				failed("motion blur", error);
			}
		},
	});

	// The client's loop stopped (an error it could not get past) or stopped
	// drawing the world: say so once, with where this runtime was.
	let loopSeen = -1, loopStill = 0, loopTold = false;
	setInterval(() => {
		if (!active || !window.Browser || !window.Browser.mainLoop || document.visibilityState !== "visible") { loopStill = 0; return; }
		const now = window.Browser.mainLoop.currentFrameNumber | 0;
		if (now !== loopSeen) { loopSeen = now; loopStill = 0; loopTold = false; return; }
		if (now <= 0 || ++loopStill < 4 || loopTold) return;
		loopTold = true;
		tell("the client's loop has stopped at frame " + now + " (world frames " + (R.frames || 0) + "; packs " + [...R.packs.keys()].join(",") +
			"; asked " + [...R.asked].join(",") + "; loading " + [...R.loading].join(",") + ")");
	}, 2000);

	// Client add-ons (research/docs/SUPERIOR_IMPLANTS.md), as the desktop
	// library serves them (client-addons/ beside it): the stock `base` set with
	// the Superior implants' sprites and loot-superior-* clips appended, every
	// stock sprite index kept (research/tools/client_addons/build_superior_base.py).
	// The client fetches a set's descriptor with XMLHttpRequest
	// (XDL_LoadTextFile) and its pages with `new Image` (XDL.loadTexture), both
	// as "texture/<file>"; in a BarSteak session the two base files come from
	// /play/client-addons/ (CORS: Caddy's /play/ answers any origin, and the
	// image asks anonymously so WebGL may use it). Official play is untouched.
	// Only once the server is seen to serve the add-on (its addon.txt answers):
	// a missing file would leave the client retrying the base set forever. A
	// page that fails to load sends the client's own retry to the stock file.
	const ADDON_FILES = ["base.d.krtr_qDcGGKK6e7e1Hjk2w.bpb", "base.1.j_z_6z4bG7QN93eXF12ccw.png"];
	const addonBase = () => FIXED ? new URL("/play/client-addons/superior_implants/", FIXED.replace(/^ws/, "http")).href
		: "https://" + bridgeHost + "/play/client-addons/superior_implants/";
	let addonReady = false;
	// The clips the add-on adds (its clips.txt, build_superior_base.py), told
	// to the server in report 136 once both files came from the add-on, as the
	// desktop modules' " addon-clips=": the server picks the Toaster spawner's
	// art by it (ExtraShells::dispenser_art), a stock clip without.
	let addonClips = "";
	const addonServed = new Set();
	try {
		fetch(addonBase() + "addon.txt", { cache: "no-store" })
			.then(response => {
				addonReady = response.ok;
				if (!response.ok) return;
				fetch(addonBase() + "clips.txt", { cache: "no-store" })
					.then(clips => clips.ok ? clips.text() : "")
					// ':' too: an amendment is reported as "<clip>:<map>" (toaster:xmas),
					// and with it in clips.txt the whole list was refused (MEASURED
					// 2026-11-15: report 136 went out with no addon-clips)
					.then(text => { text = String(text).trim(); if (/^[A-Za-z0-9_.,:-]+$/.test(text)) addonClips = text; })
					.catch(() => {});
			})
			.catch(() => { addonReady = false; });
	} catch (error) { /* no fetch: the stock files */ }
	const addonClipsWord = () => addonReady && addonClips && addonServed.size === ADDON_FILES.length ? " addon-clips=" + addonClips : "";
	const addonUrl = url => {
		if (!active || !addonReady) return "";
		const found = /(?:^|\/)texture\/([^/?#]+)(?:[?#]|$)/.exec(url);
		if (!found || !ADDON_FILES.includes(found[1])) return "";
		addonServed.add(found[1]);
		return addonBase() + found[1];
	};
	const open = XMLHttpRequest.prototype.open;
	XMLHttpRequest.prototype.open = function (method, url, ...rest) {
		this.__barsteakClient = /\.mvmmoclient\.js(\?|$)/.test(String(url));
		const addon = addonUrl(String(url));
		if (addon) url = addon;
		return open.call(this, method, url, ...rest);
	};
	const imageSrc = Object.getOwnPropertyDescriptor(HTMLImageElement.prototype, "src");
	Object.defineProperty(HTMLImageElement.prototype, "src", {
		configurable: true,
		enumerable: imageSrc.enumerable,
		get() { return imageSrc.get.call(this); },
		set(value) {
			const addon = addonUrl(String(value));
			if (addon) {
				this.crossOrigin = "anonymous";
				value = addon;
				this.addEventListener("error", () => {
					addonReady = false;
					console.warn("[BarSteak] Client add-on page did not load; the stock base set is used");
				}, { once: true });
			}
			imageSrc.set.call(this, value);
		},
	});
	const responseText = Object.getOwnPropertyDescriptor(XMLHttpRequest.prototype, "responseText");
	const response = Object.getOwnPropertyDescriptor(XMLHttpRequest.prototype, "response");
	Object.defineProperty(XMLHttpRequest.prototype, "responseText", {
		configurable: true,
		get() {
			if (!this.__barsteakClient || this.readyState !== 4) return responseText.get.call(this);
			if (this.__barsteakEdited !== undefined) return this.__barsteakEdited;
			// the download as it came (see "Another copy" above)
			let text = null;
			try { const raw = response.get.call(this); if (typeof raw === "string") text = raw; } catch (error) { /* below */ }
			if (text === null) text = responseText.get.call(this);
			if (typeof text !== "string") return text;
			this.__barsteakEdited = edit(text);
			return this.__barsteakEdited;
		},
	});

	// Leaving the page closes its sockets to the bridge. MEASURED 2026-11-11
	// (headless Chrome 157): a page that navigated away went into the
	// back/forward cache with its game socket still open (TCP ESTABLISHED, no
	// close), so its session stayed on the server until the server's 45 s
	// timeout, and the player's next session waited that long for its save.
	// pagehide comes on every navigation, closing and entry into that cache;
	// a page brought back reconnects as after any lost connection.
	const openSockets = new Set();
	window.addEventListener("pagehide", () => {
		for (const socket of openSockets) {
			try { socket.close(1000, "page left"); } catch (error) { /* closed already */ }
		}
		openSockets.clear();
	});
	const Native = window.WebSocket;
	function BarSteakSocket(url, protocols) {
		url = String(url);
		if (active && /sbmach\.com/i.test(url)) url = bridge();
		const ours = active && isBridge(url);
		if (ours && !/[?&]bs=\d+/.test(url)) url += (url.includes("?") ? "&" : "?") + "bs=" + RUNTIME;
		const socket = protocols === undefined ? new Native(url) : new Native(url, protocols);
		if (ours) {
			bridgeSocket = socket;
			// first on the socket, before the client's own Connect (this
			// listener is added before the client's)
			socket.addEventListener("message", event => noticeRefusal(event.data));
			openSockets.add(socket);
			socket.addEventListener("close", () => openSockets.delete(socket));
			socket.addEventListener("open", () => {
				const key = device();
				if (key) {
					const frame = new Uint8Array(5 + key.length);
					frame[0] = 137;
					frame[4] = key.length;
					for (let i = 0; i < key.length; i++) frame[5 + i] = key.charCodeAt(i);
					try { socket.send(frame.buffer); } catch (error) { /* the socket closed at once */ }
				}
				const name = new TextEncoder().encode(officialName());
				if (name.length) {
					const frame = new Uint8Array(5 + name.length);
					frame[0] = 144;
					frame[4] = name.length;
					frame.set(name, 5);
					try { socket.send(frame.buffer); } catch (error) { /* the socket closed at once */ }
				}
				flushTrouble();
			});
		}
		return socket;
	}
	BarSteakSocket.prototype = Native.prototype;
	for (const key of ["CONNECTING", "OPEN", "CLOSING", "CLOSED"]) BarSteakSocket[key] = Native[key];
	window.WebSocket = BarSteakSocket;
})();
