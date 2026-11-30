#pragma once

// The engine networking web_bridge.gd uses, without Godot: TCPServer,
// StreamPeerTCP and the server side of WebSocketPeer (Godot's WSLPeer over
// wslay), plain POSIX sockets underneath. Each keeps the Godot API's states
// and its observable behaviour on the wire (one binary WebSocket frame per
// send, the handshake response, the close frames), so the bridge's logic can
// be ported line by line.

#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace bs::web {

// Time.get_ticks_msec(): milliseconds since the process started.
uint64_t ticks_msec();
// SHA-1 (the WebSocket handshake's Sec-WebSocket-Accept)
std::vector<uint8_t> sha1(const uint8_t *p_data, size_t p_size);

class TcpListener {
public:
	~TcpListener();
	// TCPServer.listen(port, bind): an IP address or "*"; false on failure
	bool listen(int p_port, const std::string &p_bind);
	// -1 when none is waiting (is_connection_available / take_connection)
	int take_connection();
	int fd() const { return sock; }

private:
	int sock = -1;
};

// StreamPeerTCP (client and accepted), non-blocking. put_data queues what the
// socket does not take at once (Godot's blocks; the order of bytes is the same).
class TcpStream {
public:
	enum Status { STATUS_NONE, STATUS_CONNECTING, STATUS_CONNECTED, STATUS_ERROR };
	TcpStream() = default;
	TcpStream(const TcpStream &) = delete;
	TcpStream &operator=(const TcpStream &) = delete;
	~TcpStream();

	void accept_fd(int p_fd);
	// an IP address only (Godot's IPAddress): false and STATUS_NONE otherwise
	bool connect_to_host(const std::string &p_host, int p_port);
	void poll();
	Status get_status() const { return status; }
	void set_no_delay(bool p_enabled);
	int64_t get_available_bytes();
	// up to p_bytes that are already here (a short read only at the stream's end)
	godot::PackedByteArray get_data(int64_t p_bytes, bool *r_ok = nullptr);
	bool put_data(const uint8_t *p_data, size_t p_size);
	bool put_data(const godot::PackedByteArray &p_data) { return put_data(p_data.ptr(), size_t(p_data.size())); }
	void disconnect_from_host();
	// for the event loop
	int fd() const { return sock; }
	bool wants_write() const { return status == STATUS_CONNECTING || !pending.empty(); }
	bool flush();
	// raw non-blocking read for the WebSocket layer: >0 bytes, 0 nothing now, -1 end or error
	int64_t read_some(uint8_t *p_out, size_t p_max);
	uint64_t bytes_sent() const { return sent_total; }
	size_t pending_bytes() const { return pending.size() - pending_at; }

private:
	int sock = -1;
	uint64_t sent_total = 0;
	Status status = STATUS_NONE;
	uint64_t connect_deadline = 0;
	bool at_end = false;
	bool no_delay = false;
	std::string pending;
	size_t pending_at = 0;
};

class WsPeer {
public:
	enum State { STATE_CONNECTING, STATE_OPEN, STATE_CLOSING, STATE_CLOSED };
	std::vector<std::string> supported_protocols;
	int64_t inbound_buffer_size = 65535;
	int64_t outbound_buffer_size = 65535;
	int64_t max_queued_packets = 2048;

	~WsPeer();
	void accept_stream(int p_fd, bool p_no_delay);
	void poll();
	State get_ready_state() const { return state; }
	int64_t get_available_packet_count() const { return int64_t(packets.size()); }
	godot::PackedByteArray get_packet();
	// a binary message; OK, FAILED (not open) or ERR_OUT_OF_MEMORY (queue full)
	int send(const godot::PackedByteArray &p_data);
	void close(int p_code = 1000, const godot::String &p_reason = godot::String());
	godot::String get_requested_url() const { return requested_url; }
	int get_close_code() const { return close_code; }
	godot::String get_close_reason() const { return close_reason; }
	int fd() const { return tcp.fd(); }
	bool wants_write() const { return tcp.wants_write(); }

private:
	TcpStream tcp;
	State state = STATE_CLOSED;
	std::string header;
	std::string handshake_out;
	std::string in;
	godot::String requested_url;
	godot::String selected_protocol;
	std::string headers_key; // Sec-WebSocket-Key, as Godot's String.utf8() gives it
	std::deque<godot::PackedByteArray> packets;
	std::string message;
	int message_opcode = -1;
	bool close_sent = false;
	bool close_received = false;
	bool read_enabled = true;
	int close_code = -1;
	godot::String close_reason;
	// bytes and messages handed to send() not yet written (wslay's queue)
	std::deque<std::pair<uint64_t, size_t>> queued; // (end offset in the stream, payload size)
	size_t queued_payload = 0;

	bool server_handshake();
	bool parse_request();
	void receive();
	void queue_frame(int p_opcode, const uint8_t *p_data, size_t p_size, bool p_message);
	void queue_close(int p_code, const std::string &p_reason);
	void protocol_error(int p_code);
	void account_written();
};

} // namespace bs::web
