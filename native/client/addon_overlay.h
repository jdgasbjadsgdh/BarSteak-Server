// Client add-on overlays: art added on top of whatever texture pack the
// player has installed (research/docs/SUPERIOR_IMPLANTS.md, "Any base pack").
// Shared by the Mac module (retail_menu.cpp) and the Windows DLL
// (windows/barsteak_client.cpp); platform-free, so it is also built and run
// on its own by research/tools/client_addons/overlay_merge_test.cpp.
//
// USER-REQUESTED 2026-11-13 (relayed): "can we just make it so that he can have
// the new textures even if his other textures are altered?" -- a player whose
// `base` files are modded (an SBPE texture pack, minimal textures) got none of
// the add-on, which used to replace the two stock base files outright and
// only when they were stock.
//
// How the client finds a pack's art (DISASSEMBLED, Mac 1.14.6 and Windows
// 1.14.6): TextureLoader's constructor reads data/texture/dataVersion.bpb
// through FileUtil::readFile (Mac 0x100007980, Windows 0x404970) into a
// DataVersion { 1 version, 2 time, 3 repeated PVidDescription { 1 name,
// 2 descriptor id, 3 repeated image id } }. TextureRequest::run then loads
// "texture/<name>.<descriptor id>.bpb" (XDL_LoadTextFile) and, for each image
// id in order, "texture/<name>.<image id>.png" (XDL_LoadTextureFile): image i
// is the descriptor's page i (the descriptor's field 1, in order). A sprite's
// index counts across all pages; a clip's parts and character maps name
// sprites by that index.
//
// So an add-on is a page of its own: its image id is appended to the pack's
// PVidDescription (add_image), its page and clips are appended to the pack's
// descriptor as installed (merge: its sprite indices moved past the pack's
// own), and the module serves its image for that id. Nothing the player
// installed changes; a clip the installed pack already has is left as the
// pack has it.
#pragma once
#include <algorithm>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace overlay {

struct Item { uint32_t field = 0, wire = 0; uint64_t number = 0; std::string bytes; size_t start = 0, end = 0; };

inline bool read_varint(const std::string &data, size_t &at, uint64_t &value) {
	value = 0;
	for (int shift = 0; shift < 64; shift += 7) {
		if (at >= data.size()) return false;
		uint8_t byte = uint8_t(data[at++]);
		value |= uint64_t(byte & 127) << shift;
		if (byte < 128) return true;
	}
	return false;
}

inline void put_varint(std::string &out, uint64_t value) {
	while (value > 127) { out += char((value & 127) | 128); value >>= 7; }
	out += char(value);
}

// One message's fields in order; false when it is not well formed.
inline bool parse(const std::string &data, std::vector<Item> &items) {
	items.clear();
	size_t at = 0;
	while (at < data.size()) {
		Item item;
		item.start = at;
		uint64_t key = 0;
		if (!read_varint(data, at, key)) return false;
		item.field = uint32_t(key >> 3);
		item.wire = uint32_t(key & 7);
		if (item.wire == 0) { if (!read_varint(data, at, item.number)) return false; }
		else if (item.wire == 2) {
			uint64_t size = 0;
			if (!read_varint(data, at, size) || size > data.size() - at) return false;
			item.bytes = data.substr(at, size_t(size));
			at += size_t(size);
		} else if (item.wire == 1 || item.wire == 5) {
			size_t size = item.wire == 1 ? 8 : 4;
			if (size > data.size() - at) return false;
			item.bytes = data.substr(at, size);
			at += size;
		} else return false;
		item.end = at;
		items.push_back(item);
	}
	return true;
}

inline void put_field(std::string &out, uint32_t field, uint32_t wire, uint64_t number, const std::string &bytes) {
	put_varint(out, uint64_t(field) << 3 | wire);
	if (wire == 0) put_varint(out, number);
	else if (wire == 2) { put_varint(out, bytes.size()); out += bytes; }
	else out += bytes;
}

inline std::string encode(const std::vector<Item> &items) {
	std::string out;
	for (const Item &item : items) put_field(out, item.field, item.wire, item.number, item.bytes);
	return out;
}

