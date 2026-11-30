#include "hub_shops.hpp"

#include <derelict_portal.h>
#include <extra_shells.h>
#include <fx_rows.h>
#include <hat_shop.h>
#include <key_depository_rules.h>
#include <key_master.h>
#include <portal_book.h>
#include <retail_shop_record.h>
#include <shell_station_native.h>
#include <skin_shop.h>
#include <uc_exchange.h>

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>
#include <cstdlib>

using namespace godot;

namespace standalone {

namespace {

// retail_game.gd's id bases (_capture_node: an Interactable's press box, a
// BpbSprite's art)
constexpr int64_t PRESS_BASE = 2000000;
constexpr int64_t ART_BASE = 3000000;
// MEASURED (the Godot hub's CreateWorld, 2026-11-22): the stands' NetCapture.Ids
// numbers in Eschaton (see hub_shops.hpp)
constexpr int64_t PILLAR_IDS = 4; // 4..11, in KeyDepository.PILLARS order
constexpr int64_t SANTA_ID = 12;
constexpr int64_t HAT_IDS = 13;   // 13, 15, 17, 19 (stock: the next)
constexpr int64_t SKIN_IDS = 21;  // 21, 22 (SkinShop's stands in order)
constexpr int64_t UC_ID = 23;
// retail_game.gd STAT_UC (a StatBoost of UC: the skin's refund)
constexpr int64_t STAT_UC = 26;
// retail_game.gd KEY_PAID_MS: how long a keyuse press counts as paid
constexpr int64_t KEY_PAID_MS = 3000;

struct ShopData {
	bool loaded = false;
	Array pillars;          // [[object id, zone, Rect2], ...] (KeyDepository.PILLARS)
	Rect2 santa;            // stand 149's box
	Array skins;            // [[stand, Rect2], ...]
	Rect2 uc;               // UcExchangeStand.box()
	Dictionary hat_boxes;   // stand -> Rect2
	Dictionary hat_stock;   // stand -> {hat type: [Vector2 global, duration ms]}
	double key_master_reach = 160.0;
	int64_t chat_iannounce = 4;
	String sc_open_text = "A portal to the Star Cathedral has opened!";
	int64_t firework_base = 6200000;
	int64_t opening_ms = 8990;
	int64_t stock_z = -1;
	Array station_types;    // retail_game.gd STATION_TYPES
	Dictionary lodge;       // eschaton_wings.gd LODGE_*
};

ShopData &data() {
	static ShopData d;
	return d;
}

// the typed JSON the export tools write (run_chests.cpp's)
Variant decode(const Variant &v) {
	if (v.get_type() == Variant::ARRAY) {
		const Array source = v;
		Array out;
		for (int64_t i = 0; i < source.size(); ++i) out.append(decode(source[i]));
		return out;
	}
	if (v.get_type() != Variant::DICTIONARY) return v;
	const Dictionary d = v;
	if (d.has("i")) return int64_t(std::llround(double(d["i"])));
	if (d.has("f")) return double(d["f"]);
	if (d.has("sn")) return StringName(String(d["sn"]));
	if (d.has("v2")) {
		const Array xy = d["v2"];
		return Vector2(real_t(double(decode(xy[0]))), real_t(double(decode(xy[1]))));
	}
	if (d.has("r2")) {
		const Array r = d["r2"];
		return Rect2(real_t(double(decode(r[0]))), real_t(double(decode(r[1]))), real_t(double(decode(r[2]))), real_t(double(decode(r[3]))));
	}
	if (d.has("a")) return decode(d["a"]);
	Dictionary out;
	const Array pairs = d.get("d", Array());
	for (int64_t i = 0; i < pairs.size(); ++i) {
		const Array pair = pairs[i];
		out[decode(pair[0])] = decode(pair[1]);
	}
	return out;
}

int64_t roundi(double v) { return int64_t(std::llround(v)); }

Dictionary object(std::initializer_list<std::pair<const char *, Variant>> fields) {
	Dictionary out;
	for (const auto &f : fields) out[f.first] = f.second;
	return out;
}

Array action(std::initializer_list<Variant> parts) {
	Array out;
	for (const Variant &p : parts) out.append(p);
	return out;
}

// GDScript's "..." % [...]
template <typename... Args>
String fmt(const char *format, const Args &...args) {
	return String(format) % Array::make(args...);
}

int64_t uc_of(const Dictionary &character) {
	return int64_t(Dictionary(Dictionary(character.get("accountprops", Dictionary())).get("progress", Dictionary())).get("uc", int64_t(0)));
}

// an Interactable's row (retail_game.gd _capture_node): its box, no draw,
// interact 1, its description, then the stand's reaction
Dictionary press_row(const Rect2 &box, const Dictionary &description) {
	return object({ { "xmp", roundi(double(box.position.x) * 512.0) }, { "ymp", roundi(double(box.position.y) * 512.0) },
			{ "wmp", roundi(double(box.size.x) * 512.0) }, { "hmp", roundi(double(box.size.y) * 512.0) }, { "draw", false }, { "interact", int64_t(1) },
			{ "interactdescription", description }, { "boundsworld", false } });
}

// _press_rect: the press box's character "pos" from its proxy
void press_rect(const HubClient &client, Dictionary &character) {
	if (!client.has_proxy) return;
	const Vector2 feet = client.proxy_feet, body = client.proxy_size;
	character["pos"] = object({ { "xmp", roundi((double(feet.x) - double(body.x) * 0.5) * 512.0) }, { "ymp", roundi((double(feet.y) - double(body.y)) * 512.0) },
			{ "wmp", roundi(double(body.x) * 512.0) }, { "hmp", roundi(double(body.y) * 512.0) } });
}

} // namespace

bool HubShops::load_data(const String &path, std::string *r_error) {
	const Variant parsed = JSON::parse_string(FileAccess::get_file_as_string(path));
	if (parsed.get_type() != Variant::DICTIONARY || String(Dictionary(parsed).get("format", "")) != "barsteak-typed-json-1") {
		if (r_error) *r_error = "Could not read " + std::string(path.utf8().get_data());
		return false;
	}
	const Dictionary d = decode(Dictionary(parsed)["data"]);
	ShopData &out = data();
	out.pillars = d.get("pillars", Array());
	out.santa = d.get("santa", Rect2());
	out.skins = d.get("skins", Array());
	out.uc = d.get("uc", Rect2());
	out.hat_boxes = d.get("hat_boxes", Dictionary());
	out.hat_stock = d.get("hat_stock", Dictionary());
	const Dictionary c = d.get("constants", Dictionary());
	out.key_master_reach = c.get("key_master_reach", out.key_master_reach);
	out.chat_iannounce = c.get("chat_iannounce", out.chat_iannounce);
	out.sc_open_text = c.get("sc_open_text", out.sc_open_text);
	out.firework_base = c.get("firework_base", out.firework_base);
	out.opening_ms = c.get("opening_ms", out.opening_ms);
	out.stock_z = c.get("stock_z", out.stock_z);
	out.station_types = c.get("station_types", Array());
	out.lodge = d.get("lodge", Dictionary());
	out.loaded = out.pillars.size() == 8 && out.hat_boxes.size() == 4 && !out.hat_stock.is_empty();
	if (!out.loaded && r_error) *r_error = "hub_shops.json is incomplete";
	return out.loaded;
}

bool HubShops::data_loaded() { return data().loaded; }

HubShops::HubShops() {
	// room.gd _hat_period: BARSTEAK_HAT_ROTATION_S (tests), else HatShop's own
	if (const char *v = std::getenv("BARSTEAK_HAT_ROTATION_S")) {
		const int64_t seconds = std::atoll(v);
		if (seconds > 0) hat_period = seconds;
	}
	// _setup_depository: every pillar at 0, the Cathedral shut
	const Array pillars = data().pillars;
	for (int64_t i = 0; i < pillars.size(); ++i) counts[Array(pillars[i])[0]] = int64_t(0);
}

bool HubShops::sc_open(double now_s) const {
	return KeyDepositoryRules::sc_open(false, false, open_until, now_s);
}

void HubShops::refresh_hats(int64_t unix_seconds) {
	// HatShelf.refresh: a new window is four new stands (new Ids numbers,
	// each stand then its stock)
	const Array offers = HatShop::offers(unix_seconds, hat_period);
	bool same = offers.size() == hat_offers.size();
	for (int64_t i = 0; same && i < offers.size(); ++i)
		same = int64_t(Dictionary(offers[i]).get("type", 0)) == int64_t(Dictionary(hat_offers[i]).get("type", 0)) &&
				int64_t(Dictionary(offers[i]).get("stand", 0)) == int64_t(Dictionary(hat_offers[i]).get("stand", 0));
	if (same && !hat_ids.is_empty()) return;
	const bool first = hat_ids.is_empty();
	for (int64_t i = 0; i < hat_ids.size(); ++i) {
		replaced.append(PRESS_BASE + int64_t(hat_ids[i]));
		replaced.append(ART_BASE + int64_t(hat_ids[i]) + 1);
	}
	hat_offers = offers;
	hat_ids = Array();
	for (int64_t i = 0; i < offers.size(); ++i) {
		if (first) {
			hat_ids.append(HAT_IDS + 2 * i);
		} else {
			hat_ids.append(next_id);
			next_id += 2;
		}
	}
}

Dictionary HubShops::rows(int64_t unix_seconds) {
	const ShopData &d = data();
	refresh_hats(unix_seconds);
	replaced = Array(); // (a caller of rows() sees the replaced rows go itself)
	Dictionary out;
	const double now_s = double(unix_seconds);
	// the key pillars, while usable (KeyDepositPillar.enabled)
	if (!sc_open(now_s)) {
		for (int64_t i = 0; i < d.pillars.size(); ++i) {
			const Array p = d.pillars[i];
			const int64_t object_id = p[0];
			const Variant used = KeyDepositoryRules::numused(object_id, false, counts);
			Dictionary props = press_row(p[2], object({ { "type", int64_t(9) }, { "numused", used.get_type() == Variant::INT ? used : Variant(int64_t(0)) },
															   { "totaluses", int64_t(250) } }));
			props["interactreaction"] = object({ { "keyuse", p[1] } });
			props["vid"] = KeyDepositoryRules::vid_for(object_id, false, false, counts);
			out[PRESS_BASE + PILLAR_IDS + i] = props;
		}
	}
	// the Santa hat stand
	{
		Dictionary props = press_row(d.santa, object({ { "type", int64_t(7) } }));
		props["interactreaction"] = RetailShop::reaction(RetailShop::HAT_TYPE);
		out[PRESS_BASE + SANTA_ID] = props;
	}
	hat_rows(out);
	// the skin stands
	for (int64_t i = 0; i < d.skins.size(); ++i) {
		const Array s = d.skins[i];
		const Dictionary skin = SkinShop::skin_at_stand(s[0]);
		Dictionary props = press_row(s[1], object({ { "type", int64_t(7) } }));
		props["interactreaction"] = SkinShop::reaction(skin.get("type", 0));
		out[PRESS_BASE + SKIN_IDS + i] = props;
	}
	// the UC exchange
	{
		Dictionary props = press_row(d.uc, object({ { "type", int64_t(13) } }));
		props["interactreaction"] = UcExchange::reaction();
		out[PRESS_BASE + UC_ID] = props;
	}
	return out;
}

void HubShops::hat_rows(Dictionary &out) const {
	const ShopData &d = data();
	// this window's hats, each with its stock (HatStand: its press row, then
	// its Stock sprite)
	for (int64_t i = 0; i < hat_offers.size(); ++i) {
		const Dictionary hat = hat_offers[i];
		const int64_t stand = hat.get("stand", 0), type = hat.get("type", 0), id = hat_ids[i];
		Dictionary props = press_row(d.hat_boxes.get(stand, Rect2()), object({ { "type", int64_t(7) } }));
		props["interactreaction"] = HatShop::reaction(type);
		out[PRESS_BASE + id] = props;
		const Array stock = Dictionary(d.hat_stock.get(stand, Dictionary())).get(type, Array());
		if (stock.size() < 2) continue;
		const Vector2 at = stock[0];
		out[ART_BASE + id + 1] = object({ { "xmp", roundi(double(at.x) * 512.0) }, { "ymp", roundi(double(at.y) * 512.0) }, { "wmp", int64_t(0) },
				{ "hmp", int64_t(0) }, { "vid", hat.get("loot", "") }, { "boundsworld", false }, { "decorate", false }, { "z", d.stock_z },
				{ "animprops", object({ { "animid", int64_t(0) }, { "time", std::max<int64_t>(1, int64_t(stock[1])) }, { "pos", int64_t(0) }, { "loop", true } }) },
				{ "facing", int64_t(0) }, { "shapetype", int64_t(0) } });
	}
}

Dictionary HubShops::stock_rows(int64_t unix_seconds, Array *r_removed) {
	refresh_hats(unix_seconds);
	Dictionary out;
	hat_rows(out);
	if (r_removed) *r_removed = replaced;
	replaced = Array();
	return out;
}

Dictionary HubShops::targets() const {
	Dictionary out;
	const ShopData &d = data();
	for (int64_t i = 0; i < d.pillars.size(); ++i) out[PRESS_BASE + PILLAR_IDS + i] = "pillar";
	out[PRESS_BASE + SANTA_ID] = "santa";
	for (int64_t i = 0; i < hat_ids.size(); ++i) out[PRESS_BASE + int64_t(hat_ids[i])] = "hat";
	for (int64_t i = 0; i < d.skins.size(); ++i) out[PRESS_BASE + SKIN_IDS + i] = "skin";
	out[PRESS_BASE + UC_ID] = "uc";
	out[KeyMaster::object_id()] = "key_master";
	return out;
}

bool HubShops::owns(int64_t oid) const { return targets().has(oid); }

int64_t HubShops::pillar_target(int64_t object_id) const {
	const Array &pillars = data().pillars;
	for (int64_t i = 0; i < pillars.size(); ++i)
		if (int64_t(Array(pillars[i])[0]) == object_id) return PRESS_BASE + PILLAR_IDS + i;
	return -1;
}

int64_t HubShops::skin_target(int64_t stand) const {
	const Array &skins = data().skins;
	for (int64_t i = 0; i < skins.size(); ++i)
		if (int64_t(Array(skins[i])[0]) == stand) return PRESS_BASE + SKIN_IDS + i;
	return -1;
}

int64_t HubShops::hat_target(int64_t index) const {
	return index >= 0 && index < hat_ids.size() ? PRESS_BASE + int64_t(hat_ids[index]) : int64_t(-1);
}

void HubShops::eschaton_event(Array &out, const String &event, int64_t object_id, int64_t now_ms) {
	// _eschaton_event: the opening's line OPENING_MS after it opens
	// (_announce_cathedral_open); the rest is the hub's presentation
	if (event == "open") {
		open_seen = true;
		announce_at = now_ms + data().opening_ms;
	}
	out.append(action({ "event", event, object_id }));
}

Array HubShops::deposit(const HubClient &client, int64_t object_id, const Array &eschaton, const Ref<RandomNumberGenerator> &rng, double now_s,
		int64_t now_ms) {
	Array out;
	int64_t zone = -1;
	Rect2 rect;
	const ShopData &d = data();
	for (int64_t i = 0; i < d.pillars.size(); ++i) {
		const Array p = d.pillars[i];
		if (int64_t(p[0]) == object_id) {
			zone = p[1];
			rect = p[2];
		}
	}
	if (zone < 0 || sc_open(now_s) || bool(KeyDepositoryRules::complete(object_id, false, counts))) return out;
	// _spend_key: one of the player's own keys, unless its client's report
	// paid for this one already (take_key_drop)
	if (!client.key_paid) {
		Dictionary character = client.character.duplicate(true);
		const Variant left = PortalBook::spend_key(character, zone);
		if (left.get_type() != Variant::INT || int64_t(left) < 0) {
			UtilityFunctions::print("RETAIL_DEPOSIT_REFUSED ", object_id, " by ", client.id, " no_key zone=", zone);
			return out;
		}
		out.append(action({ "character", client.id, character, false }));
	} else {
		UtilityFunctions::print("RETAIL_KEY_PAID_BY_CLIENT ", client.id, " pillar ", object_id, " zone=", zone);
	}
	// KeyDepository.record_deposit
	const Variant done = KeyDepositoryRules::record_deposit(object_id, false, Variant(), counts, now_s);
	String event;
	if (done.get_type() == Variant::ARRAY) {
		const Array answer = done;
		event = answer[0];
		if (answer[1].get_type() != Variant::NIL) open_until = answer[1];
	}
	UtilityFunctions::print("RETAIL_DEPOSIT ", object_id, " ", KeyDepositoryRules::numused(object_id, false, counts), "/250 by ", client.id, " ", event);
	// _send_firework: a spark out of the pillar, to everyone in Eschaton
	if (rect.size != Vector2()) {
		fireworks = (fireworks + 1) % 100000;
		const int64_t xvel = rng->randi_range(-10352, 9676);
		const int64_t yvel = rng->randi_range(-40000, -38637);
		const Dictionary delta = FxRows::firework(rect, fireworks, xvel, yvel, d.firework_base);
		for (int64_t i = 0; i < eschaton.size(); ++i) out.append(action({ "delta", eschaton[i], delta }));
	}
	eschaton_event(out, event, event == "deposit" ? object_id : 0, now_ms);
	return out;
}

Array HubShops::press(const HubClient &client, int64_t oid, const Array &eschaton, const Ref<RandomNumberGenerator> &rng, double now_s, int64_t now_ms) {
	Array out;
	const String kind = targets().get(oid, "");
	const Dictionary character = client.character;
	if (kind == "pillar") {
		const Array p = data().pillars[oid - PRESS_BASE - PILLAR_IDS];
		return deposit(client, p[0], eschaton, rng, now_s, now_ms);
	}
	if (kind == "santa") {
		// _buy_from_shop (RetailShop.buy): the client paid and wears it already
		const Dictionary done = RetailShop::buy(character, RetailShop::HAT_TYPE);
		if (done.has("character")) out.append(action({ "character", client.id, done["character"], false }));
		const Dictionary now = done.has("character") ? Dictionary(done["character"]) : character;
		UtilityFunctions::print("RETAIL_SHOP ", client.id, " item=santa_hat type=", RetailShop::HAT_TYPE, " price=", RetailShop::PRICE_EC, " result=",
				String(done.get("why", "")).is_empty() ? String("bought") : String(done.get("why", "")), " ec=",
				Dictionary(now.get("accountprops", Dictionary())).get("ec", 0));
		return out;
	}
	if (kind == "hat") {
		Dictionary hat;
		for (int64_t i = 0; i < hat_ids.size(); ++i)
			if (PRESS_BASE + int64_t(hat_ids[i]) == oid) hat = hat_offers[i];
		const int64_t type = hat.get("type", 0);
		const Dictionary done = HatShop::buy(character, type);
		Dictionary now = character;
		if (bool(done.get("ok", false))) {
			now = done["character"];
			out.append(action({ "character", client.id, now, false }));
		}
		const String why = done.get("why", "");
		// a press the server refuses is a client whose view differs: told why
		if (why == "uc")
			out.append(action({ "chat", client.id,
					fmt("%s costs %d UC, and you have %d.", String(hat.get("name", "That hat")), int64_t(hat.get("price", 0)), uc_of(now)), true }));
		const int64_t shell = Dictionary(now.get("charprops", Dictionary())).get("type", 0);
		if (why == "shell" && ExtraShells::is_extra(shell))
			out.append(action({ "chat", client.id, fmt("The %s can't wear the %s.", ExtraShells::name(shell), String(hat.get("name", "hat"))), true }));
		return out;
	}
	if (kind == "skin") {
		const Array s = data().skins[oid - PRESS_BASE - SKIN_IDS];
		const Dictionary skin = SkinShop::skin_at_stand(s[0]);
		const int64_t type = skin.get("type", 0);
		const Dictionary done = SkinShop::buy(character, type);
		const int64_t refund = done.get("refund", 0);
		Dictionary now = character;
		if (bool(done.get("ok", false))) {
			now = done["character"];
			out.append(action({ "character", client.id, now, false }));
			if (refund > 0) out.append(action({ "delta", client.id, object({ { "statboost", object({ { "stat", STAT_UC }, { "val", refund } }) } }) }));
			out.append(action({ "save", client.id }));
		}
		const String name = skin.get("name", "That skin"), why = done.get("why", "");
		if (bool(done.get("ok", false)) && refund > 0) {
			out.append(action({ "chat", client.id,
					fmt("You already own the %s, so it's free: %d UC given back. /skin default wears the default look.", name, refund), false }));
		} else if (bool(done.get("ok", false))) {
			out.append(action({ "chat", client.id,
					fmt("Bought the %s. /skin default wears the default look, /skin %s this one again.", name, String(skin.get("map", ""))), false }));
		} else if (why == "uc") {
			out.append(action({ "chat", client.id, fmt("The %s costs %d UC, and you have %d.", name, int64_t(skin.get("price", 0)), uc_of(now)), true }));
		} else if (why == "shell") {
			out.append(action({ "chat", client.id, fmt("The %s is for the %s.", name, String(skin.get("shell_name", ""))), true }));
		}
		return out;
	}
	if (kind == "uc") {
		// _exchange: at the level the client shows
		const Dictionary done = UcExchange::exchange(character, client.level);
		Dictionary now = character;
		if (bool(done.get("ok", false))) {
			now = done["character"];
			out.append(action({ "character", client.id, now, false }));
			out.append(action({ "save", client.id }));
		}
		const int64_t uc = uc_of(now), ec = Dictionary(now.get("accountprops", Dictionary())).get("ec", 0);
		if (bool(done.get("ok", false))) {
			out.append(action({ "chat", client.id,
					fmt("Converted %d UC into %d EC. You have %d UC and %d EC.", UcExchange::uc_price(), int64_t(done.get("ec", 0)), uc, ec), false }));
		} else if (String(done.get("why", "")) == "uc") {
			out.append(action({ "chat", client.id, fmt("Converting takes %d UC, and you have %d.", UcExchange::uc_price(), uc), true }));
		}
		return out;
	}
	if (kind == "key_master") {
		// _key_master_menu: the module's window where it has one, else his list
		if (character.is_empty()) return out;
		if (bool(km_window.get(client.id, false))) {
			out.append(action({ "control", client.id, "keymaster", KeyMaster::window(character, client.faction) }));
			return out;
		}
		const PackedStringArray lines = KeyMaster::menu(character, client.faction);
		for (int64_t i = 0; i < lines.size(); ++i) out.append(action({ "chat", client.id, lines[i], false }));
		return out;
	}
	return out;
}

Array HubShops::text(const HubClient &client, const String &line, bool *r_handled) {
	Array out;
	if (r_handled) *r_handled = false;
	if (!line.begins_with("/")) return out;
	const String stripped = line.strip_edges();
	if (line.begins_with("/__barsteak")) {
		// the module's reserved replies; never shown, never a command
		if (r_handled) *r_handled = true;
		if (stripped == "/__barsteak keymaster-window" && !bool(km_window.get(client.id, false))) km_window[client.id] = true;
		return out;
	}
	const String command = stripped.trim_prefix("/").get_slice(" ", 0).to_lower();
	const String rest = stripped.contains(" ") ? stripped.substr(stripped.find(" ") + 1).strip_edges() : String();
	if (command != "buy") return out;
	if (r_handled) *r_handled = true;
	if (client.character.is_empty()) return out;
	// _near_key_master: in Eschaton, within KEY_MASTER_REACH of his bench
	Rect2 box = KeyMaster::box();
	box.position.x += real_t(km_offset);
	const bool near = client.in_eschaton && client.feet.is_finite() && double(client.feet.distance_to(box.get_center())) <= data().key_master_reach;
	if (!near) {
		out.append(action({ "chat", client.id, "The Key Master sits on the bench at the west end of Eschaton. Buy from him there.", true }));
		return out;
	}
	const Dictionary done = KeyMaster::buy(client.character, rest, client.faction);
	const bool ok = done.get("ok", false);
	const Array lines = done.get("lines", Array());
	for (int64_t i = 0; i < lines.size(); ++i) out.append(action({ "chat", client.id, String(lines[i]), !ok }));
	// keys and EC change on the client too: a CreatePlayer
	if (ok) out.append(action({ "character", client.id, done["character"], true }));
	return out;
}

Array HubShops::create_shell(const HubClient &client, int64_t type, const Dictionary &starter, int64_t charid) {
	Array out;
	// a Spark only (is_spark)
	if (int64_t(Dictionary(client.character.get("charprops", Dictionary())).get("type", 0)) != 0) return out;
	Dictionary fresh = ShellStationNative::stock_shell(starter, type);
	if (fresh.is_empty()) return out;
	fresh["charid"] = charid; // (_stock_shell_for: the clock's, here the caller's)
	Dictionary character = client.character.duplicate(true);
	character["charprops"] = fresh;
	character["playertype"] = int64_t(1);
	press_rect(client, character);
	ShellStationNative::clear_fallen(character);
	out.append(action({ "character", client.id, character, true }));
	out.append(action({ "home", client.id, int64_t(data().station_types.find(type)) }));
	return out;
}

Array HubShops::become_toaster(const HubClient &client, int64_t charid, bool *r_ok) {
	Array out;
	if (r_ok) *r_ok = false;
	// _become_toaster: a client that cannot save a Toaster's kit gets none
	const String too_old = ExtraShells::old_toaster_client(client.module_info);
	if (!too_old.is_empty()) {
		out.append(action({ "chat", client.id, too_old, true }));
		return out;
	}
	const int64_t toaster = ExtraShells::toaster_type();
	const Dictionary done = ExtraShells::manifest(client.character, toaster, charid);
	if (!bool(done.get("ok", false))) {
		if (String(done.get("why", "")) == "not_spark") out.append(action({ "chat", client.id, "Only a Spark can become a Toaster here.", true }));
		return out;
	}
	Dictionary next = Dictionary(done["character"]).duplicate(true);
	press_rect(client, next);
	out.append(action({ "character", client.id, next, true }));
	out.append(action({ "home", client.id, int64_t(-1) }));
	out.append(action({ "chat", client.id, "You are a Toaster now.", false }));
	const Array lines = ExtraShells::abilities(toaster);
	for (int64_t i = 0; i < lines.size(); ++i) out.append(action({ "chat", client.id, String(lines[i]), false }));
	if (r_ok) *r_ok = true;
	return out;
}

Array HubShops::toaster_station(const HubClient &client, int64_t charid) {
	bool ok = false;
	Array out = become_toaster(client, charid, &ok);
	// its screen plays its interact clip (TOASTER_STATION interact_until)
	if (ok) out.append(action({ "home", client.id, int64_t(-2) }));
	return out;
}

Array HubShops::derelict_sealed(const HubClient &client, int64_t now_ms, const std::function<bool(int64_t id, int64_t zone)> &take_key_drop,
		const std::function<bool(int64_t id)> &present) {
	Array out;
	UtilityFunctions::print("RETAIL_PORTAL_REFUSED ", client.id, " derelict_run sealed");
	out.append(action({ "chat", client.id, DerelictPortal::sealed_line(), true }));
	// (portal_keys: the multiplayer hub's; take_key_drop is the hub's own)
	refunds[client.id] = now_ms + KEY_PAID_MS;
	out.append_array(derelict_refunds(now_ms, take_key_drop, present));
	return out;
}

Dictionary HubShops::lodge() { return data().lodge; }

Array HubShops::derelict_refunds(int64_t now_ms, const std::function<bool(int64_t id, int64_t zone)> &take_key_drop,
		const std::function<bool(int64_t id)> &present) {
	Array out;
	if (refunds.is_empty()) return out;
	const int64_t zone = DerelictPortal::key_zone();
	const Array ids = refunds.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		const int64_t id = ids[i];
		if (take_key_drop(id, zone)) {
			// 44 STAT_KEY: the client's own key boost of that zone
			out.append(action({ "delta", id, object({ { "statboost", object({ { "stat", int64_t(44) }, { "val", int64_t(1) }, { "subtype", zone } }) } }) }));
			UtilityFunctions::print("RETAIL_DERELICT_KEY_REFUND ", id, " zone=", zone);
			refunds.erase(id);
		} else if (now_ms > int64_t(refunds[id]) || !present(id)) {
			refunds.erase(id);
		}
	}
	return out;
}

