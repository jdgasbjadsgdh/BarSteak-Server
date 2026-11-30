#pragma once

// The godot-cpp value types without the engine: packed arrays, Array,
// Dictionary, Object/RefCounted/Ref, and Variant.
//
// Semantics kept from Godot 4.7 (see native/standalone/README.md):
//  - Array and Dictionary are shared references (copies alias, as in Godot);
//    duplicate(deep) copies. Dictionary keeps insertion order.
//  - Strings and packed arrays are copy-on-write values.
//  - Dictionary keys: 1 and 1.0 are distinct, String "k" and StringName &"k"
//    are the same key (MEASURED, Godot 4.7.1 probe).
//  - Variant's constructor and conversion overload set is godot-cpp's, so a
//    `long long` (Linux) or `long` (macOS) argument is ambiguous exactly as it
//    is under godot-cpp.

#include "string.hpp"

#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/core/object_id.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rect2i.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector2i.hpp>
#include <godot_cpp/variant/vector3.hpp>
#include <godot_cpp/variant/vector3i.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <functional>
#include <initializer_list>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace godot {

class Object;
class Variant;

// ---- packed arrays ------------------------------------------------------------
// COW std::vector. `Arg` is the parameter type godot-cpp uses for elements
// (int64_t for the integer arrays, double for the float arrays).
template <typename T, typename Self, typename Arg = const T &>
class PackedArray {
protected:
	std::shared_ptr<std::vector<T>> items;
	static const std::vector<T> &none() {
		static const std::vector<T> empty;
		return empty;
	}
	const std::vector<T> &r() const { return items ? *items : none(); }
	std::vector<T> &w() {
		if (!items) items = std::make_shared<std::vector<T>>();
		else if (items.use_count() > 1) items = std::make_shared<std::vector<T>>(*items);
		return *items;
	}
	Self &self() { return static_cast<Self &>(*this); }

public:
	using value_type = T;
	PackedArray() = default;
	PackedArray(std::initializer_list<T> p_init) :
			items(std::make_shared<std::vector<T>>(p_init)) {}
	// compat extension
	explicit PackedArray(std::vector<T> p_items) :
			items(std::make_shared<std::vector<T>>(std::move(p_items))) {}
	const std::vector<T> &bs_vector() const { return r(); }
	std::vector<T> &bs_vector_w() { return w(); }

