#include "login_catalogue.h"

#include "extra_shells.h"
#include "fullrun_pb.h"
#include "fullrun_py.h"
#include "fullrun_wire.h"
#include "hat_shop.h"
#include "retail_catalogue_native.h"
#include "retail_shop_record.h"
#include "skin_shop.h"
#include "starbreak_protocol.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include <vector>

using namespace godot;

namespace {

// ExtraShells' (extra_shells.cpp): the Toaster's shell type; body, mobility slots
const int64_t TOASTER = 4;
const int64_t SLOT_BODY = 0x400, SLOT_MOB = 0x500;
// retail_shop.gd LIVE_HAT: the live hat row the Santa hat copies
const char *const LIVE_HAT = "loot-helmet1";
// retail_game.gd _install_skin_items: the row the skins copy
const int64_t SKIN_TEMPLATE = 278;

// StarBreakServer's catalogue, on its own rules
struct Book {
	Ref<StarBreakProtocol> codec;
	std::vector<PackedByteArray> characters, items;
	Dictionary descriptions; // type -> the stripped description
	Dictionary names;
	Array bundled; // the bundled ItemDescriptions as decoded, in order
	Array errors;

	static String key(const String &name) { return name.to_lower().replace(" ", "_"); }

	// StarBreakServer::start's bundled catalogue
	String load() {
		codec.instantiate();
		if (!codec->open()) return codec->get_error();
		std::shared_ptr<fullrun::Archive> archive = fullrun::Archive::open("sc_reference.zip");
		if (!archive) return "The SC reference archive is unavailable";
		for (const std::string file : { std::string("character_descriptions.jsonl"), std::string("item_descriptions.jsonl") }) {
			const PackedByteArray raw = archive->read("data/catalogue/" + file);
			const String lines = raw.get_string_from_utf8();
			for (const String &line : lines.split("\n", false)) {
				std::string err;
				const std::string text = fullrun::py::utf8(line);
				const Variant row = fullrun::py::json_loads(text.data(), text.size(), &err);
				if (!err.empty() || row.get_type() != Variant::DICTIONARY) return "Invalid bundled character/item catalogue";
				const std::vector<uint8_t> decoded = fullrun::py::b64decode(Dictionary(row).get("payloadBase64", ""));
				PackedByteArray payload;
				payload.resize(int64_t(decoded.size()));
				for (size_t i = 0; i < decoded.size(); ++i) payload[int64_t(i)] = decoded[i];
				if (payload.is_empty()) return "Empty catalogue payload";
				if (file == "character_descriptions.jsonl") {
					characters.push_back(payload);
					continue;
				}
				items.push_back(payload);
				const Dictionary description = codec->decode("ItemDescription", payload);
				if (!codec->get_error().is_empty()) return codec->get_error();
				bundled.append(description);
				const String name = description.get("name_", ""), vid = description.get("lootvid_", "");
				const int64_t type = description.get("type_", 0);
				descriptions[type] = fullrun::strip(description);
				names[key(name)] = type;
				if (!vid.is_empty()) names[vid] = type;
			}
		}
		return String();
	}

	int64_t item_type(const String &name) const { return names.get(key(name), int64_t(0)); }
	Dictionary item_description(int64_t type) const { return descriptions.get(type, Dictionary()); }

	bool register_item(const Dictionary &description) {
		const Dictionary value = fullrun::strip(description);
		const int64_t type = value.get("type", 0);
		const String name = value.get("name", "");
		if (type <= 0 || name.is_empty() || descriptions.has(type)) return false;
		const PackedByteArray payload = codec->encode("ItemDescription", value);
		if (!codec->get_error().is_empty()) {
			codec->reset();
			return false;
		}
		items.push_back(payload);
		descriptions[type] = value;
		names[key(name)] = type;
		return true;
	}

	bool register_character(const Dictionary &description) {
		const Dictionary value = fullrun::strip(description);
		const int64_t type = value.get("type", 0);
		if (type <= 0) return false;
		for (const PackedByteArray &known_payload : characters) {
			const Dictionary known = codec->decode("CharacterDescription", known_payload);
			if (!codec->get_error().is_empty()) {
				codec->reset();
				continue;
			}
			if (int64_t(known.get("type_", 0)) == type) return false;
		}
		const PackedByteArray payload = codec->encode("CharacterDescription", value);
		if (!codec->get_error().is_empty()) {
			codec->reset();
			return false;
		}
		characters.push_back(payload);
		return true;
	}