Array HubShops::arrived(const HubClient &client) {
	// _ask_key_master_window: asked once a connection, as soon as it plays
	km_window.erase(client.id);
	if (client.character.is_empty()) return Array();
	Array out;
	out.append(action({ "control", client.id, "keymaster-hello", "1" }));
	return out;
}

Array HubShops::tick(double now_s, int64_t now_ms, const Array &online) {
	// _watch_cathedral, every publication: the opening's line once due
	// (_cathedral_open_announcement), the window's end (KeyDepository.tick),
	// and the Cathedral shutting (sc_open changed: _sc_open_seen)
	Array out;
	if (announce_at != 0 && now_ms >= announce_at) {
		announce_at = 0;
		if (sc_open(now_s))
			for (int64_t i = 0; i < online.size(); ++i)
				out.append(action({ "chat_entry", online[i], object({ { "message", data().sc_open_text }, { "chattype", data().chat_iannounce } }) }));
	}
	if (KeyDepositoryRules::tick_closes(false, false, open_until, sc_open(now_s))) open_until = 0.0;
	const bool open = sc_open(now_s);
	if (open == open_seen) return out;
	open_seen = open;
	if (!open) eschaton_event(out, "close", 0, now_ms);
	return out;
}

void HubShops::set_depository(const Dictionary &pillar_counts, double until) {
	const Array keys = pillar_counts.keys();
	for (int64_t i = 0; i < keys.size(); ++i) counts[keys[i]] = pillar_counts[keys[i]];
	open_until = until;
}

Array HubShops::fill_all(double now_s, int64_t now_ms) {
	Array out;
	const Array done = KeyDepositoryRules::fill_all(sc_open(now_s), false, counts, now_s);
	if (done.size() >= 2 && done[1].get_type() != Variant::NIL) open_until = done[1];
	const String event = done.size() > 0 ? String(done[0]) : String();
	if (!event.is_empty()) eschaton_event(out, event, 0, now_ms);
	return out;
}

} // namespace standalone
