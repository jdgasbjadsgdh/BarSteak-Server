#include "starbreak_protocol.h"

#include <godot_cpp/core/class_db.hpp>
#include <algorithm>
#include <cstring>

using namespace godot;

namespace {

// Validate network input before passing it to the research codec, whose
// original callers read trusted fixtures. Bound nesting, field count and all
// lengths, including unknown fields. Never instantiate objects from the wire.
bool varint(const uint8_t *p, size_t n, size_t &at, uint64_t &out) {
	out = 0;
	for (unsigned shift = 0; shift < 70; shift += 7) {
		if (at >= n) return false;
		uint8_t b = p[at++];
		if (shift == 63 && b > 1) return false;
		out |= uint64_t(b & 127) << shift;
		if (!(b & 128)) return true;
	}
	return false;
}

bool validate(const fullrun::Layouts &layouts, const std::string &name,
		const uint8_t *p, size_t n, unsigned depth, size_t &budget) {
	const auto *type = layouts.type(name);
	if (!type || depth > 32) return false;
	size_t at = 0;
	while (at < n) {
		if (!budget) return false;
		--budget;
		uint64_t tag, value;
		if (!varint(p, n, at, tag) || !(tag >> 3) || (tag >> 3) >= (1u << 29)) return false;
		int wire = tag & 7;
		auto found = type->by_number.find(int(tag >> 3));
		const auto *field = found == type->by_number.end() ? nullptr : &found->second;
		if (field) {
			using L = fullrun::Layouts;
			bool numeric = field->kind == L::INT32 || field->kind == L::UINT32 || field->kind == L::SINT32 || field->kind == L::BOOL;
			bool repeated = field->kind == L::REPEATED_SCALAR;
			bool scalar_float = field->kind == L::FLOAT || (repeated && field->item == "float");
			bool scalar_double = field->kind == L::DOUBLE || (repeated && field->item == "double");
			bool integer = numeric || (repeated && !scalar_float && !scalar_double);
			bool native_hello_id = name == "Hello" && field->number == 1;
			bool allowed = integer ? (wire == 0 || (field->wire_override && wire == field->wire_override) || (native_hello_id && wire == 5) || (repeated && wire == 2)) :
					scalar_float ? (wire == 5 || (repeated && wire == 2)) :
					scalar_double ? (wire == 1 || (repeated && wire == 2)) : wire == 2;
			if (!allowed) return false;
		}
		if (wire == 0) {
			if (!varint(p, n, at, value)) return false;
		} else if (wire == 1 || wire == 5) {
			size_t width = wire == 1 ? 8 : 4;
			if (n - at < width) return false;
			at += width;
		} else if (wire == 2) {
			if (!varint(p, n, at, value) || value > n - at) return false;
			if (field && (field->kind == fullrun::Layouts::MESSAGE_POINTER || field->kind == fullrun::Layouts::REPEATED_MESSAGE)) {
				if (!validate(layouts, field->item, p + at, size_t(value), depth + 1, budget)) return false;
			}
			at += size_t(value);
		} else return false;
	}
	return true;
}

PackedByteArray bytes(const std::vector<uint8_t> &v) {
	PackedByteArray out;
	out.resize(int64_t(v.size()));
	if (!v.empty()) std::memcpy(out.ptrw(), v.data(), v.size());
	return out;
}

} // namespace

void StarBreakProtocol::_bind_methods() {
	ClassDB::bind_method(D_METHOD("open", "archive_name"), &StarBreakProtocol::open, DEFVAL("reference.zip"));
	ClassDB::bind_method(D_METHOD("reset"), &StarBreakProtocol::reset);
	ClassDB::bind_method(D_METHOD("get_error"), &StarBreakProtocol::get_error);
	ClassDB::bind_method(D_METHOD("is_encrypted"), &StarBreakProtocol::is_encrypted);
	ClassDB::bind_method(D_METHOD("encode", "type", "value"), &StarBreakProtocol::encode);
	ClassDB::bind_method(D_METHOD("decode", "type", "value", "raw_strings"), &StarBreakProtocol::decode, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("frame", "type", "payload"), &StarBreakProtocol::frame);
	ClassDB::bind_method(D_METHOD("feed", "bytes"), &StarBreakProtocol::feed);
	ClassDB::bind_method(D_METHOD("take_frame"), &StarBreakProtocol::take_frame);
	ClassDB::bind_method(D_METHOD("enable_cipher", "seed"), &StarBreakProtocol::enable_cipher);
	ClassDB::bind_static_method("StarBreakProtocol", D_METHOD("derive_key", "seed"), &StarBreakProtocol::derive_key);
	ClassDB::bind_static_method("StarBreakProtocol", D_METHOD("compress_world", "protobuf"), &StarBreakProtocol::compress_world);
}

