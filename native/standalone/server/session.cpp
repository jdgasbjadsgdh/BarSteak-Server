#include "session.hpp"
#include "room_books.hpp"
#include "shield_play.h"

#include <admin_model.h>
#include <bs_compat/engine.hpp>
#include <capture_rows.h>
#include <compact_save.h>
#include <command_rules.h>
#include <derelict_portal.h>
#include <death_play.h>
#include <egy_room.h>
#include <extra_shells.h>
#include <fullrun_actors.h>
#include <fullrun_kernel.h>
#include <fullrun_py.h>
#include <fullrun_run.h>
#include <fullrun_snapshot.h>
#include <fullrun_step60.h>
#include <fullrun_wire.h>
#include <gate_rotation.h>
#include <elite_key.h>
#include <key_depository_rules.h>
#include <key_master.h>
#include <mission_score_native.h>
#include <social_play.h>
#include <friend_book.h>
#include <login_catalogue.h>
#include <new_player_tables.h>
#include <play_rules.h>
#include <portal_book.h>
#include <portal_rules.h>
#include <press_rules.h>
#include <retail_character_native.h>
#include <retail_shop_record.h>
#include <shell_station_native.h>
#include <run_rules.h>
#include <room_calls.h>
#include <shell_fate.h>
#include <social_route.h>
#include <spawn_point.h>
#include <spots_beside.h>
#include <world_json.h>
#include <world_room_data.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <thread>
#include <functional>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <set>

#include <random>

namespace bs::server {

using namespace godot;
using fullrun::py::str;

namespace {

#include "starbreak_wire_props.inc"

// starbreak_server.cpp's object(): a Dictionary in key order
Dictionary object(std::initializer_list<std::pair<Variant, Variant>> rows) {
	Dictionary out;
	for (const auto &row : rows) out[row.first] = row.second;
	return out;
}
// starbreak_server.cpp: the ownership bitmasks of a practice player
constexpr int64_t STASH_CHESTS = 0x3FF;
constexpr int64_t CHAR_SLOTS = 0x1F;
constexpr int64_t EMPTY_ROOM_MS = 1000; // retail_game.gd _close_empty_rooms
uint64_t now_ms() { return Time::get_singleton()->get_ticks_msec(); }
// the wall clock (the client module's trace lines use it too)
uint64_t wall_ms_now() { return uint64_t(Time::get_singleton()->get_unix_time_from_system() * 1000.0); }

Dictionary press_position(const Rect2 &body) {
	auto mp = [](real_t v) { return int64_t(UtilityFunctions::roundi(double(v) * 512.0)); };
	return object({ { "xmp", mp(body.position.x) }, { "ymp", mp(body.position.y) },
			{ "wmp", mp(body.size.x) }, { "hmp", mp(body.size.y) } });
}

// starbreak_server.cpp's split_report: a report's top-level fields, the
// `heavy` field's bytes apart from the rest, and every field number in order
struct ReportSplit {
	PackedByteArray heavy, light;
	std::vector<int> numbers;
	bool ok = false;
};
bool report_varint(const uint8_t *p, size_t n, size_t &i, uint64_t &out) {
	out = 0;
	for (int shift = 0; shift < 64; shift += 7) {
		if (i >= n) return false;
		uint8_t b = p[i++];
		out |= uint64_t(b & 0x7f) << shift;
		if (!(b & 0x80)) return true;
	}
	return false;
}
ReportSplit split_report(const PackedByteArray &payload, int heavy) {
	ReportSplit out;
	const uint8_t *p = payload.ptr();
	size_t n = size_t(payload.size()), i = 0;
	std::vector<uint8_t> h, l;
	while (i < n) {
		size_t start = i;
		uint64_t key = 0, value = 0;
		if (!report_varint(p, n, i, key)) return out;
		int wire = int(key & 7);
		if (wire == 0) {
			if (!report_varint(p, n, i, value)) return out;
		} else if (wire == 1) i += 8;
		else if (wire == 5) i += 4;
		else if (wire == 2) {
			if (!report_varint(p, n, i, value) || value > n - i) return out;
			i += size_t(value);
		} else return out;
		if (i > n) return out;
		int number = int(key >> 3);
		std::vector<uint8_t> &to = number == heavy ? h : l;
		to.insert(to.end(), p + start, p + i);
		out.numbers.push_back(number);
	}
	out.heavy = PackedByteArray(std::move(h));
	out.light = PackedByteArray(std::move(l));
	out.ok = true;
	return out;
}
uint32_t random_u32() {
	static std::random_device device;
	return uint32_t(device());
}
} // namespace

bool Hub::start(const Options &p_options, std::string *r_error) {
	options = p_options;
	options.rights["max_clients"] = options.max_clients;
	standalone::RetailRunRoom::ticks_per_second = options.world_hz;
	if (options.port < 0 || options.port > 65535 || options.max_clients < 1 || options.max_clients > 20) {
		*r_error = "Invalid port or client limit";
		return false;
	}
	codec.instantiate();
	if (!codec->open()) {
		*r_error = codec->get_error().bs_utf8();
		return false;
	}
	// as StarBreakServer::start: the newer SC reference archive carries the
	// native character/item bootstrap catalogue
	auto archive = fullrun::Archive::open("sc_reference.zip");
	data_version = codec->decode("DataVersion", FileAccess::get_file_as_bytes("res://assets/texture/dataVersion.bpb"));
	if (!codec->get_error().is_empty() || !data_version.has("id_")) {
		*r_error = "Bundled DataVersion is unavailable or invalid";
		return false;
	}
	for (const auto &file : { std::string("character_descriptions.jsonl"), std::string("item_descriptions.jsonl") }) {
		PackedByteArray raw = archive->read("data/catalogue/" + file);
		String lines = raw.get_string_from_utf8();
		for (const String &line : lines.split("\n", false)) {
			std::string err;
			std::string text = fullrun::py::utf8(line);
			Variant row = fullrun::py::json_loads(text.data(), text.size(), &err);
			if (!err.empty() || row.get_type() != Variant::DICTIONARY) {
				*r_error = "Invalid bundled character/item catalogue";
				return false;
			}
			std::vector<uint8_t> decoded = fullrun::py::b64decode(((Dictionary)row).get("payloadBase64", ""));
			if (decoded.empty()) {
				*r_error = "Empty catalogue payload";
				return false;
			}
			(file == "character_descriptions.jsonl" ? descriptions : items).push_back(PackedByteArray(std::move(decoded)));
		}
	}
	// StarBreakServer::start: the practice player, its stash and slots owned
	Dictionary players = archive->json("data/catalogue/class_players.json");
	if (!archive->error.empty() || !players.has("1")) {
		*r_error = "Bundled practice player is unavailable";
		return false;
	}
	player = Dictionary(players["1"]).duplicate(true);
	Dictionary account = player.get("accountprops", Dictionary()), progress = account.get("progress", Dictionary());
	progress["numstash"] = STASH_CHESTS;
	progress["numcharslots"] = CHAR_SLOTS;
	account["progress"] = progress;
	player["accountprops"] = account;
	if (!options.profile.empty() && !options.profiles.empty()) {
		*r_error = "Use --profile (one player) or --profiles (one save per account), not both";
		return false;
	}
	if (!options.profiles.empty() && DirAccess::make_dir_recursive_absolute(String::bs_from_utf8(options.profiles)) != OK) {
		*r_error = "Could not create the profiles folder " + options.profiles;
		return false;
	}
	// --profile: the local player's save replaces it (StarBreakServer::start)
	if (!options.profile.empty()) {
		if (options.max_clients != 1) {
			*r_error = "A local profile requires max_clients=1";
			return false;
		}
		Dictionary saved = compact::read_profile(String::bs_from_utf8(options.profile));
		if (saved.has("error")) {
			*r_error = "Could not read local profile: " + String(saved["error"]).bs_utf8();
			return false;
		}
		if (saved.has("value")) {
			Dictionary document = saved["value"];
			Dictionary value = document.get("player", Dictionary());
			if (!value.is_empty() && value.has("charprops") && value.has("accountprops")) player = value;
		}
	}
	// prepared_player: what changes the practice player (its stash rehoming,
	// roll splits and Booster moves find nothing to do there)
	player["playertype"] = int64_t(Dictionary(player.get("charprops", Dictionary())).get("type", 0)) == 0 ? 2 : 1;
	if (options.map == "eff_run" && !prepare_room(r_error)) return false;
	if (options.map == "eschaton" && (!prepare_hub(r_error) || !prepare_starter(r_error) || !prepare_catalogue(r_error))) return false;
	const String rights_path = String::bs_from_utf8(bs::compat::project_dir()) + "/../native/standalone/data/rights_tables.json";
	if (!standalone::HubRights::load_tables(rights_path, r_error)) return false;
	if (!options.profile.empty()) options.rights["profile"] = String::bs_from_utf8(options.profile);
	if (!options.profiles.empty()) options.rights["profiles"] = String::bs_from_utf8(options.profiles);
	const String store = standalone::HubRights::store_path_for(options.rights, options.no_persistence);
	if (!store.is_empty()) {
		factions_path = bs::compat::globalize(store);
		friends_path = bs::compat::globalize(store.get_base_dir().path_join("friends.json"));
	}
	for (const String &line : rights.setup(options.rights, store)) UtilityFunctions::print(line);
	ip_limit.setup(options.rights);
	if (options.map == "eschaton" && !prepare_admin_model(r_error)) return false;
	return true;
}

bool Hub::prepare_admin_model(std::string *r_error) {
	const String path = String::bs_from_utf8(bs::compat::project_dir()) + "/../native/standalone/data/admin_tables.json";
	const Variant tables = JSON::parse_string(FileAccess::get_file_as_string(path));
	if (tables.get_type() != Variant::DICTIONARY || !AdminModel::tables_ok(tables)) {
		*r_error = "Could not read admin command tables";
		return false;
	}
	ensure_boss_tables();
	admin_tables = tables;
	admin_tables["boss_tables"] = boss_tables;
	admin_books["models"] = Dictionary();
	admin_catalogue = LoginCatalogue::chest_tables();
	admin_roll_steps = NewPlayerTables::roll_steps(admin_catalogue.get("names", Dictionary()));
	return true;
}

namespace {
// Equal as Godot's Variant == takes them: numbers by value (a JSON file's
// floats against the native ints), containers member by member
bool same_value(const Variant &a, const Variant &b) {
	const bool an = a.get_type() == Variant::INT || a.get_type() == Variant::FLOAT;
	const bool bn = b.get_type() == Variant::INT || b.get_type() == Variant::FLOAT;
	if (an || bn) return an && bn && double(a) == double(b);
	if (a.get_type() != b.get_type()) return false;
	if (a.get_type() == Variant::DICTIONARY) {
		const Dictionary x = a, y = b;
		if (x.size() != y.size()) return false;
		const Array keys = x.keys();
		for (int64_t i = 0; i < keys.size(); ++i)
			if (!y.has(keys[i]) || !same_value(x[keys[i]], y[keys[i]])) return false;
		return true;
	}
	if (a.get_type() == Variant::ARRAY) {
		const Array x = a, y = b;
		if (x.size() != y.size()) return false;
		for (int64_t i = 0; i < x.size(); ++i)
			if (!same_value(x[i], y[i])) return false;
		return true;
	}
	return a == b;
}
} // namespace

// retail_game.gd configure_starting_character's catalogue: the retail
// catalogue, the Santa hat, the skins and the extra shells, installed before
// any client connects (6 CharacterDescriptions and 292 ItemDescriptions where
// the practice catalogue has 4 and 232), built without Godot by
// LoginCatalogue::build (items/player lane IP14) from the bundled practice
// catalogue. At boot it is checked against the frames the Godot hub sends a
// login, recorded by tools/export_retail_catalogue.py
// (data/retail_catalogue.jsonl): RETAIL_CATALOGUE_CHECK
bool Hub::prepare_catalogue(std::string *r_error) {
	const Dictionary built = LoginCatalogue::build();
	if (!String(built.get("error", "")).is_empty()) {
		*r_error = "LoginCatalogue: " + String(built.get("error", "")).bs_utf8();
		return false;
	}
	std::vector<PackedByteArray> characters, things;
	const Array c = built.get("characters", Array()), i = built.get("items", Array());
	for (int64_t k = 0; k < c.size(); ++k) characters.push_back(c[k]);
	for (int64_t k = 0; k < i.size(); ++k) things.push_back(i[k]);
	if (characters.empty() || things.empty()) {
		*r_error = "LoginCatalogue built no catalogue";
		return false;
	}
	// the recording: the same bytes, in order
	const String path = String::bs_from_utf8(bs::compat::project_dir()) + "/../native/standalone/data/retail_catalogue.jsonl";
	const String text = FileAccess::get_file_as_string(path);
	if (!text.is_empty()) {
		std::vector<PackedByteArray> rc, ri;
		for (const String &line : text.split("\n", false)) {
			const Variant row = JSON::parse_string(line);
			if (row.get_type() != Variant::DICTIONARY) continue;
			const Dictionary r = row;
			std::vector<uint8_t> decoded = fullrun::py::b64decode(r.get("payloadBase64", ""));
			(int64_t(r.get("kind", (int64_t)0)) == 17 ? rc : ri).push_back(PackedByteArray(std::move(decoded)));
		}
		bool same = rc.size() == characters.size() && ri.size() == things.size();
		for (size_t k = 0; same && k < rc.size(); ++k) same = rc[k].bs_vector() == characters[k].bs_vector();
		for (size_t k = 0; same && k < ri.size(); ++k) same = ri[k].bs_vector() == things[k].bs_vector();
		UtilityFunctions::print("RETAIL_CATALOGUE_CHECK ", same ? "the built catalogue is the Godot hub's" : "DIFFERS from the recording (rerun tools/export_retail_catalogue.py)",
				" (", int64_t(characters.size()), " + ", int64_t(things.size()), ")");
	}
	descriptions = std::move(characters);
	items = std::move(things);
	return true;
}

// retail_game.gd configure_starting_character: multiplayer newcomers start
// on the starting profile, as /reset gives it (game/data/starting_profile.json;
// USER-REQUESTED 2026-11-11), or on the stock kit with BARSTEAK_STARTER=stock
// and portal keys on. The item model reads the default character, becomes a
// new player and is written whole: RetailCharacterNative::new_player (player
// stats P7) with retail_character.gd new_player_tables(), exported by
// game/tools/new_player_native_verify.tscn (BARSTEAK_NEW_PLAYER_DUMP) into
// data/new_player/. Not yet: set_roll_steps (a save's split rolls)
bool Hub::prepare_starter(std::string *r_error) {
	const String dir = String::bs_from_utf8(bs::compat::project_dir()) + "/../native/standalone/data/new_player/";
	const Variant tables = JSON::parse_string(FileAccess::get_file_as_string(dir + "new_player_tables.json"));
	if (tables.get_type() != Variant::DICTIONARY) {
		*r_error = "Could not read native/standalone/data/new_player/new_player_tables.json";
		return false;
	}
	const Variant profile = JSON::parse_string(FileAccess::get_file_as_string("res://data/starting_profile.json"));
	const bool portal_keys = options.max_clients > 1;
	const char *starter_env = std::getenv("BARSTEAK_STARTER");
	const bool stock = portal_keys && starter_env != nullptr && std::strcmp(starter_env, "stock") == 0;
	const Variant made = RetailCharacterNative::new_player(player, profile, stock, tables);
	if (made.get_type() != Variant::DICTIONARY) {
		*r_error = "Could not make the starting character (RetailCharacterNative::new_player)";
		return false;
	}
	// the export's answer: Godot's item model on the same inputs
	if (!stock) {
		const Variant expected = JSON::parse_string(FileAccess::get_file_as_string(dir + "new_player_expected.json"));
		UtilityFunctions::print("RETAIL_STARTER_CHECK ", same_value(made, expected) ? "the starter is Godot's" : "DIFFERS from the export's (rerun the export)");
	}
	Dictionary starter = Dictionary(made).duplicate(true);
	starter["admininvul"] = false;
	Dictionary simulator = starter.get("_simulator", Dictionary());
	simulator["invulnerability_schema"] = (int64_t)1;
	simulator["profile_origin"] = stock ? "stock-kit" : "godot-starting-profile-20261016";
	starter["_simulator"] = simulator;
	player = starter; // server.set_default_character(starter)
	// _stock_starter: the starter itself with BARSTEAK_STARTER=stock, else
	// _stock_kit (the item model reset to a stock-only new player)
	if (stock) stock_starter = starter;
	else {
		const Variant kit = RetailCharacterNative::new_player(starter, profile, true, tables);
		if (kit.get_type() == Variant::DICTIONARY) stock_starter = kit;
	}
	return true;
}

// retail_game.gd ensure_room("eschaton"): the recorded hub
// (res://data/retail/eschaton.json.gz, WorldData.ints). Not yet: its
// registry, shop, key master, wings and gate-rotation edits, and the scene
// (decor, stands, portals: retail_scene.gd capture).
bool Hub::prepare_hub(std::string *r_error) {
	PackedByteArray raw = FileAccess::get_file_as_bytes("res://data/retail/eschaton.json.gz");
	Variant parsed = WorldJson::parse_gz(raw); // gunzip + JSON.parse_string semantics
	if (parsed.get_type() != Variant::DICTIONARY) {
		*r_error = "Could not read res://data/retail/eschaton.json.gz";
		return false;
	}
	hub_data = WorldRoomData::ints(parsed);
	// ensure_room's edits, in its order:
	// retail_social.gd enable_registry: the registry building (lobby.guildreg,
	// object 222, drawn but inert in the capture) opens the client's own
	// registry/roster windows
	{
		const Array rows = hub_data.get("objects", Array());
		for (int64_t i = 0; i < rows.size(); ++i) {
			Dictionary props = Array(rows[i])[1];
			if (String(props.get("vid", "")) != "lobby.guildreg") continue;
			props["interact"] = (int64_t)3;
			props["interactdescription"] = object({ { "type", (int64_t)0 } });
			props["interactreaction"] = object({ { "openfactionregistrar", true } });
		}
	}
	// retail_shop.gd enable_retail (RetailShop, helper C7): the record's two
	// shops for the original client (stands, stock, glass)
	if (!RetailShop::enable_retail(hub_data)) UtilityFunctions::push_error("RetailShop.enable_retail refused the record (the script would log an error)");
	// USER-REQUESTED 2026-11-10: the man on the bench is the key master
	KeyMaster::enable_record(hub_data);
	// (not yet: EschatonWings.extend, eschaton_wings.gd: helper C's lane)
	// the GDScript constants it needs, exported by tools/godot_export_hub_data.gd
	const String exported = String::bs_from_utf8(bs::compat::project_dir()) + "/../native/standalone/data/hub_data.json";
	Variant constants = JSON::parse_string(FileAccess::get_file_as_string(exported));
	if (constants.get_type() != Variant::DICTIONARY) {
		*r_error = "Could not read native/standalone/data/hub_data.json";
		return false;
	}
	// _drop_captured_gates (gate rotation on, live gates: as Godot's defaults)
	Array slots;
	const Array portals = Dictionary(constants).get("portals", Array());
	for (int64_t i = 0; i < portals.size(); ++i) {
		const Array rect = Array(portals[i])[2];
		slots.append(Rect2(real_t(double(rect[0])), real_t(double(rect[1])), real_t(double(rect[2])), real_t(double(rect[3]))));
	}
	slots.append_array(GateRotation::extra_slots());
	Array kept;
	const Array objects = hub_data.get("objects", Array());
	for (int64_t i = 0; i < objects.size(); ++i) {
		const Array row = objects[i];
		const Dictionary props = row[1];
		const String vid = props.get("vid", "");
		// Rect2(int(xmp) / 512.0, ...): each a double, then real_t
		const Rect2 box(real_t(double(int64_t(props.get("xmp", (int64_t)0))) / 512.0), real_t(double(int64_t(props.get("ymp", (int64_t)0))) / 512.0),
				real_t(double(int64_t(props.get("wmp", (int64_t)0))) / 512.0), real_t(double(int64_t(props.get("hmp", (int64_t)0))) / 512.0));
		bool dropped = false;
		if (vid.ends_with("portal") && !vid.begins_with("lobby.")) {
			for (int64_t j = 0; j < slots.size() && !dropped; ++j) dropped = Rect2(slots[j]).intersects(box);
		}
		if (!dropped) kept.append(row);
	}
	hub_data["objects"] = kept;
	hub_constants = constants;
	// the gate rotation's inputs, exported from the live hub by
	// tools/godot_export_hub_gates.gd
	{
		const String path = String::bs_from_utf8(bs::compat::project_dir()) + "/../native/standalone/data/hub_gates.json";
		Variant inputs = JSON::parse_string(FileAccess::get_file_as_string(path));
		if (inputs.get_type() != Variant::DICTIONARY) {
			*r_error = "Could not read native/standalone/data/hub_gates.json";
			return false;
		}
		hub_gate_inputs = inputs;
	}
	// where a player back from a mission stands (Room._arrival_point,
	// tools/godot_export_hub_returns.gd); none: the login spawn
	{
		const String path = String::bs_from_utf8(bs::compat::project_dir()) + "/../native/standalone/data/hub_returns.json";
		Variant returns = JSON::parse_string(FileAccess::get_file_as_string(path));
		if (returns.get_type() == Variant::DICTIONARY) hub_returns = returns;
	}
	if (!prepare_scene(r_error)) return false;
	{
		std::string error;
		const String path = String::bs_from_utf8(bs::compat::project_dir()) + "/../native/standalone/data/hub_shops.json";
		if (!standalone::HubShops::load_data(path, &error)) {
			*r_error = "Hub shops: " + error;
			return false;
		}
		hub_shops = std::make_unique<standalone::HubShops>();
		hub_rng.instantiate();
		hub_rng->randomize();
		for (int64_t oid : { 2000013, 2000015, 2000017, 2000019 }) hat_target_shapes.append(hub_scene_targets.get(oid, Dictionary()));
	}
	// room.gd: EschatonDecor.build() (its animated pieces, each on its clip's
	// first state, looping), then _show_key_pillars
	hub_clips = hub_constants.get("clips", Dictionary());
	const Array decor = hub_constants.get("decor", Array());
	for (int64_t i = 0; i < decor.size(); ++i) {
		const Array entry = decor[i];
		DecorPiece piece;
		piece.id = int64_t(entry[0]);
		piece.set_name = entry[1];
		piece.vid = entry[2];
		piece.phase_ms = double(entry[3]);
		// _piece: no clip, or its first state has no frames -> no piece
		const Array states = hub_clips.get(piece.set_name + "/" + piece.vid, Array());
		if (states.is_empty() || int64_t(Array(states[0])[1]) == 0) continue;
		hub_decor.push_back(piece);
	}
	hub_decor_start = now_ms();
	eschaton_server_load();
	show_key_pillars();
	return true;
}

// EschatonDecor._time_ms: advanced by every frame's delta since the room's
// decor was built (INFERRED: the wall clock since prepare_hub stands in for
// Godot's summed frame deltas; only animprops.pos reads it)
double Hub::hub_decor_time() const {
	return double(now_ms() - hub_decor_start);
}

// EschatonDecor.set_object_vid
bool Hub::set_decor_vid(int64_t id, const String &vid, int64_t state, bool loop, bool restart) {
	for (DecorPiece &piece : hub_decor) {
		if (piece.id != id) continue;
		const Array states = hub_clips.get(piece.set_name + "/" + vid, Array());
		if (states.is_empty() || state < 0 || state >= states.size() || int64_t(Array(states[state])[1]) == 0) return false;
		if (piece.vid == vid && piece.state == state && !restart) return true;
		piece.vid = vid;
		piece.state = state;
		piece.loop = loop;
		piece.phase_ms = -hub_decor_time();
		return true;
	}
	return false;
}

// EschatonState.server_load: a new server's pillars are empty (USER-REQUESTED
// 2026-11-09), --captured-depository starts from the capture, and the
// server's own save (user://server_eschaton.json) wins unless --no-world-save
void Hub::eschaton_server_load() {
	eschaton_counts.clear();
	const int64_t total = int64_t(hub_constants.get("total_uses", (int64_t)250));
	const Array pillars = hub_constants.get("pillars", Array());
	for (int64_t i = 0; i < pillars.size(); ++i) {
		const Array entry = pillars[i];
		eschaton_counts[int64_t(entry[0])] = options.captured_depository ? int64_t(entry[2]) : 0;
	}
	eschaton_open_until = 0.0;
	const String save = "user://server_eschaton.json";
	if (!options.world_save || !FileAccess::file_exists(save)) return;
	Variant parsed = JSON::parse_string(FileAccess::get_file_as_string(save));
	if (parsed.get_type() != Variant::DICTIONARY) return;
	const Dictionary saved = parsed;
	const Variant counts = saved.get("counts", Dictionary());
	if (counts.get_type() == Variant::DICTIONARY) {
		const Dictionary c = counts;
		const Array keys = c.keys();
		for (int64_t i = 0; i < keys.size(); ++i) {
			// counts.has(int(key)): int() of a String key is its to_int()
			const Variant key = keys[i];
			const int64_t id = key.get_type() == Variant::STRING ? String(key).to_int() : int64_t(key);
			auto it = eschaton_counts.find(id);
			if (it == eschaton_counts.end()) continue;
			const Variant v = c[key];
			const int64_t n = v.get_type() == Variant::STRING ? String(v).to_int() : int64_t(v);
			it->second = std::clamp<int64_t>(n, 0, total);
		}
	}
	const Variant until = saved.get("open_until", 0.0);
	eschaton_open_until = until.get_type() == Variant::STRING ? String(until).to_float() : double(until);
}

// KeyDepository.vid_for: done while the Cathedral is open or the pillar full.
// The retail game's depository is the one its deposits write (PlayerStats.
// depository: HubShops here); the server's own copy below only without it.
String Hub::pillar_vid(int64_t id) const {
	const Array vids = hub_constants.get("pillar_vids", Array());
	if (hub_shops) {
		const double now = Time::get_singleton()->get_unix_time_from_system();
		const Variant vid = KeyDepositoryRules::vid_for(id, hub_shops->sc_open(now), false, hub_shops->depository());
		if (vid.get_type() == Variant::STRING) return vid;
	}
	const int64_t total = int64_t(hub_constants.get("total_uses", (int64_t)250));
	const bool open = eschaton_open_until > Time::get_singleton()->get_unix_time_from_system();
	auto it = eschaton_counts.find(id);
	const bool complete = it != eschaton_counts.end() && std::clamp<int64_t>(it->second, 0, total) >= total;
	return String(vids[open || complete ? 1 : 0]);
}

namespace {
// key_depository.gd's opening and closing, MEASURED (KEY capture
// 20261106-160034: the opening; 20261106-162041: the closing)
constexpr int64_t DEPOSITORY_OBJECT = 130;
const char *const DEPOSITORY_VID = "lobby.depository";
const char *const DEPOSITORY_OPEN_VID = "lobby.depositorydone";
constexpr int64_t OPENING_STATE = 0;   // lobby.depositorydone state 0: 9000 ms
constexpr int64_t OPEN_IDLE_STATE = 1; // lobby.depositorydone state 1 (pose 1)
constexpr int64_t CLOSING_STATE = 1;   // lobby.depository state 1: 4950 ms
constexpr int64_t OPENING_MS = 8990;   // screenshake on .. portal created
constexpr int64_t OPENING_SHAKE = 8;
// room.gd SC_PORTAL_AT / SC_PORTAL_RECT: the 64 x 100 box at (1400, 1830)
// (KeyDepository.PORTAL_RECT, MEASURED), feet at its bottom middle
const Vector2 SC_PORTAL_AT(1432.0, 1930.0);
const Rect2 SC_PORTAL_RECT(-32.0, -100.0, 64.0, 100.0);
// lobby.scportal's states (the lobby art set's own clip, as KEY_DEPOSITORY.md
// lists them): 0 idle 1386 ms (pose 1: PortalVisuals.idle_state), 2 the
// arrival beam 726 ms (KeyDepository.PORTAL_ARRIVAL_STATE, MEASURED animid 2)
constexpr int64_t PORTAL_IDLE_STATE = 0, PORTAL_IDLE_MS = 1386;
constexpr int64_t PORTAL_ARRIVAL_STATE = 2, PORTAL_ARRIVAL_MS = 726;
// the art's absolute z: the portal's z_index 6 (room.gd tables.z_index) and
// its art's -1 (MissionPortal.PORTAL_ART_Z)
constexpr int64_t PORTAL_ART_Z = 5;
} // namespace

// retail_game.gd _hidden_begin for Eschaton: hidden HP for the room when
// every player located there (_lists_negative: report 136 "negative-rows=1",
// the Mac, Windows and web modules; the one whose world is being made too)
// keeps rows below 0; logged on a change.
// The answer is _room_below_zero's (BARSTEAK_BELOW_ZERO_CREDIT=0: never).
// (INFERRED equivalent: the module line is read each time, where Godot keeps
// a player's first yes.)
bool Hub::hub_hidden_begin() {
	bool mode = false;
	for (auto &entry : clients) {
		const Session &p = *entry.second;
		if (p.phase == CLOSED || ((!p.in_hub || !p.run_key.empty()) && &p != hub_arriving)) continue;
		if (!p.module_info.contains("negative-rows=1")) {
			mode = false;
			break;
		}
		mode = true;
	}
	if (mode != hub_hidden_mode) UtilityFunctions::print("RETAIL_HIDDEN_HP eschaton ", mode);
	hub_hidden_mode = mode;
	static const bool below_zero_credit = OS::get_singleton()->get_environment("BARSTEAK_BELOW_ZERO_CREDIT") != "0";
	return below_zero_credit && mode;
}

// retail_game.gd _hidden_begin's mode for a run room: every player located in
// it (a trip in flight too: _travel placed it there) runs a module that keeps
// rows below 0 (_lists_negative: report 136 "negative-rows=1"); `arriving`:
// a player whose trip there is being made (its run_key not yet the room's)
bool Hub::room_lists_negative(const std::string &key, const Session *arriving) const {
	bool mode = false;
	for (auto &entry : clients) {
		const Session &p = *entry.second;
		if (p.phase == CLOSED || (p.run_key != key && &p != arriving)) continue;
		if (!p.module_info.contains("negative-rows=1")) return false;
		mode = true;
	}
	return mode;
}

// retail_game.gd _state's reply part for a client in Eschaton (lane R's
// RetailPlay::state_reply on the hub's record): the hits it reports on the
// hub's receivers, the training dummy -- _credit_hit's dummy branch, the drop
// below the lowest value already credited (per client), its rows below 0 kept
// for a module that keeps them (_credits_below_zero) -- each one
// TrainingDummy.take_damage: its hit clip and flash (dummy_rows).
// USER-REPORTED 2026-11-29: "someone hitting the dummy in eschaton did not
// show it getting damaged animation when it should have": the hub credited
// no hit at all, and with its HP hidden the hitter's own client has none to
// show either.
void Hub::hub_state_reply(Session &s, const Dictionary &worldstate, const Dictionary &expected, int64_t rtt_ms) {
	if (expected.is_empty() || hub_dummies.is_empty()) return;
	const int64_t at = int64_t(now_ms());
	Dictionary snapshot = worldstate.duplicate();
	snapshot["expected"] = expected;
	snapshot["rtt_ms"] = rtt_ms;
	static const bool below_zero_credit = OS::get_singleton()->get_environment("BARSTEAK_BELOW_ZERO_CREDIT") != "0";
	const bool local = s.peer.rfind("127.0.0.1", 0) == 0 || s.peer.rfind("::1", 0) == 0 || s.peer.empty();
	int64_t population = 0;
	for (auto &entry : clients) population += entry.second->in_hub && entry.second->run_key.empty() && entry.second->phase == PLAYING ? 1 : 0;
	const Dictionary ctx = object({ { "id", s.id }, { "player_objid", (int64_t)0 }, { "now", at }, { "wall", at }, { "kick", Dictionary() },
			{ "finisher", false }, { "credits_below_zero", below_zero_credit && s.module_info.contains("negative-rows=1") },
			{ "below_zero_credit", below_zero_credit }, { "buffer_ms", (int64_t)(s.module_info.begins_with("web ") || !local ? 150 : 40) },
			{ "portal_keys", options.max_clients > 1 }, { "mission_damage", Dictionary() }, { "population", population } });
	const standalone::RetailPlay::Result result = standalone::RetailPlay::state_reply(hub_record, s.play_books, snapshot, ctx);
	if (!result.ok) {
		static bool told = false;
		if (!told) UtilityFunctions::print("RETAIL_PLAY_HUB_STATE_REFUSED ", s.id, " (once)");
		told = true;
		return;
	}
	for (int64_t i = 0; i < result.actions.size(); ++i) {
		const Array a = result.actions[i];
		const String kind = a.is_empty() ? String() : String(a[0]);
		if (kind == "take_damage" && a.size() >= 3 && hub_dummies.has(a[1])) {
			// TrainingDummy.take_damage: armour 0, so any credit of 1 or more
			// is a hit (_play_hit: the hit clip from its start, the flash)
			if (int64_t(a[2]) < 1) continue;
			dummy_hit_at = at;
			dummy_flash_due = true;
		} else if (kind == "log") UtilityFunctions::print(a[1]);
		else if (kind == "delta" && a.size() >= 3)
			for (auto &entry : clients)
				if (entry.second->id == int64_t(a[1]) && entry.second->phase == PLAYING) send_message(*entry.second, 12, "Delta", a[2]);
	}
}

// The training dummy's art as TrainingDummy plays it (its sprite row from the
// scene, 3000000 + n): on a hit lobby.tdummy state 1 (264 ms; MEASURED live:
// ModifyProps ANIMPROPS animid 1, time 264, on each hit), then the idle
// (_on_animation_finished); a publication after a credited hit bumps its
// flash serial (retail_game.gd hit_receivers -> CaptureRows' sprite flash,
// armor's low byte), as Godot's credited receivers do
void Hub::dummy_rows(Dictionary &out, bool fresh) {
	static constexpr int64_t HIT_STATE = 1, HIT_MS = 264, IDLE_STATE = 0, IDLE_MS = 66; // lobby.tdummy's states
	if (!fresh && dummy_flash_due) dummy_flash_serial = (dummy_flash_serial + 1) & 0xffff;
	if (!fresh) dummy_flash_due = false;
	const int64_t at = int64_t(now_ms());
	const Array sprites = hub_dummy_sprites.values();
	for (int64_t i = 0; i < sprites.size(); ++i) {
		if (!out.has(sprites[i])) continue;
		Dictionary row = Dictionary(out[sprites[i]]).duplicate();
		if (row.has("armor")) row["armor"] = (int64_t(row["armor"]) & ~(int64_t)0xff) | (dummy_flash_serial & 0xff);
		if (dummy_hit_at >= 0) {
			const int64_t since = at - dummy_hit_at;
			if (since < HIT_MS) row["animprops"] = object({ { "animid", HIT_STATE }, { "time", HIT_MS }, { "pos", since }, { "loop", false } });
			else row["animprops"] = object({ { "animid", IDLE_STATE }, { "time", IDLE_MS }, { "pos", (since - HIT_MS) % IDLE_MS }, { "loop", true } });
		}
		out[sprites[i]] = row;
	}
}

// retail_game.gd _eschaton_event for the hub's Eschaton room (HubShops made
// the rest: the count, the firework, the opening's line)
void Hub::cathedral_event(const String &event, int64_t object_id) {
	UtilityFunctions::print("RETAIL_ESCHATON_EVENT ", event, " ", object_id);
	const int64_t now = int64_t(now_ms());
	if (event == "deposit") {
		// the pillar's animid 1: lobby.keydrop state 1, 264 ms (MEASURED), then
		// room._show_key_pillars on a 0.264 s timer (a full pillar: keydropdone)
		const Array vids = hub_constants.get("pillar_vids", Array());
		if (!vids.is_empty()) set_decor_vid(object_id, vids[0], 1, false, true);
		pillar_timers.push_back(now + 264);
	} else if (event == "open") {
		// room._play_cathedral_opening (sc_opening.gd _ready: the depository's
		// 9 s opening, once), then _show_key_pillars (every pillar green)
		if (sc_opening_at < 0 && sc_portal_at < 0) {
			set_decor_vid(DEPOSITORY_OBJECT, DEPOSITORY_OPEN_VID, OPENING_STATE, false, true);
			sc_opening_at = now;
		}
		show_key_pillars();
	} else if (event == "close") {
		// the Cathedral shut: its portals (no timer of their own) shut with it
		Dictionary portals = portal_book.get("portals", Dictionary());
		const Array keys = portals.keys();
		for (int64_t i = 0; i < keys.size(); ++i) {
			const String key = keys[i];
			const Dictionary portal = portals[key];
			if (!PortalRules::untimed(String(portal.get("mission", key)))) continue;
			const Array actions = PlayRules::close_portal(portals, key, "cathedral", !gates.is_null(), now);
			for (int64_t j = 0; j < actions.size(); ++j) {
				const Array action = actions[j];
				if (String(action[0]) == "log") UtilityFunctions::print(action[1]);
				else if (String(action[0]) == "gate_close" && !gates.is_null()) gates->close(int64_t(action[1]), action[2], int64_t(action[3]));
			}
		}
		// room._sync_cathedral, then the depository closes over its 4950 ms
		// (MEASURED: lobby.depository state 1 after the last portal goes); the
		// pillars as KeyDepository.tick's announce (keys_changed) shows them
		sync_cathedral();
		set_decor_vid(DEPOSITORY_OBJECT, DEPOSITORY_VID, CLOSING_STATE, false, true);
		show_key_pillars();
	}
}

// room.gd _sync_cathedral: the Cathedral's portal stands exactly while it is
// open, and the depository rests open or shut
void Hub::sync_cathedral() {
	const bool open = hub_shops && hub_shops->sc_open(Time::get_singleton()->get_unix_time_from_system());
	if (open && sc_opening_at < 0) {
		set_decor_vid(DEPOSITORY_OBJECT, DEPOSITORY_OPEN_VID, OPEN_IDLE_STATE); // ScOpening.show_open
		if (sc_portal_at < 0) spawn_sc_portal(false, int64_t(now_ms()));
	} else if (!open) {
		sc_portal_at = -1;
		sc_opening_at = -1;
		for (const DecorPiece &piece : hub_decor)
			if (piece.id == DEPOSITORY_OBJECT && piece.vid == String(DEPOSITORY_OPEN_VID)) {
				set_decor_vid(DEPOSITORY_OBJECT, DEPOSITORY_VID, 0);
				break;
			}
	}
}

// room.gd _spawn_sc_portal: the Cathedral's portal, unless one stands; a new
// one arrives with lobby.scportal's beam (MissionPortal.arrival_state)
void Hub::spawn_sc_portal(bool arrive, int64_t now) {
	if (sc_portal_at >= 0 || !hub_shops) return;
	if (sc_portal_map.is_empty()) {
		// WorldMissions.ready("sc_run"): its native full run is here
		auto entry = fullrun::registry().find("sc_run");
		sc_portal_map = entry != fullrun::registry().end() && entry->second.complete ? "sc_run" : "sc";
	}
	sc_portal_at = now;
	sc_portal_arrive = arrive;
	// a new node: new Ids numbers, the portal's then its art's (walk order)
	sc_portal_id = hub_shops->take_ids(2);
	UtilityFunctions::print("RETAIL_SC_PORTAL ", sc_portal_map, " id=", sc_portal_id, arrive ? " arrives" : "");
}

// retail_game.gd _capture_node on the ScPortal (room.gd _sc_portal_entry_script:
// a MissionPortal, always open, native art, its 64 x 100 box): its interact
// row and press target (CaptureRows.interact_row over _interact_entry), then
// its art's sprite row (_sprite_entry: lobby.scportal, the arrival beam once,
// then the idle state looping, as MissionPortal._arrived)
void Hub::publish_sc_portal(Dictionary &out) {
	if (sc_portal_at < 0) return;
	const int64_t now = int64_t(now_ms());
	const String mission = sc_portal_map; // _mission_of(mission_map)
	static const char *capacity_env = std::getenv("BARSTEAK_PORTAL_CAPACITY");
	const int64_t capacity = capacity_env != nullptr && std::atoll(capacity_env) > 0 ? std::atoll(capacity_env) : PortalRules::capacity(mission);
	if (!portal_book.has("portals")) portal_book["portals"] = Dictionary();
	const Dictionary entry = object({ { "id", sc_portal_id }, { "at", SC_PORTAL_AT }, { "hover", SC_PORTAL_RECT }, { "prompt", "Enter" },
			{ "description", Dictionary() }, { "name", "ScPortal" }, { "kind", "node" },
			{ "portal", object({ { "map", sc_portal_map }, { "name", "Star Cathedral" }, { "elite", false }, { "vid", "lobby.scportal" },
								{ "mission", mission }, { "capacity", capacity }, { "zone", (int64_t)-1 } }) } });
	Array names;
	names.append("Star Cathedral");
	names.append("Elite Star Cathedral");
	const Dictionary ctx = object({ { "bay_reaction", true }, { "portal_keys", options.max_clients > 1 }, { "eschaton", true },
			{ "portals", portal_book["portals"] }, { "now", now }, { "exit_portals", Array() }, { "walk_ins", Array() },
			{ "sc_portal_mk", (int64_t)5 }, { "sc_portal_names", names } });
	const Variant made = CaptureRows::interact_row(entry, ctx);
	if (made.get_type() != Variant::ARRAY) {
		static bool told = false;
		if (!told) UtilityFunctions::print("RETAIL_SC_PORTAL the interact row CaptureRows left");
		told = true;
		return;
	}
	const Array r = made;
	out[r[0]] = r[1];
	Dictionary targets = hub_record["targets"];
	if (r[2].get_type() == Variant::DICTIONARY) {
		Dictionary target = r[2];
		target["kind"] = "node";
		targets[r[0]] = target;
	}
	// its art
	const int64_t elapsed = std::max<int64_t>(0, now - sc_portal_at);
	const bool arriving = sc_portal_arrive && elapsed < PORTAL_ARRIVAL_MS;
	Dictionary sprite = object({ { "id", sc_portal_id + 1 }, { "at", SC_PORTAL_AT }, { "anim", "lobby.scportal" }, { "set", "lobby" },
			{ "duration", arriving ? PORTAL_ARRIVAL_MS : PORTAL_IDLE_MS },
			{ "position", arriving ? elapsed : elapsed - (sc_portal_arrive ? PORTAL_ARRIVAL_MS : (int64_t)0) },
			{ "loop", !arriving }, { "playing", true }, { "state", arriving ? PORTAL_ARRIVAL_STATE : PORTAL_IDLE_STATE },
			{ "z", PORTAL_ART_Z }, { "x_axis", Vector2(1, 0) }, { "y_axis", Vector2(0, 1) }, { "facing", 1.0 }, { "turns", false },
			{ "hat", false }, { "variants", Array() } });
	const Dictionary sprite_ctx = object({ { "attack", false }, { "old_form", false }, { "shot_z", (int64_t)-29 }, { "hat_z", (int64_t)-1 } });
	Dictionary record = object({ { "sprite_flash", Dictionary() } });
	CaptureRows::sprite_row(sprite, sprite_ctx, record, out);
}

// the hub's timers, each tick: a deposit's 0.264 s (SceneTree timers run
// whoever is in Eschaton)
void Hub::cathedral_tick(int64_t now) {
	bool due = false;
	for (auto it = pillar_timers.begin(); it != pillar_timers.end();) {
		if (now < *it) {
			++it;
			continue;
		}
		due = true;
		it = pillar_timers.erase(it);
	}
	if (due) show_key_pillars();
	// sc_opening.gd _process: OPENING_MS after it began, finish(): the
	// depository at rest (show_open), the shake off (no ScOpening), and
	// _spawn_sc_portal(true). (INFERRED: the wall clock stands in for its
	// summed frame deltas; it runs whoever is in Eschaton, PROCESS_MODE_ALWAYS.)
	if (sc_opening_at >= 0 && now - sc_opening_at >= OPENING_MS) {
		sc_opening_at = -1;
		set_decor_vid(DEPOSITORY_OBJECT, DEPOSITORY_OPEN_VID, OPEN_IDLE_STATE);
		spawn_sc_portal(true, now);
	}
}

// retail_game.gd _publish_walkers: set up at the hub's first publication
// from the record's rows (the walkers' own, the floor from rows 3 and 92),
// then every publication moves them on the walker clock
void Hub::publish_walkers(Dictionary &out, bool fresh, int64_t credit) {
	if (walkers.is_null()) {
		const char *env = std::getenv("BARSTEAK_ESCHATON_WALKERS");
		if (env != nullptr && std::strcmp(env, "0") == 0) return;
		Dictionary rows, world;
		std::set<int64_t> ids;
		const Array specs = EschatonWalkers::specs();
		for (int64_t i = 0; i < specs.size(); ++i) ids.insert(int64_t(Array(specs[i])[0]));
		const Array objects = hub_data.get("objects", Array());
		for (int64_t i = 0; i < objects.size(); ++i) {
			const Array row = objects[i];
			const int64_t id = int64_t(row[0]);
			const Dictionary props = row[1];
			if (id == 3) {
				world["x0"] = int64_t(props.get("xmp", (int64_t)0));
				world["x1"] = int64_t(props.get("xmp", (int64_t)0)) + int64_t(props.get("wmp", (int64_t)0));
				world["y1"] = int64_t(props.get("ymp", (int64_t)0));
			} else if (id == 92) {
				world["y0"] = int64_t(props.get("ymp", (int64_t)0)) + int64_t(props.get("hmp", (int64_t)0));
			} else if (ids.count(id)) {
				rows[id] = props;
			}
		}
		walkers.instantiate();
		walker_wall = now_ms();
		// Godot seeds them with hash([seed_value, _wall_ms(), "walkers"]): a
		// new walk every boot. INFERRED: the seed mixed with the boot's wall
		// clock serves the same purpose (no run repeats Godot's walk)
		const uint64_t wall = uint64_t(Time::get_singleton()->get_unix_time_from_system() * 1000.0);
		const int64_t seed = int64_t(uint32_t((uint64_t(options.seed) * 0x9E3779B97F4A7C15ull) ^ wall));
		walkers->setup(rows, world, seed, walker_clock);
	}
	if (!walkers->is_ready()) return;
	// A CreateWorld's rows (_fresh_rows) leave the clock where the last
	// publication put it; a publication moves it on by its credit, or by
	// the wall clock when it has none or a second has passed
	if (!fresh) {
		const uint64_t wall = now_ms();
		walker_clock += credit <= 0 || wall - walker_wall > 1000 ? int64_t(wall - walker_wall) : credit;
		walker_wall = wall;
	}
	const Dictionary walked = walkers->advance(walker_clock);
	const Array oids = walked.keys();
	for (int64_t i = 0; i < oids.size(); ++i) {
		if (!out.has(oids[i])) continue;
		Dictionary row = Dictionary(out[oids[i]]).duplicate();
		const Dictionary now = walked[oids[i]];
		const Array fields = now.keys();
		for (int64_t j = 0; j < fields.size(); ++j) row[fields[j]] = int64_t(now[fields[j]]);
		out[oids[i]] = row;
	}
}

// room.gd _show_key_pillars
void Hub::show_key_pillars() {
	const Array pillars = hub_constants.get("pillars", Array());
	for (int64_t i = 0; i < pillars.size(); ++i) {
		const int64_t id = int64_t(Array(pillars[i])[0]);
		set_decor_vid(id, pillar_vid(id));
	}
}

// retail_game.gd _travel's CreateWorld for a login into the hub: the
// published rows (_objects: here the static ones, then hub_rows), the spawn
// marker, and _world_props
// retail_game.gd _objects for the hub: the published rows (here the static
// ones, then hub_rows), the decor, the walkers. `fresh`: a CreateWorld's
// (_fresh_rows: the walkers' clock stays); else a publication of `credit` ms
Dictionary Hub::hub_objects(bool fresh, int64_t credit) {
	Dictionary out;
	// _objects: the targets' boxes kept (_keep_target_boxes), then made anew
	hub_targets_begin(int64_t(now_ms()));
	// (not yet: record.scene, retail_scene.gd's capture: helper C's lane)
	// the spawn marker the last login made (record.spawn) outlives it
	if (!hub_spawn_row.is_empty()) out[(int64_t)1999999] = hub_spawn_row.duplicate(true);
	const Array objects = hub_data.get("objects", Array());
	for (int64_t i = 0; i < objects.size(); ++i) {
		const Array entry = objects[i];
		out[entry[0]] = Dictionary(entry[1]).duplicate(true); // _static_row's copy
	}
	// the key master: the record's own bench object (KeyMaster.enable_record;
	// the wings off: its box as KeyMaster has it)
	{
		Dictionary targets = hub_record["targets"];
		targets[KeyMaster::object_id()] = object({ { "box", KeyMaster::box() }, { "key_master", true } });
	}
	// (not yet: _offer_dispensers, _offer_lodge)
	publish_gates(out);
	publish_derelict_portal(out);
	// _object_rows' Eschaton decor: each piece's row is its own copy with the
	// piece's vid, and the clip it plays (a CreateWorld's rows are made afresh)
	const double decor_time = hub_decor_time();
	for (const DecorPiece &piece : hub_decor) {
		if (!out.has(piece.id)) continue;
		Dictionary row = Dictionary(out[piece.id]).duplicate();
		row["vid"] = piece.vid;
		const Array states = hub_clips.get(piece.set_name + "/" + piece.vid, Array());
		if (piece.state < states.size()) {
			const int64_t duration = std::max<int64_t>(1, int64_t(Array(states[piece.state])[0]));
			const int64_t time = std::max<int64_t>(0, int64_t(decor_time + piece.phase_ms));
			row["animprops"] = object({ { "animid", piece.state }, { "time", duration },
					{ "pos", piece.loop ? time % duration : std::min<int64_t>(time, duration - 1) }, { "loop", piece.loop } });
		}
		out[piece.id] = row;
	}
	publish_walkers(out, fresh, credit);
	// _capture_children: the scene's interact boxes, sprites and the dummy's
	// hurtbox, in walk order (their state: not yet -- the key drops' uses,
	// the dummy's hit points stay as captured)
	const int64_t unix_s = int64_t(Time::get_singleton()->get_unix_time_from_system());
	const Dictionary shop_rows = hub_shops ? hub_shops->rows(unix_s) : Dictionary();
	for (int64_t i = 0; i < hub_scene_rows.size(); ++i) {
		const Array entry = hub_scene_rows[i];
		const int64_t oid = entry[0];
		// the stands are the shops' (their state: a pillar's keys, this
		// window's hats; a rotation's new stands take new ids)
		if (hub_shops && ((oid >= 2000004 && oid <= 2000023) || oid == 3000014 || oid == 3000016 || oid == 3000018 || oid == 3000020)) {
			if (shop_rows.has(oid)) out[oid] = Dictionary(shop_rows[oid]).duplicate(true);
			continue;
		}
		out[entry[0]] = Dictionary(entry[1]).duplicate(true);
	}
	{
		const Array ids = shop_rows.keys();
		for (int64_t i = 0; i < ids.size(); ++i)
			if (!out.has(ids[i])) out[ids[i]] = Dictionary(shop_rows[ids[i]]).duplicate(true);
	}
	// their press targets and walk-ins, the dummy as a receiver
	{
		Dictionary targets = hub_record["targets"], walkins = hub_record["walkins"];
		targets.merge(hub_scene_targets.duplicate(true), true);
		// a pillar not usable (the Cathedral open: KeyDepositPillar.enabled
		// false) is no press target, as it has no row
		if (hub_shops)
			for (int64_t oid = 2000004; oid <= 2000011; ++oid)
				if (!shop_rows.has(oid)) targets.erase(oid);
		// the hat stands as this window has them (their captured shapes, re-keyed)
		if (hub_shops) {
			for (int64_t oid : { 2000013, 2000015, 2000017, 2000019 }) targets.erase(oid);
			for (int64_t i = 0; i < hat_target_shapes.size(); ++i) {
				const int64_t oid = hub_shops->hat_target(i);
				Dictionary shape = Dictionary(hat_target_shapes[i]).duplicate(true);
				if (oid < 0 || shape.is_empty() || !out.has(oid)) continue;
				const Dictionary row = out[oid];
				shape["box"] = Rect2{ real_t(double(int64_t(row.get("xmp", (int64_t)0))) / 512.0), real_t(double(int64_t(row.get("ymp", (int64_t)0))) / 512.0),
					real_t(double(int64_t(row.get("wmp", (int64_t)0))) / 512.0), real_t(double(int64_t(row.get("hmp", (int64_t)0))) / 512.0) };
				targets[oid] = shape;
			}
		}
		walkins.merge(hub_scene_walkins, true);
		const Array dummies = hub_dummies.keys();
		for (int64_t i = 0; i < dummies.size(); ++i) standalone::RetailPlay::dummy_receiver(hub_record, int64_t(dummies[i]));
	}
	// the Cathedral's portal, a child the room adds after its scene's nodes
	publish_sc_portal(out);
	dummy_rows(out, fresh);
	// the hub's fixtures: the training dummy (101) is a scene object, not
	// this row; then PublishRows::hub_rows over every row but the dummies'
	// (the spawn marker's too)
	out.erase((int64_t)101);
	const Array keys = out.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		if (hub_dummies.has(keys[i])) continue;
		Dictionary row = out[keys[i]];
		row["invulnerable"] = true;
		row["removetype"] = (int64_t)0;
		row.erase("hitpoints");
		row.erase("maxhitpoints");
		row.erase("damage");
		row.erase("hitboxdamage");
		row["ownertype"] = (int64_t)0;
	}
	// retail_game.gd _hide_dummy_hp: in a room below 0 the dummy goes out at
	// GATE_HP with no max, as live (MEASURED, KEY captures: lobby.tdummy
	// hitpoints 1, no maxhitpoints, removetype 0); its client takes its own
	// hits off 1 and shows no health (USER-REPORTED 2026-11-29: "the dummy in
	// eschaton shouldn't report its health"). Otherwise its 500000000 / -1.
	if (hub_hidden_begin()) {
		const Array dummies = hub_dummies.keys();
		for (int64_t i = 0; i < dummies.size(); ++i) {
			if (!out.has(dummies[i])) continue;
			Dictionary row = Dictionary(out[dummies[i]]).duplicate();
			row["hitpoints"] = (int64_t)1; // GATE_HP
			row.erase("maxhitpoints");
			out[dummies[i]] = row;
		}
	}
	return out;
}

