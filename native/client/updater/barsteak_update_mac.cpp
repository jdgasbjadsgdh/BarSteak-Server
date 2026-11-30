// barsteak-update: the Mac client updater (research/docs/CLIENT_UPDATES.md).
// "BarSteak Steam Launch.command" (the bootstrap Steam and SBPE start) runs
//
//   barsteak-update start --root <BarSteak folder> --pid <its PID> [--url <base>]...
//
// which checks our server for a signed update, installs it if it is small
// enough to fetch now (else continues in a detached background process), and
// prints the folder of the version to run. A version on trial gets a watcher
// that confirms it, or rolls back to the previous version if the game exits
// within 15 s (its first start failed).
//
// Other commands: fetch (the background download), watch, confirm <serial>,
// fail <serial>, status, verify <manifest> <signature>, --self-test.
// Built universal (x86_64 + arm64), macOS 10.13+, against the system libcurl:
// research/tools/client_update/build_mac_helper.sh.
#include "bs_update.h"
#include <mach-o/dyld.h>
#include <spawn.h>
#include <sys/time.h>

extern char **environ;

namespace {
std::string g_root;
std::string self_path() {
	char buffer[4096]; uint32_t size = sizeof buffer;
	if (_NSGetExecutablePath(buffer, &size) != 0) return "";
	char real[PATH_MAX];
	return realpath(buffer, real) ? std::string(real) : std::string(buffer);
}
void log_line(const std::string &line) {
	if (g_root.empty()) return;
	std::string dir = bsu::join(g_root, "update");
	bsu::make_dirs(dir);
	std::string path = bsu::join(dir, "update.log");
	uint64_t size = 0;
	if (bsu::file_size(path, size) && size > 512 * 1024) bsu::rename_replace(path, path + ".1");
	FILE *f = fopen(path.c_str(), "a");
	if (!f) return;
	time_t t = time(nullptr); struct tm tm; localtime_r(&t, &tm);
	char stamp[32]; strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", &tm);
	fprintf(f, "%s [%d] %s\n", stamp, int(getpid()), line.c_str());
	fclose(f);
}
// Runs argv, returns its exit status (-1 on failure or timeout); stdout into *out.
int run(const std::vector<std::string> &args, std::string *out, int timeout_ms) {
	int fds[2];
	if (pipe(fds) != 0) return -1;
	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_adddup2(&actions, fds[1], 1);
	posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_WRONLY, 0);
	posix_spawn_file_actions_addclose(&actions, fds[0]);
	std::vector<char *> argv;
	for (const auto &a : args) argv.push_back(const_cast<char *>(a.c_str()));
	argv.push_back(nullptr);
	pid_t pid = 0;
	int rc = posix_spawn(&pid, argv[0], &actions, nullptr, argv.data(), environ);
	posix_spawn_file_actions_destroy(&actions);
	close(fds[1]);
	if (rc != 0) { close(fds[0]); return -1; }
	fcntl(fds[0], F_SETFL, O_NONBLOCK);
	int64_t until = bsu::now_ms() + timeout_ms;
	int status = 0;
	bool exited = false;
	char buffer[4096];
	while (!exited) {
		ssize_t n;
		while ((n = read(fds[0], buffer, sizeof buffer)) > 0) if (out && out->size() < 65536) out->append(buffer, size_t(n));
		pid_t w = waitpid(pid, &status, WNOHANG);
		if (w == pid) exited = true;
		else if (bsu::now_ms() > until) { kill(pid, SIGKILL); waitpid(pid, &status, 0); close(fds[0]); return -1; }
		else bsu::sleep_ms(20);
	}
	ssize_t n;
	while ((n = read(fds[0], buffer, sizeof buffer)) > 0) if (out && out->size() < 65536) out->append(buffer, size_t(n));
	close(fds[0]);
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
// Starts this program again, detached from the game's session (the game
// keeps the bootstrap's PID; this must outlive neither nor block it).
void spawn_detached(const std::vector<std::string> &args) {
	std::string self = self_path();
	pid_t child = fork();
	if (child < 0) return;
	if (child == 0) {
		setsid();
		if (fork() != 0) _exit(0);
		int null = open("/dev/null", O_RDWR);
		if (null >= 0) { dup2(null, 0); dup2(null, 1); dup2(null, 2); if (null > 2) close(null); }
		std::vector<char *> argv;
		argv.push_back(const_cast<char *>(self.c_str()));
		for (const auto &a : args) argv.push_back(const_cast<char *>(a.c_str()));
		argv.push_back(nullptr);
		execv(self.c_str(), argv.data());
		_exit(127);
	}
	int status = 0;
	waitpid(child, &status, 0);
}
bool ends_with(const std::string &s, const std::string &suffix) { return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0; }
// Boot files: scripts must parse; programs must pass their own self-test
// and trust the same key as this one.
bool self_test_staged(const std::string &staged) {
	if (ends_with(staged, ".command.new") || ends_with(staged, ".sh.new"))
		return run({"/bin/bash", "-n", staged}, nullptr, 10000) == 0;
	std::string out;
	int rc = run({staged, "--self-test"}, &out, 20000);
	while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
	return rc == 0 && out == bsu::self_test_line();
}
bool alive(pid_t pid) { return kill(pid, 0) == 0 || errno == EPERM; }
// The launch's log folder: logs/<stamp>-<pid>/ (launch.sh).
std::string run_log(const std::string &root, pid_t pid, const char *name) {
	std::string logs = bsu::join(root, "logs"), suffix = "-" + std::to_string(pid);
	for (const auto &e : bsu::list_dir(logs))
		if (e.dir && ends_with(e.name, suffix)) return bsu::join(bsu::join(logs, e.name), name);
	return "";
}
bool file_contains(const std::string &path, const std::string &needle) {
	std::string text;
	return !path.empty() && bsu::read_file(path, text, 64 << 20) && text.find(needle) != std::string::npos;
}
// A Notification Center message. wait=false (the start path) does not hold up
// the game: osascript runs on its own and launchd reaps it.
void notify(const std::string &message, bool wait = true) {
	log_line("notify: " + message);
	const char *enabled = getenv("BARSTEAK_NOTIFY"); // "0": log only (the update tests)
	if (enabled && std::string(enabled) == "0") return;
	std::string script = "display notification \"" + message + "\" with title \"BarSteak\"";
	if (wait) { run({"/usr/bin/osascript", "-e", script}, nullptr, 5000); return; }
	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	for (int fd = 0; fd <= 2; ++fd) posix_spawn_file_actions_addopen(&actions, fd, "/dev/null", fd ? O_WRONLY : O_RDONLY, 0);
	const char *argv[] = {"/usr/bin/osascript", "-e", script.c_str(), nullptr};
	pid_t pid = 0;
	posix_spawn(&pid, argv[0], &actions, nullptr, const_cast<char **>(argv), environ);
	posix_spawn_file_actions_destroy(&actions);
}
// Player messages for a large update (USER-APPROVED 2026-11-12: Mac players
// did not know a ~480 MB update downloads in the background and is only used
// at their next start). Versions and sizes come from the signed manifest.
std::string whole_mb(uint64_t bytes) { return std::to_string((bytes + (1u << 19)) >> 20); }
std::string update_name(const std::string &version) { return version.empty() ? "update" : "update " + version; }

struct Args {
	std::string command, root;
	std::vector<std::string> urls, rest;
	pid_t pid = 0;
	uint64_t serial = 0;
	bool no_update = false, url_only = false;
	double sync_limit_mb = 48;
	int window_s = 15;
};
bool parse(int argc, char **argv, Args &a) {
	if (argc < 2) return false;
	a.command = argv[1];
	for (int i = 2; i < argc; ++i) {
		std::string k = argv[i];
		auto value = [&](std::string &v) { if (i + 1 >= argc) return false; v = argv[++i]; return true; };
		std::string v;
		if (k == "--root") { if (!value(a.root)) return false; }
		else if (k == "--url") { if (!value(v)) return false; if (!v.empty()) a.urls.push_back(v); }
		else if (k == "--pid") { if (!value(v)) return false; a.pid = pid_t(atoi(v.c_str())); }
		else if (k == "--serial") { if (!value(v) || !bsu::parse_u64(v, a.serial)) return false; }
		else if (k == "--sync-limit-mb") { if (!value(v)) return false; a.sync_limit_mb = atof(v.c_str()); }
		else if (k == "--window") { if (!value(v)) return false; a.window_s = atoi(v.c_str()); }
		else if (k == "--no-update") a.no_update = true;
		else if (k == "--url-only") a.url_only = true;
		else a.rest.push_back(k);
	}
	return true;
}
bsu::Options options(const Args &a) {
	bsu::Options o;
	o.root = a.root;
	o.platform = "mac";
	o.urls = a.urls;
	o.urls_only = a.url_only;
	o.sync_limit = uint64_t(a.sync_limit_mb * 1048576.0);
	o.self_path = self_path();
	o.self_test = self_test_staged;
	o.log = log_line;
	return o;
}
} // namespace