	int64_t size() const { return int64_t(r().size()); }
	bool is_empty() const { return r().empty(); }
	int64_t resize(int64_t p_size) {
		if (p_size < 0) return ERR_INVALID_PARAMETER;
		w().resize(size_t(p_size));
		return OK;
	}
	void clear() { w().clear(); }
	bool push_back(Arg p_value) {
		w().push_back(T(p_value));
		return true;
	}
	bool append(Arg p_value) { return push_back(p_value); }
	void append_array(const Self &p_array) {
		const auto &other = p_array.r();
		auto &mine = w();
		mine.insert(mine.end(), other.begin(), other.end());
	}
	int64_t insert(int64_t p_at, Arg p_value) {
		auto &v = w();
		if (p_at < 0 || p_at > int64_t(v.size())) return ERR_INVALID_PARAMETER;
		v.insert(v.begin() + p_at, T(p_value));
		return OK;
	}
	void remove_at(int64_t p_index) {
		auto &v = w();
		if (p_index < 0 || p_index >= int64_t(v.size())) return;
		v.erase(v.begin() + p_index);
	}
	void set(int64_t p_index, Arg p_value) {
		if (p_index >= 0 && p_index < size()) w()[size_t(p_index)] = T(p_value);
	}
	T get(int64_t p_index) const { return p_index >= 0 && p_index < size() ? r()[size_t(p_index)] : T(); }
	int64_t find(Arg p_value, int64_t p_from = 0) const {
		const auto &v = r();
		for (int64_t i = std::max<int64_t>(0, p_from); i < int64_t(v.size()); ++i)
			if (v[size_t(i)] == T(p_value)) return i;
		return -1;
	}
	int64_t rfind(Arg p_value, int64_t p_from = -1) const {
		const auto &v = r();
		int64_t i = p_from < 0 ? int64_t(v.size()) + p_from : std::min<int64_t>(p_from, int64_t(v.size()) - 1);
		for (; i >= 0; --i)
			if (v[size_t(i)] == T(p_value)) return i;
		return -1;
	}
	bool has(Arg p_value) const { return find(p_value) != -1; }
	int64_t count(Arg p_value) const { return int64_t(std::count(r().begin(), r().end(), T(p_value))); }
	bool erase(Arg p_value) {
		int64_t at = find(p_value);
		if (at < 0) return false;
		remove_at(at);
		return true;
	}
	void fill(Arg p_value) { std::fill(w().begin(), w().end(), T(p_value)); }
	void reverse() { std::reverse(w().begin(), w().end()); }
	void sort() { std::sort(w().begin(), w().end()); }
	Self duplicate() const {
		Self out;
		out.items = std::make_shared<std::vector<T>>(r());
		return out;
	}
	Self slice(int64_t p_begin, int64_t p_end = 2147483647) const {
		int64_t n = size();
		if (p_begin < 0) p_begin = std::max<int64_t>(0, n + p_begin);
		if (p_end < 0) p_end = std::max<int64_t>(0, n + p_end);
		p_begin = std::min(p_begin, n);
		p_end = std::min(p_end, n);
		Self out;
		if (p_end > p_begin) out.items = std::make_shared<std::vector<T>>(r().begin() + p_begin, r().begin() + p_end);
		return out;
	}
	const T *ptr() const { return r().data(); }
	T *ptrw() { return w().data(); }
	const T &operator[](int64_t p_index) const { return r()[size_t(p_index)]; }
	T &operator[](int64_t p_index) { return w()[size_t(p_index)]; }
	const T *begin() const { return r().data(); }
	const T *end() const { return r().data() + r().size(); }
	T *begin() { return w().data(); }
	T *end() { return w().data() + w().size(); }
	bool operator==(const Self &p_other) const { return items == p_other.items || r() == p_other.r(); }
	bool operator!=(const Self &p_other) const { return !(*this == p_other); }
};

class PackedByteArray : public PackedArray<uint8_t, PackedByteArray, int64_t> {
public:
	using PackedArray::PackedArray;
	String get_string_from_utf8() const;
	String get_string_from_ascii() const;
	String hex_encode() const;
	int64_t decode_u8(int64_t p_offset) const;
	int64_t decode_s8(int64_t p_offset) const;
	int64_t decode_u16(int64_t p_offset) const;
	int64_t decode_s16(int64_t p_offset) const;
	int64_t decode_u32(int64_t p_offset) const;
	int64_t decode_s32(int64_t p_offset) const;
	int64_t decode_u64(int64_t p_offset) const;
	int64_t decode_s64(int64_t p_offset) const;
	double decode_float(int64_t p_offset) const;
	double decode_double(int64_t p_offset) const;
	void encode_u8(int64_t p_offset, int64_t p_value);
	void encode_s8(int64_t p_offset, int64_t p_value);
	void encode_u16(int64_t p_offset, int64_t p_value);
	void encode_s16(int64_t p_offset, int64_t p_value);
	void encode_u32(int64_t p_offset, int64_t p_value);
	void encode_s32(int64_t p_offset, int64_t p_value);
	void encode_u64(int64_t p_offset, int64_t p_value);
	void encode_s64(int64_t p_offset, int64_t p_value);
	void encode_float(int64_t p_offset, double p_value);
	void encode_double(int64_t p_offset, double p_value);
	// FileAccess::COMPRESSION_* modes: 0 FASTLZ (unsupported), 1 DEFLATE, 3 GZIP
	PackedByteArray compress(int64_t p_compression_mode = 0) const;
	PackedByteArray decompress(int64_t p_buffer_size, int64_t p_compression_mode = 0) const;
	PackedByteArray decompress_dynamic(int64_t p_max_output_size, int64_t p_compression_mode = 0) const;
};
class PackedInt32Array : public PackedArray<int32_t, PackedInt32Array, int64_t> {
public:
	using PackedArray::PackedArray;
};
class PackedInt64Array : public PackedArray<int64_t, PackedInt64Array, int64_t> {
public:
	using PackedArray::PackedArray;
};
class PackedFloat32Array : public PackedArray<float, PackedFloat32Array, double> {
public:
	using PackedArray::PackedArray;
};
class PackedFloat64Array : public PackedArray<double, PackedFloat64Array, double> {
public:
	using PackedArray::PackedArray;
};
class PackedStringArray : public PackedArray<String, PackedStringArray, const String &> {
public:
	using PackedArray::PackedArray;
	PackedStringArray() = default;
	// Godot's PackedStringArray(Array): each element as its String
	explicit PackedStringArray(const Array &p_from);
};
class PackedVector2Array : public PackedArray<Vector2, PackedVector2Array, const Vector2 &> {
public:
	using PackedArray::PackedArray;
};
class PackedVector3Array : public PackedArray<Vector3, PackedVector3Array, const Vector3 &> {
public:
	using PackedArray::PackedArray;
};
class PackedColorArray : public PackedArray<Color, PackedColorArray, const Color &> {
public:
	using PackedArray::PackedArray;
};

