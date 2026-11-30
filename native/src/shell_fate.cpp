#include "shell_fate.h"

#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;
using namespace script_values;

namespace {

int64_t roundi(double v) { return int64_t(std::round(v)); }
bool is_dict(const Variant &v) { return v.get_type() == Variant::DICTIONARY; }
Dictionary spark_props() {
	Dictionary props;
	props["charid"] = 0;
	props["type"] = 0;
	return props;
}

} // namespace

Dictionary ShellFate::spark_pos(const Vector2 &net_feet, const Vector2 &body) {
	Dictionary pos;
	pos["xmp"] = roundi((double(net_feet.x) - double(body.x) * 0.5) * 512.0);
	pos["ymp"] = roundi((double(net_feet.y) - double(body.y)) * 512.0);
	pos["wmp"] = roundi(double(body.x) * 512.0);
	pos["hmp"] = roundi(double(body.y) * 512.0);
	return pos;
}

Variant ShellFate::become_spark(Dictionary character, bool has_player, int64_t player_max, const Vector2 &net_feet, const Vector2 &body) {
	const Variant simulator_v = character.get("_simulator", Dictionary());
	if (!is_dict(simulator_v)) return Variant();
	Dictionary simulator = simulator_v;
	if (!simulator.has("fallen_charprops")) {
		if (!character.has("charprops")) return Variant();
		const Variant props = character["charprops"];
		// (`.duplicate(true)`: a Dictionary's, or an Array's)
		if (is_dict(props)) simulator["fallen_charprops"] = Dictionary(props).duplicate(true);
		else if (props.get_type() == Variant::ARRAY) simulator["fallen_charprops"] = Array(props).duplicate(true);
		else return Variant();
		if (has_player && player_max > 0) simulator["fallen_max_health"] = player_max;
	}
	character["_simulator"] = simulator;
	character["charprops"] = spark_props();
	character["playertype"] = 2;
	// The Spark appears where the shell fell (the avatar is already gone).
	if (has_player) character["pos"] = spark_pos(net_feet, body);
	return true;
}

Variant ShellFate::max_health(const Dictionary &character, int64_t player_max) {
	const Variant simulator_v = character.get("_simulator", Dictionary());
	if (!is_dict(simulator_v)) return Variant();
	const Dictionary simulator = simulator_v;
	if (simulator.has("fallen_max_health")) {
		if (!num_ok(simulator["fallen_max_health"])) return Variant();
		return as_int(simulator["fallen_max_health"]);
	}
	if (player_max > 1) return player_max;
	if (!character.has("charprops") || !is_dict(character["charprops"])) return Variant();
	const Variant most = Dictionary(character["charprops"]).get("maxhitpoints", 150);
	if (!num_ok(most)) return Variant();
	return std::max<int64_t>(1, as_int(most));
}

Variant ShellFate::restore_shell(Dictionary character, bool was_down, bool refresh, int64_t player_max) {
	const Variant simulator_v = character.get("_simulator", Dictionary());
	if (!is_dict(simulator_v)) return Variant();
	Dictionary simulator = simulator_v;
	const bool fallen = simulator.has("fallen_charprops");
	if (!fallen && !was_down && !refresh) return false;
	// the shell that will stand: check it before anything changes
	const Variant props_v = fallen ? Variant(simulator["fallen_charprops"]) : character.get("charprops", Variant());
	if (!is_dict(props_v) || (!fallen && !character.has("charprops"))) return Variant();
	Dictionary props = props_v;
	int64_t health = 0;
	if (simulator.has("fallen_max_health")) {
		if (!num_ok(simulator["fallen_max_health"])) return Variant();
		health = as_int(simulator["fallen_max_health"]);
	} else if (player_max > 1) {
		health = player_max;
	} else {
		const Variant most = props.get("maxhitpoints", 150);
		if (!num_ok(most)) return Variant();
		health = std::max<int64_t>(1, as_int(most));
	}
	if (!num_ok(props.get("type", 0))) return Variant();
	if (fallen) {
		character["charprops"] = props;
		simulator.erase("fallen_charprops");
		character["_simulator"] = simulator;
	}
	// MEASURED: a CreatePlayer without hitpoints starts the shell at 0 HP.
	props["hitpoints"] = health;
	simulator.erase("fallen_max_health");
	character["playertype"] = as_int(props.get("type", 0)) == 0 ? 2 : 1;
	return true;
}

