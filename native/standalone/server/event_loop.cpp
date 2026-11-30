#include "event_loop.hpp"

#include <algorithm>
#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#if defined(__APPLE__) || defined(__FreeBSD__)
#define BS_KQUEUE 1
#include <sys/event.h>
#else
#define BS_EPOLL 1
#include <sys/epoll.h>
#endif

namespace bs::net {

namespace {
void nonblocking(int fd) { fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK); }
} // namespace

EventLoop::EventLoop() {
#if BS_KQUEUE
	poller = kqueue();
#else
	poller = epoll_create1(EPOLL_CLOEXEC);
#endif
}

EventLoop::~EventLoop() {
	for (auto &c : conns) ::close(c.first);
	if (listener >= 0) ::close(listener);
	if (poller >= 0) ::close(poller);
}

void EventLoop::watch(int fd, bool p_read, bool p_write) {
#if BS_KQUEUE
	struct kevent changes[2];
	EV_SET(&changes[0], fd, EVFILT_READ, p_read ? EV_ADD | EV_ENABLE : EV_ADD | EV_DISABLE, 0, 0, nullptr);
	EV_SET(&changes[1], fd, EVFILT_WRITE, p_write ? EV_ADD | EV_ENABLE : EV_ADD | EV_DISABLE, 0, 0, nullptr);
	kevent(poller, changes, 2, nullptr, 0, nullptr);
#else
	epoll_event ev{};
	ev.events = (p_read ? EPOLLIN : 0) | (p_write ? EPOLLOUT : 0) | EPOLLRDHUP;
	ev.data.fd = fd;
	if (epoll_ctl(poller, EPOLL_CTL_MOD, fd, &ev) != 0) epoll_ctl(poller, EPOLL_CTL_ADD, fd, &ev);
#endif
}

void EventLoop::unwatch(int fd) {
#if BS_KQUEUE
	struct kevent changes[2];
	EV_SET(&changes[0], fd, EVFILT_READ, EV_DELETE, 0, 0, nullptr);
	EV_SET(&changes[1], fd, EVFILT_WRITE, EV_DELETE, 0, 0, nullptr);
	kevent(poller, changes, 2, nullptr, 0, nullptr);
#else
	epoll_ctl(poller, EPOLL_CTL_DEL, fd, nullptr);
#endif
}

bool EventLoop::listen(const std::string &p_bind, int p_port, std::string *r_error) {
	if (poller < 0) {
		if (r_error) *r_error = "Could not create the event poller";
		return false;
	}
	listener = ::socket(AF_INET, SOCK_STREAM, 0);
	int one = 1;
	setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
	sockaddr_in addr{};
	addr.sin_family = AF_INET;
	addr.sin_port = htons(uint16_t(p_port));
	addr.sin_addr.s_addr = htonl(INADDR_ANY);
	if (!p_bind.empty() && p_bind != "*" && inet_pton(AF_INET, p_bind.c_str(), &addr.sin_addr) != 1) {
		if (r_error) *r_error = "Invalid bind address " + p_bind;
		return false;
	}
	if (::bind(listener, reinterpret_cast<sockaddr *>(&addr), sizeof addr) != 0 || ::listen(listener, 64) != 0) {
		if (r_error) *r_error = std::string("Could not listen: ") + std::strerror(errno);
		return false;
	}
	socklen_t len = sizeof addr;
	getsockname(listener, reinterpret_cast<sockaddr *>(&addr), &len);
	bound_port = ntohs(addr.sin_port);
	nonblocking(listener);
	watch(listener, true, false);
	return true;
}

bool EventLoop::send(int fd, const uint8_t *p_data, size_t p_size, size_t p_limit) {
	auto found = conns.find(fd);
	if (found == conns.end() || found->second.closing) return false;
	Conn &c = found->second;
	if (c.out.size() - c.out_at + p_size > p_limit) return false;
	c.out.insert(c.out.end(), p_data, p_data + p_size);
	write_some(fd);
	return true;
}

size_t EventLoop::queued(int fd) const {
	auto found = conns.find(fd);
	return found == conns.end() ? 0 : found->second.out.size() - found->second.out_at;
}

void EventLoop::close(int fd, bool p_flush) {
	auto found = conns.find(fd);
	if (found == conns.end()) return;
	found->second.closing = true;
	if (!p_flush || found->second.out_at == found->second.out.size()) drop(fd);
}

void EventLoop::drop(int fd) {
	if (!conns.erase(fd)) return;
	unwatch(fd);
	::close(fd);
	resume_accepting(); // a descriptor is free again
	if (on_closed) on_closed(fd);
}