bool StarBreakProtocol::open(const String &name) {
	reset();
	layouts.reset();
	archive.reset();
	if (name != "reference.zip" && name != "sc_reference.zip") {
		error = "Unknown bundled protocol archive";
		return false;
	}
	archive = fullrun::Archive::open(fullrun::py::utf8(name));
	if (!archive->error.empty()) {
		error = fullrun::py::str(archive->error);
		return false;
	}
	static std::map<std::string, std::weak_ptr<fullrun::Layouts>> cache;
	auto &entry = cache[fullrun::py::utf8(name)];
	layouts = entry.lock();
	if (!layouts) {
		layouts = fullrun::Layouts::load(*archive);
		entry = layouts;
	}
	if (!archive->error.empty() || !layouts->type("Connect")) {
		error = "Could not load retail protocol layouts";
		layouts.reset();
		return false;
	}
	return true;
}

void StarBreakProtocol::reset() {
	error = String();
	encrypted = false;
	incoming.clear();
	offset = 0;
	payload_size = -1;
	message_type = 0;
	receive = Cipher();
	transmit = Cipher();
}

PackedByteArray StarBreakProtocol::encode(const String &type, const Dictionary &value) {
	if (!error.is_empty()) return {};
	if (!layouts) { error = "Protocol is not open"; return {}; }
	std::string err;
	auto out = layouts->encode(fullrun::py::utf8(type), value, &err);
	if (!err.empty()) error = fullrun::py::str(err);
	if (size_t(out.size()) > MAX_FRAME_BYTES) error = "Encoded message exceeds frame limit";
	return error.is_empty() ? out : PackedByteArray();
}

Dictionary StarBreakProtocol::decode(const String &type, const PackedByteArray &value, bool raw_strings) {
	if (!error.is_empty()) return {};
	if (!layouts) { error = "Protocol is not open"; return {}; }
	size_t budget = 65536;
	if (size_t(value.size()) > MAX_FRAME_BYTES || !validate(*layouts, fullrun::py::utf8(type), value.ptr(), size_t(value.size()), 0, budget)) {
		error = "Malformed or oversized " + type + " message";
		return {};
	}
	std::string err;
	auto out = layouts->decode(fullrun::py::utf8(type), value, raw_strings, &err);
	if (!err.empty()) error = fullrun::py::str(err);
	return error.is_empty() ? out : Dictionary();
}

Dictionary StarBreakProtocol::decode_rows(const String &type, const PackedByteArray &value, const fullrun::Layouts::RowCache *previous,
		fullrun::Layouts::RowCache *next, const String &field) {
	if (!error.is_empty()) return {};
	if (!layouts) { error = "Protocol is not open"; return {}; }
	size_t budget = 65536;
	if (size_t(value.size()) > MAX_FRAME_BYTES || !validate(*layouts, fullrun::py::utf8(type), value.ptr(), size_t(value.size()), 0, budget)) {
		error = "Malformed or oversized " + type + " message";
		return {};
	}
	std::string err;
	auto out = layouts->decode_rows(fullrun::py::utf8(type), value, false, &err, previous, next, field);
	if (!err.empty()) error = fullrun::py::str(err);
	return error.is_empty() ? out : Dictionary();
}

void StarBreakProtocol::Cipher::start(const PackedByteArray &key) {
	for (unsigned k = 0; k < 256; ++k) s[k] = uint8_t(k);
	uint8_t sum = 0;
	for (unsigned k = 0; k < 256; ++k) {
		sum = uint8_t(sum + s[k] + key[k % key.size()]);
		std::swap(s[k], s[sum]);
	}
	i = j = 0;
}

uint8_t StarBreakProtocol::Cipher::next(uint8_t byte) {
	++i;
	j = uint8_t(j + s[i]);
	std::swap(s[i], s[j]);
	return byte ^ s[uint8_t(s[i] + s[j])];
}

