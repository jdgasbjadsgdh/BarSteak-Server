// See web_net.hpp. Godot 4.7.1's StreamPeerTCP / TCPServer / WSLPeer
// behaviour, as web_bridge.gd sees it, over POSIX sockets.

#include "web_net.hpp"

#include <godot_cpp/classes/marshalls.hpp>

#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace godot;

namespace bs::web {

namespace {
const auto started = std::chrono::steady_clock::now();

bool set_flags(int p_fd) {
	int flags = ::fcntl(p_fd, F_GETFL);
	if (flags < 0 || ::fcntl(p_fd, F_SETFL, flags | O_NONBLOCK) < 0) return false;
	::fcntl(p_fd, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
	int one = 1;
	::setsockopt(p_fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
	return true;
}

#ifdef MSG_NOSIGNAL
constexpr int SEND_FLAGS = MSG_NOSIGNAL;
#else
constexpr int SEND_FLAGS = 0;
#endif

uint32_t rol(uint32_t p_value, int p_bits) { return (p_value << p_bits) | (p_value >> (32 - p_bits)); }

// String((const char *)bytes, length) in Godot: Latin-1, one character per byte
String latin1(const std::string &p_bytes) {
	std::u32string out;
	out.reserve(p_bytes.size());
	for (unsigned char c : p_bytes) out += char32_t(c);
	return String(std::move(out));
}

bool close_code_valid(int p_code) {
	return (p_code >= 1000 && p_code <= 1011 && p_code != 1004 && p_code != 1005 && p_code != 1006) || (p_code >= 3000 && p_code <= 4999);
}
} // namespace

uint64_t ticks_msec() {
	return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count());
}

std::vector<uint8_t> sha1(const uint8_t *p_data, size_t p_size) {
	uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
	std::vector<uint8_t> msg(p_data, p_data + p_size);
	uint64_t bits = uint64_t(p_size) * 8;
	msg.push_back(0x80);
	while (msg.size() % 64 != 56) msg.push_back(0);
	for (int i = 7; i >= 0; --i) msg.push_back(uint8_t(bits >> (8 * i)));
	for (size_t chunk = 0; chunk < msg.size(); chunk += 64) {
		uint32_t w[80];
		for (int i = 0; i < 16; ++i) {
			const uint8_t *p = &msg[chunk + 4 * i];
			w[i] = (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
		}
		for (int i = 16; i < 80; ++i) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
		uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
		for (int i = 0; i < 80; ++i) {
			uint32_t f, k;
			if (i < 20) {
				f = (b & c) | (~b & d);
				k = 0x5A827999;
			} else if (i < 40) {
				f = b ^ c ^ d;
				k = 0x6ED9EBA1;
			} else if (i < 60) {
				f = (b & c) | (b & d) | (c & d);
				k = 0x8F1BBCDC;
			} else {
				f = b ^ c ^ d;
				k = 0xCA62C1D6;
			}
			uint32_t t = rol(a, 5) + f + e + k + w[i];
			e = d;
			d = c;
			c = rol(b, 30);
			b = a;
			a = t;
		}
		h[0] += a;
		h[1] += b;
		h[2] += c;
		h[3] += d;
		h[4] += e;
	}
	std::vector<uint8_t> out;
	for (uint32_t v : h) {
		for (int i = 3; i >= 0; --i) out.push_back(uint8_t(v >> (8 * i)));
	}
	return out;
}

// ---- TCPServer -------------------------------------------------------------------------

TcpListener::~TcpListener() {
	if (sock >= 0) ::close(sock);
}

bool TcpListener::listen(int p_port, const std::string &p_bind) {
	if (p_port < 0 || p_port > 65535) return false;
	int one = 1;
	if (p_bind == "*") {
		// any address: IPv6 with IPv4 mapped where the system has it, as Godot
		sock = ::socket(AF_INET6, SOCK_STREAM, 0);
		if (sock >= 0) {
			int zero = 0;
			::setsockopt(sock, IPPROTO_IPV6, IPV6_V6ONLY, &zero, sizeof(zero));
			::setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
			sockaddr_in6 a {};
			a.sin6_family = AF_INET6;
			a.sin6_addr = in6addr_any;
			a.sin6_port = htons(uint16_t(p_port));
			if (::bind(sock, reinterpret_cast<sockaddr *>(&a), sizeof(a)) == 0 && ::listen(sock, 8) == 0 && set_flags(sock)) return true;
			::close(sock);
		}
		sock = ::socket(AF_INET, SOCK_STREAM, 0);
		if (sock < 0) return false;
		::setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
		sockaddr_in a {};
		a.sin_family = AF_INET;
		a.sin_addr.s_addr = htonl(INADDR_ANY);
		a.sin_port = htons(uint16_t(p_port));
		if (::bind(sock, reinterpret_cast<sockaddr *>(&a), sizeof(a)) == 0 && ::listen(sock, 8) == 0 && set_flags(sock)) return true;
		::close(sock);
		sock = -1;
		return false;
	}
	sockaddr_in a4 {};
	sockaddr_in6 a6 {};
	bool v4 = ::inet_pton(AF_INET, p_bind.c_str(), &a4.sin_addr) == 1;
	if (!v4 && ::inet_pton(AF_INET6, p_bind.c_str(), &a6.sin6_addr) != 1) return false; // Godot: an IP address or "*"
	sock = ::socket(v4 ? AF_INET : AF_INET6, SOCK_STREAM, 0);
	if (sock < 0) return false;
	::setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	int bound;
	if (v4) {
		a4.sin_family = AF_INET;
		a4.sin_port = htons(uint16_t(p_port));
		bound = ::bind(sock, reinterpret_cast<sockaddr *>(&a4), sizeof(a4));
	} else {
		int yes = 1;
		::setsockopt(sock, IPPROTO_IPV6, IPV6_V6ONLY, &yes, sizeof(yes));
		a6.sin6_family = AF_INET6;
		a6.sin6_port = htons(uint16_t(p_port));
		bound = ::bind(sock, reinterpret_cast<sockaddr *>(&a6), sizeof(a6));
	}
	// Godot's TCPServer: a backlog of 8 (MAX_PENDING_CONNECTIONS)
	if (bound != 0 || ::listen(sock, 8) != 0 || !set_flags(sock)) {
		::close(sock);
		sock = -1;
		return false;
	}
	return true;
}

int TcpListener::take_connection() {
	if (sock < 0) return -1;
	for (;;) {
		int fd = ::accept(sock, nullptr, nullptr);
		if (fd < 0 && errno == EINTR) continue;
		if (fd < 0) return -1;
		if (!set_flags(fd)) {
			::close(fd);
			continue;
		}
		return fd;
	}
}

// ---- StreamPeerTCP ---------------------------------------------------------------------

TcpStream::~TcpStream() { disconnect_from_host(); }

void TcpStream::accept_fd(int p_fd) {
	disconnect_from_host();
	sock = p_fd;
	status = STATUS_CONNECTED;
}

bool TcpStream::connect_to_host(const std::string &p_host, int p_port) {
	if (status != STATUS_NONE) return false;
	sockaddr_in a4 {};
	sockaddr_in6 a6 {};
	bool v4 = ::inet_pton(AF_INET, p_host.c_str(), &a4.sin_addr) == 1;
	if ((!v4 && ::inet_pton(AF_INET6, p_host.c_str(), &a6.sin6_addr) != 1) || p_port < 1 || p_port > 65535) {
		std::fprintf(stderr, "ERROR: Condition \"!p_host.is_valid()\" is true. (StreamPeerTCP.connect_to_host %s:%d)\n", p_host.c_str(), p_port);
		return false;
	}
	sock = ::socket(v4 ? AF_INET : AF_INET6, SOCK_STREAM, 0);
	if (sock < 0 || !set_flags(sock)) {
		disconnect_from_host();
		return false;
	}
	if (no_delay) set_no_delay(true);
	int result;
	if (v4) {
		a4.sin_family = AF_INET;
		a4.sin_port = htons(uint16_t(p_port));
		result = ::connect(sock, reinterpret_cast<sockaddr *>(&a4), sizeof(a4));
	} else {
		a6.sin6_family = AF_INET6;
		a6.sin6_port = htons(uint16_t(p_port));
		result = ::connect(sock, reinterpret_cast<sockaddr *>(&a6), sizeof(a6));
	}
	if (result == 0 || errno == EISCONN) {
		status = STATUS_CONNECTED;
	} else if (errno == EINPROGRESS || errno == EALREADY || errno == EINTR) {
		status = STATUS_CONNECTING;
		// network/limits/tcp/connect_timeout_seconds (30)
		connect_deadline = ticks_msec() + 30000;
	} else {
		std::fprintf(stderr, "ERROR: Connection to remote host failed!\n");
		disconnect_from_host();
		return false;
	}
	return true;
}

void TcpStream::poll() {
	if (status == STATUS_CONNECTING) {
		pollfd p { sock, POLLOUT, 0 };
		if (::poll(&p, 1, 0) > 0) {
			int err = 0;
			socklen_t len = sizeof(err);
			if (::getsockopt(sock, SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0) {
				status = STATUS_CONNECTED;
				flush();
				return;
			}
			disconnect_from_host();
			status = STATUS_ERROR;
			return;
		}
		if (ticks_msec() > connect_deadline) {
			disconnect_from_host();
			status = STATUS_ERROR;
		}
		return;
	}
	if (status != STATUS_CONNECTED) return;
	// FIN received (nothing left to read): disconnected
	if (at_end && get_available_bytes() == 0) {
		disconnect_from_host();
		return;
	}
	pollfd p { sock, POLLIN, 0 };
	if (::poll(&p, 1, 0) > 0 && (p.revents & (POLLIN | POLLHUP | POLLERR))) {
		if (get_available_bytes() == 0) {
			uint8_t probe;
			ssize_t n = ::recv(sock, &probe, 1, MSG_PEEK);
			if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
				disconnect_from_host();
				return;
			}
		}
	}
	flush();
}

void TcpStream::set_no_delay(bool p_enabled) {
	no_delay = p_enabled;
	if (sock < 0) return;
	int value = p_enabled ? 1 : 0;
	::setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, &value, sizeof(value));
}

int64_t TcpStream::get_available_bytes() {
	if (sock < 0 || status != STATUS_CONNECTED) return 0;
	int available = 0;
	if (::ioctl(sock, FIONREAD, &available) != 0) return 0;
	return available;
}

PackedByteArray TcpStream::get_data(int64_t p_bytes, bool *r_ok) {
	PackedByteArray out;
	if (r_ok) *r_ok = false;
	if (status != STATUS_CONNECTED || p_bytes <= 0) return out;
	out.resize(p_bytes);
	int64_t got = 0;
	while (got < p_bytes) {
		int64_t n = read_some(out.ptrw() + got, size_t(p_bytes - got));
		if (n <= 0) break;
		got += n;
	}
	out.resize(got);
	if (r_ok) *r_ok = got > 0;
	return out;
}

int64_t TcpStream::read_some(uint8_t *p_out, size_t p_max) {
	if (sock < 0) return -1;
	for (;;) {
		ssize_t n = ::recv(sock, p_out, p_max, 0);
		if (n > 0) return n;
		if (n == 0) {
			at_end = true;
			return -1;
		}
		if (errno == EINTR) continue;
		if (errno == EAGAIN || errno == EWOULDBLOCK) return 0;
		at_end = true;
		return -1;
	}
}

bool TcpStream::put_data(const uint8_t *p_data, size_t p_size) {
	if (status != STATUS_CONNECTED) return false; // ERR_UNCONFIGURED: dropped, as in Godot
	if (p_size == 0) return true;
	if (pending_at == pending.size()) {
		pending.clear();
		pending_at = 0;
	}
	pending.append(reinterpret_cast<const char *>(p_data), p_size);
	return flush();
}

bool TcpStream::flush() {
	if (status != STATUS_CONNECTED) return false;
	while (pending_at < pending.size()) {
		ssize_t n = ::send(sock, pending.data() + pending_at, pending.size() - pending_at, SEND_FLAGS);
		if (n > 0) {
			pending_at += size_t(n);
			sent_total += uint64_t(n);
			continue;
		}
		if (n < 0 && errno == EINTR) continue;
		if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return true;
		disconnect_from_host();
		return false;
	}
	pending.clear();
	pending_at = 0;
	return true;
}

void TcpStream::disconnect_from_host() {
	if (sock >= 0) ::close(sock);
	sock = -1;
	status = STATUS_NONE;
	at_end = false;
	pending.clear();
	pending_at = 0;
}

// ---- WebSocketPeer (server side) ---------------------------------------------------------

WsPeer::~WsPeer() { close(-1); }

void WsPeer::accept_stream(int p_fd, bool p_no_delay) {
	tcp.accept_fd(p_fd);
	if (p_no_delay) tcp.set_no_delay(true);
	state = STATE_CONNECTING;
}

PackedByteArray WsPeer::get_packet() {
	if (packets.empty()) return PackedByteArray();
	PackedByteArray out = packets.front();
	packets.pop_front();
	return out;
}

void WsPeer::poll() {
	if (state == STATE_CLOSED) return;
	tcp.poll();
	if (state == STATE_CONNECTING) {
		if (!server_handshake()) {
			close(-1); // failed to handshake: the connection is dropped, no answer
			return;
		}
		if (state == STATE_CONNECTING) return;
	}
	if (state == STATE_OPEN || state == STATE_CLOSING) {
		if (tcp.get_status() != TcpStream::STATUS_CONNECTED) {
			close(-1);
			return;
		}
		receive();
		if (!tcp.flush()) {
			close(-1);
			return;
		}
		account_written();
		if (close_sent && (close_received || !read_enabled)) {
			// a clean close (both ways), or a protocol error that stopped reading
			close(-1);
			return;
		}
	}
}

bool WsPeer::server_handshake() {
	if (handshake_out.empty()) {
		// the request, up to the blank line (Godot reads it a byte at a time
		// into a buffer of WSL_MAX_HEADER_SIZE, 4096)
		uint8_t buffer[4096];
		for (;;) {
			int64_t n = tcp.read_some(buffer, sizeof(buffer));
			if (n == 0) break;
			if (n < 0) return false;
			header.append(reinterpret_cast<const char *>(buffer), size_t(n));
			if (header.find("\r\n\r\n") != std::string::npos) break;
			if (header.size() >= 4096) return false;
		}
		size_t end = header.find("\r\n\r\n");
		if (end == std::string::npos) return header.size() < 4096;
		if (end + 4 > 4096) return false;
		in = header.substr(end + 4); // frames sent right behind the request
		header.resize(end + 4);
		if (!parse_request()) return false;
		std::string key = std::string(headers_key) + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
		std::vector<uint8_t> digest = sha1(reinterpret_cast<const uint8_t *>(key.data()), key.size());
		PackedByteArray raw;
		raw.resize(int64_t(digest.size()));
		std::memcpy(raw.ptrw(), digest.data(), digest.size());
		std::string s = "HTTP/1.1 101 Switching Protocols\r\n";
		s += "Upgrade: websocket\r\n";
		s += "Connection: Upgrade\r\n";
		s += "Sec-WebSocket-Accept: " + Marshalls::get_singleton()->raw_to_base64(raw).bs_utf8() + "\r\n";
		if (!selected_protocol.is_empty()) s += "Sec-WebSocket-Protocol: " + selected_protocol.bs_utf8() + "\r\n";
		s += "\r\n";
		handshake_out = s;
		if (!tcp.put_data(reinterpret_cast<const uint8_t *>(s.data()), s.size())) return false;
	}
	if (!tcp.flush()) return false;
	if (tcp.wants_write()) return true; // the rest of the answer next time
	state = STATE_OPEN;
	return true;
}

bool WsPeer::parse_request() {
	String text = latin1(header.substr(0, header.size() - 4));
	PackedStringArray psa = text.split("\r\n");
	int64_t len = psa.size();
	if (len < 4) return false; // "Not enough response headers"
	PackedStringArray req = psa[0].split(" ", false);
	if (req.size() < 3) return false;
	if (req[0] != "GET" || req[2] != "HTTP/1.1") return false; // wrong method or HTTP version
	std::vector<std::pair<String, String>> headers;
	auto find = [&headers](const char *p_name) -> String * {
		for (auto &entry : headers) {
			if (entry.first == p_name) return &entry.second;
		}
		return nullptr;
	};
	for (int64_t i = 1; i < len; ++i) {
		PackedStringArray header_line = psa[i].split(":", false, 1);
		if (header_line.size() != 2) return false; // invalid header
		String name = header_line[0].to_lower();
		String value = header_line[1].strip_edges();
		String *known = find(name.bs_utf8().c_str());
		if (known) *known += "," + value;
		else headers.emplace_back(name, value);
	}
	String *host = find("host");
	requested_url = String("ws://") + (host ? *host : String()) + req[1];
	String *upgrade = find("upgrade");
	String *version = find("sec-websocket-version");
	String *key = find("sec-websocket-key");
	String *connection = find("connection");
	if (!upgrade || upgrade->to_lower() != "websocket") return false;
	if (!version || version->to_lower() != "13") return false;
	if (!key || !connection) return false;
	bool upgrade_found = false;
	PackedStringArray tokens = connection->split(",");
	for (int64_t i = 0; i < tokens.size(); ++i) {
		if (tokens[i].strip_edges().to_lower() == "upgrade") {
			upgrade_found = true;
			break;
		}
	}
	if (!upgrade_found) return false;
	headers_key = key->utf8().bs_std();
	String *protocols = find("sec-websocket-protocol");
	if (protocols) {
		PackedStringArray asked = protocols->split(",");
		for (int64_t i = 0; i < asked.size() && selected_protocol.is_empty(); ++i) {
			String proto = asked[i].strip_edges();
			for (const std::string &ours : supported_protocols) {
				if (proto == String::bs_from_utf8(ours)) {
					selected_protocol = proto;
					break;
				}
			}
		}
		if (selected_protocol.is_empty()) return false; // invalid protocol(s) requested
	} else if (!supported_protocols.empty()) {
		return false; // no protocol requested, but we need one
	}
	return true;
}

void WsPeer::receive() {
	if (read_enabled) {
		uint8_t buffer[65536];
		for (;;) {
			int64_t n = tcp.read_some(buffer, sizeof(buffer));
			if (n <= 0) break; // the end is seen at the next poll (StreamPeerTCP.poll)
			in.append(reinterpret_cast<const char *>(buffer), size_t(n));
		}
	}
	size_t at = 0;
	while (read_enabled && in.size() - at >= 2) {
		const uint8_t *p = reinterpret_cast<const uint8_t *>(in.data()) + at;
		size_t left = in.size() - at;
		bool fin = p[0] & 0x80;
		int rsv = p[0] & 0x70, opcode = p[0] & 0x0f;
		bool masked = p[1] & 0x80;
		uint64_t size = p[1] & 0x7f;
		size_t head = 2;
		if (size == 126) {
			if (left < 4) break;
			size = (uint64_t(p[2]) << 8) | p[3];
			head = 4;
		} else if (size == 127) {
			if (left < 10) break;
			size = 0;
			for (int i = 0; i < 8; ++i) size = (size << 8) | p[2 + i];
			head = 10;
			if (size >> 63) {
				protocol_error(1002);
				break;
			}
		}
		bool control = opcode & 8;
		if (rsv || !masked) {
			protocol_error(1002); // a client's frames are masked
			break;
		}
		if (control ? (opcode > 10 || !fin || size > 125) : (opcode > 2 || (opcode == 0) != (message_opcode >= 0))) {
			protocol_error(1002);
			break;
		}
		if (!control && uint64_t(message.size()) + size > uint64_t(inbound_buffer_size)) {
			protocol_error(1009); // message too big
			break;
		}
		if (left < head + 4 + size) break;
		const uint8_t *mask = p + head;
		std::string payload(size_t(size), '\0');
		for (size_t i = 0; i < size; ++i) payload[i] = char(p[head + 4 + i] ^ mask[i & 3]);
		at += head + 4 + size_t(size);
		if (opcode == 8) {
			int code = 0;
			std::string reason;
			if (payload.size() >= 2) {
				code = (uint8_t(payload[0]) << 8) | uint8_t(payload[1]);
				if (!close_code_valid(code)) {
					protocol_error(1002);
					break;
				}
				reason = payload.substr(2);
			}
			close_received = true;
			read_enabled = false;
			close_code = code ? code : 1005;
			close_reason = String::bs_from_utf8(reason);
			if (!close_sent) queue_close(code, reason); // the same code (and reason) back
		} else if (opcode == 9) {
			if (!close_sent) queue_frame(10, reinterpret_cast<const uint8_t *>(payload.data()), payload.size(), false);
		} else if (opcode == 10) {
			// a pong: nothing to do
		} else {
			if (opcode != 0) message_opcode = opcode;
			message += payload;
			if (fin) {
				PackedByteArray packet;
				packet.resize(int64_t(message.size()));
				if (!message.empty()) std::memcpy(packet.ptrw(), message.data(), message.size());
				packets.push_back(packet);
				message.clear();
				message_opcode = -1;
			}
		}
	}
	in.erase(0, at);
}

void WsPeer::queue_frame(int p_opcode, const uint8_t *p_data, size_t p_size, bool p_message) {
	std::string frame;
	frame += char(0x80 | p_opcode);
	if (p_size < 126) {
		frame += char(p_size);
	} else if (p_size < 65536) {
		frame += char(126);
		frame += char(p_size >> 8);
		frame += char(p_size & 255);
	} else {
		frame += char(127);
		for (int i = 7; i >= 0; --i) frame += char(uint64_t(p_size) >> (8 * i));
	}
	frame.append(reinterpret_cast<const char *>(p_data), p_size);
	if (p_message) {
		queued.emplace_back(tcp.bytes_sent() + tcp.pending_bytes() + frame.size(), p_size);
		queued_payload += p_size;
	}
	tcp.put_data(reinterpret_cast<const uint8_t *>(frame.data()), frame.size());
}

void WsPeer::queue_close(int p_code, const std::string &p_reason) {
	if (p_reason.size() > 123) return; // not a valid close (wslay refuses it)
	std::string payload;
	if (p_code != 0) {
		payload += char(p_code >> 8);
		payload += char(p_code & 255);
		payload += p_reason;
	}
	close_sent = true;
	queue_frame(8, reinterpret_cast<const uint8_t *>(payload.data()), payload.size(), false);
}

void WsPeer::protocol_error(int p_code) {
	read_enabled = false;
	if (!close_sent) queue_close(p_code, std::string());
}

void WsPeer::account_written() {
	uint64_t done = tcp.bytes_sent();
	while (!queued.empty() && queued.front().first <= done) {
		queued_payload -= queued.front().second;
		queued.pop_front();
	}
}

int WsPeer::send(const PackedByteArray &p_data) {
	if (state != STATE_OPEN) return FAILED;
	account_written();
	if (int64_t(queued.size()) >= max_queued_packets) return ERR_OUT_OF_MEMORY;
	if (outbound_buffer_size > 0 && int64_t(queued_payload) + p_data.size() > outbound_buffer_size) return ERR_OUT_OF_MEMORY;
	queue_frame(2, p_data.ptr(), size_t(p_data.size()), true);
	return OK;
}

void WsPeer::close(int p_code, const String &p_reason) {
	if (p_code < 0) state = STATE_CLOSED; // forced, immediate
	if (state == STATE_OPEN && !close_sent) {
		queue_close(p_code, p_reason.utf8().bs_std());
		tcp.flush();
		state = STATE_CLOSING;
	} else if (state == STATE_CONNECTING || state == STATE_CLOSED) {
		state = STATE_CLOSED;
		tcp.disconnect_from_host();
	}
	if (state == STATE_CLOSED) {
		in.clear();
		message.clear();
		queued.clear();
		queued_payload = 0;
	}
	packets.clear();
}

} // namespace bs::web
