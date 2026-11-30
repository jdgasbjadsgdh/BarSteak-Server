#include "fullrun_kernel.h"
#include <atomic>
#include "fullrun_pb.h"
#include "fullrun_py.h"
#include "fullrun_pylit.h"
#include "fullrun_snapshot.h"
#include "fullrun_wire.h"

#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include <cstring>
#include <algorithm>
#include <thread>

using namespace godot;

namespace fullrun {

std::map<std::string, RegisteredRun> &registry() {
	static std::map<std::string, RegisteredRun> runs;
	return runs;
}

namespace {
std::atomic<bool> room_locks_on{ false };
}
void set_room_locks(bool p_on) { room_locks_on.store(p_on); }
bool room_locks() { return room_locks_on.load(std::memory_order_relaxed); }

std::mutex &kernel_mutex() {
	static std::mutex *lock = new std::mutex(); // never destroyed: the kernel thread may outlive statics
	return *lock;
}

Dictionary failure(const String &error) {
	Dictionary out;
	out["ok"] = false;
	out["error"] = error;
	return out;
}

} // namespace fullrun

namespace {

// Requests made on the main thread go before the kernel thread's next queued
// one. A plain mutex let the kernel thread take it again job after job, so a
// room's build (its recipes, the AI's init) waited out the whole queue
// (MEASURED 2026-11-17: a Cathedral host's prebuild with its 30 activations
// queued). Now the main thread waits at most for the job already running.
struct KernelGate {
	std::mutex mutex;
	std::condition_variable clear;
	int waiting = 0;
};
KernelGate &gate() {
	static KernelGate *g = new KernelGate(); // never destroyed (the kernel thread uses it)
	return *g;
}
class MainLock {
	// with room locks on (fullrun::room_locks), a request takes only its own
	// kernel's lock
	std::mutex *own = nullptr;

public:
	explicit MainLock(FullRunKernel::Core *p_core = nullptr) {
		if (p_core != nullptr && fullrun::room_locks()) {
			own = &p_core->run_lock;
			own->lock();
			return;
		}
		{
			std::lock_guard<std::mutex> lock(gate().mutex);
			gate().waiting += 1;
		}
		fullrun::kernel_mutex().lock();
	}
	~MainLock() {
		if (own != nullptr) {
			own->unlock();
			return;
		}
		fullrun::kernel_mutex().unlock();
		{
			std::lock_guard<std::mutex> lock(gate().mutex);
			gate().waiting -= 1;
		}
		gate().clear.notify_all();
	}
	MainLock(const MainLock &) = delete;
	MainLock &operator=(const MainLock &) = delete;
};

std::string base_map(const String &map_id) {
	CharString s = map_id.get_slice("@", 0).utf8();
	return std::string(s.get_data(), (size_t)s.length());
}

} // namespace

void FullRunKernel::_bind_methods() {
	ClassDB::bind_static_method("FullRunKernel", D_METHOD("supports", "map_id"), &FullRunKernel::supports);
	ClassDB::bind_static_method("FullRunKernel", D_METHOD("ported"), &FullRunKernel::ported);
	ClassDB::bind_static_method("FullRunKernel", D_METHOD("registered", "map_id"), &FullRunKernel::registered);
	ClassDB::bind_method(D_METHOD("request", "command"), &FullRunKernel::request);
	ClassDB::bind_method(D_METHOD("request_text", "text"), &FullRunKernel::request_text);
	ClassDB::bind_method(D_METHOD("request_json", "text"), &FullRunKernel::request_json);
	ClassDB::bind_static_method("FullRunKernel", D_METHOD("json_shape", "value"), &FullRunKernel::json_shape);
	ClassDB::bind_method(D_METHOD("request_json_async", "text"), &FullRunKernel::request_json_async);
	ClassDB::bind_method(D_METHOD("poll_json"), &FullRunKernel::poll_json);
	ClassDB::bind_method(D_METHOD("pending"), &FullRunKernel::pending);
	ClassDB::bind_static_method("FullRunKernel", D_METHOD("py_probe", "op", "args"), &FullRunKernel::py_probe);
}

bool FullRunKernel::supports(const String &map_id) {
	auto found = fullrun::registry().find(base_map(map_id));
	return found != fullrun::registry().end() && found->second.complete;
}

