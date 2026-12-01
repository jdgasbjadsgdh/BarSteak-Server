// barsteak_server: the standalone (no-Godot) BarSteak server skeleton.
//
//   barsteak_server --path=<game dir> [--port=7777] [--bind=*] [--max-clients=20]
//                   [--map=eschaton] [--duration=<s>] [--world-hz=20]
//
// Accepts the same option spelling as server/starbreak_host.gd (a leading
// "--" separator, as after Godot's own arguments, is skipped; unknown options
// are reported and ignored). Prints STARBREAK_SERVER_READY <stats JSON> like
// the Godot host, then runs a fixed-tick loop around the event reactor.
//
// --world-hz (its old spelling --tick-hz; BARSTEAK_WORLD_HZ when neither is
// given): the world ticks a second, 20..60, 20 by default -- live StarBreak's
// 50 ms world frame (MEASURED, research/docs/NET_SMOOTHNESS.md) and the Godot
// server's (retail_game.gd _host_world_hz). 60 is the rate before 2026-11-29.
// Not below 20: the Graveyard AI thinks at most once a tick (egy_mobs.cpp,
// EgyFsm.THINK 50 ms), so a longer tick would drop thinks.

#include "session.hpp"

#include "../data/world_data.hpp"

#include <bs_compat/engine.hpp>
#include <fullrun_kernel.h>
#include <names.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <csignal>
#include <cerrno>
#include <cstdio>
#include <signal.h>
#include <thread>

using namespace godot;

namespace {
volatile std::sig_atomic_t stopping = 0;
void on_signal(int) { stopping = 1; }
double seconds_since(std::chrono::steady_clock::time_point t) {
	return std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
}
} // namespace

