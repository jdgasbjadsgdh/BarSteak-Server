// The client add-on as a texture set of its own, loaded after the game has
// read its texture list ("addon-state=late"). Platform-free; used by the
// Windows module (windows/barsteak_client.cpp late_addon_tick) and the Mac
// rehearsal (research/tools/client_addons/late_addon_rehearsal.cpp), and
// tested on its own (research/tools/client_addons/late_addon_test.py).
//
// URGENT 2026-11-16 (USER-REPORTED, relayed: "windows players are STILL
// reporting not being able to see ultrites"; the user chose "The full fix"):
// Windows SBPE starts the game running and injects later, so the module's
// barsteak_init runs after TextureLoader() parsed dataVersion and loadBase()
// loaded base/title/ui. The overlay can no longer join `base`.
//
// DISASSEMBLED (Windows 1.14.6; Mac 1.14.6 the same code): loadInternal
// looks a set up by name in the parsed dataVersion and exit()s for an unknown
// one; TextureRequest(PVidDescription const&) copies the description into a
// new Texture; run() loads "texture/<name>.<descriptor id>.bpb" and each
// "texture/<name>.<image id>.png" synchronously; checkDone, once every
// request's texture has its description and pages, calls
// TextureManager::addTexture for each, then clears the requests and calls
// (and clears) the loader's done callbacks. addTexture registers each clip by
// name and exit()s on a name already registered ("Conflicting vid").
//
// So: one set, "barsteak-addons", built straight into a TextureRequest (never
// looked up by name), whose descriptor is the add-on fragment WITHOUT every
// clip the game already knows (TextureManager::find) and without the
// amendments (clips with no states that add maps to a pack's own clip, e.g.
// the Toaster's hats on `toaster`: on their own they would be a second
// `toaster`). The fragment's clips draw only its own sprites (the merge moves
// them all by one offset), so on its own page they need no moving.
#pragma once
#include <functional>
#include <set>
#include <string>
#include <vector>
#include "addon_overlay.h"