// The Eschaton scene's captured rows (retail_game.gd _capture_children over
// the room's nodes), made without Godot: CaptureRows (lane R's R1) over the
// room's capture table, each receiver's hurtbox (data/hub_receivers.json)
// before the sprite that links it, as the walk meets the receiver first.
// Held to the table's own rows (the ones Godot's script made).
bool Hub::prepare_scene(std::string *r_error) {
	const String dir = String::bs_from_utf8(bs::compat::project_dir()) + "/../native/standalone/data/";
	const Variant table_in = JSON::parse_string(FileAccess::get_file_as_string(dir + "hub_scene.json"));
	const Variant receivers_in = JSON::parse_string(FileAccess::get_file_as_string(dir + "hub_receivers.json"));
	if (table_in.get_type() != Variant::DICTIONARY || receivers_in.get_type() != Variant::DICTIONARY) {
		*r_error = "Could not read native/standalone/data/hub_scene.json or hub_receivers.json";
		return false;
	}
	const Dictionary table = table_in;
	const Dictionary ctx = WorldRoomData::ints(table.get("ctx", Dictionary()));
	const Dictionary receivers = WorldRoomData::ints(receivers_in);
	const Dictionary sprite_ctx = receivers.get("sprite_ctx", Dictionary());
	Dictionary hurtboxes;
	const Array receiver_rows = receivers.get("rows", Array());
	for (int64_t i = 0; i < receiver_rows.size(); ++i) hurtboxes[Array(receiver_rows[i])[0]] = Array(receiver_rows[i])[1];
	const Array dummies = receivers.get("dummies", Array());
	for (int64_t i = 0; i < dummies.size(); ++i) hub_dummies[dummies[i]] = true;
	Dictionary out, record = object({ { "sprite_flash", Dictionary() } });
	Array order;
	const Array entries = table.get("entries", Array());
	for (int64_t i = 0; i < entries.size(); ++i) {
		const Dictionary made = entries[i];
		const Variant decoded = CaptureRows::decode_entry(WorldRoomData::ints(made.get("entry", Dictionary())));
		if (decoded.get_type() != Variant::DICTIONARY) {
			*r_error = "hub_scene.json: an entry CaptureRows cannot read";
			return false;
		}
		const Dictionary entry = decoded;
		if (String(made.get("rule", "")) == "interact") {
			const Variant result = CaptureRows::interact_row(entry, ctx);
			if (result.get_type() != Variant::ARRAY) continue;
			const Array r = result;
			out[r[0]] = r[1];
			order.append(r[0]);
			if (r[2].get_type() == Variant::DICTIONARY) {
				// retail_game.gd _target_kind: _node_kind of the target's node
				// (the entry's "kind"), which PlayRules' press reads: a pillar's
				// press is a deposit, a stand's a purchase. Without it every
				// press on them resolved to nothing (USER-REPORTED 2026-11-29:
				// "donating keys doesn't really work").
				Dictionary target = r[2];
				const String kind = Dictionary(made.get("entry", Dictionary())).get("kind", String());
				if (!kind.is_empty()) target["kind"] = kind;
				hub_scene_targets[r[0]] = target;
			}
			if (bool(r[3])) hub_scene_walkins[r[0]] = true;
			continue;
		}
		// a sprite: its receiver's hurtbox first (the walk meets the receiver node)
		const Dictionary receiver = entry.get("receiver", Dictionary());
		if (!receiver.is_empty()) {
			const int64_t hurtbox = CaptureRows::HURTBOX_BASE + int64_t(receiver.get("link", (int64_t)0));
			if (hurtboxes.has(hurtbox) && !out.has(hurtbox)) {
				out[hurtbox] = hurtboxes[hurtbox];
				order.append(hurtbox);
			}
		}
		const Variant result = CaptureRows::sprite_row(entry, sprite_ctx, record, out);
		if (result.get_type() != Variant::ARRAY) {
			UtilityFunctions::print("RETAIL_SCENE_CHECK a sprite CaptureRows left: ", entry);
			continue;
		}
		const Variant oid = Array(result)[0];
		if (!order.has(oid)) order.append(oid);
		// the training dummy's own art (its hit clip and flash: dummy_rows)
		if (!receiver.is_empty() && hub_dummies.has(CaptureRows::HURTBOX_BASE + int64_t(receiver.get("link", (int64_t)0))))
			hub_dummy_sprites[CaptureRows::HURTBOX_BASE + int64_t(receiver.get("link", (int64_t)0))] = oid;
	}
	for (int64_t i = 0; i < order.size(); ++i) hub_scene_rows.append(Array::make(order[i], out[order[i]]));
	// the check: what the script made, row for row
	const Dictionary expected = WorldRoomData::ints(table.get("rows", Dictionary()));
	int64_t same = 0, differing = 0;
	const Array keys = expected.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Variant oid = String(keys[i]).to_int();
		if (out.has(oid) && JSON::stringify(out[oid], "", true) == JSON::stringify(expected[keys[i]], "", true)) ++same;
		else {
			++differing;
			if (differing <= 3) UtilityFunctions::print("RETAIL_SCENE_CHECK ", oid, " made ", out.get(oid, Variant()), " script ", expected[keys[i]]);
		}
	}
	UtilityFunctions::print("RETAIL_SCENE_CHECK ", same, "/", keys.size(), " rows as the script made them, ", hurtboxes.size(), " hurtboxes, ",
			hub_scene_targets.size(), " press targets");
	return true;
}

// retail_game.gd _objects' start: each target's box kept over time
// (ServerGlue.keep_target_boxes: [first ms, last ms, box] while it stays put,
// a new entry when it moves, PRESS_HISTORY_MS), then this publication's
// targets, walk-ins and receivers made anew
void Hub::hub_targets_begin(int64_t now) {
	static const int64_t PRESS_HISTORY_MS = 1000; // retail_game.gd PRESS_HISTORY_MS
	if (!hub_record.has("key")) {
		hub_record["key"] = "eschaton";
		hub_record["coop"] = false;
	}
	const int64_t at = hub_record.get("targets_at", now);
	Dictionary kept = hub_record.get("target_boxes", Dictionary());
	const Dictionary targets = hub_record.get("targets", Dictionary());
	const Array target_keys = targets.keys();
	for (int64_t i = 0; i < target_keys.size(); ++i) {
		const Variant &oid = target_keys[i];
		const Dictionary target = targets[oid];
		const Rect2 box = target.get("box", Rect2());
		Array history = kept.get(oid, Array());
		if (!history.is_empty()) {
			Array latest = history[history.size() - 1];
			if (Rect2(latest[2]) == box) {
				latest[1] = at;
				continue;
			}
		}
		history.push_back(Array::make(at, at, box));
		kept[oid] = history;
	}
	const Array kept_keys = kept.keys();
	const int64_t since = now - PRESS_HISTORY_MS;
	for (int64_t i = 0; i < kept_keys.size(); ++i) {
		Array history = kept[kept_keys[i]];
		while (!history.is_empty() && int64_t(Array(history[0])[1]) < since) history.pop_front();
		if (history.is_empty()) kept.erase(kept_keys[i]);
	}
	hub_record["target_boxes"] = kept;
	hub_record["targets"] = Dictionary();
	hub_record["targets_at"] = now;
	hub_record["walkins"] = Dictionary();
	hub_record["receivers"] = Dictionary();
}

// retail_player.gd update_native: the player's box from a pose report (its
// feet: the box's bottom middle)
void Hub::note_pose(Session &s, const Dictionary &props) {
	const double w = double(int64_t(props.get("wmp_", (int64_t)7680))) / 512.0, h = double(int64_t(props.get("hmp_", (int64_t)17920))) / 512.0;
	const double x = double(int64_t(props.get("xmp_", (int64_t)0))) / 512.0, y = double(int64_t(props.get("ymp_", (int64_t)0))) / 512.0;
	s.pose_box = Rect2{ real_t(x), real_t(y), real_t(w), real_t(h) };
}

namespace {
template <class Room>
void apply_play(Room &room, const Array &actions);
} // namespace

// StarBreakServer (type 14, with the last type 133's pose) then
// retail_game.gd _player_input: the play loop's actions (lane R's RetailPlay)
void Hub::player_input(Session &s, const PackedByteArray &payload) {
	Dictionary input = codec->decode("PlayerInput", payload);
	if (!codec->get_error().is_empty()) {
		const String error = codec->get_error();
		codec->reset();
		return fail(s, error);
	}
	idle_kick.note_input(s.id, input, int64_t(now_ms())); // retail_game.gd _player_input: _idle.note_input
	if (!s.pending_pose.is_empty()) {
		input["_pose"] = s.pending_pose;
		s.pending_pose = Dictionary();
	}
	if (input.has("_pose")) note_pose(s, input["_pose"]);
	const bool hub = s.run_key.empty() && s.in_hub;
	auto stream = run_streams.find(s.run_key);
	auto home = s.home_owner > 0 ? homes.find(s.home_owner) : homes.end();
	if (!hub && home == homes.end() && stream == run_streams.end()) return;
	Dictionary record = hub ? hub_record : home != homes.end() ? home->second.room->record() : stream->second.with([](auto &room) { return room.record(); });
	const int64_t at = int64_t(now_ms());
	static const Array run_maps = []() {
		Array maps;
		for (const char *m : { "fb_run", "tl_run", "fc_run", "st_run", "efb_run", "eff_run", "ff_run", "eub_run", "ub_run", "est_run", "egy_run", "etl_run",
					 "efc_run", "sc_run", "esc_run", "evq_run", "vq_run", "derelict_run", "gy_run" })
			maps.append(String(m)); // WorldRunState.MAPS
		return maps;
	}();
	const bool local = s.peer.rfind("127.0.0.1", 0) == 0 || s.peer.rfind("::1", 0) == 0 || s.peer.empty();
	static const String buffer_override = OS::get_singleton()->get_environment("BARSTEAK_CLIENT_BUFFER_MS");
	static const bool press_now_only = OS::get_singleton()->get_environment("BARSTEAK_PRESS_NOW_ONLY") == "1";
	const int64_t buffer_ms = buffer_override.is_valid_int() && buffer_override.to_int() >= 0 ? buffer_override.to_int() :
			s.module_info.begins_with("web ") || !local ? 150 : 40;
	Dictionary ctx = object({ { "id", s.id }, { "player_objid", hub ? (int64_t)0 : 1000000 + s.id }, { "now", at }, { "blast", Dictionary() },
			{ "homing", homing.get(s.id, Variant()) }, { "blocks_interact", ExtraShells::blocks_interact(get_player(s)) }, { "feet_box", s.pose_box },
			{ "buffer_ms", buffer_ms }, { "press_now_only", press_now_only },
			// (a Home has no loot, and its state replies settle no held press:
			// a held bay press never switched; live 2026-11-22)
			{ "pickup_hold", !hub && home == homes.end() && standalone::LootBook::pickup_hold() },
			{ "loot_spot", Variant() }, { "kit", Array() },
			{ "room_key", hub ? String("eschaton") : String::bs_from_utf8(s.run_key) },
			{ "exit_rapid_names", Array() }, { "eschaton", hub }, { "rapid", false }, { "run_maps", run_maps } });
	if ((int64_t(input.get("hit_", int64_t(0))) & PressRules::HIT_INTERACT) &&
			!bool(ctx["blocks_interact"]) && chest_press(s)) return;
	if (home != homes.end()) ctx["room_key"] = home->second.room->key();
	if (!hub && home == homes.end()) {
		// lane IP's recipe: the kit before the press (no held press yet) or now,
		// the client's own drops watched, then the loot spot by its feet
		const String room = String::bs_from_utf8(s.run_key);
		const Array kit_now = kit_of(s.character);
		const bool held = s.play_books.has("held_presses") && !Array(s.play_books["held_presses"]).is_empty();
		ctx["kit"] = held ? kit_now : loot_book.kit_before(s.id, room, int64_t(Engine::get_singleton()->get_physics_frames()), kit_now);
		const Vector2 feet = s.pose_box.position + Vector2(s.pose_box.size.x * real_t(0.5), s.pose_box.size.y);
		loot_book.watch_drops(s.id, room, s.character_reports, int64_t(Dictionary(s.character.get("charprops", Dictionary())).get("type", (int64_t)0)), kit_now,
				feet, int64_t(Engine::get_singleton()->get_physics_frames()));
		ctx["loot_spot"] = loot_book.loot_spot(s.id, room, s.pose_box);
	}
	const standalone::RetailPlay::Result result = standalone::RetailPlay::input(record, s.play_books, input, ctx);
	if (!result.ok) {
		UtilityFunctions::print("RETAIL_PLAY_INPUT_REFUSED ", s.id);
		return;
	}
	if (!hub && home == homes.end()) apply_room_actions(stream->second, result.actions);
	play_actions(s, result.actions);
}

// The play loop's actions the hub carries out itself (RetailPlay::apply took
// a run room's own): trips, Deltas, the log; the rest are lanes' to come
void Hub::play_actions(Session &s, const Array &actions) {
	bool bay = false;
	for (int64_t i = 0; i < actions.size() && s.phase == PLAYING; ++i) {
		const Array action = actions[i];
		const String kind = action.is_empty() ? String() : String(action[0]);
		if (kind == "log") UtilityFunctions::print(action[1]);
		else if (kind == "bay") bay = true; // _note_bay_press (settled after the press below)
		else if (kind == "start_homing") start_homing(s);
		else if (kind == "cancel_homing") {
			const Array logs = standalone::RetailPlay::cancel_homing(homing, s.id, action.size() >= 2 ? String(action[1]) : String("input"));
			for (int64_t j = 0; j < logs.size(); ++j) UtilityFunctions::print(Array(logs[j])[1]);
		} else if (kind == "travel") portal_press(s, action);
		else if (kind == "pickup" && action.size() >= 2) loot_book.pickup(s.id, String::bs_from_utf8(s.run_key), action[1]);
		else if (kind == "switch_shell" && action.size() >= 2) {
			// retail_game.gd _switch_shell: a Home bay (ShellStationNative.switch_bay)
			if (int64_t(Dictionary(s.character.get("charprops", Dictionary())).get("type", (int64_t)0)) == 6) {
				send_chat(s, "The Ancient cannot go in a bay.", true);
				continue;
			}
			Dictionary switched = ShellStationNative::switch_bay(s.character.duplicate(true), int64_t(action[1]));
			if (int64_t(switched.get("playertype", int64_t(0))) == 1) {
				s.downed = false;
				death_downed.erase(s.id);
			}
			// A client may already have removed the previous avatar at key-down.
			switched["pos"] = press_position(s.pose_box);
			set_character(s, switched, true);
			auto home = homes.find(s.home_owner);
			if (s.home_owner == s.id && home != homes.end()) home->second.room->sync(s.character, s.module_info);
			UtilityFunctions::print("RETAIL_SHELL_SWITCHED ", s.id, " slot=", int64_t(action[1]));
			bay = false; // the switch's own CreatePlayer gives the avatar
		} else if (kind == "create_shell" && action.size() >= 2 && hub_shops && !stock_starter.is_empty()) {
			// _create_shell: a Spark's new shell of that class with the stock kit
			const int64_t charid = int64_t(Time::get_singleton()->get_unix_time_from_system()) & 0x7fffffff;
			shop_actions(hub_shops->create_shell(hub_client(s), int64_t(action[1]), stock_starter, charid));
		} else if ((kind == "dispenser" || kind == "toaster_station") && hub_shops) {
			const int64_t charid = int64_t(Time::get_singleton()->get_unix_time_from_system()) & int64_t(0x7fffffff);
			if (kind == "toaster_station") shop_actions(hub_shops->toaster_station(hub_client(s), charid));
			else {
				auto room = dispensers.find(room_here(s).bs_utf8());
				if (room != dispensers.end()) shop_actions(room->second.use(hub_client(s), int64_t(s.world_arrival), int64_t(action[1]), charid));
			}
		}
		else if (kind == "delta" && action.size() >= 3) {
			for (auto &entry : clients)
				if (entry.second->id == int64_t(action[1]) && entry.second->phase == PLAYING) send_message(*entry.second, 12, "Delta", action[2]);
		} else if (kind == "held" || kind == "held_done" || kind == "blocked") {
			// PlayRules already recorded or resolved the held press.
		} else if (kind == "damage" || kind == "destroyed" || kind == "interact" || kind == "pose") {
			// (a run room's, done by RetailPlay::apply; the pose: note_pose)
		} else if (hub_shops && (kind == "deposit" || kind == "buy_hat" || kind == "buy_skin") && action.size() >= 2) {
			shop_press(s, int64_t(action[1]));
		} else if (hub_shops && kind == "buy_shop") {
			shop_press(s, 2000012); // the Santa stand (HubShops SANTA_ID)
		} else if (hub_shops && kind == "exchange") {
			shop_press(s, 2000023); // the UC exchange (HubShops UC_ID)
		} else if (hub_shops && kind == "key_master") {
			shop_press(s, KeyMaster::object_id());
		} else if (hub_shops && kind == "derelict_sealed") {
			// _derelict_sealed_press: its line, the Unknown key watched for a refund
			auto take_key_drop = [&](int64_t id, int64_t zone) {
				if (!s.key_drops.has(zone)) return false;
				const int64_t when = s.key_drops[zone];
				s.key_drops.erase(zone);
				return int64_t(now_ms()) - when <= 3000;
			};
			auto present = [&](int64_t id) { return id == s.id && s.phase == PLAYING; };
			shop_actions(hub_shops->derelict_sealed(hub_client(s), int64_t(now_ms()), take_key_drop, present));
		} else UtilityFunctions::print("RETAIL_PLAY_ACTION_NOT_YET ", s.id, " ", kind);
	}
	if (bay) bay_reissue(s);
}

// _note_bay_press: only when the player's best press target (Interactable.
// overlap_score, server_glue_press's rule) is a bay; then _settle_bay_presses:
// the same character again, at the press's rect (_press_rect), so the original
// client, which dropped its avatar at the press, gets one back
void Hub::bay_reissue(Session &s) {
	if (s.phase != PLAYING || s.home_owner <= 0) return;
	auto home = homes.find(s.home_owner);
	if (home == homes.end()) return;
	const Dictionary record = home->second.room->record();
	const Dictionary targets = record.get("targets", Dictionary());
	int64_t score = -1;
	Dictionary best;
	const Array keys = targets.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Dictionary target = targets[keys[i]];
		if (target.get("box", Variant()).get_type() != Variant::RECT2) continue;
		const int64_t value = PressRules::overlap_score(s.pose_box, target["box"]);
		if (value > score) {
			score = value;
			best = target;
		}
	}
	if (score < 0 || !best.has("switch_shell_slot")) return;
	Dictionary character = s.character.duplicate(true);
	if (!character.has("charprops")) return;
	character["pos"] = press_position(s.pose_box);
	set_character(s, character, true);
	UtilityFunctions::print("RETAIL_BAY_PRESS_REISSUED ", s.id);
}

// The play loop's run-room actions on either room (RetailPlay::apply's:
// damage, destroyed, interact)
namespace {
template <class Room>
void apply_play(Room &room, const Array &actions) {
	for (int64_t i = 0; i < actions.size(); ++i) {
		const Array a = actions[i];
		if (a.is_empty()) continue;
		const String kind = a[0];
		if (kind == "damage" && a.size() >= 4) {
			// test only (est_boss_check.py): each hit the play loop credits
			static const bool log_credit = OS::get_singleton()->get_environment("BARSTEAK_LOG_CREDIT") == "1";
			if (log_credit) UtilityFunctions::print("RETAIL_HIT_CREDIT ", a[1], " ", a[2], " ", a[3]);
			room.damage(int64_t(a[1]), int64_t(a[2]), int64_t(a[3]));
		} else if (kind == "destroyed" && a.size() >= 3) room.destroyed(int64_t(a[1]), int64_t(a[2]));
		else if (kind == "interact" && a.size() >= 3) room.interact(int64_t(a[1]), int64_t(a[2]));
	}
}
} // namespace

// retail_game.gd _state's reply part for a client in a run room (lane R's
// RetailPlay::state_reply on the room's record): the hits it credits, the
// kills, the Deltas; a kill publishes at once
void Hub::run_state_reply(Session &s, const Dictionary &worldstate, const Dictionary &expected, int64_t rtt_ms,
		const Variant &positive_hp_keys) {
	auto found = run_streams.find(s.run_key);
	if (found == run_streams.end()) return;
	RunStream &stream = found->second;
	const int64_t at = int64_t(now_ms());
	Dictionary snapshot = worldstate.duplicate();
	snapshot["expected"] = expected;
	snapshot["positive_hp_keys"] = positive_hp_keys;
	snapshot["rtt_ms"] = rtt_ms;
	if (rtt_ms >= 0) s.play_books["rtt_ms"] = rtt_ms;
	if (s.portal_entry && s.arrived_ms < 0) s.arrived_ms = at;
	int64_t population = 0;
	for (auto &entry : clients) population += entry.second->run_key == s.run_key && entry.second->phase == PLAYING ? 1 : 0;
	const bool local = s.peer.rfind("127.0.0.1", 0) == 0 || s.peer.rfind("::1", 0) == 0 || s.peer.empty();
	// retail_game.gd _client_buffer_ms: BARSTEAK_CLIENT_BUFFER_MS first (as
	// player_input's), then a web client's 150, a loopback one's 40, else 150.
	// PlayRules smooths this client's net_view_s from it (the Graveyard
	// enemies' late view, EgyFight.view_delay: publish_run hands it on)
	static const String buffer_override = OS::get_singleton()->get_environment("BARSTEAK_CLIENT_BUFFER_MS");
	const int64_t buffer_ms = buffer_override.is_valid_int() && buffer_override.to_int() >= 0 ? buffer_override.to_int()
			: s.module_info.begins_with("web ") || !local ? 150 : 40;
	// a Graveyard fight's kill latency for this player's credits (retail_game.gd
	// _state: its round trip, 35 ms without one, + that buffer + 75 ms;
	// _credit_hit sets it on the hit EgyEnemy): the run rooms' fights and,
	// since egy-bugs 2026-11-29, the boss arena's (it had none: its mechs
	// stood the whole MECH_DEATH_DELAY more)
	const double kill_latency = double((rtt_ms >= 0 ? rtt_ms : 35) + buffer_ms + 75) / 1000.0;
	if (stream.room) stream.room->set_kill_latency(1000000 + s.id, kill_latency);
	if (stream.egy_boss) stream.egy_boss->set_kill_latency(1000000 + s.id, kill_latency);
	const Dictionary ctx = object({ { "id", s.id }, { "player_objid", 1000000 + s.id }, { "now", at }, { "wall", at }, { "kick", Dictionary() },
			{ "finisher", false }, { "credits_below_zero", false }, { "below_zero_credit", true },
			{ "buffer_ms", buffer_ms }, { "portal_keys", options.max_clients > 1 },
			{ "mission_damage", stream.mission_damage }, { "population", population } });
	standalone::RetailPlay::held_replies(s.play_books, snapshot, at);
	const standalone::RetailPlay::Result result = standalone::RetailPlay::state_reply(stream.with([](auto &room) { return room.record(); }), s.play_books, snapshot, ctx);
	if (!result.ok) {
		static bool told = false;
		if (!told) UtilityFunctions::print("RETAIL_PLAY_STATE_REFUSED ", s.id, " (once)");
		told = true;
		return;
	}
	static const bool trace = std::getenv("BARSTEAK_PLAY_TRACE") != nullptr;
	if (trace && !result.actions.is_empty()) UtilityFunctions::print("RETAIL_PLAY_TRACE ", s.id, " ", result.actions);
	apply_room_actions(stream, result.actions);
	play_actions(s, result.actions);
	// publish at the next tick (retail_game.gd _process: hit). Not by setting the
	// clock to 1 s: that credited a whole second of world time to the client in
	// one Delta (dt ~1017 ms), and the world jumped ahead at every kill
	// (MEASURED 2026-11-29, A1, egy_run: 4 such Deltas in 20 s, world/wall 1.2).
	if (result.kill_pending) stream.publish_now = true;
}

