// Test only (never packaged): load barsteak_client.dll into an
// ALREADY RUNNING StarBreak, as Windows SBPE's loader does (it starts the
// game, then injects), so the module starts after the game read its texture
// list ("addon-state=late") and late_addon_tick has to load the add-on as a
// set of its own (native/client/late_addon.h).
//   test_late_inject.exe <pid> <full path of barsteak_client.dll>
// Same two steps as BarSteakLaunch.exe's inject(): LoadLibraryW in the game,
// then barsteak_start there. Prints barsteak_init's result.
// Build: i686-w64-mingw32-g++ -O2 -static -municode -o test_late_inject.exe test_late_inject.cpp
#include <windows.h>
#include <cstdio>
#include <cwchar>
#include <string>

int wmain(int argc, wchar_t **argv) {
	if (argc != 3) { std::fwprintf(stderr, L"usage: test_late_inject <pid> <dll>\n"); return 2; }
	DWORD pid = DWORD(_wtoi(argv[1]));
	std::wstring dll = argv[2];
	HANDLE process = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
	if (!process) { std::fwprintf(stderr, L"OpenProcess %lu failed (%lu)\n", pid, GetLastError()); return 1; }
	size_t bytes = (dll.size() + 1) * sizeof(wchar_t);
	void *remote = VirtualAllocEx(process, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
	if (!remote || !WriteProcessMemory(process, remote, dll.c_str(), bytes, nullptr)) { std::fwprintf(stderr, L"could not write the path\n"); return 1; }
	auto load = reinterpret_cast<LPTHREAD_START_ROUTINE>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"));
	HANDLE thread = CreateRemoteThread(process, nullptr, 0, load, remote, 0, nullptr);
	if (!thread) { std::fwprintf(stderr, L"CreateRemoteThread failed (%lu)\n", GetLastError()); return 1; }
	WaitForSingleObject(thread, 60000);
	DWORD module = 0; GetExitCodeThread(thread, &module); CloseHandle(thread);
	if (!module) { std::fwprintf(stderr, L"LoadLibraryW failed in the game\n"); return 1; }
	HMODULE local = LoadLibraryExW(dll.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
	FARPROC start = local ? GetProcAddress(local, "barsteak_start") : nullptr;
	if (!start) { std::fwprintf(stderr, L"barsteak_start missing\n"); return 1; }
	uintptr_t offset = uintptr_t(start) - uintptr_t(local);
	thread = CreateRemoteThread(process, nullptr, 0, reinterpret_cast<LPTHREAD_START_ROUTINE>(uintptr_t(module) + offset), nullptr, 0, nullptr);
	if (!thread) { std::fwprintf(stderr, L"could not start barsteak_start (%lu)\n", GetLastError()); return 1; }
	WaitForSingleObject(thread, 60000);
	DWORD result = 0; GetExitCodeThread(thread, &result); CloseHandle(thread);
	std::wprintf(L"barsteak_init returned %ld (1 = ready)\n", long(int(result)));
	return int(result) == 1 ? 0 : 1;
}