PackedByteArray StarBreakProtocol::derive_key(int64_t seed) {
	uint32_t s0 = 0x24bcce84, s1 = uint32_t(seed), s2 = 0x159a55e5, s3 = 0x1f123bb5;
	PackedByteArray out;
	out.resize(64);
	for (int k = 0; k < 64; ++k) {
		uint32_t mixed = (s1 << 11) ^ s1;
		s1 = s2; s2 = s3; s3 = s0;
		s0 = (s0 >> 19) ^ s0 ^ mixed ^ (mixed >> 8);
		out[k] = uint8_t(s0 % 255);
	}
	return out;
}

bool StarBreakProtocol::enable_cipher(int64_t seed) {
	if (!error.is_empty()) return false;
	if (encrypted || payload_size >= 0) { error = "Cipher transition is not at a plaintext frame boundary"; return false; }
	auto key = derive_key(seed);
	receive.start(key);
	transmit.start(key);
	encrypted = true;
	return true;
}

PackedByteArray StarBreakProtocol::frame(int64_t type, const PackedByteArray &payload) {
	if (!error.is_empty()) return {};
	if (type < 1 || type > 255 || size_t(payload.size()) > MAX_FRAME_BYTES) {
		error = "Invalid frame type or size";
		return {};
	}
	PackedByteArray out;
	out.resize(payload.size() + 5);
	out[0] = uint8_t(type);
	uint32_t n = uint32_t(payload.size());
	for (int i = 0; i < 4; ++i) out[i + 1] = uint8_t(n >> (24 - 8 * i));
	if (n) std::memcpy(out.ptrw() + 5, payload.ptr(), n);
	if (encrypted) for (int64_t i = 0; i < out.size(); ++i) out[i] = transmit.next(out[i]);
	return out;
}

bool StarBreakProtocol::feed(const PackedByteArray &data) {
	if (!error.is_empty()) return false;
	if (incoming.size() - offset + size_t(data.size()) > 2 * (MAX_FRAME_BYTES + 5)) {
		error = "Receive buffer exceeds limit";
		return false;
	}
	if (offset) {
		incoming.erase(incoming.begin(), incoming.begin() + std::ptrdiff_t(offset));
		offset = 0;
	}
	if (!data.is_empty()) incoming.insert(incoming.end(), data.ptr(), data.ptr() + data.size());
	return true;
}

Dictionary StarBreakProtocol::take_frame() {
	if (!error.is_empty()) return {};
	if (payload_size < 0) {
		if (incoming.size() - offset < 5) return {};
		uint8_t h[5];
		for (int i = 0; i < 5; ++i) {
			uint8_t b = incoming[offset++];
			h[i] = encrypted ? receive.next(b) : b;
		}
		message_type = h[0];
		payload_size = (uint32_t(h[1]) << 24) | (uint32_t(h[2]) << 16) | (uint32_t(h[3]) << 8) | h[4];
		if (!message_type || size_t(payload_size) > MAX_FRAME_BYTES) { error = "Invalid frame header"; return {}; }
	}
	if (incoming.size() - offset < size_t(payload_size)) return {};
	std::vector<uint8_t> payload(size_t(payload_size), uint8_t(0));
	for (size_t i = 0; i < payload.size(); ++i) {
		uint8_t b = incoming[offset++];
		payload[i] = encrypted ? receive.next(b) : b;
	}
	Dictionary out;
	out["type"] = int64_t(message_type);
	out["payload"] = bytes(payload);
	payload_size = -1;
	if (offset == incoming.size()) { incoming.clear(); offset = 0; }
	return out;
}

PackedByteArray StarBreakProtocol::compress_world(const PackedByteArray &protobuf) {
	if (size_t(protobuf.size()) > MAX_FRAME_BYTES - 8192) return {};
	// A legal literal-only LZ4 block, matching make_create_world.wrap_compress.
	std::vector<uint8_t> out;
	uint32_t n = uint32_t(protobuf.size());
	for (int i = 0; i < 4; ++i) out.push_back(uint8_t(n >> (24 - 8 * i)));
	out.push_back(uint8_t(std::min(n, uint32_t(15)) << 4));
	if (n >= 15) {
		uint32_t rest = n - 15;
		while (rest >= 255) { out.push_back(255); rest -= 255; }
		out.push_back(uint8_t(rest));
	}
	if (n) out.insert(out.end(), protobuf.ptr(), protobuf.ptr() + n);
	return bytes(out);
}
