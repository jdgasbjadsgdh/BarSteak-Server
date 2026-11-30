#pragma once

// The standalone hub's shops and stations (items/player lane, 2026-11-22):
// what retail_game.gd does with a press on Eschaton's stands, the key
// depository's pillars and the key master, and on the Home's creation
// stations, without Godot. One HubShops per hub.
//
// What it covers, and the Godot code it follows:
//   rows          the stands' rows in Eschaton's publication (retail_game.gd
//                 _capture_node on the Godot nodes room.gd puts there): the
//                 key pillars (KeyDepositPillar: keyuse, numused, their vid;
//                 none while the Cathedral is open), the Santa hat stand
//                 (SantaShop: RetailShop.reaction), the hat store's four
//                 stands and their stock (HatStand: this window's
//                 HatShop.offers, a new node each rotation), the two skin
//                 stands (SkinStand: SkinShop.reaction) and the UC exchange
//                 (UcExchangeStand: UcExchange.reaction)
//   press         _press_dispatch_script for those targets: _buy_from_shop,
//                 _buy_hat, _buy_skin, _exchange, _retail_deposit (a key
//                 spent, the pillar's count, its firework to everyone in
//                 Eschaton, the depository's event) and _key_master_menu
//   text          _key_master_text: /buy at the key master, the module's
//                 keymaster-window reply
//   create_shell  _create_shell (retail_shell_station.gd's press: a Spark's
//                 new shell from the stock starter)
//   toaster_station  _use_toaster_station / _become_toaster
//                 (retail_toaster_station.gd's press)
//   tick          KeyDepository.tick (the Cathedral's 20 minutes ending) and
//                 _cathedral_open_announcement (OPENING_MS after it opens)
// Every rule is native already (RetailShop, HatShop, SkinShop, UcExchange,
// KeyDepositoryRules, KeyMaster, ExtraShells, ShellStationNative, FxRows,
// PortalBook); this is retail_game.gd's glue around them. There is no
// selling: the Godot server has none (a client sells nothing to it).
//
// Each call answers the hub's actions, in the order Godot makes them:
//   ["character", id, character, push]  server.set_character (push: a
//                                       CreatePlayer goes with it)
//   ["save", id]                        server.save_now
//   ["chat", id, text, error]           server.send_chat
//   ["chat_entry", id, entry]           server.send_chat_entry
//   ["delta", id, delta]                server.send_delta (Godot-shaped)
//   ["control", id, name, value]        server.client_control
//   ["event", name, object_id]          _eschaton_event: the depository's
//                                       "deposit", "open" or "close", for the
//                                       hub's decor and portals (Room
//                                       _show_key_pillars, _play_cathedral_
//                                       opening, _sync_cathedral)
//   ["home", id, station]               _sync_home and the screen's
//                                       manifest clip (HomeDecor.
//                                       play_dispenser; -1: none)
//
// Data: native/standalone/data/hub_shops.json
// (tools/godot_export_hub_shops.gd, with --check): the stands' and pillars'
// boxes (eschaton_map.gd RECTS_BY_ID, INTERACTABLES), each hat's stock spot
// at each stand (HatStand: its art's bounds centred on the stand) and clip
// time, and retail_game.gd's constants.
// Held to Godot by tools/hub_shops_check.py: the rows against the Godot hub's
// own CreateWorld (over the wire), every press against retail_game.gd's own
// handlers (tools/godot_hub_shops_record.gd).
//
// Ids: the stands are Godot nodes, published at 2000000 / 3000000 + their
// room's NetCapture.Ids number. MEASURED (the Godot hub's CreateWorld,
// 2026-11-22): the training dummy takes 1-2, Enter Home 3, the pillars 4-11,
// the Santa stand 12, the hat stands 13/15/17/19 (stock 14/16/18/20), the
// skin stands 21-22, the UC exchange 23. A rotation's new hat stands take
// the next numbers (set_next_id when the hub hands out numbers itself).

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cmath>
#include <functional>
#include <string>

