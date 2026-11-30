#include "command_rules.h"

#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>

using namespace godot;
using namespace script_values;

namespace {

Dictionary ok_destination(const String &destination) {
	Dictionary out;
	out["ok"] = true;
	out["destination"] = destination;
	return out;
}
Dictionary refused(const String &message) {
	Dictionary out;
	out["ok"] = false;
	out["message"] = message;
	return out;
}
bool one_of(const String &word, std::initializer_list<const char *> list) {
	for (const char *each : list) {
		if (word == String(each)) return true;
	}
	return false;
}
String plural(int64_t n) { return n == 1 ? String("") : String("s"); }

} // namespace

Variant CommandRules::map_destination(const String &args, const Dictionary &map_names, const Dictionary &sc_mids) {
	const PackedStringArray words = args.strip_edges().to_lower().split(" ", false);
	if (words.is_empty()) return refused("Usage: /map <map> [room]. Type /maps.");
	const String first = words[0];
	const Variant named = map_names.get(first, String());
	if (!str_ok(named)) return Variant();
	const String base = named;
	String room = String("_").join(words.slice(1));
	if (base.is_empty()) return ok_destination(room.is_empty() ? args.strip_edges() : first + String("@") + room);
	const bool start = one_of(room, { "start", "entry", "first", "floor1", "floor_1" });
	if (one_of(base, { "eschaton", "home", "hive", "hive_elite", "hulk_normal" })) {
		if (room.is_empty() || room == String("boss")) return ok_destination(base);
		return refused(first + String(" has no rooms to pick. Type /maps."));
	}
	// the Derelict starts in its first room: its bridge has no boss fight yet
	if (base == String("derelict_run") && room.is_empty()) return ok_destination(base);
	// WorldRunState.boss_destination
	if (room.is_empty() || room == String("boss")) return ok_destination(base.get_slice("@", 0) + String("@boss@default"));
	if (start) return ok_destination(base);
	if (one_of(base, { "sc_run", "esc_run" })) {
		if (room == String("mid")) return refused(String("The Star Cathedral has four mids: /map ") + first + String(" patriarch | bonesaw | hive | jump"));
		const Variant mid = sc_mids.get(room, room);
		if (!str_ok(mid)) return Variant();
		room = mid;
	}
	Dictionary out;
	out["base"] = base;
	out["room"] = room;
	return out;
}

Variant CommandRules::map_room(const String &base, const String &room_in, const Array &roles) {
	String room = room_in;
	// a run whose rooms are numbered (EUB: room_05_mid, room_07_wave): the
	// first room of that kind
	if (!roles.is_empty() && !roles.has(room)) {
		const String suffix = String("_") + room;
		for (int64_t i = 0; i < roles.size(); ++i) {
			if (!str_ok(roles[i])) return Variant();
			const String role = roles[i];
			if (role.ends_with(suffix)) {
				room = role;
				break;
			}
		}
	}
	return ok_destination(base + String("@") + room);
}