// retail_game.gd _settle_held_presses runs even if the client stops replying.
// A press beside a chest's loot can also be the press on the victory portal.
void Hub::settle_run_presses() {
	for (Session *s : sessions_by_id()) {
		if (s->phase != PLAYING || Array(s->play_books.get("held_presses", Array())).is_empty()) continue;
		auto found = run_streams.find(s->run_key);
		if (found == run_streams.end()) continue;
		RunStream &stream = found->second;
		const Dictionary ctx = object({ { "id", s->id }, { "player_objid", 1000000 + s->id }, { "now", int64_t(now_ms()) },
				{ "room_key", String::bs_from_utf8(s->run_key) }, { "kit", kit_of(s->character) } });
		const auto result = standalone::RetailPlay::settle(stream.with([](auto &room) { return room.record(); }), s->play_books, ctx);
		if (!result.ok) continue;
		apply_room_actions(stream, result.actions);
		play_actions(*s, result.actions);
	}
}

// retail_game.gd _text: the key master's /buy first (HubShops), then the
// player's line through lane R's SocialPlay (every player without rights)
void Hub::player_text(Session &s, const String &text) {
	const String line = text.strip_edges();
	const String word = line.get_slice(" ", 0).to_lower();
	UtilityFunctions::print("RETAIL_TEXT ", s.id, " ", word == "/owner" ? String("/owner") : text.substr(0, 120));
	// the replies to a typed command are white (send_chat) until it is done
	struct Replying {
		int64_t &slot, before;
		~Replying() { slot = before; }
	} replying{ replying_to, replying_to };
	if (line.begins_with("/")) replying_to = s.id;
	if (hub_shops && s.in_hub && s.run_key.empty()) {
		bool handled = false;
		const Array actions = hub_shops->text(hub_client(s), text, &handled);
		shop_actions(actions);
		if (handled) return;
	}
	ensure_social();
	if (social_tables.is_empty()) return;
	const auto client = rights_client(s);
	const String rest = line.contains(" ") ? line.substr(line.find(" ") + 1).strip_edges() : String();
	// /help is the original game's list for everyone (SocialPlay). The owner's,
	// admins' and semi-admins' lists, which /help showed until 2026-11-30,
	// are /adminhelp's; a player without rights is answered as for any
	// command of theirs
	if (word == "/adminhelp") {
		if (!rights.is_admin(client) && !rights.is_semi_admin(client) && !rights.is_owner(client))
			send_chat(s, "Unknown command '/adminhelp'. Type /help.", true);
		else
			for (const String &help : rights.help(client)) send_chat(s, help);
		return;
	}
	if (word == "/semiadmin") {
		const auto online = rights_online();
		std::vector<int64_t> located;
		for (const auto &p : online) located.push_back(p.id);
		command_actions(rights.semiadmin_command(client, rest, online, located));
		return;
	}
	if (word == "/announce" || word == "/broadcast") {
		command_actions(rights.announce_command(client, rest, rights_online()));
		return;
	}
	Dictionary ctx = social_ctx(&s);
	ctx["external_commands"] = true;
	const standalone::RetailPlay::Result result = standalone::RetailPlay::social_text(social_books, social_tables, ctx, line);
	if (!result.ok) {
		UtilityFunctions::print("RETAIL_TEXT_REFUSED ", s.id);
		return;
	}
	social_actions(result.actions);
}

// the faction registry (type 44) and roster (45): SocialPlay
void Hub::faction_message(Session &s, int64_t action, const String &name) {
	if (social_tables.is_empty()) return;
	const standalone::RetailPlay::Result result = standalone::RetailPlay::faction_request(social_books, social_tables, social_ctx(&s), action, name);
	if (result.ok) social_actions(result.actions);
}

// the faction and friend stores and the social tables, read once: at the
// first typed line, social tick or boss callout
void Hub::ensure_social() {
	if (social_loaded) return;
	social_loaded = true;
	load_social_stores();
	std::string error;
	social_tables = standalone::RetailPlay::load_social_tables(bs::compat::project_dir() + "/../native/standalone/data/social_tables.json", &error);
	if (!error.empty()) UtilityFunctions::print("RETAIL_SOCIAL_TABLES unavailable: ", String::bs_from_utf8(error));
}

// SocialPlay's ctx: who is online and where (social_play.h)
Dictionary Hub::social_ctx(Session *s) {
	Dictionary names, characters, maps, locations;
	Array online, located, stats_rows;
	for (Session *p : sessions_by_id()) {
		// online: every connected player, mid-trip too. USER-REPORTED
		// 2026-11-30: a friend's "is online" (and the faction's login line)
		// came again whenever they entered Eschaton; "it should only show
		// that message when they log in". A trip's loading phase dropped them
		// from online, so SocialTick forgot their name and re-announced it.
		if (p->phase != CLOSED) online.append(p->id);
		if (p->phase != PLAYING) continue;
		const String name = p->character.get("username", "");
		names[p->id] = name;
		located.append(p->id);
		characters[p->id] = p->character;
		String map = p->home_owner > 0 ? String("home") : String("eschaton");
		auto room = run_streams.find(p->run_key);
		if (!p->run_key.empty() && room != run_streams.end()) map = room->second.map_id + String("@") + room->second.role;
		maps[p->id] = map;
		// retail_game.gd locations: each player's room key (the hub's "eschaton")
		locations[p->id] = room_here(*p);
		stats_rows.append(Array::make(p->id, name.is_empty() ? String("Loading") : name, map));
	}
	return object({ { "id", s ? s->id : (int64_t)0 }, { "host_mode", false }, { "portal_keys", options.max_clients > 1 }, { "remote", false },
			{ "names", names }, { "online", online }, { "located", located }, { "characters", characters }, { "maps", maps },
			{ "downed", Dictionary() }, { "key_master_ready", false }, { "near_key_master", false }, { "stats_rows", stats_rows },
			{ "hidden", hidden_players }, { "remote_locations", Dictionary() }, { "version_lines", Array() }, { "locations", locations } });
}

// SocialPlay's actions: the server's sends retail_game.gd / retail_social.gd make
void Hub::social_actions(const Array &actions) {
	for (int64_t i = 0; i < actions.size(); ++i) {
		const Array a = actions[i];
		const String kind = a.is_empty() ? String() : String(a[0]);
		Session *to = a.size() >= 2 && a[1].get_type() == Variant::INT ? session_by_id(int64_t(a[1])) : nullptr;
		if (kind == "log") UtilityFunctions::print(a[1]);
		else if (kind == "chat" && to) send_chat(*to, a[2], a.size() > 3 && bool(a[3]));
		else if (kind == "entry" && to && to->phase == PLAYING) send_message(*to, 20, "Chat", a[2]);
		else if (kind == "roster" && to && to->phase == PLAYING) send_message(*to, 46, "FactionRosterResponse", a[2]);
		else if (kind == "links" && to && to->phase == PLAYING) send_message(*to, 43, "UserLinksMessage", a[2]);
		else if (kind == "player_chat" && to && to->phase == PLAYING && a.size() >= 4) {
			// StarBreakServer::send_player_chat: the speaker's name, its account
			Session *from = session_by_id(int64_t(a[2]));
			String name = "Player";
			if (from) {
				const String stored = from->character.get("username", "");
				name = !stored.is_empty() ? stored : (!from->account_name.is_empty() ? from->account_name : name);
			}
			send_message(*to, 20, "Chat", object({ { "username", name }, { "accountid", "barsteak-dev-" + String::num_int64(int64_t(a[2])) },
					{ "message", a[3] }, { "chattype", (int64_t)0 } }));
		} else if (kind == "run_command" && to) command_text(*to, a[2]);
		else if (kind == "owner" && to) command_actions(rights.owner_command(rights_client(*to), a[2], int64_t(now_ms())));
		else if (kind == "travel" && to && a.size() >= 3) command_travel(*to, a[2]);
		// RetailSocial._apply: the character's factionname (and a registration's
		// EC), a CreatePlayer where the map is safe (server.set_character). It
		// was dropped here: a faction's members never had it on their character
		else if (kind == "save_character" && to && a.size() >= 3) set_character(*to, a[2], a.size() > 3 && bool(a[3]));
		else if (kind == "save_factions") save_social_store(true);
		else if (kind == "save_friends") save_social_store(false);
		else if (kind == "show_score" && to) {
			// /score: retail_social.gd handle_text -> retail_game.gd
			// show_score(id, false): the ShowCharScore overlay (PlayRules)
			ensure_boss_tables();
			const standalone::RetailPlay::Result score = standalone::RetailPlay::show_score(to->character, boss_tables,
					object({ { "id", to->id }, { "fallen", false } }), [this](int64_t type) { return item_tier(type); });
			if (score.ok) death_actions(score.actions);
		} else if ((kind == "link" || kind == "unlink" || kind == "model_command") && to) {
			send_chat(*to, "That command is not available on this server yet.", true);
		} else UtilityFunctions::print("RETAIL_SOCIAL_ACTION ", kind);
	}
}

// retail_social.gd _load / RetailFriends: the stores beside the profiles
// folder (the hosted server's --profiles; none: memory only, as Godot's
// --no-persistence without them)
void Hub::load_social_stores() {
	if (factions_path.empty()) {
		UtilityFunctions::print("RETAIL_FACTIONS memory only: a restart forgets them");
		return;
	}
	auto read = [](const std::string &path) -> Variant {
		std::ifstream in(path, std::ios::binary);
		if (!in) return Variant();
		std::stringstream text;
		text << in.rdbuf();
		return JSON::parse_string(String::bs_from_utf8(text.str()));
	};
	social_books["factions"] = SocialPlay::load_factions(read(factions_path));
	social_books["friends"] = FriendBook::load_data(read(friends_path));
	UtilityFunctions::print("RETAIL_FACTIONS ", Dictionary(social_books["factions"]).size(), " from ", String::bs_from_utf8(factions_path));
}

// retail_social.gd _save (JSON, tabs, keys sorted) and RetailFriends::save
// (tabs, unsorted): a temporary file renamed over the store
void Hub::save_social_store(bool factions) {
	const std::string &path = factions ? factions_path : friends_path;
	if (path.empty()) return;
	const Dictionary data = factions ? SocialPlay::factions_data(social_books.get("factions", Dictionary()))
									 : FriendBook::store_data(social_books.get("friends", Dictionary()));
	const String text = JSON::stringify(data, "\t", factions);
	const std::string temporary = path + ".tmp";
	{
		std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
		if (!out) {
			UtilityFunctions::print("RETAIL_SOCIAL could not write ", String::bs_from_utf8(path));
			return;
		}
		const CharString bytes = text.utf8();
		out.write(bytes.get_data(), bytes.length());
	}
	std::rename(temporary.c_str(), path.c_str());
}

// retail_social.gd poll_announcement: the file's text (300 characters at
// most) to every player online as a BarSteak line (CHAT_ANNOUNCE 3), once;
// the file removed
void Hub::poll_announcement() {
	std::ifstream in(options.announce_file, std::ios::binary);
	if (!in) return;
	std::stringstream text;
	text << in.rdbuf();
	in.close();
	std::remove(options.announce_file.c_str());
	const String line = String::bs_from_utf8(text.str()).strip_edges().left(300);
	if (line.is_empty()) return;
	for (Session *p : sessions_by_id())
		if (p->phase == PLAYING)
			send_message(*p, 20, "Chat", object({ { "username", "BarSteak" }, { "message", line }, { "chattype", (int64_t)3 } }));
	UtilityFunctions::print("RETAIL_ANNOUNCE ", line);
}

// RetailSocial._process once a second (_name_check): SocialPlay.tick
void Hub::social_tick() {
	name_hues();
	ensure_social();
	if (social_tables.is_empty()) return;
	const standalone::RetailPlay::Result result = standalone::RetailPlay::social_tick(social_books, social_tables, social_ctx(nullptr));
	if (result.ok) social_actions(result.actions);
}

standalone::RightsClient Hub::rights_client(const Session &s) const {
	standalone::RightsClient out;
	out.id = s.id;
	out.name = s.character.get("username", "");
	out.save_key = s.save_key;
	out.account = s.account_name;
	out.address = s.ip.host;
	out.playing = s.phase == PLAYING;
	return out;
}

std::vector<standalone::RightsClient> Hub::rights_online() const {
	std::vector<standalone::RightsClient> online;
	for (const auto &entry : clients) {
		const Session &s = *entry.second;
		if (s.phase == CLOSED || s.phase == CONNECT) continue;
		if (s.in_hub || s.home_owner > 0 || !s.run_key.empty()) online.push_back(rights_client(s));
	}
	return online;
}

void Hub::name_hues() {
	const auto online = rights_online();
	PackedInt64Array placed;
	for (const auto &p : online) placed.append(p.id);
	auto send_hues = [&](const String &control, const String &value) {
		const PackedInt64Array due = rights.hue_due(control, value, placed, online);
		for (int64_t i = 0; i < due.size(); ++i)
			if (Session *p = session_by_id(due[i])) client_control(*p, control, value);
	};
	send_hues("ownerid", rights.owner_ids_value(online));
	send_hues("adminid", rights.admin_ids_value(online));
}

bool Hub::admit(Session &s) {
	std::vector<const standalone::IpSession *> others;
	for (const auto &entry : clients) others.push_back(&entry.second->ip);
	const auto verdict = ip_limit.admit(s.ip, others, now_ms());
	if (!verdict.log.is_empty()) UtilityFunctions::print(verdict.log);
	if (Session *old = session_by_id(verdict.replaces)) fail(*old, "Replaced by a rejoin from the same network");
	if (verdict.refusal.is_empty()) return true;
	++dropped;
	send_message(s, 2, "ErrorMessage", object({ { "description", verdict.refusal }, { "code", int64_t(12) } }));
	fail(s, "Refused: " + verdict.refusal);
	return false;
}

Dictionary Hub::room_record(Session &s) {
	auto home = homes.find(s.home_owner);
	if (home != homes.end()) return home->second.room->record();
	auto stream = run_streams.find(s.run_key);
	if (stream != run_streams.end()) return stream->second.with([](auto &room) { return room.record(); });
	return s.in_hub ? hub_record : Dictionary();
}

void Hub::command_text(Session &s, const String &text) {
	standalone::CommandContext ctx;
	ctx.denied.room_locked = locked_rooms.has(room_here(s));
	ctx.denied.factions = social_books.get("factions", Dictionary());
	ctx.denied.online = rights_online();
	ctx.portal_keys = options.max_clients > 1;
	ctx.in_room = !room_record(s).is_empty();
	ctx.placed = [this](int64_t id) {
		auto *p = session_by_id(id);
		return p && !room_record(*p).is_empty();
	};
	ctx.roles_for = [this](const String &base) -> Array {
		for (const auto &entry : run_instances)
			if (entry.second->map_id() == base) return entry.second->roles();
		if (!load_run_data()) return Array();
		std::string error;
		auto generated = standalone::RetailRun::open(base, options.seed, &error);
		return generated ? generated->roles() : Array();
	};
	ctx.player_quick = player_quick;
	ctx.server_quick = server_quick;
	ctx.character = s.character;
	ctx.hidden = hidden_players;
	for (Session *p : sessions_by_id()) {
		if (p->id != s.id && same_room(s, *p)) ctx.room_others.push_back(p->id);
		const String name = p->character.get("username", "");
		ctx.stats_rows.append(Array::make(p->id, name.is_empty() ? String("Loading") : name,
				room_record(*p).is_empty() ? String() : room_here(*p)));
	}
	const Dictionary result = standalone::HubCommands::run(rights, rights_client(s), text, ctx);
	command_actions(result.get("actions", Array()));
}

bool Hub::command_travel(Session &s, const String &destination) {
	if (destination == "eschaton" || destination == "lobby") {
		if (!s.in_hub) return_to_hub(s);
		return true;
	}
	if (destination == "home") return s.home_owner == s.id || enter_home(s);
	// _instance_for shares the mission's open instance, if any. Admin trips
	// use the same policy as a destination typed in the Godot hub.
	// A portal this trip opens shows in no hub gate: nobody reaches its
	// instance without a command, so it is marked and keeps no empty room
	// (close_empty_rooms; USER-STATED 2026-11-30: after "/map tl mid" and
	// leaving, "/map tl mid" again must not reach that same room)
	Dictionary opened;
	const Dictionary portals = portal_book.get("portals", Dictionary());
	const Array keys = portals.keys();
	for (int64_t i = 0; i < keys.size(); ++i) opened[keys[i]] = Dictionary(portals[keys[i]]).get("opened_at", Variant());
	command_trip = true;
	portal_press(s, Array::make(String("travel"), destination, String(), false));
	command_trip = false;
	const Dictionary now_portals = portal_book.get("portals", Dictionary());
	const Array now_keys = now_portals.keys();
	for (int64_t i = 0; i < now_keys.size(); ++i) {
		Dictionary portal = now_portals[now_keys[i]];
		if (opened.has(now_keys[i]) && opened[now_keys[i]] == portal.get("opened_at", Variant())) continue;
		portal["command"] = true;
		UtilityFunctions::print("RETAIL_PORTAL_COMMAND ", now_keys[i], " #", int64_t(portal.get("instance", (int64_t)0)), " by ", s.id,
				" (no hub gate shows it)");
	}
	return true;
}

bool Hub::teleport(Session &mover, Session &anchor, const Vector2 &at) {
	if (mover.phase != PLAYING || anchor.phase != PLAYING || !at.is_finite()) return false;
	if (anchor.home_owner > 0) return enter_home(mover, anchor.home_owner, at);
	auto current = run_streams.find(anchor.run_key);
	if (current == run_streams.end()) {
		if (!anchor.in_hub) return false;
		mover.hub_arrival = at;
		return_to_hub(mover);
		return mover.phase == LOADING_ART;
	}
	const RunStream &stream = current->second;
	return enter_run(mover, stream.map_id, stream.role, "default", PortalBook::instance_of(String::bs_from_utf8(anchor.run_key)), at);
}

void Hub::revive_all(Session &s) {
	const Dictionary record = room_record(s);
	if (record.is_empty()) {
		send_chat(s, "You are not in a room yet.");
		return;
	}
	ensure_boss_tables();
	const String key = room_here(s);
	const Dictionary death = death_hub();
	const bool shared = options.max_clients > 1;
	Dictionary revivable;
	for (Session *p : sessions_by_id())
		if (DeathPlay::can_revive_lost(death, p->id, shared)) revivable[p->id] = true;
	const Array fallen = RoomCalls::fallen(s.id, key, death["locations"], death["players"], revivable, death_downed);
	bool self_revived = false;
	if (death_downed.has(s.id) || revivable.has(s.id)) {
		const auto revive = standalone::RetailPlay::revive_command(death, boss_tables,
				object({ { "id", s.id }, { "portal_keys", shared }, { "text", "/revive" } }));
		self_revived = revive.ok && bool(revive.result);
		if (revive.ok) death_actions(revive.actions);
	}
	const Array spots = SpotsBeside::spots_beside(record, hub_client(s).feet, fallen.size());
	int64_t moved = 0;
	for (int64_t i = 0; i < std::min(fallen.size(), spots.size()); ++i) {
		Session *p = session_by_id(int64_t(fallen[i]));
		if (!p) continue;
		if (revivable.has(p->id)) {
			Dictionary character = p->character.duplicate(true);
			if (!ShellFate::revive_lost(character).booleanize()) continue;
			set_character(*p, character, false);
			p->downed = false;
			death_downed.erase(p->id);
		}
		String name = rights_client(s).name;
		send_chat(*p, (name.is_empty() ? String("An admin") : name) + " revived you and brought you to them.");
		if (teleport(*p, s, spots[i])) ++moved;
	}
	send_chat(s, RoomCalls::revive_answer(moved, self_revived));
}

int64_t Hub::kill_enemies(Session &s, const Dictionary &record) {
	auto found = run_streams.find(s.run_key);
	if (found == run_streams.end()) return 0;
	RunStream &stream = found->second;
	const Dictionary receivers = record.get("receivers", Dictionary());
	const Dictionary pools = record.get("damage_pools", Dictionary());
	const Array ids = receivers.keys();
	int64_t struck = 0;
	for (int64_t i = 0; i < ids.size(); ++i) {
		const Variant id = ids[i];
		const Dictionary receiver = receivers[id];
		if (String(receiver.get("kind", "")) == "dummy" || !bool(receiver.get("alive", true))) continue;
		const Dictionary props = receiver.get("props", Dictionary());
		const int64_t hp = props.get("hitpoints", receiver.get("hp", int64_t(0)));
		if (hp <= 0 || bool(props.get("invulnerable", false))) continue;
		const int64_t amount = pools.has(id) || int64_t(props.get("removetype", 1)) == 0 ? 1000000 : hp;
		stream.with([&](auto &room) { room.damage(int64_t(id), amount, 1000000 + s.id); });
		stream.mission_damage[s.id] = int64_t(stream.mission_damage.get(s.id, int64_t(0))) + amount;
		++struck;
	}
	if (struck > 0) stream.publish_now = true; // retail_game.gd: _kill_pending = true
	return struck;
}

void Hub::repeat_kills() {
	const uint64_t now = now_ms();
	if (now - kill_checked < 500) return;
	kill_checked = now;
	Dictionary locations;
	for (Session *p : sessions_by_id())
		if (p->phase == PLAYING) locations[p->id] = room_here(*p);
	for (auto &entry : run_streams) {
		Dictionary record = entry.second.with([](auto &room) { return room.record(); });
		if (!record.has("kill_by")) continue;
		const String key = String::bs_from_utf8(entry.first);
		const Array due = CommandRules::kill_repeat(record, key, locations, int64_t(now));
		if (due.size() < 2) continue;
		const String reason = due[1];
		if (reason.is_empty()) {
			if (Session *p = session_by_id(int64_t(due[0]))) kill_enemies(*p, record);
		} else {
			UtilityFunctions::print("RETAIL_KILL_END ", key, " ", reason);
			record.erase("kill_by");
			record.erase("kill_started");
		}
	}
}

void Hub::spawn_dispenser(Session &s) {
	const Dictionary record = room_record(s);
	if (record.is_empty()) {
		send_chat(s, "You are not in a room yet.", true);
		return;
	}
	const Dictionary targets = record.get("targets", Dictionary());
	const Vector2 feet = standalone::ToasterDispensers::spot(record, hub_client(s).feet, targets.values());
	if (!feet.is_finite()) {
		send_chat(s, "No clear floor near enough for a dispenser here.", true);
		return;
	}
	auto it = dispensers.try_emplace(room_here(s).bs_utf8(), s.home_owner > 0).first;
	it->second.spawn(feet);
	offer_dispensers();
	send_chat(s, "A Toaster dispenser is here for everyone in this room: a Spark that uses it becomes a Toaster (once each).");
}

void Hub::offer_dispensers() {
	for (auto &entry : dispensers) {
		std::vector<standalone::OfferClient> here;
		Dictionary record;
		for (Session *p : sessions_by_id()) {
			if (p->phase != PLAYING || room_here(*p).bs_utf8() != entry.first) continue;
			here.push_back({ p->id, int64_t(p->world_arrival), true, p->module_info });
			if (record.is_empty()) record = room_record(*p);
		}
		if (record.is_empty()) continue;
		Dictionary targets = record.get("targets", Dictionary());
		const Array ids = targets.keys();
		for (int64_t i = 0; i < ids.size(); ++i)
			if (Dictionary(targets[ids[i]]).has("toaster_dispenser")) targets.erase(ids[i]);
		targets.merge(entry.second.offer(here), true);
		record["targets"] = targets;
		const Array sends = entry.second.take_sends();
		for (int64_t i = 0; i < sends.size(); ++i) {
			const Array send_to = sends[i];
			if (Session *p = session_by_id(int64_t(send_to[0]))) send_message(*p, 12, "Delta", send_to[1]);
		}
	}
}

void Hub::close_room_commands(const String &key) {
	locked_rooms.erase(key);
	dispensers.erase(key.bs_utf8());
	placed_chests.erase(key.bs_utf8());
}

// /version, /build: admin_commands.gd's build_info.gd lines() -- the build's
// LABEL, Net.PROTOCOL_VERSION and the ready maps (the admin tables' export),
// the engine, the project folder. The standalone runs no Godot engine: that
// line names the C++ server instead (INFERRED wording).
static Array version_lines(const Dictionary &tables) {
	const String label = tables.get("build_label", "");
	if (label.is_empty()) return Array::make(String("BarSteak standalone"));
	const Array ready = Dictionary(tables.get("model", Dictionary())).get("ready_maps", Array());
	// ProjectSettings.globalize_path("res://"): the absolute folder, with its slash
	std::error_code error;
	const std::filesystem::path absolute = std::filesystem::absolute(bs::compat::project_dir(), error);
	String project = String::bs_from_utf8(error ? bs::compat::project_dir() : absolute.lexically_normal().generic_string());
	if (!project.ends_with("/")) project += "/";
	return Array::make("BarSteak " + label + " | network " + String::num_int64(int64_t(tables.get("protocol_version", int64_t(0)))) + " | " +
							   String::num_int64(ready.size()) + " additional maps",
			String("Godot: none (the standalone C++ server)"), "Project: " + project);
}

void Hub::model_command(Session &s, const String &text) {
	const auto stream = run_streams.find(s.run_key);
	const Dictionary record = room_record(s);
	const String key = room_here(s);
	const double now = Time::get_singleton()->get_unix_time_from_system();
	bool in_mission = stream != run_streams.end();
	String map = s.home_owner > 0 ? String("home") : String("eschaton");
	if (in_mission) {
		map = stream->second.map_id;
		if (map.ends_with("_run")) map += "@" + stream->second.role + "@" + stream->second.entry;
	}
	Dictionary ctx = object({ { "id", s.id }, { "admin", rights.is_admin(rights_client(s)) },
			{ "portal_keys", options.max_clients > 1 }, { "character", s.character }, { "live", get_player(s) },
			{ "names", admin_catalogue.get("names", Dictionary()) }, { "steps", admin_roll_steps },
			{ "clip_types", admin_catalogue.get("clips", Dictionary()) }, { "super_types", admin_catalogue.get("super", Dictionary()) },
			{ "feet", hub_client(s).feet }, { "death", death_hub() }, { "name_taken", Dictionary() },
			{ "netinfo", object({ { "clients", int64_t(by_fd.size()) }, { "wire_deltas", deltas }, { "map", key },
									{ "last_disconnect", String::bs_from_utf8(last_disconnect) } }) },
			{ "version_lines", version_lines(admin_tables) } });
	if (!record.is_empty())
		ctx["room"] = object({ { "key", key }, { "map", map }, { "in_mission", in_mission },
				{ "rapid", record.get("rapid", false) }, { "no_hit", record.get("no_hit", false) } });
	if (in_mission && stream->second.egy_boss) ctx["egy"] = true;
	if (hub_shops)
		ctx["depository"] = object({ { "counts", hub_shops->depository() }, { "until", hub_shops->sc_open_until() },
				{ "always_open", false }, { "shared", false }, { "now_s", now } });
	Array actions = AdminModel::run(admin_books, admin_tables, ctx, text);
	if (actions.size() == 1 && String(Array(actions[0])[0]) == "need_name") {
		const String name = Array(actions[0])[1];
		String taken = name_in_use(s.id, name);
		const String own = s.character.get("username", "");
		if (taken.is_empty() && name.to_lower() != own.to_lower() &&
				!String(SocialRoute::faction_of(name, social_books.get("factions", Dictionary()))).is_empty()) taken = "a faction member has it";
		ctx["name_taken"] = object({ { name, taken } });
		actions = AdminModel::run(admin_books, admin_tables, ctx, text);
	}
	model_actions(s, actions);
}

void Hub::model_actions(Session &s, const Array &actions) {
	for (int64_t i = 0; i < actions.size() && s.phase != CLOSED; ++i) {
		const Array a = actions[i];
		const String kind = a[0];
		if (kind == "control") client_control(s, a[2], a[3]);
		else if (kind == "note_loot") loot_book.note(s.id, room_here(s), a[2], int64_t(a[3]));
		else if (kind == "spawn_chest") {
			if (spawn_chest(s, a[2], a[3])) continue;
			send_chat(s, a[4], true);
			return;
		} else if (kind == "opensc" && hub_shops) {
			shop_actions(hub_shops->fill_all(Time::get_singleton()->get_unix_time_from_system(), int64_t(now_ms())));
		} else if (kind == "closesc" && hub_shops) {
			hub_shops->set_depository(hub_shops->depository(), double(a[2]));
		} else if (kind == "room_setting") {
			set_room_mode(s, a[2], bool(a[3]));
		} else if (kind == "egy_command") {
			auto stream = run_streams.find(s.run_key);
			if (stream != run_streams.end() && stream->second.egy_boss)
				for (const String &line : stream->second.egy_boss->turret_command(a[3])) send_chat(s, line);
		} else if (kind == "model_command") {
			const String text = a[2];
			const PackedStringArray words = text.strip_edges().split(" ", false);
			const String slot = words.size() > 2 ? words[2] : String();
			Array descriptions;
			for (const auto &payload : items) descriptions.append(fullrun::strip(codec->decode("ItemDescription", payload)));
			const auto lines = ExtraShells::catalogue_item_lines(descriptions, slot);
			if (lines.is_empty()) send_chat(s, "Usage: /toaster items [main|second|special|mobility|body|implant|hats]", true);
			for (const String &line : lines) send_chat(s, line);
		} else if (kind == "chat" || kind == "delta" || kind == "save_character" || kind == "save_now" || kind == "log") {
			command_actions(Array::make(a));
		} else death_actions(Array::make(a));
	}
}

bool Hub::spawn_chest(Session &s, const Array &contents, const String &preset) {
	const Dictionary record = room_record(s);
	if (record.is_empty()) return false;
	if (!standalone::RunChests::data_loaded()) {
		std::string error;
		const String path = String::bs_from_utf8(bs::compat::project_dir()) + "/../native/standalone/data/run_chests.json";
		if (!standalone::RunChests::load_data(path, &error)) return false;
		standalone::RunChests::set_catalogue(admin_catalogue);
	}
	auto room = run_streams.find(s.run_key);
	const Dictionary terrain = room == run_streams.end() ? record :
			room->second.with([](auto &world) { return world.store(); });
	const Vector2 where = standalone::RunChests::find_floor(terrain, hub_client(s).feet);
	if (!where.is_finite()) return false;
	const String key = room_here(s);
	auto &chests = room == run_streams.end() ? placed_chests[key.bs_utf8()] : room->second.chests;
	if (!chests) chests = std::make_unique<standalone::RunChests>(key, String());
	const Dictionary kit = preset == "perf" ? AdminModel::perf_chest_items(admin_tables, admin_catalogue, admin_roll_steps) : Dictionary();
	chests->place(where, contents, kit);
	return true;
}

standalone::ChestClient Hub::chest_client(const Session &s) const {
	standalone::ChestClient out;
	out.id = s.id;
	out.account = s.account_name;
	const Dictionary props = s.character.get("charprops", Dictionary());
	out.mark = std::max<int64_t>(1, ExtraShells::mark(props));
	out.shell_type = props.get("type", int64_t(0));
	return out;
}

void Hub::frame_placed_chests() {
	for (auto it = placed_chests.begin(); it != placed_chests.end();) {
		for (Session *p : sessions_by_id()) {
			if (p->phase != PLAYING || room_here(*p).bs_utf8() != it->first) continue;
			it->second->frame(room_record(*p), world_dt());
			break;
		}
		if (it->second->chest_count() == 0) it = placed_chests.erase(it);
		else ++it;
	}
}

void Hub::publish_placed_chests(const String &key, Dictionary objects) {
	auto found = placed_chests.find(key.bs_utf8());
	if (found == placed_chests.end()) return;
	auto &chests = *found->second;
	std::vector<standalone::ChestClient> here;
	for (Session *p : sessions_by_id())
		if (p->phase == PLAYING && room_here(*p) == key) here.push_back(chest_client(*p));
	chests.offer(here);
	objects.merge(chests.rows(), true);
	send_chest_loot(chests, key);
}

// Eschaton's permanent perf chest (retail_game.gd _offer_perf_chest;
// USER-REQUESTED 2026-11-09: "can u just make it so that there's permnantly a
// perf chest in ecschaotn so players can always get a perf shell wehenver").
// USER-REPORTED 2026-11-30 on the standalone: "the perf chest no longer spawns
// in eschaton" (never ported; only /spawn chest perf was). Each player playing
// in the hub gets their own chest once per visit -- the client's own Chest, one
// multi-item CreateLoot as a boss chest is sent -- holding the perf kit for the
// shell they wear (AdminModel::perf_chest_items, as /spawn chest perf). The next
// one comes when they leave the hub and come back (USER-REPORTED 2026-11-10:
// "only when u leaeve and come back in the room"). Sent only once the server has
// their own character (_perf_chest_ready): their account name reported, or
// PERF_CHEST_NAME_WAIT_MS of this visit without one. A kit is split evenly over
// chests of at most 30 items, side by side leftwards from (1160, 2000), 30 px
// apart (perf_chest.gd AT, PERF_CHEST_MAX_ITEMS, PERF_CHEST_STEP_PX).
void Hub::offer_perf_chests() {
	constexpr double NAME_WAIT_MS = 5000.0;
	constexpr int64_t MAX_ITEMS = 30;
	constexpr double STEP_PX = 30.0;
	const Vector2 spot(1160.0, 2000.0);
	const double now = double(now_ms());
	std::vector<Session *> ready;
	std::set<int64_t> live;
	for (Session *p : sessions_by_id()) {
		live.insert(p->id);
		if (!p->in_hub || p->home_owner > 0 || p->phase != PLAYING) continue;
		// this visit's: sent on an earlier visit (or never) is not sent now
		const int64_t visit = int64_t(p->arrivals);
		auto sent = perf_chest_sent.find(p->id);
		if (sent != perf_chest_sent.end() && sent->second == visit) continue;
		if (get_player(*p).is_empty()) continue;
		if (p->account_name.is_empty()) {
			auto waiting = perf_chest_wait.find(p->id);
			if (waiting == perf_chest_wait.end() || waiting->second.first != visit) {
				perf_chest_wait[p->id] = { visit, now };
				continue;
			}
			if (now - waiting->second.second < NAME_WAIT_MS) continue;
		}
		ready.push_back(p);
	}
	// clients gone from the server
	for (auto it = perf_chest_sent.begin(); it != perf_chest_sent.end();) it = live.count(it->first) ? std::next(it) : perf_chest_sent.erase(it);
	for (auto it = perf_chest_wait.begin(); it != perf_chest_wait.end();) it = live.count(it->first) ? std::next(it) : perf_chest_wait.erase(it);
	if (ready.empty()) return;
	if (!standalone::RunChests::data_loaded()) {
		std::string error;
		const String path = String::bs_from_utf8(bs::compat::project_dir()) + "/../native/standalone/data/run_chests.json";
		if (!standalone::RunChests::load_data(path, &error)) return;
		standalone::RunChests::set_catalogue(admin_catalogue);
	}
	const standalone::RunChests items_of("eschaton", String());
	const Dictionary kit = AdminModel::perf_chest_items(admin_tables, admin_catalogue, admin_roll_steps);
	Array sends;
	for (Session *p : ready) {
		perf_chest_sent[p->id] = int64_t(p->arrivals);
		perf_chest_wait.erase(p->id);
		const standalone::ChestClient client = chest_client(*p);
		const Array own = Array(kit.get(client.shell_type, kit.get(int64_t(0), Array()))).duplicate();
		const Array items = items_of.client_items(client.mark, own);
		if (items.is_empty()) continue;
		const int64_t count = std::max<int64_t>(1, (items.size() + MAX_ITEMS - 1) / MAX_ITEMS);
		const int64_t per = (items.size() + count - 1) / count;
		for (int64_t c = 0; c < count; ++c) {
			const Vector2 at = spot - Vector2(float(STEP_PX * double(c)), 0.0f);
			const Array part = items.slice(c * per, std::min<int64_t>((c + 1) * per, items.size()));
			if (part.is_empty()) continue;
			const Dictionary delta = object({ { "createloot", object({ { "props", object({ { "xmp", int64_t(UtilityFunctions::roundi(double(at.x) * 512.0)) }, { "ymp", int64_t(UtilityFunctions::roundi(double(at.y) * 512.0)) } }) },
					{ "itemprops", part } }) } });
			send_message(*p, 12, "Delta", delta);
			sends.append(Array::make(p->id, delta));
		}
		UtilityFunctions::print("RETAIL_PERF_CHEST ", p->id, " shell=", client.shell_type, " items=", items.size(), " chests=", count);
	}
	loot_book.note_sends("eschaton", sends);
}

void Hub::set_room_mode(Session &s, const String &mode, bool on) {
	Dictionary record = room_record(s);
	if (record.is_empty()) return;
	record[mode] = on;
	if (mode != "no_hit") return;
	for (Session *p : sessions_by_id()) {
		if (p->phase != PLAYING || !same_room(s, *p)) continue;
		p->client_no_hit = on;
		client_control(*p, "nohit", on ? "1" : "0");
	}
}

void Hub::exit_run(Session &s) {
	if (!s.run_key.empty() && bool(room_record(s).get("rapid", false))) rapid_restarts.insert(s.run_key);
	else return_to_hub(s);
}

