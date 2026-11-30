#include "world_data.hpp"

#include <world_json.h>

#include <bs_compat/engine.hpp>

#include <zlib.h>

#include <chrono>
#include <mutex>
#include <unordered_map>

namespace bs::data {

using godot::String;
using godot::Variant;

namespace {
std::mutex cache_lock;
std::unordered_map<std::string, Variant> &cache() {
	static std::unordered_map<std::string, Variant> entries;
	return entries;
}
double now_us() {
	return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
bool gunzip(const std::vector<uint8_t> &in, std::string &out) {
	z_stream z{};
	if (inflateInit2(&z, 15 + 16) != Z_OK) return false;
	z.next_in = const_cast<Bytef *>(in.data());
	z.avail_in = uInt(in.size());
	out.resize(std::max<size_t>(in.size() * 6, 4096));
	int status = Z_OK;
	while (status == Z_OK) {
		if (z.total_out == out.size()) out.resize(out.size() * 2);
		z.next_out = reinterpret_cast<Bytef *>(out.data() + z.total_out);
		z.avail_out = uInt(out.size() - z.total_out);
		status = inflate(&z, Z_NO_FLUSH);
	}
	out.resize(z.total_out);
	inflateEnd(&z);
	return status == Z_STREAM_END;
}
} // namespace

String WorldData::path(const String &p_map_id, const String &p_file) {
	return "res://data/world/" + p_map_id.get_slice("@", 0) + "/" + p_file + ".json.gz";
}

bool WorldData::has(const String &p_map_id, const String &p_file) { return godot::FileAccess::file_exists(path(p_map_id, p_file)); }

Variant WorldData::load(const String &p_map_id, const String &p_file, LoadTiming *r_timing) {
	std::string key = (p_map_id + "/" + p_file).bs_utf8();
	{
		std::lock_guard<std::mutex> held(cache_lock);
		auto found = cache().find(key);
		if (found != cache().end()) return found->second;
	}
	String p = path(p_map_id, p_file);
	double t0 = now_us();
	godot::PackedByteArray bytes = godot::FileAccess::get_file_as_bytes(p);
	if (bytes.is_empty()) return Variant();
	double t1 = now_us();
	std::string text;
	if (!gunzip(bytes.bs_vector(), text)) return Variant(); // Godot: empty buffer -> parse fails -> null
	double t2 = now_us();
	Variant parsed = WorldJson::parse_utf8(text.data(), text.size());
	double t3 = now_us();
	if (r_timing) {
		r_timing->read_us += t1 - t0;
		r_timing->inflate_us += t2 - t1;
		r_timing->parse_us += t3 - t2;
		r_timing->compressed_bytes += size_t(bytes.size());
		r_timing->json_bytes += text.size();
	}
	std::lock_guard<std::mutex> held(cache_lock);
	cache()[key] = parsed;
	return parsed;
}

bool WorldData::cached(const String &p_map_id, const String &p_file) {
	std::lock_guard<std::mutex> held(cache_lock);
	return cache().count((p_map_id + "/" + p_file).bs_utf8()) > 0;
}

void WorldData::clear_cache() {
	std::lock_guard<std::mutex> held(cache_lock);
	cache().clear();
}

std::vector<std::string> WorldData::files(const String &p_map_id) {
	std::vector<std::string> out;
	godot::PackedStringArray names = godot::DirAccess::get_files_at("res://data/world/" + p_map_id.get_slice("@", 0));
	for (const String &name : names)
		if (name.ends_with(".json.gz")) out.push_back(name.trim_suffix(".json.gz").bs_utf8());
	return out;
}

} // namespace bs::data
