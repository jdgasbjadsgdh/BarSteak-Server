// Variant, Array, Dictionary, Object standalone implementation.
// Conversions follow Godot 4.7 core (Variant::operator T, booleanize,
// stringify); MEASURED rules come from the 2026-11-21 headless probe.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#if defined(__has_include)
#if __has_include(<execinfo.h>)
#include <execinfo.h>
#define BS_HAVE_BACKTRACE 1
#endif
#endif
#include <deque>
#include <memory>
#include <new>
#include <vector>
#include <bs_compat/engine.hpp>

#include <cmath>
#include <random>
#include <unordered_map>

namespace godot {

// ---- container storage -------------------------------------------------------------
struct ArrayData {
	std::vector<Variant> items;
	bool read_only = false;
};

// A dictionary's entries in insertion order, each its own allocation: adding
// a key never moves the others, so a reference from operator[] stays valid,
// as in Godot (its HashMap allocates each element). It was a std::deque, and
// libc++ gives every deque a 4 KB block however few its elements: MEASURED
// 2026-11-22, the standalone hosting sc_run held 2.28 GB where Godot's hub
// with the same room peaked at 808 MB, the kernels keeping many small
// dictionaries.
// Entries come from a per-thread free list (a dictionary's entries are made
// and freed by the million in a room's frame: MEASURED 2026-11-22,
// room_profile eff_run@entry, malloc and free about a fifth of it). A block
// freed on another thread joins that thread's list; each list keeps at most
// kKeep blocks and frees the rest.
class EntryPool {
public:
	static constexpr size_t kKeep = 8192;
	static void *take(size_t p_size) {
		List &list = local();
		if (!list.closed && list.head) {
			Node *n = list.head;
			list.head = n->next;
			--list.count;
			return n;
		}
		return ::operator new(std::max(p_size, sizeof(Node)));
	}
	static void give(void *p_block) {
		List &list = local();
		if (list.closed || list.count >= kKeep) {
			::operator delete(p_block);
			return;
		}
		Node *n = static_cast<Node *>(p_block);
		n->next = list.head;
		list.head = n;
		++list.count;
	}

	struct Node {
		Node *next;
	};
	// trivially destructible, so it can still be used while the thread's
	// other objects (and, on the main thread, the statics) are destroyed;
	// Drain empties it when the thread ends and closes it to further blocks
	struct List {
		Node *head;
		size_t count;
		bool closed;
	};
	struct Drain {
		~Drain();
	};

private:
	static List &local();
};

namespace {
thread_local EntryPool::List entry_pool_list{ nullptr, 0, false };
} // namespace

EntryPool::Drain::~Drain() {
	List &list = entry_pool_list;
	list.closed = true;
	while (list.head) {
		Node *n = list.head;
		list.head = n->next;
		::operator delete(n);
	}
	list.count = 0;
}

EntryPool::List &EntryPool::local() {
	thread_local Drain drain;
	(void)&drain; // made on the thread's first use, destroyed when it ends
	return entry_pool_list;
}

// The entries, each its own block (a pair: 64 bytes, malloc's 64-byte size
// class) owned by a slot that also holds its key's VariantKeyHash
// (DictionaryData keeps it: worked out when the key is added, and again where
// its index is rebuilt) -- beside the pointer, so a scan by hash reads one
// contiguous array and touches an entry only where the hash is equal.
class EntryList {
public:
	using Entry = std::pair<Variant, Variant>;
	struct Release {
		void operator()(Entry *p_entry) const {
			p_entry->~Entry();
			EntryPool::give(p_entry);
		}
	};
	using Owned = std::unique_ptr<Entry, Release>;
	struct Slot {
		Owned entry;
		uint32_t hash = 0;
	};
	static Owned make(const Variant &p_key, const Variant &p_value) {
		void *block = EntryPool::take(sizeof(Entry));
		try {
			return Owned(new (block) Entry(p_key, p_value));
		} catch (...) {
			EntryPool::give(block);
			throw;
		}
	}
	EntryList() = default;
	EntryList(const EntryList &p_other) {
		items.reserve(p_other.items.size());
		for (const auto &e : p_other.items) items.push_back({ make(e.entry->first, e.entry->second), e.hash });
	}
	EntryList &operator=(const EntryList &p_other) {
		if (this != &p_other) *this = EntryList(p_other);
		return *this;
	}
	EntryList(EntryList &&) noexcept = default;
	EntryList &operator=(EntryList &&) noexcept = default;
	size_t size() const { return items.size(); }
	bool empty() const { return items.empty(); }
	void clear() { items.clear(); }
	void reserve(size_t p_count) { items.reserve(p_count); }
	Entry &operator[](size_t i) { return *items[i].entry; }
	const Entry &operator[](size_t i) const { return *items[i].entry; }
	uint32_t hash_at(size_t i) const { return items[i].hash; }
	void set_hash(size_t i, uint32_t p_hash) { items[i].hash = p_hash; }
	Entry &back() { return *items.back().entry; }
	void emplace_back(const Variant &p_key, const Variant &p_value) { items.push_back({ make(p_key, p_value), 0 }); }
	void erase_at(size_t i) { items.erase(items.begin() + int64_t(i)); }
	template <typename Less>
	void stable_sort(Less less) {
		std::stable_sort(items.begin(), items.end(), [&](const Slot &a, const Slot &b) { return less(*a.entry, *b.entry); });
	}
	template <typename It, typename E>
	struct Iter {
		It at;
		E &operator*() const { return *at->entry; }
		E *operator->() const { return at->entry.get(); }
		Iter &operator++() {
			++at;
			return *this;
		}
		bool operator!=(const Iter &o) const { return at != o.at; }
	};
	using iterator = Iter<std::vector<Slot>::iterator, Entry>;
	using const_iterator = Iter<std::vector<Slot>::const_iterator, const Entry>;
	iterator begin() { return { items.begin() }; }
	iterator end() { return { items.end() }; }
	const_iterator begin() const { return { items.cbegin() }; }
	const_iterator end() const { return { items.cend() }; }

private:
	std::vector<Slot> items;
};

// Insertion-ordered map. Small dictionaries (the common case) are scanned;
// an index is built once a dictionary grows past kIndexAt entries.
//
// Each key's VariantKeyHash is kept in its entry's slot (EntryList), so a
// text key is looked for by hash and only an equal hash is compared as text;
// the index is an open-addressing table of positions over those hashes. A hash is worked out when its key is
// added and again whenever the old index was rebuilt (an indexed
// dictionary's growth past kIndexAt, any erase, sort, duplicate), so a key
// is found exactly when the unordered_map this replaced found it.
// (MEASURED 2026-11-22, tools/room_profile.py eff_run@entry: the scans' text
// compares and the index's rebuilds on erase were the hottest code left.)
struct DictionaryData {
	static constexpr size_t kIndexAt = 12;
	// stable entries (EntryList). MEASURED: fullrun_evq.cpp's
	// `entries["floor4"] = entries["default"]` copied a dangling slot (null)
	// with a plain vector of pairs here.
	EntryList entries;
	std::vector<uint32_t> table;  // indexed: position + 1 per slot, 0 empty (linear probing)
	bool read_only = false;

