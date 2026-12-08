// lucia_mandy.asi - the VISE plugin is only this loader. It runs lucia_mandy_core.dll (the actual
// mod) from a fresh copy and swaps in a new build whenever that file changes, so the mod can be
// updated while the game runs. VISE itself only loads plugins at game start.
//
// SPDX-License-Identifier: GPL-3.0-or-later
// The core is built on research and data from Z-ROX: credit KLVS and Z-ROX.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <vise.hpp>

#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <string>

namespace {

using init_fn = int (*)(const vise_host_api_v1*, const wchar_t*);
using tick_fn = void (*)(double);
using shutdown_fn = void (*)();

const vise_host_api_v1* g_api = nullptr;
vise_handle_t g_tick{};
std::filesystem::path g_dir, g_core_dir, g_core_src;
HMODULE g_core = nullptr;
std::filesystem::path g_core_copy;
tick_fn g_core_tick = nullptr;
shutdown_fn g_core_shutdown = nullptr;
FILETIME g_core_time{};
double g_now = 0, g_next_check = 0;
int g_failures = 0;

void logf(const char* fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (FILE* f = _wfopen((g_dir / L"lucia_mandy.log").c_str(), L"ab")) {
        SYSTEMTIME st;
        GetLocalTime(&st);
        fprintf(f, "%02d:%02d:%02d.%03d [loader] %s\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, buf);
        fclose(f);
    }
}

void unload_core()
{
    if (!g_core)
        return;
    if (g_core_shutdown)
        g_core_shutdown();
    FreeLibrary(g_core);
    g_core = nullptr;
    g_core_tick = nullptr;
    g_core_shutdown = nullptr;
    std::error_code ec;
    std::filesystem::remove(g_core_copy, ec);
}

// Loads the current core build from a copy (the build itself stays free to overwrite).
void load_core(const FILETIME& t)
{
    unload_core();
    g_core_time = t;
    wchar_t name[64];
    swprintf(name, 64, L"live_%llu.dll", static_cast<unsigned long long>(GetTickCount64()));
    g_core_copy = g_core_dir / name;
    if (!CopyFileW(g_core_src.c_str(), g_core_copy.c_str(), FALSE)) {
        logf("could not copy the core (error %lu)", GetLastError());
        return;
    }
    g_core = LoadLibraryW(g_core_copy.c_str());
    if (!g_core) {
        logf("could not load the core (error %lu)", GetLastError());
        return;
    }
    auto init = reinterpret_cast<init_fn>(GetProcAddress(g_core, "core_init"));
    g_core_tick = reinterpret_cast<tick_fn>(GetProcAddress(g_core, "core_tick"));
    g_core_shutdown = reinterpret_cast<shutdown_fn>(GetProcAddress(g_core, "core_shutdown"));
    if (!init || !g_core_tick || !g_core_shutdown) {
        logf("the core lacks its entry points");
        g_core_shutdown = nullptr;
        unload_core();
        return;
    }
    const int st = init(g_api, g_dir.c_str());
    logf("core loaded (%ls), init=%d", g_core_copy.filename().c_str(), st);
    if (st != 0)
        unload_core();
}

void VISE_CALL on_tick(void*, double dt)
{
    if (dt > 0 && dt < 5)
        g_now += dt;
    if (g_now >= g_next_check) {
        g_next_check = g_now + 1.0;
        WIN32_FILE_ATTRIBUTE_DATA fa{};
        const bool have = GetFileAttributesExW(g_core_src.c_str(), GetFileExInfoStandard, &fa) != 0;
        if (have && CompareFileTime(&fa.ftLastWriteTime, &g_core_time) != 0) {
            // Wait until the file has not changed for a second (a copy may still be writing it).
            FILETIME now_ft;
            GetSystemTimeAsFileTime(&now_ft);
            ULARGE_INTEGER a{}, b{};
            a.LowPart = now_ft.dwLowDateTime;
            a.HighPart = now_ft.dwHighDateTime;
            b.LowPart = fa.ftLastWriteTime.dwLowDateTime;
            b.HighPart = fa.ftLastWriteTime.dwHighDateTime;
            if (a.QuadPart > b.QuadPart + 10000000ull)
                load_core(fa.ftLastWriteTime);
        } else if (!have && g_core) {
            logf("core file removed - unloading");
            unload_core();
            g_core_time = {};
        }
    }
    if (g_core_tick)
        g_core_tick(dt);
}

}  // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    const vise::Host api(host);
    if (const auto st = api.check(); st != VISE_OK)
        return st;
    if (!api.has_capability("script_tick") || !api.has_natives())
        return VISE_ERR_NOT_SUPPORTED;
    if (const auto st = vise::fill_info(info, "Modmee Character Editor", "0.3.0", "Modmee (built on KLVS and Z-ROX research)"); st != VISE_OK)
        return st;
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&on_tick), &self);
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(self, path, MAX_PATH);
    g_dir = std::filesystem::path(path).parent_path();
    g_core_dir = g_dir / L"lucia_mandy_core";
    g_core_src = g_core_dir / L"lucia_mandy_core.dll";
    std::error_code ec;
    std::filesystem::create_directories(g_core_dir, ec);
    // copies left by an earlier session
    for (const auto& e : std::filesystem::directory_iterator(g_core_dir, ec))
        if (e.path().filename().wstring().rfind(L"live_", 0) == 0)
            std::filesystem::remove(e.path(), ec);
    g_api = host;
    logf("---- loader 0.3.0 started; core at %ls", g_core_src.c_str());
    if (const auto st = api.register_tick(on_tick, nullptr, &g_tick); st != VISE_OK) {
        logf("register_tick failed: %d", int(st));
        return st;
    }
    api.log(VISE_LOG_INFO, "[lucia_mandy] loader started");
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    if (host != g_api)
        return;
    vise::Host(host).unregister_tick(g_tick);
    unload_core();
    g_api = nullptr;
}
