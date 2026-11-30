// compat_selftest: prints the same lines as tools/godot_semantics_probe.gd so
// the compat layer can be diffed against real Godot 4.7.1:
//   Godot --headless --path <scratch project> --script godot_semantics_probe.gd | grep '^[A-Z]|' > godot.txt
//   build/<platform>/compat_selftest > compat.txt && diff godot.txt compat.txt
// (var_to_str is omitted: the compat layer does not implement Godot's text
// serializer.)

#include <bs_compat/engine.hpp>

#include <cmath>
#include <limits>

using namespace godot;

static void line(const String &s) { UtilityFunctions::print(s); }

int main() {
	const double nan = std::numeric_limits<double>::quiet_NaN(), inf = std::numeric_limits<double>::infinity();
	// GDScript parses float literals with Godot's strtod: do the same
	auto lit = [](const char *t) { return String(t).to_float(); };
	for (double f : { 1.0, 0.1, 1.0 / 3.0, 1e20, lit("123456.789"), -0.0, 1e-5, 2.5, 100.0, lit("1234567890123.5"), lit("0.000123456789"),
				 lit("3.14159265358979"), 1e15, 1e16, lit("12345678901234567.0"), nan, inf, -inf })
		line("F|" + Variant(f).stringify() + "|" + String::num(f) + "|" + JSON::stringify(f));
	Dictionary d;
	d["a"] = 1;
	d["b"] = Array::make(1, "x", 2.0, Variant(), true);
	d[3] = Dictionary();
	line("C|" + Variant(d).stringify() + "|" + Variant(Array()).stringify() + "|" + Variant(Dictionary()).stringify() + "|" +
			Variant(PackedByteArray({ 1, 2 })).stringify() + "|" + Variant(Vector2(1, 2.5)).stringify() + "|" + Variant(Vector2i(1, 2)).stringify() +
			"|" + Variant(Rect2(1, 2, 3, 4)).stringify() + "|" + Variant(Color(1, 0.5, 0, 1)).stringify() + "|" + Variant(StringName("sn")).stringify() +
			"|" + Variant().stringify());
	Dictionary j;
	j["a"] = 1;
	j["b"] = Array::make(1, "x", 2.0, Variant(), true);
	j["c"] = String::utf8("é\n\"/");
	Dictionary ba;
	ba["b"] = 1;
	ba["a"] = 2;
	line("J|" + JSON::stringify(j) + "|" + JSON::stringify(ba) + "|" + JSON::stringify(ba, "", false));
	Dictionary p = JSON::parse_string("{\"i\": 1, \"f\": 1.5, \"big\": 12345678901234567890, \"neg\": -3, \"e\": 1e3, \"s\": \"\\u00e9\"}");
	for (const Variant &k : p.keys()) line("P|" + k.stringify() + "|" + String::num_int64(p[k].get_type()) + "|" + p[k].stringify());
	for (const char *s : { "12", "-12", "1.9", "a1b2", "--5", "-a5", "1-2", "", " 42 ", "1e3", "9223372036854775807", "0x1F", "+7" }) {
		String t(s);
		line("I|" + t + "|" + String::num_int64(t.to_int()) + "|" + (t.is_valid_int() ? "true" : "false") + "|" + Variant(t.to_float()).stringify() + "|" +
				(t.is_valid_float() ? "true" : "false"));
	}
	Dictionary keys;
	keys[1] = "int";
	keys[1.0] = "float";
	keys["k"] = "str";
	keys[StringName("k")] = "sn";
	line("D|" + String::num_int64(keys.size()) + "|" + keys[1].stringify() + "|" + keys[1.0].stringify() + "|" + keys["k"].stringify());
	Dictionary ab, ba2;
	ab["a"] = 1;
	ab["b"] = 2;
	ba2["b"] = 2;
	ba2["a"] = 1;
	auto b = [](bool v) { return String(v ? "true" : "false"); };
	line("E|" + b(Variant(1) == Variant(1.0)) + "|" + b(Variant("a") == Variant(StringName("a"))) + "|" + b(Variant(Array::make(1, 2)) == Variant(Array::make(1, 2))) +
			"|" + b(Variant(ab) == Variant(ba2)) + "|" + String::num_int64(int64_t(Variant(2.9))) + "|" + String::num_int64(int64_t(Variant(-2.9))) + "|" +
			String::num_int64(int64_t(Variant("3.7"))) + "|" + Variant(double(Variant("x"))).stringify() + "|" + b(bool(Variant("false"))) + "|" +
			b(bool(Variant(Array()))));
	line("S|" + Variant(String("a,b,,c").split(",")).stringify() + "|" + Variant(String("a,b,,c").split(",", false)).stringify() + "|" +
			String("abc").substr(1) + "|" + String::num_int64(String("abc").find("")) + "|" + String::num_int64(String("abc").rfind("b")) + "|" +
			String("  x \t").strip_edges() + "|" + String("a/b/c").get_slice("/", 1) + "|" + String("a").get_slice("/", 1) + "|" +
			String("abc").get_slice("/", 0) + "|" + String::utf8("ÀB").to_lower());
	for (double f : { -123456.789, -1.0 / 3.0, -2.5, 5e-20, 1e15 + 0.5, 99.99, 10.5, -10.5, 0.1 + 0.2, 1e300 })
		line("F|" + Variant(f).stringify() + "|" + String::num(f) + "|" + JSON::stringify(f) + "|" + String::num(f, 3) + "|" + String::num(f, 0));
	line("V|" + Variant(Vector2(1.1, -2.25)).stringify() + "|" + Variant(Vector2(123456.7, 0.1)).stringify() + "|" +
			Variant(Array::make(StringName("sn"), "s", 1.5, Vector2(1, 2))).stringify() + "|" + [] {
				Dictionary k;
				k[StringName("k")] = StringName("v");
				return Variant(k).stringify();
			}() + "|" + Variant(PackedStringArray({ String("a") })).stringify() + "|" + Variant(PackedFloat32Array({ 1.5f })).stringify());
	for (double f : { 0.1, 1.0 / 3.0, 123456.789, 1e20, 5e-20, -2.5, 100.0, 0.30000000000000004 }) line("FP|" + JSON::stringify(f, "", true, true));
	{
		Dictionary dh;
		dh["a"] = 1;
		dh[2] = Array::make("x", 1.5);
		line("H|" + String::num_int64(int64_t(Variant(Array::make(12345, "entry")).hash())) + "|" + String::num_int64(int64_t(Variant(Array::make(0, 7)).hash())) + "|" +
				String::num_int64(int64_t(Variant(Array::make(12345, "floor1")).hash())) + "|" + String::num_int64(int64_t(Variant(1.5).hash())) + "|" +
				String::num_int64(int64_t(Variant(-0.0).hash())) + "|" + String::num_int64(int64_t(Variant(Vector2(1.5, -2)).hash())) + "|" +
				String::num_int64(int64_t(Variant(Vector2i(3, -4)).hash())) + "|" + String::num_int64(int64_t(Variant(dh).hash())) + "|" +
				String::num_int64(int64_t(Variant(String("abc")).hash())) + "|" + String::num_int64(int64_t(Variant(StringName("abc")).hash())) + "|" +
				String::num_int64(int64_t(Variant(true).hash())) + "|" + String::num_int64(int64_t(Variant().hash())) + "|" +
				String::num_int64(int64_t(Variant(Array::make(Array::make(1, 2), 3.25, Vector3(1, 2, 3))).hash())));
	}
	return 0;
}
