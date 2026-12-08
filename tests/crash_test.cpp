// Integration test: a child process installs the crash guard, survives a handled fault, sets a
// later filter, then crashes. Expect one report folder with a dump and a report that names the
// fault, and the later filter run after the report.
#include "crash/crash_guard.h"

#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {

std::wstring g_marker;

LONG WINAPI LaterFilter(EXCEPTION_POINTERS*) {
    HANDLE f = CreateFileW(g_marker.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    return EXCEPTION_EXECUTE_HANDLER;
}

__declspec(noinline) void Crash() {
    volatile int* p = nullptr;
    *p = 1;
}

void HandledFault() {
    __try {
        Crash();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

int Child(const std::wstring& helper, const std::wstring& dir, bool ui) {
    SetErrorMode(SEM_NOGPFAULTERRORBOX | SEM_FAILCRITICALERRORS);
    CreateDirectoryW(dir.c_str(), nullptr);
    shvi::crash::GuardOptions o;
    o.helperPath = helper;
    o.shviDir = dir;
    o.ui = ui;
    o.titleBase = GetModuleHandleW(nullptr);
    o.titleName = L"shvi_crash_test.exe";
    o.titleVersion = L"9.8.7.6";
    std::string error;
    if (!shvi::crash::InstallGuard(o, &error)) {
        printf("FAIL guard: %s\n", error.c_str());
        return 2;
    }
    HandledFault();
    g_marker = dir + L"\\later_filter_ran";
    SetUnhandledExceptionFilter(&LaterFilter);
    Crash();
    return 3;
}

std::vector<std::wstring> ReportDirs(const std::wstring& dir) {
    std::vector<std::wstring> out;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\crashes\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != L'.')
            out.push_back(dir + L"\\crashes\\" + fd.cFileName);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return out;
}

std::string ReadAll(const std::wstring& path) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return {};
    std::string s;
    char buf[4096];
    for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0;) s.append(buf, n);
    fclose(f);
    return s;
}

bool Check(bool ok, const char* what) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    return ok;
}

int Parent(const std::wstring& self, const std::wstring& helper, const std::wstring& base) {
    CreateDirectoryW(base.c_str(), nullptr);
    std::wstring dir = base + L"\\run_" + std::to_wstring(GetTickCount64());
    CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring cmd = L"\"" + self + L"\" child \"" + helper + L"\" \"" + dir + L"\"";
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(self.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        printf("FAIL start child %lu\n", GetLastError());
        return 1;
    }
    WaitForSingleObject(pi.hProcess, 60 * 1000);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    std::vector<std::wstring> dirs;
    std::string report;
    for (int i = 0; i < 300; ++i, Sleep(100)) {
        dirs = ReportDirs(dir);
        if (dirs.size() == 1 && !(report = ReadAll(dirs[0] + L"\\report.txt")).empty()) break;
    }
    bool ok = Check(code == EXCEPTION_ACCESS_VIOLATION, "child ended with the access violation");
    ok &= Check(dirs.size() == 1, "one report folder (the handled fault made none)");
    if (dirs.size() != 1) return 1;
    WIN32_FILE_ATTRIBUTE_DATA dump{};
    ok &= Check(GetFileAttributesExW((dirs[0] + L"\\crash.dmp").c_str(), GetFileExInfoStandard, &dump) &&
                    dump.nFileSizeLow > 0,
                "crash.dmp written");
    ok &= Check(report.find("access violation 0xC0000005 at shvi_crash_test.exe+0x") != std::string::npos,
                "report names the fault and module");
    ok &= Check(report.find("(write of 0x0)") != std::string::npos, "report says write of 0x0");
    ok &= Check(report.find("#0 ") != std::string::npos, "report has a stack");
#ifdef NDEBUG
    ok &= Check(report.find("::Crash+0x") != std::string::npos, "stack names the function from the PDB");
#endif
    ok &= Check(report.find("Process: shvi_crash_test.exe") != std::string::npos, "report names the process");
    ok &= Check(report.find(" UTC\nProcess: ") != std::string::npos, "report has the UTC time before Process");
    auto* image = reinterpret_cast<const char*>(GetModuleHandleW(nullptr));
    auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(image + reinterpret_cast<const IMAGE_DOS_HEADER*>(image)->e_lfanew);
    std::string game = "Game:    shvi_crash_test.exe 9.8.7.6, build " + std::to_string(nt->FileHeader.TimeDateStamp);
    ok &= Check(report.find(game) != std::string::npos, "report has the game version and build");
    ok &= Check(GetFileAttributesW((dir + L"\\later_filter_ran").c_str()) != INVALID_FILE_ATTRIBUTES,
                "later filter chained after the report");
    if (!ok) printf("%s\n", report.c_str());
    return ok ? 0 : 1;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc == 4 && std::wstring(argv[1]) == L"child") return Child(argv[2], argv[3], false);
    // Manual check of the report window: shvi_crash_test child-ui <helper> <dir>
    if (argc == 4 && std::wstring(argv[1]) == L"child-ui") return Child(argv[2], argv[3], true);
    if (argc != 3) return 64;
    wchar_t self[MAX_PATH * 2];
    GetModuleFileNameW(nullptr, self, MAX_PATH * 2);
    return Parent(self, argv[1], argv[2]);
}