// ---- Object, RefCounted, Ref ---------------------------------------------------
class Object {
	ObjectID instance_id;

public:
	Object();
	virtual ~Object() = default;
	Object(const Object &) = delete;
	Object &operator=(const Object &) = delete;
	ObjectID get_instance_id() const { return instance_id; }
	virtual String get_class() const { return "Object"; }
	virtual bool is_class(const String &p_class) const { return p_class == "Object"; }
	static const char *get_class_static() { return "Object"; }
	// Script-facing reflection does not exist standalone; ported code must not
	// rely on it. These report "absent" rather than pretending.
	bool has_method(const StringName &) const { return false; }
	// no script methods standalone: an error line and null (code that needs a
	// live script object, e.g. a Godot player node, does not run here)
	template <typename... Args>
	Variant call(const StringName &p_method, const Args &...p_args);
	static void bs_no_script_call(const StringName &p_method);
	Variant get(const StringName &p_property) const;
	void set(const StringName &p_property, const Variant &p_value);
	bool is_queued_for_deletion() const { return false; }
	template <typename T>
	static T *cast_to(Object *p_object) { return dynamic_cast<T *>(p_object); }
	template <typename T>
	static const T *cast_to(const Object *p_object) { return dynamic_cast<const T *>(p_object); }
};

class RefCounted : public Object {
	std::atomic<int64_t> refs{ 0 };

public:
	static const char *get_class_static() { return "RefCounted"; }
	String get_class() const override { return "RefCounted"; }
	bool init_ref() { return reference(); }
	bool reference() {
		refs.fetch_add(1);
		return true;
	}
	bool unreference() { return refs.fetch_sub(1) == 1; }
	int64_t get_reference_count() const { return refs.load(); }
};

template <typename T>
class Ref {
	T *reference = nullptr;
	void ref_pointer(T *p_ptr) {
		if (p_ptr) p_ptr->reference();
		reference = p_ptr;
	}

public:
	Ref() = default;
	Ref(T *p_ptr) { ref_pointer(p_ptr); }
	Ref(const Ref &p_from) { ref_pointer(p_from.reference); }
	Ref(Ref &&p_from) noexcept :
			reference(p_from.reference) { p_from.reference = nullptr; }
	template <typename U, typename = std::enable_if_t<std::is_base_of_v<T, U>>>
	Ref(const Ref<U> &p_from) { ref_pointer(p_from.ptr()); }
	~Ref() { unref(); }
	Ref &operator=(const Ref &p_from) {
		if (this != &p_from) {
			T *keep = p_from.reference;
			if (keep) keep->reference();
			unref();
			reference = keep;
		}
		return *this;
	}
	Ref &operator=(Ref &&p_from) noexcept {
		if (this != &p_from) {
			unref();
			reference = p_from.reference;
			p_from.reference = nullptr;
		}
		return *this;
	}
	void unref() {
		if (reference && reference->unreference()) delete reference;
		reference = nullptr;
	}
	void instantiate() {
		unref();
		ref_pointer(new T());
	}
	template <typename... Args>
	void instantiate(Args &&...p_args) {
		unref();
		ref_pointer(new T(std::forward<Args>(p_args)...));
	}
	T *ptr() const { return reference; }
	T *operator->() const { return reference; }
	T &operator*() const { return *reference; }
	bool is_valid() const { return reference != nullptr; }
	bool is_null() const { return reference == nullptr; }
	bool operator==(const T *p_ptr) const { return reference == p_ptr; }
	bool operator!=(const T *p_ptr) const { return reference != p_ptr; }
	bool operator==(const Ref &p_r) const { return reference == p_r.reference; }
	bool operator!=(const Ref &p_r) const { return reference != p_r.reference; }
	bool operator<(const Ref &p_r) const { return reference < p_r.reference; }
	operator Variant() const;
};