void Hub::process_rapid_restarts() {
	const auto restarts = std::move(rapid_restarts);
	rapid_restarts.clear();
	for (const std::string &key : restarts) {
		auto old = run_streams.find(key);
		if (old == run_streams.end()) continue;
		const Dictionary record = old->second.with([](auto &room) { return room.record(); });
		if (!bool(record.get("rapid", false))) continue;
		std::vector<Session *> members;
		bool loading = false;
		for (Session *p : sessions_by_id()) {
			if (p->run_key != key) continue;
			if (p->phase == PLAYING) members.push_back(p);
			else loading = true;
		}
		if (loading) {
			rapid_restarts.insert(key);
			continue;
		}
		if (members.empty()) continue;
		Dictionary modes = object({ { "rapid", true }, { "no_hit", record.get("no_hit", false) },
				{ "rapid_turrets", record.get("rapid_turrets", Dictionary()) } });
		if (record.has("kill_by")) {
			modes["kill_by"] = record["kill_by"];
			modes["kill_started"] = record["kill_started"];
		}
		RunStream stream = std::move(old->second);
		// A restored stream must bind the callback to its new map entry.
		if (auto *fight = stream.egy_room()) fight->shield_at_end = {};
		run_streams.erase(old);
		if (stream.room) stream.room->run_instance()->restart_room(stream.role);
		const int64_t instance = PortalBook::instance_of(String::bs_from_utf8(key));
		for (Session *p : members) {
			if (p->phase != PLAYING) continue;
			if (enter_run(*p, stream.map_id, stream.role, stream.entry, instance, {}, modes)) {
				loot_book.forget(p->id);
				p->refill = true;
			} else send_chat(*p, "This room could not restart.", true);
		}
		if (!run_streams.count(key)) run_streams.emplace(key, std::move(stream));
	}
}

void Hub::command_actions(const Array &actions) {
	for (int64_t i = 0; i < actions.size(); ++i) {
		const Array a = actions[i];
		if (a.is_empty()) continue;
		const String kind = a[0];
		if (kind == "log") {
			UtilityFunctions::print(a[1]);
			continue;
		}
		if (kind == "server_quick") {
			server_quick = bool(a[1]);
			continue;
		}
		Session *p = session_by_id(int64_t(a[1]));
		if (!p) continue;
		if (kind == "chat") send_chat(*p, a[2], bool(a[3]));
		else if (kind == "announce") send_message(*p, 20, "Chat", object({ { "username", "BarSteak" }, { "message", a[2] }, { "chattype", int64_t(3) } }));
		else if (kind == "travel") {
			if (!command_travel(*p, a[2])) send_chat(*p, "That room is not on this server yet.", true);
		} else if (kind == "hidden") {
			if (bool(a[2])) hidden_players[p->id] = true;
			else hidden_players.erase(p->id);
		} else if (kind == "room_lock") {
			const String key = room_here(*p);
			if (bool(a[2])) locked_rooms[key] = true;
			else locked_rooms.erase(key);
		} else if (kind == "player_quick") player_quick[p->id] = a[2];
		else if (kind == "save_character") set_character(*p, a[2], bool(a[3]));
		else if (kind == "save_now") save_profile(*p);
		else if (kind == "delta") send_message(*p, 12, "Delta", a[2]);
		else if (kind == "teleport") {
			Session *anchor = session_by_id(int64_t(a[2]));
			bool moved = false;
			if (anchor) {
				const Array spots = SpotsBeside::spots_beside(room_record(*anchor), hub_client(*anchor).feet, 1);
				if (!spots.is_empty()) moved = teleport(*p, *anchor, spots[0]);
			}
			if (!moved)
				if (Session *caller = session_by_id(int64_t(a[4]))) send_chat(*caller, a[3], true);
		} else if (kind == "tpall") {
			Array online;
			Dictionary placed;
			for (const auto &client : rights_online()) {
				online.append(client.id);
				placed[client.id] = true;
			}
			const Array movers = RoomCalls::tpall_movers(p->id, online, placed, Dictionary());
			send_chat(*p, RoomCalls::tpall_line(movers.size()));
			const Array spots = SpotsBeside::spots_beside(room_record(*p), hub_client(*p).feet, movers.size());
			for (int64_t j = 0; j < std::min(movers.size(), spots.size()); ++j)
				if (Session *mover = session_by_id(int64_t(movers[j]))) {
					send_chat(*mover, rights_client(*p).name + " brought you to them.");
					teleport(*mover, *p, spots[j]);
				}
		} else if (kind == "revive_all") revive_all(*p);
		else if (kind == "kill") {
			Dictionary record = room_record(*p);
			const bool off = bool(a[2]);
			if (record.is_empty()) send_chat(*p, "Nothing here to kill.");
			else if (off) {
				const bool stopped = record.erase("kill_by");
				record.erase("kill_started");
				send_chat(*p, stopped ? "/kill stopped." : "/kill is not running here.");
			} else {
				const int64_t struck = kill_enemies(*p, record);
				const bool keep = !p->run_key.empty() && !record.has("boss_defeated_at");
				if (keep) {
					record["kill_by"] = p->id;
					record["kill_started"] = int64_t(now_ms());
				}
				send_chat(*p, CommandRules::kill_line(struck, keep));
			}
		} else if (kind == "scboss") {
			auto stream = run_streams.find(p->run_key);
			if (stream == run_streams.end() || !stream->second.room || !stream->second.room->sc_boss_fight()) {
				send_chat(*p, "/scboss works in the Star Cathedral run's boss room once its fight has begun.");
			} else {
				auto &room = *stream->second.room;
				const Variant answer = CommandRules::scboss(room.runtime_status(), a[2], "/scboss [fight|halves|orbit|stage <1-5>|final|next]");
				if (answer.get_type() == Variant::ARRAY && Array(answer).size() >= 3) {
					const Array plan = answer;
					const String target = plan[1];
					if (!target.is_empty()) room.admin_skip(target);
					send_chat(*p, plan[0]);
				}
			}
		} else if (kind == "spawn_toaster") spawn_dispenser(*p);
		else if (kind == "command_model") model_command(*p, a[2]);
	}
}

// retail_game.gd _announce_portal_open (PortalAnnounce, removed with the
// GDExtension build; USER-REPORTED 2026-11-30: "the server no longer sends a
// message whenever a map is opened", 5390704e6's inline copy folded in
// here): a new opening's line,
// MEASURED (27 live lines): "<name> has opened a portal to the <zone>", no
// full stop and no faction, CHAT_ANNOUNCE with no name, to everyone online;
// <zone> the client's own zone name, Elite included; "A New Spark" for a
// player with no name (INFERRED). None for the Star Cathedral (its own line)
// or a join; a faction-key portal's to that faction's members only (ours).
// A command's trip (/map) is announced too (tools/quick_fixes_check.py).
void Hub::announce_portal_open(Session &s, const Array &action) {
	if (action.size() < 4) return;
	const String mission = action[1];
	const String destination = action[2];
	const Dictionary portal = action[3].get_type() == Variant::DICTIONARY ? Dictionary(action[3]) : Dictionary();
	const String base = mission.get_slice("@", 0).get_slice("#", 0);
	if (base.is_empty() || base == "sc" || base == "sc_run" || base == "sc_boss_elite" || base == "esc_run") return;
	const bool derelict = DerelictPortal::is_mission(mission);
	if (derelict && !DerelictPortal::announced()) return;
	ensure_boss_tables();
	String zone;
	if (derelict) zone = DerelictPortal::zone_name();
	else {
		const String key = MissionScoreNative::mission_key(destination, boss_tables.get("map_mission", Dictionary()));
		const Dictionary missions = boss_tables.get("score_missions", Dictionary());
		const Array row = missions.get(key, Array());
		if (!row.is_empty()) zone = String(row[0]);
	}
	if (zone.strip_edges().is_empty()) {
		UtilityFunctions::print("RETAIL_PORTAL_ANNOUNCED ", mission, " none: no zone name for ", destination);
		return;
	}
	String who = String(s.character.get("username", "")).strip_edges();
	if (FriendBook::default_player_name(who)) who = "A New Spark";
	const String text = who + " has opened a portal to the " + zone.strip_edges();
	const String locked = portal.get("faction", "");
	Array to;
	for (Session *p : sessions_by_id()) {
		if (p->phase != PLAYING) continue;
		if (!locked.is_empty() && !KeyMaster::may_enter(locked, faction_name(*p))) continue;
		send_message(*p, 20, "Chat", object({ { "message", text }, { "chattype", (int64_t)3 } }));
		to.append(p->id);
	}
	UtilityFunctions::print("RETAIL_PORTAL_ANNOUNCED ", mission, " #", int64_t(portal.get("instance", (int64_t)0)), " to=", to, " : ", text);
}

// retail_game.gd _faction_name: the faction the player belongs to, its
// display name, or "" (social._faction_of over the player's name, the social
// store's factions; loaded by the first social tick, within a second of start)
String Hub::faction_name(const Session &s) const {
	const Dictionary factions = social_books.get("factions", Dictionary());
	const Variant key = SocialRoute::faction_of(String(s.character.get("username", "")), factions);
	if (key.get_type() != Variant::STRING || String(key).is_empty() || !factions.has(key)) return String();
	return String(Dictionary(factions[key]).get("name", ""));
}

// A client as retail_game.gd's shop handlers read it (HubShops::HubClient)
standalone::HubClient Hub::hub_client(Session &s) {
	standalone::HubClient client;
	client.id = s.id;
	client.character = s.character;
	client.account = s.account_name;
	// _faction_name (USER-REPORTED 2026-11-29: "Key master is also broken. He
	// thinks I'm not in a faction even though I am": it was never filled in)
	client.faction = faction_name(s);
	client.module_info = s.module_info;
	client.in_eschaton = s.in_hub && s.run_key.empty() && s.phase == PLAYING;
	const Vector2 feet = s.pose_box.position + Vector2(s.pose_box.size.x * real_t(0.5), s.pose_box.size.y);
	client.feet = feet;
	client.has_proxy = s.pose_box.has_area();
	client.proxy_feet = feet;
	client.proxy_size = s.pose_box.size;
	return client;
}

// retail_game.gd _press_dispatch_script for a stand, a pillar or the key
// master: lane IP's HubShops::press, its actions carried out
void Hub::shop_press(Session &s, int64_t oid) {
	standalone::HubClient client = hub_client(s);
	// StarBreakServer.take_key_drop for the pillar's zone: the keyuse report
	// within KEY_PAID_MS (HubShops asks it as key_paid), taken by this press
	// (retail_game.gd _retail_deposit: that zone's drop only, and only once)
	const uint64_t at = now_ms();
	const Array pillars = hub_constants.get("pillars", Array());
	for (int64_t i = 0; i < pillars.size(); ++i) {
		const Array pillar = pillars[i];
		if (hub_shops->pillar_target(int64_t(pillar[0])) != oid) continue;
		const int64_t zone = pillar[1];
		if (s.key_drops.has(zone)) {
			client.key_paid = int64_t(at) - int64_t(s.key_drops[zone]) <= 3000;
			s.key_drops.erase(zone);
		}
	}
	Array eschaton;
	for (Session *p : sessions_by_id())
		if (p->in_hub && p->run_key.empty() && p->phase == PLAYING) eschaton.append(p->id);
	const Array actions = hub_shops->press(client, oid, eschaton, hub_rng, double(Time::get_singleton()->get_unix_time_from_system()), int64_t(at));
	UtilityFunctions::print("RETAIL_SHOP_PRESS ", s.id, " ", oid, " actions=", actions.size());
	shop_actions(actions);
}

// HubShops' actions: the server's calls retail_game.gd makes for them
void Hub::shop_actions(const Array &actions) {
	for (int64_t i = 0; i < actions.size(); ++i) {
		const Array action = actions[i];
		const String kind = action.is_empty() ? String() : String(action[0]);
		Session *to = nullptr;
		if (action.size() >= 2 && kind != "event")
			for (auto &entry : clients)
				if (entry.second->id == int64_t(action[1]) && entry.second->phase != CLOSED) to = entry.second.get();
		if (kind == "character" && to != nullptr) set_character(*to, action[2], action.size() > 3 && bool(action[3]));
		else if (kind == "save" && to != nullptr) save_profile(*to);
		else if (kind == "chat" && to != nullptr) send_chat(*to, action[2], action.size() > 3 && bool(action[3]));
		else if (kind == "chat_entry" && to != nullptr && to->phase == PLAYING) send_message(*to, 20, "Chat", action[2]);
		else if (kind == "delta" && to != nullptr && to->phase == PLAYING) send_message(*to, 12, "Delta", action[2]);
		else if (kind == "control" && to != nullptr) client_control(*to, action[2], action[3]);
		else if (kind == "home" && to != nullptr) {
			const int64_t station = action[2];
			to->downed = false;
			death_downed.erase(to->id);
			auto home = homes.find(to->home_owner);
			if (home == homes.end()) continue;
			if (to->home_owner == to->id) home->second.room->sync(to->character, to->module_info);
			if (station == -2) home->second.room->toaster_used(int64_t(now_ms()));
			else if (station >= 0) home->second.room->station_used(station);
		} else if (kind == "event" && action.size() >= 2) {
			cathedral_event(action[1], action.size() > 2 ? int64_t(action[2]) : int64_t(0));
		} else UtilityFunctions::print("RETAIL_SHOP_ACTION ", kind, action.size() > 1 ? String(" ") + String(action[1]) : String());
	}
}

// The play loop's run-room actions on the stream's room: a kernel room's kill
// first through RunLoot's kill plan (its drop roll; a boss's fall a note for
// the chest), then the room's own damage/destroyed/interact
void Hub::apply_room_actions(RunStream &stream, const Array &actions) {
	if (stream.loot && stream.room) {
		for (int64_t i = 0; i < actions.size(); ++i) {
			const Array a = actions[i];
			if (a.size() < 3 || String(a[0]) != "destroyed") continue;
			const Dictionary fall = stream.loot->kill(stream.room->store(), int64_t(a[1]), int64_t(a[2]), hub_rng);
			if (!fall.is_empty() && stream.chests) stream.chests->note(fall);
		}
	}
	stream.with([&](auto &room) { apply_play(room, actions); });
}

// The room's pickups at a publication (RunLoot.offer: each to every player in
// the room, one-item CreateLoot), noted as loot spots (LootBook)
void Hub::run_loot_send(RunStream &stream, const std::string &key) {
	if (!stream.loot) return;
	const Array sends = stream.loot->take_sends();
	if (sends.is_empty()) return;
	loot_book.note_sends(String::bs_from_utf8(key), sends);
	for (int64_t i = 0; i < sends.size(); ++i) {
		const Array send_to = sends[i];
		for (auto &entry : clients)
			if (entry.second->id == int64_t(send_to[0]) && entry.second->phase == PLAYING) send_message(*entry.second, 12, "Delta", send_to[1]);
	}
}

// retail_game.gd _boss_defeated for a run room's win (lane R's
// RetailPlay::boss_defeated): the shells' scores, the callout and its keys
// (the room's chest's), the instance's portals closed, each win's score
void Hub::ensure_boss_tables() {
	if (boss_tables_loaded) return;
	boss_tables_loaded = true;
	std::string error;
	boss_tables = standalone::RetailPlay::load_boss_tables(bs::compat::project_dir() + "/../native/standalone/data/boss_tables.json", &error);
	if (!error.empty()) UtilityFunctions::print("RETAIL_BOSS_TABLES unavailable: ", String::bs_from_utf8(error));
}

// server.item_description(type).tier: the login catalogue's ItemDescription
int64_t Hub::item_tier(int64_t type) {
	if (item_tiers.empty()) {
		for (const PackedByteArray &payload : items) {
			const Dictionary d = codec->decode("ItemDescription", payload);
			if (!codec->get_error().is_empty()) {
				codec->reset();
				continue;
			}
			item_tiers[int64_t(d.get("type_", (int64_t)0))] = int64_t(d.get("tier_", (int64_t)0));
		}
		if (item_tiers.empty()) item_tiers[-1] = 0;
	}
	auto found = item_tiers.find(type);
	return found == item_tiers.end() ? 0 : found->second;
}

// lane R's death book (r38-death-hub-wiring.md): locations, characters and
// the stand-ins from the sessions; downed kept; homing and the portals the
// hub's own (the same Dictionaries)
Dictionary Hub::death_hub() {
	Dictionary locations, characters, players;
	for (Session *p : sessions_by_id()) {
		if (p->phase != PLAYING && p->phase != LOADING_ART && p->phase != CREATING_WORLD) continue;
		locations[p->id] = room_here(*p);
		characters[p->id] = p->character;
		const Dictionary state = get_player(*p);
		const Vector2 size = Vector2(real_t(double(state.get("wmp_", int64_t(7680)))), real_t(double(state.get("hmp_", int64_t(17920))))) / 512.0;
		const Vector2 feet = Vector2(real_t(double(state.get("xmp_", int64_t(0)))), real_t(double(state.get("ymp_", int64_t(0))))) / 512.0 +
				Vector2(size.x * 0.5f, size.y);
		players[p->id] = object({ { "max_health", int64_t(state.get("maxhitpoints_", int64_t(150))) }, { "feet", feet }, { "size", size },
				{ "downed", p->downed } });
	}
	if (!portal_book.has("portals")) portal_book["portals"] = Dictionary();
	return object({ { "locations", locations }, { "characters", characters }, { "downed", death_downed }, { "homing", homing },
			{ "portals", portal_book["portals"] }, { "bots", Dictionary() }, { "players", players } });
}

// DeathPlay's actions, as r38-death-hub-wiring.md lists them
void Hub::death_actions(const Array &actions) {
	for (int64_t i = 0; i < actions.size(); ++i) {
		const Array a = actions[i];
		const String kind = a.is_empty() ? String() : String(a[0]);
		Session *to = nullptr;
		if (a.size() >= 2 && kind != "log" && kind != "rapid_restart")
			for (auto &entry : clients)
				if (entry.second->id == int64_t(a[1]) && entry.second->phase != CLOSED) to = entry.second.get();
		if (kind == "log") UtilityFunctions::print(a[1]);
		else if (kind == "rapid_restart") rapid_restarts.insert(String(a[1]).bs_utf8());
		else if (kind == "char_score" && to && to->phase == PLAYING && a.size() >= 3) send_message(*to, 35, "ShowCharScore", a[2]);
		else if (kind == "save_character" && to && a.size() >= 3) set_character(*to, a[2], a.size() > 3 && bool(a[3]));
		else if (kind == "save_now" && to) save_profile(*to);
		else if (kind == "chat" && to && a.size() >= 3) send_chat(*to, a[2], a.size() > 3 && bool(a[3]));
		else if (kind == "downed" && to && a.size() >= 3) to->downed = bool(a[2]);
		else if (kind == "travel" && to) {
			// _party_fell: back to Eschaton (the trip's own death part first)
			if (!to->run_key.empty() || to->home_owner > 0) return_to_hub(*to);
		} else UtilityFunctions::print("RETAIL_DEATH_ACTION ", kind, " (not on the standalone)");
	}
}

// retail_game.gd _player_died (StarBreakServer's player_died, type 134)
void Hub::player_died(Session &s) {
	ensure_boss_tables();
	String map = "eschaton";
	if (s.home_owner > 0) map = "home";
	else if (!s.run_key.empty()) {
		auto stream = run_streams.find(s.run_key);
		if (stream != run_streams.end()) {
			map = stream->second.map_id;
			if (map.ends_with("_run")) map += "@" + stream->second.role + "@" + stream->second.entry;
		}
	}
	// Room.in_mission(): every run or mission room; not Eschaton or a Home
	const bool in_mission = s.home_owner == 0 && !s.run_key.empty();
	const Dictionary ctx = object({ { "id", s.id }, { "map", map }, { "rapid", room_record(s).get("rapid", false) }, { "in_mission", in_mission },
			{ "portal_keys", options.max_clients > 1 }, { "host_mode", false } });
	const standalone::RetailPlay::Death d =
			standalone::RetailPlay::died(death_hub(), boss_tables, ctx, [this](int64_t type) { return item_tier(type); });
	if (!d.ok) {
		UtilityFunctions::print("RETAIL_DEATH_REFUSED ", s.id, " not of DeathPlay's shapes");
		return;
	}
	death_actions(d.actions);
}

// the death's part of a trip (_travel), before the new room's CreateWorld
void Hub::death_arrival(Session &s, const String &key) {
	const standalone::RetailPlay::Death d =
			standalone::RetailPlay::arrival(death_hub(), object({ { "id", s.id }, { "key", key }, { "portal_keys", options.max_clients > 1 } }));
	if (d.ok) death_actions(d.actions);
}

void Hub::boss_win(RunStream &stream, const std::string &key, const Dictionary &note) {
	{
		ensure_boss_tables();
	}
	if (boss_tables.is_empty()) return;
	ensure_social();
	const String room_key = String::bs_from_utf8(key);
	Dictionary locations, tallies, characters, names;
	for (Session *p : sessions_by_id()) {
		if (p->phase != PLAYING) continue;
		const String at = p->run_key.empty() ? String("eschaton") : String::bs_from_utf8(p->run_key);
		locations[p->id] = at;
		tallies[at] = at;
		characters[p->id] = p->character;
		names[p->id] = p->character.get("username", "");
	}
	if (!portal_book.has("portals")) portal_book["portals"] = Dictionary();
	const Dictionary record = stream.with([](auto &room) { return room.record(); });
	Dictionary hub = object({ { "mission_damage", stream.mission_damage }, { "portals", portal_book["portals"] }, { "room", record } });
	String map = stream.map_id;
	if (map.ends_with("_run")) map += "@" + stream.role + "@" + stream.entry;
	const Dictionary ctx = object({ { "map_id", map }, { "mission_name", String(note.get("mission_name", "")) },
			{ "key", room_key }, { "now", int64_t(now_ms()) }, { "locations", locations }, { "tallies", tallies }, { "hidden", Dictionary() },
			{ "bots", Dictionary() }, { "downed", Dictionary() }, { "characters", characters }, { "names", names },
			// the callout's "<name> of <faction>" (MEASURED, CALLOUT_TRACKER.md); an
			// empty table here left every faction off (USER-REPORTED 2026-11-30:
			// "my callout didnt show my faction name")
			{ "factions", social_books.get("factions", Dictionary()) },
			{ "remote_locations", Dictionary() }, { "host_mode", false }, { "rapid", record.get("rapid", false) }, { "gates_on", !gates.is_null() },
			{ "callout_roll", hub_rng->randf() }, { "key_seed", int64_t(hub_rng->randi()) } });
	const standalone::RetailPlay::Result result = standalone::RetailPlay::boss_defeated(hub, boss_tables, ctx);
	UtilityFunctions::print("RETAIL_BOSS_DEFEATED ", stream.map_id, "@", stream.role, " ", room_key, result.ok ? "" : " (not of its shapes)");
	for (int64_t i = 0; i < result.actions.size(); ++i) {
		const Array a = result.actions[i];
		const String kind = a.is_empty() ? String() : String(a[0]);
		Session *to = nullptr;
		if (a.size() >= 2 && (kind == "control" || kind == "save_character" || kind == "delta" || kind == "save_now" || kind == "chat" ||
									 kind == "entry" || kind == "zone_complete"))
			for (auto &entry : clients)
				if (entry.second->id == int64_t(a[1]) && entry.second->phase != CLOSED) to = entry.second.get();
		if (kind == "log") UtilityFunctions::print(a[1]);
		else if (kind == "control" && to) client_control(*to, a[2], a[3]);
		else if (kind == "save_character" && to) set_character(*to, a[2], a.size() > 3 && bool(a[3]));
		else if (kind == "delta" && to && to->phase == PLAYING) send_message(*to, 12, "Delta", a[2]);
		else if (kind == "save_now" && to) save_profile(*to);
		else if (kind == "chat" && to) send_chat(*to, a[2], a.size() > 3 && bool(a[3]));
		else if (kind == "entry" && to && to->phase == PLAYING) send_message(*to, 20, "Chat", a[2]);
		else if (kind == "zone_complete" && to && to->phase == PLAYING) send_message(*to, 36, "ShowZoneCompleteScore", a[2]);
		else if (kind == "chest_keys" && stream.chests) stream.chests->set_chest_keys(a[2]);
		else if (kind == "gate_close" && !gates.is_null()) {
			const Variant g = a[1];
			gates->close(g.get_type() == Variant::STRING ? String(g).get_slice(":", 1).to_int() : int64_t(g), a[2], int64_t(a[3]));
		} else UtilityFunctions::print("RETAIL_BOSS_WIN_ACTION ", kind);
	}
}

// A kernel room's chest after its frame (full_run.gd _maybe_chest: the notes
// first, a boss's fall its spot), its fall
void Hub::run_chests_frame(RunStream &stream, const std::string &key, const Array &notes) {
	// a Godot-driven room's drops (full_run_efc.gd _lost: RunLoot.drop_note)
	// and every room's pickups falling
	if (stream.loot) {
		for (int64_t i = 0; i < notes.size(); ++i)
		{
			const String kind = Dictionary(notes[i]).get("kind", "");
			if (kind == "drop") stream.loot->drop_note(notes[i], stream.chests.get());
			// lane W's Graveyard kill drops (rolled by the room)
			else if (kind == "egy_drop") stream.loot->egy_drop(notes[i]);
		}
		stream.loot->frame(stream.with([](auto &room) { return room.store(); }), world_dt());
	}
	if (!stream.chests) return;
	if (!stream.room) {
		stream.chests->frame(stream.with([](auto &room) { return room.store(); }), world_dt());
		send_chest_loot(*stream.chests, String::bs_from_utf8(key));
		return;
	}
	for (int64_t i = 0; i < notes.size(); ++i) stream.chests->note(notes[i]);
	// the chest's generator and the hub's UC roll (Godot randomizes both)
	const int64_t dropped = stream.chests->maybe_drop(stream.room->chest_view(), int64_t(hub_rng->randi()), int64_t(hub_rng->randi()));
	if (dropped > 0) UtilityFunctions::print("RETAIL_RUN_CHEST dropped ", stream.map_id, "@", stream.role, " #", dropped);
	stream.chests->frame(stream.room->store(), world_dt());
	send_chest_loot(*stream.chests, String::bs_from_utf8(key));
}

// the chests' Deltas, each to its client
void Hub::send_chest_loot(standalone::RunChests &chests, const String &key) {
	const Array sends = chests.take_sends();
	loot_book.note_sends(key, sends);
	for (int64_t i = 0; i < sends.size(); ++i) {
		const Array send_to = sends[i];
		for (auto &entry : clients)
			if (entry.second->id == int64_t(send_to[0]) && entry.second->phase == PLAYING) send_message(*entry.second, 12, "Delta", send_to[1]);
	}
}

// A press in a run room on one of its chests (_resolve_press over the
// chests' targets, _open_chest_for): true when a chest took it
bool Hub::chest_press(Session &s) {
	auto found = run_streams.find(s.run_key);
	const String key = room_here(s);
	auto placed = placed_chests.find(key.bs_utf8());
	standalone::RunChests *chests = found != run_streams.end() ? found->second.chests.get() :
			placed != placed_chests.end() ? placed->second.get() : nullptr;
	if (!chests) return false;
	int64_t score = -1;
	const int64_t target = chests->target(s.id, s.pose_box, &score);
	if (target < 0) return false;
	const Dictionary record = room_record(s);
	const Variant room_target = PressRules::best_target(record.get("targets", Dictionary()), record.get("target_boxes", Dictionary()),
			s.id, s.pose_box, -1, int64_t(now_ms()));
	if (room_target.get_type() == Variant::ARRAY && int64_t(Array(room_target)[1]) >= score) return false;
	chests->open(chest_client(s), target);
	UtilityFunctions::print("RETAIL_RUN_CHEST opened by ", s.id, " in ", key);
	send_chest_loot(*chests, key);
	return true;
}

Array Hub::kit_of(const Dictionary &character) {
	const Array items = Dictionary(character.get("charprops", Dictionary())).get("items", Array());
	Array types;
	for (int64_t i = 0; i < items.size(); ++i) types.append(Dictionary(items[i]).get("type", (int64_t)0));
	types.sort();
	return types;
}

// lane IP's LootBook every 100 ms: each client playing in a run room has its
// own drops noted at its feet (a kit report with fewer of an item), while
// pickup_hold is on; and the Derelict's sealed-portal refunds (HubShops)
void Hub::watch_loot() {
	if (standalone::LootBook::pickup_hold()) {
		for (Session *p : sessions_by_id()) {
			if (p->phase != PLAYING || p->run_key.empty()) continue;
			const Vector2 feet = p->pose_box.position + Vector2(p->pose_box.size.x * real_t(0.5), p->pose_box.size.y);
			loot_book.watch_drops(p->id, String::bs_from_utf8(p->run_key), p->character_reports,
					int64_t(Dictionary(p->character.get("charprops", Dictionary())).get("type", (int64_t)0)), kit_of(p->character), feet, int64_t(Engine::get_singleton()->get_physics_frames()));
		}
	}
	if (hub_shops) {
		auto take_key_drop = [&](int64_t id, int64_t zone) {
			for (auto &entry : clients) {
				Session &c = *entry.second;
				if (c.phase == CLOSED || c.id != id || !c.key_drops.has(zone)) continue;
				const int64_t when = c.key_drops[zone];
				c.key_drops.erase(zone);
				return int64_t(now_ms()) - when <= 3000;
			}
			return false;
		};
		auto present = [&](int64_t id) {
			for (auto &entry : clients)
				if (entry.second->id == id && entry.second->phase == PLAYING) return true;
			return false;
		};
		shop_actions(hub_shops->derelict_refunds(int64_t(now_ms()), take_key_drop, present));
	}
}

// The rest of retail_game.gd _state for any client (lane R's R30,
// RetailPlay::state_extras): before its reply part, its actions carried out
void Hub::state_extras(Session &s) {
	const Dictionary props = get_player(s);
	if (props.is_empty()) return;
	if (s.refill) {
		s.refill = false;
		client_control(s, "refill", "");
	}
	const bool no_hit = bool(room_record(s).get("no_hit", false));
	if (no_hit != s.client_no_hit) {
		s.client_no_hit = no_hit;
		client_control(s, "nohit", no_hit ? "1" : "0");
	}
	const bool hub = s.run_key.empty() && s.home_owner == 0;
	Dictionary record = hub_record;
	String room_map = "eschaton";
	auto home = s.home_owner > 0 ? homes.find(s.home_owner) : homes.end();
	if (home != homes.end()) {
		// _sync_home on every state reply while the owner is in (nothing while
		// its bays and chests are unchanged)
		if (s.home_owner == s.id) home->second.room->sync(s.character, s.module_info);
		record = home->second.room->record();
		room_map = "home";
	} else if (!hub) {
		auto found = run_streams.find(s.run_key);
		if (found == run_streams.end()) return;
		record = found->second.with([](auto &room) { return room.record(); });
		room_map = found->second.map_id + String("@") + found->second.role;
	}
	const String here = home != homes.end() ? home->second.room->key() : hub ? String("eschaton") : String::bs_from_utf8(s.run_key);
	const Array kit = Dictionary(s.character.get("charprops", Dictionary())).get("items", Array());
	const Dictionary ctx = object({ { "id", s.id }, { "now", int64_t(now_ms()) }, { "frame", int64_t(Engine::get_singleton()->get_physics_frames()) },
			{ "has_loot", false }, { "loot_near", false }, { "kit", kit }, { "module_info", s.module_info }, { "character", s.character },
			{ "downed", false }, { "here", here }, { "homing_hp", homing.has(s.id) ? Dictionary(homing[s.id]).get("hp", Variant()) : Variant() },
			{ "shields", Array() }, { "no_hit", false },
			{ "room_map", room_map }, { "sc_opening", false } });
	const standalone::RetailPlay::Result result = standalone::RetailPlay::state_extras(record, s.play_books, props, ctx);
	if (!result.ok) return;
	for (int64_t i = 0; i < result.actions.size(); ++i) {
		const Array a = result.actions[i];
		const String kind = a.is_empty() ? String() : String(a[0]);
		if (kind == "pose" && a.size() >= 2) note_pose(s, a[1]);
		else if (kind == "room_sound" && a.size() >= 4) {
			// to everyone in the room but `except`
			for (Session *p : sessions_by_id())
				if (p->phase == PLAYING && p->id != int64_t(a[3]) && p->run_key == s.run_key && (hub ? p->in_hub : true))
					send_message(*p, 12, "Delta", a[2]);
		} else if (kind == "delta" && a.size() >= 3) {
			for (auto &entry : clients)
				if (entry.second->id == int64_t(a[1]) && entry.second->phase == PLAYING) send_message(*entry.second, 12, "Delta", a[2]);
		} else if (kind == "control" && a.size() >= 4) {
			for (auto &entry : clients)
				if (entry.second->id == int64_t(a[1]) && entry.second->phase != CLOSED) client_control(*entry.second, a[2], a[3]);
		} else if (kind == "chat" && a.size() >= 4) {
			for (auto &entry : clients)
				if (entry.second->id == int64_t(a[1]) && entry.second->phase != CLOSED) send_chat(*entry.second, a[2], bool(a[3]));
		} else if (kind == "save_character" && a.size() >= 2) {
			s.character = a[1];
			s.profile_dirty = s.profile_heavy = true;
		} else if (kind == "log") UtilityFunctions::print(a[1]);
		else if (kind == "cancel_homing") {
			const Array logs = standalone::RetailPlay::cancel_homing(homing, s.id, a.size() >= 2 ? String(a[1]) : String("damage"));
			for (int64_t j = 0; j < logs.size(); ++j) UtilityFunctions::print(Array(logs[j])[1]);
		}
		// (not yet: construct_shields, sync_home)
	}
}

// A press's trip (retail_game.gd _resolve_press's travel, run_entrance and
// _instance_for: lane R's RetailPlay::press_trip), then _travel: a run's room
// (enter_run with the trip's instance) or the hub
void Hub::portal_press(Session &s, const Array &press) {
	const int64_t at = int64_t(now_ms());
	// a mission this server does not host yet: refused before its portal opens
	// (no key spent, no gate opened for nobody)
	if (press.size() >= 2 && load_run_data()) {
		const String destination = press[1];
		const String map = destination.get_slice("@", 0);
		const String role = destination.get_slice_count("@") > 1 ? destination.get_slice("@", 1) : String("entry");
		if (map.ends_with("_run") && !standalone::RetailRunRoom::hosts(map, role) && !standalone::MaRunRoom::hosts(map, role) &&
				!standalone::GodotRunRoom::hosts(map, role) && !(standalone::EgyBossRoom::data_loaded() && standalone::EgyBossRoom::hosts(map, role))) {
			UtilityFunctions::print("RETAIL_TRAVEL_REFUSED ", s.id, " ", destination, " (not hosted natively)");
			send_chat(s, "That mission is not on this server yet.", true);
			return;
		}
	}
	const Dictionary zones = hub_gate_inputs.get("zones", Dictionary());
	if (!trip_loaded) {
		trip_loaded = true;
		std::string error;
		trip_tables = standalone::RetailPlay::load_trip_tables(bs::compat::project_dir() + "/../native/standalone/data/trip_tables.json", &error);
		if (!error.empty()) UtilityFunctions::print("RETAIL_TRIP_TABLES unavailable: ", String::bs_from_utf8(error));
	}
	auto mission_of = [](const String &map) {
		const String base = map.get_slice("@", 0);
		return base.ends_with("_run") ? base : String();
	};
	const String here = room_here(s);
	String here_map = s.home_owner > 0 ? String("home") : String("eschaton");
	auto room = run_streams.find(s.run_key);
	if (room != run_streams.end()) here_map = room->second.map_id + String("@") + room->second.role;
	auto trip_ctx = [&](const String &destination, const String &pressed_gate) {
		// TripFacts (lane R's R29): the destination's mission, the room's own
		// and the key zone, as retail_game.gd _instance_for reads them
		Dictionary ctx;
		if (!trip_tables.is_empty()) ctx = standalone::RetailPlay::trip_ctx(trip_tables, destination, here, here_map);
		if (ctx.is_empty()) {
			const String mission = mission_of(destination);
			ctx = object({ { "mission", mission }, { "here", here },
					{ "here_mission", mission_of(here_map) },
					{ "zone", mission.is_empty() ? (int64_t)-1 : int64_t(zones.get(mission, (int64_t)-1)) } });
		}
		ctx["id"] = s.id;
		ctx["now"] = at;
		ctx["gates_on"] = !gates.is_null();
		ctx["portal_keys"] = options.max_clients > 1;
		ctx["character"] = s.character;
		// _instance_for's faction key and _faction_may_enter: the player's
		// faction (_faction_name) and _key_master_ready (the native KeyMaster)
		ctx["faction"] = faction_name(s);
		ctx["key_master_ready"] = true;
		if (pressed_gate.begins_with("gate:") && !gates.is_null()) {
			const Dictionary gate = gates->gate(pressed_gate.get_slice(":", 1).to_int(), at);
			ctx["gate_pressable"] = bool(gate.get("pressable", false));
			ctx["gate_open_ms"] = gates->open_ms();
		}
		return ctx;
	};
	auto take_key_drop = [&](int64_t id, int64_t zone) {
		// StarBreakServer.take_key_drop: the client's own keyuse report within
		// KEY_PAID_MS (3 s)
		if (!s.key_drops.has(zone)) return false;
		const int64_t when = s.key_drops[zone];
		s.key_drops.erase(zone);
		return at - when <= 3000;
	};
	// run_entrance's rest (TripFacts): the Derelict's first room, the elite
	// key's Elite Star Cathedral (not yet: /quick; the key's spending)
	auto run_entrance = [&](const String &run) {
		if (trip_tables.is_empty()) return run;
		// quick_start(id): the player's own /quick, else the server's
		const bool quick = options.max_clients > 1 && bool(player_quick.get(s.id, server_quick));
		const String chosen = standalone::RetailPlay::run_entrance_rest(trip_tables, run, quick, EliteKey::held(s.character));
		return chosen.is_empty() ? run : chosen;
	};
	const standalone::RetailPlay::Trip trip = standalone::RetailPlay::press_trip(portal_book, press, at, run_entrance, trip_ctx, take_key_drop);
	if (!trip.ok) {
		UtilityFunctions::print("RETAIL_TRIP_REFUSED ", s.id, " not of PlayRules' shapes");
		return;
	}
	for (int64_t i = 0; i < trip.actions.size(); ++i) {
		const Array action = trip.actions[i];
		const String kind = action[0];
		if (kind == "log") UtilityFunctions::print(action[1]);
		else if (kind == "chat" && action.size() >= 4) send_chat(s, action[2], bool(action[3]));
		else if (kind == "save_character") {
			s.character = action[1];
			s.profile_dirty = s.profile_heavy = true;
		} else if (kind.begins_with("gate_") && !gates.is_null()) {
			// the gate rotation's book (retail_game.gd _open_gate / _gate_used /
			// _close_portal): the gate as its object id
			const Variant g = action[1];
			const int64_t oid = g.get_type() == Variant::STRING ? String(g).get_slice(":", 1).to_int() : int64_t(g);
			if (kind == "gate_open") gates->open(oid, int64_t(action[2]), int64_t(action[3]));
			else if (kind == "gate_used") gates->set_used(oid, int64_t(action[2]));
			else if (kind == "gate_closes") gates->set_closes(oid, int64_t(action[2]));
			else if (kind == "gate_close") gates->close(oid, action[2], int64_t(action[3]));
			UtilityFunctions::print("RETAIL_TRIP_GATE ", s.id, " ", kind, " ", oid);
		} else if (kind == "announce_portal_open") announce_portal_open(s, action);
		else UtilityFunctions::print("RETAIL_TRIP_ACTION ", s.id, " ", kind);
	}
	const Array result = trip.result;
	if (result.size() < 3 || String(result[0]) != "travel") {
		UtilityFunctions::print("RETAIL_TRIP_REFUSED ", s.id, " ", result.size() > 1 ? String(result[1]) : String("?"));
		return;
	}
	const String destination = result[1];
	const int64_t instance = result[2];
	if (!command_trip && here == "eschaton" && instance > 0) {
		// a hub gate or portal pressed into an instance a command opened: the
		// hub reaches it now, so its portal holds it as any other's
		const Dictionary portals = portal_book.get("portals", Dictionary());
		const Array keys = portals.keys();
		for (int64_t i = 0; i < keys.size(); ++i) {
			Dictionary portal = portals[keys[i]];
			if (int64_t(portal.get("instance", (int64_t)0)) == instance && portal.has("command")) portal.erase("command");
		}
	}
	if (destination == "eschaton" || destination == "lobby") {
		if (!s.run_key.empty() || s.home_owner > 0) exit_run(s);
		return;
	}
	if (destination == "home" || destination.begins_with("home:")) {
		if (!enter_home(s)) send_chat(s, "Your Home is not available on this server yet.", true);
		return;
	}
	const String map = destination.get_slice("@", 0);
	const String role = destination.get_slice_count("@") > 1 ? destination.get_slice("@", 1) : String("entry");
	const String entry = destination.get_slice_count("@") > 2 ? destination.get_slice("@", 2) : String("default");
	if (!enter_run(s, map, role, entry, std::max<int64_t>(1, instance))) {
		UtilityFunctions::print("RETAIL_TRAVEL_REFUSED ", s.id, " ", destination);
		send_chat(s, "That mission is not on this server yet.", true);
	}
}

