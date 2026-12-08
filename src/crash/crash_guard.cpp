#include "crash/crash_guard.h"

#include "crash/crash_shared.h"

#include <windows.h>

#include <MinHook.h>

#include <atomic>
#include <cwchar>
#include <string>

namespace shvi::crash {
namespace {

Shared* g_shared = nullptr;
HANDLE g_request = nullptr;
HANDLE g_done = nullptr;
std::atomic<LPTOP_LEVEL_EXCEPTION_FILTER> g_next{nullptr};
std::atomic<bool> g_reported{false};

using SetFilterFn = LPTOP_LEVEL_EXCEPTION_FILTER(WINAPI*)(LPTOP_LEVEL_EXCEPTION_FILTER);
SetFilterFn g_setFilter = nullptr;

constexpr DWORD kHelperWaitMs = 120 * 1000;

LONG WINAPI Filter(EXCEPTION_POINTERS* ep) {
    if (!g_reported.exchange(true)) {
        g_shared->threadId = GetCurrentThreadId();
        g_shared->exceptionPointers = reinterpret_cast<std::uint64_t>(ep);
        SetEvent(g_request);
    }
    WaitForSingleObject(g_done, kHelperWaitMs);
    LPTOP_LEVEL_EXCEPTION_FILTER next = g_next.load();
    return next ? next(ep) : EXCEPTION_CONTINUE_SEARCH;
}

// Later callers get chained behind Filter instead of replacing it.
LPTOP_LEVEL_EXCEPTION_FILTER WINAPI SetFilterDetour(LPTOP_LEVEL_EXCEPTION_FILTER filter) {
    if (filter == &Filter) return g_next.load();
    return g_next.exchange(filter);
}

HANDLE Inheritable(HANDLE h) {
    if (h) SetHandleInformation(h, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
    return h;
}

void CopyText(wchar_t* dst, std::size_t cap, const std::wstring& src) {
    wcsncpy_s(dst, cap, src.c_str(), _TRUNCATE);
}

bool StartHelper(const GuardOptions& o, HANDLE mapping, std::string* error) {
    HANDLE self = nullptr;
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(), &self, 0, TRUE,
                         DUPLICATE_SAME_ACCESS)) {
        *error = "DuplicateHandle failed";
        return false;
    }
    HANDLE handles[] = {self, mapping, g_request, g_done};

    SIZE_T attrSize = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attrSize);
    std::string attrBuf(attrSize, '\0');
    auto* attrs = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrBuf.data());
    bool ok = InitializeProcThreadAttributeList(attrs, 1, 0, &attrSize) &&
              UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles, sizeof(handles),
                                        nullptr, nullptr);
    if (!ok) {
        CloseHandle(self);
        *error = "handle list setup failed";
        return false;
    }

    wchar_t args[512];
    swprintf_s(args, L"\"%ls\" --process %llu --map %llu --request %llu --done %llu%ls", o.helperPath.c_str(),
               static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(self)),
               static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(mapping)),
               static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(g_request)),
               static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(g_done)), o.ui ? L"" : L" --no-ui");

    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    si.lpAttributeList = attrs;
    PROCESS_INFORMATION pi{};
    ok = CreateProcessW(o.helperPath.c_str(), args, nullptr, nullptr, TRUE,
                        EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW, nullptr, o.shviDir.c_str(),
                        &si.StartupInfo, &pi);
    DeleteProcThreadAttributeList(attrs);
    CloseHandle(self);
    if (!ok) {
        *error = "CreateProcess failed (" + std::to_string(GetLastError()) + ")";
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

bool HookSetFilter(std::string* error) {
    HMODULE kernelbase = GetModuleHandleW(L"kernelbase.dll");
    void* target = kernelbase ? reinterpret_cast<void*>(GetProcAddress(kernelbase, "SetUnhandledExceptionFilter"))
                              : nullptr;
    if (!target) {
        *error = "SetUnhandledExceptionFilter not found in kernelbase.dll";
        return false;
    }
    MH_STATUS st = MH_Initialize();
    if (st != MH_OK && st != MH_ERROR_ALREADY_INITIALIZED) {
        *error = "MH_Initialize failed";
        return false;
    }
    if (MH_CreateHook(target, reinterpret_cast<void*>(&SetFilterDetour), reinterpret_cast<void**>(&g_setFilter)) !=
            MH_OK ||
        MH_EnableHook(target) != MH_OK) {
        *error = "hook on SetUnhandledExceptionFilter failed";
        return false;
    }
    g_next.store(g_setFilter(&Filter));
    return true;
}

}  // namespace

bool InstallGuard(const GuardOptions& o, std::string* error) {
    std::string ignored;
    if (!error) error = &ignored;
    if (g_shared) return true;

    HANDLE mapping =
        Inheritable(CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Shared), nullptr));
    auto* shared = mapping ? static_cast<Shared*>(MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, sizeof(Shared)))
                           : nullptr;
    g_request = Inheritable(CreateEventW(nullptr, FALSE, FALSE, nullptr));
    g_done = Inheritable(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!shared || !g_request || !g_done) {
        *error = "shared memory or events failed";
        return false;
    }

    shared->size = sizeof(Shared);
    shared->version = kSharedVersion;
    shared->titleBase = reinterpret_cast<std::uint64_t>(o.titleBase);
    shared->titleSize = o.titleSize;
    CopyText(shared->titleName, std::size(shared->titleName), o.titleName);
    CopyText(shared->titleVersion, std::size(shared->titleVersion), o.titleVersion);
    CopyText(shared->coreVersion, std::size(shared->coreVersion), o.coreVersion);
    CopyText(shared->shviDir, std::size(shared->shviDir), o.shviDir);
    std::wstring dirs;
    for (const auto& d : o.logDirs) dirs += (dirs.empty() ? L"" : L";") + d;
    CopyText(shared->logDirs, std::size(shared->logDirs), dirs);

    if (!StartHelper(o, mapping, error)) return false;
    g_shared = shared;
    return HookSetFilter(error);
}

}  // namespace shvi::crash
