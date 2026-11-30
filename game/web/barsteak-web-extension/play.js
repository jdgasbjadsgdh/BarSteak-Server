// "Play BarSteak": the BarSteak extension without installing it.
// USER-REQUESTED 2026-11-09: "can u just make the web extension easier to
// download. Like maybe something u run that makes it automatically install in
// ur browser". Browsers do not let anything install an extension on its own,
// so this is a bookmark instead: clicked on www.starbreak.com, its one line
// (see multiplayer.html) loads this file from the BarSteak server, which
// writes the official page into a starbreak.com tab with the extension's
// inject.js (served beside this file) running first, exactly as the
// extension's content script does. Nothing of Crunchy's is copied: the page
// and the client still come from starbreak.com. The tab is
// www.starbreak.com/tou.html (a page without the client) so no official client
// is running in it when the BarSteak one starts.
//
// USER-REQUESTED 2026-11-10: "It should work in any browser as well", and an
// old BarSteak extension must not need removing first (inject.js takes over
// from any older copy). So that no browser setting gets in the way:
//  * the new tab is opened by the bookmark itself, during the click: a tab
//    opened later (this file arrives after a download) is a pop-up that
//    Safari and Firefox may block. The bookmark hands it over as
//    window.__barsteakTab; an older bookmark has not, and this file opens it.
//  * clicked on tou.html, where no client runs, the game plays in that tab;
//    when a browser blocks the new tab anyway, this tab goes to tou.html and
//    one more click plays there. No pop-up permission is needed at all.
//  * inject.js runs in the tab's window before the page is written, from its
//    text: Chrome may block a cross-site script that document.write adds when
//    the connection is slow, and the client would then start unedited. While
//    the server does not let this page read inject.js (CORS), it is a script
//    tag as before.
(() => {
	const HERE = document.currentScript ? document.currentScript.src : "";
	const BASE = HERE ? new URL(".", HERE).href : "https://193-122-239-245.sslip.io/play/";
	const PAGE = "https://www.starbreak.com/tou.html";
	const handed = window.__barsteakTab;
	try { delete window.__barsteakTab; } catch (_) { window.__barsteakTab = undefined; }
	if (!/(^|\.)starbreak\.com$/.test(location.hostname)) {
		if (confirm("Play BarSteak works on starbreak.com. Open starbreak.com now? Then press Play BarSteak again.")) location.href = PAGE;
		return;
	}
	const here = location.pathname === "/tou.html";
	let tab = here ? window : handed;
	if (!here && (!tab || tab.closed)) tab = window.open(PAGE, "_blank");
	if (!tab) {
		alert("Your browser blocked the new tab. This tab now switches to a StarBreak page: press Play BarSteak once more there.");
		location.href = PAGE;
		return;
	}
	const code = fetch(BASE + "inject.js?" + Date.now(), { cache: "no-store" })
		.then(response => response.ok ? response.text() : null)
		.then(text => text && /const RUNTIME = \d+;/.test(text) ? text : null)
		.catch(() => null);
	Promise.all([fetch("/", { cache: "no-store" }).then(response => response.text()), code])
		.then(([html, text]) => {
			const write = () => {
				const doc = tab.document;
				doc.open();
				let page = html;
				if (text) tab.eval(text + "\n//# sourceURL=" + BASE + "inject.js");
				else page = html.replace("<head>", "<head><script src=\"" + BASE + "inject.js?" + Date.now() + "\"><\/script>");
				doc.write(page);
				doc.close();
			};
			if (tab === window) return write();
			const started = Date.now();
			const timer = setInterval(() => {
				let ready = false;
				try { ready = tab.location.pathname === "/tou.html" && tab.document.readyState === "complete"; } catch (_) {}
				if (!ready) {
					if (Date.now() - started > 20000) clearInterval(timer);
					return;
				}
				clearInterval(timer);
				write();
			}, 100);
		})
		.catch(error => alert("Could not load StarBreak: " + error));
})();
