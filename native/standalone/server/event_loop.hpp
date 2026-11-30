#pragma once

// A single-threaded TCP reactor: kqueue on macOS/BSD, epoll on Linux.
// Non-blocking sockets, TCP_NODELAY, per-connection output buffers flushed
// when writable. The world loop calls poll() with the time left until its
// next fixed tick.
//
// One poll() does a bounded amount of reading and accepting: a connection
// that always has more to read, or an endless run of new ones, is left for
// the next poll() (readiness is level-triggered, so it is reported again).
// When accept() fails for lack of descriptors the listener is disarmed, not
// polled in a spin; it is armed again when a connection closes, or after
// ACCEPT_RETRY_MS. Waiting connections stay in the listen backlog meanwhile.

#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace bs::net {

class EventLoop {
public:
	EventLoop();
	~EventLoop();
	EventLoop(const EventLoop &) = delete;
	EventLoop &operator=(const EventLoop &) = delete;

	// bind "*" (or "") = all interfaces; port 0 = any free port
	bool listen(const std::string &p_bind, int p_port, std::string *r_error);
	int port() const { return bound_port; }

	std::function<void(int fd, const std::string &peer)> on_accept;
	std::function<void(int fd, const uint8_t *data, size_t size)> on_data;
	std::function<void(int fd)> on_closed;

	// queues bytes; false once the connection exceeds p_limit queued bytes
	bool send(int fd, const uint8_t *p_data, size_t p_size, size_t p_limit = 8u << 20);
	// closes after the queued output is written (or at once with p_flush=false)
	void close(int fd, bool p_flush = true);
	size_t queued(int fd) const;
	// waits up to p_timeout_ms for I/O and dispatches it
	void poll(int p_timeout_ms);
	size_t connections() const { return conns.size(); }

private:
	// per poll(): what one connection may read, and how many are accepted
	static constexpr size_t READ_BYTES_PER_POLL = 256 * 1024;
	static constexpr int READ_CALLS_PER_POLL = 16;
	static constexpr int ACCEPTS_PER_POLL = 64;
	static constexpr int ACCEPT_RETRY_MS = 100;
	struct Conn {
		std::vector<uint8_t> out;
		size_t out_at = 0;
		bool closing = false, want_write = false;
	};
	int poller = -1, listener = -1, bound_port = 0;
	bool accept_paused = false;
	std::chrono::steady_clock::time_point accept_retry_at{};
	std::unordered_map<int, Conn> conns;
	void watch(int fd, bool p_read, bool p_write);
	void unwatch(int fd);
	void pause_accepting();
	void resume_accepting();
	void accept_some();
	void read_some(int fd);
	void write_some(int fd);
	void drop(int fd);
};

} // namespace bs::net