// retail_game.gd _travel's CreateWorld for a login into the hub: the rows,
// the spawn marker, and _world_props
void Hub::send_hub_world(Session &s) {
	// (_travel placed the player in Eschaton before its world: it counts)
	hub_arriving = &s;
	Dictionary out = hub_objects(true, 0);
	hub_arriving = nullptr;
	// a login: the room's own spawn object (SpawnPoint.of_room); back from a
	// mission: Room._arrival_point("eschaton", from_map), the mission's
	// Eschaton portal (retail_game.gd _travel, _arrival_spot)
	Vector2 spawn = SpawnPoint::of_room(hub_data);
	if (s.from_map == "home" && standalone::HomeRoom::data_loaded()) {
		spawn = standalone::HomeRoom::hub_arrival_from_home(); // Room._arrival_point("eschaton", "home")
	} else if (!s.from_map.is_empty()) {
		const String base = s.from_map.get_slice("@", 0);
		const Array at = hub_returns.get(base, Array());
		if (at.size() >= 2) spawn = Vector2(real_t(double(at[0])), real_t(double(at[1])));
		else UtilityFunctions::print("RETAIL_HUB_RETURN no arrival point for ", base, ": the spawn");
	}
	if (s.hub_arrival.has_value()) {
		spawn = *s.hub_arrival;
		s.hub_arrival.reset();
	}
	hub_spawn = spawn;
	s.hub_feet = spawn;
	out[(int64_t)1999999] = object({ { "xmp", int64_t(std::llround(double(spawn.x) * 512)) }, { "ymp", int64_t(std::llround(double(spawn.y) * 512)) },
			{ "wmp", (int64_t)0 }, { "hmp", (int64_t)0 }, { "draw", false }, { "spawn", true }, { "invulnerable", true }, { "removetype", (int64_t)0 } });
	hub_spawn_row = Dictionary(out[(int64_t)1999999]).duplicate(true); // record["spawn"]
	Array rows;
	const Array ids = out.keys();
	for (int64_t i = 0; i < ids.size(); ++i) rows.append(object({ { "objid", int64_t(ids[i]) }, { "props", out[ids[i]] } }));
	// _world_props
	Dictionary props = object({ { "zoneid", (int64_t)1 }, { "gameid", (int64_t)1 }, { "zone", "eschaton" }, { "floor", (int64_t)0 }, { "gdv", (int64_t)0 },
			{ "seed", (int64_t)0 }, { "safe", true } });
	props.merge(hub_data.get("props", Dictionary()), true);
	Dictionary decoration = hub_data.get("decoration", Dictionary());
	if (decoration.has("name")) props["decoration"] = decoration;
	else props.erase("decoration");
	props["invultime"] = (int64_t)1500; // RoomProperties.of("eschaton").invultime_ms
	Dictionary document = object({ { "worldid", s.id }, { "worldprops", props }, { "spawnobj", object({ { "worldid", (int64_t)1 }, { "objid", (int64_t)1999999 } }) },
			{ "worldstate", object({ { "serverworld", object({ { "ownerid", (int64_t)1 }, { "obj", rows } }) }, { "clientworld", Array() } }) } });
	PackedByteArray protobuf = codec->encode("CreateWorld", document);
	PackedByteArray compressed = StarBreakProtocol::compress_world(protobuf);
	if (!codec->get_error().is_empty() || compressed.is_empty()) {
		String error = "Could not encode the hub world: " + codec->get_error();
		codec->reset();
		return fail(s, error);
	}
	send(s, 10, compressed);
	++s.pending_create;
	// StarBreakServer::send_world: the room owner and the local player owner
	// are distinct
	send_message(s, 12, "Delta", object({ { "createsubworld_", object({ { "worldid_", (int64_t)1 } }) } }));
	if (s.phase == CLOSED) return;
	s.phase = CREATING_WORLD;
	// StarBreakServer::enter_world: the client's view is its CreateWorld's rows
	{
		FieldTable &table = field_table(*codec->get_layouts());
		Dictionary known;
		for (int64_t i = 0; i < rows.size(); ++i) {
			const Dictionary row = rows[i];
			known[row["objid"]] = protocol_props(table, row["props"]);
		}
		s.environment = known;
		s.environment_epoch = 0;
		s.shared_stream = false;
		s.state_requests.clear();
	}
	// retail_game.gd _join: a login is told the key master and who is online
	// once it plays; _travel placed it in the hub
	if (!s.in_hub && s.arrivals == 0) s.km_ask_pending = s.online_pending = true;
	s.in_hub = true;
	++s.arrivals;
}

namespace {
Rect2 rect_of(const Variant &value) {
	const Array r = value;
	if (r.size() < 4) return Rect2();
	return Rect2{ real_t(double(r[0])), real_t(double(r[1])), real_t(double(r[2])), real_t(double(r[3])) };
}
} // namespace

// retail_game.gd _setup_gates, live gates (BARSTEAK_ESCHATON_FIXED_PORTALS
// unset, the wings off): every live gate slot no fixed box meets, the
// Derelict's left out, each gate leading to the ready mission of its name
// (keyed by its zone while portal keys are on), a zone's own slot holding its
// gate alone
void Hub::setup_gates(int64_t now) {
	const Array fixed = hub_gate_inputs.get("fixed", Array());
	const Array candidates = hub_gate_inputs.get("candidates", Array());
	const Rect2 derelict = rect_of(hub_gate_inputs.get("derelict", Array()));
	Array slots, per_slot;
	int64_t taken = 0;
	for (int64_t i = 0; i < candidates.size(); ++i) {
		const Array candidate = candidates[i];
		const Rect2 slot = rect_of(candidate[0]);
		bool hit = derelict.has_area() && slot.is_equal_approx(derelict);
		for (int64_t j = 0; j < fixed.size() && !hit; ++j) hit = rect_of(fixed[j]).intersects(slot);
		if (hit) {
			++taken;
			continue;
		}
		slots.append(slot);
		per_slot.append(Array(candidate[1])); // _live_slot_gates(slot)
	}
	// Eschaton's own MissionPortals, then (live) the ready mission of each name
	Dictionary own = Dictionary(hub_gate_inputs.get("own", Dictionary())).duplicate();
	const Dictionary titled = hub_gate_inputs.get("titled", Dictionary());
	const Dictionary zones = hub_gate_inputs.get("zones", Dictionary());
	const Array names = GateRotation::gates();
	for (int64_t i = 0; i < names.size(); ++i) {
		const String name = Array(names[i])[0];
		const String map = titled.get(name, "");
		if (!map.is_empty()) own[name] = map;
	}
	const bool portal_keys = options.max_clients > 1;
	Dictionary routes;
	Array left_out;
	for (int64_t i = 0; i < names.size(); ++i) {
		const String name = Array(names[i])[0];
		if (!own.has(name)) {
			left_out.append(name);
			continue;
		}
		const String map = own[name];
		routes[name] = object({ { "map", map }, { "keyuse", portal_keys ? int64_t(zones.get(map, (int64_t)-1)) : (int64_t)-1 } });
	}
	if (routes.is_empty()) {
		UtilityFunctions::push_error("RETAIL_GATES: no playable gate; Eschaton has no mission gates");
		return;
	}
	gates.instantiate();
	gates->set_slot_gates(per_slot);
	// Godot seeds it with hash([seed_value, _wall_ms()]): a new rotation every
	// boot. INFERRED: the seed mixed with the boot's wall clock serves the same
	// purpose (no run repeats Godot's rotation)
	const uint64_t wall = uint64_t(Time::get_singleton()->get_unix_time_from_system() * 1000.0);
	const int64_t seed = int64_t(uint32_t((uint64_t(options.seed) * 0xD1B54A32D192ED03ull) ^ wall));
	gates->setup(slots, routes, seed, now, int64_t(hub_gate_inputs.get("capacity", (int64_t)40)));
	UtilityFunctions::print("RETAIL_GATES slots=", slots.size(), " taken=", taken, " gates=", routes, " left out=", left_out, " clock x", gates->clock_speed());
}

// retail_game.gd _rotate_gates (every publication window, whether or not
// anyone is in the hub)
void Hub::rotate_gates(int64_t now) {
	if (gates.is_null()) {
		if (gates_tried) return;
		const char *rotation = std::getenv("BARSTEAK_GATE_ROTATION");
		if (rotation != nullptr && std::strcmp(rotation, "0") == 0) return;
		gates_tried = true;
		setup_gates(now);
		if (gates.is_null()) return;
	}
	const Array events = gates->tick(now);
	for (int64_t i = 0; i < events.size(); ++i) {
		const Dictionary e = events[i];
		UtilityFunctions::print("RETAIL_GATE ", e.get("event", ""), " ", e.get("gate", ""), " oid=", e.get("oid", ""), " slot=", e.get("slot", ""));
	}
	Dictionary portals = portal_book.get("portals", Dictionary());
	const Array portal_keys = portals.keys();
	for (int64_t i = 0; i < portal_keys.size(); ++i) {
		const String key = portal_keys[i];
		const Dictionary portal = portals[key];
		if (now < int64_t(portal.get("closes_at", now))) continue;
		const Array actions = PlayRules::close_portal(portals, key, "timer", true, now);
		for (int64_t j = 0; j < actions.size(); ++j) {
			const Array action = actions[j];
			if (String(action[0]) == "log") UtilityFunctions::print(action[1]);
			else if (String(action[0]) == "gate_close") gates->close(int64_t(action[1]), action[2], int64_t(action[3]));
		}
	}
	const Array open = gates->open_gates();
	for (int64_t i = 0; i < open.size(); ++i)
		if (!portals.has("gate:" + String::num_int64(int64_t(open[i])))) gates->close(int64_t(open[i]), "INTERNAL", now);
}

// retail_game.gd _publish_gates: the standing gates, one object each; the
// reasons the gates gone since the last publication went (set_world_events)
void Hub::publish_gates(Dictionary &out) {
	const int64_t at = int64_t(now_ms());
	// In Godot the first publication window (which sets the rotation up)
	// always comes before a login's world; here a fast client's can come
	// first, so its world sets it up (INFERRED equivalent: ~50 ms earlier)
	if (gates.is_null() && !gates_tried) rotate_gates(at);
	if (gates.is_null()) return;
	out.merge(gates->objects(at), true);
	// _gate_targets_script: a pressable gate is a press target leading to its
	// mission
	{
		const Dictionary standing = gates->targets(at);
		Dictionary targets = hub_record["targets"];
		const Array oids = standing.keys();
		for (int64_t i = 0; i < oids.size(); ++i) {
			const Dictionary gate = standing[oids[i]];
			if (bool(gate.get("pressable", false)))
				targets[int64_t(oids[i])] = object({ { "box", gate["box"] }, { "destination", String(gate.get("destination", "")) }, { "gate", int64_t(oids[i]) } });
		}
	}
	const Dictionary gone = gates->take_destroyed();
	if (!gone.is_empty()) hub_destroy_reasons = gone;
}

// retail_game.gd _publish_derelict_portal: its gate card (keyed while it is
// shut and portal keys are on), and its art to each player
void Hub::publish_derelict_portal(Dictionary &out) {
	if (derelict_ready < 0) {
		// WorldMissions.ready("derelict_run"): its native run is here
		auto entry = fullrun::registry().find("derelict_run");
		derelict_ready = entry != fullrun::registry().end() && entry->second.complete ? 1 : 0;
	}
	if (derelict_ready == 0) return;
	// _derelict_feet, the wings off: the slot's bottom middle
	const Array slot = hub_constants.get("derelict_slot", Array());
	if (slot.size() < 4) return;
	const Rect2 rect{ real_t(double(slot[0])), real_t(double(slot[1])), real_t(double(slot[2])), real_t(double(slot[3])) };
	const Vector2 feet(rect.position.x + rect.size.x * real_t(0.5), rect.get_end().y);
	const bool interactable = DerelictPortal::interactable();
	// open only while the switched-on portal has an instance open (not yet:
	// the hub's mission portals)
	const bool open = false && interactable;
	offer_derelict_art(feet, open);
	// retail_game.gd: portal_keys = max_clients > 1
	const bool keyed = options.max_clients > 1 && !open;
	out[DerelictPortal::target_object_id()] = DerelictPortal::target_props(feet, keyed);
	// its press target: the run once it is switched on, else sealed
	const Variant body = DerelictPortal::body(feet);
	Dictionary targets = hub_record["targets"];
	if (interactable)
		targets[DerelictPortal::target_object_id()] = object({ { "box", body }, { "destination", "derelict_run" }, { "derelict", true } });
	else
		targets[DerelictPortal::target_object_id()] = object({ { "box", body }, { "derelict_sealed", true } });
}

// retail_game.gd _offer_derelict_art: looked at every 500 ms; a player whose
// art differs (a new arrival, the clip its module draws, open or shut) gets
// it created (the same arrival: replaced), and on an arrival the gate card's
// description (control "gatedesc")
void Hub::offer_derelict_art(const Vector2 &feet, bool open) {
	const uint64_t at = now_ms();
	if (at < derelict_art_next) return;
	derelict_art_next = at + 500; // DERELICT_ART_LOOK_MS
	const int64_t oid = DerelictPortal::art_object_id();
	const String clip = DerelictPortal::clip_vid();
	std::map<int64_t, Session *> by_id;
	for (auto &entry : clients) by_id[entry.second->id] = entry.second.get();
	for (auto &entry : by_id) {
		Session &s = *entry.second;
		if (!s.in_hub || s.phase != PLAYING) continue;
		const bool animated = ExtraShells::has_addon_clip(s.module_info, clip);
		const Dictionary props = animated ? DerelictPortal::clip_props(feet, open) : DerelictPortal::art_props(feet, open);
		Array mark;
		mark.append((int64_t)s.arrivals);
		mark.append(String(props.get("vid", "")));
		mark.append(int64_t(Dictionary(props.get("animprops", Dictionary())).get("animid", (int64_t)-1)));
		const Array &had = s.derelict_art_mark;
		bool same = had.size() == mark.size();
		for (int64_t i = 0; same && i < mark.size(); ++i) same = had[i] == mark[i];
		if (same) continue;
		const bool this_arrival = !had.is_empty() && int64_t(had[0]) == int64_t(s.arrivals);
		Array updates;
		if (this_arrival) updates.append(object({ { "destroy", object({ { "ownerid", (int64_t)1 }, { "objid", oid }, { "reason", (int64_t)1 } }) } }));
		updates.append(object({ { "create", object({ { "objid", oid }, { "props", props } }) } }));
		send_message(s, 12, "Delta", object({ { "worldupdate", object({ { "worldid", (int64_t)1 }, { "generalupdates", updates } }) } }));
		if (!this_arrival) client_control(s, "gatedesc", DerelictPortal::gate_name() + "\n" + DerelictPortal::description());
		s.derelict_art_mark = mark;
		UtilityFunctions::print("RETAIL_DERELICT_ART ", s.id, " ", props.get("vid", ""), animated ? String(" state=") + String::num_int64(int64_t(mark[2])) : String());
	}
}

// StarBreakServer::send_chat: a reply line with no sender name
void Hub::send_chat(Session &s, const String &text, bool error) {
	// a reply to the command this player typed is white, as retail's (chattype
	// 0, no name; USER-STATED 2026-11-30: "make all 'command returns' white
	// like in the game", with a screenshot of /who); the server's other lines
	// keep the announcement orange and the error red
	const int64_t chattype = s.id == replying_to ? 0 : error ? 6 : 3;
	if (s.phase == PLAYING) send_message(s, 20, "Chat", object({ { "message", text }, { "chattype", chattype } }));
}

// retail_game.gd _process for the hub: one publication every 50 ms, on the
// frame nearest it (half a frame of tolerance), its credit the window's
// whole milliseconds with the remainder carried on
void Hub::hub_tick() {
	const uint64_t usec = Time::get_singleton()->get_ticks_usec();
	const double dt = hub_frame_usec == 0 ? 0.0 : double(usec - hub_frame_usec) / 1e6;
	hub_frame_usec = usec;
	hub_clock += dt;
	static const double publish_s = []() {
		String v = OS::get_singleton()->get_environment("BARSTEAK_PUBLISH_MS");
		return v.is_valid_float() ? std::max(0.02, v.to_float() / 1000.0) : 0.05;
	}();
	if (hub_clock < publish_s - 0.0085) return;
	// in client id order (StarBreakServer's clients map)
	std::map<int64_t, Session *> by_id;
	for (auto &entry : clients) by_id[entry.second->id] = entry.second.get();
	// (_show_open_portals runs before these; see below: the rotation)
	// _ask_key_master_window, then _tell_players_online: once the character is known
	for (auto &entry : by_id) {
		Session &s = *entry.second;
		if (!s.km_ask_pending || !s.in_hub || s.phase != PLAYING) continue;
		s.km_ask_pending = false;
		client_control(s, "keymaster-hello", "1");
	}
	for (auto &entry : by_id) {
		Session &s = *entry.second;
		if (!s.online_pending || !s.in_hub || s.phase != PLAYING) continue;
		s.online_pending = false;
		int64_t count = 0; // every player but the server's bots (none here)
		for (auto &other : by_id) count += other.second->phase != CLOSED && other.second->in_hub ? 1 : 0;
		send_chat(s, "Players online: " + String::num_int64(count));
		UtilityFunctions::print("RETAIL_PLAYERS_ONLINE ", s.id, " ", count);
		// USER-REQUESTED 2026-11-30: "whenever the server restarts, barsteak
		// sends a message saying what changed. Basically just ur list of what
		// goes live": the install's CHANGES.txt (the deploy writes it beside
		// bin/ and game/), each line a BarSteak announcement, once per account
		// per server run, at a login's first arrival in Eschaton
		static const PackedStringArray changes = [] {
			PackedStringArray lines;
			const String path = String::bs_from_utf8(bs::compat::project_dir()) + "/../CHANGES.txt";
			if (!FileAccess::file_exists(path)) return lines;
			const PackedStringArray raw = FileAccess::get_file_as_string(path).split("\n", false);
			for (int64_t i = 0; i < raw.size() && lines.size() < 20; ++i) {
				const String line = raw[i].strip_edges();
				if (!line.is_empty()) lines.push_back(line.substr(0, 200));
			}
			UtilityFunctions::print("RETAIL_CHANGES ", lines.size(), " lines from ", path);
			return lines;
		}();
		static std::set<std::string> told;
		if (!changes.is_empty()) {
			const String who = s.account_name.is_empty() ? String("#") + String::num_int64(s.id) : s.account_name.to_lower();
			if (told.insert(who.bs_utf8()).second) {
				for (int64_t i = 0; i < changes.size(); ++i)
					send_message(s, 20, "Chat", object({ { "username", "BarSteak" }, { "message", changes[i] }, { "chattype", (int64_t)3 } }));
				UtilityFunctions::print("RETAIL_CHANGES_SHOWN ", s.id, " ", changes.size());
			}
		}
	}
	const int64_t credit = int64_t(std::llround(hub_clock * 1000.0));
	hub_clock -= double(credit) / 1000.0;
	// _show_open_portals: the rotation advances whether or not anyone is here
	rotate_gates(int64_t(now_ms()));
	cathedral_tick(int64_t(now_ms()));
	bool playing = false;
	for (auto &entry : by_id) playing = playing || (entry.second->in_hub && entry.second->phase == PLAYING);
	if (!playing) return;
	// _publish_room: the screenshake level, OPENING_SHAKE while the
	// Cathedral's opening plays (the ScOpening node), else 0
	const int64_t shake = sc_opening_at >= 0 ? OPENING_SHAKE : 0;
	if (hub_shake != shake) {
		hub_shake = shake;
		Array updates;
		updates.append(object({ { "screenshake", object({ { "magnitude", shake } }) } }));
		for (auto &entry : by_id)
			if (entry.second->in_hub && entry.second->phase == PLAYING)
				send_message(*entry.second, 12, "Delta", object({ { "worldupdate", object({ { "worldid", (int64_t)1 }, { "generalupdates", updates } }) } }));
	}
	// the depository's clock (KeyDepository.tick: the Cathedral's window
	// over, its opening's line due), each publication
	if (hub_shops) {
		Array online;
		for (Session *p : sessions_by_id())
			if (p->phase == PLAYING) online.append(p->id);
		shop_actions(hub_shops->tick(double(Time::get_singleton()->get_unix_time_from_system()), int64_t(now_ms()), online));
	}
	Dictionary objects = hub_objects(false, credit);
	offer_perf_chests();
	publish_placed_chests("eschaton", objects);
	publish_hub(objects, credit);
	// "slowdeath !": on every arrival, once the room has published to it
	for (auto &entry : by_id) {
		Session &s = *entry.second;
		if (!s.in_hub || s.phase != PLAYING || s.slowdeath_told) continue;
		client_control(s, "slowdeath", "!");
		s.slowdeath_told = true;
	}
	// development: --travel-on-join=<run> (a portal press or /map stand-in)
	if (!options.travel_on_join.empty()) {
		for (auto &entry : by_id) {
			Session &s = *entry.second;
			if (!s.in_hub || s.phase != PLAYING || s.travelled || !s.slowdeath_told) continue;
			s.travelled = true;
			// a comma list: each login the next map in turn (load soaks)
			const PackedStringArray maps = String::bs_from_utf8(options.travel_on_join).split(",", false);
			travel_to_run(s, maps.is_empty() ? String() : maps[int64_t(travel_turn++ % uint64_t(maps.size()))]);
		}
	}
}

// retail_game.gd _travel into a run's entry room (the player's run instance
// 1: the gates' instances are not here yet)
void Hub::travel_to_run(Session &s, const String &map_id) {
	// development: "<map>[@<role>[@<entry>]]"
	const String map = map_id.get_slice("@", 0);
	const String role = map_id.get_slice_count("@") > 1 ? map_id.get_slice("@", 1) : String("entry");
	const String entry = map_id.get_slice_count("@") > 2 ? map_id.get_slice("@", 2) : String("default");
	if (!enter_run(s, map, role, entry, 1)) send_chat(s, "That mission is not on this server yet.", true);
}

// retail_game.gd _travel into a room of a run: the room built once per
// instance (ensure_room: a kernel run's rooms share its RetailRun, as
// full_run_cache; a Godot-driven run's room its own), the player's feet at
// the room's entry (WorldRunState.destination_spawn), the CreateWorld built
// now (_create_world: the room as it stands at the trip; MEASURED by lane W,
// eff_run: the exit portal goes out with interact 1 and a later Delta sets
// 255), then StarBreakServer::enter_world: the art first (LoadPVid), the
// world on its ack. False: no room to go to (the player stays).
bool Hub::load_run_data() {
	if (!run_data_loaded) {
		std::string error;
		const String path = String::bs_from_utf8(bs::compat::project_dir()) + "/../native/standalone/data/run_rooms.json";
		if (!standalone::RetailRunRoom::load_data(path, &error) || !standalone::GodotRunRoom::load_data(path, &error) ||
				!standalone::MaRunRoom::load_data(path, &error)) {
			UtilityFunctions::print("RETAIL_RUN_ROOM data unavailable: ", String::bs_from_utf8(error));
			return false;
		}
		run_data_loaded = true;
		// Codex's Hive rooms (their own data; without it they are not hosted)
		std::string hive_error;
		if (!standalone::HiveRoom::load_data(String::bs_from_utf8(bs::compat::project_dir()) + "/../native/standalone/data/hive_room.json", &hive_error))
			UtilityFunctions::print("RETAIL_HIVE_ROOM unavailable: ", String::bs_from_utf8(hive_error));
		// the legacy Star Cathedral arenas (Codex's sc_fight_room.json and the
		// sc_reference pattern bank; without them they are not hosted)
		std::string sc_error;
		if (!standalone::ScFightRoom::load_data(String::bs_from_utf8(bs::compat::project_dir()) + "/../native/standalone/data/sc_fight_room.json", &sc_error))
			UtilityFunctions::print("RETAIL_SC_FIGHT_ROOM unavailable: ", String::bs_from_utf8(sc_error));
		// lane MB's Graveyard boss arena (egy_arena.json, egy_tables.json)
		std::string egy_error;
		if (!standalone::EgyBossRoom::load_data(String::bs_from_utf8(bs::compat::project_dir()) + "/../native/standalone/data", &egy_error))
			UtilityFunctions::print("RETAIL_EGY_BOSS_ROOM unavailable: ", String::bs_from_utf8(egy_error));
		// retail_player.gd RETAIL_SHIELD (on unless BARSTEAK_RETAIL_SHIELD=0)
		if (OS::get_singleton()->get_environment("BARSTEAK_RETAIL_SHIELD") != "0") {
			std::string shield_error;
			shield_tables = standalone::RetailPlay::load_shield_tables(
					bs::compat::project_dir() + "/../native/standalone/data/shield_tables.json", &shield_error);
			if (shield_tables.is_empty()) UtilityFunctions::print("RETAIL_SHIELD unavailable: ", String::bs_from_utf8(shield_error));
		}
	}
	return true;
}

// StarBreakServer.get_player_shields: the client's own shielding objects
// (isshield, its own) from its report, mp
Array Hub::player_shields(const Session &s) const {
	Array out;
	if (s.phase != PLAYING) return out;
	Array worlds = s.native_state.get("clientworld_", Array());
	for (int64_t i = 0; i < worlds.size(); ++i) {
		Dictionary world = worlds[i];
		if (int64_t(world.get("ownerid_", 0)) != s.id) continue;
		Array objects = world.get("obj_", Array());
		for (int64_t j = 0; j < objects.size(); ++j) {
			Dictionary props = ((Dictionary)objects[j]).get("props_", Dictionary());
			if (!bool(props.get("isshield_", false)) || int64_t(props.get("ownertype_", 0)) != 1) continue;
			out.push_back(Rect2(real_t(int64_t(props.get("xmp_", 0))), real_t(int64_t(props.get("ymp_", 0))), real_t(int64_t(props.get("wmp_", 0))),
					real_t(int64_t(props.get("hmp_", 0)))));
		}
	}
	return out;
}

bool Hub::enter_run(Session &s, const String &map_id, const String &role, const String &entry, int64_t instance,
		std::optional<Vector2> at, const Dictionary &modes) {
	if (!load_run_data()) return false;
	const std::string inst = map_id.bs_utf8() + "#" + std::to_string(instance);
	const std::string key = map_id.bs_utf8() + "@" + role.bs_utf8() + "#" + std::to_string(instance);
	// the chests' data and the catalogue's tables, once: a kernel room's chest
	// and every room's drops roll on them (RunChests' shared roll tables)
	if (!chests_loaded) {
		chests_loaded = true;
		std::string chest_error;
		const String chest_path = String::bs_from_utf8(bs::compat::project_dir()) + "/../native/standalone/data/run_chests.json";
		if (standalone::RunChests::load_data(chest_path, &chest_error)) standalone::RunChests::set_catalogue(LoginCatalogue::chest_tables());
		else UtilityFunctions::print("RETAIL_RUN_CHESTS unavailable: ", String::bs_from_utf8(chest_error));
	}
	auto found = run_streams.find(key);
	if (found == run_streams.end()) {
		RunStream stream;
		stream.instance = inst;
		stream.map_id = map_id;
		stream.role = role;
		stream.entry = entry;
		std::string error;
		if (standalone::EgyBossRoom::data_loaded() && standalone::EgyBossRoom::hosts(map_id, role)) {
			// the EGY Dropship arena (room.gd builds it for the Graveyard runs' boss)
			stream.egy_boss = std::make_unique<standalone::EgyBossRoom>();
			if (!stream.egy_boss->open(map_id + String("@boss@") + entry, options.seed, role, &error,
						bool(modes.get("rapid", false)), modes.get("rapid_turrets", Dictionary()))) {
				UtilityFunctions::print("RETAIL_RUN_ROOM refused ", map_id, "@", role, ": ", String::bs_from_utf8(error));
				return false;
			}
			// egy_fight.gd drops its chest as map "egy" (lane IP's IP24 finding)
			if (standalone::RunChests::data_loaded()) stream.chests = std::make_unique<standalone::RunChests>(String("egy"), String("boss"));
		} else if (standalone::RetailRunRoom::hosts(map_id, role)) {
			std::shared_ptr<standalone::RetailRun> &run = run_instances[inst];
			if (!run) run = standalone::RetailRun::open(map_id, options.seed, &error);
			stream.room = std::make_unique<standalone::RetailRunRoom>();
			if (!run || !stream.room->open_in(run, role, &error)) {
				if (!run) run_instances.erase(inst);
				UtilityFunctions::print("RETAIL_RUN_ROOM refused ", map_id, "@", role, ": ", String::bs_from_utf8(error));
				return false;
			}
			if (standalone::RunChests::data_loaded()) stream.chests = std::make_unique<standalone::RunChests>(map_id, role);
			// (a Godot-driven or lane MA room's chest: placed at its victory below)
		} else if (standalone::MaRunRoom::hosts(map_id, role)) {
			// lane MA's rooms: a run's (the Vanquished mid and boss) in its
			// instance with the run's other rooms, a mission's on its own
			stream.ma_room = std::make_unique<standalone::MaRunRoom>();
			bool opened = false;
			if (map_id.ends_with("_run")) {
				std::shared_ptr<standalone::RetailRun> &run = run_instances[inst];
				if (!run) run = standalone::RetailRun::open(map_id, options.seed, &error);
				opened = run && stream.ma_room->open_in(run, role, &error);
				if (!run) run_instances.erase(inst);
			} else opened = stream.ma_room->open(map_id, options.seed, role, &error);
			if (!opened) {
				UtilityFunctions::print("RETAIL_RUN_ROOM refused ", map_id, "@", role, ": ", String::bs_from_utf8(error));
				return false;
			}
		} else if (standalone::HiveRoom::data_loaded() && standalone::HiveRoom::hosts(map_id, role)) {
			stream.hive_room = std::make_unique<standalone::HiveRoom>();
			if (!stream.hive_room->open(map_id, options.seed, role, &error)) {
				UtilityFunctions::print("RETAIL_RUN_ROOM refused ", map_id, "@", role, ": ", String::bs_from_utf8(error));
				return false;
			}
		} else if (standalone::ScFightRoom::data_loaded() && standalone::ScFightRoom::hosts(map_id, role)) {
			// room.gd _spawn_sc_boss's SCFight arena (sc, sc_boss_elite)
			stream.sc_room = std::make_unique<standalone::ScFightRoom>();
			if (!stream.sc_room->open(map_id, options.seed, role, &error)) {
				UtilityFunctions::print("RETAIL_RUN_ROOM refused ", map_id, "@", role, ": ", String::bs_from_utf8(error));
				return false;
			}
		} else if (standalone::GodotRunRoom::hosts(map_id, role)) {
			stream.godot_room = std::make_unique<standalone::GodotRunRoom>();
			if (!stream.godot_room->open(map_id, options.seed, role, &error)) {
				UtilityFunctions::print("RETAIL_RUN_ROOM refused ", map_id, "@", role, ": ", String::bs_from_utf8(error));
				return false;
			}
		} else {
			UtilityFunctions::print("RETAIL_RUN_ROOM refused ", map_id, "@", role, ": not hosted natively");
			return false;
		}
		// its kill drops (lane IP's RunLoot), the data once
		if (!loot_loaded) {
			loot_loaded = true;
			std::string loot_error;
			if (!standalone::RunLoot::load_data(String::bs_from_utf8(bs::compat::project_dir()) + "/../native/standalone/data/run_loot.json", &loot_error))
				UtilityFunctions::print("RETAIL_RUN_LOOT unavailable: ", String::bs_from_utf8(loot_error));
		}
		if (standalone::RunLoot::data_loaded()) {
			const int64_t efc_seed = stream.godot_room ? (int64_t(stream.godot_room->recipe().get("source_seed", (int64_t)0)) ^ 0xEFC) : 0;
			stream.loot = std::make_unique<standalone::RunLoot>(map_id, role, efc_seed);
		}
		if (!stream.room && !stream.chests && standalone::RunChests::data_loaded()) stream.chests = std::make_unique<standalone::RunChests>(map_id, role);
		if (!modes.is_empty()) {
			Dictionary record = stream.with([](auto &room) { return room.record(); });
			record.merge(modes, true);
		}
		found = run_streams.emplace(key, std::move(stream)).first;
		UtilityFunctions::print("RETAIL_RUN_ROOM open ", String::bs_from_utf8(key), " seed=", options.seed);
		// development: the room's walk-in doors as they stand (tools/run_trip_check.py
		// walks a client into one)
		{
			RunStream &opened = found->second;
			const Dictionary recipe = opened.room ? opened.room->recipe() : opened.godot_room ? opened.godot_room->recipe() : Dictionary();
			const Dictionary objects = opened.with([](auto &room) { return Dictionary(room.store().get("objects", Dictionary())); });
			const Dictionary links = recipe.get("links", Dictionary());
			const Array ids = links.keys();
			for (int64_t i = 0; i < ids.size(); ++i) {
				const Dictionary link = links[ids[i]];
				const String trigger = link.get("trigger", link.get("interaction", ""));
				// a press door (the Graveyard's, an exit portal): RETAIL_RUN_PRESS_LINK
				// with the object's own box, which the press must overlap
				const bool press = trigger == "interact";
				if (!press && trigger != "native-door-boundary" && trigger != "boundary") continue;
				const int64_t id = link.has("trigger_id") ? int64_t(link["trigger_id"]) : String(ids[i]).to_int();
				if (!objects.has(id)) continue;
				const Dictionary props = objects[id];
				const Variant rect = press ? Variant(Rect2(real_t(double(props.get("xmp", 0)) / 512.0), real_t(double(props.get("ymp", 0)) / 512.0),
														 real_t(double(props.get("wmp", 0)) / 512.0), real_t(double(props.get("hmp", 0)) / 512.0)))
										   : RunRules::boundary_rect(props);
				if (rect.get_type() != Variant::RECT2) continue;
				const Rect2 r = rect;
				// (and what the door waits for: a switch, a clear; RunRules::allows decides)
				const Variant needs = link.get("requires", Variant());
				UtilityFunctions::print(press ? "RETAIL_RUN_PRESS_LINK " : "RETAIL_RUN_LINK ", String::bs_from_utf8(key), " ", String(ids[i]), " ", String(link.get("destination", "")), " ",
						String::num_int64(int64_t(std::llround(double(r.position.x)))), " ", String::num_int64(int64_t(std::llround(double(r.position.y)))), " ",
						String::num_int64(int64_t(std::llround(double(r.size.x)))), " ", String::num_int64(int64_t(std::llround(double(r.size.y)))),
						needs.booleanize() ? String(" requires=") + String(needs).replace(" ", "") : String());
			}
		}
	}
	RunStream &stream = found->second;
	Vector2 spawn = stream.room ? stream.room->run_instance()->destination_spawn(role, entry)
				  : (stream.ma_room && stream.ma_room->is_run_room()) ? stream.ma_room->run_instance()->destination_spawn(role, entry)
															  : stream.with([&](auto &room) { return room.spawn_feet(entry); });
	if (!spawn.is_finite()) spawn = stream.with([&](auto &room) { return room.spawn_feet("default"); });
	if (at.has_value()) spawn = *at;
	int64_t population = 1;
	for (auto &other : clients)
		if (other.second.get() != &s && other.second->run_key == key && other.second->phase == PLAYING) ++population;
	// retail_game.gd _create_world: a mission room (every room here) comes
	// without the arrival invulnerability, invultime 0, for quick_on(id):
	// multiplayer, the player's own /quick, else /quickserv for an admin;
	// Singleplayer, the save's quick_mode (USER-REQUESTED 2026-11-10)
	const bool quick = options.max_clients > 1
			? (player_quick.has(s.id) ? bool(player_quick[s.id]) : server_quick && rights.is_admin(rights_client(s)))
			: bool(Dictionary(s.character.get("_simulator", Dictionary())).get("quick_mode", false));
	if (quick) UtilityFunctions::print("RETAIL_QUICK_ARRIVAL ", s.id, " ", map_id, "@", role, "@", entry, " invultime=0");
	if (stream.room) stream.room->set_hidden_mode(room_lists_negative(key, &s));
	const Dictionary document = stream.egy_boss ? stream.egy_boss->create_world(s.id, spawn, quick, population, int64_t(now_ms())) :
			stream.with([&](auto &room) { return room.create_world(s.id, spawn, quick, population); });
	// TravelRules.portal_entry: a mission entered from outside it (the hub, a
	// Home, another mission), not a door between one run's rooms
	bool portal_entry = true;
	if (!s.run_key.empty()) {
		auto from = run_streams.find(s.run_key);
		if (from != run_streams.end()) {
			s.from_map = from->second.map_id;
			portal_entry = from->second.map_id != map_id;
		}
	}
	if (s.run_key != key) death_arrival(s, String::bs_from_utf8(key));
	if (s.phase == CLOSED) return false;
	s.portal_entry = portal_entry;
	s.arrived_ms = -1;
	s.in_hub = false;
	s.home_owner = 0;
	s.run_key = key;
	s.run_spawn = spawn;
	s.run_document = document;
	reset_world_client(s);
	send_message(s, 21, "LoadPVid", object({ { "pvid_", stream.with([](auto &room) { return room.art_pvid(); }) } }));
	++s.pending_art;
	UtilityFunctions::print("RETAIL_TRAVEL ", s.id, " ", map_id, "@", role, "@", entry, " room=", String::bs_from_utf8(key));
	return true;
}

