// A real Mach-O app entry point: Launch Services tracks this PID through
// the shell's final exec into the original client. The local server watches
// it and exits when the game closes, including an abnormal client exit.
#include <cstdio>
#include <cstdlib>
#include <unistd.h>
#include <mach-o/dyld.h>
#include <string>

#ifndef BARSTEAK_COMMAND
#error BARSTEAK_COMMAND must name the project launcher
#endif

int main() {
	setenv("BARSTEAK_APP_LAUNCH", "1", 1);
	char path[4096]; uint32_t length = sizeof(path);
	if (_NSGetExecutablePath(path, &length) == 0) {
		std::string app(path);
		for (int i = 0; i < 3; ++i) app = app.substr(0, app.find_last_of('/'));
		setenv("BARSTEAK_CLIENT_APP", app.c_str(), 1);
	}
	execl("/bin/bash", "bash", BARSTEAK_COMMAND, static_cast<char *>(nullptr));
	perror("Could not launch BarSteak");
	return 127;
}
