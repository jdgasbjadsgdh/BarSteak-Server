// The Rect2 / Color members the compat layer needs, without godot-cpp's
// rect2.cpp / color.cpp (which pull in godot-cpp's engine allocator).
// Same text as godot-cpp's own implementations.
#include <bs_compat/core.hpp>

namespace godot {

Rect2::operator String() const {
	return "[P: " + position.operator String() + ", S: " + size.operator String() + "]";
}

bool Rect2::is_equal_approx(const Rect2 &p_rect) const {
	return position.is_equal_approx(p_rect.position) && size.is_equal_approx(p_rect.size);
}

Color::operator String() const {
	return "(" + String::num(r, 4) + ", " + String::num(g, 4) + ", " + String::num(b, 4) + ", " + String::num(a, 4) + ")";
}

} // namespace godot