// retail_game.gd locations[id]: the room a player is in (its run room's
// key, its Home's, else Eschaton)
String Hub::room_here(const Session &s) const {
	if (s.home_owner > 0) {
		auto home = homes.find(s.home_owner);
		if (home != homes.end()) return home->second.room->key();
	}
	return s.run_key.empty() ? String("eschaton") : String::bs_from_utf8(s.run_key);
}

// retail_game.gd _start_homing ([H]; lane R's PlayRules.start_homing): Home at
// once in a safe world or inside the arrival window, else the countdown
void Hub::start_homing(Session &s) {
	Dictionary record = hub_record;
	String map = "eschaton";
	if (s.home_owner > 0) {
		auto home = homes.find(s.home_owner);
		if (home == homes.end()) return;
		record = home->second.room->record();
		map = "home";
	} else if (!s.run_key.empty()) {
		auto stream = run_streams.find(s.run_key);
		if (stream == run_streams.end()) return;
		record = stream->second.with([](auto &room) { return room.record(); });
		map = stream->second.map_id;
	}
	const Dictionary state = get_player(s);
	const Dictionary room = record.get("room", Dictionary());
	const Dictionary ctx = object({ { "id", s.id }, { "now", int64_t(now_ms()) }, { "key", room_here(s) },
			{ "map", String(room.get("current_map", map)) }, { "data", record.get("data", Dictionary()) },
			{ "portal_keys", options.max_clients > 1 }, { "arrived_ms", s.arrived_ms >= 0 ? Variant(s.arrived_ms) : Variant() },
			// is_spark: a character of type 0
			{ "spark", int64_t(Dictionary(s.character.get("charprops", Dictionary())).get("type", (int64_t)0)) == 0 },
			{ "health", int64_t(state.get("hitpoints_", (int64_t)0)) } });
	const standalone::RetailPlay::Result result = standalone::RetailPlay::start_homing(homing, ctx);
	if (!result.ok) return;
	for (int64_t i = 0; i < result.actions.size(); ++i) {
		const Array a = result.actions[i];
		const String kind = a.is_empty() ? String() : String(a[0]);
		if (kind == "log") UtilityFunctions::print(a[1]);
		else if (kind == "travel" && !enter_home(s)) send_chat(s, "Your Home is not available on this server yet.", true);
	}
}

// retail_game.gd _finish_homing (each tick): a countdown that ran out goes
// Home; one whose player left its room first is dropped
void Hub::homing_tick() {
	Dictionary locations;
	std::map<int64_t, Session *> players;
	for (auto &entry : clients) {
		Session &p = *entry.second;
		if (p.phase == PLAYING || p.phase == LOADING_ART || p.phase == CREATING_WORLD) {
			locations[p.id] = room_here(p);
			players[p.id] = &p;
		}
	}
	const standalone::RetailPlay::Result result = standalone::RetailPlay::homing_due(homing, locations, int64_t(now_ms()));
	if (!result.ok) return;
	for (int64_t i = 0; i < result.actions.size(); ++i) {
		const Array a = result.actions[i];
		if (a.size() < 3 || String(a[0]) != "travel") continue;
		auto p = players.find(int64_t(a[1]));
		if (p == players.end() || p->second->phase == CLOSED) continue;
		UtilityFunctions::print("RETAIL_HOMING_DONE ", p->first);
		if (!enter_home(*p->second)) send_chat(*p->second, "Your Home is not available on this server yet.", true);
	}
}

// retail_game.gd _travel(id, "home"): the owner's Home (lane R's HomeRoom,
// opened once per owner), its feet by where the player comes from, _sync_home,
// the CreateWorld at the trip, the "home" art first
bool Hub::enter_home(Session &s, int64_t owner_id, std::optional<Vector2> at) {
	if (!home_data_loaded) {
		home_data_loaded = true;
		std::string error;
		if (!standalone::HomeRoom::load_data(bs::compat::project_dir() + "/../native/standalone/data/home_tables.json", &error))
			UtilityFunctions::print("RETAIL_HOME unavailable: ", String::bs_from_utf8(error));
	}
	if (!standalone::HomeRoom::data_loaded()) return false;
	if (owner_id <= 0) owner_id = s.id;
	HomeStream &home = homes[owner_id];
	if (!home.room) {
		home.room = std::make_unique<standalone::HomeRoom>();
		// R37: a single-client server's Home has no shell stations
		if (!home.room->open(owner_id, options.max_clients > 1)) {
			homes.erase(owner_id);
			return false;
		}
	}
	String from = "eschaton";
	if (!s.run_key.empty()) {
		auto room = run_streams.find(s.run_key);
		if (room != run_streams.end()) from = room->second.map_id;
	}
	const Vector2 spawn = at.value_or(home.room->spawn_feet(from));
	if (s.home_owner != owner_id) death_arrival(s, home.room->key());
	if (s.phase == CLOSED) return false;
	if (Session *owner = session_by_id(owner_id)) home.room->sync(owner->character, owner->module_info);
	s.run_document = home.room->create_world(s.id, spawn, int64_t(now_ms()));
	if (OS::get_singleton()->get_environment("BARSTEAK_HOME_TARGETS") == "1") {
		// (tools/home_bay_check.py: the bays' press boxes, px)
		const Dictionary targets = Dictionary(home.room->record().get("targets", Dictionary()));
		const Array keys = targets.keys();
		for (int64_t i = 0; i < keys.size(); ++i) {
			const Dictionary t = targets[keys[i]];
			if (!t.has("switch_shell_slot") || t.get("box", Variant()).get_type() != Variant::RECT2) continue;
			const Rect2 b = t["box"];
			UtilityFunctions::print("RETAIL_HOME_BAY ", int64_t(t["switch_shell_slot"]), " ", b.position.x, " ", b.position.y, " ", b.size.x, " ", b.size.y);
		}
	}
	s.in_hub = false;
	s.run_key.clear();
	s.home_owner = owner_id;
	s.portal_entry = false;
	s.arrived_ms = -1;
	s.run_spawn = spawn;
	reset_world_client(s);
	send_message(s, 21, "LoadPVid", object({ { "pvid_", home.room->art_pvid() } }));
	++s.pending_art;
	UtilityFunctions::print("RETAIL_TRAVEL ", s.id, " home room=", home.room->key());
	return true;
}

// The Homes each frame and their publications every 50 ms (the run rooms' rule)
void Hub::home_tick() {
	static const double publish_s = []() {
		String v = OS::get_singleton()->get_environment("BARSTEAK_PUBLISH_MS");
		return v.is_valid_float() ? std::max(0.02, v.to_float() / 1000.0) : 0.05;
	}();
	for (auto &entry : homes) {
		HomeStream &home = entry.second;
		std::vector<Session *> here;
		for (Session *p : sessions_by_id())
			if (p->home_owner == entry.first && p->phase == PLAYING) here.push_back(p);
		if (here.empty()) {
			home.frame_usec = 0;
			continue;
		}
		home.room->frame(world_dt());
		const Array notes = home.room->take_notes();
		for (int64_t i = 0; i < notes.size(); ++i) UtilityFunctions::print("RETAIL_HOME_NOTE ", entry.first, " ", Dictionary(notes[i]).get("kind", ""));
		const uint64_t usec = Time::get_singleton()->get_ticks_usec();
		const double dt = home.frame_usec == 0 ? 0.0 : double(usec - home.frame_usec) / 1e6;
		home.frame_usec = usec;
		home.clock += dt;
		if (home.clock < publish_s - 0.0085) continue;
		const int64_t credit = int64_t(std::llround(home.clock * 1000.0));
		home.clock -= double(credit) / 1000.0;
		Dictionary objects = home.room->publish(int64_t(now_ms()));
		publish_placed_chests(home.room->key(), objects);
		for (Session *p : here)
			if (p->phase == PLAYING) publish_home(home, *p, objects, credit);
		home.previous = objects;
		++home.publications;
	}
}

// A Home's publication uses each client's view of the shared room.
void Hub::publish_home(HomeStream &home, Session &s, const Dictionary &objects, int64_t dt) {
	String error;
	PackedByteArray payload = encode_world_delta(s.environment, objects, dt, error, Dictionary());
	if (!error.is_empty()) return fail(s, error);
	s.environment = objects;
	s.environment_epoch = home.publications + 1;
	const uint64_t at = now_ms();
	if (!s.state_requests.empty() && at - s.state_requests.front().sent > 3000) s.state_requests.clear();
	if (s.state_request_open(6)) {
		payload.append(0x80);
		payload.append(0x02);
		payload.append(0x01);
		s.state_requests.push_back({ at, objects });
		++s.state_requested;
	}
	send(s, 12, payload);
	replicate_peers(s, dt);
}

// retail_game.gd _travel(id, "eschaton") from a run: the hub's art, then its
// world (send_hub_world, the mission's portal as the feet) on the ack
void Hub::return_to_hub(Session &s) {
	death_arrival(s, "eschaton");
	if (s.phase == CLOSED) return;
	auto from = run_streams.find(s.run_key);
	s.from_map = s.home_owner > 0 ? String("home") : from != run_streams.end() ? from->second.map_id : String();
	s.home_owner = 0;
	s.portal_entry = false;
	s.arrived_ms = -1;
	s.run_key.clear();
	s.run_document = Dictionary();
	s.in_hub = false;
	reset_world_client(s);
	send_message(s, 21, "LoadPVid", object({ { "pvid_", "lobby" } })); // room.trip_art("eschaton")
	++s.pending_art;
	UtilityFunctions::print("RETAIL_TRAVEL ", s.id, " eschaton from=", s.from_map);
}

// StarBreakServer::enter_world: a new world, with the same session and kit.
void Hub::reset_world_client(Session &s) {
	++s.world_arrival;
	s.reply_rows.rows.clear();
	s.environment = Dictionary();
	s.shared_stream = false;
	s.state_requests.clear();
	s.peer_states.clear();
	s.peer_shots.clear();
	s.native_state.clear();
	s.pending_pose.clear();
	s.play_books.erase("held_presses");
	s.pose_box = Rect2();
	s.relay_clock = -1;
	s.relay_sample = 0;
	s.character_sync_pending = false;
	forget_reports(s);
	s.phase = LOADING_ART;
	s.pending_create = 0;
}

Hub::Session *Hub::session_of_player(int64_t objid) {
	// the player's kernel object: 1000000 + its client id (run_tick)
	return session_by_id(objid - 1000000);
}

Hub::Session *Hub::session_by_id(int64_t id) {
	auto found = clients.find(id);
	return found == clients.end() || found->second->phase == CLOSED ? nullptr : found->second.get();
}

// The trip's CreateWorld (built at the trip); then the sub-world and, on its
// ack, the player (send_player at the room's spawn)
void Hub::send_run_world(Session &s) {
	auto stream = run_streams.find(s.run_key);
	if ((s.home_owner == 0 && stream == run_streams.end()) || s.run_document.is_empty()) return fail(s, "Run room is gone");
	const Dictionary document = s.run_document;
	s.run_document = Dictionary();
	Dictionary server = Dictionary(document.get("worldstate", Dictionary())).get("serverworld", Dictionary());
	const Array rows = server.get("obj", Array());
	Dictionary known;
	// the room's CreateWorld-only rows (the Graveyard arena's scene): in the
	// client's world, never in its view, so no publication's diff walks them
	const Dictionary fixed = stream != run_streams.end() && stream->second.egy_boss ? stream->second.egy_boss->fixed() : Dictionary();
	if (stream != run_streams.end()) {
		Dictionary by_id;
		for (int64_t i = 0; i < rows.size(); ++i) {
			Dictionary row = rows[i];
			const Variant id = row["objid"];
			const Dictionary props = row["props"];
			// a steered zombie where its law has it now (Steering::current: the
			// room's last row may lag its place while its law runs on)
			if (props.has("steered")) {
				const Dictionary now = stream->second.steering.current(int64_t(id));
				if (!now.is_empty()) row["props"] = now;
				else if (stream->second.previous.has(id)) row["props"] = stream->second.previous[id];
			}
			by_id[id] = row["props"];
		}
		const zombie_interest::Crowd crowd(by_id, zombie_interest::budget(), s.compact_rows);
		if (crowd.limited()) {
			const Array gone = crowd.left_out(s.run_spawn * 512.0f, Dictionary());
			Dictionary omit;
			for (int64_t i = 0; i < gone.size(); ++i) omit[gone[i]] = true;
			Array kept;
			for (int64_t i = 0; i < rows.size(); ++i)
				if (!omit.has(Dictionary(rows[i])["objid"])) kept.append(rows[i]);
			server["obj"] = kept;
		}
	}
	FieldTable &table = field_table(*codec->get_layouts());
	const Array filtered = server.get("obj", Array());
	for (int64_t i = 0; i < filtered.size(); ++i) {
		Dictionary row = filtered[i];
		const Dictionary props = row["props"];
		Dictionary wire = protocol_props(table, props);
		row["props"] = wire;
		if (props.has("law_origin")) {
			wire = wire.duplicate();
			wire["law_origin"] = props["law_origin"];
		}
		if (!fixed.is_empty() && fixed.has(row["objid"])) continue;
		known[row["objid"]] = wire;
	}
	PackedByteArray protobuf = codec->encode("CreateWorld", document);
	PackedByteArray compressed = StarBreakProtocol::compress_world(protobuf);
	if (!codec->get_error().is_empty() || compressed.is_empty()) {
		String error = "Could not encode the run world: " + codec->get_error();
		codec->reset();
		return fail(s, error);
	}
	send(s, 10, compressed);
	++s.pending_create;
	send_message(s, 12, "Delta", object({ { "createsubworld_", object({ { "worldid_", (int64_t)1 } }) } }));
	if (s.phase == CLOSED) return;
	s.phase = CREATING_WORLD;
	// StarBreakServer::enter_world: the client's view is its CreateWorld's rows
	s.environment = known;
	s.environment_epoch = 0;
	s.shared_stream = false;
}

// retail_game.gd _close_empty_rooms: an art/world handshake occupies its
// destination immediately. Other rooms in that instance, and empty rooms
// whose timed portal still takes players, stay cached but frozen.
// USER-STATED 2026-11-30: a room with no players that players cannot reach
// without commands is deleted. Reachable: a player in another room of the
// same instance (its doors and portals), or an open hub portal into it. A
// portal a command opened (/map: command_travel) shows in no hub gate, so it
// keeps nothing; once the instance is empty its rooms close and the next
// /map builds a fresh one.
void Hub::close_empty_rooms(int64_t now) {
	const Dictionary portals = portal_book.get("portals", Dictionary());
	const Array portal_keys = portals.keys();
	std::map<std::string, Dictionary> by_instance, reachable_by_instance;
	for (int64_t i = 0; i < portal_keys.size(); ++i) {
		const String key = portal_keys[i];
		const Dictionary portal = portals[key];
		const String entrance = portal.get("entrance", "");
		const std::string instance = entrance.get_slice("@", 0).bs_utf8() + "#" +
				std::to_string(int64_t(portal.get("instance", int64_t(0))));
		by_instance[instance][key] = portal;
		if (!bool(portal.get("command", false))) reachable_by_instance[instance][key] = portal;
	}
	std::set<std::string> occupied;
	std::set<int64_t> occupied_homes;
	for (auto &entry : clients) {
		const Session &s = *entry.second;
		if (s.phase == CONNECT || s.phase == CLOSED) continue;
		auto room = run_streams.find(s.run_key);
		if (room != run_streams.end()) occupied.insert(room->second.instance);
		if (s.home_owner > 0) occupied_homes.insert(s.home_owner);
	}
	std::set<std::string> retained;
	std::set<std::string> closed;
	for (auto it = run_streams.begin(); it != run_streams.end();) {
		RunStream &stream = it->second;
		const String key = String::bs_from_utf8(it->first);
		auto holds = [&](const std::map<std::string, Dictionary> &book) {
			const auto doors = book.find(stream.instance);
			return options.max_clients > 1 && doors != book.end() &&
					PortalBook::portal_holds(doors->second, PortalBook::instance_of(key), now, 0).booleanize();
		};
		const bool held = holds(reachable_by_instance);
		if (occupied.count(stream.instance) || held) stream.empty_since = -1;
		else if (stream.empty_since < 0) stream.empty_since = now;
		if (stream.empty_since >= 0 && now - stream.empty_since >= EMPTY_ROOM_MS) {
			closed.insert(stream.instance);
			// (a command's portal would have held it before 2026-11-30)
			if (holds(by_instance)) UtilityFunctions::print("RETAIL_ROOM_CLOSED ", key, " (empty; only a command reaches it)");
			else UtilityFunctions::print("RETAIL_ROOM_CLOSED ", key);
			close_room_commands(key);
			it = run_streams.erase(it);
		} else {
			retained.insert(stream.instance);
			++it;
		}
	}
	for (auto it = run_instances.begin(); it != run_instances.end();) {
		if (retained.count(it->first)) ++it;
		else it = run_instances.erase(it);
	}
	for (const std::string &instance : closed) {
		const auto doors = by_instance.find(instance);
		if (retained.count(instance) || doors == by_instance.end()) continue;
		const Array keys = doors->second.keys();
		for (int64_t i = 0; i < keys.size(); ++i) {
			const Array actions = PlayRules::close_portal(portals, keys[i], "empty", !gates.is_null(), now);
			for (int64_t j = 0; j < actions.size(); ++j) {
				const Array action = actions[j];
				if (String(action[0]) == "log") UtilityFunctions::print(action[1]);
				else if (String(action[0]) == "gate_close") gates->close(int64_t(action[1]), action[2], int64_t(action[3]));
			}
		}
	}
	static const bool close_hubs = OS::get_singleton()->get_environment("BARSTEAK_CLOSE_HUBS") == "1";
	for (auto it = homes.begin(); it != homes.end();) {
		HomeStream &home = it->second;
		if (occupied_homes.count(it->first) || (!close_hubs && session_of_player(1000000 + it->first))) home.empty_since = -1;
		else if (home.empty_since < 0) home.empty_since = now;
		if (home.empty_since >= 0 && now - home.empty_since >= EMPTY_ROOM_MS) {
			UtilityFunctions::print("RETAIL_ROOM_CLOSED ", home.room->key());
			close_room_commands(home.room->key());
			it = homes.erase(it);
		} else ++it;
	}
}

// BARSTEAK_ROOM_STEP60: the rooms whose world tick runs as 1/60 s sub-steps
// (the 60 Hz world's frames, each with its shield pass) instead of one frame
// of world_dt. A comma list of "all", a room kind (kernel: the kernel's run
// rooms; graveyard: the Graveyard runs' rooms with their EgyFight; ma; hive;
// egy_boss; sc; godot) or a map ("etl_run", "etl_run@mid"). Unset: every room
// takes the whole tick, its modules' own 50 ms paths, as the Godot room hosts
// at 20 Hz (research/docs/WORLD_HZ_20.md); "none" the same.
int Hub::room_substeps(const RunStream &stream) const {
	const int whole = fullrun::step60::count(world_dt());
	if (whole <= 1) return 1;
	static const PackedStringArray listed = OS::get_singleton()->get_environment("BARSTEAK_ROOM_STEP60").replace(" ", "").split(",", false);
	if (listed.is_empty()) return 1;
	const char *kind = "godot";
	if (stream.room) kind = stream.room->egy_room() ? "graveyard" : "kernel";
	else if (stream.ma_room) kind = "ma";
	else if (stream.hive_room) kind = "hive";
	else if (stream.egy_boss) kind = "egy_boss";
	else if (stream.sc_room) kind = "sc";
	const String base = stream.map_id.get_slice("@", 0);
	for (int64_t i = 0; i < listed.size(); ++i) {
		const String token = listed[i];
		if (token == "all" || token == kind || token == base || token == base + "@" + stream.role) return whole;
	}
	return 1;
}

// The run rooms each world tick (Options.world_hz, 20 by default): the
// room's physics frame with its players' rows, its messages and notes, then
// its publication every 50 ms (the hub's clock rule) and the sounds after it
void Hub::run_tick() {
	static const double publish_s = []() {
		String v = OS::get_singleton()->get_environment("BARSTEAK_PUBLISH_MS");
		return v.is_valid_float() ? std::max(0.02, v.to_float() / 1000.0) : 0.05;
	}();
	// A trip can move players or open a stream as notes are handled.
	std::vector<std::string> keys;
	std::map<std::string, std::vector<Session *>> playing;
	for (Session *p : sessions_by_id())
		if (p->phase == PLAYING && !p->run_key.empty()) playing[p->run_key].push_back(p);
	// each room's players (main thread: the sessions)
	std::map<std::string, Array> players;
	std::map<std::string, std::vector<std::string>> by_instance;
	const int64_t shield_now = int64_t(now_ms());
	for (auto &[key, stream] : run_streams) {
		auto occupants = playing.find(key);
		if (occupants == playing.end()) {
			stream.frame_usec = 0;
			continue;
		}
		if (stream.substeps == 0) {
			stream.substeps = room_substeps(stream);
			if (stream.substeps > 1)
				UtilityFunctions::print("RETAIL_ROOM_STEP60 ", String::bs_from_utf8(key), " substeps=", int64_t(stream.substeps), " (BARSTEAK_ROOM_STEP60)");
		}
		keys.push_back(key);
		by_instance[stream.instance].push_back(key);
		Array &rows = players[key];
		// a Graveyard room's shield pass (lane R's ShieldPlay on lane W's
		// egy_shield_*): each player's shields from its report, in the
		// room's order (RetailPlayer.update_native's _shield_rel, its feet,
		// get_player_shields)
		auto *fight = stream.egy_room();
		const bool shields = !shield_tables.is_empty() && fight;
		stream.shield_players = Array();
		stream.shield_now = shield_now;
		if (shields && !fight->shield_at_end) {
			RunStream *at = &stream;
			fight->shield_at_end = [at](::egymob::Shot &shot) {
				// ShieldBlock.taken_at_end in the step that carried the shot
				// through a shield: the same frame as this frame's tick
				const int64_t oid = standalone::EGY_SHOT_IDS + shot.id;
				const Variant took = ShieldPlay::taken_at_end(at->shield_book, at->shield_players, oid, Dictionary(),
						at->shield_frame, at->shield_now, standalone::egy_bullet_info(shot));
				if (!(took.get_type() == Variant::ARRAY ? !Array(took).is_empty() : took.booleanize())) return false;
				shot.shield_meta = true;
				shot.shield_hold();
				++at->shield_takes;
				return true;
			};
		}
		for (Session *p : occupants->second) {
			const Dictionary state = get_player(*p);
			if (state.is_empty()) continue;
			// the player's kernel object: a stable id per client (Godot uses its
			// stand-in's instance id, never sent on the wire)
			const String name = p->character.get("username", "");
			Dictionary row = stream.room ? standalone::RetailRunRoom::player_row(1000000 + p->id, name, state)
						: stream.ma_room ? standalone::MaRunRoom::player_row(1000000 + p->id, name, state)
						: stream.hive_room ? standalone::HiveRoom::player_row(1000000 + p->id, name, state)
						: stream.egy_boss ? standalone::EgyBossRoom::player_row(1000000 + p->id, name, state)
						: stream.sc_room ? standalone::ScFightRoom::player_row(1000000 + p->id, name, state)
										 : standalone::GodotRunRoom::player_row(1000000 + p->id, name, state);
			if (stream.room || stream.egy_boss) {
				// what a Graveyard fight reads of the stand-in besides its box
				// (egy-bugs, 2026-11-29): its net_view_s meta (retail_game.gd
				// _state: multiplayer only, PlayRules' smoothed rtt + buffer +
				// 75 ms), which EgyFight.view_delay takes off the enemies'
				// measured 275 ms late view; without it the missiles, lizards
				// and drones saw a remote player 275 ms late ON TOP of its
				// network (USER-REPORTED 2026-11-21 and again 2026-11-29: the
				// seeking "laggy, and swing too wide", "not really working
				// still").
				const StringName view_key("net_view_s");
				if (p->play_books.has(view_key)) row["view_s"] = p->play_books[view_key];
			}
			// is_enemy_targetable for every room (retail_player.gd: not downed,
			// not hidden by /invis; the rooms give their kernels, controllers
			// and fights only such players, WorldHost.players_for_controller),
			// and never a Spark (retail_game.gd is_spark: charprops type 0).
			// USER-REPORTED 2026-11-29: "enemies still target the player if
			// they are a spark. This shouldn't happen"; USER-STATED 2026-10-07
			// (net.gd on_local_death): a Spark "flies, nothing hurts or targets
			// it". (The GDScript marks only the death room's stand-in "downed";
			// a Spark's stand-in in the next room was a target again: INFERRED
			// a gap, closed here by the Spark itself.)
			const bool spark = int64_t(Dictionary(p->character.get("charprops", Dictionary())).get("type", int64_t(0))) == 0;
			row["targetable"] = bool(row.get("targetable", true)) && !spark && !p->downed && !hidden_players.has(p->id);
			rows.append(row);
			if (shields) {
				// retail_player.gd update_native_script: the feet from the box
				const Vector2 size = Vector2(real_t(double(state.get("wmp_", int64_t(7680)))), real_t(double(state.get("hmp_", int64_t(17920))))) / 512.0;
				const Vector2 feet = Vector2(real_t(double(state.get("xmp_", int64_t(0)))), real_t(double(state.get("ymp_", int64_t(0))))) / 512.0 +
						Vector2(size.x * 0.5f, size.y);
				stream.shield_players.append(object({ { "rel", ShieldPlay::shield_rel(state, shield_tables) }, { "feet", feet },
						{ "construct", player_shields(*p) }, { "present", true },
						{ "downed", int64_t(state.get("hitpoints_", int64_t(150))) <= 0 } }));
			}
		}
	}
	if (keys.empty()) return;
	// the frames: each run instance's rooms one task (they share its kernel),
	// the instances side by side on the room pool (server/room_pool.hpp)
	if (!room_pool) {
		const char *v = std::getenv("BARSTEAK_ROOM_THREADS");
		const int hardware = int(std::thread::hardware_concurrency());
		const int threads = v != nullptr ? std::max(0, std::atoi(v)) : std::min(8, std::max(0, hardware / 2 - 1));
		room_pool = std::make_unique<RoomPool>(threads);
		UtilityFunctions::print("RETAIL_ROOM_POOL threads=", threads + 1, " (the main thread too)");
	}
	std::vector<std::function<void()>> tasks;
	for (auto &group : by_instance) {
		const std::vector<std::string> *rooms = &group.second;
		tasks.push_back([this, rooms, &players]() {
			for (const std::string &key : *rooms) {
				RunStream &stream = run_streams.at(key);
				const Array &rows = players.at(key);
				const bool shields = !stream.shield_players.is_empty();
				// the room's physics frame: one of world_dt (the Godot room
				// hosts' 20 Hz _physics_process; each module keeps its 60 Hz
				// results by its own 50 ms path), or, for a room listed in
				// BARSTEAK_ROOM_STEP60, that many 1/60 s frames
				const int substeps = std::max(1, stream.substeps);
				const double dt = world_dt() / double(substeps);
				for (int sub = 0; sub < substeps; ++sub) {
					if (shields) ++stream.shield_frame;
					stream.with([&](auto &room) { room.frame(rows, dt); });
					if (shields) {
						// each RetailPlayer's _physics_process shield pass over the
						// room's shots, after their step (INFERRED order: the
						// players' and the shots' _physics_process share a frame)
						auto &fight = *stream.egy_room();
						const Array actions = ShieldPlay::tick(stream.shield_book, stream.shield_players, standalone::egy_shield_shots(fight), stream.shield_frame,
								stream.shield_now);
						if (!actions.is_empty()) {
							standalone::egy_shield(fight, actions);
							for (int64_t i = 0; i < actions.size(); ++i) {
								const String what = Array(actions[i])[0];
								if (what == "shield_take") ++stream.shield_takes;
								else if (what == "shield_end") ++stream.shield_ends;
							}
						}
					}
				}
				if (!stream.egy_boss) stream.with([](auto &room) { room.take_effects(); });
				stream.with([](auto &room) { room.take_commands(); }); // (not yet: the kernel's warps)
			}
		});
	}
	const uint64_t frames_at = Time::get_singleton()->get_ticks_usec();
	room_pool->run(tasks);
	phase_usec[1] += Time::get_singleton()->get_ticks_usec() - frames_at;
	for (const std::string &key : keys) {
		auto found = run_streams.find(key);
		if (found == run_streams.end()) continue;
		RunStream &stream = found->second;
		if (stream.shield_takes > 0 || stream.shield_ends > 0) {
			// the shield pass's takes and ends (retail_game.gd RETAIL_SHIELD_HELD's count)
			UtilityFunctions::print("RETAIL_SHIELD ", String::bs_from_utf8(key), " takes=", stream.shield_takes, " ends=", stream.shield_ends);
			stream.shield_takes = stream.shield_ends = 0;
		}
		run_messages(stream, key);
		run_notes(stream, key);
		// The publication's credit is the room's own time: the world_dt it
		// stepped this tick (above), not the wall clock. The client runs the
		// room's laws and move-tos on the Deltas' credited dt, so the two
		// clocks must be one: on a loaded server (ticks over their budget, the
		// world loop dropping what it cannot catch up) wall-time credit ran the
		// clients ahead of the room. MEASURED 2026-11-30 (lab_mid_motion_check
		// --tick-extra-ms=25, 37 ms ticks at 60 Hz): the room at 0.41 of wall
		// time, the client at 1.0; 1,033 of 1,300 Temple-mid zombies drawn
		// inside the map, landings arriving up to 320 px below their floor
		// (USER-REPORTED 2026-11-30: "a column of them pours out below the
		// room", live, 41 ms ticks). Live StarBreak credits its own server
		// time too (Delta dt 50-56 ms, research/docs/NET_SMOOTHNESS.md). A
		// loaded room now plays slower on its clients instead.
		stream.frame_usec = Time::get_singleton()->get_ticks_usec();
		stream.clock += world_dt();
		if (stream.clock < publish_s - 0.0085 && !stream.publish_now) continue;
		stream.publish_now = false;
		const int64_t credit = int64_t(std::llround(stream.clock * 1000.0));
		stream.clock -= double(credit) / 1000.0;
		const uint64_t publish_at = Time::get_singleton()->get_ticks_usec();
		publish_run(stream, key, credit);
		phase_usec[2] += Time::get_singleton()->get_ticks_usec() - publish_at;
	}
}

// retail_game.gd's sinks for a room's effects (RetailRunRoom take_messages):
// a Delta (shake, flash, title) or a chat line to the room's players, or to
// every player of the run instance (a notice)
void Hub::run_messages(RunStream &stream, const std::string &key) {
	if (stream.egy_boss) {
		const Array sounds = stream.egy_boss->take_effects();
		if (sounds.is_empty()) return;
		Array updates;
		for (int64_t i = 0; i < sounds.size(); ++i) {
			const Array sound = sounds[i];
			const String name = sound[1], source = sound[2];
			// _egy_sound: the client already plays these hits from the receiver's sound prefix.
			if (name.ends_with("hit") && (source == "mob" || source == "weakspot")) continue;
			const Vector2 at = sound[4];
			updates.append(object({ { "playsound", object({ { "soundname", "hulk." + name },
					{ "wx", int64_t(std::llround(double(at.x) * 2.0)) }, { "wy", int64_t(std::llround(double(at.y) * 2.0)) } }) } }));
		}
		if (updates.is_empty()) return;
		const Dictionary delta = object({ { "worldupdate", object({ { "worldid", int64_t(1) }, { "generalupdates", updates } }) } });
		for (Session *p : sessions_by_id())
			if (p->phase == PLAYING && p->run_key == key) send_message(*p, 12, "Delta", delta);
		return;
	}
	if (!stream.room) return;
	const Array messages = stream.room->take_messages();
	for (int64_t i = 0; i < messages.size(); ++i) {
		const Dictionary message = messages[i];
		const bool run_wide = String(message.get("scope", "room")) == "run";
		for (Session *p : sessions_by_id()) {
			if (p->phase != PLAYING || p->run_key.empty()) continue;
			if (run_wide) {
				auto in = run_streams.find(p->run_key);
				if (in == run_streams.end() || in->second.instance != stream.instance) continue;
			} else if (p->run_key != key) continue;
			if (message.has("delta")) send_message(*p, 12, "Delta", message["delta"]);
			else if (message.has("chat")) send_message(*p, 20, "Chat", message["chat"]);
		}
	}
}

// A room's notes (take_notes): its trips into another room of the run or out
// of it (retail_room.gd travel_to / retail_leave -> retail_game.gd _travel),
// the win, a boss's fall
void Hub::run_notes(RunStream &stream, const std::string &key) {
	const Array notes = stream.with([](auto &room) { return room.take_notes(); });
	run_chests_frame(stream, key, notes);
	const int64_t instance = String::bs_from_utf8(stream.instance).get_slice("#", 1).to_int();
	for (int64_t i = 0; i < notes.size(); ++i) {
		const Dictionary note = notes[i];
		const String kind = note.get("kind", "");
		if (kind == "travel") {
			Session *p = session_of_player(note.get("player", (int64_t)0));
			if (p == nullptr || p->run_key != key || p->phase != PLAYING) continue;
			String map = stream.map_id, role, entry = "default";
			bool hub = false;
			if (stream.room) {
				// RetailRunRoom: WorldRunState.move moved the room's cursor; the
				// destination is the run's address (or another mission)
				const String destination = note.get("destination", "");
				if (bool(note.get("mission", false))) {
					if (destination == "eschaton" || destination == "lobby" || destination == "home") hub = true;
					else {
						map = destination.get_slice("@", 0);
						role = destination.get_slice_count("@") > 1 ? destination.get_slice("@", 1) : String("entry");
						entry = destination.get_slice_count("@") > 2 ? destination.get_slice("@", 2) : String("default");
					}
				} else {
					role = note.get("role", destination.get_slice("@", 1));
					entry = note.get("entry", destination.get_slice("@", 2));
				}
			} else {
				// GodotRunRoom: FullRun._travel_tail_script with the link
				const Dictionary link = note.get("link", Dictionary());
				const String target = link.get("destination", "");
				if (target == "home" || target == "lobby" || target == "eschaton") hub = true;
				else {
					role = target;
					entry = link.get("entry", "default");
				}
			}
			if (hub) {
				exit_run(*p);
				continue;
			}
			if (role.is_empty() || !enter_run(*p, map, role, entry, instance)) {
				UtilityFunctions::print("RETAIL_TRAVEL_REFUSED ", p->id, " ", map, "@", role, "@", entry);
				send_chat(*p, "That room is not on this server yet.", true);
			}
		} else if (kind == "leave") {
			// out of the run: retail_room.gd retail_leave (everyone the note
			// names; a Godot run's leave names nobody: whoever is in the room)
			const int64_t objid = note.get("player", (int64_t)0);
			for (Session *p : sessions_by_id()) {
				if (p->run_key != key || p->phase != PLAYING) continue;
				if (objid != 0 && p->id != objid - 1000000) continue;
				exit_run(*p);
			}
		} else if (kind == "victory") {
			Dictionary record = stream.with([](auto &room) { return room.record(); });
			record["boss_defeated_at"] = int64_t(now_ms());
			// a Godot-driven or lane MA room's chest (WorldHost._victory_chest):
			// at chest_feet (the Patriarch's), else where the boss fell, else the
			// first player's feet; then the win
			if (!stream.room && stream.chests && !stream.map_id.ends_with("_run")) {
				// a mission's or Godot fight room's (lane IP's IP24 victory_drop:
				// WorldHost._victory_chest's boss or midboss chest by the map, at
				// its recorded spot, else where the boss fell if the room holds
				// it, else the first player's feet)
				Vector2 fallen(INFINITY, INFINITY);
				const Variant chest_feet = note.get("chest_feet", Variant());
				if (chest_feet.get_type() == Variant::VECTOR2 && Vector2(chest_feet).is_finite()) fallen = chest_feet;
				else if (note.get("fallen_feet", Variant()).get_type() == Variant::VECTOR2) fallen = note["fallen_feet"];
				else if (note.get("fallen", Variant()).get_type() == Variant::DICTIONARY) {
					// lane MA's {id, props}: WorldRules.fallen_feet, an enemy of
					// 1000+ hit points (most_hitpoints: its row's maxhp, INFERRED)
					const Dictionary props = Dictionary(note["fallen"]).get("props", Dictionary());
					const int64_t most = int64_t(props.get("maxhp", props.get("hp", (int64_t)0)));
					if (int64_t(props.get("ownertype", (int64_t)0)) == 2 && most >= 1000 && props.has("xmp") && props.has("ymp"))
						fallen = Vector2(real_t(double(props["xmp"]) + double(props.get("wmp", (int64_t)0)) * 0.5),
										 real_t(double(props["ymp"]) + double(props.get("hmp", (int64_t)0)))) / 512.0;
				}
				standalone::ChestRoomView view;
				if (stream.ma_room) view = stream.ma_room->chest_view();
				else view.bounds = Rect2(-1e7, -1e7, 2e7, 2e7); // (lane MB's rooms keep no bounds; INFERRED: any spot holds)
				for (Session *p : sessions_by_id())
					if (p->run_key == key && p->phase == PLAYING) {
						view.player_feet = p->pose_box.position + Vector2(p->pose_box.size.x * real_t(0.5), p->pose_box.size.y);
						break;
					}
				const int64_t n = stream.chests->victory_drop(view, fallen, int64_t(hub_rng->randi()), int64_t(hub_rng->randi()));
				UtilityFunctions::print("RETAIL_RUN_CHEST victory ", stream.map_id, "@", stream.role, " #", n);
			} else if (!stream.room && stream.chests) {
				Variant feet = note.get("chest_feet", Variant());
				if (feet.get_type() != Variant::VECTOR2) feet = note.get("fallen_feet", Variant());
				if (feet.get_type() != Variant::VECTOR2) {
					for (Session *p : sessions_by_id())
						if (p->run_key == key && p->phase == PLAYING) {
							feet = p->pose_box.position + Vector2(p->pose_box.size.x * real_t(0.5), p->pose_box.size.y);
							break;
						}
				}
				if (feet.get_type() == Variant::VECTOR2) {
					const int64_t n = stream.chests->drop(feet, stream.role == "boss", int64_t(hub_rng->randi()), int64_t(hub_rng->randi()));
					UtilityFunctions::print("RETAIL_RUN_CHEST dropped ", stream.map_id, "@", stream.role, " #", n, " at ", feet);
				}
			}
			boss_win(stream, key, note);
		} else if (kind == "say") {
			// an encounter's line: everyone in the room, enemy chat (CHAT_ENEMY 2)
			for (Session *p : sessions_by_id())
				if (p->run_key == key && p->phase == PLAYING)
					send_message(*p, 20, "Chat", object({ { "username", String(note.get("speaker", "")) }, { "message", String(note.get("text", "")) },
														  { "chattype", (int64_t)2 } }));
		} else if (kind == "pass_for") {
			// retail_game.gd _personal_pass: the listed players' clients see that
			// object's TERRAINTYPE 0, everyone else the room's own; only changes go out
			const int64_t oid = note.get("id", (int64_t)0);
			const Dictionary objects = stream.with([](auto &room) { return Dictionary(room.store().get("objects", Dictionary())); });
			const int64_t shared = int64_t(Dictionary(objects.get(oid, Dictionary())).get("terraintype", (int64_t)0));
			Dictionary listed;
			const Array players = note.get("players", Array());
			for (int64_t j = 0; j < players.size(); ++j) {
				const int64_t who = players[j];
				listed[who >= 1000000 ? who - 1000000 : who] = true;
			}
			Dictionary sent = stream.personal_pass.get(oid, Dictionary()), next;
			for (Session *p : sessions_by_id()) {
				if (p->run_key != key) continue;
				const int64_t want = listed.has(p->id) ? 0 : shared;
				const int64_t had = sent.get(p->id, shared);
				if (want != had && p->phase == PLAYING) {
					UtilityFunctions::print("RETAIL_PERSONAL_TERRAIN ", String::bs_from_utf8(key), " oid=", oid, " client=", p->id, " terraintype=", want, " shared=", shared);
					send_message(*p, 12, "Delta", object({ { "worldupdate", object({ { "worldid", (int64_t)1 },
							{ "objectupdates", Array::make(object({ { "objid", oid }, { "modifyprops", object({ { "property", (int64_t)24 }, { "intval", want } }) } })) } }) } }));
				}
				if (want != shared) next[p->id] = want;
			}
			if (next.is_empty()) stream.personal_pass.erase(oid);
			else stream.personal_pass[oid] = next;
		} else if (kind == "boss_fall" || kind == "drop" || kind == "secret_pile" || kind == "chest_due" || kind == "kill") {
			// (not yet: the zone's completion, keys and score; the won room's
			// Eschaton portal row; the drops' pickups)
			UtilityFunctions::print("RETAIL_RUN_NOTE ", String::bs_from_utf8(key), " ", kind);
		}
	}
}

