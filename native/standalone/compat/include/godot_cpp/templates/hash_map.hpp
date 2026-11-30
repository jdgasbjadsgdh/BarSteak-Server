#pragma once
// Standalone (no-Godot) build: see native/standalone/README.md. The part of
// godot-cpp's HashMap the ported modules use (fullrun_snapshot.cpp's key
// cache): getptr, insert (whose result's ->value is the stored value), has,
// erase, operator[], size, clear. Iteration order is not Godot's (insertion
// order); nothing ported iterates one.
#include <bs_compat/core.hpp>

#include <memory>
#include <unordered_map>

namespace godot {

template <typename K>
struct BsHashMapHasher {
	size_t operator()(const K &p_key) const { return size_t(p_key.hash()); }
};

template <typename K, typename V, typename H = BsHashMapHasher<K>>
class HashMap {
public:
	struct KeyValue {
		const K key;
		V value;
		KeyValue(const K &p_key, const V &p_value) :
				key(p_key), value(p_value) {}
	};

private:
	std::unordered_map<K, std::unique_ptr<KeyValue>, H> items;

public:
	V *getptr(const K &p_key) {
		auto found = items.find(p_key);
		return found == items.end() ? nullptr : &found->second->value;
	}
	const V *getptr(const K &p_key) const {
		auto found = items.find(p_key);
		return found == items.end() ? nullptr : &found->second->value;
	}
	KeyValue *insert(const K &p_key, const V &p_value) {
		auto &slot = items[p_key];
		if (slot) slot->value = p_value;
		else slot.reset(new KeyValue(p_key, p_value));
		return slot.get();
	}
	bool has(const K &p_key) const { return items.count(p_key) > 0; }
	bool erase(const K &p_key) { return items.erase(p_key) > 0; }
	V &operator[](const K &p_key) {
		V *found = getptr(p_key);
		return found ? *found : insert(p_key, V())->value;
	}
	uint32_t size() const { return uint32_t(items.size()); }
	bool is_empty() const { return items.empty(); }
	void clear() { items.clear(); }
};

} // namespace godot