namespace late_addon {

constexpr const char *SET = "barsteak-addons";
constexpr const char *DESCRIPTOR = "d.barsteak";  // "texture/barsteak-addons.d.barsteak.bpb"
constexpr const char *IMAGE = "0.barsteak";       // "texture/barsteak-addons.0.barsteak.png"

// The paths the game's loaders ask for ("data/" + run()'s).
inline std::string descriptor_path() { return std::string("data/texture/") + SET + "." + DESCRIPTOR + ".bpb"; }
inline std::string page_path() { return std::string("data/texture/") + SET + "." + IMAGE + ".png"; }
// What XDL_LoadTextureFile is handed (SBPE's hook splits it: [0] "texture",
// sid[0] "0", not "m0", so it returns early).
inline std::string page_texture_name() { return std::string("texture/") + SET + "." + IMAGE + ".png"; }

// The PVidDescription { 1 name, 2 descriptor id, 3 image id } for the set.
inline std::string description() {
	std::string out;
	overlay::put_field(out, 1, 2, 0, SET);
	overlay::put_field(out, 2, 2, 0, DESCRIPTOR);
	overlay::put_field(out, 3, 2, 0, IMAGE);
	return out;
}

struct Stripped {
	std::string descriptor;                     // the fragment as the set's own descriptor
	std::vector<std::string> added, known, amendments, repeated;
	size_t sprites = 0;
};

// The highest sprite index a clip's parts and character maps name (-1: none);
// false when it is not well formed.
inline bool highest_sprite(const std::string &message, int depth, int64_t &highest) {
	std::vector<overlay::Item> items;
	if (!overlay::parse(message, items)) return false;
	for (const overlay::Item &item : items) {
		bool index = (depth == 3 && item.field == 1 && item.wire == 0) || (depth == 12 && (item.field == 1 || item.field == 2) && item.wire == 0);
		if (index) { if (int64_t(item.number) > highest) highest = int64_t(item.number); continue; }
		if (item.wire != 2) continue;
		int next = depth == 0 && item.field == 4 ? 1 : depth == 1 && item.field == 7 ? 2 : depth == 2 && item.field == 1 ? 3
			: depth == 0 && item.field == 3 ? 11 : depth == 11 && item.field == 2 ? 12 : -1;
		if (next >= 0 && !highest_sprite(item.bytes, next, highest)) return false;
	}
	return true;
}

// `fragment` (a one-page add-on descriptor) as a set of its own: its page,
// and the clips `known` does not name, that are not amendments, once each.
// False (`why`) when it is not one well-formed page, or a kept clip names a
// sprite past the page; nothing to add is not a failure (added empty).
inline bool strip(const std::string &fragment, const std::function<bool(const std::string &)> &known, Stripped &out, std::string &why) {
	out = Stripped();
	std::vector<overlay::Item> top;
	if (!overlay::parse(fragment, top)) { why = "the add-on descriptor is not a protobuf message"; return false; }
	std::vector<overlay::Item> kept;
	std::set<std::string> seen;
	size_t pages = 0;
	for (const overlay::Item &item : top) {
		if (item.field != 1 || item.wire != 2) continue;
		std::vector<overlay::Item> sprites;
		if (!overlay::parse(item.bytes, sprites)) { why = "the add-on page is not well formed"; return false; }
		++pages;
		for (const overlay::Item &s : sprites) if (s.field == 1 && s.wire == 2) ++out.sprites;
	}
	if (pages != 1) { why = "the add-on descriptor is not one page"; return false; }
	for (const overlay::Item &item : top) {
		if (item.field == 1 && item.wire == 2) {
			kept.push_back(item);
		} else if (item.field == 5 && item.wire == 2) {
			std::string name;
			if (!overlay::clip_name(item.bytes, name) || name.empty()) { why = "an add-on clip has no name"; return false; }
			if (overlay::amendment(item.bytes)) { out.amendments.push_back(name); continue; }
			if (known(name)) { out.known.push_back(name); continue; }
			if (!seen.insert(name).second) { out.repeated.push_back(name); continue; }
			int64_t highest = -1;
			if (!highest_sprite(item.bytes, 0, highest)) { why = "add-on clip " + name + " is not well formed"; return false; }
			if (highest >= int64_t(out.sprites)) { why = "add-on clip " + name + " names a sprite past its page"; return false; }
			out.added.push_back(name);
			kept.push_back(item);
		} else {
			why = "the add-on descriptor has a field a set of its own cannot keep (" + std::to_string(item.field) + ")";
			return false;
		}
	}
	out.descriptor = overlay::encode(kept);
	return true;
}

// ---------------------------------------------------------------------------
// The amendments too (USER-REQUESTED 2026-11-16: "it shuold get the toaster
// hats too"). An amendment adds character maps to one of the pack's own
// clips (the Toaster's hats and tier looks on `toaster`, `toasterstar`,
// `auratoasterstar`), and its maps name both the pack's sprites and the
// add-on's, so the amended clip has to live in a texture that holds both.
// Dropping and reloading `base` would free every Visual the game already
// holds; instead a second set, "barsteak-hats", carries the pack's pages (the
// module points them at `base`'s own loaded sheets, so nothing is loaded
// twice: its own files are 1x1 stand-ins) plus the add-on page, and only the
// amended clips, under names of their own (HATS_PREFIX + name: a clip name
// the game already has would exit()). The module then points the game's
// names at them (TextureManager's name map), so `toaster` draws with the maps
// from then on; the old visuals stay allocated and unchanged,
// under the hats-set names (swapped, so each Visual is in the map once).
constexpr const char *HATS_SET = "barsteak-hats";
constexpr const char *HATS_PREFIX = "barsteak-hats.";

inline std::string hats_descriptor_path() { return std::string("data/texture/") + HATS_SET + "." + DESCRIPTOR + ".bpb"; }
// image i of the hats set: "<i>.barsteak" (pages 0..n-1 the pack's, n the add-on's)
inline std::string hats_image(size_t i) { return std::to_string(i) + ".barsteak"; }
inline std::string hats_page_path(size_t i) { return std::string("data/texture/") + HATS_SET + "." + hats_image(i) + ".png"; }
inline std::string hats_page_texture_name(size_t i) { return std::string("texture/") + HATS_SET + "." + hats_image(i) + ".png"; }
inline std::string hats_description(size_t pack_pages) {
	std::string out;
	overlay::put_field(out, 1, 2, 0, HATS_SET);
	overlay::put_field(out, 2, 2, 0, DESCRIPTOR);
	for (size_t i = 0; i <= pack_pages; ++i) overlay::put_field(out, 3, 2, 0, hats_image(i));
	return out;
}

struct Hats {
	std::string descriptor;            // the hats set's descriptor
	std::vector<std::string> clips;    // the pack's clips amended (their own names)
	std::vector<std::string> maps;     // "<clip>:<map>", as report 136 names them
	std::vector<std::string> skipped;  // amendments the pack's clip did not take (why)
};

// `installed` (the pack's descriptor, `pack_pages` pages) merged with the
// add-on `fragment` as the normal path merges it (overlay::merge), then only
// its pages and the amended clips, renamed HATS_PREFIX + name. Nothing
// amended is not a failure (clips empty).
inline bool hats(const std::string &installed, const std::string &fragment, size_t pack_pages, Hats &out, std::string &why) {
	out = Hats();
	overlay::Shape have;
	if (!overlay::shape(installed, have)) { why = "the pack's descriptor is not a protobuf message"; return false; }
	if (have.pages != pack_pages) { why = "the pack's descriptor has " + std::to_string(have.pages) + " pages, its texture " + std::to_string(pack_pages); return false; }
	std::string merged;
	overlay::Merged report;
	if (!overlay::merge(installed, fragment, pack_pages, merged, report, why)) return false;
	out.skipped = report.skipped;
	std::set<std::string> amended;
	for (const std::string &name : report.amended) {
		out.maps.push_back(name);
		amended.insert(name.substr(0, name.find(':')));
	}
	std::vector<overlay::Item> top;
	if (!overlay::parse(merged, top)) { why = "the merged descriptor is not well formed"; return false; }
	std::vector<overlay::Item> kept;
	size_t pages = 0;
	for (const overlay::Item &item : top) {
		if (item.field == 1 && item.wire == 2) { kept.push_back(item); ++pages; continue; }
		if (item.field != 5 || item.wire != 2) continue;     // tile sets and the rest: the pack has them
		std::string name;
		if (!overlay::clip_name(item.bytes, name) || !amended.count(name)) continue;
		std::vector<overlay::Item> fields;
		if (!overlay::parse(item.bytes, fields)) { why = "amended clip " + name + " is not well formed"; return false; }
		for (overlay::Item &f : fields) if (f.field == 1 && f.wire == 2) f.bytes = HATS_PREFIX + name;
		overlay::Item renamed = item;
		renamed.bytes = overlay::encode(fields);
		kept.push_back(renamed);
		out.clips.push_back(name);
	}
	if (pages != pack_pages + 1) { why = "the merged descriptor has " + std::to_string(pages) + " pages"; return false; }
	out.descriptor = overlay::encode(kept);
	return true;
}

} // namespace late_addon