class RID {
	int64_t id = 0;

public:
	RID() = default;
	explicit RID(int64_t p_id) :
			id(p_id) {}
	int64_t get_id() const { return id; }
	bool is_valid() const { return id != 0; }
	bool operator==(const RID &p_other) const { return id == p_other.id; }
	bool operator!=(const RID &p_other) const { return id != p_other.id; }
	bool operator<(const RID &p_other) const { return id < p_other.id; }
};

// ---- Array and Dictionary ------------------------------------------------------
struct ArrayData;
struct DictionaryData;

class Array {
	friend class Variant;
	std::shared_ptr<ArrayData> data;
	ArrayData &d() const;

public:
	Array();
	Array(const Array &) = default;
	Array(Array &&) noexcept = default;
	Array &operator=(const Array &) = default;
	Array &operator=(Array &&) noexcept = default;
	Array(const PackedByteArray &p_from);
	Array(const PackedInt32Array &p_from);
	Array(const PackedInt64Array &p_from);
	Array(const PackedFloat32Array &p_from);
	Array(const PackedFloat64Array &p_from);
	Array(const PackedStringArray &p_from);
	Array(const PackedVector2Array &p_from);
	Array(const PackedColorArray &p_from);
	template <typename... Args>
	static Array make(Args... p_args);

	int64_t size() const;
	bool is_empty() const;
	void clear();
	int64_t resize(int64_t p_size);
	void push_back(const Variant &p_value);
	void append(const Variant &p_value);
	void append_array(const Array &p_array);
	void push_front(const Variant &p_value);
	Variant pop_back();
	Variant pop_front();
	Variant pop_at(int64_t p_position);
	int64_t insert(int64_t p_position, const Variant &p_value);
	void remove_at(int64_t p_position);
	void erase(const Variant &p_value);
	void fill(const Variant &p_value);
	void set(int64_t p_index, const Variant &p_value);
	Variant get(int64_t p_index) const;
	Variant front() const;
	Variant back() const;
	Variant pick_random() const;
	int64_t find(const Variant &p_what, int64_t p_from = 0) const;
	int64_t rfind(const Variant &p_what, int64_t p_from = -1) const;
	int64_t count(const Variant &p_value) const;
	bool has(const Variant &p_value) const;
	void reverse();
	void sort();
	// compat extension: godot-cpp's sort_custom takes a Callable
	void bs_sort_custom(const std::function<bool(const Variant &, const Variant &)> &p_less);
	void shuffle();
	Array duplicate(bool p_deep = false) const;
	Array slice(int64_t p_begin, int64_t p_end = 2147483647, int64_t p_step = 1, bool p_deep = false) const;
	Variant max() const;
	Variant min() const;
	bool is_read_only() const;
	void make_read_only();
	int64_t hash() const;
	bool operator==(const Array &p_other) const;
	bool operator!=(const Array &p_other) const { return !(*this == p_other); }
	bool operator<(const Array &p_other) const;
	const Variant &operator[](int64_t p_index) const;
	Variant &operator[](int64_t p_index);
	const Variant *ptr() const;
	Variant *ptrw();
	const Variant *begin() const;
	const Variant *end() const;
	Variant *begin();
	Variant *end();
	bool bs_same(const Array &p_other) const { return data == p_other.data; }
};

