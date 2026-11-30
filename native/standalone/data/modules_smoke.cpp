// modules_smoke: calls each module linked into the standalone build once with
// a known answer (the Godot build's answer for the same input), so a missing
// compat API or symbol fails here rather than when the module is first used.
#include <faction_book.h>
#include <hat_shop.h>
#include <loot_press.h>
#include <mission_rewards.h>
#include <publish_fixups.h>
#include <room_host_split.h>
#include <run_rules.h>
#include <shell_station_native.h>
#include <shield_sweep.h>
#include <social_chat.h>

#include <bs_compat/engine.hpp>

#include <cstdio>

using namespace godot;

static int failures = 0;
static void expect(const char *what, const Variant &got, const Variant &want) {
	const bool ok = got == want;
	if (!ok) ++failures;
	std::printf("[%s] %s: %s\n", ok ? "ok" : "FAIL", what, (ok ? got.stringify() : got.stringify() + "  want " + want.stringify()).bs_utf8().c_str());
}

int main() {
	expect("FactionBook.name_problem", FactionBook::name_problem("Bad!"), "A faction name uses letters, digits and spaces.");
	Dictionary factions;
	Dictionary invites;
	Dictionary character;
	Dictionary account;
	account["ec"] = int64_t(60000);
	character["accountprops"] = account;
	Array effects = FactionBook::register_faction(factions, invites, 2, "Ann", " Red ", character, 50000);
	expect("FactionBook.register_faction effects", int64_t(effects.size()), int64_t(3));
	expect("FactionBook.faction_of", FactionBook::faction_of(factions, "ann"), "red");
	Array online = Array::make(Array::make(int64_t(2), "Ann"));
	expect("SocialChat.roster_lines", Variant(SocialChat::roster_lines("red", factions, online)), Variant(PackedStringArray({ "Red (1):", "Ann - Owner (online)" })));
	Dictionary damage;
	damage[int64_t(3)] = int64_t(100);
	damage[int64_t(2)] = int64_t(300);
	expect("MissionRewards.callout_pick", MissionRewards::callout_pick(damage, 0.05), int64_t(2));
	Dictionary counts, zones, tables;
	counts["efb"] = int64_t(1);
	counts["sc"] = int64_t(0);
	zones["efb"] = int64_t(19);
	zones["sc"] = int64_t(17);
	tables["zones"] = zones;
	tables["custom"] = Dictionary();
	expect("MissionRewards.deeds", MissionRewards::deeds(counts, tables), int64_t(1 | (1 << 19)));
	expect("LootPress.kit_lost", LootPress::kit_lost(Array::make(1, 2, 2, 3), Array::make(2, 3)), Array::make(1, 2));
	Array shields = Array::make(Rect2(100, 100, 20, 40));
	expect("ShieldSweep.swept_touches", ShieldSweep::swept_touches(shields, Rect2(130, 110, 4, 4), Vector2(40, 0)), true);
	Dictionary link;
	link["requires"] = "mid_defeated";
	Dictionary defeated;
	defeated["mid"] = true;
	expect("RunRules.allows", RunRules::allows("tl_run", Dictionary(), Dictionary(), defeated, Array(), "entry", Dictionary(), link, ""), int64_t(1));
	Dictionary door;
	door["xmp"] = int64_t(51200);
	door["ymp"] = int64_t(0);
	door["wmp"] = int64_t(10240);
	door["hmp"] = int64_t(20480);
	door["vid"] = "sc.coredoor";
	expect("RunRules.boundary_rect", RunRules::boundary_rect(door), Rect2(110, 0, 10, 40));
	Dictionary manifest;
	expect("RoomHostSplit.cathedral_parts", RoomHostSplit::cathedral_parts(manifest, Array::make("entry", "boss"), 2, "entry"),
			Array::make(Array::make("entry"), Array::make("boss")));
	Dictionary out;
	Dictionary pad;
	pad["interact"] = int64_t(0);
	out[int64_t(61)] = pad;
	PublishFixups::boss_telepads(out, Array::make(Array::make(62, 58)));
	expect("PublishFixups.boss_telepads", Dictionary(out[int64_t(61)])["interact"], int64_t(1));
	Dictionary rules;
	rules["type"] = int64_t(10400);
	for (const char *k : { "name", "price", "currency", "lootvid", "imagemap_stat", "imagemap" }) rules[k] = int64_t(0);
	expect("HatShop.santa_description", Dictionary(HatShop::santa_description(Dictionary(), rules))["type"], int64_t(10400));
	Dictionary starter;
	Dictionary shell;
	shell["type"] = int64_t(3);
	starter["charprops"] = shell;
	expect("ShellStationNative.stock_shell", Dictionary(ShellStationNative::stock_shell(starter, 3))["type"], int64_t(3));
	std::printf("MODULES_SMOKE %s (%d failures)\n", failures ? "FAIL" : "PASS", failures);
	return failures ? 1 : 0;
}