// StarBreakServer::publish_world for a run room (publish_hub's rules)
void Hub::publish_run(RunStream &stream, const std::string &key, int64_t dt) {
	static const int64_t state_outstanding = []() {
		const char *v = std::getenv("BARSTEAK_STATE_OUTSTANDING");
		return v != nullptr ? std::max<int64_t>(1, std::atoll(v)) : (int64_t)6;
	}();
	std::vector<Session *> here;
	for (Session *p : sessions_by_id())
		if (p->run_key == key && p->phase == PLAYING) here.push_back(p);
	if (here.empty()) return;
	if (stream.room) stream.room->set_hidden_mode(room_lists_negative(key));
	// the server's clock: the play loop's credited_at is on it (the room's
	// _refused compares the two)
	Dictionary objects = stream.ma_room ? stream.ma_room->publish(int64_t(here.size()))
										: stream.room ? stream.room->publish(int64_t(here.size()), int64_t(now_ms()))
										: stream.hive_room ? stream.hive_room->publish(int64_t(here.size()), int64_t(now_ms()))
										: stream.egy_boss ? stream.egy_boss->publish(int64_t(here.size()), int64_t(now_ms()))
										: stream.sc_room ? stream.sc_room->publish(int64_t(here.size()), int64_t(now_ms()))
													  : stream.godot_room->publish(int64_t(here.size()), int64_t(now_ms()));
	// the room's chests: offered to each player (CreateLoot), their rows
	if (stream.chests) {
		std::vector<standalone::ChestClient> clients;
		for (Session *p : here) clients.push_back(chest_client(*p));
		stream.chests->offer(clients);
		objects.merge(stream.chests->rows(), true);
		send_chest_loot(*stream.chests, String::bs_from_utf8(key));
	}
	if (stream.loot) {
		Array ids;
		int64_t first_mark = 1;
		for (Session *p : here) {
			if (p->phase != PLAYING) continue;
			if (ids.is_empty()) first_mark = std::max<int64_t>(1, ExtraShells::mark(p->character.get("charprops", Dictionary())));
			ids.append(p->id);
		}
		if (!ids.is_empty()) stream.loot->offer(ids, first_mark);
		run_loot_send(stream, key);
	}
	objects = stream.steering.publish(objects, dt);
	// the crowd budgeted for each kind of client here: full state-reply rows,
	// or a module that writes compact ones (each made once, only for a kind
	// that is here: measuring every row is ~5 % of a crowd room's tick)
	std::optional<zombie_interest::Crowd> crowd, compact_crowd;
	for (Session *p : here) {
		std::optional<zombie_interest::Crowd> &mine = p->compact_rows ? compact_crowd : crowd;
		if (!mine) mine.emplace(objects, zombie_interest::budget(), p->compact_rows);
	}
	// The Dropship arena publishes its own receivers. Its store only holds terrain.
	if (!stream.egy_boss)
		stream.with([](auto &room) { standalone::RetailPlay::store_receivers(room.record(), room.store()); });
	// a Graveyard room's fight: its hurtboxes as the play loop's receivers (lane W's series6)
	if (stream.room) stream.room->egy_receivers();
	const Dictionary reasons = stream.with([](auto &room) { return room.take_removed_reasons(); });
	PackedByteArray shared;
	String shared_error;
	bool shared_built = false;
	Variant shared_hp_keys;
	auto positive_hp_keys = [](const Dictionary &view) {
		static const String hp = "hitpoints";
		Array positive;
		const Array keys = view.keys(), values = view.values();
		for (int64_t i = 0; i < keys.size(); ++i)
			if (int64_t(Dictionary(values[i]).get(hp, int64_t(-1))) > 0) positive.append(keys[i]);
		return positive;
	};
	for (Session *sp : here) {
		Session &s = *sp;
		if (s.phase != PLAYING) continue;
		if (s.shared_stream && stream.publications > 0 && s.environment_epoch != stream.publications) s.shared_stream = false;
		Dictionary view = objects;
		bool limited = false;
		const zombie_interest::Crowd &its_crowd = s.compact_rows ? *compact_crowd : *crowd;
		s.crowd_max = std::max<int64_t>(s.crowd_max, its_crowd.size());
		if (its_crowd.limited()) {
			const Dictionary player = get_player(s);
			Vector2 center = s.run_spawn * 512.0f;
			if (!player.is_empty()) {
				center.x = real_t(double(player.get("xmp_", 0)) + double(player.get("wmp_", 0)) / 2.0);
				center.y = real_t(double(player.get("ymp_", 0)) + double(player.get("hmp_", 0)) / 2.0);
			}
			const Array omitted = its_crowd.left_out(center, s.environment);
			limited = !omitted.is_empty();
			s.crowd_left_out_max = std::max<int64_t>(s.crowd_left_out_max, omitted.size());
			if (limited) {
				view = zombie_interest::without(objects, omitted);
				s.shared_stream = false;
				// a zombie coming into this view is created where its law has it
				// now (Steering::current: the published row may lag its place)
				const Array ids = view.keys();
				for (int64_t i = 0; i < ids.size(); ++i) {
					if (ids[i].get_type() != Variant::INT || s.environment.has(ids[i]) || !stream.steering.has(int64_t(ids[i]))) continue;
					const Dictionary now = stream.steering.current(int64_t(ids[i]));
					if (!now.is_empty()) view[ids[i]] = now;
				}
			}
		}
		PackedByteArray payload;
		if (s.shared_stream && stream.publications > 0) {
			if (!shared_built) {
				shared_built = true;
				shared = encode_world_delta(stream.previous, objects, dt, shared_error, reasons);
			}
			if (!shared_error.is_empty()) {
				fail(s, shared_error);
				continue;
			}
			payload = shared;
		} else {
			String error;
			payload = encode_world_delta(s.environment, view, dt, error, reasons);
			if (!error.is_empty()) {
				fail(s, error);
				continue;
			}
			s.shared_stream = !limited;
		}
		s.environment = view;
		s.environment_epoch = stream.publications + 1;
		const uint64_t at = now_ms();
		if (!s.state_requests.empty() && at - s.state_requests.front().sent > 3000) s.state_requests.clear();
		if (s.state_request_open(state_outstanding)) {
			payload.append(0x80);
			payload.append(0x02);
			payload.append(0x01);
			if (!limited && shared_hp_keys.get_type() == Variant::NIL) shared_hp_keys = positive_hp_keys(view);
			s.state_requests.push_back({ at, view, limited ? Variant(positive_hp_keys(view)) : shared_hp_keys });
			++s.state_requested;
		}
		send(s, 12, payload);
		replicate_peers(s, dt);
	}
	stream.previous = objects;
	++stream.publications;
	if (standalone::room_books_every() > 0 && stream.publications % uint64_t(standalone::room_books_every()) == 0) {
		std::string line = "ROOM_BOOKS hub " + key + " pub=" + std::to_string(stream.publications) + " previous=" + std::to_string(objects.size()) +
				" personal_pass=" + std::to_string(stream.personal_pass.size()) + " mission_damage=" + std::to_string(stream.mission_damage.size()) + " shield_book{" +
				standalone::record_sizes(stream.shield_book) + " }";
		for (Session *sp : here)
			line += " client" + std::to_string(sp->id) + "{ env=" + std::to_string(sp->environment.size()) + " requests=" + std::to_string(sp->state_requests.size()) +
					" peer_states=" + std::to_string(sp->peer_states.size()) + " peer_shots=" + std::to_string(sp->peer_shots.size()) + " native_state=" +
					std::to_string(sp->native_state.size()) + standalone::record_sizes(sp->play_books) + " }";
		UtilityFunctions::print(String::utf8(line.c_str()));
	}
	// retail_game.gd _flush_host_sounds: the room's sounds since the last
	if (stream.room) {
		const Dictionary sounds = stream.room->sound_update(objects);
		if (!sounds.is_empty())
			for (Session *sp : here)
				if (sp->phase == PLAYING) send_message(*sp, 12, "Delta", sounds);
	}
}

// StarBreakServer::encode_world_delta: one Delta from `previous` to `objects`
PackedByteArray Hub::encode_world_delta(const Dictionary &previous, const Dictionary &objects, int64_t dt, String &error,
		const Dictionary &reasons) {
	const fullrun::Layouts &layouts = *codec->get_layouts();
	fullrun::DeltaBatch batch(codec->get_layouts(), 1, dt);
	FieldTable &table = field_table(layouts);
	static const bool fast = OS::get_singleton()->get_environment("BARSTEAK_FAST_DIFF") != "0";
	const Array keys = objects.keys();
	const Array values = objects.values();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Variant &id = keys[i];
		const Dictionary props = values[i];
		const Variant before = previous.get(id, Variant());
		if (before.get_type() != Variant::DICTIONARY) batch.create(id, protocol_props(table, props));
		else property_changes(batch, id, before, props, layouts, dt, true, true, fast);
	}
	// the reason an object went (set_world_events: the gates'), else INTERNAL
	static const Variant internal = "INTERNAL";
	const Array old = previous.keys();
	for (int64_t i = 0; i < old.size(); ++i)
		if (!objects.has(old[i])) batch.destroy(old[i], 1, reasons.get(old[i], internal));
	PackedByteArray payload = codec->encode("Delta", batch.message());
	if (!codec->get_error().is_empty()) {
		error = String("Delta not encodable: ") + codec->get_error();
		codec->reset();
		return PackedByteArray();
	}
	return payload;
}

// StarBreakServer::publish_world for the hub: the clients that hold the
// room's previous publication share one diff; one that does not (its first
// after its CreateWorld) gets its own, then joins. Each is asked for its
// state, up to state_outstanding requests in flight
void Hub::publish_hub(const Dictionary &objects, int64_t dt) {
	static const int64_t state_outstanding = []() {
		const char *v = std::getenv("BARSTEAK_STATE_OUTSTANDING");
		return v != nullptr ? std::max<int64_t>(1, std::atoll(v)) : (int64_t)6;
	}();
	std::map<int64_t, Session *> by_id;
	for (auto &entry : clients) by_id[entry.second->id] = entry.second.get();
	// the events set for this publication (used once)
	const Dictionary reasons = hub_destroy_reasons;
	hub_destroy_reasons = Dictionary();
	PackedByteArray shared;
	String shared_error;
	bool shared_built = false, any = false;
	for (auto &entry : by_id) {
		Session &s = *entry.second;
		if (!s.in_hub || s.phase != PLAYING) continue;
		any = true;
		if (s.shared_stream && hub_publications > 0 && s.environment_epoch != hub_publications) {
			UtilityFunctions::print("STARBREAK_STREAM_RESYNC ", s.id, " eschaton");
			s.shared_stream = false;
		}
		PackedByteArray payload;
		if (s.shared_stream && hub_publications > 0) {
			if (!shared_built) {
				shared_built = true;
				shared = encode_world_delta(hub_previous, objects, dt, shared_error, reasons);
			}
			if (!shared_error.is_empty()) {
				fail(s, shared_error);
				continue;
			}
			payload = shared;
		} else {
			String error;
			payload = encode_world_delta(s.environment, objects, dt, error, reasons);
			if (!error.is_empty()) {
				fail(s, error);
				continue;
			}
			s.shared_stream = true;
		}
		s.environment = objects;
		s.environment_epoch = hub_publications + 1;
		const uint64_t at = now_ms();
		if (!s.state_requests.empty() && at - s.state_requests.front().sent > 3000) s.state_requests.clear();
		if (s.state_request_open(state_outstanding)) {
			// Delta.staterequested (field 32, varint true), appended
			payload.append(0x80);
			payload.append(0x02);
			payload.append(0x01);
			s.state_requests.push_back({ at, objects });
			++s.state_requested;
		}
		send(s, 12, payload);
		replicate_peers(s, dt);
	}
	if (any) {
		hub_previous = objects;
		hub_record["objects"] = objects;
		++hub_publications;
	}
	++deltas;
}


Hub::Hub() = default;
Hub::~Hub() = default;

// StarBreakServer::prepare_room: the Elite Fire Forest's room from the kernel
bool Hub::prepare_room(std::string *r_error) {
	auto entry = fullrun::registry().find("eff_run");
	if (entry == fullrun::registry().end() || !entry->second.complete) {
		*r_error = "Native EFF simulation unavailable";
		return false;
	}
	std::lock_guard<std::mutex> locked(fullrun::kernel_mutex());
	run = entry->second.factory(options.seed);
	worker = run->retail_worker();
	if (!worker || !worker->error.empty()) {
		*r_error = "Could not create native room worker";
		return false;
	}
	Dictionary reply = run->activate(String::bs_from_utf8(options.role));
	if (!bool(reply.get("ok", false))) {
		*r_error = String(reply.get("error", "Could not activate native room")).bs_utf8();
		return false;
	}
	auto instance = worker->run->room(options.role);
	if (!instance || !instance->snapshot) {
		*r_error = "Native room has no world snapshot";
		return false;
	}
	Dictionary info = worker->archive->json("maps/eff_run/map.json");
	art_pvid = info.get("pvid", "");
	if (art_pvid.is_empty()) {
		*r_error = "Native room art pack is unavailable";
		return false;
	}
	worker->server.wire_sink = [this](int type, const PackedByteArray &payload) { broadcast_wire(type, payload); };
	return true;
}

void Hub::send_world(Session &s) {
	auto instance = worker->run->room(options.role);
	Dictionary document = instance->snapshot->document(s.id);
	if (!instance->snapshot->error.empty()) return fail(s, fullrun::py::str(instance->snapshot->error));
	PackedByteArray protobuf = codec->encode("CreateWorld", document);
	PackedByteArray compressed = StarBreakProtocol::compress_world(protobuf);
	if (!codec->get_error().is_empty() || compressed.is_empty()) {
		String error = "Could not encode native world: " + codec->get_error();
		codec->reset();
		return fail(s, error);
	}
	send(s, 10, compressed);
	++s.pending_create;
	// the room owner and the local player owner are distinct (as there)
	send_message(s, 12, "Delta", object({ { "createsubworld_", object({ { "worldid_", (int64_t)1 } }) } }));
	if (s.phase == CLOSED) return;
	s.phase = CREATING_WORLD;
}

void Hub::send_player(Session &s) {
	Dictionary own = s.character.is_empty() ? player.duplicate(true) : s.character.duplicate(true);
	own["accountid"] = "barsteak-dev-" + String::num_int64(s.id);
	if (s.character.is_empty() && !own.has("_simulator")) own["username"] = "Tester " + String::num_int64(s.id);
	if (!s.account_name.is_empty() && default_player_name(own.get("username", ""))) {
		own["username"] = s.account_name;
		if (!s.character.is_empty()) s.character["username"] = s.account_name;
	}
	if (!run) {
		// StarBreakServer::send_player with external worlds (the retail game):
		// the client's spawn, its feet, as the character's box
		const Vector2 feet = (s.run_key.empty() && s.home_owner == 0) ? s.hub_feet : s.run_spawn;
		own["pos"] = object({ { "xmp", int64_t(feet.x * 512) - 15 * 256 }, { "ymp", int64_t(feet.y * 512) - 70 * 256 },
				{ "wmp", (int64_t)(30 * 256) }, { "hmp", (int64_t)(70 * 256) } });
	} else if (Array spawn = worker->run->room(options.role)->recipe.get("spawn", Array()); spawn.size() >= 2) {
		auto instance = worker->run->room(options.role);
		// run_common.session.entry_position: the character centred in the
		// recipe's spawn footprint, feet aligned
		Dictionary metadata = instance->recipe.get("metadata", Dictionary());
		Array footprint = metadata.get("spawn_footprint_mp", Array());
		int64_t width = footprint.size() >= 2 ? int64_t(footprint[0]) : 10240;
		int64_t height = footprint.size() >= 2 ? int64_t(footprint[1]) : 20480;
		own["pos"] = object({ { "xmp", fullrun::py::round(double(spawn[0]) + (width - 30 * 256) / 2.0) },
				{ "ymp", fullrun::py::round(double(spawn[1]) + height - 70 * 256) }, { "wmp", (int64_t)(30 * 256) }, { "hmp", (int64_t)(70 * 256) } });
	}
	s.character = own.duplicate(true);
	own.erase("_simulator");
	send_message(s, 12, "Delta", object({ { "createplayer_", own } }));
	if (s.phase == CLOSED) return;
	const Dictionary pos = s.character.get("pos", Dictionary());
	s.pose_box = Rect2(real_t(int64_t(pos.get("xmp", 0))) / 512.0f, real_t(int64_t(pos.get("ymp", 0))) / 512.0f,
			real_t(int64_t(pos.get("wmp", 7680))) / 512.0f, real_t(int64_t(pos.get("hmp", 17920))) / 512.0f);
	s.phase = PLAYING;
	++ready;
	// StarBreakServer::client_control(id, "accountname", ""): ask for the
	// account name (report 135), unless it came already
	if (s.account_name.is_empty()) client_control(s, "accountname", "");
}

// StarBreakServer::get_player: the client's own avatar in its last state report
Dictionary Hub::get_player(const Session &s) const {
	if (s.phase != PLAYING) return Dictionary();
	Array worlds = s.native_state.get("clientworld_", Array());
	for (int64_t i = 0; i < worlds.size(); ++i) {
		Dictionary world = worlds[i];
		if (int64_t(world.get("ownerid_", 0)) != s.id) continue;
		Array objects = world.get("obj_", Array());
		for (int64_t j = 0; j < objects.size(); ++j) {
			Dictionary row = objects[j], props = row.get("props_", Dictionary());
			Dictionary data = props.get("playerdata_", Dictionary());
			if (data.get("accountid_", "") == Variant("barsteak-dev-" + String::num_int64(s.id))) return props;
		}
	}
	return Dictionary();
}

// StarBreakServer::step_room: the players as their state reports place them
void Hub::step_room() {
	credit_ms = 0;
	// in client id order, as StarBreakServer's clients map
	std::map<int64_t, const Session *> by_id;
	for (const auto &entry : clients) by_id[entry.second->id] = entry.second.get();
	Array players;
	for (const auto &entry : by_id) {
		Dictionary state = get_player(*entry.second);
		if (state.is_empty()) continue;
		players.push_back(object({ { "objid", entry.first }, { "worldid", entry.first }, { "xmp", state.get("xmp_", 0) }, { "ymp", state.get("ymp_", 0) },
				{ "wmp", state.get("wmp_", 7680) }, { "hmp", state.get("hmp_", 17920) }, { "hp", state.get("hitpoints_", 150) },
				{ "maxhp", state.get("maxhitpoints_", 150) }, { "facing", state.get("facing_", 0) },
				{ "alive", int64_t(state.get("hitpoints_", 150)) > 0 } }));
	}
	Dictionary command = object({ { "role", String::bs_from_utf8(options.role) }, { "dt", world_dt() }, { "players", players },
			{ "feedback", Array() }, { "interact", Array() } });
	Dictionary reply;
	{
		std::lock_guard<std::mutex> locked(fullrun::kernel_mutex());
		reply = run->step(command);
	}
	if (!bool(reply.get("ok", false))) {
		room_error = String(reply.get("error", "Native room step failed")).bs_utf8();
		UtilityFunctions::print("STANDALONE_ROOM_ERROR ", String::bs_from_utf8(room_error));
		run.reset();
		worker = nullptr;
		return;
	}
	++ticks;
	if (credit_ms == 0) {
		const uint64_t hz = uint64_t(options.world_hz);
		int64_t dt = int64_t(ticks * 1000 / hz - (ticks - 1) * 1000 / hz);
		PackedByteArray payload = codec->encode("Delta", object({ { "worldupdate_", object({ { "worldid_", (int64_t)1 }, { "dt_", dt } }) } }));
		broadcast_wire(12, payload);
	}
}

void Hub::broadcast_wire(int type, const PackedByteArray &payload) {
	if (type == 12) {
		std::string err;
		Dictionary delta = codec->get_layouts()->decode("Delta", payload, true, &err);
		Dictionary update = delta.get("worldupdate_", Dictionary());
		credit_ms += int64_t(update.get("dt_", (int64_t)0));
		++deltas;
	}
	PackedByteArray outgoing = payload;
	if (type == 12 && ticks % 6 == 0) {
		// Delta.staterequested: the client replies with ServerDeltaAck.worldstate
		outgoing.append_array(PackedByteArray({ 0x80, 0x02, 0x01 }));
	}
	for (auto &entry : clients)
		if (entry.second->phase == PLAYING) send(*entry.second, type, outgoing);
}

// starbreak_server.cpp: a save's file name; names the server gives
String Hub::profile_stem(const String &account) {
	String lower = account.to_lower(), stem;
	for (int64_t i = 0; i < lower.length(); ++i) {
		char32_t c = lower[i];
		stem += (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ? String::chr(c) : String("_");
	}
	return stem;
}
bool Hub::guest_player_name(const Variant &p_value) {
	String name = String(p_value).to_lower();
	if (name.length() <= 5 || !name.begins_with("spark")) return false;
	for (int64_t i = 5; i < name.length(); ++i)
		if (name[i] < '0' || name[i] > '9') return false;
	return true;
}
bool Hub::loopback_host(const String &host) {
	return host == "127.0.0.1" || host == "::1" || host == "::ffff:127.0.0.1" || host == "0:0:0:0:0:0:0:1";
}

void Hub::client_control(Session &s, const String &action, const String &value) {
	if (s.phase == PLAYING)
		send_message(s, 12, "Delta", object({ { "statboost", object({ { "stat", (int64_t)0 }, { "subtype", (int64_t)0x4253 }, { "subtypestr", action + String("\n") + value } }) } }));
}

// StarBreakServer::set_character: the session's character replaced (its
// avatar where it is now), sent again when `refresh`, and the reports in
// flight from the former one ignored until the client acknowledges (131)
void Hub::set_character(Session &s, const Dictionary &value, bool refresh) {
	if (s.phase != PLAYING || !value.has("charprops") || !value.has("accountprops")) return;
	Dictionary next = value.duplicate(true), current = get_player(s);
	if (!current.is_empty())
		next["pos"] = object({ { "xmp", current.get("xmp_", 0) }, { "ymp", current.get("ymp_", 0) }, { "wmp", current.get("wmp_", 7680) },
				{ "hmp", current.get("hmp_", 17920) } });
	next["accountid"] = "barsteak-dev-" + String::num_int64(s.id);
	s.character = next;
	s.profile_dirty = s.profile_heavy = true;
	forget_reports(s);
	if (!refresh) return;
	Dictionary wire = next.duplicate(false);
	wire.erase("_simulator");
	send_message(s, 12, "Delta", object({ { "createplayer", wire } }));
	s.character_sync_pending = true;
	++s.character_revision;
	client_control(s, "sync", String::num_int64(s.character_revision));
}

// StarBreakServer::attach_profile, its core: the account's save, by its first
// name, opened once; another session playing it refuses this one (13), a
// closed or silent (8 s) one hands it over. Not here: /link'ed accounts, room
// hosts' saves, and waiting for a holder whose last write failed.
void Hub::attach_profile(Session &s) {
	if (options.profiles.empty() || !s.profile_file.is_empty() || s.account_name.is_empty()) return;
	if (s.save_key.is_empty()) s.save_key = profile_stem(s.account_name);
	String stem = s.save_key;
	String path = String::bs_from_utf8(options.profiles).path_join(stem + ".json");
	for (Session *holder : sessions_by_id()) {
		if (holder == &s || holder->profile_file != path) continue;
		if (holder->phase != CLOSED && now_ms() - holder->last_read <= 8000) {
			UtilityFunctions::print("STARBREAK_PROFILE_IN_USE ", s.id, " ", stem, " refused: session ", holder->id, " is playing it");
			send_message(s, 2, "ErrorMessage", object({ { "description", "This account is already playing on this server." }, { "code", (int64_t)13 } }));
			return fail(s, "Refused: account in use by session " + String::num_int64(holder->id));
		}
		save_profile(*holder);
		UtilityFunctions::print("STARBREAK_PROFILE_TAKEN_OVER ", s.id, " ", stem, " from ", holder->id);
		holder->profile_file = String();
		holder->profile_dirty = false;
		if (holder->phase != CLOSED) fail(*holder, "Replaced by a new login of the same account");
		break;
	}
	Dictionary saved = compact::read_profile(path);
	if (saved.has("error")) {
		UtilityFunctions::push_error("STARBREAK_PROFILE_UNREADABLE ", saved["error"]);
		return;
	}
	s.profile_file = path;
	Dictionary value = saved.has("value") ? Dictionary(Dictionary(saved["value"]).get("player", Dictionary())) : Dictionary();
	if (value.has("charprops") && value.has("accountprops")) {
		// (prepared_player's rehoming, roll splits and Booster moves: not here)
		Dictionary prepared = value.duplicate(true);
		prepared["playertype"] = int64_t(Dictionary(prepared.get("charprops", Dictionary())).get("type", 0)) == 0 ? 2 : 1;
		if (s.phase == PLAYING) set_character(s, prepared, true);
		else s.character = prepared;
		UtilityFunctions::print("STARBREAK_PROFILE_LOADED ", s.id, " ", stem, s.phase == PLAYING ? "" : " (before join)");
		return;
	}
	s.profile_dirty = s.profile_heavy = true;
	UtilityFunctions::print("STARBREAK_PROFILE_NEW ", s.id, " ", stem);
}

String Hub::name_in_use(int64_t id, const String &p_name) const {
	String name = p_name.strip_edges();
	if (name.is_empty()) return "it is empty";
	if (name.length() > 24) return "it is longer than 24 letters";
	if (default_player_name(name) || guest_player_name(name)) return "the server gives it to new players";
	String lower = name.to_lower(), stem = profile_stem(name), own_file;
	for (const auto &entry : clients) {
		const Session &other = *entry.second;
		if (other.phase == CLOSED) continue;
		if (other.id == id) {
			own_file = other.profile_file;
			continue;
		}
		if (String(other.character.get("username", "")).to_lower() == lower || other.account_name.to_lower() == lower) return "another player has it";
	}
	if (options.profiles.empty()) return "";
	const String dir = String::bs_from_utf8(options.profiles);
	String own_stem = own_file.get_file().get_basename();
	std::set<std::string> done;
	PackedStringArray files = DirAccess::get_files_at(dir);
	for (int64_t i = 0; i < files.size(); ++i) {
		String file = files[i], account = file.get_basename();
		if (!(file.ends_with(".sav") || file.ends_with(".json")) || account == own_stem || !done.insert(account.bs_utf8()).second) continue;
		if (account == stem) return "it is another player's account";
		Dictionary saved = compact::read_profile(dir.path_join(account + ".json"));
		Dictionary value = saved.has("value") ? Dictionary(Dictionary(saved["value"]).get("player", Dictionary())) : Dictionary();
		if (String(value.get("username", "")).to_lower() == lower) return "another player has it";
	}
	return "";
}

// StarBreakServer::apply_account_name: a loopback session with its save (the
// web client bridge) whose character still has a default or guest name takes
// the account's name, unless another player has it
void Hub::apply_account_name(Session &s, const String &name) {
	String current = s.character.get("username", "");
	bool renaming = !s.profile_file.is_empty() && !s.character.is_empty() && loopback_host(String::bs_from_utf8(s.peer)) &&
			current.to_lower() != name.to_lower() && (default_player_name(current) || guest_player_name(current));
	String clash = renaming ? name_in_use(s.id, name) : String();
	if (!clash.is_empty()) {
		UtilityFunctions::print("STARBREAK_PROFILE_NAME_TAKEN ", s.id, " ", current, " keeps its name: ", name, " (", clash, ")");
		renaming = false;
		client_control(s, "nametaken", name);
	}
	if (renaming) {
		if (s.phase == PLAYING) {
			Dictionary renamed = s.character.duplicate(true);
			renamed["username"] = name;
			set_character(s, renamed, true);
		} else {
			s.character["username"] = name;
			s.profile_dirty = s.profile_heavy = true;
		}
		UtilityFunctions::print("STARBREAK_PROFILE_RENAMED ", s.id, " ", current, " -> ", name);
	}
}

void Hub::shutdown() {
	for (auto &entry : clients) {
		save_profile(*entry.second);
		const Session &s = *entry.second;
		if (s.phase != CLOSED && s.state_replies > 0)
			UtilityFunctions::print("STARBREAK_STATE_SIZES ", s.id, " replies=", s.state_replies, " max=", s.state_bytes_max,
					" mean=", s.state_bytes / s.state_replies, " us_mean=", s.state_us / s.state_replies, " compact=", s.compact_rows, " crowd_max=", s.crowd_max, " left_out_max=", s.crowd_left_out_max,
					standalone::RetailPlay::credit_check() ? String(" CREDIT_CHECK ") + standalone::RetailPlay::credit_check_line() : String());
	}
}

// StarBreakServer::message types 128 / 129: the compatibility module's
// character and account reports (its whole kit and progress, re-sent on every
// Delta at most every 100 ms). A byte-identical repeat changes nothing; one
// whose large field (items / progress) is the same bytes as the last fully
// processed report's has only its small fields decoded into the stored
// dictionaries (the same dictionaries a full decode gives); else a full decode.
// BARSTEAK_REPORT_FAST=0 turns the fast path off (its "check" mode is Godot's only).
void Hub::character_report(Session &s, int type, const PackedByteArray &payload) {
	PackedByteArray &last = s.last_report[type == 128 ? 0 : 1];
	if (!payload.is_empty() && payload.bs_vector() == last.bs_vector()) return;
	const int slot = type == 128 ? 0 : 1;
	const String message_type = type == 128 ? "CharacterProperties" : "AccountProperties";
	const String props_key = type == 128 ? "charprops" : "accountprops", heavy_key = type == 128 ? "items" : "progress";
	static const bool report_fast = OS::get_singleton()->get_environment("BARSTEAK_REPORT_FAST") != "0";
	static int heavy_number[2] = { -1, -1 };
	if (heavy_number[slot] < 0) {
		const fullrun::Layouts &layouts = *codec->get_layouts();
		const auto *layout = layouts.type(fullrun::py::utf8(message_type));
		const auto *spec = layout ? layouts.resolve(*layout, String(heavy_key) + "_") : nullptr;
		heavy_number[slot] = spec ? spec->number : 0;
	}
	ReportSplit split;
	if (report_fast && heavy_number[slot] > 0) split = split_report(payload, heavy_number[slot]);
	if (split.ok && !s.report_numbers[slot].empty() && split.numbers == s.report_numbers[slot] &&
			split.heavy.bs_vector() == s.report_heavy[slot].bs_vector()) {
		Variant stored = s.character.get(props_key, Variant());
		if (stored.get_type() == Variant::DICTIONARY && UtilityFunctions::is_same(stored, s.report_props[slot])) {
			Dictionary target = stored;
			bool heavy_present = !split.heavy.is_empty();
			bool fits = !heavy_present || (target.has(heavy_key) && UtilityFunctions::is_same(target[heavy_key], s.report_heavy_value[slot]));
			Dictionary light;
			if (fits) {
				Dictionary values = codec->decode(message_type, split.light);
				if (!codec->get_error().is_empty()) {
					String error = codec->get_error();
					codec->reset();
					return fail(s, error);
				}
				light = fullrun::strip(values);
				Array keys = light.keys();
				fits = target.size() == keys.size() + (heavy_present ? 1 : 0) && !light.has(heavy_key);
				for (int64_t i = 0; fits && i < keys.size(); ++i) fits = target.has(keys[i]);
			}
			if (fits) {
				Array keys = light.keys();
				for (int64_t i = 0; i < keys.size(); ++i) target[keys[i]] = light[keys[i]];
				last = payload;
				++s.character_reports;
				s.profile_dirty = true;
				if (type == 128) s.character["playertype"] = 1;
				return;
			}
		}
	}
	Dictionary values = codec->decode(message_type, payload);
	if (!codec->get_error().is_empty()) {
		String error = codec->get_error();
		codec->reset();
		return fail(s, error);
	}
	if (type == 128 && Array(values.get("items_", Array())).size() > 128) return fail(s, "Inventory report exceeds limit");
	last = payload;
	++s.character_reports;
	s.profile_dirty = true;
	if (type == 128) {
		// a full decode: its items, or which fields it has, changed
		s.profile_heavy = true;
		s.character["charprops"] = fullrun::strip(values);
		// CreatePlayer.playertype: a combat character (1), not a Spark (2)
		s.character["playertype"] = 1;
	} else {
		Dictionary account = fullrun::strip(values);
		// zones whose key count this report lowers (a keyuse portal's press)
		auto counts = [](const Dictionary &props) {
			Dictionary out;
			Array keys = Dictionary(props.get("progress", Dictionary())).get("keys", Array());
			for (int64_t i = 0; i < keys.size(); ++i) {
				Dictionary row = keys[i];
				out[row.get("zone", (int64_t)-1)] = row.get("count", (int64_t)0);
			}
			return out;
		};
		Dictionary before = counts(s.character.get("accountprops", Dictionary())), after = counts(account);
		Array zones = before.keys();
		for (int64_t i = 0; i < zones.size(); ++i)
			if (int64_t(after.get(zones[i], (int64_t)0)) < int64_t(before[zones[i]])) s.key_drops[zones[i]] = (int64_t)now_ms();
		auto uc_of = [](const Dictionary &props) { return int64_t(Dictionary(props.get("progress", Dictionary())).get("uc", (int64_t)0)); };
		int64_t uc_before = uc_of(s.character.get("accountprops", Dictionary())), uc_after = uc_of(account);
		// heavy unless only the progress's running numbers changed
		auto progress_core = [](const Dictionary &props) {
			Dictionary core = Dictionary(props.get("progress", Dictionary())).duplicate(false);
			core.erase("beststats");
			core.erase("totalscore");
			return core;
		};
		if (progress_core(s.character.get("accountprops", Dictionary())) != progress_core(account)) s.profile_heavy = true;
		s.character["accountprops"] = account;
		// UC the client changed itself: saved at once
		if (uc_after != uc_before) {
			UtilityFunctions::print("STARBREAK_UC_REPORT ", s.id, " ", uc_before, "->", uc_after);
			save_profile(s);
		}
	}
	// what the fast path compares with (an unsplittable report: nothing)
	s.report_numbers[slot] = split.ok ? split.numbers : std::vector<int>();
	s.report_heavy[slot] = split.heavy;
	s.report_props[slot] = s.character.get(props_key, Variant());
	s.report_heavy_value[slot] = Dictionary(s.report_props[slot]).get(heavy_key, Variant());
}

// StarBreakServer::forget_reports: the next reports are decoded in full
void Hub::forget_reports(Session &s) {
	for (int i = 0; i < 2; ++i) {
		s.last_report[i] = PackedByteArray();
		s.report_numbers[i].clear();
		s.report_heavy[i] = PackedByteArray();
		s.report_props[i] = Variant();
		s.report_heavy_value[i] = Variant();
	}
}

// StarBreakServer::modify_inventory: ModifyInv (18) drops (1) or moves (2)
// an item between the kit and the stash (slot 0x1xxx)
void Hub::modify_inventory(Session &s, const Dictionary &command) {
	s.profile_dirty = s.profile_heavy = true;
	forget_reports(s);
	int64_t action = command.get("command_", 0), source = command.get("slotpos_", -1), target = command.get("targetslotpos_", -1);
	if (action != 1 && action != 2) return;
	if (s.character.is_empty()) s.character = player.duplicate(true);
	Dictionary character = s.character.get("charprops", Dictionary());
	Dictionary account = s.character.get("accountprops", Dictionary()), progress = account.get("progress", Dictionary());
	Array inventory = Array(character.get("items", Array())).duplicate(false);
	inventory.append_array(progress.get("stash", Array()));
	int64_t from = -1, to = -1;
	for (int64_t i = 0; i < inventory.size(); ++i) {
		Dictionary item = inventory[i];
		int64_t slot = item.get("slotpos", -1);
		if (slot == source) from = i;
		if (slot == target) to = i;
	}
	if (from < 0) return;
	if (action == 1) inventory.remove_at(from);
	else {
		Dictionary item = inventory[from];
		item["slotpos"] = target;
		if (to >= 0) {
			Dictionary swapped = inventory[to];
			swapped["slotpos"] = source;
		}
	}
	Array equipped, stash;
	for (int64_t i = 0; i < inventory.size(); ++i) {
		Dictionary item = inventory[i];
		if ((int64_t(item.get("slotpos", 0)) & 0xf000) == 0x1000) stash.push_back(item);
		else equipped.push_back(item);
	}
	character["items"] = equipped;
	progress["stash"] = stash;
	account["progress"] = progress;
}

std::vector<Hub::Session *> Hub::sessions_by_id() {
	std::vector<Session *> out;
	out.reserve(clients.size());
	for (auto &entry : clients)
		if (entry.second->phase != CLOSED) out.push_back(entry.second.get());
	return out;
}

namespace {
// starbreak_server.cpp: a motion law with every reference to object `from`
// pointed at `to`; a motion law without its own clock
Variant repoint(const Variant &value, const Variant &from, int64_t to) {
	if (value.get_type() != Variant::DICTIONARY) return value;
	Dictionary in = value, out;
	Array keys = in.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		Variant item = in[keys[i]];
		out[keys[i]] = String(keys[i]) == "objid" && item == from ? Variant(to) : repoint(item, from, to);
	}
	return out;
}
Variant without_pos(const Variant &value) {
	if (value.get_type() != Variant::DICTIONARY) return value;
	Dictionary in = value, out;
	Array keys = in.keys();
	for (int64_t i = 0; i < keys.size(); ++i)
		if (String(keys[i]) != "pos") out[keys[i]] = without_pos(in[keys[i]]);
	return out;
}
} // namespace

