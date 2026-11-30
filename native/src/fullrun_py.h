#pragma once

// Python's semantics, where the full-run port needs them to come out the same
// (research/docs/FULL_RUN_NATIVE_PORT.md): the reference simulator's values
// are Python dicts, lists, ints, floats, strs and bools, carried here as
// godot::Variant (a Dictionary keeps insertion order, as a dict does; int and
// float stay distinct). Plus the arithmetic that differs from C++ -- round()
// is half-to-even, // and % floor -- and a JSON reader that rounds floats as
// Python's does (Godot's JSON misses the last bit of some), and the reference
// archive's files.

#include <godot_cpp/classes/zip_reader.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <mutex>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace fullrun {

using godot::Array;
using godot::Dictionary;
using godot::String;
using godot::Variant;

namespace py {

// round(x) with no digits: half to even, an int.
int64_t round(double x);
// a // b, a % b for ints (floor, the sign of b).
inline int64_t floordiv(int64_t a, int64_t b) {
	int64_t q = a / b;
	if ((a % b != 0) && ((a < 0) != (b < 0))) {
		q--;
	}
	return q;
}
inline int64_t mod(int64_t a, int64_t b) {
	int64_t r = a % b;
	if (r != 0 && ((r < 0) != (b < 0))) {
		r += b;
	}
	return r;
}
// a // b, a % b for floats.
double floordiv(double a, double b);
double mod(double a, double b);
// int(x) of a float: toward zero.
inline int64_t trunc(double x) { return (int64_t)x; }
// math.hypot, math.dist as CPython computes them (correctly rounded hypot).
double hypot(double x, double y);
// sum() of floats as CPython 3.12+ adds them (builtin_sum_impl: Neumaier's
// compensated summation from 0), which the worker's Python 3.14 runs
inline double sum(const std::vector<double> &values) {
	double result = 0.0, c = 0.0;
	for (double x : values) {
		double t = result + x;
		if (std::fabs(result) >= std::fabs(x)) {
			c += (result - t) + x;
		} else {
			c += (x - t) + result;
		}
		result = t;
	}
	if (c != 0.0 && std::isfinite(c)) {
		result += c;
	}
	return result;
}

// json.loads: objects to Dictionary (key order kept), ints to int, floats
// rounded exactly, strings to String. On a syntax error, `error` is set and
// the result is null.
Variant json_loads(const char *text, size_t size, std::string *error = nullptr);
Variant json_loads(const godot::PackedByteArray &bytes, std::string *error = nullptr);

// json.dumps(value, sort_keys=, separators=(',', ':') when compact), with
// ensure_ascii, floats as repr() writes them, NaN/Infinity as Python does.
std::string json_dumps(const Variant &value, bool sort_keys = false, bool compact = true);
// hashlib.sha256(text.encode()).hexdigest()
std::string sha256_hex(const std::string &text);

// copy.deepcopy of a value made of dicts, lists and scalars.
Variant deepcopy(const Variant &value);

// a String from UTF-8 / to std::string
inline String str(const std::string &s) { return String::utf8(s.c_str(), (int64_t)s.size()); }
std::string utf8(const String &s);

// Truthiness: None, False, 0, 0.0, "", empty dict/list are false.
bool truthy(const Variant &v);

// d.get(key, default) for a Variant that may not be a Dictionary.
inline Variant get(const Variant &d, const Variant &key, const Variant &fallback = Variant()) {
	if (d.get_type() != Variant::DICTIONARY) {
		return fallback;
	}
	const Dictionary &dict = d;
	return dict.get(key, fallback);
}

// Python's ordering of the keys a sorted() would see: ints and floats by
// value, strings by code point.
bool less(const Variant &a, const Variant &b);
Array sorted(const Array &values);
Array sorted_keys(const Dictionary &d);

} // namespace py

// The reference simulator's files: game/runtime/reference.zip (or
// sc_reference.zip for the Cathedral), as the worker unpacks them. Read once,
// shared by every run of the archive.
class Archive {
public:
	static std::shared_ptr<Archive> open(const std::string &name);
	// A separately cached copy of `name` whose JSON documents pass through
	// `transform` once, when first read (e.g. the Elite Star Cathedral's
	// scaled enemy stats); `key` names the variant. `name` itself stays as is.
	using Transform = std::function<void(Variant &, const std::string &)>;
	// `read_transform`, if given: every read() of the variant's files passes
	// through it (the normal Strands' jungle params.py tuning tables, st_run)
	using ReadTransform = std::function<void(godot::PackedByteArray &, const std::string &)>;
	static std::shared_ptr<Archive> open_variant(const std::string &name, const std::string &key, Transform transform,
			ReadTransform read_transform = nullptr);
	Transform transform;
	// a document parsed from another of its files (a params.py's literals)
	// through the variant's transform, in place; nothing for a plain archive
	void apply(Variant &value, const std::string &path) const {
		if (transform) {
			transform(value, path);
		}
	}
	ReadTransform read_transform;
	bool has(const std::string &path) const;
	godot::PackedByteArray read(const std::string &path) const;
	// json.loads of a file, cached; a deep copy is the caller's to make.
	const Variant &json(const std::string &path);
	// the archive's file names under a directory, sorted
	std::vector<std::string> list(const std::string &directory) const;
	std::string error;

private:
	godot::Ref<godot::ZIPReader> zip;
	std::map<std::string, std::string> files; // logical path -> archive entry
	std::unordered_map<std::string, Variant> cache;
	// the reader and the JSON cache: an archive is shared by every kernel and
	// the protocol codecs (StarBreakProtocol::open), which no longer wait for
	// the kernel thread (fullrun::kernel_mutex) to read one
	mutable std::mutex lock;
};

} // namespace fullrun
