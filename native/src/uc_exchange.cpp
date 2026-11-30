#include "uc_exchange.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>

#include <algorithm>
#include <random>

using namespace godot;

namespace {

constexpr int64_t UC_PRICE = 100;   // DECOMPILED doReaction: StatBoost 26 -100, refused at 99 or fewer
constexpr int64_t LEVEL_UC = 10;    // USER: "leveling up gives u 10 uc each time"
constexpr int64_t STAND_OBJECT = 221; // MEASURED: `lobby.ucshop`
constexpr int64_t INTERACT_TYPE = 13; // MEASURED: object 221's idesc.type
// DECOMPILED score::getUCConversion (Mac 1.14.6, table at 0x1001b5660).
constexpr int64_t UC_CONVERSION[20] = {100, 105, 110, 115, 120, 130, 140, 155, 175, 200,
		250, 300, 375, 475, 600, 750, 1000, 1250, 1500, 2000};

int64_t uc_of(const Dictionary &character) {
	Dictionary account = character.get("accountprops", Dictionary());
	Dictionary progress = account.get("progress", Dictionary());
	return progress.get("uc", (int64_t)0);
}

void set_uc(Dictionary &character, int64_t uc) {
	Dictionary account = character["accountprops"];
	Dictionary progress = account.get("progress", Dictionary());
	progress["uc"] = uc;
	account["progress"] = progress;
	character["accountprops"] = account;
}

} // namespace

int64_t UcExchange::uc_price() { return UC_PRICE; }
int64_t UcExchange::level_uc() { return LEVEL_UC; }
int64_t UcExchange::stand_object() { return STAND_OBJECT; }
Rect2 UcExchange::stand_box() { return Rect2(423.5, 1840.0, 100.0, 160.0); }
int64_t UcExchange::interact_type() { return INTERACT_TYPE; }
String UcExchange::sound() { return "interact.purchase"; }

int64_t UcExchange::ec_for_level(int64_t level) {
	// level <= 0 reads the first entry; above 20 the last
	int64_t index = level <= 0 ? 0 : std::min<int64_t>(level - 1, 19);
	return UC_CONVERSION[index];
}

Dictionary UcExchange::reaction() {
	Dictionary out;
	out["convertuc"] = true;
	out["sound"] = sound();
	return out;
}

String UcExchange::refusal(int64_t uc) { return uc < UC_PRICE ? String("uc") : String(); }

Dictionary UcExchange::exchange(const Dictionary &character, int64_t level) {
	Dictionary out;
	out["ok"] = false;
	out["ec"] = (int64_t)0;
	if (!character.has("accountprops")) {
		out["why"] = "loading";
		return out;
	}
	String why = refusal(uc_of(character));
	out["why"] = why;
	if (!why.is_empty()) return out;
	Dictionary next = character.duplicate(true);
	Dictionary account = next["accountprops"];
	int64_t gain = ec_for_level(level);
	account["ec"] = int64_t(account.get("ec", (int64_t)0)) + gain;
	next["accountprops"] = account;
	set_uc(next, uc_of(character) - UC_PRICE);
	out["ok"] = true;
	out["ec"] = gain;
	out["character"] = next;
	return out;
}

Dictionary UcExchange::level_reward(const Dictionary &character, int64_t levels) {
	Dictionary out;
	int64_t gain = levels > 0 ? levels * LEVEL_UC : 0;
	out["uc"] = gain;
	if (gain == 0 || !character.has("accountprops")) {
		out["uc"] = (int64_t)0;
		out["character"] = character;
		return out;
	}
	Dictionary next = character.duplicate(true);
	set_uc(next, uc_of(character) + gain);
	out["character"] = next;
	return out;
}

int64_t UcExchange::chest_uc_pieces(const String &family, bool boss) {
	if (family != "sc") return 0;
	return boss ? 3 : 1;
}

Array UcExchange::chest_uc_roll(const String &family, bool boss, int64_t seed) {
	Array out;
	std::mt19937_64 rng{static_cast<uint64_t>(seed)};
	std::uniform_real_distribution<double> unit(0.0, 1.0);
	for (int64_t i = 0, n = chest_uc_pieces(family, boss); i < n; ++i) out.push_back(unit(rng) < 0.25 ? (int64_t)5 : (int64_t)1);
	return out;
}

int64_t UcExchange::uc_item_type(int64_t amount) {
	if (amount == 1) return 291;
	if (amount == 5) return 292;
	return 0;
}

void UcExchange::_bind_methods() {
	ClassDB::bind_static_method("UcExchange", D_METHOD("uc_price"), &UcExchange::uc_price);
	ClassDB::bind_static_method("UcExchange", D_METHOD("level_uc"), &UcExchange::level_uc);
	ClassDB::bind_static_method("UcExchange", D_METHOD("stand_object"), &UcExchange::stand_object);
	ClassDB::bind_static_method("UcExchange", D_METHOD("stand_box"), &UcExchange::stand_box);
	ClassDB::bind_static_method("UcExchange", D_METHOD("interact_type"), &UcExchange::interact_type);
	ClassDB::bind_static_method("UcExchange", D_METHOD("sound"), &UcExchange::sound);
	ClassDB::bind_static_method("UcExchange", D_METHOD("ec_for_level", "level"), &UcExchange::ec_for_level);
	ClassDB::bind_static_method("UcExchange", D_METHOD("reaction"), &UcExchange::reaction);
	ClassDB::bind_static_method("UcExchange", D_METHOD("refusal", "uc"), &UcExchange::refusal);
	ClassDB::bind_static_method("UcExchange", D_METHOD("exchange", "character", "level"), &UcExchange::exchange);
	ClassDB::bind_static_method("UcExchange", D_METHOD("level_reward", "character", "levels"), &UcExchange::level_reward);
	ClassDB::bind_static_method("UcExchange", D_METHOD("chest_uc_pieces", "family", "boss"), &UcExchange::chest_uc_pieces);
	ClassDB::bind_static_method("UcExchange", D_METHOD("chest_uc_roll", "family", "boss", "seed"), &UcExchange::chest_uc_roll);
	ClassDB::bind_static_method("UcExchange", D_METHOD("uc_item_type", "amount"), &UcExchange::uc_item_type);
}
