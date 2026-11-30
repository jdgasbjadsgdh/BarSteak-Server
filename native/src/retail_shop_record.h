#pragma once

// retail_shop.gd's record work, engine-free (helper C, module C7): the
// Eschaton record's two shops for the original client (enable_retail), the
// Santa hat's item description (install), its stand's interact reaction and
// the purchase on the server's record (buy). The authored tables are here
// too (retail_shop.gd HAT_STANDS, EC_STANDS, COVERS, HAT_TYPE, ...;
// santa_shop.gd STOCK_OBJECT, STOCK_VID, ITEM_NAME, PRICE_EC, IMAGEMAP), so
// a server without the scripts has the whole of it; tables() gives them to
// the verifier to compare with the scripts'.
//
// enable_retail keeps the script's arithmetic (float(mp) sums in doubles
// into a real_t Vector2, the skin's offset * 512 in real_t, roundi back). It
// checks every row the script reads before it changes anything and answers
// false where the script would log an error (a row that is no [id, props],
// an id or a stand's box that is no number, a vid that is no String), the
// record unchanged; the script then runs. Script reference: retail_shop.gd
// _enable_retail_script, _santa_description_script, _buy_script
// (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class RetailShop : public godot::RefCounted {
	GDCLASS(RetailShop, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static constexpr int64_t HAT_TYPE = 10400; // the simulator's own item type for the Santa hat
	static constexpr int64_t STAT_IMAGEMAP = 60;
	static constexpr int64_t CURRENCY_EC = 0;
	static constexpr int64_t STOCK_OBJECT = 150; // the Santa stand's live stock slot
	static constexpr int64_t PRICE_EC = 100;
	static bool is_stand(int64_t object);
	static bool is_cover(const godot::String &vid);

	// {hat_stands, ec_stands, covers, hat_type, live_hat, stat_imagemap,
	// currency_ec, stock_object, stock_vid, item_name, price_ec, imagemap}
	static godot::Dictionary tables();
	// the record's shop rows, in place; false: the script's error, nothing changed
	static bool enable_retail(godot::Dictionary data);
	// the Santa hat's ItemDescription from the live hat's (`template_description`, {} when absent)
	static godot::Dictionary santa_description(const godot::Dictionary &template_description);
	// the stand's interact reaction, as the live stands carried it
	static godot::Dictionary reaction(int64_t hat_type);
	// {why: "" when bought, else "unregistered", "loading", "spark", "owned"
	// or "ec"; character: the record to store, when bought}
	static godot::Dictionary buy(const godot::Dictionary &character, int64_t hat_type);
};