bool FullRunKernel::registered(const String &map_id) {
	return fullrun::registry().count(base_map(map_id)) > 0;
}

PackedStringArray FullRunKernel::ported() {
	PackedStringArray out;
	for (const auto &entry : fullrun::registry()) {
		out.push_back(String::utf8(entry.first.c_str()));
	}
	return out;
}

namespace fullrun {
bool wall_clock_frozen = false;
double wall_clock_value = 0.0;
// set around a run's factory in init and read by its constructors, within
// one request: per thread, so rooms' kernels on several threads at once never
// build each other's recipes (main session, 2026-11-22)
thread_local bool retail_floors = false;
thread_local bool recorded_floors = false;
}

Variant FullRunKernel::py_probe(const String &op, const Array &args) {
	MainLock locked;
	if (op == "set_wall_clock") {
		fullrun::wall_clock_value = args.is_empty() ? 0.0 : (double)args[0];
		return fullrun::wall_clock_value;
	}
	if (op == "freeze_wall_clock") {
		fullrun::wall_clock_frozen = args.is_empty() || (bool)args[0];
		return fullrun::wall_clock_frozen;
	}
	namespace py = fullrun::py;
	if (op == "round") {
		return py::round((double)args[0]);
	}
	if (op == "py_literals") {
		// a module's literal assignments, as the ports read params.py files
		std::shared_ptr<fullrun::Archive> archive = fullrun::Archive::open(fullrun::py::utf8(args[0]));
		PackedByteArray text = archive->read(fullrun::py::utf8(args[1]));
		return fullrun::py_literals(std::string((const char *)text.ptr(), (size_t)text.size()));
	}
	if (op == "hypot") {
		return py::hypot((double)args[0], (double)args[1]);
	}
	bool ints = args.size() == 2 && args[0].get_type() == Variant::INT && args[1].get_type() == Variant::INT;
	if (op == "floordiv") {
		return ints ? Variant(py::floordiv((int64_t)args[0], (int64_t)args[1])) : Variant(py::floordiv((double)args[0], (double)args[1]));
	}
	if (op == "mod") {
		return ints ? Variant(py::mod((int64_t)args[0], (int64_t)args[1])) : Variant(py::mod((double)args[0], (double)args[1]));
	}
	if (op == "pb_encode" || op == "pb_decode") {
		auto archive = fullrun::Archive::open(py::utf8(args[0]));
		auto layouts = fullrun::Layouts::load(*archive);
		std::string error;
		if (op == "pb_encode") {
			PackedByteArray bytes = layouts->encode(py::utf8(args[1]), args[2], &error);
			return error.empty() ? Variant(py::b64encode(bytes.ptr(), (size_t)bytes.size())) : Variant(String("error: ") + py::str(error));
		}
		std::vector<uint8_t> raw = py::b64decode(args[2]);
		PackedByteArray bytes;
		bytes.resize((int64_t)raw.size());
		if (!raw.empty()) {
			memcpy(bytes.ptrw(), raw.data(), raw.size());
		}
		Dictionary d = layouts->decode(py::utf8(args[1]), bytes, (bool)args[3], &error);
		return error.empty() ? Variant(d) : Variant(String("error: ") + py::str(error));
	}
	if (op == "snapshot_replay") {
		// [archive, document, steps]: a WorldSnapshot built from the document,
		// each step's "apply" applied; at each "check", [document(2), time]
		auto archive = fullrun::Archive::open(py::utf8(args[0]));
		auto layouts = fullrun::Layouts::load(*archive);
		fullrun::WorldSnapshot snapshot(layouts, args[1]);
		Array steps = args[2];
		Array results;
		for (int64_t i = 0; i < steps.size(); i++) {
			Dictionary step = steps[i];
			if (step.has("apply")) {
				snapshot.apply(step["apply"]);
			} else if (step.has("set")) {
				// run_common.session.change's direct write
				Array set = step["set"];
				fullrun::WorldSnapshot::Object *obj = snapshot.objects.find({ (int64_t)set[0], (int64_t)set[1] });
				if (obj != nullptr) {
					obj->props[set[2]] = set[3];
				}
			} else if (step.has("check") || step.has("error")) {
				Dictionary doc = snapshot.document(2);
				Array row;
				if (!snapshot.error.empty()) {
					row.push_back(String("error: ") + py::str(snapshot.error));
				} else {
					row.push_back(doc);
				}
				row.push_back(snapshot.time);
				results.push_back(row);
			}
		}
		return results;
	}
	if (op == "delta_events") {
		// [archive, base64 Delta]: Transport._send_raw's events for it
		auto archive = fullrun::Archive::open(py::utf8(args[0]));
		auto layouts = fullrun::Layouts::load(*archive);
		std::vector<uint8_t> raw = py::b64decode(args[1]);
		PackedByteArray bytes;
		bytes.resize((int64_t)raw.size());
		if (!raw.empty()) {
			memcpy(bytes.ptrw(), raw.data(), raw.size());
		}
		std::string error;
		Dictionary message = fullrun::decode_delta(*layouts, bytes, &error);
		Array events = fullrun::delta_events(*layouts, message, &error);
		return error.empty() ? Variant(events) : Variant(String("error: ") + py::str(error));
	}
	if (op == "dumps_sha") {
		// [archive, path, sort_keys]: sha256 of json.dumps(json.load(file), sort_keys, (',', ':'))
		auto archive = fullrun::Archive::open(py::utf8(args[0]));
		const Variant &value = archive->json(py::utf8(args[1]));
		return py::str(py::sha256_hex(py::json_dumps(value, (bool)args[2], true)));
	}
	if (op == "json") {
		std::string text = py::utf8((String)args[0]);
		std::string error;
		Variant v = py::json_loads(text.data(), text.size(), &error);
		return error.empty() ? v : Variant(String("error: ") + py::str(error));
	}
	return Variant();
}