// StarBreakServer::peer_rows: a player's own world as its last state report
// listed it, its avatar apart (object 1 in every viewer's copy)
void Hub::peer_rows(const Session &peer, Dictionary &avatar, Dictionary &rows) const {
	if (peer.phase != PLAYING) return;
	Variant account = "barsteak-dev-" + String::num_int64(peer.id);
	Variant own = (int64_t)1;
	Array worlds = peer.native_state.get("clientworld_", Array());
	for (int64_t i = 0; i < worlds.size(); ++i) {
		Dictionary world = worlds[i];
		if (int64_t(world.get("ownerid_", 0)) != peer.id) continue;
		Array objects = world.get("obj_", Array());
		for (int64_t j = 0; j < objects.size(); ++j) {
			Dictionary row = objects[j], props = row.get("props_", Dictionary());
			if (Dictionary(props.get("playerdata_", Dictionary())).get("accountid_", "") == account) {
				avatar = fullrun::strip(props);
				own = row.get("objid_", (int64_t)1);
				continue;
			}
			int64_t objid = row.get("objid_", (int64_t)0);
			if (objid <= 1 || String(props.get("vid_", "")).is_empty()) continue;
			rows[objid] = fullrun::strip(props);
		}
	}
	if (int64_t(own) == 1) return;
	rows.erase(own);
	Array ids = rows.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		Dictionary row = rows[ids[i]];
		if (row.has("move")) row["move"] = repoint(row["move"], own, 1);
	}
}

// StarBreakServer: two clients see each other when they are in one world
// (client.world_key): the hub, or the same run room
bool Hub::same_room(const Session &a, const Session &b) const {
	if (run) return true; // --map=<run>: the one practice room
	if (a.home_owner > 0 || b.home_owner > 0) return a.home_owner == b.home_owner;
	if (a.run_key.empty() != b.run_key.empty()) return false;
	return a.run_key.empty() ? (a.in_hub && b.in_hub) : a.run_key == b.run_key;
}

// StarBreakServer::relay_report: a player's report relayed at once to everyone
// in its room, covering the time its TimePasses say passed (else the time
// between its reports), at most 1 s
void Hub::relay_report(Session &peer, uint64_t asked) {
	if (hidden_players.has(peer.id)) return;
	static const bool timeless = OS::get_singleton()->get_environment("BARSTEAK_PEER_DT") == "0";
	bool first = peer.relay_clock < 0 && peer.relay_sample == 0;
	int64_t dt = 0;
	uint64_t sample = asked ? asked : now_ms();
	if (peer.time_passes > 0) dt = peer.relay_clock < 0 ? 0 : peer.frame_clock - peer.relay_clock;
	else if (peer.relay_sample) dt = int64_t(sample - peer.relay_sample);
	peer.relay_clock = peer.frame_clock;
	peer.relay_sample = sample;
	if (!first && dt <= 0) return;
	dt = std::min<int64_t>(timeless ? 0 : dt, 1000);
	Dictionary avatar, rows;
	peer_rows(peer, avatar, rows);
	if (avatar.is_empty()) return;
	for (Session *viewer : sessions_by_id()) {
		if (viewer == &peer || viewer->phase != PLAYING || !same_room(*viewer, peer)) continue;
		relay_peer(*viewer, peer, dt, avatar, rows);
	}
}

// StarBreakServer::replicate_peers (each publication, the hub): every other
// player in the room with an avatar is a sub-world. One not yet open opens at
// once from its last report (its reports advance it: relay_report); one that
// is gone, or has no avatar, is closed. BARSTEAK_PEER_RELAY=publish relays
// every publication instead, as there
void Hub::replicate_peers(Session &viewer, int64_t dt) {
	if (viewer.phase != PLAYING) return;
	static const bool timeless = OS::get_singleton()->get_environment("BARSTEAK_PEER_DT") == "0";
	static const bool per_publication = OS::get_singleton()->get_environment("BARSTEAK_PEER_RELAY") == "publish";
	if (timeless) dt = 0;
	Dictionary visible;
	for (Session *peer : sessions_by_id()) {
		if (peer == &viewer || hidden_players.has(peer->id) || !same_room(viewer, *peer) || peer->phase != PLAYING) continue;
		// peer_has_avatar: its own avatar in its last report
		if (get_player(*peer).is_empty()) continue;
		visible[peer->id] = true;
		if (!per_publication && viewer.peer_states.has(peer->id)) continue;
		Dictionary avatar, rows;
		peer_rows(*peer, avatar, rows);
		relay_peer(viewer, *peer, per_publication ? dt : 0, avatar, rows);
		if (viewer.phase == CLOSED) return;
	}
	const Array known = viewer.peer_states.keys();
	for (int64_t i = 0; i < known.size(); ++i) {
		const Variant &id = known[i];
		if (visible.has(id)) continue;
		send_message(viewer, 12, "Delta", object({ { "destroysubworld", object({ { "worldid", id } }) } }));
		if (viewer.phase == CLOSED) return;
		viewer.peer_states.erase(id);
		viewer.peer_shots.erase(id);
	}
}

// StarBreakServer::relay_peer: one update of `peer`'s sub-world for `viewer`
void Hub::relay_peer(Session &viewer, Session &peer, int64_t dt, const Dictionary &avatar_in, const Dictionary &rows) {
	const fullrun::Layouts &layouts = *codec->get_layouts();
	FieldTable &table = field_table(layouts);
	Dictionary avatar = avatar_in.duplicate(false);
	avatar["z"] = (int64_t)-220; // getObjectZ adds 20 to other players: layer 200
	fullrun::DeltaBatch batch(codec->get_layouts(), peer.id, dt);
	bool fresh = !viewer.peer_states.has(peer.id);
	Dictionary known = fresh ? Dictionary() : (Dictionary)viewer.peer_shots.get(peer.id, Dictionary());
	if (fresh) {
		send_message(viewer, 12, "Delta", object({ { "createsubworld", object({ { "worldid", peer.id } }) } }));
		batch.create(1, protocol_props(table, avatar));
	} else {
		Dictionary previous = viewer.peer_states[peer.id];
		static const bool keep = OS::get_singleton()->get_environment("BARSTEAK_PEER_CLEAR") == "0";
		Array old_fields = keep ? Array() : previous.keys();
		bool anim_gone = false;
		for (int64_t i = 0; i < old_fields.size(); ++i) {
			const Variant &field = old_fields[i];
			if (avatar.has(field)) continue;
			Variant old = previous[field];
			if (field == table.animprops) {
				anim_gone = anim_complete(old);
				continue;
			}
			switch (old.get_type()) {
				case Variant::INT: avatar[field] = (int64_t)0; break;
				case Variant::BOOL: avatar[field] = false; break;
				case Variant::FLOAT: avatar[field] = 0.0; break;
				case Variant::STRING: avatar[field] = String(); break;
				case Variant::DICTIONARY: avatar[field] = Dictionary(); break;
				default: avatar[field] = old; break;
			}
		}
		property_changes(batch, 1, previous, avatar, layouts, dt);
		if (anim_gone) batch.modify(1, field_info(table, table.animprops).property);
	}
	viewer.peer_states[peer.id] = avatar;
	int64_t general = batch.general.size(), updates = batch.objects.size();
	struct End {
		int64_t offset, objid;
		const char *reason;
	};
	std::vector<End> ends;
	static const Variant xmp = "xmp", ymp = "ymp", move = "move", lifetime = "lifetime", posetime = "posetime", vid = "vid";
	Dictionary replaced;
	Array gone = known.keys();
	for (int64_t i = 0; i < gone.size(); ++i) {
		Dictionary last = known[gone[i]];
		if (rows.has(gone[i])) {
			Dictionary now_row = rows[gone[i]];
			if (now_row.get(vid, Variant()) == last.get(vid, Variant()) && int64_t(now_row.get(posetime, (int64_t)0)) >= int64_t(last.get(posetime, (int64_t)0))) continue;
			replaced[gone[i]] = true;
		}
		int64_t left = last.get("lifetime", (int64_t)0);
		if (left > 0 && left <= dt + 20) ends.push_back({ std::min(left, dt), int64_t(gone[i]), "LIFETIME" });
		else ends.push_back({ dt, int64_t(gone[i]), int64_t(last.get("blocktype", (int64_t)0)) == 4 ? "DAMAGES" : "INTERNAL" });
	}
	std::sort(ends.begin(), ends.end(), [](const End &a, const End &b) { return a.offset < b.offset; });
	for (const End &end : ends) batch.destroy(end.objid, peer.id, end.reason, end.offset);
	Array ids = rows.keys();
	ids.sort();
	for (int64_t i = 0; i < ids.size(); ++i) {
		Dictionary row = rows[ids[i]];
		Variant before = replaced.has(ids[i]) ? Variant() : known.get(ids[i], Variant());
		if (before.get_type() != Variant::DICTIONARY) {
			Dictionary props = row.duplicate(true);
			if (props.has("damage")) props["damage"] = (int64_t)0;
			if (props.has("hitboxdamage")) props["hitboxdamage"] = (int64_t)0;
			int64_t age = props.get(posetime, (int64_t)0), left = props.get(lifetime, (int64_t)0);
			if (left > 0 && age > 0) props[lifetime] = left + age;
			batch.create(ids[i], protocol_props(table, props), 0, dt);
			continue;
		}
		Dictionary old = before;
		if (row.has(move)) {
			if (without_pos(old.get(move, Variant())) != without_pos(row[move]))
				batch.modify(ids[i], "MOVE", Variant(), Variant(), Variant(), "Properties_Move", row[move]);
		} else if (old.get(xmp, Variant()) != row.get(xmp, Variant()) || old.get(ymp, Variant()) != row.get(ymp, Variant())) {
			batch.move_to(ids[i], row.get(xmp, (int64_t)0), row.get(ymp, (int64_t)0), dt > 0 ? Variant(dt) : Variant());
		}
		Dictionary a = old.duplicate(false), b = row.duplicate(false);
		for (const Variant &key : { xmp, ymp, move, lifetime, posetime }) {
			a.erase(key);
			b.erase(key);
		}
		b.erase("damage");
		b.erase("hitboxdamage");
		property_changes(batch, ids[i], a, b, layouts, 0);
	}
	Dictionary message = batch.message();
	PackedByteArray payload = codec->encode("Delta", message);
	if (!codec->get_error().is_empty()) {
		static bool logged = false;
		if (!logged) {
			logged = true;
			UtilityFunctions::push_error("STARBREAK_PEER_OBJECTS_DROPPED ", codec->get_error());
		}
		codec->reset();
		batch.general.resize(general);
		batch.objects.resize(updates);
		if (!batch.empty() || dt > 0) send_message(viewer, 12, "Delta", batch.message());
		return;
	}
	viewer.peer_shots[peer.id] = rows;
	if (!batch.empty() || dt > 0) send(viewer, 12, payload);
}

bool Hub::default_player_name(const Variant &p_value) {
	String name = p_value;
	return name.is_empty() || name == "Player" || name.begins_with("Tester ");
}

// StarBreakServer::save_profile: the session's own save (--profiles), else the local one
void Hub::save_profile(Session &s) {
	String path = !s.profile_file.is_empty() ? s.profile_file : String::bs_from_utf8(options.profile);
	if (path.is_empty() || !s.profile_dirty || s.character.is_empty()) return;
	Dictionary document = object({ { "schema", (int64_t)1 }, { "player", s.character } });
	String error = compact::write_profile(path, document);
	if (!error.is_empty()) {
		UtilityFunctions::print("STARBREAK_PROFILE_SAVE ", path, ": ", error);
		return;
	}
	s.profile_dirty = s.profile_heavy = false;
	s.profile_saved_at = now_ms();
}

// retail_game.gd _idle_sweep: each playing client's room (its map, whether
// it is safe), resting (downed or a Spark: never kicked, clock held), then
// the notice and the trip to Eschaton (as its exit: shell and kit kept)
void Hub::idle_sweep() {
	static const String IDLE_TEXT = "You were idle too long and were sent back to Eschaton.";
	const int64_t now = int64_t(now_ms());
	Array online;
	std::vector<Session *> kick;
	for (Session *p : sessions_by_id()) {
		if (p->phase != PLAYING) continue;
		online.append(p->id);
		String map = "eschaton";
		bool safe = true;
		if (p->home_owner > 0) map = "home";
		else if (!p->run_key.empty()) {
			auto stream = run_streams.find(p->run_key);
			if (stream == run_streams.end()) continue;
			map = stream->second.map_id;
			safe = false;
		}
		const bool spark = int64_t(Dictionary(p->character.get("charprops", Dictionary())).get("type", (int64_t)0)) == 0;
		const bool resting = p->downed || death_downed.has(p->id) || spark;
		if (idle_kick.due(p->id, map, safe, resting, now)) kick.push_back(p);
	}
	idle_kick.keep_only(online);
	for (Session *p : kick) {
		UtilityFunctions::print("RETAIL_IDLE_KICK ", p->id, " ", String::bs_from_utf8(p->run_key), " limit_ms=", idle_kick.get_limit_ms());
		send_chat(*p, IDLE_TEXT, false);
		return_to_hub(*p);
	}
}

void Hub::tick() {
	// a dirty save, one a tick: 1 s after the last for a heavy change, else
	// 5 s (BARSTEAK_SAVE_INTERVAL_MS), as StarBreakServer::poll_once
	static const uint64_t light_interval = []() {
		String v = OS::get_singleton()->get_environment("BARSTEAK_SAVE_INTERVAL_MS");
		return v.is_valid_int() && v.to_int() >= 1000 ? (uint64_t)v.to_int() : (uint64_t)5000;
	}();
	for (auto &entry : clients) {
		Session &dirty = *entry.second;
		if (dirty.phase != CLOSED && dirty.profile_dirty && now_ms() - dirty.profile_saved_at > (dirty.profile_heavy ? 1000 : light_interval)) {
			save_profile(dirty);
			if (!dirty.profile_dirty) break;
		}
	}
	if (!run && !hub_data.is_empty() && now_ms() - social_tick_at >= 1000) {
		social_tick_at = now_ms();
		social_tick();
	}
	if (!run && !hub_data.is_empty() && now_ms() - loot_watch_at >= 100) {
		loot_watch_at = now_ms();
		watch_loot();
	}
	if (!options.announce_file.empty() && now_ms() - announce_checked >= 1000) {
		announce_checked = now_ms();
		poll_announcement();
	}
	if (!run && options.max_clients > 1 && now_ms() - idle_checked >= 1000) {
		idle_checked = now_ms();
		idle_sweep();
	}
	if (!run) {
		const uint64_t a = Time::get_singleton()->get_ticks_usec();
		repeat_kills();
		if (!placed_chests.empty()) frame_placed_chests();
		if (!hub_data.is_empty()) hub_tick();
		const uint64_t b = Time::get_singleton()->get_ticks_usec();
		if (!run_streams.empty()) {
			settle_run_presses();
			run_tick();
		}
		if (!homes.empty()) home_tick();
		if (!dispensers.empty()) offer_dispensers();
		if (!homing.is_empty()) homing_tick();
		if (!rapid_restarts.empty()) process_rapid_restarts();
		if (!run_streams.empty() || !run_instances.empty() || !homes.empty()) close_empty_rooms(int64_t(now_ms()));
		phase_usec[0] += b - a;
		return;
	}
	bool active = false;
	for (const auto &entry : clients) active = active || entry.second->phase == PLAYING;
	if (active) step_room();
}

String Hub::take_phase_times() {
	const String out = "hub_ms=" + String::num(double(phase_usec[0]) / 1000.0, 1) + " room_frames_ms=" + String::num(double(phase_usec[1]) / 1000.0, 1) +
			" room_publish_ms=" + String::num(double(phase_usec[2]) / 1000.0, 1) + " rooms=" + String::num_int64(int64_t(run_streams.size()));
	phase_usec[0] = phase_usec[1] = phase_usec[2] = 0;
	return out;
}

void Hub::attach(net::EventLoop &p_loop) {
	loop = &p_loop;
	loop->on_accept = [this](int fd, const std::string &peer) { accept(fd, peer); };
	loop->on_data = [this](int fd, const uint8_t *data, size_t size) { receive(fd, data, size); };
	loop->on_closed = [this](int fd) {
		auto found = by_fd.find(fd);
		if (found == by_fd.end()) return;
		Session &s = *found->second;
		by_fd.erase(found); // the next accept may reuse fd before poll returns
		s.phase = CLOSED;
		s.ip.ended = true;
		save_profile(s);
		death_downed.erase(s.id);
		idle_kick.forget(s.id);
		player_quick.erase(s.id);
		if (admin_books.has("models")) Dictionary(admin_books["models"]).erase(s.id);
		hidden_players.erase(s.id);
		loot_book.forget(s.id);
		closed_sessions.push_back(s.id);
		if (s.state_replies > 0)
			UtilityFunctions::print("STARBREAK_STATE_SIZES ", s.id, " replies=", s.state_replies, " max=", s.state_bytes_max,
					" mean=", s.state_bytes / s.state_replies, " us_mean=", s.state_us / s.state_replies, " compact=", s.compact_rows, " crowd_max=", s.crowd_max, " left_out_max=", s.crowd_left_out_max,
					standalone::RetailPlay::credit_check() ? String(" CREDIT_CHECK ") + standalone::RetailPlay::credit_check_line() : String());
		UtilityFunctions::print("STARBREAK_DISCONNECT ", s.id, " closed");
		last_disconnect = "closed";
	};
}

void Hub::sweep_closed() {
	// send() can call on_closed inline. Keep sessions alive until every
	// callback and publication on the stack has returned.
	for (int64_t id : closed_sessions) clients.erase(id);
	closed_sessions.clear();
}

void Hub::accept(int fd, const std::string &peer) {
	if (int64_t(by_fd.size()) >= options.max_clients) {
		++dropped;
		loop->close(fd, false);
		return;
	}
	auto s = std::make_unique<Session>();
	s->id = next_id++;
	s->fd = fd;
	s->peer = peer;
	s->ip.id = s->id;
	s->ip.host = String::bs_from_utf8(peer);
	s->protocol.instantiate();
	s->challenge = random_u32();
	s->last_read = now_ms();
	s->ip.last_read_ms = s->last_read;
	// MEASURED in the pinned Mac parser, Hello::MergePartialFromCodedStream at
	// 0x100106b2e: required field 1 is fixed32 (wire 5), not varint
	// (starbreak_server.cpp accept_clients).
	PackedByteArray body = codec->encode("Hello", object({ { "gameversion", "1.14.6" },
			{ "dataversionid", data_version["id_"] }, { "dataversiontimestamp", data_version.get("timestamp_", (int64_t)0) } }));
	PackedByteArray hello;
	hello.resize(5);
	hello[0] = 0x0d;
	hello.encode_u32(1, s->challenge);
	hello.append_array(body);
	Session &session = *s;
	clients.emplace(session.id, std::move(s));
	by_fd.emplace(fd, &session);
	++accepted;
	send(session, 1, hello);
}

void Hub::receive(int fd, const uint8_t *data, size_t size) {
	auto found = by_fd.find(fd);
	if (found == by_fd.end() || found->second->phase == CLOSED) return;
	Session &s = *found->second;
	s.last_read = now_ms();
	s.ip.last_read_ms = s.last_read;
	PackedByteArray bytes(std::vector<uint8_t>(data, data + size));
	if (!s.protocol->feed(bytes)) return fail(s, s.protocol->get_error());
	while (s.phase != CLOSED) {
		Dictionary frame = s.protocol->take_frame();
		if (!s.protocol->get_error().is_empty()) return fail(s, s.protocol->get_error());
		if (frame.is_empty()) break;
		++s.frames_in;
		message(s, int(int64_t(frame["type"])), frame["payload"]);
	}
}

void Hub::message(Session &s, int type, const PackedByteArray &payload) {
	if (s.phase == CONNECT) {
		if (type == 139) {
			standalone::IpLimit::report_139(s.ip, payload.get_string_from_utf8());
			return;
		}
		if (type != 3) return fail(s, "Expected Connect");
		Dictionary connect = codec->decode("Connect", payload);
		if (!codec->get_error().is_empty()) {
			String error = codec->get_error();
			codec->reset();
			return fail(s, error);
		}
		if (!connect.has("enckey_") || int64_t(connect.get("hid_", (int64_t)-1)) != int64_t(s.challenge)) return fail(s, "Invalid Connect challenge or key");
		s.protocol->enable_cipher(connect["enckey_"]);
		if (!admit(s)) return;
		send_message(s, 8, "Joined", object({ { "guid", "barsteak-dev-" + String::num_int64(s.id) },
				{ "accountid", "barsteak-dev-" + String::num_int64(s.id) }, { "username", "Tester " + String::num_int64(s.id) }, { "isadmin", false } }));
		for (const auto &d : descriptions) send(s, 17, d);
		for (const auto &i : items) send(s, 16, i);
		if (run) {
			send_message(s, 21, "LoadPVid", object({ { "pvid_", art_pvid } }));
			++s.pending_art;
		} else if (!hub_data.is_empty()) {
			send_message(s, 21, "LoadPVid", object({ { "pvid_", "lobby" } })); // room.trip_art("eschaton")
			++s.pending_art;
		}
		if (s.phase == CLOSED) return;
		s.phase = LOADING_ART;
		s.ip.connecting = false;
		++joined;
		UtilityFunctions::print("STANDALONE_JOINED ", s.id, " ", String::bs_from_utf8(s.peer));
		return;
	}
	// Report 135 (PlayerText): the account's name, in any phase after Connect
	if (type == 135) {
		Dictionary report = codec->decode("PlayerText", payload);
		// optional: a malformed one is dropped, never the client
		if (!codec->get_error().is_empty()) {
			codec->reset();
			return;
		}
		String name = String(report.get("text_", "")).strip_edges().substr(0, 24);
		if (!name.is_empty()) {
			s.account_name = name;
			if (!s.character.is_empty() && default_player_name(s.character.get("username", ""))) {
				s.character["username"] = name;
				s.profile_dirty = s.profile_heavy = true;
			}
			attach_profile(s);
			if (s.phase == CLOSED) return; // refused: the account is in use
			apply_account_name(s, name);
		}
		return;
	}
	// report 136 (PlayerText): which client module the player runs, at any
	// phase (StarBreakServer::message); up to 1024 characters
	if (type == 136) {
		Dictionary report = codec->decode("PlayerText", payload);
		if (!codec->get_error().is_empty()) {
			codec->reset();
			return;
		}
		s.module_info = String(report.get("text_", "")).substr(0, 1024);
		s.compact_rows = s.module_info.split(" ", false).has("compact-rows=1");
		UtilityFunctions::print("STARBREAK_CLIENT_MODULE ", s.id, " ", s.module_info);
		return;
	}
	if (!run) {
		// the hub: its world once the art is loaded, the player once the world
		// is (stage B: nothing after the player yet)
		if (!hub_data.is_empty() && type == 22) {
			if (s.pending_art > 0) --s.pending_art;
			if (s.phase == LOADING_ART && s.pending_art == 0) {
				if (s.run_key.empty() && s.home_owner == 0) send_hub_world(s);
				else send_run_world(s);
			}
			return;
		} else if (!hub_data.is_empty() && type == 11) {
			if (s.pending_create > 0) --s.pending_create;
			if (s.phase == CREATING_WORLD && s.pending_create == 0) send_player(s);
			return;
		}
		// the hub: the playing messages below (reports, state, inventory)
		if (hub_data.is_empty() || type == 22 || type == 11) return;
	}
	// the art, then the world, acknowledged (StarBreakServer::message)
	if (type == 22) {
		if (s.pending_art > 0) --s.pending_art;
		if (s.phase == LOADING_ART && s.pending_art == 0) send_world(s);
		return;
	}
	if (type == 11) {
		if (s.pending_create > 0) --s.pending_create;
		if (s.phase == CREATING_WORLD && s.pending_create == 0) send_player(s);
		return;
	}
	if (s.phase != PLAYING) {
		if (type == 13 || type == 14 || type == 15 || type == 18 || type == 19 || type == 23 || type == 28 || type == 30 || type == 128 ||
				type == 129 || type == 131 || type == 132 || type == 133 || type == 134)
			return;
		return fail(s, "Message arrived before its load phase");
	}
	// PLAYING: the client's character and account reports, inventory changes,
	// state report (relayed to the other players) and clock
	// (StarBreakServer::message); input is not ported yet
	if (type == 134) {
		// StarBreakServer's player_died: no payload
		if (payload.is_empty()) {
			// the death's line: its wall ms (the client module's DAMAGE trace is
			// on the same clock) and the state replies still in its uplink then
			const uint64_t at = now_ms();
			UtilityFunctions::print("RETAIL_DEATH_REPORT ", s.id, " wall=", int64_t(wall_ms_now()), " state_in_flight=",
					int64_t(s.state_requests.size()), " oldest_ms=", s.state_requests.empty() ? int64_t(0) : int64_t(at - s.state_requests.front().sent),
					" reply_bytes=", s.state_bytes_last);
			player_died(s);
		}
		return;
	}
	if (type == 128 || type == 129) {
		if (s.character_sync_pending) return; // in flight from the character before set_character
		return character_report(s, type, payload);
	}
	if (type == 132) {
		// a stored shell's slot report (StarBreakServer::message type 132)
		if (s.character_sync_pending) return;
		if (!payload.is_empty())
			for (const PackedByteArray &seen : s.last_slot_report)
				if (payload.bs_vector() == seen.bs_vector()) return;
		Dictionary value = codec->decode("CharacterProperties", payload);
		if (!codec->get_error().is_empty()) {
			String error = codec->get_error();
			codec->reset();
			return fail(s, error);
		}
		int64_t slot = value.get("charslotid_", -1), shell = value.get("type_", 0);
		if (slot < 0 || slot >= int64_t(std::size(s.last_slot_report))) return fail(s, "Invalid character storage slot");
		s.last_slot_report[slot] = payload;
		Array stored = s.character.get("slottedcharprops", Array());
		for (int64_t i = stored.size() - 1; i >= 0; --i)
			if (int64_t(Dictionary(stored[i]).get("charslotid", -1)) == slot) stored.remove_at(i);
		if (shell != 0) stored.push_back(fullrun::strip(value));
		s.character["slottedcharprops"] = stored;
		s.profile_dirty = s.profile_heavy = true;
		return;
	}
	if (type == 131) {
		// the client applied set_character's CreatePlayer (TimePasses.dt = its revision)
		Dictionary ack = codec->decode("TimePasses", payload);
		if (!codec->get_error().is_empty()) {
			String error = codec->get_error();
			codec->reset();
			return fail(s, error);
		}
		if (int64_t(ack.get("dt_", -1)) == s.character_revision) {
			s.character_sync_pending = false;
			forget_reports(s);
		}
		return;
	}
	if (type == 18) {
		Dictionary change = codec->decode("ModifyInv", payload);
		if (!codec->get_error().is_empty()) {
			String error = codec->get_error();
			codec->reset();
			return fail(s, error);
		}
		return modify_inventory(s, change);
	}
	if (type == 13 && !payload.is_empty()) {
		const auto reply_started = std::chrono::steady_clock::now();
		++s.state_replies;
		s.state_bytes += payload.size();
		s.state_bytes_max = std::max<int64_t>(s.state_bytes_max, payload.size());
		s.state_bytes_last = payload.size();
		// the rows it sends again unchanged are last reply's (the same bytes
		// decode the same): in a 1,300-zombie Temple mid, nearly all of them
		fullrun::Layouts::RowCache rows;
		Dictionary ack = codec->decode_rows("ServerDeltaAck", payload, &s.reply_rows, &rows, "obj_");
		if (!codec->get_error().is_empty()) {
			String error = codec->get_error();
			codec->reset();
			return fail(s, error);
		}
		s.reply_rows = std::move(rows);
		if (standalone::RetailPlay::credit_check()) {
			const Dictionary fresh = codec->decode("ServerDeltaAck", payload);
			standalone::RetailPlay::credit_check_decode(codec->get_error().is_empty() && fresh == ack, String::num_int64(s.id));
			codec->reset();
		}
		s.native_state = ack.get("worldstate_", Dictionary());
		{
			const Dictionary own = get_player(s);
			if (!own.is_empty()) note_pose(s, own);
		}
		// the request this answers (the hub's; the native room pairs none)
		uint64_t asked = 0;
		Dictionary expected;
		Variant positive_hp_keys;
		if (!s.state_requests.empty()) {
			asked = s.state_requests.front().sent;
			expected = s.state_requests.front().objects;
			positive_hp_keys = s.state_requests.front().positive_hp_keys;
			s.state_requests.pop_front();
		}
		++s.state_updates;
		Dictionary props = get_player(s);
		if (!props.is_empty()) {
			Dictionary character = s.character.get("charprops", Dictionary());
			character["hitpoints"] = props.get("hitpoints_", 150);
		}
		relay_report(s, asked);
		// the rest of retail_game.gd _state (lane R's state_extras): the pose,
		// the Toaster's sounds and controls, the level, refill, /nohit, shake
		if (!run && !hub_data.is_empty() && !s.run_key.empty() && loot_book.spots().has(s.id))
			loot_book.remember_kit(s.id, String::bs_from_utf8(s.run_key), s.pose_box, kit_of(s.character), int64_t(Engine::get_singleton()->get_physics_frames()));
		if (!run && !hub_data.is_empty() && s.phase == PLAYING) state_extras(s); // (the retail game's: not the --map practice room)
		// retail_game.gd _state's reply part in a run room: hits, kills,
		// credit (lane R's RetailPlay on the room's record)
		if (!s.run_key.empty() && s.phase == PLAYING)
			run_state_reply(s, s.native_state, expected, asked ? int64_t(now_ms() - asked) : (int64_t)-1, positive_hp_keys);
		else if (!run && !hub_data.is_empty() && s.in_hub && s.run_key.empty() && s.phase == PLAYING)
			hub_state_reply(s, s.native_state, expected, asked ? int64_t(now_ms() - asked) : (int64_t)-1);
		s.state_us += std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - reply_started).count();
	} else if (type == 28) {
		// StarBreakServer::message type 28: an emote, seen by everyone in the
		// room; the emoting avatar keyed as each viewer knows it (the sender:
		// its own object id in its client world; the others: the peer
		// sub-world, worldid the sender's id, object 1)
		Dictionary emote = codec->decode("PlayerEmote", payload);
		if (!codec->get_error().is_empty()) {
			String error = codec->get_error();
			codec->reset();
			return fail(s, error);
		}
		int64_t own_objid = 1;
		const Array worlds = s.native_state.get("clientworld_", Array());
		for (int64_t i = 0; i < worlds.size(); ++i) {
			const Dictionary world = worlds[i];
			if (int64_t(world.get("ownerid_", 0)) != s.id) continue;
			const Array rows = world.get("obj_", Array());
			for (int64_t j = 0; j < rows.size(); ++j) {
				const Dictionary row = rows[j];
				const Dictionary data = Dictionary(row.get("props_", Dictionary())).get("playerdata_", Dictionary());
				if (data.get("accountid_", "") == Variant("barsteak-dev-" + String::num_int64(s.id))) own_objid = row.get("objid_", (int64_t)1);
			}
		}
		const Variant kind = emote.get("emote_", (int64_t)0);
		for (Session *viewer : sessions_by_id()) {
			if (viewer->phase != PLAYING || !same_room(*viewer, s)) continue;
			if (viewer->id != s.id && !viewer->peer_states.has(s.id)) continue;
			const int64_t objid = viewer->id == s.id ? own_objid : (int64_t)1;
			send_message(*viewer, 29, "Emote", object({ { "obj", object({ { "worldid", s.id }, { "objid", objid } }) }, { "emote", kind } }));
		}
	} else if (type == 19) {
		// StarBreakServer: a typed line (retail_game.gd _text)
		const Dictionary line = codec->decode("PlayerText", payload);
		if (!codec->get_error().is_empty()) {
			const String error = codec->get_error();
			codec->reset();
			return fail(s, error);
		}
		player_text(s, String(line.get("text_", "")));
	} else if (type == 44 || type == 45) {
		// the faction registry's Register (FactionAction) and the roster's request
		Dictionary action;
		if (type == 44) {
			action = codec->decode("FactionAction", payload);
			if (!codec->get_error().is_empty()) {
				codec->reset();
				return;
			}
		}
		faction_message(s, type == 44 ? int64_t(action.get("type_", (int64_t)0)) : (int64_t)0, String(action.get("factionname_", "")).substr(0, 64));
	} else if (type == 133) {
		// StarBreakServer: the interaction pose, handed with the next input
		s.pending_pose = codec->decode("Properties", payload);
		if (!codec->get_error().is_empty()) {
			const String error = codec->get_error();
			codec->reset();
			return fail(s, error);
		}
	} else if (type == 14) {
		player_input(s, payload);
	} else if (type == 23 || type == 30) {
		// optional client analytics: no gameplay change
	} else if (type == 15) {
		// TimePasses: the player's own clock (relay_report times the player's
		// motion by it); the server's tick never follows it
		Dictionary step = codec->decode("TimePasses", payload);
		if (!codec->get_error().is_empty()) codec->reset();
		else {
			int64_t ms = step.get("dt_", (int64_t)0);
			if (ms > 0 && ms <= 1000) {
				s.frame_clock += ms;
				++s.time_passes;
			}
		}
	} else if (type != 13 && type != 11 && type != 14 && type != 19 && type != 44 && type != 45 && type != 133 && type != 134) {
		// StarBreakServer: an unknown report (a newer compatibility module) is
		// ignored, once logged; dropping the client made it reconnect forever.
		// (14 input, 19 text, 44/45 faction, 133 pose, 134 death go to the
		// retail game there: not yet here)
		static std::set<int> logged;
		if (logged.insert(type).second) UtilityFunctions::print("STARBREAK_IGNORED_MESSAGE ", type);
	}
}

void Hub::send(Session &s, int type, const PackedByteArray &payload) {
	if (s.phase == CLOSED) return;
	PackedByteArray frame = s.protocol->frame(type, payload);
	if (!s.protocol->get_error().is_empty()) return fail(s, s.protocol->get_error());
	if (!loop->send(s.fd, frame.ptr(), size_t(frame.size()))) return fail(s, "Slow receiver exceeded output limit");
	if (s.phase != CLOSED) ++s.frames_out;
}

void Hub::send_message(Session &s, int type, const char *name, const Dictionary &value) {
	if (s.phase == CLOSED) return;
	PackedByteArray payload = codec->encode(name, value);
	if (!codec->get_error().is_empty()) {
		String error = String(name) + " not encodable: " + codec->get_error();
		codec->reset();
		return fail(s, error);
	}
	send(s, type, payload);
}

void Hub::fail(Session &s, const String &reason) {
	if (s.phase == CLOSED) return;
	save_profile(s);
	s.phase = CLOSED;
	s.ip.ended = true;
	last_disconnect = reason.bs_utf8();
	if (s.state_replies > 0)
		UtilityFunctions::print("STARBREAK_STATE_SIZES ", s.id, " replies=", s.state_replies, " max=", s.state_bytes_max,
				" mean=", s.state_bytes / s.state_replies, " us_mean=", s.state_us / s.state_replies, " compact=", s.compact_rows, " crowd_max=", s.crowd_max, " left_out_max=", s.crowd_left_out_max);
	UtilityFunctions::print("STARBREAK_DISCONNECT ", s.id, " ", reason);
	loop->close(s.fd, true);
}

Dictionary Hub::stats(int port, uint64_t ticks) const {
	Array peers;
	for (const auto &entry : clients)
		if (entry.second->phase != CLOSED) peers.push_back(object({ { "id", entry.second->id }, { "phase", int64_t(entry.second->phase) } }));
	return object({ { "running", true }, { "port", int64_t(port) }, { "map", String::bs_from_utf8(options.map) }, { "role", run ? String::bs_from_utf8(options.role) : String() },
			{ "ticks", int64_t(ticks) }, { "accepted", int64_t(accepted) }, { "worlds_ready", int64_t(ready) }, { "player_inputs", (int64_t)0 },
			{ "dropped", int64_t(dropped) }, { "wire_deltas", int64_t(deltas) }, { "clients", peers },
			{ "last_disconnect", String::bs_from_utf8(last_disconnect) }, { "error", "" }, { "standalone", true }, { "joined", int64_t(joined) } });
}

} // namespace bs::server