void EventLoop::pause_accepting() {
	accept_paused = true;
	accept_retry_at = std::chrono::steady_clock::now() + std::chrono::milliseconds(ACCEPT_RETRY_MS);
	watch(listener, false, false);
}

void EventLoop::resume_accepting() {
	if (!accept_paused) return;
	accept_paused = false;
	watch(listener, true, false);
}

void EventLoop::accept_some() {
	for (int i = 0; i < ACCEPTS_PER_POLL; ++i) {
		sockaddr_in peer{};
		socklen_t len = sizeof peer;
		int fd = ::accept(listener, reinterpret_cast<sockaddr *>(&peer), &len);
		if (fd < 0) {
			if (errno == EAGAIN || errno == EWOULDBLOCK) return; // none waiting
			if (errno == EINTR || errno == ECONNABORTED || errno == EPROTO) continue; // that one only
			// EMFILE, ENFILE, ENOBUFS, ENOMEM...: the connection is still
			// waiting, so an armed listener would end every poll() at once
			pause_accepting();
			return;
		}
		nonblocking(fd);
		int one = 1;
		setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
#ifdef SO_NOSIGPIPE
		setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
		conns.emplace(fd, Conn());
		watch(fd, true, false);
		char text[INET_ADDRSTRLEN] = {};
		inet_ntop(AF_INET, &peer.sin_addr, text, sizeof text);
		if (on_accept) on_accept(fd, text);
	}
}

void EventLoop::read_some(int fd) {
	uint8_t buffer[64 * 1024];
	size_t left = READ_BYTES_PER_POLL;
	for (int calls = 0; calls < READ_CALLS_PER_POLL && left > 0 && conns.count(fd); ++calls) {
		ssize_t n = ::recv(fd, buffer, std::min(sizeof buffer, left), 0);
		if (n > 0) {
			left -= size_t(n);
			if (on_data) on_data(fd, buffer, size_t(n));
			continue;
		}
		if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return;
		drop(fd); // EOF or error
		return;
	}
}

void EventLoop::write_some(int fd) {
	auto found = conns.find(fd);
	if (found == conns.end()) return;
	Conn &c = found->second;
	while (c.out_at < c.out.size()) {
#ifdef MSG_NOSIGNAL
		ssize_t n = ::send(fd, c.out.data() + c.out_at, c.out.size() - c.out_at, MSG_NOSIGNAL);
#else
		ssize_t n = ::send(fd, c.out.data() + c.out_at, c.out.size() - c.out_at, 0);
#endif
		if (n > 0) {
			c.out_at += size_t(n);
			continue;
		}
		if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) break;
		drop(fd);
		return;
	}
	if (c.out_at == c.out.size()) {
		c.out.clear();
		c.out_at = 0;
		if (c.closing) {
			drop(fd);
			return;
		}
	} else if (c.out_at > (1u << 20)) {
		c.out.erase(c.out.begin(), c.out.begin() + int64_t(c.out_at));
		c.out_at = 0;
	}
	bool want = c.out_at < c.out.size();
	if (want != c.want_write) {
		c.want_write = want;
		watch(fd, true, want);
	}
}

void EventLoop::poll(int p_timeout_ms) {
	if (p_timeout_ms < 0) p_timeout_ms = 0;
	if (accept_paused) {
		const auto wait = std::chrono::ceil<std::chrono::milliseconds>(accept_retry_at - std::chrono::steady_clock::now()).count();
		if (wait <= 0) resume_accepting();
		else p_timeout_ms = std::min(p_timeout_ms, int(wait)); // or the retry would wait for the caller
	}
#if BS_KQUEUE
	struct kevent events[64];
	timespec timeout{ p_timeout_ms / 1000, long(p_timeout_ms % 1000) * 1000000L };
	int n = kevent(poller, nullptr, 0, events, 64, &timeout);
	for (int i = 0; i < n; ++i) {
		int fd = int(events[i].ident);
		if (fd == listener) accept_some();
		else if (events[i].filter == EVFILT_READ) {
			read_some(fd);
		} else if (events[i].filter == EVFILT_WRITE) write_some(fd);
	}
#else
	epoll_event events[64];
	int n = epoll_wait(poller, events, 64, p_timeout_ms);
	for (int i = 0; i < n; ++i) {
		int fd = events[i].data.fd;
		if (fd == listener) {
			accept_some();
			continue;
		}
		if (events[i].events & (EPOLLIN | EPOLLRDHUP | EPOLLHUP | EPOLLERR)) read_some(fd);
		if (conns.count(fd) && (events[i].events & EPOLLOUT)) write_some(fd);
	}
#endif
}

} // namespace bs::net