namespace standalone {

// A client pressing or typing, as retail_game.gd reads it.
struct HubClient {
	int64_t id = 0;
	godot::Dictionary character;   // server.get_character(id)
	godot::String account;         // server.get_account_name
	godot::String faction;         // _faction_name: its faction's name, ""
	godot::String module_info;     // server.get_module_info (report 136)
	int64_t level = 1;             // mission_score.level_for(_simulator.experience)
	bool in_eschaton = false;      // it plays in Eschaton (the key master's reach)
	godot::Vector2 feet = godot::Vector2(INFINITY, INFINITY); // its proxy's global_position
	bool has_proxy = false;        // players.has(id): _press_rect's box
	godot::Vector2 proxy_feet;     // its proxy's net_feet
	godot::Vector2 proxy_size;     // and size
	bool key_paid = false;         // server.take_key_drop(id, zone, KEY_PAID_MS)
};

class HubShops {
public:
	// data/hub_shops.json, read once
	static bool load_data(const godot::String &path, std::string *r_error);
	static bool data_loaded();

	// the multiplayer hub (retail_game.gd _setup_depository: every pillar
	// empty, the Cathedral shut)
	HubShops();

	// the stands' rows for a publication at `unix_seconds` ({objid: props})
	godot::Dictionary rows(int64_t unix_seconds);
	// the hat shop's stock alone, as overrides of the hub scene's rows: the
	// four hat stands' press rows (2000000 + n: interactreaction.itempurchase,
	// this window's hat) and their stock art (3000000 + n + 1: its loot-* vid
	// and spot), {objid: props}. Not random: HatShop.offers is a rotation,
	// pinned by the time alone -- window k = floor(unix_seconds / period)
	// (period 1800 s, or BARSTEAK_HAT_ROTATION_S as room.gd _hat_period reads
	// it), stand i (194, 197, 200, 203) shows hat (5k + i) mod the 8 hats.
	// `r_removed`: the ids a rotation since the last call replaced (Godot
	// frees those stands: their rows go)
	godot::Dictionary stock_rows(int64_t unix_seconds, godot::Array *r_removed = nullptr);
	// whether `oid` is one of these targets (or the key master's bench)
	bool owns(int64_t oid) const;
	// a press on `oid`; `eschaton`: the clients playing in Eschaton (a
	// pillar's firework), `rng`: the hub's generator (its velocity: Godot's
	// global randi_range), `now_s`: unix seconds, `now_ms`: the clock the
	// opening's line waits on
	godot::Array press(const HubClient &client, int64_t oid, const godot::Array &eschaton, const godot::Ref<godot::RandomNumberGenerator> &rng,
			double now_s, int64_t now_ms);
	// a chat line before it is a command; `r_handled`: it was the key master's
	godot::Array text(const HubClient &client, const godot::String &line, bool *r_handled);
	// a client playing at last (_ask_key_master_window: does its module have
	// the key master's window?)
	godot::Array arrived(const HubClient &client);
	// the Home's creation station of class `type` (`starter`: the stock
	// starter, retail_game.gd _stock_starter; `charid`: the new shell's)
	godot::Array create_shell(const HubClient &client, int64_t type, const godot::Dictionary &starter, int64_t charid);
	// the Home's Toaster station
	godot::Array toaster_station(const HubClient &client, int64_t charid);
	// _become_toaster: a Spark becomes a Toaster (ExtraShells.manifest), the
	// Home station's and a /spawn toaster dispenser's (`r_ok`: it did)
	static godot::Array become_toaster(const HubClient &client, int64_t charid, bool *r_ok);
	// the Derelict's sealed portal (retail_game.gd _derelict_sealed_press):
	// its line, and the Unknown key the client's own keyuse took watched for
	// KEY_PAID_MS (3000) to be handed back (derelict_refunds at once, as Godot)
	godot::Array derelict_sealed(const HubClient &client, int64_t now_ms, const std::function<bool(int64_t id, int64_t zone)> &take_key_drop,
			const std::function<bool(int64_t id)> &present);
	// _derelict_refunds_due, each publication: a client whose report gave up
	// that key (`take_key_drop`: StarBreakServer.take_key_drop(id, zone,
	// KEY_PAID_MS)) gets it back (a STAT_KEY StatBoost of the zone); a watch
	// ends at its time or when the client is gone (`present`)
	godot::Array derelict_refunds(int64_t now_ms, const std::function<bool(int64_t id, int64_t zone)> &take_key_drop,
			const std::function<bool(int64_t id)> &present);
	// each publication: the Cathedral's window over, its opening's line due
	// (`online`: every client online, retail_game.gd online_ids)
	godot::Array tick(double now_s, int64_t now_ms, const godot::Array &online);