Variant ShellFate::shell_lost(Dictionary character, bool has_player, int64_t player_max, const Vector2 &net_feet, const Vector2 &body, int64_t default_type) {
	if (!character.has("charprops") || !is_dict(character["charprops"])) return Variant();
	const Dictionary props = character["charprops"];
	if (!num_ok(props.get("type", default_type))) return Variant();
	const Variant simulator_v = character.get("_simulator", Dictionary());
	if (!is_dict(simulator_v)) return Variant();
	const int64_t lost_type = as_int(props.get("type", default_type));
	const Dictionary lost_shell = props.duplicate(true);
	character["charprops"] = spark_props();
	character["playertype"] = 2;
	// The Spark appears where the shell fell.
	if (has_player) character["pos"] = spark_pos(net_feet, body);
	Dictionary simulator = simulator_v;
	simulator.erase("fallen_charprops");
	simulator.erase("fallen_max_health");
	simulator["lost_shell_type"] = lost_type;
	simulator["lost_shell"] = lost_shell;
	if (has_player && player_max > 1) simulator["lost_max_health"] = player_max;
	return simulator;
}

Variant ShellFate::revive_lost(Dictionary character) {
	const Variant simulator_v = character.get("_simulator", Dictionary());
	if (!is_dict(simulator_v)) return Variant();
	Dictionary simulator = simulator_v;
	const Variant shell_v = simulator.get("lost_shell", Dictionary());
	if (!is_dict(shell_v)) return Variant();
	Dictionary shell = shell_v;
	if (shell.is_empty()) return false;
	// The shell's full health as the client last reported it (base, gear
	// and boosts); a CreatePlayer without hitpoints starts it at 0 HP.
	const Variant most = shell.get("maxhitpoints", 150);
	if (!num_ok(most)) return Variant();
	const Variant health = simulator.get("lost_max_health", std::max<int64_t>(1, as_int(most)));
	if (!num_ok(health)) return Variant();
	shell["hitpoints"] = as_int(health);
	character["charprops"] = shell;
	character["playertype"] = 1;
	simulator.erase("lost_shell");
	simulator.erase("lost_shell_type");
	simulator.erase("lost_max_health");
	// its death XP stays paid: a later death pays only what it gained since
	if (simulator.has("death_xp_given")) simulator["death_xp_revived"] = simulator["death_xp_given"];
	character["_simulator"] = simulator;
	return true;
}

Variant ShellFate::retire_shell_aside(Dictionary character) {
	const Variant simulator_v = character.get("_simulator", Dictionary());
	if (!is_dict(simulator_v)) return Variant();
	Dictionary simulator = simulator_v;
	if (!simulator.has("extra_shell_aside") || !is_dict(simulator["extra_shell_aside"])) return Array();
	const Dictionary aside = simulator["extra_shell_aside"];
	const Variant props_v = aside.get("charprops", Dictionary());
	if (!is_dict(props_v)) return Variant();
	const Dictionary props = props_v;
	const Variant own = character.get("charprops", Dictionary());
	if (!is_dict(own) || !num_ok(Dictionary(own).get("type", 0))) return Variant();
	const int64_t active = as_int(Dictionary(own).get("type", 0));
	const bool to_active = active == 0 || active == 4 || active == 6;
	if (!num_ok(props.get("type", 0))) {
		// the script reads the aside's type on every path but one: a full bay
		if (to_active) return Variant();
	}
	if (to_active) {
		character["charprops"] = !props.is_empty() ? Variant(props) : Variant(spark_props());
		character["playertype"] = as_int(props.get("type", 0)) == 0 ? 2 : 1;
	} else {
		const Variant stored_v = character.get("slottedcharprops", Array());
		if (stored_v.get_type() != Variant::ARRAY) return Variant();
		Array stored = stored_v;
		bool used[4] = { false, false, false, false };
		for (int64_t i = 0; i < stored.size(); ++i) {
			if (!is_dict(stored[i])) return Variant();
			const Variant slot = Dictionary(stored[i]).get("charslotid", -1);
			if (!num_ok(slot)) return Variant();
			const int64_t at = as_int(slot);
			if (at >= 0 && at < 4) used[at] = true;
		}
		int64_t free = -1;
		for (int64_t slot = 0; slot < 4; ++slot) {
			if (!used[slot]) {
				free = slot;
				break;
			}
		}
		if (free < 0) return Array();
		if (!num_ok(props.get("type", 0))) return Variant();
		if (as_int(props.get("type", 0)) == 0) return Array();
		Dictionary shelved = props.duplicate(true);
		shelved["charslotid"] = free;
		stored.append(shelved);
		character["slottedcharprops"] = stored;
	}
	simulator.erase("extra_shell_aside");
	character["_simulator"] = simulator;
	return Array::make(active, as_int(props.get("type", 0)), String(to_active ? "active" : "bay"));
}