Dictionary FullRunKernel::request_text_core(Core &core, const String &text) {
	std::string raw = fullrun::py::utf8(text);
	std::string error;
	Variant command = fullrun::py::json_loads(raw.data(), raw.size(), &error);
	if (!error.empty() || command.get_type() != Variant::DICTIONARY) {
		return fullrun::failure("JSONDecodeError: " + fullrun::py::str(error));
	}
	return request_core(core, command);
}

Dictionary FullRunKernel::request_text(const String &text) {
	wait_idle();
	MainLock locked(core.get());
	return request_text_core(*core, text);
}

namespace {

// JSON.parse_string(JSON.stringify(value, "", false, true)) without the text
// for everything whose round trip is plain: null, bools, strings without
// control characters (written and read back unchanged), String keys, arrays
// and dictionaries (fresh, untyped, same order), and ints up to 2^31
// (written as digits, read back as that exact float). Floats, and larger
// ints, still go through Godot's own JSON, all of a reply's in one array, so
// each is rounded exactly as before. Anything else (another type or key, a
// control character): false, and the caller converts the whole value the old
// way. MEASURED 2026-11-11 (SC lag session): the text round trip was
// 0.17-0.28 ms of every kernel step of a Cathedral room, 60 a second each.
struct JsonSlot {
	Variant container;
	Variant key; // a Dictionary's key, or an Array's index
};

bool plain_string(const String &s) {
	const char32_t *p = s.ptr();
	for (int64_t i = 0, n = s.length(); i < n; i++) {
		if (p[i] < 0x20) {
			return false;
		}
	}
	return true;
}

bool json_shape_into(const Variant &value, Variant &out, Array &deferred, std::vector<JsonSlot> &slots, const Variant &container,
		const Variant &key, int depth) {
	if (depth > 512) {
		return false;
	}
	switch (value.get_type()) {
		case Variant::NIL:
		case Variant::BOOL:
			out = value;
			return true;
		case Variant::INT: {
			int64_t i = value;
			if (i >= -2147483648LL && i <= 2147483647LL) {
				out = (double)i;
				return true;
			}
			deferred.push_back(value);
			slots.push_back({ container, key });
			out = Variant();
			return true;
		}
		case Variant::FLOAT:
			deferred.push_back(value);
			slots.push_back({ container, key });
			out = Variant();
			return true;
		case Variant::STRING:
		case Variant::STRING_NAME: {
			String s = value;
			if (!plain_string(s)) {
				return false;
			}
			out = s;
			return true;
		}
		case Variant::ARRAY: {
			Array in = value;
			Array result;
			result.resize(in.size());
			for (int64_t i = 0; i < in.size(); i++) {
				Variant item;
				if (!json_shape_into(in[i], item, deferred, slots, result, i, depth + 1)) {
					return false;
				}
				result[i] = item;
			}
			out = result;
			return true;
		}
		case Variant::DICTIONARY: {
			Dictionary in = value;
			Dictionary result;
			Array keys = in.keys();
			for (int64_t i = 0; i < keys.size(); i++) {
				const Variant &k = keys[i];
				if (k.get_type() != Variant::STRING || !plain_string(k)) {
					return false;
				}
				Variant item;
				if (!json_shape_into(in[k], item, deferred, slots, result, k, depth + 1)) {
					return false;
				}
				result[k] = item;
			}
			out = result;
			return true;
		}
		default:
			return false;
	}
}

Variant json_round_trip(const Variant &value) {
	return JSON::parse_string(JSON::stringify(value, "", false, true));
}

} // namespace