	// the depository: {pillar object id: keys in}; the Cathedral's window
	const godot::Dictionary &depository() const { return counts; }
	double sc_open_until() const { return open_until; }
	bool sc_open(double now_s) const;
	// /opensc (KeyDepository.fill_all and cathedral_opened_by_command)
	godot::Array fill_all(double now_s, int64_t now_ms);
	// for checks: the depository's counts and the Cathedral's window as given
	void set_depository(const godot::Dictionary &pillar_counts, double until);
	// the lodge's constants (eschaton_wings.gd LODGE_*), for room_offers.cpp:
	// {"clip", "feet", "id", "ms", "envelope"}
	static godot::Dictionary lodge();
	// the hat stands' rotation (room.gd _hat_period: BARSTEAK_HAT_ROTATION_S)
	void set_hat_period(int64_t seconds) { hat_period = seconds; }
	void set_next_id(int64_t next) { next_id = next; }
	// the next `count` NetCapture.Ids numbers, for a node the hub makes itself
	// (the Cathedral's portal and its art: retail_game.gd ids.of at its first
	// capture), from the same count as a rotation's hat stands
	int64_t take_ids(int64_t count) {
		const int64_t id = next_id;
		next_id += count;
		return id;
	}
	// the key master's bench moved with Eschaton's wings (eschaton_wings.gd
	// moved_offset; 0 while the standalone hub has no wings)
	void set_key_master_offset(double dx) { km_offset = dx; }

	// the Derelict refunds watched, for checks: {client id: until ms}
	const godot::Dictionary &derelict_watch() const { return refunds; }
	// the press ids of the current stands, for checks: {oid: kind}
	godot::Dictionary targets() const;
	// the press id of the pillar with that object id, the skin stand with that
	// record stand id, the window's index-th hat stand; -1 for none
	int64_t pillar_target(int64_t object_id) const;
	int64_t skin_target(int64_t stand) const;
	int64_t hat_target(int64_t index) const;

private:
	void eschaton_event(godot::Array &out, const godot::String &event, int64_t object_id, int64_t now_ms);
	godot::Array deposit(const HubClient &client, int64_t object_id, const godot::Array &eschaton, const godot::Ref<godot::RandomNumberGenerator> &rng,
			double now_s, int64_t now_ms);
	void refresh_hats(int64_t unix_seconds);
	void hat_rows(godot::Dictionary &out) const;

	godot::Dictionary counts;       // PlayerStats.depository
	double open_until = 0.0;        // PlayerStats.sc_open_until
	int64_t announce_at = 0;        // _sc_open_announce_at
	bool open_seen = false;         // _sc_open_seen
	int64_t fireworks = 0;          // _fireworks
	godot::Dictionary km_window;    // _km_window: client id -> true
	godot::Dictionary refunds;      // _derelict_refunds: client id -> until (ms)
	int64_t hat_period = 0;
	godot::Array hat_offers;        // this window's HatShop.offers
	godot::Array hat_ids;           // their stands' Ids numbers
	godot::Array replaced;          // the ids a rotation replaced, not yet handed out
	int64_t next_id = 24;
	double km_offset = 0.0;
};

} // namespace standalone