int main(int argc, char **argv) {
	if (argc == 2 && std::string(argv[1]) == "--self-test") {
		bool ok = bsu::self_test_ok();
		if (ok) printf("%s\n", bsu::self_test_line().c_str());
		return ok ? 0 : 1;
	}
	Args a;
	if (!parse(argc, argv, a)) {
		fprintf(stderr, "usage: barsteak-update start|fetch|watch|confirm|fail|status --root <dir> [...] | verify <manifest> <sig> | --self-test\n");
		return 2;
	}
	if (a.command == "verify" && a.rest.size() == 2) {
		std::string text, sig, why;
		bsu::Manifest m;
		bool ok = bsu::read_file(a.rest[0], text, 1 << 20) && bsu::read_file(a.rest[1], sig, 1024) && bsu::verify_manifest(text, sig);
		if (ok && !bsu::parse_manifest(text, m, why)) { printf("bad manifest: %s\n", why.c_str()); return 1; }
		printf("%s\n", ok ? "ok" : "bad signature");
		return ok ? 0 : 1;
	}
	if (a.root.empty()) { fprintf(stderr, "--root is required\n"); return 2; }
	g_root = a.root;
	signal(SIGPIPE, SIG_IGN);
	bsu::Updater updater(options(a));

	if (a.command == "start") {
		// Never fails the launch: it prints the folder to run, or nothing.
		bool background = false;
		if (!a.no_update) {
			bsu::Outcome outcome = updater.run(true, &background);
			log_line(std::string("start: ") + bsu::outcome_name(outcome));
			if (background) {
				std::vector<std::string> args = {"fetch", "--root", a.root};
				for (const auto &u : a.urls) { args.push_back("--url"); args.push_back(u); }
				if (a.url_only) args.push_back("--url-only");
				spawn_detached(args);
				notify("Downloading BarSteak " + update_name(updater.pending_version) + " (" + whole_mb(updater.pending_bytes) +
					" MB) in the background. Keep playing: it is used the next time you start StarBreak.", false);
			} else {
				updater.cleanup();
			}
		}
		std::string dir = updater.current_dir();
		uint64_t trial = 0;
		if (!dir.empty() && a.pid > 0 && updater.on_trial(&trial))
			spawn_detached({"watch", "--root", a.root, "--pid", std::to_string(a.pid), "--serial", std::to_string(trial), "--window", std::to_string(a.window_s)});
		if (!dir.empty()) printf("%s\n", dir.c_str());
		return 0;
	}
	if (a.command == "fetch") {
		bsu::Outcome outcome = updater.fetch_background();
		log_line(std::string("background fetch: ") + bsu::outcome_name(outcome));
		if (outcome == bsu::Outcome::Updated)
			notify("BarSteak " + update_name(updater.pending_version) + " is ready. Start StarBreak again to use it.");
		updater.cleanup();
		return outcome == bsu::Outcome::Updated || outcome == bsu::Outcome::UpToDate ? 0 : 1;
	}
	if (a.command == "watch") {
		// Confirm the trial version once the game has run window_s seconds;
		// roll back if it exits before then (unless the launcher ran the game
		// without BarSteak, e.g. an unknown StarBreak build).
		if (!a.pid || !a.serial) return 2;
		int64_t start = bsu::now_ms();
		for (;;) {
			bsu::sleep_ms(250);
			int64_t elapsed = bsu::now_ms() - start;
			bool plain = file_contains(run_log(a.root, a.pid, "launcher.log"), "Running StarBreak without BarSteak");
			if (!alive(a.pid)) {
				if (plain) { log_line("watch: the game ran without BarSteak; version " + std::to_string(a.serial) + " stays on trial."); return 0; }
				if (updater.fail(a.serial, "the game exited after " + std::to_string(elapsed / 1000) + " s"))
					notify("The new BarSteak update did not start, so the previous version is back. Start StarBreak again.");
				return 0;
			}
			if (elapsed >= int64_t(a.window_s) * 1000) {
				if (plain) { log_line("watch: the game runs without BarSteak; version " + std::to_string(a.serial) + " stays on trial."); return 0; }
				updater.confirm(a.serial);
				return 0;
			}
		}
	}
	if (a.command == "confirm" && a.serial) return updater.confirm(a.serial) ? 0 : 1;
	if (a.command == "fail" && a.serial) return updater.fail(a.serial, "requested") ? 0 : 1;
	if (a.command == "status") {
		std::string text;
		bsu::read_file(bsu::state_path(a.root), text, 1 << 20);
		printf("%s", text.c_str());
		std::string dir = updater.current_dir();
		printf("folder=%s\n", dir.c_str());
		return dir.empty() ? 1 : 0;
	}
	fprintf(stderr, "unknown command %s\n", a.command.c_str());
	return 2;
}