// A DataVersion with `image` appended to pack `pack`'s images. `descriptor`:
// that pack's descriptor id; `page`: the image's index (its page in the
// descriptor). Already there (an earlier pass): unchanged, and its index.
inline bool add_image(const std::string &data_version, const std::string &pack, const std::string &image,
		std::string &out, std::string &descriptor, size_t &page, std::string &why) {
	std::vector<Item> top;
	if (!parse(data_version, top)) { why = "dataVersion is not a protobuf message"; return false; }
	for (const Item &entry : top) {
		if (entry.field != 3 || entry.wire != 2) continue;
		std::vector<Item> fields;
		if (!parse(entry.bytes, fields)) continue;
		std::string name;
		for (const Item &f : fields) if (f.field == 1 && f.wire == 2) name = f.bytes;
		if (name != pack) continue;
		descriptor.clear();
		size_t images = 0;
		for (const Item &f : fields) {
			if (f.field == 2 && f.wire == 2) descriptor = f.bytes;
			if (f.field == 3 && f.wire == 2) {
				if (f.bytes == image) { page = images; out = data_version; return true; }
				++images;
			}
		}
		if (descriptor.empty()) { why = "the " + pack + " entry names no descriptor"; return false; }
		std::string changed = entry.bytes;
		put_field(changed, 3, 2, 0, image);
		out = data_version.substr(0, entry.start);
		put_field(out, 3, 2, 0, changed);
		out += data_version.substr(entry.end);
		page = images;
		return true;
	}
	why = "dataVersion has no " + pack + " entry";
	return false;
}

struct Shape { size_t pages = 0, sprites = 0, clips = 0; std::set<std::string> names; };

inline bool clip_name(const std::string &clip, std::string &name) {
	std::vector<Item> fields;
	if (!parse(clip, fields)) return false;
	for (const Item &f : fields) if (f.field == 1 && f.wire == 2) { name = f.bytes; return true; }
	return false;
}

// A descriptor's pages, sprites (all pages) and clip names.
inline bool shape(const std::string &descriptor, Shape &out) {
	std::vector<Item> top;
	if (!parse(descriptor, top)) return false;
	out = Shape();
	for (const Item &item : top) {
		if (item.wire != 2) continue;
		if (item.field == 1) {
			std::vector<Item> sprites;
			if (!parse(item.bytes, sprites)) return false;
			++out.pages;
			for (const Item &s : sprites) if (s.field == 1 && s.wire == 2) ++out.sprites;
		} else if (item.field == 5) {
			std::string name;
			if (!clip_name(item.bytes, name)) return false;
			++out.clips;
			out.names.insert(name);
		}
	}
	return true;
}

// A clip with every sprite index it draws moved by `offset`: its states'
// frames' parts (Clip 4 > State 7 > Frame 1 > Part 1) and its character
// maps' replacements (Clip 3 > map 2 > entry 1 and 2; a negative entry hides
// a part and stays). Everything else is kept field for field.
// depth: 0 clip, 1 state, 2 frame, 3 part; 11 character map, 12 map entry
inline bool move_level(const std::string &message, uint64_t offset, int depth, std::string &out) {
	std::vector<Item> items;
	if (!parse(message, items)) return false;
	for (Item &item : items) {
		bool index = (depth == 3 && item.field == 1 && item.wire == 0)                  // a part's sprite
			|| (depth == 12 && (item.field == 1 || item.field == 2) && item.wire == 0);    // a map entry's
		if (index) { if (int64_t(item.number) >= 0) item.number += offset; continue; }
		if (item.wire != 2) continue;
		int next = depth == 0 && item.field == 4 ? 1 : depth == 1 && item.field == 7 ? 2 : depth == 2 && item.field == 1 ? 3
			: depth == 0 && item.field == 3 ? 11 : depth == 11 && item.field == 2 ? 12 : -1;
		if (next < 0) continue;
		std::string moved;
		if (!move_level(item.bytes, offset, next, moved)) return false;
		item.bytes = moved;
	}
	out = encode(items);
	return true;
}

inline bool move_sprites(const std::string &clip, uint64_t offset, std::string &out) {
	return move_level(clip, offset, 0, out);
}

struct Merged { size_t padding = 0, sprites = 0, added = 0; std::vector<std::string> kept, names, amended, skipped; };

