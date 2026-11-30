#include "publish_fixups.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/string.hpp>

using namespace godot;

namespace {
// The kernel's SC art and hurtbox id ranges (retail_game.gd _sc_native_art).
constexpr int64_t ART_FIRST = 3000000, HURTBOX_FIRST = 3500000, HURTBOX_END = 4000000;
} // namespace

void PublishFixups::sc_sized(const Dictionary &row, const Dictionary &origin, const Dictionary &size) {
	if (size.is_empty()) return;
	const int64_t x = origin.get("xmp", 0);
	const int64_t y = origin.get("ymp", 0);
	const int64_t w = size["wmp"], h = size["hmp"];
	Dictionary r = row;
	r["xmp"] = x - (w >> 1);
	r["ymp"] = y - h;
	r["wmp"] = w;
	r["hmp"] = h;
	r["pose"] = int64_t(1);
	r["draw"] = true;
}

void PublishFixups::sc_native_art(const Dictionary &out, const Dictionary &templates, const Array &art_fields, const Array &sized_art,
		bool merge) {
	Dictionary o = out;
	if (merge) {
		// a hurtbox and its own art (the sprite row linked to it, tag 0xF1, of
		// the same vid): one object
		Array merged;
		const Array keys = o.keys();
		for (int64_t i = 0; i < keys.size(); ++i) {
			const Variant &oid = keys[i];
			const int64_t id = oid;
			if (id < ART_FIRST || id >= HURTBOX_FIRST || o[oid].get_type() != Variant::DICTIONARY) continue;
			Dictionary art_row = o[oid];
			const int64_t tag = int64_t(art_row.get("armor", 0)) & int64_t(0xffffffff);
			if ((tag >> 24) != 0xF1) continue;
			const Variant hurtbox_value = o.get(HURTBOX_FIRST + ((tag >> 8) & 0xffff), Variant());
			if (hurtbox_value.get_type() != Variant::DICTIONARY) continue;
			Dictionary hurtbox = hurtbox_value;
			if (String(hurtbox.get("vid", "")) != String(art_row.get("vid", ""))) continue;
			const Dictionary size = templates.get(String(art_row.get("vid", "")), Dictionary());
			if (size.is_empty() || int64_t(size["wmp"]) <= 0 || int64_t(size["hmp"]) <= 0) continue;
			for (int64_t f = 0; f < art_fields.size(); ++f)
				if (art_row.has(art_fields[f])) hurtbox[art_fields[f]] = art_row[art_fields[f]];
			// the clip's own clock runs on the client: a fixed start, sent again
			// only when the clip changes
			if (hurtbox.get("animprops", Variant()).get_type() == Variant::DICTIONARY) {
				Dictionary anim = Dictionary(hurtbox["animprops"]).duplicate();
				hurtbox["animprops"] = anim;
				anim["pos"] = int64_t(0);
			}
			sc_sized(hurtbox, art_row, size);
			merged.append(oid);
		}
		for (int64_t i = 0; i < merged.size(); ++i) o.erase(merged[i]);
		const Array rest = o.keys();
		for (int64_t i = 0; i < rest.size(); ++i) {
			const int64_t id = rest[i];
			if (id < ART_FIRST || id >= HURTBOX_FIRST || o[rest[i]].get_type() != Variant::DICTIONARY) continue;
			Dictionary row = o[rest[i]];
			if (!sized_art.has(String(row.get("vid", ""))) || int64_t(row.get("wmp", 0)) != 0 || int64_t(row.get("hmp", 0)) != 0) continue;
			sc_sized(row, row, templates.get(String(row.get("vid", "")), Dictionary()));
		}
	}
	const Array all = o.keys();
	for (int64_t i = 0; i < all.size(); ++i) {
		const int64_t id = all[i];
		if (id < HURTBOX_FIRST || id >= HURTBOX_END || o[all[i]].get_type() != Variant::DICTIONARY) continue;
		Dictionary row = o[all[i]];
		const Dictionary art = templates.get(String(row.get("vid", "")), Dictionary());
		const String sound = art.get("soundprefix", "");
		if (!sound.is_empty()) row["soundprefix"] = sound;
	}
}

void PublishFixups::boss_telepads(const Dictionary &out, const Array &pairs) {
	Dictionary o = out;
	for (int64_t i = 0; i < pairs.size(); ++i) {
		const Array pair = pairs[i];
		const int64_t anchor = int64_t(pair[0]) - 1;
		if (!o.has(anchor)) continue;
		Dictionary row = Dictionary(o[anchor]).duplicate(true);
		const int64_t interact = row.get("interact", 0);
		row["interact"] = interact != 255 ? (interact > 1 ? interact : int64_t(1)) : int64_t(255); // maxi(interact, 1)
		Dictionary description;
		description["type"] = int64_t(6);
		row["interactdescription"] = description;
		Dictionary teleport;
		teleport["worldid"] = int64_t(1);
		teleport["objid"] = int64_t(pair[1]);
		Dictionary reaction;
		reaction["sound"] = "dumb.teleport";
		reaction["teleport"] = teleport;
		row["interactreaction"] = reaction;
		o[anchor] = row;
	}
}

void PublishFixups::_bind_methods() {
	ClassDB::bind_static_method("PublishFixups", D_METHOD("sc_native_art", "out", "templates", "art_fields", "sized_art", "merge"), &PublishFixups::sc_native_art);
	ClassDB::bind_static_method("PublishFixups", D_METHOD("sc_sized", "row", "origin", "size"), &PublishFixups::sc_sized);
	ClassDB::bind_static_method("PublishFixups", D_METHOD("boss_telepads", "out", "pairs"), &PublishFixups::boss_telepads);
}