class Dictionary {
	friend class Variant;
	std::shared_ptr<DictionaryData> data;
	DictionaryData &d() const;

public:
	Dictionary();
	Dictionary(const Dictionary &) = default;
	Dictionary(Dictionary &&) noexcept = default;
	Dictionary &operator=(const Dictionary &) = default;
	Dictionary &operator=(Dictionary &&) noexcept = default;

	int64_t size() const;
	bool is_empty() const;
	void clear();
	bool has(const Variant &p_key) const;
	bool has_all(const Array &p_keys) const;
	Variant get(const Variant &p_key, const Variant &p_default) const;
	Variant get_or_add(const Variant &p_key, const Variant &p_default);
	bool set(const Variant &p_key, const Variant &p_value);
	bool erase(const Variant &p_key);
	Variant find_key(const Variant &p_value) const;
	Array keys() const;
	Array values() const;
	void merge(const Dictionary &p_dictionary, bool p_overwrite = false);
	Dictionary merged(const Dictionary &p_dictionary, bool p_overwrite = false) const;
	void sort();
	Dictionary duplicate(bool p_deep = false) const;
	bool is_read_only() const;
	void make_read_only();
	int64_t hash() const;
	bool operator==(const Dictionary &p_other) const;
	bool operator!=(const Dictionary &p_other) const { return !(*this == p_other); }
	const Variant &operator[](const Variant &p_key) const;
	Variant &operator[](const Variant &p_key);
	bool bs_same(const Dictionary &p_other) const { return data == p_other.data; }
	// compat extension: visit entries in order without building keys()
	void bs_for_each(const std::function<void(const Variant &, const Variant &)> &p_visit) const;

	// compat extension: a key given as C text -- a literal, or the kernels'
	// pget(d, "key") passing a `const char *` -- found without building a
	// String (and the Variant around it): the String or StringName key with
	// those characters (Latin-1, one per byte, as String(const char *)),
	// exactly the entry Variant(String(p_key)) finds. Only char pointers
	// take these (a literal 0 is still an int key); a missing key, and a
	// dictionary large enough to be indexed, go the Variant way, so the
	// errors and the insertions are those of the Variant overloads.
	template <typename T>
	using bs_if_text = std::enable_if_t<std::is_same_v<T, const char *> || std::is_same_v<T, char *>, int>;
	template <typename T, bs_if_text<T> = 0>
	bool has(T p_key) const { return bs_find_text(p_key) >= 0; }
	template <typename T, bs_if_text<T> = 0>
	Variant get(T p_key, const Variant &p_default) const;
	template <typename T, bs_if_text<T> = 0>
	const Variant &operator[](T p_key) const;
	template <typename T, bs_if_text<T> = 0>
	Variant &operator[](T p_key);

private:
	int64_t bs_find_text(const char *p_key) const;
	Variant &bs_value_at(int64_t p_at) const;
};

// Callable/Signal: no engine dispatch standalone. A Callable can wrap a C++
// function (compat extension) so ported hooks keep working.
class Callable {
	std::shared_ptr<std::function<Variant(const Variant **, int)>> fn;

public:
	Callable() = default;
	explicit Callable(std::function<Variant(const Variant **, int)> p_fn);
	bool is_valid() const { return bool(fn); }
	bool is_null() const { return !fn; }
	Variant callv(const Array &p_arguments) const;
	template <typename... Args>
	Variant call(Args... p_args) const;
	bool operator==(const Callable &p_other) const { return fn == p_other.fn; }
	bool operator!=(const Callable &p_other) const { return fn != p_other.fn; }
};
class Signal {
public:
	bool is_null() const { return true; }
	bool operator==(const Signal &) const { return true; }
};