	int64_t find(const Variant &key) const;
	// the scan for a key given as C text (Dictionary's const char * lookups)
	int64_t find_text(const char *key) const;
	// the indexed lookup of `hash`: the first position (in the order the
	// index took them) whose key `same` accepts, else -1
	template <typename Same>
	int64_t probe(uint32_t hash, Same same) const {
		const size_t mask = table.size() - 1;
		for (size_t slot = hash & mask;; slot = (slot + 1) & mask) {
			const uint32_t at = table[slot];
			if (at == 0) return -1;
			if (entries.hash_at(at - 1) == hash && same(entries[at - 1].first)) return int64_t(at - 1);
		}
	}
	void place(size_t at) {
		const size_t mask = table.size() - 1;
		size_t slot = entries.hash_at(at) & mask;
		while (table[slot] != 0) slot = (slot + 1) & mask;
		table[slot] = uint32_t(at + 1);
	}
	// the table over the hashes as they are (at most half full)
	void rebuild_table() {
		table.clear();
		if (entries.size() <= kIndexAt) return;
		size_t size = 32;
		while (size < entries.size() * 2) size <<= 1;
		table.assign(size, 0);
		for (size_t i = 0; i < entries.size(); ++i) place(i);
	}
	// every key's hash afresh, then the table (where the old index was
	// rebuilt: it emplaced each key anew)
	void reindex() {
		for (size_t i = 0; i < entries.size(); ++i) entries.set_hash(i, uint32_t(VariantKeyHash()(entries[i].first)));
		rebuild_table();
	}
	Variant &insert(const Variant &key, const Variant &value) {
		entries.emplace_back(key, value);
		entries.set_hash(entries.size() - 1, uint32_t(VariantKeyHash()(entries.back().first)));
		if (entries.size() > kIndexAt) {
			if (table.empty()) reindex(); // (the old index was built here)
			else if (entries.size() * 2 > table.size()) rebuild_table();
			else place(entries.size() - 1);
		}
		return entries.back().second;
	}
	void remove(size_t at) {
		entries.erase_at(at);
		reindex();
	}
	void clear() {
		entries.clear();
		table.clear();
	}
};

namespace {

const Variant &nil() {
	static const Variant value;
	return value;
}

template <typename P>
Array array_from(const P &packed) {
	Array out;
	for (const auto &v : packed) out.push_back(Variant(v));
	return out;
}

template <typename P>
P packed_from(const Variant &v) {
	using T = typename P::value_type;
	if (const P *same = v.bs_get_if<P>()) return *same;
	P out;
	if (const Array *a = v.bs_get_if<Array>()) {
		for (int64_t i = 0; i < a->size(); ++i) {
			if constexpr (std::is_same_v<T, String>) out.push_back((*a)[i].stringify());
			else out.push_back(T((*a)[i]));
		}
	}
	return out;
}

String quoted(const Variant &v, int depth) {
	// MEASURED: inside containers strings are "quoted", StringNames &"quoted".
	switch (v.get_type()) {
		case Variant::STRING: return "\"" + v.stringify() + "\"";
		case Variant::STRING_NAME: return "&\"" + v.stringify() + "\"";
		default: return v.bs_stringify(depth + 1);
	}
}

uint32_t mix(uint32_t h, uint32_t v) {
	// hash_murmur3_one_32 (Godot's container hashing)
	v *= 0xcc9e2d51;
	v = (v << 15) | (v >> 17);
	v *= 0x1b873593;
	h ^= v;
	h = (h << 13) | (h >> 19);
	return h * 5 + 0xe6546b64;
}

uint32_t hash64(uint64_t v) {
	v = (~v) + (v << 18);
	v = v ^ (v >> 31);
	v = v * 21;
	v = v ^ (v >> 11);
	v = v + (v << 6);
	v = v ^ (v >> 22);
	return uint32_t(v);
}

// Godot 4.7 hashfuncs.h: HASH_MURMUR3_SEED, hash_fmix32,
// hash_murmur3_one_double / _float (+-0 and NaN normalised first)
constexpr uint32_t MURMUR3_SEED = 0x7F07C65;
uint32_t fmix32(uint32_t h) {
	h ^= h >> 16;
	h *= 0x85ebca6b;
	h ^= h >> 13;
	h *= 0xc2b2ae35;
	h ^= h >> 16;
	return h;
}
uint32_t hash_double(double d, uint32_t seed = MURMUR3_SEED) {
	if (d == 0.0) d = 0.0; // -0 == 0
	else if (std::isnan(d)) d = std::numeric_limits<double>::quiet_NaN();
	uint64_t bits;
	std::memcpy(&bits, &d, sizeof bits);
	seed = mix(seed, uint32_t(bits & 0xFFFFFFFFu));
	return mix(seed, uint32_t(bits >> 32));
}
uint32_t hash_float(float f, uint32_t seed) {
	if (f == 0.0f) f = 0.0f;
	else if (std::isnan(f)) f = std::numeric_limits<float>::quiet_NaN();
	uint32_t bits;
	std::memcpy(&bits, &f, sizeof bits);
	return mix(seed, bits);
}
// Godot's Variant type numbers for the container hashes (Variant::ARRAY 28,
// Variant::DICTIONARY 27 in Godot 4)
constexpr uint32_t GODOT_DICTIONARY = 27, GODOT_ARRAY = 28;

bool numeric(const Variant &v, double &out) {
	if (const int64_t *i = v.bs_get_if<int64_t>()) {
		out = double(*i);
		return true;
	}
	if (const double *f = v.bs_get_if<double>()) {
		out = *f;
		return true;
	}
	return false;
}

const String *text_of(const Variant &v) {
	if (const String *s = v.bs_get_if<String>()) return s;
	if (const StringName *n = v.bs_get_if<StringName>()) return &n->bs_string();
	return nullptr;
}

} // namespace

// Godot's num_real does `p_num == (double)(int64_t)p_num`; out of range that
// cast is what the CPU does (arm64 saturates, x86-64 gives INT64_MIN), so
// Godot itself prints 2^63 differently per platform. Mirror the host.
static int64_t bs_hardware_trunc(double f) {
	if (std::isnan(f)) return 0;
	if (f >= 9223372036854775808.0 || f < -9223372036854775808.0) {
#if defined(__aarch64__) || defined(__arm64__)
		return f > 0 ? INT64_MAX : INT64_MIN;
#else
		return INT64_MIN;
#endif
	}
	return int64_t(f);
}

// ---- Variant -----------------------------------------------------------------------
Variant::Type Variant::get_type() const {
	static constexpr Type kTypes[] = { NIL, BOOL, INT, FLOAT, STRING, VECTOR2, VECTOR2I, RECT2, RECT2I, VECTOR3,
		VECTOR3I, COLOR, STRING_NAME, NODE_PATH, RID, OBJECT, CALLABLE, SIGNAL, DICTIONARY, ARRAY, PACKED_BYTE_ARRAY,
		PACKED_INT32_ARRAY, PACKED_INT64_ARRAY, PACKED_FLOAT32_ARRAY, PACKED_FLOAT64_ARRAY, PACKED_STRING_ARRAY,
		PACKED_VECTOR2_ARRAY, PACKED_VECTOR3_ARRAY, PACKED_COLOR_ARRAY };
	static_assert(std::size(kTypes) == std::variant_size_v<Storage>);
	return kTypes[value.index()];
}

bool Variant::booleanize() const {
	switch (get_type()) {
		case NIL: return false;
		case BOOL: return *as<bool>();
		case INT: return *as<int64_t>() != 0;
		case FLOAT: return *as<double>() != 0.0;
		case STRING: return !as<String>()->is_empty();
		case STRING_NAME: return !as<StringName>()->is_empty();
		case NODE_PATH: return !as<NodePath>()->is_empty();
		case VECTOR2: return *as<Vector2>() != Vector2();
		case VECTOR2I: return *as<Vector2i>() != Vector2i();
		case RECT2: return *as<Rect2>() != Rect2();
		case RECT2I: return *as<Rect2i>() != Rect2i();
		case VECTOR3: return *as<Vector3>() != Vector3();
		case VECTOR3I: return *as<Vector3i>() != Vector3i();
		case COLOR: return *as<Color>() != Color();
		case RID: return as<::godot::RID>()->is_valid();
		case OBJECT: return *as<Object *>() != nullptr;
		case CALLABLE: return as<Callable>()->is_valid();
		case SIGNAL: return false;
		case DICTIONARY: return !as<Dictionary>()->is_empty();
		case ARRAY: return !as<Array>()->is_empty();
		case PACKED_BYTE_ARRAY: return !as<PackedByteArray>()->is_empty();
		case PACKED_INT32_ARRAY: return !as<PackedInt32Array>()->is_empty();
		case PACKED_INT64_ARRAY: return !as<PackedInt64Array>()->is_empty();
		case PACKED_FLOAT32_ARRAY: return !as<PackedFloat32Array>()->is_empty();
		case PACKED_FLOAT64_ARRAY: return !as<PackedFloat64Array>()->is_empty();
		case PACKED_STRING_ARRAY: return !as<PackedStringArray>()->is_empty();
		case PACKED_VECTOR2_ARRAY: return !as<PackedVector2Array>()->is_empty();
		case PACKED_VECTOR3_ARRAY: return !as<PackedVector3Array>()->is_empty();
		case PACKED_COLOR_ARRAY: return !as<PackedColorArray>()->is_empty();
		default: return false;
	}
}

Variant::operator bool() const { return booleanize(); }

Variant::operator int64_t() const {
	switch (get_type()) {
		case BOOL: return *as<bool>() ? 1 : 0;
		case INT: return *as<int64_t>();
		case FLOAT: return int64_t(*as<double>());
		case STRING: return as<String>()->to_int();
		default: return 0;
	}
}

Variant::operator double() const {
	switch (get_type()) {
		case BOOL: return *as<bool>() ? 1.0 : 0.0;
		case INT: return double(*as<int64_t>());
		case FLOAT: return *as<double>();
		case STRING: return as<String>()->to_float();
		default: return 0.0;
	}
}

Variant::operator Vector2() const {
	if (auto *v = as<Vector2>()) return *v;
	if (auto *v = as<Vector2i>()) return Vector2(real_t(v->x), real_t(v->y));
	if (auto *v = as<Vector3>()) return Vector2(v->x, v->y);
	if (auto *v = as<Vector3i>()) return Vector2(real_t(v->x), real_t(v->y));
	return Vector2();
}
Variant::operator Vector2i() const {
	if (auto *v = as<Vector2i>()) return *v;
	if (auto *v = as<Vector2>()) return Vector2i(int32_t(v->x), int32_t(v->y));
	if (auto *v = as<Vector3i>()) return Vector2i(v->x, v->y);
	if (auto *v = as<Vector3>()) return Vector2i(int32_t(v->x), int32_t(v->y));
	return Vector2i();
}
Variant::operator Rect2() const {
	if (auto *v = as<Rect2>()) return *v;
	if (auto *v = as<Rect2i>()) return Rect2(real_t(v->position.x), real_t(v->position.y), real_t(v->size.x), real_t(v->size.y));
	return Rect2();
}
Variant::operator Rect2i() const {
	if (auto *v = as<Rect2i>()) return *v;
	if (auto *v = as<Rect2>()) return Rect2i(int32_t(v->position.x), int32_t(v->position.y), int32_t(v->size.x), int32_t(v->size.y));
	return Rect2i();
}
Variant::operator Vector3() const {
	if (auto *v = as<Vector3>()) return *v;
	if (auto *v = as<Vector3i>()) return Vector3(real_t(v->x), real_t(v->y), real_t(v->z));
	if (auto *v = as<Vector2>()) return Vector3(v->x, v->y, 0);
	if (auto *v = as<Vector2i>()) return Vector3(real_t(v->x), real_t(v->y), 0);
	return Vector3();
}
Variant::operator Vector3i() const {
	if (auto *v = as<Vector3i>()) return *v;
	if (auto *v = as<Vector3>()) return Vector3i(int32_t(v->x), int32_t(v->y), int32_t(v->z));
	if (auto *v = as<Vector2i>()) return Vector3i(v->x, v->y, 0);
	if (auto *v = as<Vector2>()) return Vector3i(int32_t(v->x), int32_t(v->y), 0);
	return Vector3i();
}
Variant::operator Color() const {
	if (auto *v = as<Color>()) return *v;
	if (auto *v = as<int64_t>()) {
		// Color::hex (RGBA8)
		uint32_t c = uint32_t(*v);
		return Color(float((c >> 24) & 0xff) / 255.0f, float((c >> 16) & 0xff) / 255.0f, float((c >> 8) & 0xff) / 255.0f, float(c & 0xff) / 255.0f);
	}
	return Color(); // TODO: Color::html from a String (color.cpp needs godot-cpp templates)
}
Variant::operator StringName() const {
	if (auto *v = as<StringName>()) return *v;
	if (auto *v = as<String>()) return StringName(*v);
	return StringName();
}
Variant::operator NodePath() const {
	if (auto *v = as<NodePath>()) return *v;
	if (auto *v = as<String>()) return NodePath(*v);
	return NodePath();
}
Variant::operator ::godot::RID() const {
	if (auto *v = as<::godot::RID>()) return *v;
	return ::godot::RID();
}
Variant::operator ObjectID() const {
	if (auto *v = as<int64_t>()) return ObjectID(uint64_t(*v));
	if (auto *v = as<Object *>()) return *v ? (*v)->get_instance_id() : ObjectID();
	return ObjectID();
}
Variant::operator Object *() const {
	if (auto *v = as<Object *>()) return *v;
	return nullptr;
}
PackedStringArray::PackedStringArray(const Array &p_from) {
	for (int64_t i = 0; i < p_from.size(); ++i) push_back(String(p_from[i]));
}

Object *Variant::get_validated_object() const {
	if (auto *v = as<Object *>()) return *v;
	return nullptr;
}

Variant Variant::get_named(const StringName &p_member, bool &r_valid) const {
	r_valid = false;
	const String name = String(p_member);
	if (auto *d = as<Dictionary>()) {
		if (d->has(name)) {
			r_valid = true;
			return d->get(name, Variant());
		}
		if (d->has(Variant(p_member))) {
			r_valid = true;
			return d->get(Variant(p_member), Variant());
		}
		return Variant();
	}
	if (auto *v = as<Vector2>()) {
		if (name == "x") { r_valid = true; return v->x; }
		if (name == "y") { r_valid = true; return v->y; }
	}
	if (auto *v = as<Vector2i>()) {
		if (name == "x") { r_valid = true; return (int64_t)v->x; }
		if (name == "y") { r_valid = true; return (int64_t)v->y; }
	}
	if (auto *v = as<Vector3>()) {
		if (name == "x") { r_valid = true; return v->x; }
		if (name == "y") { r_valid = true; return v->y; }
		if (name == "z") { r_valid = true; return v->z; }
	}
	if (auto *v = as<Rect2>()) {
		if (name == "position") { r_valid = true; return v->position; }
		if (name == "size") { r_valid = true; return v->size; }
		if (name == "end") { r_valid = true; return v->position + v->size; }
	}
	if (auto *v = as<Rect2i>()) {
		if (name == "position") { r_valid = true; return v->position; }
		if (name == "size") { r_valid = true; return v->size; }
		if (name == "end") { r_valid = true; return v->position + v->size; }
	}
	if (auto *v = as<Color>()) {
		if (name == "r") { r_valid = true; return v->r; }
		if (name == "g") { r_valid = true; return v->g; }
		if (name == "b") { r_valid = true; return v->b; }
		if (name == "a") { r_valid = true; return v->a; }
	}
	return Variant();
}

Variant::operator Callable() const {
	if (auto *v = as<Callable>()) return *v;
	return Callable();
}
Variant::operator Signal() const { return Signal(); }
Variant::operator Dictionary() const {
	if (auto *v = as<Dictionary>()) return *v;
	return Dictionary();
}
Variant::operator Array() const {
	switch (get_type()) {
		case ARRAY: return *as<Array>();
		case PACKED_BYTE_ARRAY: return array_from(*as<PackedByteArray>());
		case PACKED_INT32_ARRAY: return array_from(*as<PackedInt32Array>());
		case PACKED_INT64_ARRAY: return array_from(*as<PackedInt64Array>());
		case PACKED_FLOAT32_ARRAY: return array_from(*as<PackedFloat32Array>());
		case PACKED_FLOAT64_ARRAY: return array_from(*as<PackedFloat64Array>());
		case PACKED_STRING_ARRAY: return array_from(*as<PackedStringArray>());
		case PACKED_VECTOR2_ARRAY: return array_from(*as<PackedVector2Array>());
		case PACKED_VECTOR3_ARRAY: return array_from(*as<PackedVector3Array>());
		case PACKED_COLOR_ARRAY: return array_from(*as<PackedColorArray>());
		default: return Array();
	}
}
Variant::operator PackedByteArray() const { return packed_from<PackedByteArray>(*this); }
Variant::operator PackedInt32Array() const { return packed_from<PackedInt32Array>(*this); }
Variant::operator PackedInt64Array() const { return packed_from<PackedInt64Array>(*this); }
Variant::operator PackedFloat32Array() const { return packed_from<PackedFloat32Array>(*this); }
Variant::operator PackedFloat64Array() const { return packed_from<PackedFloat64Array>(*this); }
Variant::operator PackedStringArray() const { return packed_from<PackedStringArray>(*this); }
Variant::operator PackedVector2Array() const { return packed_from<PackedVector2Array>(*this); }
Variant::operator PackedVector3Array() const { return packed_from<PackedVector3Array>(*this); }
Variant::operator PackedColorArray() const { return packed_from<PackedColorArray>(*this); }

String Variant::stringify() const { return bs_stringify(0); }

String Variant::bs_stringify(int depth) const {
	if (depth > 64) return "...";
	switch (get_type()) {
		case NIL: return "<null>";
		case BOOL: return *as<bool>() ? "true" : "false";
		case INT: return String::num_int64(*as<int64_t>());
		case FLOAT: {
			// core num_real(double, trailing): integral values print "N.0"
			// (-0.0 too), others use num()'s adaptive 14-decimal rule.
			double f = *as<double>();
			int64_t i = bs_hardware_trunc(f);
			if (f == double(i)) return String::num_int64(i) + ".0";
			return String::num(f);
		}
		case STRING: return *as<String>();
		case STRING_NAME: return as<StringName>()->bs_string();
		case NODE_PATH: return as<NodePath>()->bs_string();
		case VECTOR2: return as<Vector2>()->operator String();
		case VECTOR2I: return as<Vector2i>()->operator String();
		case RECT2: return as<Rect2>()->operator String();
		case RECT2I: return as<Rect2i>()->operator String();
		case VECTOR3: return as<Vector3>()->operator String();
		case VECTOR3I: return as<Vector3i>()->operator String();
		case COLOR: return as<Color>()->operator String();
		case RID: return "RID(" + String::num_int64(as<::godot::RID>()->get_id()) + ")";
		case OBJECT: {
			Object *o = *as<Object *>();
			return o ? "<" + o->get_class() + "#" + String::num_uint64(uint64_t(o->get_instance_id())) + ">" : "<Object#null>";
		}
		case CALLABLE: return as<Callable>()->is_valid() ? "<Callable>" : "null::null";
		case SIGNAL: return "null::null";
		case DICTIONARY: {
			const Dictionary &d = *as<Dictionary>();
			// MEASURED: { "a": 1, 3: {  } } with two spaces when empty
			String out = "{ ";
			bool first = true;
			d.bs_for_each([&](const Variant &k, const Variant &v) {
				if (!first) out += ", ";
				first = false;
				out += quoted(k, depth) + ": " + quoted(v, depth);
			});
			return out + " }";
		}
		case ARRAY: {
			const Array &a = *as<Array>();
			String out = "[";
			for (int64_t i = 0; i < a.size(); ++i) out += (i ? ", " : "") + quoted(a[i], depth);
			return out + "]";
		}
		default: {
			Array a = operator Array();
			String out = "[";
			for (int64_t i = 0; i < a.size(); ++i) out += (i ? ", " : "") + quoted(a[i], depth);
			return out + "]";
		}
	}
}

bool Variant::operator==(const Variant &other) const {
	// Godot OP_EQUAL: int/float numerically, String/StringName as text,
	// containers recursively, other mismatched types false.
	Type a = get_type(), b = other.get_type();
	if (a != b) {
		double x, y;
		if (numeric(*this, x) && numeric(other, y)) return x == y;
		const String *s = text_of(*this), *t = text_of(other);
		if (s && t) return *s == *t;
		if ((a == NIL && b == OBJECT) || (a == OBJECT && b == NIL)) return operator Object *() == other.operator Object *();
		return false;
	}
	return value == other.value;
}

bool Variant::operator<(const Variant &other) const {
	double x, y;
	if (numeric(*this, x) && numeric(other, y)) return x < y;
	const String *s = text_of(*this), *t = text_of(other);
	if (s && t) return *s < *t;
	Type a = get_type(), b = other.get_type();
	if (a != b) return a < b;
	switch (a) {
		case BOOL: return !*as<bool>() && *other.as<bool>();
		case VECTOR2: return *as<Vector2>() < *other.as<Vector2>();
		case VECTOR2I: return *as<Vector2i>() < *other.as<Vector2i>();
		case VECTOR3: return *as<Vector3>() < *other.as<Vector3>();
		case VECTOR3I: return *as<Vector3i>() < *other.as<Vector3i>();
		case ARRAY: return *as<Array>() < *other.as<Array>();
		case OBJECT: return *as<Object *>() < *other.as<Object *>();
		case RID: return *as<::godot::RID>() < *other.as<::godot::RID>();
		default: return false;
	}
}

void Variant::evaluate(const Operator &op, const Variant &a, const Variant &b, Variant &r_ret, bool &r_valid) {
	r_valid = true;
	double x, y;
	bool nums = numeric(a, x) && numeric(b, y);
	bool ints = a.get_type() == INT && b.get_type() == INT;
	switch (op) {
		case OP_EQUAL: r_ret = a == b; return;
		case OP_NOT_EQUAL: r_ret = !(a == b); return;
		case OP_LESS: r_ret = a < b; return;
		case OP_LESS_EQUAL: r_ret = a < b || a == b; return;
		case OP_GREATER: r_ret = b < a; return;
		case OP_GREATER_EQUAL: r_ret = b < a || a == b; return;
		case OP_ADD:
			if (ints) r_ret = int64_t(uint64_t(int64_t(a)) + uint64_t(int64_t(b)));
			else if (nums) r_ret = x + y;
			else if (text_of(a) && text_of(b)) r_ret = String(a) + String(b);
			else r_valid = false;
			return;
		case OP_SUBTRACT:
			if (ints) r_ret = int64_t(uint64_t(int64_t(a)) - uint64_t(int64_t(b)));
			else if (nums) r_ret = x - y;
			else r_valid = false;
			return;
		case OP_MULTIPLY:
			if (ints) r_ret = int64_t(uint64_t(int64_t(a)) * uint64_t(int64_t(b)));
			else if (nums) r_ret = x * y;
			else r_valid = false;
			return;
		case OP_DIVIDE:
			if (ints) {
				if (int64_t(b) == 0) r_valid = false;
				else r_ret = int64_t(a) / int64_t(b);
			} else if (nums) r_ret = x / y;
			else r_valid = false;
			return;
		case OP_MODULE:
			if (ints && int64_t(b) != 0) r_ret = int64_t(a) % int64_t(b);
			else r_valid = false;
			return;
		case OP_AND: r_ret = a.booleanize() && b.booleanize(); return;
		case OP_OR: r_ret = a.booleanize() || b.booleanize(); return;
		case OP_XOR: r_ret = a.booleanize() != b.booleanize(); return;
		case OP_NOT: r_ret = !a.booleanize(); return;
		case OP_NEGATE:
			if (a.get_type() == INT) r_ret = -int64_t(a);
			else if (a.get_type() == FLOAT) r_ret = -double(a);
			else r_valid = false;
			return;
		case OP_IN: r_ret = b.in(a, &r_valid); return;
		default: r_valid = false; return;
	}
}

void Variant::set(const Variant &key, const Variant &v, bool *r_valid) {
	bool ok = true;
	if (auto *d = bs_get_if_w<Dictionary>()) (*d)[key] = v;
	else if (auto *a = bs_get_if_w<Array>()) {
		int64_t i = int64_t(key);
		ok = key.get_type() == INT && i >= 0 && i < a->size();
		if (ok) (*a)[i] = v;
	} else ok = false;
	if (r_valid) *r_valid = ok;
}

Variant Variant::get(const Variant &key, bool *r_valid) const {
	bool ok = true;
	Variant out;
	if (auto *d = as<Dictionary>()) {
		ok = d->has(key);
		if (ok) out = (*d)[key];
	} else if (get_type() >= ARRAY) {
		Array a = operator Array();
		int64_t i = int64_t(key);
		if (i < 0) i += a.size();
		ok = (key.get_type() == INT || key.get_type() == FLOAT) && i >= 0 && i < a.size();
		if (ok) out = a[i];
	} else ok = false;
	if (r_valid) *r_valid = ok;
	return out;
}

bool Variant::has_key(const Variant &key, bool *r_valid) const {
	if (r_valid) *r_valid = get_type() == DICTIONARY;
	auto *d = as<Dictionary>();
	return d && d->has(key);
}

bool Variant::in(const Variant &index, bool *r_valid) const {
	if (r_valid) *r_valid = true;
	if (auto *d = as<Dictionary>()) return d->has(index);
	if (auto *s = text_of(*this)) {
		const String *t = text_of(index);
		return t && s->contains(*t);
	}
	if (get_type() >= ARRAY) return operator Array().has(index);
	if (r_valid) *r_valid = false;
	return false;
}

uint32_t Variant::hash() const { return recursive_hash(0); }

uint32_t Variant::recursive_hash(int depth) const {
	if (depth > 64) return 0;
	switch (get_type()) {
		case NIL: return 0;
		case BOOL: return *as<bool>() ? 1 : 0;
		case INT: return hash64(uint64_t(*as<int64_t>()));
		case FLOAT: return hash_double(*as<double>());
		case STRING: return uint32_t(as<String>()->hash());
		case STRING_NAME: return uint32_t(as<StringName>()->hash());
		case NODE_PATH: return uint32_t(as<NodePath>()->bs_string().hash());
		// Godot: the seed, each component (hash_murmur3_one_real: float), fmix
		case VECTOR2: return fmix32(hash_float(as<Vector2>()->y, hash_float(as<Vector2>()->x, MURMUR3_SEED)));
		case VECTOR2I: return fmix32(mix(mix(MURMUR3_SEED, uint32_t(as<Vector2i>()->x)), uint32_t(as<Vector2i>()->y)));
		case VECTOR3: return fmix32(hash_float(as<Vector3>()->z, hash_float(as<Vector3>()->y, hash_float(as<Vector3>()->x, MURMUR3_SEED))));
		case VECTOR3I: return fmix32(mix(mix(mix(MURMUR3_SEED, uint32_t(as<Vector3i>()->x)), uint32_t(as<Vector3i>()->y)), uint32_t(as<Vector3i>()->z)));
		case RID: return hash64(uint64_t(as<::godot::RID>()->get_id()));
		case OBJECT: return hash64(uint64_t(reinterpret_cast<uintptr_t>(*as<Object *>())));
		case DICTIONARY: return uint32_t(as<Dictionary>()->hash());
		case ARRAY: return uint32_t(as<Array>()->hash());
		default: {
			uint32_t h = uint32_t(get_type());
			if (get_type() > ARRAY) {
				Array a = operator Array();
				for (int64_t i = 0; i < a.size(); ++i) h = mix(h, a[i].recursive_hash(depth + 1));
			}
			return h;
		}
	}
}

bool Variant::hash_compare(const Variant &other) const {
	if (get_type() != other.get_type()) return false;
	if (auto *f = as<double>()) {
		double g = *other.as<double>();
		return *f == g || (std::isnan(*f) && std::isnan(g));
	}
	return *this == other;
}

bool VariantKeyEqual::operator()(const Variant &a, const Variant &b) const {
	const String *s = text_of(a), *t = text_of(b);
	if (s && t) return *s == *t;
	return a.hash_compare(b);
}

// The small dictionaries' scan (VariantKeyEqual on each entry): a text key's
// text is looked up once, and only text entries are compared with it -- a
// String or StringName never equals another type (hash_compare compares the
// types first). Every other key compares as VariantKeyEqual does.
int64_t DictionaryData::find(const Variant &key) const {
	VariantKeyEqual eq;
	if (!table.empty()) return probe(uint32_t(VariantKeyHash()(key)), [&](const Variant &k) { return eq(k, key); });
	if (const String *wanted = text_of(key)) {
		// a text key: its hash first, the text only where that is equal
		const uint32_t h = uint32_t(wanted->hash());
		for (size_t i = 0; i < entries.size(); ++i) {
			if (entries.hash_at(i) != h) continue;
			const String *t = text_of(entries[i].first);
			if (t && *t == *wanted) return int64_t(i);
		}
		return -1;
	}
	for (size_t i = 0; i < entries.size(); ++i)
		if (eq(entries[i].first, key)) return int64_t(i);
	return -1;
}

// A key given as C text: the text entry whose code points are its bytes
// (String(const char *) is Latin-1, one code point a byte), as
// find(Variant(String(key))) would answer, its hash worked out as
// String::hash would (djb2 over the code points).
int64_t DictionaryData::find_text(const char *key) const {
	const unsigned char *bytes = reinterpret_cast<const unsigned char *>(key ? key : "");
	uint32_t h = 5381;
	size_t n = 0;
	for (; bytes[n]; ++n) h = ((h << 5) + h) + uint32_t(bytes[n]);
	auto same = [bytes, n](const Variant &k) {
		const String *t = text_of(k);
		if (!t) return false;
		const std::u32string &text = t->bs_u32();
		if (text.size() != n) return false;
		for (size_t j = 0; j < n; ++j)
			if (text[j] != char32_t(bytes[j])) return false;
		return true;
	};
	if (!table.empty()) return probe(h, same);
	for (size_t i = 0; i < entries.size(); ++i)
		if (entries.hash_at(i) == h && same(entries[i].first)) return int64_t(i);
	return -1;
}

Variant Variant::duplicate(bool deep) const {
	if (auto *d = as<Dictionary>()) return d->duplicate(deep);
	if (auto *a = as<Array>()) return a->duplicate(deep);
	return *this;
}

String Variant::get_type_name(Variant::Type type) {
	static const char *names[] = { "Nil", "bool", "int", "float", "String", "Vector2", "Vector2i", "Rect2", "Rect2i",
		"Vector3", "Vector3i", "Transform2D", "Vector4", "Vector4i", "Plane", "Quaternion", "AABB", "Basis",
		"Transform3D", "Projection", "Color", "StringName", "NodePath", "RID", "Object", "Callable", "Signal",
		"Dictionary", "Array", "PackedByteArray", "PackedInt32Array", "PackedInt64Array", "PackedFloat32Array",
		"PackedFloat64Array", "PackedStringArray", "PackedVector2Array", "PackedVector3Array", "PackedColorArray",
		"PackedVector4Array" };
	return type >= 0 && type < VARIANT_MAX ? String(names[type]) : String("<invalid>");
}

bool Variant::can_convert(Variant::Type from, Variant::Type to) {
	if (from == to || to == NIL || to == STRING || to == BOOL) return true;
	auto num = [](Type t) { return t == BOOL || t == INT || t == FLOAT || t == STRING; };
	if ((to == INT || to == FLOAT) && num(from)) return true;
	if (to == ARRAY && from >= ARRAY) return true;
	if (to >= PACKED_BYTE_ARRAY && from == ARRAY) return true;
	return false;
}

bool Variant::can_convert_strict(Variant::Type from, Variant::Type to) { return can_convert(from, to); }

// ---- Array -------------------------------------------------------------------------
Array::Array() :
		data(std::make_shared<ArrayData>()) {}
ArrayData &Array::d() const { return *data; }
#define BS_ARRAY_FROM(P)                         \
	Array::Array(const P &p_from) : Array() {    \
		for (const auto &v : p_from) push_back(Variant(v)); \
	}
BS_ARRAY_FROM(PackedByteArray)
BS_ARRAY_FROM(PackedInt32Array)
BS_ARRAY_FROM(PackedInt64Array)
BS_ARRAY_FROM(PackedFloat32Array)
BS_ARRAY_FROM(PackedFloat64Array)
BS_ARRAY_FROM(PackedStringArray)
BS_ARRAY_FROM(PackedVector2Array)
BS_ARRAY_FROM(PackedColorArray)
#undef BS_ARRAY_FROM

int64_t Array::size() const { return int64_t(d().items.size()); }
bool Array::is_empty() const { return d().items.empty(); }
void Array::clear() { d().items.clear(); }
int64_t Array::resize(int64_t p_size) {
	if (p_size < 0) return ERR_INVALID_PARAMETER;
	d().items.resize(size_t(p_size));
	return OK;
}
void Array::push_back(const Variant &p_value) { d().items.push_back(p_value); }
void Array::append(const Variant &p_value) { d().items.push_back(p_value); }
void Array::append_array(const Array &p_array) {
	auto copy = p_array.d().items; // self-append safe
	d().items.insert(d().items.end(), copy.begin(), copy.end());
}
void Array::push_front(const Variant &p_value) { d().items.insert(d().items.begin(), p_value); }
Variant Array::pop_back() {
	if (d().items.empty()) return Variant();
	Variant v = std::move(d().items.back());
	d().items.pop_back();
	return v;
}
Variant Array::pop_front() {
	if (d().items.empty()) return Variant();
	Variant v = std::move(d().items.front());
	d().items.erase(d().items.begin());
	return v;
}
Variant Array::pop_at(int64_t p_position) {
	int64_t n = size();
	if (p_position < 0) p_position += n;
	if (p_position < 0 || p_position >= n) return Variant();
	Variant v = d().items[size_t(p_position)];
	d().items.erase(d().items.begin() + p_position);
	return v;
}
int64_t Array::insert(int64_t p_position, const Variant &p_value) {
	int64_t n = size();
	if (p_position < 0) p_position += n;
	if (p_position < 0 || p_position > n) return ERR_INVALID_PARAMETER;
	d().items.insert(d().items.begin() + p_position, p_value);
	return OK;
}
void Array::remove_at(int64_t p_position) {
	int64_t n = size();
	if (p_position < 0) p_position += n;
	if (p_position < 0 || p_position >= n) return;
	d().items.erase(d().items.begin() + p_position);
}
void Array::erase(const Variant &p_value) {
	int64_t at = find(p_value);
	if (at >= 0) remove_at(at);
}
void Array::fill(const Variant &p_value) { std::fill(d().items.begin(), d().items.end(), p_value); }
void Array::set(int64_t p_index, const Variant &p_value) {
	if (p_index >= 0 && p_index < size()) d().items[size_t(p_index)] = p_value;
}
Variant Array::get(int64_t p_index) const { return p_index >= 0 && p_index < size() ? d().items[size_t(p_index)] : Variant(); }
Variant Array::front() const { return is_empty() ? Variant() : d().items.front(); }
Variant Array::back() const { return is_empty() ? Variant() : d().items.back(); }
Variant Array::pick_random() const {
	if (is_empty()) return Variant();
	static thread_local std::mt19937_64 rng{ std::random_device{}() };
	return d().items[size_t(rng() % uint64_t(size()))];
}
int64_t Array::find(const Variant &p_what, int64_t p_from) const {
	int64_t n = size();
	if (p_from < 0) p_from = std::max<int64_t>(0, n + p_from);
	for (int64_t i = p_from; i < n; ++i)
		if (d().items[size_t(i)] == p_what) return i;
	return -1;
}
int64_t Array::rfind(const Variant &p_what, int64_t p_from) const {
	int64_t n = size();
	if (p_from < 0) p_from += n;
	for (int64_t i = std::min(p_from, n - 1); i >= 0; --i)
		if (d().items[size_t(i)] == p_what) return i;
	return -1;
}
int64_t Array::count(const Variant &p_value) const {
	int64_t total = 0;
	for (const auto &v : d().items) total += v == p_value;
	return total;
}
bool Array::has(const Variant &p_value) const { return find(p_value) >= 0; }
void Array::reverse() { std::reverse(d().items.begin(), d().items.end()); }
void Array::sort() { std::sort(d().items.begin(), d().items.end(), [](const Variant &a, const Variant &b) { return a < b; }); }
void Array::bs_sort_custom(const std::function<bool(const Variant &, const Variant &)> &p_less) { std::sort(d().items.begin(), d().items.end(), p_less); }
Variant Variant::get_indexed(int64_t p_index, bool &r_valid) const {
	r_valid = false;
	if (const Array *a = as<Array>()) {
		const int64_t n = a->size();
		const int64_t at = p_index < 0 ? p_index + n : p_index;
		if (at < 0 || at >= n) return Variant();
		r_valid = true;
		return (*a)[at];
	}
	if (const Dictionary *d = as<Dictionary>()) {
		if (!d->has(p_index)) return Variant();
		r_valid = true;
		return d->get(p_index, Variant());
	}
	if (const PackedByteArray *p = as<PackedByteArray>()) {
		const int64_t at = p_index < 0 ? p_index + p->size() : p_index;
		if (at < 0 || at >= p->size()) return Variant();
		r_valid = true;
		return int64_t((*p)[at]);
	}
	return Variant();
}

void Array::shuffle() {
	// Godot's Array::shuffle: from the end, each slot swapped with one at or
	// before it, drawn from the global generator (Math::rand, seeded by
	// seed() / randomize()); not std::shuffle (reported by lane MA,
	// 2026-11-22: ForestController shuffled differently)
	auto &items = d().items;
	const int64_t n = int64_t(items.size());
	for (int64_t i = n - 1; i >= 1; --i) {
		const int64_t j = int64_t(bs::compat::global_rand().rand() % uint32_t(i + 1));
		std::swap(items[size_t(i)], items[size_t(j)]);
	}
}
Array Array::duplicate(bool p_deep) const {
	Array out;
	out.d().items.reserve(d().items.size());
	for (const auto &v : d().items) out.d().items.push_back(p_deep ? v.duplicate(true) : v);
	return out;
}
Array Array::slice(int64_t p_begin, int64_t p_end, int64_t p_step, bool p_deep) const {
	Array out;
	int64_t n = size();
	if (n == 0 || p_step == 0) return out;
	if (p_begin < 0) p_begin += n;
	if (p_end < 0) p_end += n;
	if (p_step > 0) {
		p_begin = std::clamp<int64_t>(p_begin, 0, n);
		p_end = std::clamp<int64_t>(p_end, 0, n);
		for (int64_t i = p_begin; i < p_end; i += p_step) out.push_back(p_deep ? d().items[size_t(i)].duplicate(true) : d().items[size_t(i)]);
	} else {
		p_begin = std::clamp<int64_t>(p_begin, -1, n - 1);
		p_end = std::clamp<int64_t>(p_end, -1, n - 1);
		for (int64_t i = p_begin; i > p_end; i += p_step) out.push_back(p_deep ? d().items[size_t(i)].duplicate(true) : d().items[size_t(i)]);
	}
	return out;
}
Variant Array::max() const {
	if (is_empty()) return Variant();
	Variant best = d().items[0];
	for (const auto &v : d().items)
		if (best < v) best = v;
	return best;
}
Variant Array::min() const {
	if (is_empty()) return Variant();
	Variant best = d().items[0];
	for (const auto &v : d().items)
		if (v < best) best = v;
	return best;
}
bool Array::is_read_only() const { return d().read_only; }
void Array::make_read_only() { d().read_only = true; }
int64_t Array::hash() const {
	// Godot's Array::recursive_hash: murmur3 of the type, of each element's
	// recursive hash in order, then fmix32
	uint32_t h = mix(MURMUR3_SEED, GODOT_ARRAY);
	for (const auto &v : d().items) h = mix(h, v.recursive_hash(1));
	return int64_t(fmix32(h));
}
bool Array::operator==(const Array &p_other) const {
	if (data == p_other.data) return true;
	const auto &a = d().items, &b = p_other.d().items;
	if (a.size() != b.size()) return false;
	for (size_t i = 0; i < a.size(); ++i)
		if (!(a[i] == b[i])) return false;
	return true;
}
bool Array::operator<(const Array &p_other) const {
	const auto &a = d().items, &b = p_other.d().items;
	for (size_t i = 0; i < a.size() && i < b.size(); ++i) {
		if (a[i] < b[i]) return true;
		if (b[i] < a[i]) return false;
	}
	return a.size() < b.size();
}
const Variant &Array::operator[](int64_t p_index) const {
	if (p_index < 0 || p_index >= size()) {
		ERR_PRINT("Array index out of bounds");
		return nil();
	}
	return d().items[size_t(p_index)];
}
Variant &Array::operator[](int64_t p_index) {
	if (p_index < 0 || p_index >= size()) {
		ERR_PRINT("Array index out of bounds");
		static Variant scratch;
		scratch = Variant();
		return scratch;
	}
	return d().items[size_t(p_index)];
}
const Variant *Array::ptr() const { return d().items.data(); }
Variant *Array::ptrw() { return d().items.data(); }
const Variant *Array::begin() const { return d().items.data(); }
const Variant *Array::end() const { return d().items.data() + d().items.size(); }
Variant *Array::begin() { return d().items.data(); }
Variant *Array::end() { return d().items.data() + d().items.size(); }

// ---- Dictionary --------------------------------------------------------------------
Dictionary::Dictionary() :
		data(std::make_shared<DictionaryData>()) {}
DictionaryData &Dictionary::d() const { return *data; }
int64_t Dictionary::size() const { return int64_t(d().entries.size()); }
bool Dictionary::is_empty() const { return d().entries.empty(); }
void Dictionary::clear() { d().clear(); }
bool Dictionary::has(const Variant &p_key) const { return d().find(p_key) >= 0; }
bool Dictionary::has_all(const Array &p_keys) const {
	for (int64_t i = 0; i < p_keys.size(); ++i)
		if (!has(p_keys[i])) return false;
	return true;
}
Variant Dictionary::get(const Variant &p_key, const Variant &p_default) const {
	int64_t at = d().find(p_key);
	return at < 0 ? p_default : d().entries[size_t(at)].second;
}
Variant Dictionary::get_or_add(const Variant &p_key, const Variant &p_default) {
	int64_t at = d().find(p_key);
	if (at >= 0) return d().entries[size_t(at)].second;
	return d().insert(p_key, p_default);
}
bool Dictionary::set(const Variant &p_key, const Variant &p_value) {
	if (d().read_only) return false;
	(*this)[p_key] = p_value;
	return true;
}
bool Dictionary::erase(const Variant &p_key) {
	int64_t at = d().find(p_key);
	if (at < 0) return false;
	d().remove(size_t(at));
	return true;
}
Variant Dictionary::find_key(const Variant &p_value) const {
	for (const auto &e : d().entries)
		if (e.second == p_value) return e.first;
	return Variant();
}
// (keys, values, duplicate: sized once. MEASURED 2026-11-28, the 20-client
// load on WSL x86_64: the growth of these vectors was a tenth of malloc)
Array Dictionary::keys() const {
	Array out;
	out.resize(int64_t(d().entries.size()));
	Variant *to = out.ptrw();
	for (const auto &e : d().entries) *to++ = e.first;
	return out;
}
Array Dictionary::values() const {
	Array out;
	out.resize(int64_t(d().entries.size()));
	Variant *to = out.ptrw();
	for (const auto &e : d().entries) *to++ = e.second;
	return out;
}
void Dictionary::merge(const Dictionary &p_dictionary, bool p_overwrite) {
	auto copy = p_dictionary.d().entries;
	for (const auto &e : copy) {
		int64_t at = d().find(e.first);
		if (at < 0) d().insert(e.first, e.second);
		else if (p_overwrite) d().entries[size_t(at)].second = e.second;
	}
}
Dictionary Dictionary::merged(const Dictionary &p_dictionary, bool p_overwrite) const {
	Dictionary out = duplicate();
	out.merge(p_dictionary, p_overwrite);
	return out;
}
void Dictionary::sort() {
	d().entries.stable_sort([](const auto &a, const auto &b) { return a.first < b.first; });
	d().reindex();
}
// A copy's keys hash as the original's, except a Dictionary or Array key
// (its contents may have changed since it was hashed): those are worked out
// afresh, as reindex() did for every key.
Dictionary Dictionary::duplicate(bool p_deep) const {
	Dictionary out;
	const EntryList &from = d().entries;
	EntryList &to = out.d().entries;
	to.reserve(from.size());
	for (size_t i = 0; i < from.size(); ++i) {
		const auto &e = from[i];
		to.emplace_back(p_deep ? e.first.duplicate(true) : e.first, p_deep ? e.second.duplicate(true) : e.second);
		const Variant::Type type = e.first.get_type();
		to.set_hash(i, type == Variant::DICTIONARY || type == Variant::ARRAY ? uint32_t(VariantKeyHash()(to[i].first)) : from.hash_at(i));
	}
	out.d().rebuild_table();
	return out;
}
bool Dictionary::is_read_only() const { return d().read_only; }
void Dictionary::make_read_only() { d().read_only = true; }
int64_t Dictionary::hash() const {
	// Godot's Dictionary::recursive_hash: murmur3 of the type, of each key's
	// and value's recursive hash in insertion order, then fmix32
	uint32_t h = mix(MURMUR3_SEED, GODOT_DICTIONARY);
	for (const auto &e : d().entries) h = mix(mix(h, e.first.recursive_hash(1)), e.second.recursive_hash(1));
	return int64_t(fmix32(h));
}
bool Dictionary::operator==(const Dictionary &p_other) const {
	// MEASURED: order-insensitive ({a,b} == {b,a})
	if (data == p_other.data) return true;
	if (size() != p_other.size()) return false;
	// Rows rebuilt the same way hold their keys in the same order: an entry
	// whose key is the other's at the same position is the one find() gives
	// (a key of a type that cannot change once hashed is in a dictionary at
	// most once); else, and for a Dictionary or Array key, find() it.
	const EntryList &mine = d().entries, &theirs = p_other.d().entries;
	const VariantKeyEqual same;
	for (size_t i = 0; i < mine.size(); ++i) {
		const auto &e = mine[i];
		const Variant::Type type = e.first.get_type();
		int64_t at;
		if (type != Variant::DICTIONARY && type != Variant::ARRAY && theirs.hash_at(i) == mine.hash_at(i) && same(theirs[i].first, e.first))
			at = int64_t(i);
		else
			at = p_other.d().find(e.first);
		if (at < 0 || !(theirs[size_t(at)].second == e.second)) return false;
	}
	return true;
}
const Variant &Dictionary::operator[](const Variant &p_key) const {
	int64_t at = d().find(p_key);
	if (at < 0) {
		ERR_PRINT("Dictionary key not found");
		// BARSTEAK_KEY_TRACE=1: where (a debugging aid; Godot prints the key and the script line)
		static const bool trace = std::getenv("BARSTEAK_KEY_TRACE") != nullptr;
		if (trace) {
			std::fprintf(stderr, "  key: %s\n", p_key.stringify().utf8().get_data());
#ifdef BS_HAVE_BACKTRACE
			void *frames[24];
			const int n = backtrace(frames, 24);
			backtrace_symbols_fd(frames, n, 2);
#endif
		}
		return nil();
	}
	return d().entries[size_t(at)].second;
}
Variant &Dictionary::operator[](const Variant &p_key) {
	int64_t at = d().find(p_key);
	if (at >= 0) return d().entries[size_t(at)].second;
	return d().insert(p_key, Variant());
}
void Dictionary::bs_for_each(const std::function<void(const Variant &, const Variant &)> &p_visit) const {
	for (const auto &e : d().entries) p_visit(e.first, e.second);
}
int64_t Dictionary::bs_find_text(const char *p_key) const { return d().find_text(p_key); }
Variant &Dictionary::bs_value_at(int64_t p_at) const { return d().entries[size_t(p_at)].second; }

// ---- Callable, Object ------------------------------------------------------------------
Callable::Callable(std::function<Variant(const Variant **, int)> p_fn) :
		fn(std::make_shared<std::function<Variant(const Variant **, int)>>(std::move(p_fn))) {}
Variant Callable::callv(const Array &p_arguments) const {
	std::vector<const Variant *> pointers;
	for (int64_t i = 0; i < p_arguments.size(); ++i) pointers.push_back(&p_arguments[i]);
	return fn ? (*fn)(pointers.data(), int(pointers.size())) : Variant();
}

Object::Object() {
	static std::atomic<uint64_t> next{ 1 };
	instance_id = ObjectID(next.fetch_add(1));
}
Variant Object::get(const StringName &) const { return Variant(); }
void Object::bs_no_script_call(const StringName &p_method) {
	std::fprintf(stderr, "ERROR: standalone: no script method %s (Object::call)\n", String(p_method).utf8().get_data());
}
void Object::set(const StringName &, const Variant &) {}

} // namespace godot
