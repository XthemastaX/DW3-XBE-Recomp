// The game closed and started again, for what only a start can do: building the game code with a new code mod's hooks
// (the Mods window's "Restart now", src/game/code_mods.cpp).
//
// The new copy is started first, then this one closes as with the window's X. DW3.dll and the save folder are this
// copy's until its process is gone, so the new one waits for that before it does anything: it gets a handle of this
// process, its number in an environment variable, and waits before wWinMain runs.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "game/restart.h"

namespace dw3 {

namespace {

constexpr wchar_t kVariable[] = L"DW3_RESTART_AFTER";
constexpr DWORD kWaitMs = 30000;

[[maybe_unused]] const bool g_waited = [] {
    wchar_t text[32];
    DWORD n = GetEnvironmentVariableW(kVariable, text, 32);
    if (!n || n >= 32) return false;
    SetEnvironmentVariableW(kVariable, nullptr);   // not for the programs this one starts
    HANDLE before = reinterpret_cast<HANDLE>(uintptr_t(std::wcstoull(text, nullptr, 10)));
    WaitForSingleObject(before, kWaitMs);
    CloseHandle(before);
    return true;
}();

// this start's command line without the mark of a relaunch into another image (sdk kernel/boot.cpp)
std::wstring CommandLine() {
    std::wstring line = GetCommandLineW();
    const std::wstring mark = L" --relaunched";
    if (size_t at = line.find(mark); at != std::wstring::npos) line.erase(at, mark.size());
    return line;
}

}  // namespace

bool RestartGame(std::string& error) {
    static bool closing = false;
    if (closing) return true;
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    HANDLE self = nullptr;
    // the new copy gets this one handle and no other: not the log's or the save files'
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<uint8_t> room(size);
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(room.data());
    PROCESS_INFORMATION pi{};
    bool started = false;
    if (DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(), &self, SYNCHRONIZE, TRUE, 0) &&
        InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &size)) {
        std::wstring line = CommandLine();
        SetEnvironmentVariableW(kVariable, std::to_wstring(uintptr_t(self)).c_str());
        started = UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &self, sizeof(self),
                                            nullptr, nullptr) &&
                  CreateProcessW(exe, line.data(), nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr,
                                 &si.StartupInfo, &pi);
    }
    DWORD code = started ? 0 : GetLastError();
    SetEnvironmentVariableW(kVariable, nullptr);
    if (self) CloseHandle(self);
    if (!started) {
        LOGR("restart: the game can't be started (%lu)", code);
        error = "The game could not be started again. Close it and start it yourself.";
        return false;
    }
    closing = true;
    LOGR("restart: closing, the new copy waits");
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    PostMessageW(static_cast<HWND>(app::Window()), WM_CLOSE, 0, 0);   // the clean way out, as "Quit game" in F1
    return true;
}

}  // namespace dw3
