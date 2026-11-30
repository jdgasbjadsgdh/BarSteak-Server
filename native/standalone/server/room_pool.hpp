#pragma once
// The run rooms' frames on several threads (main session, 2026-11-22). Godot
// spreads missions over room-host processes (game/server/room_hosts.gd, up to
// 8); the standalone plays each run instance's rooms as one task of a pool,
// the instances side by side. Rooms of one instance share their RetailRun
// (one kernel, its state), so they stay in one task. The kernels each take
// their own lock (fullrun::set_room_locks), and their shared state is safe
// for it (fullrun_kernel.h). Everything else -- the sessions, the codec, the
// sockets, the notes and publications -- stays on the main thread.
//
// BARSTEAK_ROOM_THREADS=<n>: the pool's threads (0: every room on the main
// thread, as before); default half the hardware threads, at most 8.
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace bs::server {

class RoomPool {
public:
	explicit RoomPool(int p_threads) {
		for (int i = 0; i < p_threads; ++i) threads.emplace_back([this] { work(); });
	}
	~RoomPool() {
		{
			std::lock_guard<std::mutex> lock(mutex);
			stopping = true;
		}
		wake.notify_all();
		for (std::thread &t : threads) t.join();
	}
	RoomPool(const RoomPool &) = delete;
	RoomPool &operator=(const RoomPool &) = delete;

	int size() const { return int(threads.size()); }

	// runs every task, the calling thread taking its share; returns once all
	// are done
	void run(std::vector<std::function<void()>> &p_tasks) {
		if (threads.empty() || p_tasks.size() < 2) {
			for (auto &task : p_tasks) task();
			return;
		}
		{
			std::lock_guard<std::mutex> lock(mutex);
			tasks = &p_tasks;
			next = 0;
			left = p_tasks.size();
			++generation;
		}
		wake.notify_all();
		take_share();
		std::unique_lock<std::mutex> lock(mutex);
		done.wait(lock, [this] { return left == 0; });
		tasks = nullptr;
	}

private:
	std::vector<std::thread> threads;
	std::mutex mutex;
	std::condition_variable wake, done;
	std::vector<std::function<void()>> *tasks = nullptr;
	size_t next = 0, left = 0;
	uint64_t generation = 0;
	bool stopping = false;

	void take_share() {
		for (;;) {
			std::function<void()> *task = nullptr;
			{
				std::lock_guard<std::mutex> lock(mutex);
				if (tasks == nullptr || next >= tasks->size()) return;
				task = &(*tasks)[next++];
			}
			(*task)();
			bool last = false;
			{
				std::lock_guard<std::mutex> lock(mutex);
				last = --left == 0;
			}
			if (last) done.notify_all();
		}
	}

	void work() {
		uint64_t seen = 0;
		for (;;) {
			{
				std::unique_lock<std::mutex> lock(mutex);
				wake.wait(lock, [&] { return stopping || generation != seen; });
				if (stopping) return;
				seen = generation;
			}
			take_share();
		}
	}
};

} // namespace bs::server
