#pragma once

// Array.sort_custom(func) with Godot's own sort, on a C++ comparator (lane MB).
//
// The engine's Array::sort_custom runs SortArray<Variant, its Callable
// comparator, true> (introsort, median of three, final insertion sort; the
// validating build, whose "bad comparison function" checks also stop a
// partition early) over the array in place. This runs the same SortArray
// (godot-cpp's copy of the engine's template) over the array's elements with
// a plain function, so equal keys keep the script's order exactly, and it
// needs no Callable or callable_mp: it builds in native/standalone too
// (compat has neither callable_mp nor the engine's sort_custom; its
// bs_sort_custom is std::sort, a different order for equal keys).

#include <godot_cpp/templates/sort_array.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <vector>

namespace mb {

struct VariantLess {
	bool (*plain)(const godot::Variant &, const godot::Variant &) = nullptr;
	bool (*with)(const godot::Variant &, const godot::Variant &, const void *) = nullptr;
	const void *context = nullptr;
	bool operator()(const godot::Variant &a, const godot::Variant &b) const {
		return plain != nullptr ? plain(a, b) : with(a, b, context);
	}
};

inline void sort_custom(godot::Array array, const VariantLess &less) {
	const int64_t n = array.size();
	std::vector<godot::Variant> items(size_t(n > 0 ? n : 0));
	for (int64_t i = 0; i < n; i++) items[size_t(i)] = array[i];
	godot::SortArray<godot::Variant, VariantLess, true> sorter;
	sorter.compare = less;
	sorter.sort(items.data(), n);
	for (int64_t i = 0; i < n; i++) array[i] = items[size_t(i)];
}

// a static comparator
inline void sort_custom(godot::Array array, bool (*less)(const godot::Variant &, const godot::Variant &)) {
	VariantLess l;
	l.plain = less;
	sort_custom(array, l);
}

// a comparator of an object's: less(a, b, self)
inline void sort_custom(godot::Array array, bool (*less)(const godot::Variant &, const godot::Variant &, const void *), const void *self) {
	VariantLess l;
	l.with = less;
	l.context = self;
	sort_custom(array, l);
}

} // namespace mb