Variant ShellFate::put_account_score(Dictionary character, int64_t total, int64_t deeds) {
	const Variant account_v = character.get("accountprops", Dictionary());
	if (!is_dict(account_v)) return Variant();
	Dictionary account = account_v;
	const Variant progress_v = account.get("progress", Dictionary());
	if (!is_dict(progress_v)) return Variant();
	Dictionary progress = progress_v;
	progress["totalscore"] = total;
	progress["deeds"] = deeds;
	account["progress"] = progress;
	character["accountprops"] = account;
	return true;
}

Variant ShellFate::account_score_stale(const Dictionary &character, int64_t total, int64_t deeds) {
	if (!character.has("accountprops") || !is_dict(character["accountprops"])) return Variant();
	const Variant progress_v = Dictionary(character["accountprops"]).get("progress", Dictionary());
	if (!is_dict(progress_v)) return Variant();
	const Dictionary progress = progress_v;
	const Variant saved = progress.get("totalscore", -1);
	if (!num_ok(saved)) return Variant();
	if (as_int(saved) != total) return true;
	const Variant saved_deeds = progress.get("deeds", -1);
	if (!num_ok(saved_deeds)) return Variant();
	return as_int(saved_deeds) != deeds;
}

Variant ShellFate::level_check(Dictionary check, const Variant &client_level, int64_t xp, int64_t level) {
	if (!num_ok(client_level)) return Variant();
	if (as_int(client_level) == level) {
		check["sent"] = 0;
		return false;
	}
	if (!check.has("xp") || !num_ok(check["xp"])) return Variant();
	const bool other_xp = as_int(check["xp"]) != xp;
	if (!other_xp && (!check.has("sent") || !num_ok(check["sent"]))) return Variant();
	const int64_t sent = other_xp ? 0 : as_int(check["sent"]);
	if (other_xp) check["sent"] = 0;
	if (sent >= 3) return false;
	check["xp"] = xp;
	check["sent"] = sent + 1;
	return true;
}

void ShellFate::_bind_methods() {
	ClassDB::bind_static_method("ShellFate", D_METHOD("spark_pos", "net_feet", "body"), &ShellFate::spark_pos);
	ClassDB::bind_static_method("ShellFate", D_METHOD("become_spark", "character", "has_player", "player_max", "net_feet", "body"), &ShellFate::become_spark);
	ClassDB::bind_static_method("ShellFate", D_METHOD("max_health", "character", "player_max"), &ShellFate::max_health);
	ClassDB::bind_static_method("ShellFate", D_METHOD("restore_shell", "character", "was_down", "refresh", "player_max"), &ShellFate::restore_shell);
	ClassDB::bind_static_method("ShellFate", D_METHOD("shell_lost", "character", "has_player", "player_max", "net_feet", "body", "default_type"), &ShellFate::shell_lost);
	ClassDB::bind_static_method("ShellFate", D_METHOD("revive_lost", "character"), &ShellFate::revive_lost);
	ClassDB::bind_static_method("ShellFate", D_METHOD("retire_shell_aside", "character"), &ShellFate::retire_shell_aside);
	ClassDB::bind_static_method("ShellFate", D_METHOD("put_account_score", "character", "total", "deeds"), &ShellFate::put_account_score);
	ClassDB::bind_static_method("ShellFate", D_METHOD("account_score_stale", "character", "total", "deeds"), &ShellFate::account_score_stale);
	ClassDB::bind_static_method("ShellFate", D_METHOD("level_check", "check", "client_level", "xp", "level"), &ShellFate::level_check);
}
