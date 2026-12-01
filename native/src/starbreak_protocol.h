#pragma once

// Retail 1.14.6 transport. The existing full-run protobuf implementation is
// reused; no Python interpreter or client gameplay hooks run on this path.
// Provenance: runtime/reference.zip localserver/{protocol,pb_layout}.py.
#include "fullrun_pb.h"

#include <godot_cpp/classes/ref_counted.hpp>
#include <array>
#include <memory>
#include <vector>

class StarBreakProtocol : public godot::RefCounted {
	GDCLASS(StarBreakProtocol, godot::RefCounted)

	struct Cipher {
		std::array<uint8_t, 256> s{};
		uint8_t i = 0, j = 0;
		void start(const godot::PackedByteArray &key);
		uint8_t next(uint8_t byte);
	};
	std::shared_ptr<fullrun::Archive> archive;
	std::shared_ptr<fullrun::Layouts> layouts;
	Cipher receive, transmit;
	bool encrypted = false;
	std::vector<uint8_t> incoming;
	size_t offset = 0;
	int64_t payload_size = -1;
	uint8_t message_type = 0;
	godot::String error;

protected:
	static void _bind_methods();

public:
	// Limits are implementation bounds, not measured retail protocol limits.
	static constexpr size_t MAX_FRAME_BYTES = 1024 * 1024;
	bool open(const godot::String &archive_name = "reference.zip");
	void reset();
	godot::String get_error() const { return error; }
	bool is_encrypted() const { return encrypted; }
	godot::PackedByteArray encode(const godot::String &type, const godot::Dictionary &value);
	// decode, with the repeated `field`'s elements looked up by their bytes
	// in `previous` and kept in `next` (fullrun::Layouts::decode_rows)
	godot::Dictionary decode_rows(const godot::String &type, const godot::PackedByteArray &value, const fullrun::Layouts::RowCache *previous,
			fullrun::Layouts::RowCache *next, const godot::String &field);
	godot::Dictionary decode(const godot::String &type, const godot::PackedByteArray &value, bool raw_strings = false);
	godot::PackedByteArray frame(int64_t type, const godot::PackedByteArray &payload);
	bool feed(const godot::PackedByteArray &bytes);
	godot::Dictionary take_frame();
	bool enable_cipher(int64_t seed);
	static godot::PackedByteArray derive_key(int64_t seed);
	static godot::PackedByteArray compress_world(const godot::PackedByteArray &protobuf);
	std::shared_ptr<fullrun::Layouts> get_layouts() const { return layouts; }
};
