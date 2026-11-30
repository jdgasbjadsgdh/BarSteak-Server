#pragma once

// The full-run worker (game/runtime/full_map_worker.py) in C++
// (research/docs/FULL_RUN_NATIVE_PORT.md). FullRunKernel answers the worker's
// five operations -- init_generation, generate_room, init, activate, step --
// with the replies the worker would give, for every run ported so far;
// NativeRunBridge (scripts/world/native_run_bridge.gd) hands it the commands
// the Python bridge would have sent. Each run is a fullrun::Run registered
// under its map id; `supports` says which are.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include <godot_cpp/variant/array.hpp>

#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>

namespace fullrun {

// Every kernel request runs under this lock, and so does anything else that
// reaches the kernels' shared state (the reference archives' cache:
// StarBreakProtocol::open; StarBreakServer's own native room). The kernels
// share process-wide state (Archive::open's cache and its JSON documents,
// motion_revision, retail_floors, the boss programs), so two never run at
// once (research/docs/NET_SMOOTHNESS.md: kernels on several threads at once
// gave different recipes). It lets one of them run on the kernel thread
// (FullRunKernel::request_json_async) beside the main thread.
std::mutex &kernel_mutex();
// Room locks (the standalone server, which plays rooms' frames on several
// threads; main session, 2026-11-22): each kernel's requests take its own
// lock instead of kernel_mutex. The state the kernels share is safe for it
// now: the archives and the boss programs keep their own locks,
// motion_revision, retail_floors, recorded_floors and generating_room are
// per thread, the lazy tables are made under std::call_once, plain_key's
// table is per thread. Off (the Godot build): kernel_mutex, as before. Set
// once, before the first kernel is made.
void set_room_locks(bool p_on);
bool room_locks();

class Worker;

// One run of one map, built by `init` or `init_generation` from its seed.
// Each method answers one worker operation, exactly as FullRunWorker does.
class Run {
public:
	virtual ~Run() = default;
	// Optional retail-client host access. Offline/Godot callers keep the
	// existing request/reply API; only StarBreakServer uses this seam.
	virtual Worker *retail_worker() { return nullptr; }
	// run_generation.descriptor + generated_roles
	virtual godot::Dictionary init_generation() = 0;
	// run_generation.generate_room
	virtual godot::Dictionary generate_room(const godot::String &role) = 0;
	// FullRunWorker.activate (the `init` op is a new Run, then this)
	virtual godot::Dictionary activate(const godot::String &role) = 0;
	// FullRunWorker.step
	virtual godot::Dictionary step(const godot::Dictionary &command) = 0;
	// The run's shared state from the rest of a run split over several room
	// hosts (the Cathedral's generators and clock: retail_game.gd room parts).
	// A run with nothing to share answers ok.
	virtual godot::Dictionary sync(const godot::Dictionary &command) {
		godot::Dictionary out;
		out["ok"] = true;
		out["op"] = "run_sync";
		return out;
	}
};

// tools/full_run_native_verify: the worker's wall clock (sc_run's firing-
// sequence timer on time.monotonic) held still, so a replay never depends on
// how long it takes (py_probe 'freeze_wall_clock')
extern bool wall_clock_frozen;
// while frozen, the clock's reading (seconds): the verify sets it to the Python
// worker's own elapsed time, which every sc_run reply's remaining_seconds gives
// (py_probe 'set_wall_clock')
extern double wall_clock_value;
// The game's own content beyond the reference worker, asked for by the
// init/init_generation command's `retail_floors` (NativeRunBridge sends it; the
// recorded worker transcripts never do, so they replay the reference
// unchanged). efb_run: the user's recorded retail floors join each floor's
// pool (research/docs/EFB_RETAIL_FLOORS.md). Read when a run is built.
extern thread_local bool retail_floors;
extern thread_local bool recorded_floors;

using RunFactory = std::function<std::unique_ptr<Run>(int64_t seed)>;

struct RegisteredRun {
	RunFactory factory;
	// every operation ported: the game may use it (supports). An incomplete
	// run answers tools/full_run_native_verify only.
	bool complete = false;
};

// Ported runs: each registers itself (FULLRUN_REGISTER) under its map id.
std::map<std::string, RegisteredRun> &registry();

struct Registrar {
	Registrar(const char *map_id, RunFactory factory, bool complete) { registry()[map_id] = { std::move(factory), complete }; }
};

#define FULLRUN_REGISTER(map_id, type, complete) \
	static ::fullrun::Registrar fullrun_registrar_##type(map_id, [](int64_t seed) { return std::unique_ptr<::fullrun::Run>(new type(seed)); }, complete);

godot::Dictionary failure(const godot::String &error);

} // namespace fullrun

class FullRunKernel : public godot::RefCounted {
	GDCLASS(FullRunKernel, godot::RefCounted)

public:
	// The run and what the kernel thread hands back. Shared with the kernel
	// thread's queued requests, so a kernel freed while one waits stays alive
	// until it is answered.
	struct Core {
		std::unique_ptr<fullrun::Run> run;
		godot::String map_id;
		std::mutex mutex; // replies, pending
		std::mutex run_lock; // its requests, with room locks on (fullrun::room_locks)
		std::condition_variable idle;
		std::deque<godot::Variant> replies;
		int64_t pending = 0;
		~Core();
	};

private:
	std::shared_ptr<Core> core = std::make_shared<Core>();
	static godot::Dictionary request_core(Core &core, const godot::Dictionary &command);
	static godot::Dictionary request_text_core(Core &core, const godot::String &text);
	// until this kernel's queued requests are answered (their replies wait in
	// poll_json), so a request made here keeps its place after them
	void wait_idle();

protected:
	static void _bind_methods();

public:
	// Is `map_id` (a run's map, e.g. "efb_run", any "@role" suffix ignored)
	// ported?
	static bool supports(const godot::String &map_id);
	// registered at all, finished or not (tools/full_run_native_verify)
	static bool registered(const godot::String &map_id);
	static godot::PackedStringArray ported();
	// One worker command; its reply. A run that is not ported, an unknown op,
	// or an op before `init`/`init_generation` answer {ok: false, error}.
	godot::Dictionary request(const godot::Dictionary &command);
	// One command as the worker reads it: JSON text (what ReferenceRunBridge
	// writes), parsed as Python's json.loads does -- ints stay ints.
	godot::Dictionary request_text(const godot::String &text);
	// request_text's reply in the shapes Godot's JSON gives it, as
	// NativeRunBridge needs: JSON.parse_string(JSON.stringify(reply, "",
	// false, true)), without writing and reading the whole reply as text.
	godot::Variant request_json(const godot::String &text);
	// that conversion of any value (tools: compared with Godot's own)
	static godot::Variant json_shape(const godot::Variant &value);
	// request_json on the kernel thread: queued in order behind this and
	// every other kernel's queued requests, its reply collected by poll_json.
	// The main thread goes on meanwhile (NativeRunBridge: a room's step).
	void request_json_async(const godot::String &text);
	// (the kernel thread's answer: request_text then json_shape, under the lock)
	static godot::Variant json_shape_reply(Core &core, const godot::String &text);
	// the replies of request_json_async answered so far, in order
	godot::Array poll_json();
	// request_json_async requests not answered yet
	int64_t pending();
	// The Python semantics the port is built on, for tools/py_semantics_verify:
	// "round" [x], "hypot" [x, y], "floordiv" / "mod" [a, b] (floats or
	// ints), "json" [text], "pb_encode" [archive, type, values] (base64),
	// "pb_decode" [archive, type, base64, raw_strings].
	static godot::Variant py_probe(const godot::String &op, const godot::Array &args);
};
