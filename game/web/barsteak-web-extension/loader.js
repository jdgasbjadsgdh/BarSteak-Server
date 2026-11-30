// BarSteak extension loader: keeps an installed extension current by itself.
// USER-REQUESTED 2026-11-10: "I just want the itch.io link to work no matter
// what", after the user's own browser kept playing on the extension's version 2
// (an unpacked extension keeps the files it was installed with) and showed
// every bug fixed since. The bookmark always loads the server's inject.js; now
// the extension does too, one page load later:
//  * the newest inject.js this browser has seen from the BarSteak server is
//    kept in this page's storage and runs here, at document_start, when it is
//    newer than the copy that came with the extension (inject.js, the next
//    content script, then steps aside: it runs only when no copy of its
//    version or newer already did);
//  * the server's copy is fetched in the background on every visit; a newer
//    one is stored for the next load, and a note asks to reload.
// Offline, or with the server down, the copy that came with the extension runs.
// Nothing is fetched from anywhere but the BarSteak server's /play/: its
// reserved address first, then the old one (the server moved on 2026-11-10 and
// the old address answers for a while; inject.js uses the same order).
(() => {
	const SERVERS = ["https://193-122-239-245.sslip.io/play/inject.js", "https://150-136-45-125.sslip.io/play/inject.js"];
	// inject.js's RUNTIME (research/tools/web_installer_package.py checks they match)
	const BUNDLED = 21;
	const KEY = "barsteak:inject";
	const version = text => {
		const found = /const RUNTIME = (\d+);/.exec(text || "");
		return found ? Number(found[1]) : 0;
	};
	let stored = "";
	try { stored = localStorage.getItem(KEY) || ""; } catch (error) { /* storage blocked */ }
	let running = BUNDLED;
	if (version(stored) > BUNDLED) {
		try {
			const script = document.createElement("script");
			script.textContent = stored + "\n//# sourceURL=barsteak-inject-stored.js";
			(document.head || document.documentElement).appendChild(script);
			script.remove();
			running = version(stored);
		} catch (error) { /* the bundled copy runs */ }
	}
	// The first address that answers with an inject.js.
	const fetchFirst = async () => {
		for (const url of SERVERS) {
			const stop = typeof AbortController === "function" ? new AbortController() : null;
			const timer = setTimeout(() => stop && stop.abort(), 8000);
			try {
				const response = await fetch(url + "?" + Date.now(), { cache: "no-store", signal: stop ? stop.signal : undefined });
				if (response.ok) {
					const text = await response.text();
					if (version(text)) return text;
				}
			} catch (error) { /* the next address */ } finally { clearTimeout(timer); }
		}
		return "";
	};
	fetchFirst()
		.then(text => {
			const served = version(text);
			if (served <= running) return;
			try { localStorage.setItem(KEY, text); } catch (error) { return; }
			const say = () => {
				if (document.getElementById("barsteak-update")) return;
				const note = document.createElement("div");
				note.id = "barsteak-update";
				note.style.cssText = "position:fixed;left:0;right:0;top:0;z-index:99999;padding:10px 16px;background:#ff9b00;color:#111;" +
					"font:15px/1.4 system-ui,sans-serif;text-align:center;cursor:pointer";
				note.textContent = "BarSteak has been updated. Click here (or reload the page) to play the new version.";
				note.onclick = () => location.reload();
				(document.body || document.documentElement).appendChild(note);
			};
			if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", say); else say();
		})
		.catch(() => { /* offline: nothing to do */ });
})();