// The sprites a clip draws in first-use order: its parts' (Clip 4 > State 7 >
// Frame 1 > Part 1), then its character maps' entries (from 1, to 2); a
// negative entry hides a part and is not one. The order of
// build_superior_base.py clip_sprites.
inline bool clip_order(const std::string &clip, std::vector<uint64_t> &order, bool with_maps = true) {
	order.clear();
	auto add = [&](uint64_t v) { if (int64_t(v) >= 0 && std::find(order.begin(), order.end(), v) == order.end()) order.push_back(v); };
	std::vector<Item> items, states, frames, parts, maps, entries;
	if (!parse(clip, items)) return false;
	for (const Item &state : items) {
		if (state.field != 4 || state.wire != 2) continue;
		if (!parse(state.bytes, states)) return false;
		for (const Item &frame : states) {
			if (frame.field != 7 || frame.wire != 2) continue;
			if (!parse(frame.bytes, frames)) return false;
			for (const Item &part : frames) {
				if (part.field != 1 || part.wire != 2) continue;
				if (!parse(part.bytes, parts)) return false;
				for (const Item &x : parts) if (x.field == 1 && x.wire == 0) add(x.number);
			}
		}
	}
	for (const Item &map : items) {
		if (!with_maps || map.field != 3 || map.wire != 2) continue;
		if (!parse(map.bytes, maps)) return false;
		for (const Item &entry : maps) {
			if (entry.field != 2 || entry.wire != 2) continue;
			if (!parse(entry.bytes, entries)) return false;
			for (const Item &x : entries) if ((x.field == 1 || x.field == 2) && x.wire == 0) add(x.number);
		}
	}
	return true;
}

// An AMENDMENT: an add-on clip with no states, only character maps, for the
// installed pack's clip of the same name. Each map entry names the pack's own
// sprite by its ordinal (1) in the order that clip's frames first draw them
// (clip_order without maps: the .d and .m packs number a clip's sprites
// differently, in the same order; maps added before, by another amendment,
// do not change it) and the add-on's sprite (2); field 15 is that order's
// length it was made for.
// USER-REQUESTED 2026-11-13 (relayed): hats for the Toaster, whose stock
// `toaster` clip has no hat maps (build_toaster_hats.py).
inline bool amendment(const std::string &clip) {
	std::vector<Item> items;
	if (!parse(clip, items)) return false;
	for (const Item &item : items) if (item.field == 4) return false;
	return true;
}

// The installed clip with the amendment's maps added after its own, each
// entry's ordinal turned into the pack's sprite index and its add-on sprite
// moved by `offset`. A map name the clip already has is left as the pack has
// it. False (`why`) when the clip draws another number of sprites than the
// amendment was made for: a modded clip of other art gets no hats rather
// than wrong ones.
inline bool amend_clip(const std::string &installed, const std::string &extra, uint64_t offset, std::string &out,
		std::vector<std::string> &added, std::string &why) {
	std::vector<uint64_t> order;
	std::vector<Item> mine, theirs;
	if (!clip_order(installed, order, false) || !parse(installed, mine) || !parse(extra, theirs)) { why = "a clip is not well formed"; return false; }
	uint64_t made_for = 0;
	for (const Item &x : theirs) if (x.field == 15 && x.wire == 0) made_for = x.number;
	if (made_for != order.size()) {
		why = "the pack's clip draws " + std::to_string(order.size()) + " sprites, not " + std::to_string(made_for);
		return false;
	}
	std::set<std::string> have;
	std::vector<Item> fields;
	for (const Item &map : mine) {
		if (map.field != 3 || map.wire != 2 || !parse(map.bytes, fields)) continue;
		for (const Item &f : fields) if (f.field == 1 && f.wire == 2) have.insert(f.bytes);
	}
	out = installed;
	added.clear();
	for (const Item &map : theirs) {
		if (map.field != 3 || map.wire != 2) continue;
		std::vector<Item> items;
		if (!parse(map.bytes, items)) { why = "an amendment map is not well formed"; return false; }
		std::string name;
		for (const Item &f : items) if (f.field == 1 && f.wire == 2) name = f.bytes;
		if (have.count(name)) continue;
		for (Item &entry : items) {
			if (entry.field != 2 || entry.wire != 2) continue;
			std::vector<Item> values;
			if (!parse(entry.bytes, values)) { why = "an amendment entry is not well formed"; return false; }
			for (Item &x : values) {
				if (x.wire != 0) continue;
				if (x.field == 1) {
					if (x.number >= order.size()) { why = "an amendment entry names no sprite of the clip"; return false; }
					x.number = order[size_t(x.number)];
				} else if (x.field == 2) x.number += offset;
			}
			entry.bytes = encode(values);
		}
		put_field(out, 3, 2, 0, encode(items));
		added.push_back(name);
	}
	return true;
}