int main(int argc, char **argv) {
	// --parent-pid: end with the process that started this one (starbreak_host.gd
	// _process: StarBreakServer.process_exists once a second; web_bridge.gd's
	// private servers, room_hosts.gd's room hosts)
	int64_t parent_pid = 0;
	double status_every = 0.0; // --status-interval: a STARBREAK_SERVER_STATUS line every n seconds (starbreak_server.gd)
	auto started = std::chrono::steady_clock::now();
	bs::compat::set_cmdline(argc, argv);
	bs::server::Options options;
	// the world tick: BARSTEAK_WORLD_HZ (retail_game.gd's rollback variable:
	// 60 puts every room back at 60 Hz), then --world-hz / --tick-hz
	const auto world_hz_of = [](const char *v) { return std::clamp(std::atoi(v), 20, 60); };
	if (const char *env_hz = std::getenv("BARSTEAK_WORLD_HZ"); env_hz != nullptr && std::atoi(env_hz) > 0) options.world_hz = world_hz_of(env_hz);
	std::string game_dir = ".";
	for (int i = 1; i < argc; ++i) {
		std::string a = argv[i];
		if (a == "--" || a == "--headless") continue;
		if (a == "--no-persistence") { options.no_persistence = true; continue; }
		if (a == "--no-world-save") { options.world_save = false; continue; }
		if (a == "--captured-depository") { options.captured_depository = true; continue; }
		size_t eq = a.find('=');
		std::string key = a.substr(0, eq), value = eq == std::string::npos ? "" : a.substr(eq + 1);
		std::string option_error;
		const bool rights_option = key.rfind("--", 0) == 0 && standalone::HubRights::take_option(key.substr(2), value, options.rights, &option_error);
		if (!option_error.empty()) {
			std::fprintf(stderr, "barsteak_server: %s\n", option_error.c_str());
			return 1;
		}
		if (key == "--path") game_dir = value;
		else if (key == "--port") options.port = std::atoi(value.c_str());
		else if (key == "--bind") options.bind = value;
		else if (key == "--max-clients") options.max_clients = std::atoll(value.c_str());
		else if (key == "--map") options.map = value;
		else if (key == "--duration") options.duration = std::atof(value.c_str());
		else if (key == "--world-hz" || key == "--tick-hz") options.world_hz = world_hz_of(value.c_str());
		else if (key == "--seed") options.seed = std::atoll(value.c_str());
		else if (key == "--role") options.role = value;
		else if (key == "--profile") options.profile = value;
		else if (key == "--profiles") options.profiles = value;
		else if (key == "--travel-on-join") options.travel_on_join = value;
		else if (key == "--announce-file") options.announce_file = value;
		else if (key == "--status-interval") status_every = std::atof(value.c_str());
		else if (key == "--parent-pid") parent_pid = std::atoll(value.c_str());
		else if (!rights_option) std::fprintf(stderr, "barsteak_server: ignoring option %s (not ported yet)\n", key.c_str());
	}
	options.rights["max_clients"] = options.max_clients;
	bs::compat::set_project_dir(game_dir);
	Names::create(); // as register_types.cpp's module init, before any kernel runs
	// each kernel its own lock: the run rooms' frames run side by side (server/room_pool.hpp)
	fullrun::set_room_locks(true);
	std::signal(SIGINT, on_signal);
	std::signal(SIGTERM, on_signal);
	std::signal(SIGPIPE, SIG_IGN);

	uint64_t rss_boot = OS::get_singleton()->get_static_memory_usage();
	bs::server::Hub hub;
	std::string error;
	auto t_codec = std::chrono::steady_clock::now();
	if (!hub.start(options, &error)) {
		std::fprintf(stderr, "barsteak_server: %s\n", error.c_str());
		return 1;
	}
	double codec_s = seconds_since(t_codec);

	// The room's map pack (WorldData), as the Godot hub loads it at boot.
	auto t_room = std::chrono::steady_clock::now();
	bs::data::LoadTiming timing;
	size_t files = 0;
	for (const auto &file : bs::data::WorldData::files(String::bs_from_utf8(options.map))) {
		bs::data::WorldData::load(String::bs_from_utf8(options.map), String::bs_from_utf8(file), &timing);
		++files;
	}
	double room_s = seconds_since(t_room);

	bs::net::EventLoop loop;
	hub.attach(loop);
	if (!loop.listen(options.bind, options.port, &error)) {
		std::fprintf(stderr, "barsteak_server: %s\n", error.c_str());
		return 1;
	}
	uint64_t ticks = 0;
	UtilityFunctions::print("STARBREAK_SERVER_READY ", JSON::stringify(hub.stats(loop.port(), ticks)));
	UtilityFunctions::print(String("STANDALONE_STARTUP ") + JSON::stringify(Dictionary([&] {
		Dictionary d;
		d["startup_ms"] = seconds_since(started) * 1000.0;
		d["codec_catalogue_ms"] = codec_s * 1000.0;
		d["room_ms"] = room_s * 1000.0;
		d["room_files"] = int64_t(files);
		d["room_json_bytes"] = int64_t(timing.json_bytes);
		d["rss_before_load_bytes"] = int64_t(rss_boot);
		d["rss_ready_bytes"] = int64_t(OS::get_singleton()->get_static_memory_usage());
		d["peak_rss_bytes"] = int64_t(OS::get_singleton()->get_static_memory_peak_usage());
		return d;
	}())));

	// Fixed-tick world loop: I/O is serviced between ticks; a tick that falls
	// behind is run immediately (no catch-up burst beyond 5 ticks).
	using clock = std::chrono::steady_clock;
	const auto tick = std::chrono::duration_cast<clock::duration>(std::chrono::duration<double>(1.0 / options.world_hz));
	auto next = clock::now() + tick;
	auto stop_at = options.duration > 0 ? started + std::chrono::duration_cast<clock::duration>(std::chrono::duration<double>(options.duration)) : clock::time_point::max();
	// the tick's own cost (BARSTEAK_LOAD_LOG=<s>: a STANDALONE_LOAD line every
	// <s> seconds; the totals go out with STANDALONE_EXIT): mean, max, and
	// the ticks over their budget (1 / world-hz)
	const double budget_ms = 1000.0 / options.world_hz;
	UtilityFunctions::print("STANDALONE_WORLD_HZ ", int64_t(options.world_hz), " step_ms=", budget_ms);
	double load_sum = 0.0, load_max = 0.0, window_sum = 0.0, window_max = 0.0;
	uint64_t load_over = 0, window_ticks = 0, window_over = 0;
	const char *load_env = std::getenv("BARSTEAK_LOAD_LOG");
	const double load_every = load_env != nullptr ? std::max(1.0, std::atof(load_env)) : 0.0;
	auto load_at = clock::now();
	auto status_at = clock::now();
	// Test only: BARSTEAK_TICK_EXTRA_MS=<ms> adds that much to every tick, to
	// play a loaded server (the A1's 41 ms ticks, 2026-11-30) on a fast machine
	// (native/standalone/tools/lab_mid_motion_check.py --tick-extra-ms).
	const char *extra_env = std::getenv("BARSTEAK_TICK_EXTRA_MS");
	const auto tick_extra = std::chrono::microseconds(extra_env != nullptr ? int64_t(std::atof(extra_env) * 1000.0) : 0);
	// and BARSTEAK_TICK_SPIKE_MS=<ms> every BARSTEAK_TICK_SPIKE_EVERY=<n>th tick
	// on top (the occasional late tick: live's 158 ms max at 20 Hz)
	const char *spike_env = std::getenv("BARSTEAK_TICK_SPIKE_MS"), *spike_every_env = std::getenv("BARSTEAK_TICK_SPIKE_EVERY");
	const auto tick_spike = std::chrono::microseconds(spike_env != nullptr ? int64_t(std::atof(spike_env) * 1000.0) : 0);
	const uint64_t spike_every = spike_every_env != nullptr ? uint64_t(std::max(0, std::atoi(spike_every_env))) : 0;
	auto parent_at = clock::now();
	while (!stopping && clock::now() < stop_at) {
		if (parent_pid > 0 && seconds_since(parent_at) >= 1.0) {
			parent_at = clock::now();
			// StarBreakServer::process_exists (POSIX): kill(pid, 0), EPERM alive
			if (parent_pid > INT32_MAX || !(kill(pid_t(parent_pid), 0) == 0 || errno == EPERM)) {
				UtilityFunctions::print("STANDALONE_PARENT_GONE ", parent_pid);
				break;
			}
		}
		auto wait = std::chrono::ceil<std::chrono::milliseconds>(next - clock::now()).count();
		loop.poll(int(std::max<int64_t>(0, wait)));
		hub.sweep_closed();
		int caught_up = 0;
		while (clock::now() >= next && caught_up++ < 5) {
			++ticks;
			const auto tick_started = clock::now();
			hub.tick();
			hub.sweep_closed();
			if (tick_extra.count() > 0) std::this_thread::sleep_for(tick_extra);
			if (tick_spike.count() > 0 && spike_every > 0 && ticks % spike_every == 0) std::this_thread::sleep_for(tick_spike);
			const double ms = std::chrono::duration<double, std::milli>(clock::now() - tick_started).count();
			load_sum += ms;
			window_sum += ms;
			load_max = std::max(load_max, ms);
			window_max = std::max(window_max, ms);
			++window_ticks;
			if (ms > budget_ms) {
				++load_over;
				++window_over;
			}
			Engine::get_singleton()->physics_frames = ticks;
			next += tick;
		}
		if (caught_up > 5) next = clock::now() + tick;
		if (status_every > 0 && seconds_since(status_at) >= status_every) {
			status_at = clock::now();
			UtilityFunctions::print("STARBREAK_SERVER_STATUS ", JSON::stringify(hub.stats(loop.port(), ticks)));
		}
		if (load_every > 0 && seconds_since(load_at) >= load_every) {
			load_at = clock::now();
			UtilityFunctions::print("STANDALONE_LOAD ticks=", int64_t(window_ticks), " mean_ms=", window_ticks ? window_sum / window_ticks : 0.0,
					" max_ms=", window_max, " over=", int64_t(window_over), " clients=", hub.stats(loop.port(), ticks).get("clients", Array()).operator Array().size(),
					" rss=", int64_t(OS::get_singleton()->get_static_memory_usage()), " ", hub.take_phase_times());
			window_sum = window_max = 0.0;
			window_ticks = window_over = 0;
		}
	}
	hub.shutdown();
	UtilityFunctions::print("STANDALONE_TICKS ticks=", int64_t(ticks), " mean_ms=", ticks ? load_sum / double(ticks) : 0.0, " max_ms=", load_max,
			" over_budget=", int64_t(load_over), " budget_ms=", budget_ms);
	UtilityFunctions::print("STANDALONE_EXIT ", JSON::stringify(hub.stats(loop.port(), ticks)), " rss=",
			int64_t(OS::get_singleton()->get_static_memory_usage()), " peak=", int64_t(OS::get_singleton()->get_static_memory_peak_usage()));
	return 0;
}