Variant CommandRules::scboss(const Variant &runtime_in, const String &rest, const String &usage) {
	if (runtime_in.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary runtime = runtime_in;
	Dictionary boss;
	if (runtime.get("boss", Variant()).get_type() == Variant::DICTIONARY) boss = runtime["boss"];
	const Variant state_v = boss.get("state", String("intro")), stage_v = boss.get("stage", 0), platforms_v = runtime.get("platform_state", String());
	const Variant age_v = boss.get("stage_age_s", 0.0), time_v = runtime.get("time", 0.0);
	if (!str_ok(state_v) || !num_ok(stage_v) || !str_ok(platforms_v) || !num_ok(age_v) || !num_ok(time_v)) return Variant();
	const String state = state_v, platforms = platforms_v;
	const int64_t stage = as_int(stage_v);
	const String where = String("SC boss: ") + state + String(", stage ") + num(stage) + String(" (") + f0(as_float(age_v)) + String(" s in), platforms ") +
			platforms + String(", fight time ") + f0(as_float(time_v)) + String(" s.");
	const auto answer = [&where](const String &line, const String &skip) { return Array::make(line, skip, where); };
	String target = rest.strip_edges().to_lower();
	if (target.is_empty()) return answer(where + String(" ") + usage, String());
	if (target.is_valid_int()) target = String("stage ") + target;
	const bool staged = target.begins_with("stage ");
	const int64_t asked = target == String("final") ? 5 : staged ? target.trim_prefix("stage ").to_int() : -1;
	if (!(one_of(target, { "fight", "halves", "orbit", "final", "next" }) || (staged && target.trim_prefix("stage ").is_valid_int() && asked >= 1 && asked <= 5)))
		return answer(String("Usage: ") + usage, String());
	if (state == String("done")) return answer(String("The boss is already down. ") + where, String());
	if (target == String("fight") && state != String("intro")) return answer(String("The fight has already begun. ") + where, String());
	if (target == String("halves") && platforms != String("initial")) return answer(String("The ledge has already split. ") + where, String());
	if (target == String("orbit") && !one_of(platforms, { "initial", "split" })) return answer(String("The platforms are past the halves already. ") + where, String());
	if (asked >= 1 && asked <= stage) return answer(String("Already at stage ") + num(stage) + String("; /scboss cannot go back. ") + where, String());
	if (target == String("next") && stage == 5) return answer(String("Defeating the boss now. ") + where, target);
	return answer(String("Skipping to ") + target + String(". ") + where, target);
}

Array CommandRules::teleport_words(const String &text) {
	const PackedStringArray parts = text.strip_edges().split(" ", false, 1);
	const String command = parts.size() > 0 ? String(parts[0]).to_lower() : String();
	if (command == String("/tpall")) return Array::make(1, command, String());
	if (one_of(command, { "/invis", "/vanish" })) return Array::make(2, command, parts.size() > 1 ? String(parts[1]).strip_edges().to_lower() : String());
	if (!one_of(command, { "/tp", "/tphere", "/bring" })) return Array::make(0, command, String());
	return Array::make(3, command, parts.size() > 1 ? String(parts[1]).strip_edges() : String());
}

Dictionary CommandRules::teleport_plan(const String &command, const String &who, int64_t id, int64_t other, bool hosts, bool remote_id, bool remote_other,
		bool placed_id, bool placed_other, const String &name_id, const String &name_other) {
	const bool to_them = command == String("/tp");
	const int64_t mover = to_them ? id : other, anchor = to_them ? other : id;
	Dictionary out;
	const auto refuse = [&](const String &line) {
		out["move"] = 0;
		out["line"] = line;
		out["told"] = String();
		out["mover"] = mover;
		out["anchor"] = anchor;
		out["fail"] = String();
		return out;
	};
	if (who.is_empty()) return refuse(String("Usage: ") + command + String(" <player>"));
	if (other < 0) return refuse(String("No player named '") + who + String("' is online."));
	if (other == id) return refuse("That is you.");
	const auto name = [&](int64_t whom) { return whom == id ? name_id : name_other; };
	const auto placed = [&](int64_t whom) { return whom == id ? placed_id : placed_other; };
	const auto remote = [&](int64_t whom) { return whom == id ? remote_id : remote_other; };
	const bool through_host = hosts && (remote_id || remote_other);
	if (through_host) {
		// either one is on a room host: the hub moves them through it
		if ((!remote(anchor) && !placed(anchor)) || (!remote(mover) && !placed(mover)))
			return refuse(name(!placed(anchor) ? anchor : mover) + String(" is still loading."));
	} else if (!placed_id || !placed_other) {
		return refuse((!placed_other ? who : String("You are")) + String(" is still loading."));
	}
	out["move"] = through_host ? 2 : 1;
	out["line"] = to_them ? String("Teleported to ") + name_other + String(".") : String("Brought ") + name_other + String(" to you.");
	out["told"] = to_them ? String() : name_id + String(" brought you to them.");
	out["mover"] = mover;
	out["anchor"] = anchor;
	out["fail"] = String("Could not move ") + name(mover) + String(" there.");
	return out;
}

Array CommandRules::invisible_command(const String &arg, bool hidden) {
	const bool on = arg.is_empty() ? !hidden : arg == String("on");
	if (!arg.is_empty() && !one_of(arg, { "on", "off" })) return Array::make(false, String("Usage: /invis [on|off]"), on);
	return Array::make(true, on ? String("You are invisible to other players. /invis again to appear.") : String("You are visible again."), on);
}

namespace {

// /quick and /quickserv's words: -1 a usage error, else what is wanted
int64_t switch_wanted(const String &text, bool current) {
	const PackedStringArray words = text.strip_edges().to_lower().split(" ", false);
	if (words.size() > 2 || (words.size() == 2 && !one_of(words[1], { "on", "off", "1", "0", "true", "false", "yes", "no" }))) return -1;
	if (words.size() == 2) return one_of(words[1], { "on", "1", "true", "yes" }) ? 1 : 0;
	return current ? 0 : 1;
}

} // namespace

Array CommandRules::quick_command(const String &text, bool current) {
	const int64_t wanted = switch_wanted(text, current);
	if (wanted < 0) return Array::make(false, String("Usage: /quick [on|off]"), !current);
	const bool want = wanted == 1;
	return Array::make(true, String("Quick mode is ") + String(want ? "on" : "off") + String(" for you: missions you open ") +
			String(want ? "start at the boss" : "start at the first door") + String("."), want);
}

Array CommandRules::quickserv_command(const String &text, bool current, const String &on_text, const String &off_text) {
	const int64_t wanted = switch_wanted(text, current);
	if (wanted < 0) return Array::make(false, String("Usage: /quickserv [on|off]"), !current, false);
	const bool want = wanted == 1;
	if (want == current) return Array::make(true, String("Quick mode is already ") + String(want ? "on" : "off") + String("."), want, false);
	return Array::make(true, want ? on_text : off_text, want, true);
}

Array CommandRules::roomlock_command(const String &text, bool locked) {
	const PackedStringArray words = text.strip_edges().to_lower().split(" ", false);
	if (words.size() == 1)
		return Array::make(String("/heal, /hurt and /revive are ") + String(locked ? "OFF" : "on") + String(" in this room. /roomlock on or /roomlock off."), -1);
	if (words.size() != 2 || !one_of(words[1], { "on", "off" }))
		return Array::make(String("Usage: /roomlock on  (turn /heal, /hurt, /revive off here)  or  /roomlock off"), -1);
	const bool want = words[1] == String("on");
	if (want == locked) return Array::make(String("Already ") + String(locked ? "locked" : "unlocked") + String("."), -1);
	return Array::make(want ? String("/heal, /hurt and /revive are turned off in this room.") : String("/heal, /hurt and /revive work again in this room."), want ? 1 : 0);
}

String CommandRules::kill_line(int64_t struck, bool keep) {
	if (keep)
		return String("Lethal damage to ") + num(struck) + String(" target") + plural(struck) +
				String(" here, and again twice a second until the boss falls (/kill off stops it).");
	if (struck == 0) return "Nothing here to kill.";
	return String("Lethal damage to ") + num(struck) + String(" target") + plural(struck) + String(" here.");
}

Variant CommandRules::kill_repeat(const Dictionary &record, const Variant &key, const Dictionary &locations, int64_t now) {
	if (!record.has("kill_by")) return Array();
	const Variant by = record["kill_by"];
	if (!num_ok(by)) return Variant();
	const int64_t id = as_int(by);
	if (record.has("boss_defeated_at")) return Array::make(id, String("boss"));
	const Variant at = locations.get(id, String());
	if (!str_ok(at) || !str_ok(key)) return Variant();
	if (String(at) != String(key)) return Array::make(id, String("left"));
	// `record.kill_started`: a missing key is a script error
	if (!record.has("kill_started") || !num_ok(record["kill_started"])) return Variant();
	if (now - as_int(record["kill_started"]) > KILL_LIMIT_MS) return Array::make(id, String("limit"));
	return Array::make(id, String());
}

Variant CommandRules::players_lines(int64_t id, bool admin, const Array &rows, const Dictionary &hidden, const Dictionary &remote_locations) {
	PackedStringArray lines;
	lines.push_back("Players:");
	for (int64_t i = 0; i < rows.size(); ++i) {
		if (rows[i].get_type() != Variant::ARRAY) return Variant();
		const Array row = rows[i];
		if (row.size() < 3 || row[0].get_type() != Variant::INT) return Variant();
		const int64_t other = row[0];
		const bool is_hidden = hidden.has(other);
		if (is_hidden && !admin && other != id) continue;
		const Variant where = remote_locations.get(other, row[2]);
		if (!str_ok(where)) return Variant();
		lines.push_back(row[1].stringify() + String(" - ") + String(where) + String(is_hidden ? " (invisible)" : ""));
	}
	return lines;
}

void CommandRules::_bind_methods() {
	ClassDB::bind_static_method("CommandRules", D_METHOD("map_destination", "args", "map_names", "sc_mids"), &CommandRules::map_destination);
	ClassDB::bind_static_method("CommandRules", D_METHOD("map_room", "base", "room", "roles"), &CommandRules::map_room);
	ClassDB::bind_static_method("CommandRules", D_METHOD("scboss", "runtime", "rest", "usage"), &CommandRules::scboss);
	ClassDB::bind_static_method("CommandRules", D_METHOD("teleport_words", "text"), &CommandRules::teleport_words);
	ClassDB::bind_static_method("CommandRules", D_METHOD("teleport_plan", "command", "who", "id", "other", "hosts", "remote_id", "remote_other", "placed_id", "placed_other", "name_id", "name_other"),
			&CommandRules::teleport_plan);
	ClassDB::bind_static_method("CommandRules", D_METHOD("invisible_command", "arg", "hidden"), &CommandRules::invisible_command);
	ClassDB::bind_static_method("CommandRules", D_METHOD("quick_command", "text", "current"), &CommandRules::quick_command);
	ClassDB::bind_static_method("CommandRules", D_METHOD("quickserv_command", "text", "current", "on_text", "off_text"), &CommandRules::quickserv_command);
	ClassDB::bind_static_method("CommandRules", D_METHOD("roomlock_command", "text", "locked"), &CommandRules::roomlock_command);
	ClassDB::bind_static_method("CommandRules", D_METHOD("kill_line", "struck", "keep"), &CommandRules::kill_line);
	ClassDB::bind_static_method("CommandRules", D_METHOD("kill_repeat", "record", "key", "locations", "now"), &CommandRules::kill_repeat);
	ClassDB::bind_static_method("CommandRules", D_METHOD("players_lines", "id", "admin", "rows", "hidden", "remote_locations"), &CommandRules::players_lines);
}