// ---- Variant -------------------------------------------------------------------
class Variant {
public:
	enum Type {
		NIL,
		BOOL,
		INT,
		FLOAT,
		STRING,
		VECTOR2,
		VECTOR2I,
		RECT2,
		RECT2I,
		VECTOR3,
		VECTOR3I,
		TRANSFORM2D,
		VECTOR4,
		VECTOR4I,
		PLANE,
		QUATERNION,
		AABB,
		BASIS,
		TRANSFORM3D,
		PROJECTION,
		COLOR,
		STRING_NAME,
		NODE_PATH,
		RID,
		OBJECT,
		CALLABLE,
		SIGNAL,
		DICTIONARY,
		ARRAY,
		PACKED_BYTE_ARRAY,
		PACKED_INT32_ARRAY,
		PACKED_INT64_ARRAY,
		PACKED_FLOAT32_ARRAY,
		PACKED_FLOAT64_ARRAY,
		PACKED_STRING_ARRAY,
		PACKED_VECTOR2_ARRAY,
		PACKED_VECTOR3_ARRAY,
		PACKED_COLOR_ARRAY,
		PACKED_VECTOR4_ARRAY,
		VARIANT_MAX
	};
	enum Operator {
		OP_EQUAL,
		OP_NOT_EQUAL,
		OP_LESS,
		OP_LESS_EQUAL,
		OP_GREATER,
		OP_GREATER_EQUAL,
		OP_ADD,
		OP_SUBTRACT,
		OP_MULTIPLY,
		OP_DIVIDE,
		OP_NEGATE,
		OP_POSITIVE,
		OP_MODULE,
		OP_POWER,
		OP_SHIFT_LEFT,
		OP_SHIFT_RIGHT,
		OP_BIT_AND,
		OP_BIT_OR,
		OP_BIT_XOR,
		OP_BIT_NEGATE,
		OP_AND,
		OP_OR,
		OP_XOR,
		OP_NOT,
		OP_IN,
		OP_MAX
	};

private:
	// Order of alternatives is internal; get_type() maps it to Godot's enum.
	using Storage = std::variant<std::monostate, bool, int64_t, double, String, Vector2, Vector2i, Rect2, Rect2i,
			Vector3, Vector3i, Color, StringName, NodePath, ::godot::RID, Object *, Callable, Signal, Dictionary, Array,
			PackedByteArray, PackedInt32Array, PackedInt64Array, PackedFloat32Array, PackedFloat64Array,
			PackedStringArray, PackedVector2Array, PackedVector3Array, PackedColorArray>;
	Storage value;
	template <typename T>
	const T *as() const { return std::get_if<T>(&value); }

public:
	Variant() = default;
	Variant(std::nullptr_t) :
			Variant() {}
	Variant(const Variant &) = default;
	Variant(Variant &&) noexcept = default;
	Variant(bool v) :
			value(std::in_place_type<bool>, v) {}
	Variant(int64_t v) :
			value(std::in_place_type<int64_t>, v) {}
	Variant(int32_t v) :
			Variant(static_cast<int64_t>(v)) {}
	Variant(int16_t v) :
			Variant(static_cast<int64_t>(v)) {}
	Variant(int8_t v) :
			Variant(static_cast<int64_t>(v)) {}
	Variant(uint64_t v) :
			Variant(static_cast<int64_t>(v)) {}
	Variant(uint32_t v) :
			Variant(static_cast<int64_t>(v)) {}
	Variant(uint16_t v) :
			Variant(static_cast<int64_t>(v)) {}
	Variant(uint8_t v) :
			Variant(static_cast<int64_t>(v)) {}
	Variant(double v) :
			value(std::in_place_type<double>, v) {}
	Variant(float v) :
			Variant((double)v) {}
	Variant(const String &v) :
			value(std::in_place_type<String>, v) {}
	Variant(const char *v) :
			Variant(String(v)) {}
	Variant(const char16_t *v) :
			Variant(String(v)) {}
	Variant(const char32_t *v) :
			Variant(String(v)) {}
	Variant(const wchar_t *v) :
			Variant(String(v)) {}
	Variant(const Vector2 &v) :
			value(std::in_place_type<Vector2>, v) {}
	Variant(const Vector2i &v) :
			value(std::in_place_type<Vector2i>, v) {}
	Variant(const Rect2 &v) :
			value(std::in_place_type<Rect2>, v) {}
	Variant(const Rect2i &v) :
			value(std::in_place_type<Rect2i>, v) {}
	Variant(const Vector3 &v) :
			value(std::in_place_type<Vector3>, v) {}
	Variant(const Vector3i &v) :
			value(std::in_place_type<Vector3i>, v) {}
	Variant(const Color &v) :
			value(std::in_place_type<Color>, v) {}
	Variant(const StringName &v) :
			value(std::in_place_type<StringName>, v) {}
	Variant(const NodePath &v) :
			value(std::in_place_type<NodePath>, v) {}
	Variant(const ::godot::RID &v) :
			value(std::in_place_type<::godot::RID>, v) {}
	Variant(const ObjectID &v) :
			Variant(int64_t(uint64_t(v))) {}
	Variant(const Object *v) :
			value(std::in_place_type<Object *>, const_cast<Object *>(v)) {}
	Variant(const Callable &v) :
			value(std::in_place_type<Callable>, v) {}
	Variant(const Signal &v) :
			value(std::in_place_type<Signal>, v) {}
	Variant(const Dictionary &v) :
			value(std::in_place_type<Dictionary>, v) {}
	Variant(const Array &v) :
			value(std::in_place_type<Array>, v) {}
	Variant(const PackedByteArray &v) :
			value(std::in_place_type<PackedByteArray>, v) {}
	Variant(const PackedInt32Array &v) :
			value(std::in_place_type<PackedInt32Array>, v) {}
	Variant(const PackedInt64Array &v) :
			value(std::in_place_type<PackedInt64Array>, v) {}
	Variant(const PackedFloat32Array &v) :
			value(std::in_place_type<PackedFloat32Array>, v) {}
	Variant(const PackedFloat64Array &v) :
			value(std::in_place_type<PackedFloat64Array>, v) {}
	Variant(const PackedStringArray &v) :
			value(std::in_place_type<PackedStringArray>, v) {}
	Variant(const PackedVector2Array &v) :
			value(std::in_place_type<PackedVector2Array>, v) {}
	Variant(const PackedVector3Array &v) :
			value(std::in_place_type<PackedVector3Array>, v) {}
	Variant(const PackedColorArray &v) :
			value(std::in_place_type<PackedColorArray>, v) {}
	~Variant() = default;