Variant FullRunKernel::json_shape(const Variant &value) {
	Variant out;
	Array deferred;
	std::vector<JsonSlot> slots;
	if (!json_shape_into(value, out, deferred, slots, Variant(), Variant(), 0)) {
		return json_round_trip(value);
	}
	if (slots.empty()) {
		return out;
	}
	Variant numbers = json_round_trip(deferred);
	if (numbers.get_type() != Variant::ARRAY || ((Array)numbers).size() != deferred.size()) {
		return json_round_trip(value); // a NaN or infinity: Godot's own answer
	}
	Array parsed = numbers;
	for (size_t i = 0; i < slots.size(); i++) {
		const JsonSlot &slot = slots[i];
		if (slot.container.get_type() == Variant::NIL) {
			return parsed[(int64_t)i]; // the value itself was the number
		}
		if (slot.container.get_type() == Variant::ARRAY) {
			Array a = slot.container;
			a[(int64_t)slot.key] = parsed[(int64_t)i];
		} else {
			Dictionary d = slot.container;
			d[slot.key] = parsed[(int64_t)i];
		}
	}
	return out;
}

Variant FullRunKernel::request_json(const String &text) {
	wait_idle();
	// the reply's shapes are made under the lock too: a reply can hold
	// containers the kernels keep (an archive's cached documents; read-only,
	// so with room locks its own kernel's lock is enough)
	MainLock locked(core.get());
	return json_shape(request_text_core(*core, text));
}

// ---------------------------------------------------------------- kernel thread

// One thread for every kernel of the process, answering queued requests in
// order, each under kernel_mutex. MEASURED 2026-11-17 (ESC run, 8 players
// over 6 rooms, 20 Hz kernel steps): the kernel was ~20 % of a room host's
// main thread, which one core no longer carried; its steps now run beside
// the main thread's own work. BARSTEAK_KERNEL_THREAD=0 (NativeRunBridge):
// every request on the caller's thread, as before.
namespace {
struct KernelJob {
	std::shared_ptr<FullRunKernel::Core> core;
	String text;
};
class KernelThread {
	std::mutex mutex;
	std::condition_variable wake;
	std::deque<KernelJob> jobs;
	bool started = false;

	void run() {
		for (;;) {
			KernelJob job;
			{
				std::unique_lock<std::mutex> lock(mutex);
				wake.wait(lock, [this] { return !jobs.empty(); });
				job = std::move(jobs.front());
				jobs.pop_front();
			}
			Variant reply = answer(job);
			{
				std::lock_guard<std::mutex> lock(job.core->mutex);
				job.core->replies.push_back(reply);
				job.core->pending -= 1;
			}
			job.core->idle.notify_all();
			// a core whose kernel is gone goes here, outside kernel_mutex
			// (Core's destructor takes it)
			job.core.reset();
			job.text = String();
		}
	}
	static Variant answer(KernelJob &job);

public:
	static KernelThread &get() {
		static KernelThread *thread = new KernelThread(); // never destroyed (a detached thread uses it)
		return *thread;
	}
	void push(KernelJob job) {
		{
			std::lock_guard<std::mutex> lock(mutex);
			if (!started) {
				started = true;
				std::thread([this] { run(); }).detach();
			}
			jobs.push_back(std::move(job));
		}
		wake.notify_one();
	}
};
} // namespace