	bool replace_item(const Dictionary &description) {
		const Dictionary value = fullrun::strip(description);
		const int64_t type = value.get("type", 0);
		if (type <= 0 || !descriptions.has(type)) return false;
		const PackedByteArray payload = codec->encode("ItemDescription", value);
		if (!codec->get_error().is_empty()) {
			codec->reset();
			return false;
		}
		for (PackedByteArray &known_payload : items) {
			const Dictionary known = codec->decode("ItemDescription", known_payload);
			if (!codec->get_error().is_empty()) {
				codec->reset();
				continue;
			}
			if (int64_t(known.get("type_", 0)) != type) continue;
			known_payload = payload;
			descriptions[type] = value;
			return true;
		}
		return false;
	}
};

// retail_catalogue.gd install: IP8's additions, registered in their order
Dictionary install_retail_catalogue(Book &book) {
	const Dictionary done = RetailCatalogueNative::additions(book.bundled);
	book.errors.append_array(done["errors"]);
	const Array added = done["added"];
	for (int64_t i = 0; i < added.size(); ++i) {
		if (!book.register_item(added[i])) book.errors.append("Could not register a retail catalogue item");
	}
	return done;
}

// retail_shop.gd install: the Santa hat on the live hat's row
void install_santa_hat(Book &book) {
	const Dictionary raw = RetailShop::santa_description(book.item_description(book.item_type(LIVE_HAT)));
	if (book.register_item(raw)) return;
	if (!book.item_description(RetailShop::HAT_TYPE).is_empty()) return;
	book.errors.append("Could not register the Santa hat item");
}

// retail_game.gd _install_skin_items
void install_skins(Book &book) {
	const Dictionary template_row = book.item_description(SKIN_TEMPLATE);
	const Array rows = SkinShop::skins();
	for (int64_t i = 0; i < rows.size(); ++i) {
		const int64_t type = Dictionary(rows[i])["type"];
		if (!book.item_description(type).is_empty()) continue;
		if (!book.register_item(SkinShop::item_description(type, template_row)))
			book.errors.append("Could not register the skin item " + String::num_int64(type));
	}
}

// ExtraShells::install, on the book
void install_extra_shells(Book &book) {
	const Array descriptions = ExtraShells::character_descriptions();
	int64_t characters = 0, items = 0;
	for (int64_t i = 0; i < descriptions.size(); ++i) characters += book.register_character(descriptions[i]) ? 1 : 0;
	const Array kit = ExtraShells::item_descriptions();
	for (int64_t i = 0; i < kit.size(); ++i) {
		const Dictionary item = kit[i];
		if (!book.item_description(item["type"]).is_empty()) {
			++items;
			continue;
		}
		items += book.register_item(item) ? 1 : 0;
	}
	// every body and mobility item naming shells names the Toaster too
	for (int64_t type = 1; type < 20000; ++type) {
		const Dictionary item = book.item_description(type);
		if (item.is_empty()) continue;
		const int64_t slot = item.get("slot", 0);
		if (slot != SLOT_BODY && slot != SLOT_MOB) continue;
		const Array usable = item.get("usableby", Array());
		if (usable.is_empty() || usable.has(TOASTER)) continue;
		Dictionary next = item.duplicate(true);
		Array widened = usable.duplicate();
		widened.push_back(TOASTER);
		next["usableby"] = widened;
		book.replace_item(next);
	}
	// the hats a Toaster may wear
	const Array table = HatShop::hats();
	for (int64_t i = 0; i < table.size(); ++i) {
		const Dictionary hat = table[i];
		if (!Array(hat.get("usableby", Array())).has(TOASTER)) continue;
		const Dictionary item = book.item_description(hat["type"]);
		const Array usable = item.get("usableby", Array());
		if (item.is_empty() || usable.is_empty() || usable.has(TOASTER)) continue;
		Dictionary next = item.duplicate(true);
		Array widened = usable.duplicate();
		widened.push_back(TOASTER);
		next["usableby"] = widened;
		book.replace_item(next);
	}
	// retail_game.gd: push_warning("ExtraShells not installed: ...") when one failed
	if (characters != descriptions.size() || items != kit.size()) book.errors.append("ExtraShells not installed");
}

} // namespace

// retail_game.gd configure_starting_character's installs, in its order
static Dictionary install_all(Book &book) {
	const Dictionary done = install_retail_catalogue(book);
	install_santa_hat(book);
	install_skins(book);
	install_extra_shells(book);
	return done;
}

Dictionary LoginCatalogue::chest_tables() {
	Book book;
	Dictionary out;
	const String error = book.load();
	out["error"] = error;
	if (!error.is_empty()) return out;
	const Dictionary done = install_all(book);
	out["names"] = book.names;
	out["clips"] = done.get("clips", Dictionary());
	out["super"] = done.get("super", Dictionary());
	// the items a client takes on touch (no press: retail_game.gd _note_loot
	// keeps no spot for them)
	Dictionary autoapply;
	const Array types = book.descriptions.keys();
	for (int64_t i = 0; i < types.size(); ++i)
		if (Variant(Dictionary(book.descriptions[types[i]]).get("autoapply", false)).booleanize()) autoapply[types[i]] = true;
	out["autoapply"] = autoapply;
	return out;
}

Dictionary LoginCatalogue::build() {
	Book book;
	Dictionary out;
	const String error = book.load();
	out["error"] = error;
	if (!error.is_empty()) return out;
	install_all(book);
	Array characters, items;
	for (const PackedByteArray &payload : book.characters) characters.append(payload);
	for (const PackedByteArray &payload : book.items) items.append(payload);
	out["characters"] = characters;
	out["items"] = items;
	out["errors"] = book.errors;
	return out;
}

void LoginCatalogue::_bind_methods() {
	ClassDB::bind_static_method("LoginCatalogue", D_METHOD("build"), &LoginCatalogue::build);
	ClassDB::bind_static_method("LoginCatalogue", D_METHOD("chest_tables"), &LoginCatalogue::chest_tables);
}