	operator bool() const;
	operator int64_t() const;
	operator int32_t() const { return int32_t(operator int64_t()); }
	operator int16_t() const { return int16_t(operator int64_t()); }
	operator int8_t() const { return int8_t(operator int64_t()); }
	operator uint64_t() const { return uint64_t(operator int64_t()); }
	operator uint32_t() const { return uint32_t(operator int64_t()); }
	operator uint16_t() const { return uint16_t(operator int64_t()); }
	operator uint8_t() const { return uint8_t(operator int64_t()); }
	operator double() const;
	operator float() const { return float(operator double()); }
	operator String() const { return stringify(); }
	operator Vector2() const;
	operator Vector2i() const;
	operator Rect2() const;
	operator Rect2i() const;
	operator Vector3() const;
	operator Vector3i() const;
	operator Color() const;
	operator StringName() const;
	operator NodePath() const;
	operator ::godot::RID() const;
	operator ObjectID() const;
	operator Object *() const;
	// Godot's Variant::get_validated_object: the object a Variant holds, null
	// for anything else (compat keeps no freed-object table: a held pointer is
	// taken as live)
	Object *get_validated_object() const;
	// Godot's Variant::get_named: a Dictionary's key (String, then StringName),
	// a built-in's member (x, y, z, position, size, end, r, g, b, a); r_valid
	// false otherwise (compat Objects have no script properties)
	Variant get_named(const StringName &p_member, bool &r_valid) const;
	// Godot's Variant::get_indexed for the containers: an Array's (or a
	// packed array's) item, a Dictionary's value by the index as a key;
	// r_valid false (and null) otherwise
	Variant get_indexed(int64_t p_index, bool &r_valid) const;
	operator Callable() const;
	operator Signal() const;
	operator Dictionary() const;
	operator Array() const;
	operator PackedByteArray() const;
	operator PackedInt32Array() const;
	operator PackedInt64Array() const;
	operator PackedFloat32Array() const;
	operator PackedFloat64Array() const;
	operator PackedStringArray() const;
	operator PackedVector2Array() const;
	operator PackedVector3Array() const;
	operator PackedColorArray() const;