Variant KernelThread::answer(KernelJob &job) {
	{
		std::unique_lock<std::mutex> lock(gate().mutex);
		gate().clear.wait(lock, [] { return gate().waiting == 0; });
	}
	std::lock_guard<std::mutex> locked(fullrun::room_locks() ? job.core->run_lock : fullrun::kernel_mutex());
	return FullRunKernel::json_shape_reply(*job.core, job.text);
}

Variant FullRunKernel::json_shape_reply(Core &core, const String &text) {
	return json_shape(request_text_core(core, text));
}

FullRunKernel::Core::~Core() {
	std::lock_guard<std::mutex> locked(fullrun::room_locks() ? run_lock : fullrun::kernel_mutex());
	run.reset();
}

void FullRunKernel::wait_idle() {
	std::unique_lock<std::mutex> lock(core->mutex);
	core->idle.wait(lock, [this] { return core->pending == 0; });
}

void FullRunKernel::request_json_async(const String &text) {
	{
		std::lock_guard<std::mutex> lock(core->mutex);
		core->pending += 1;
	}
	KernelThread::get().push({ core, text });
}

Array FullRunKernel::poll_json() {
	Array out;
	std::lock_guard<std::mutex> lock(core->mutex);
	while (!core->replies.empty()) {
		out.push_back(core->replies.front());
		core->replies.pop_front();
	}
	return out;
}

int64_t FullRunKernel::pending() {
	std::lock_guard<std::mutex> lock(core->mutex);
	return core->pending;
}

Dictionary FullRunKernel::request(const Dictionary &command) {
	wait_idle();
	MainLock locked(core.get());
	return request_core(*core, command);
}

// full_map_worker.main's dispatch.
Dictionary FullRunKernel::request_core(Core &core, const Dictionary &command) {
	std::unique_ptr<fullrun::Run> &run = core.run;
	String &map_id = core.map_id;
	String op = command.get("op", "");
	String current = (op == "init_generation" || op == "init") ? (String)command.get("map", "") : map_id;
	// sc_reference.zip's world_snapshot/motion: the Cathedral, and the
	// Graveyard, whose worker reads that archive (ReferenceRunBridge.NEWER_REFERENCE)
	fullrun::motion_revision = (base_map(current) == "sc_run" || base_map(current) == "esc_run" || base_map(current) == "egy_run" || base_map(current) == "gy_run") ? 1 : 0;
	if (op == "init_generation" || op == "init") {
		String map = command.get("map", "");
		auto found = fullrun::registry().find(base_map(map));
		if (found == fullrun::registry().end()) {
			return fullrun::failure("Native full run is not ported for " + map);
		}
		map_id = map;
		Variant retail = command.get("retail_floors", false);
		fullrun::retail_floors = retail.get_type() == Variant::BOOL && (bool)retail;
		// research tools that replay the recorded floors (efb_behaviour_replay.gd)
		// ask for them in place of the game's procedural ones (fullrun_efb_pieces.h)
		Variant recorded = command.get("recorded_floors", false);
		fullrun::recorded_floors = recorded.get_type() == Variant::BOOL && (bool)recorded;
		run = found->second.factory((int64_t)command.get("seed", 0));
		fullrun::retail_floors = false;
		fullrun::recorded_floors = false;
		if (op == "init_generation") {
			return run->init_generation();
		}
		return run->activate(command.get("role", "entry"));
	}
	if (!run) {
		return fullrun::failure("No full run started");
	}
	if (op == "generate_room") {
		return run->generate_room(command.get("role", ""));
	}
	if (op == "activate") {
		return run->activate(command.get("role", ""));
	}
	if (op == "step") {
		return run->step(command);
	}
	if (op == "run_sync") {
		return run->sync(command);
	}
	if (op == "quit") {
		run.reset();
		Dictionary out;
		out["ok"] = true;
		return out;
	}
	return fullrun::failure("Unknown worker operation");
}
