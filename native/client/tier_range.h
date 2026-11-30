// The Toaster's upgraded attacks' range, the part both client modules share
// (Mac retail_menu.cpp box_vec / star_use, Windows barsteak_client.cpp).
// USER-APPROVED 2026-11-13 (relayed): "Yes, add range"; research/docs/
// TOASTER_ANCIENT_SHELLS.md "Round 12". Platform-free, so
// research/tools/client_addons/tier_range_test.cpp builds and checks it alone.
//
// The original client takes no range from these items (DISASSEMBLED Mac and
// Windows 1.14.6): the Kick's reach is the `toaster` clip's BOX_HIT boxes
// (WorldObject::getBoxVec, world coordinates about the object's centre x) and
// the Star lasts Toaster::doStar's constant 3000 ms. The modules scale those
// for a Toaster whose equipped tier item says so.
#pragma once
#include <cstdint>

namespace tier {

// The server's item types (native/src/extra_shells.cpp): Ember (tier 2) and
// Amethyst (tier 3) Kick 10604 / 10605 and Star 10606 / 10607.
inline int percent(uint32_t type) {
	if (type == 10604 || type == 10606) return 200;
	if (type == 10605 || type == 10607) return 250;
	return 100;
}

// A hit box [x, x + w) (w may be negative: authored that way) reaching
// `percent` as far from `centre`, the object's middle: its near and far
// edges both move away from the centre.
inline void reach(int centre, int percent, int &x, int &w) {
	x = centre + int((int64_t(x) - centre) * percent / 100);
	w = int(int64_t(w) * percent / 100);
}

// The Star's countdown after doStar set it (ms). USER-REQUESTED 2026-11-14:
// "let's make all the stars have the same duration" -- every Star tier now
// keeps doStar's stock 3000 ms (Ember was 6 s, Amethyst 7.5 s); the tiers
// differ by damage only.
inline int star_countdown(int current, int /*percent*/) {
	return current;
}

// The Kick's reach as the item card shows it (USER-REPORTED 2026-11-14,
// relayed: "the toaster items in the inventory still don't have the stat
// descriptions. it should show the damage and stuff and range"): native px,
// the unit of the client's own Range lines (speed * lifetime / 256 for a
// shot: 375 for the Soidal Repeater, which flies 187.5 logical px). MEASURED
// (Round 12): the first two kicks reach about 17.5 logical px from the
// Toaster's middle, so 35; the tiers scale it (reach()).
inline int kick_range(uint32_t type) { return 35 * percent(type) / 100; }

} // namespace tier