	Variant &operator=(const Variant &) = default;
	Variant &operator=(Variant &&) noexcept = default;
	bool operator==(const Variant &other) const;
	bool operator!=(const Variant &other) const { return !(*this == other); }
	bool operator<(const Variant &other) const;

	static void evaluate(const Operator &op, const Variant &a, const Variant &b, Variant &r_ret, bool &r_valid);
	void set(const Variant &key, const Variant &value, bool *r_valid = nullptr);
	Variant get(const Variant &key, bool *r_valid = nullptr) const;
	bool has_key(const Variant &key, bool *r_valid = nullptr) const;
	bool in(const Variant &index, bool *r_valid = nullptr) const;
	Type get_type() const;
	bool has_method(const StringName &) const { return false; }
	uint32_t hash() const;
	uint32_t recursive_hash(int recursion_count) const;
	bool hash_compare(const Variant &variant) const;
	bool booleanize() const;
	String stringify() const;
	Variant duplicate(bool deep = false) const;
	static String get_type_name(Variant::Type type);
	static bool can_convert(Variant::Type from, Variant::Type to);
	static bool can_convert_strict(Variant::Type from, Variant::Type to);
	void clear() { value = std::monostate(); }
	// compat extensions: direct access without conversion
	template <typename T>
	const T *bs_get_if() const { return as<T>(); }
	template <typename T>
	T *bs_get_if_w() { return std::get_if<T>(&value); }
	String bs_stringify(int recursion) const;
};

// Hash/equality for Dictionary keys: Godot's VariantHasher +
// StringLikeVariantComparator (String and StringName compare as text).
struct VariantKeyHash {
	size_t operator()(const Variant &p_key) const { return size_t(p_key.hash()); }
};
struct VariantKeyEqual {
	bool operator()(const Variant &a, const Variant &b) const;
};

template <typename T, Dictionary::bs_if_text<T>>
Variant Dictionary::get(T p_key, const Variant &p_default) const {
	const int64_t at = bs_find_text(p_key);
	return at < 0 ? p_default : bs_value_at(at);
}
template <typename T, Dictionary::bs_if_text<T>>
const Variant &Dictionary::operator[](T p_key) const {
	const int64_t at = bs_find_text(p_key);
	if (at < 0) return (*this)[Variant(p_key)];
	return bs_value_at(at);
}
template <typename T, Dictionary::bs_if_text<T>>
Variant &Dictionary::operator[](T p_key) {
	const int64_t at = bs_find_text(p_key);
	if (at < 0) return (*this)[Variant(p_key)];
	return bs_value_at(at);
}

template <typename... Args>
Array Array::make(Args... p_args) {
	Array out;
	(out.push_back(Variant(p_args)), ...);
	return out;
}

template <typename... Args>
Variant Callable::call(Args... p_args) const {
	std::array<Variant, sizeof...(p_args)> values = { Variant(p_args)... };
	std::array<const Variant *, sizeof...(p_args)> pointers{};
	for (size_t i = 0; i < values.size(); ++i) pointers[i] = &values[i];
	return fn ? (*fn)(pointers.data(), int(values.size())) : Variant();
}

template <typename T>
Ref<T>::operator Variant() const {
	return Variant(static_cast<const Object *>(reference));
}

template <typename T>
class TypedArray : public Array {
public:
	TypedArray() = default;
	TypedArray(const Array &p_array) :
			Array(p_array) {}
	TypedArray(const Variant &p_variant) :
			Array(p_variant.operator Array()) {}
};

template <typename... Args>
Variant Object::call(const StringName &p_method, const Args &...) {
	bs_no_script_call(p_method);
	return Variant();
}

} // namespace godot

template <>
struct std::hash<godot::Variant> {
	size_t operator()(const godot::Variant &p_value) const { return size_t(p_value.hash()); }
};