// Report 136's word for the clips the add-ons added to the installed packs:
// " addon-clips=<name>,<name>..." ("" with none). The server draws art a
// client has this way (the Toaster spawner, ExtraShells::dispenser_art) and a
// stock clip for the rest. USER-REQUESTED 2026-11-13 (relayed): the spawner
// "is invisible" where the add-on is missing.
inline std::string clips_word(const std::vector<std::string> &names) {
	std::string word;
	for (const std::string &name : names) word += (word.empty() ? " addon-clips=" : ",") + name;
	return word;
}

// The installed descriptor with the fragment's first page at index `page`
// (empty pages before it when the pack has fewer) and its clips, their sprite
// indices moved past the pack's own. A clip the pack already has is left out
// (its own stays). The installed bytes are kept as they are, at the front,
// except a clip an amendment adds maps to (amend_clip), changed in place.
inline bool merge(const std::string &installed, const std::string &fragment, size_t page, std::string &out,
		Merged &report, std::string &why) {
	Shape have;
	if (!shape(installed, have)) { why = "the installed descriptor is not a protobuf message"; return false; }
	if (have.pages > page) { why = "the installed descriptor has more pages than its images"; return false; }
	std::vector<Item> top;
	if (!parse(fragment, top)) { why = "the add-on descriptor is not a protobuf message"; return false; }
	const Item *own_page = nullptr;
	for (const Item &item : top) if (item.field == 1 && item.wire == 2) { own_page = &item; break; }
	if (!own_page) { why = "the add-on descriptor has no page"; return false; }
	report = Merged();
	// amendments: the pack's clips they add maps to, changed in place
	std::vector<Item> installed_top;
	if (!parse(installed, installed_top)) { why = "the installed descriptor is not a protobuf message"; return false; }
	out.clear();
	size_t copied = 0;
	for (const Item &mine : installed_top) {
		if (mine.field != 5 || mine.wire != 2) continue;
		std::string name;
		if (!clip_name(mine.bytes, name)) continue;
		// every amendment of this clip, in the fragment's order
		std::string current = mine.bytes;
		bool changed = false;
		for (const Item &item : top) {
			std::string theirs;
			if (item.field != 5 || item.wire != 2 || !amendment(item.bytes) || !clip_name(item.bytes, theirs) || theirs != name) continue;
			std::string amended, reason;
			std::vector<std::string> maps;
			if (!amend_clip(current, item.bytes, have.sprites, amended, maps, reason)) { report.skipped.push_back(name + ": " + reason); continue; }
			if (maps.empty()) continue;
			current = amended;
			changed = true;
			for (const std::string &map : maps) { report.amended.push_back(name + ":" + map); report.names.push_back(name + ":" + map); }
		}
		if (!changed) continue;
		out += installed.substr(copied, mine.start - copied);
		put_field(out, 5, 2, 0, current);
		copied = mine.end;
	}
	out += installed.substr(copied);
	for (size_t i = have.pages; i < page; ++i) { put_field(out, 1, 2, 0, std::string()); ++report.padding; }
	put_field(out, 1, 2, 0, own_page->bytes);
	std::vector<Item> sprites;
	parse(own_page->bytes, sprites);
	for (const Item &s : sprites) if (s.field == 1 && s.wire == 2) ++report.sprites;
	for (const Item &item : top) {
		if (item.field != 5 || item.wire != 2) continue;
		std::string name, moved;
		if (!clip_name(item.bytes, name)) { why = "an add-on clip has no name"; return false; }
		if (amendment(item.bytes)) continue; // applied above, or no such clip to amend
		if (have.names.count(name)) { report.kept.push_back(name); continue; }
		if (!move_sprites(item.bytes, have.sprites, moved)) { why = "the add-on clip " + name + " is not well formed"; return false; }
		put_field(out, 5, 2, 0, moved);
		++report.added;
		report.names.push_back(name);
	}
	return true;
}

// "<pack>.<rest>" -> pack and rest of a texture file name (no directory).
inline bool split_name(const std::string &file, std::string &pack, std::string &rest) {
	size_t dot = file.find('.');
	if (dot == std::string::npos || dot == 0) return false;
	pack = file.substr(0, dot);
	rest = file.substr(dot + 1);
	return true;
}

} // namespace overlay
