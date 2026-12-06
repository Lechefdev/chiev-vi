// Chiev VI setup: one .exe for people who have never installed a mod. It carries the Chiev VI files inside it. The
// user points it at two things: the game folder, and larp (its larp.exe, or the larp folder: the release's Larp\
// with bin\larp.exe, or a source build with target\release\larp.exe). It then puts:
//   <game>\shvi\...                       the menu (plugins\trainer.asi), languages, native table, the core's copy
//   <larp.exe folder>\mods\shvi_core.dll  the core. larp loads every DLL in <larp root>\mods, <exe dir>\mods and
//                                         %LOCALAPPDATA%\larp\mods (the first file of a name wins), so a copy already
//                                         in one of the others is replaced by the new one too.
// Nothing is downloaded or sent anywhere: the program has no network code.
//
// Without arguments it opens a window. For tests it also runs without one:
//   Chiev-VI-Setup.exe --action install|uninstall|check --game DIR --larp EXE_OR_DIR [--localappdata DIR] [--log FILE] [--force]
// (exit code 0 when everything is fine, 1 otherwise).
#ifndef UNICODE
#define UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cwctype>
#include <string>
#include <vector>

#include "payload_ids.h"

namespace {

constexpr wchar_t kExeName[] = L"game_scarlett_master.exe";
constexpr wchar_t kTitle[] = L"Chiev VI " CHIEV_VERSION_W L" installer";
constexpr wchar_t kLarpFile[] = L"chiev-larp.txt";  // in <game>\shvi: the larp.exe picked, for Check and Uninstall

// ------------------------------------------------------------------ text helpers
std::wstring Widen(const std::string& s) {
    if (s.empty()) return {};
    UINT cp = CP_UTF8;
    int n = MultiByteToWideChar(cp, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) { cp = CP_ACP; n = MultiByteToWideChar(cp, 0, s.data(), static_cast<int>(s.size()), nullptr, 0); }
    std::wstring w(static_cast<std::size_t>(std::max(n, 0)), L'\0');
    if (n > 0) MultiByteToWideChar(cp, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}
std::string Narrow(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<std::size_t>(std::max(n, 0)), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}
std::wstring Lower(std::wstring s) {
    for (wchar_t& c : s) c = static_cast<wchar_t>(std::towlower(c));
    return s;
}
bool EndsWith(const std::wstring& s, const std::wstring& tail) {
    return s.size() >= tail.size() && Lower(s.substr(s.size() - tail.size())) == Lower(tail);
}
std::wstring Join(const std::wstring& a, const std::wstring& b) {
    if (a.empty()) return b;
    return (a.back() == L'\\' || a.back() == L'/') ? a + b : a + L"\\" + b;
}
std::wstring Parent(const std::wstring& p) {
    const auto i = p.find_last_of(L"\\/");
    return i == std::wstring::npos ? std::wstring() : p.substr(0, i);
}
std::wstring Leaf(const std::wstring& p) {
    const auto i = p.find_last_of(L"\\/");
    return i == std::wstring::npos ? p : p.substr(i + 1);
}
// A path the way people actually write it: BOM, quotes, spaces, several lines, a trailing slash.
std::wstring CleanDir(std::wstring s) {
    if (!s.empty() && s[0] == 0xFEFF) s.erase(0, 1);
    const std::size_t start = s.find_first_not_of(L"\r\n");
    if (start == std::wstring::npos) return {};
    s = s.substr(start);
    s = s.substr(0, s.find_first_of(L"\r\n"));
    auto trim = [](std::wstring& t, const wchar_t* chars) {
        const auto a = t.find_first_not_of(chars);
        if (a == std::wstring::npos) { t.clear(); return; }
        t = t.substr(a, t.find_last_not_of(chars) - a + 1);
    };
    trim(s, L" \t");
    trim(s, L"\"");
    trim(s, L" \t");
    while (s.size() > 3 && (s.back() == L'\\' || s.back() == L'/')) s.pop_back();
    return s;
}

// ------------------------------------------------------------------ file helpers
bool IsFile(const std::wstring& p) {
    const DWORD a = GetFileAttributesW(p.c_str());
    return !p.empty() && a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
bool IsDir(const std::wstring& p) {
    const DWORD a = GetFileAttributesW(p.c_str());
    return !p.empty() && a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
bool IsGameDir(const std::wstring& d) { return !d.empty() && IsFile(Join(d, kExeName)); }
bool MakeDirs(const std::wstring& d) {
    if (d.empty() || IsDir(d)) return true;
    const int r = SHCreateDirectoryExW(nullptr, d.c_str(), nullptr);
    return r == ERROR_SUCCESS || r == ERROR_ALREADY_EXISTS || r == ERROR_FILE_EXISTS;
}
bool ReadAll(const std::wstring& p, std::string& out, long long limit = 64ll << 20) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(h, &size) && size.QuadPart < limit;
    if (ok) {
        out.resize(static_cast<std::size_t>(size.QuadPart));
        DWORD got = 0;
        ok = out.empty() || (ReadFile(h, out.data(), static_cast<DWORD>(out.size()), &got, nullptr) && got == out.size());
    }
    CloseHandle(h);
    return ok;
}
DWORD WriteInPlace(const std::wstring& p, const void* data, std::size_t size, DWORD disposition) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, disposition, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return GetLastError();
    DWORD put = 0;
    BOOL ok = size == 0 || WriteFile(h, data, static_cast<DWORD>(size), &put, nullptr);
    if (ok) ok = SetEndOfFile(h);
    const DWORD err = ok && put == size ? 0 : (GetLastError() ? GetLastError() : ERROR_WRITE_FAULT);
    CloseHandle(h);
    return err;
}
// Whether this user may delete (so also replace by rename) an existing file. Some game folders let users
// write and overwrite files but not delete or rename them.
bool CanDelete(const std::wstring& p) {
    HANDLE h = CreateFileW(p.c_str(), DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
}
// A new file is written straight away. An existing one is replaced through a temporary file, so a failed write
// never leaves half a DLL behind, where the folder allows renames; elsewhere it is overwritten in place.
// Returns the Windows error.
DWORD WriteAll(const std::wstring& p, const void* data, std::size_t size) {
    if (!MakeDirs(Parent(p))) return GetLastError() ? GetLastError() : ERROR_PATH_NOT_FOUND;
    const std::wstring tmp = p + L".chiev-new";
    DeleteFileW(tmp.c_str());  // a leftover of an older installer, where it can go
    if (!IsFile(p)) return WriteInPlace(p, data, size, CREATE_NEW);
    if (!CanDelete(p)) return WriteInPlace(p, data, size, OPEN_EXISTING);
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return GetLastError();
    DWORD put = 0;
    const BOOL ok = size == 0 || WriteFile(h, data, static_cast<DWORD>(size), &put, nullptr);
    DWORD err = ok && put == size ? 0 : (GetLastError() ? GetLastError() : ERROR_WRITE_FAULT);
    CloseHandle(h);
    if (!err && !MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) err = GetLastError();
    if (err) DeleteFileW(tmp.c_str());
    return err;
}
DWORD WriteText(const std::wstring& p, const std::wstring& text) {
    const std::string s = Narrow(text) + "\r\n";
    return WriteAll(p, s.data(), s.size());
}
std::wstring ReadDirFile(const std::wstring& f) {
    std::string bytes;
    if (!IsFile(f) || !ReadAll(f, bytes)) return {};
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF && static_cast<unsigned char>(bytes[1]) == 0xBB &&
        static_cast<unsigned char>(bytes[2]) == 0xBF)
        bytes.erase(0, 3);
    return CleanDir(Widen(bytes));
}
std::vector<std::wstring> SubDirs(const std::wstring& d) {
    std::vector<std::wstring> out;
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileExW(Join(d, L"*").c_str(), FindExInfoBasic, &fd, FindExSearchLimitToDirectories, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        const std::wstring n = fd.cFileName;
        if (n == L"." || n == L"..") continue;
        out.push_back(Join(d, n));
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return out;
}
std::wstring Env(const wchar_t* name) {
    wchar_t buf[2048];
    const DWORD n = GetEnvironmentVariableW(name, buf, static_cast<DWORD>(std::size(buf)));
    return n && n < std::size(buf) ? std::wstring(buf, n) : std::wstring();
}
std::wstring KnownFolder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr;
    std::wstring out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p)) && p) out = p;
    CoTaskMemFree(p);
    return out;
}
bool RegValueSet(HKEY root, const wchar_t* key, const wchar_t* name) {
    DWORD size = 0;
    return RegGetValueW(root, key, name, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, nullptr, nullptr, &size) == ERROR_SUCCESS &&
           size > sizeof(wchar_t);
}
std::wstring ErrorText(DWORD e) {
    wchar_t* msg = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, e, 0,
                   reinterpret_cast<LPWSTR>(&msg), 0, nullptr);
    std::wstring s = msg ? msg : L"error " + std::to_wstring(e);
    LocalFree(msg);
    while (!s.empty() && (s.back() == L'\n' || s.back() == L'\r' || s.back() == L' ' || s.back() == L'.')) s.pop_back();
    return s;
}

// ------------------------------------------------------------------ larp
// larp.exe from what the user picked: the exe itself, or a folder holding it (the release's Larp\ -> bin\larp.exe,
// a source build -> target\release\larp.exe).
std::wstring ResolveLarp(const std::wstring& picked) {
    const std::wstring p = CleanDir(picked);
    if (p.empty()) return {};
    if (IsFile(p)) return EndsWith(p, L".exe") ? p : std::wstring();
    for (const wchar_t* rel : {L"larp.exe", L"bin\\larp.exe", L"target\\release\\larp.exe", L"release\\larp.exe", L"Larp\\bin\\larp.exe",
                               L"larp\\target\\release\\larp.exe"})
        if (IsFile(Join(p, rel))) return Join(p, rel);
    return {};
}
// larp 1.1.8 and newer have the built-in mods\ loader; the name of its switch-off variable is in the exe.
enum class LarpKind { Missing, NoLoader, Ok };
LarpKind CheckLarp(const std::wstring& exe) {
    if (!IsFile(exe)) return LarpKind::Missing;
    std::string bytes;
    if (!ReadAll(exe, bytes, 1ll << 30)) return LarpKind::Missing;
    return bytes.find("LARP_NO_MODS") != std::string::npos ? LarpKind::Ok : LarpKind::NoLoader;
}

// ------------------------------------------------------------------ what Chiev VI needs from the PC and the game
// Chiev VI is built with the C++ runtime inside it (no Visual C++ redistributable to install). Its core needs
// Direct3D 12, DXGI and the D3D shader compiler (d3dcompiler_47.dll), all part of Windows 10 and 11. The game must
// be the build its native table and signatures are for: build 1794606036, the Xbox Series 1.0.2.1 exe, whose PE
// header date stamp is 0x6AF783D4.
constexpr std::uint32_t kGameStamp = 0x6AF783D4u;
constexpr wchar_t kGameBuild[] = L"Xbox build 1.0.2.1";
bool PeStamp(const std::wstring& exe, std::uint32_t* stamp) {
    HANDLE h = CreateFileW(exe.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    unsigned char hdr[4096] = {};
    DWORD got = 0;
    const bool read = ReadFile(h, hdr, sizeof(hdr), &got, nullptr) && got >= 0x40;
    CloseHandle(h);
    if (!read || hdr[0] != 'M' || hdr[1] != 'Z') return false;
    std::uint32_t pe = 0;
    std::memcpy(&pe, hdr + 0x3C, 4);
    if (pe + 12 > got || std::memcmp(hdr + pe, "PE\0\0", 4) != 0) return false;
    std::memcpy(stamp, hdr + pe + 8, 4);
    return true;
}
enum class GameKind { Missing, Unreadable, Other, Ok };
GameKind CheckGame(const std::wstring& dir, std::uint32_t* stamp) {
    if (!IsGameDir(dir)) return GameKind::Missing;
    if (!PeStamp(Join(dir, kExeName), stamp)) return GameKind::Unreadable;
    return *stamp == kGameStamp ? GameKind::Ok : GameKind::Other;
}
DWORD WindowsBuild(DWORD* major) {
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    OSVERSIONINFOW v{sizeof(v)};
    if (auto fn = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"))) fn(&v);
    *major = v.dwMajorVersion;
    return v.dwBuildNumber;
}
std::wstring Hex8(std::uint32_t v) {
    wchar_t b[16];
    swprintf_s(b, L"%08X", v);
    return b;
}

// ------------------------------------------------------------------ the files inside this program
struct PayloadFile {
    int id;
    const wchar_t* rel;  // under <game>\shvi
};
constexpr PayloadFile kPayload[] = {
    {IDR_SHVI_CORE, L"shvi_core.dll"},
    {IDR_TRAINER, L"plugins\\trainer.asi"},
    {IDR_NATIVES, L"natives\\1794606036.json"},
#ifdef IDR_LANG_AR
    {IDR_LANG_AR, L"lang\\ar.txt"},
    {IDR_LANG_ES, L"lang\\es.txt"},
    {IDR_LANG_FR, L"lang\\fr.txt"},
    {IDR_LANG_PT, L"lang\\pt.txt"},
    {IDR_LANG_ZH, L"lang\\zh.txt"},
#endif
};
bool Resource(int id, const void** data, std::size_t* size) {
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10) /* RT_RCDATA */);
    if (!r) return false;
    HGLOBAL g = LoadResource(nullptr, r);
    if (!g) return false;
    *data = LockResource(g);
    *size = SizeofResource(nullptr, r);
    return *data != nullptr && *size > 0;
}

// ------------------------------------------------------------------ the installer itself
enum class Kind { Info, Ok, Note, Error, Head };

struct Installer {
    std::wstring localAppData, sharedMods;
    bool force = false;
    void (*sink)(Kind, const std::wstring&, void*) = nullptr;
    void* sinkUser = nullptr;
    int errors = 0;

    void Init(const std::wstring& lad) {
        localAppData = lad.empty() ? KnownFolder(FOLDERID_LocalAppData) : lad;
        sharedMods = Join(localAppData, L"larp\\mods");
    }
    void Say(Kind k, const std::wstring& t) {
        if (k == Kind::Error) ++errors;
        if (sink) sink(k, t, sinkUser);
    }
    // Every folder this larp reads mods from, in larp's order: <root>\mods, <exe dir>\mods, %LOCALAPPDATA%\larp\mods.
    std::vector<std::wstring> ModsFolders(const std::wstring& larpExe) const {
        std::vector<std::wstring> out;
        if (!larpExe.empty()) {
            const std::wstring bin = Parent(larpExe);
            if (!Parent(bin).empty()) out.push_back(Join(Parent(bin), L"mods"));
            out.push_back(Join(bin, L"mods"));
        }
        out.push_back(sharedMods);
        return out;
    }

    // Game folders to offer: from the last install, larp's own settings, then two folders deep on every fixed drive.
    std::vector<std::wstring> FindGameDirs(const std::wstring& larpExe) const {
        std::vector<std::wstring> found;
        auto add = [&](const std::wstring& raw) {
            const std::wstring d = CleanDir(raw);
            if (!IsGameDir(d)) return;
            for (const auto& f : found)
                if (Lower(f) == Lower(d)) return;
            found.push_back(d);
        };
        add(Env(L"LARP_GAME_DIR"));
        for (const auto& m : ModsFolders(larpExe)) add(ReadDirFile(Join(m, L"shvi-game-dir.txt")));
        if (!larpExe.empty()) {
            const std::wstring bin = Parent(larpExe);
            for (const std::wstring& d : {bin, Parent(bin), Parent(Parent(bin))}) add(ReadDirFile(Join(d, L"game-dir.txt")));
        }
        wchar_t drives[512];
        const DWORD len = GetLogicalDriveStringsW(static_cast<DWORD>(std::size(drives)), drives);
        for (const wchar_t* d = drives; len && *d; d += wcslen(d) + 1) {
            if (GetDriveTypeW(d) != DRIVE_FIXED) continue;
            const std::wstring root = d;
            add(root);
            for (const auto& a : SubDirs(root)) {
                add(a);
                for (const auto& b : SubDirs(a)) add(b);
            }
        }
        return found;
    }

    static bool GameRunning() {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) return false;
        PROCESSENTRY32W pe{sizeof(pe)};
        bool running = false;
        for (BOOL ok = Process32FirstW(snap, &pe); ok && !running; ok = Process32NextW(snap, &pe)) {
            const std::wstring n = Lower(pe.szExeFile);
            running = n == L"larp.exe" || n == L"game_scarlett_master.exe";
        }
        CloseHandle(snap);
        return running;
    }
    // What the last install wrote down.
    std::wstring KnownGame() const { return ReadDirFile(Join(sharedMods, L"shvi-game-dir.txt")); }
    std::wstring KnownLarp(const std::wstring& game) const {
        return game.empty() ? std::wstring() : ReadDirFile(Join(game, std::wstring(L"shvi\\") + kLarpFile));
    }

    // Windows, its Direct3D 12 files and the game's version. True when nothing is missing.
    bool Requirements(const std::wstring& game) {
        Say(Kind::Head, L"What Chiev VI needs:");
        bool ok = true;
        DWORD major = 0;
        const DWORD build = WindowsBuild(&major);
        if (major >= 10) Say(Kind::Ok, L"Windows " + std::wstring(build >= 22000 ? L"11" : L"10") + L", 64-bit (build " + std::to_wstring(build) + L")");
        else { Say(Kind::Error, L"Chiev VI needs Windows 10 or 11 (64-bit)."); ok = false; }
        wchar_t sys[MAX_PATH] = {};
        GetSystemDirectoryW(sys, MAX_PATH);
        std::wstring missing;
        for (const wchar_t* f : {L"d3d12.dll", L"dxgi.dll", L"d3dcompiler_47.dll"})
            if (!IsFile(Join(sys, f))) missing += (missing.empty() ? L"" : L", ") + std::wstring(f);
        if (missing.empty()) Say(Kind::Ok, L"DirectX 12 files (d3d12, dxgi, d3dcompiler_47)");
        else { Say(Kind::Error, L"Windows files missing: " + missing + L". Run Windows Update, then try again."); ok = false; }
        Say(Kind::Ok, L"no Visual C++ runtime needed (it is built into Chiev VI)");
        std::uint32_t stamp = 0;
        switch (CheckGame(game, &stamp)) {
        case GameKind::Ok: Say(Kind::Ok, std::wstring(L"game version: ") + kGameBuild + L" (the one Chiev VI is made for)"); break;
        case GameKind::Other:
            Say(Kind::Error, std::wstring(L"your game is a different version (") + Hex8(stamp) + L"). Chiev VI only works with " + kGameBuild +
                                 L" (" + Hex8(kGameStamp) + L").");
            ok = false;
            break;
        case GameKind::Unreadable: Say(Kind::Error, L"could not read the version of game_scarlett_master.exe (is the file complete?)"); ok = false; break;
        case GameKind::Missing: break;  // said by the caller
        }
        return ok;
    }

    bool Check(const std::wstring& game, const std::wstring& larpPicked) {
        bool okAll = Requirements(game);
        Say(Kind::Head, L"What is installed:");
        if (IsGameDir(game)) Say(Kind::Ok, L"game folder: " + game);
        else { Say(Kind::Error, L"no game folder (pick the one with game_scarlett_master.exe)"); okAll = false; }
        if (IsGameDir(game)) {
            for (const wchar_t* f : {L"shvi\\plugins\\trainer.asi", L"shvi\\shvi_core.dll"}) {
                if (IsFile(Join(game, f))) Say(Kind::Ok, std::wstring(f) + L" in the game folder");
                else { Say(Kind::Error, std::wstring(f) + L" missing from the game folder: press Install"); okAll = false; }
            }
        }
        std::wstring larp = ResolveLarp(larpPicked);
        if (larp.empty()) larp = KnownLarp(game);
        const LarpKind lk = CheckLarp(larp);
        if (lk == LarpKind::Missing) { Say(Kind::Error, L"no larp.exe picked"); okAll = false; }
        else if (lk == LarpKind::NoLoader) {
            Say(Kind::Error, L"this larp.exe has no mods loader: Chiev VI needs larp 1.1.8 or newer (" + larp + L")");
            okAll = false;
        } else {
            Say(Kind::Ok, L"larp: " + larp);
            bool core = false;
            for (const auto& m : ModsFolders(larp)) {
                if (!IsFile(Join(m, L"shvi_core.dll"))) continue;
                Say(core ? Kind::Note : Kind::Ok, L"shvi_core.dll in " + m + (core ? L" (a second copy: larp uses the first one)" : L""));
                core = true;
            }
            if (!core) { Say(Kind::Error, L"shvi_core.dll is in none of this larp's mods folders: press Install"); okAll = false; }
        }
        for (const wchar_t* v : {L"SHVI_LOAD_DLLS", L"LARP_LOAD_DLLS"}) {
            if (RegValueSet(HKEY_CURRENT_USER, L"Environment", v) ||
                RegValueSet(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Environment", v))
                Say(Kind::Note, std::wstring(v) +
                                    L" is set in your Windows settings: that is the old patched-launcher way, and it turns the "
                                    L"mods-folder start off. Remove it (Start > \"Edit environment variables for your account\").");
        }
        if (IsGameDir(game)) {
            const std::wstring log = Join(game, L"shvi\\shvi.log");
            std::string bytes;
            if (IsFile(log) && ReadAll(log, bytes)) {
                std::string ready, why;
                std::size_t pos = 0;
                while (pos < bytes.size()) {
                    std::size_t end = bytes.find('\n', pos);
                    if (end == std::string::npos) end = bytes.size();
                    const std::string line = bytes.substr(pos, end - pos);
                    if (line.find("ready:") != std::string::npos) ready = line;
                    for (const char* w : {"refused", "staying inert", "failed", "unsupported"})
                        if (line.find(w) != std::string::npos) why = line;
                    pos = end + 1;
                }
                if (!ready.empty()) Say(Kind::Ok, L"last start: Chiev VI was ready");
                else if (!why.empty()) Say(Kind::Error, L"last start: " + CleanDir(Widen(why)));
                else Say(Kind::Note, L"last start: no result in shvi\\shvi.log yet");
            } else {
                Say(Kind::Note, L"Chiev VI has not started yet (no shvi\\shvi.log). Start the game once, then press Check.");
            }
        }
        return okAll;
    }

    bool Install(const std::wstring& game, const std::wstring& larpPicked) {
        errors = 0;
        if (GameRunning() && !force) {
            Say(Kind::Error, L"The game (larp) is running. Close it first, then press Install again.");
            return false;
        }
        if (!IsGameDir(game)) {
            Say(Kind::Error, L"There is no game_scarlett_master.exe in " + (game.empty() ? std::wstring(L"(no folder picked)") : game) +
                                 L". Pick the folder that has it.");
            return false;
        }
        const std::wstring larp = ResolveLarp(larpPicked);
        const LarpKind lk = CheckLarp(larp);
        if (lk == LarpKind::Missing) {
            Say(Kind::Error, L"No larp.exe found in " + (larpPicked.empty() ? std::wstring(L"(nothing picked)") : larpPicked) +
                                 L". Pick your larp.exe, or your larp folder (the release's Larp folder, or your source build).");
            return false;
        }
        if (lk == LarpKind::NoLoader) {
            Say(Kind::Error, L"This larp.exe has no mods loader: Chiev VI needs larp 1.1.8 or newer. Update larp, then try again. (" + larp + L")");
            return false;
        }
        if (!Requirements(game)) {
            Say(Kind::Error, L"Nothing was installed: fix the lines marked above first.");
            return false;
        }
        Say(Kind::Head, L"Installing ...");
        Say(Kind::Info, L"game: " + game);
        Say(Kind::Info, L"larp: " + larp);
        // 1. The menu, languages, native table and the core's own copy -> <game>\shvi (settings and logs stay).
        const std::wstring dest = Join(game, L"shvi");
        int put = 0;
        for (const PayloadFile& f : kPayload) {
            const void* data = nullptr;
            std::size_t size = 0;
            if (!Resource(f.id, &data, &size)) { Say(Kind::Error, std::wstring(L"this installer is damaged: ") + f.rel + L" is missing in it"); continue; }
            if (const DWORD e = WriteAll(Join(dest, f.rel), data, size)) {
                Say(Kind::Error, L"could not write " + Join(dest, f.rel) + L": " + ErrorText(e) +
                                     (e == ERROR_ACCESS_DENIED ? L" (right click the installer > Run as administrator)" : L""));
                continue;
            }
            ++put;
        }
        if (put == static_cast<int>(std::size(kPayload))) Say(Kind::Ok, L"menu and languages -> " + dest);
        if (const DWORD e = WriteText(Join(dest, kLarpFile), larp)) Say(Kind::Note, L"could not note the larp picked: " + ErrorText(e));
        // 2. The core -> <exe dir>\mods, and over any older copy in larp's other mods folders (the first one found wins).
        const void* core = nullptr;
        std::size_t coreSize = 0;
        if (Resource(IDR_SHVI_CORE, &core, &coreSize)) {
            const std::wstring main = Join(Parent(larp), L"mods");
            for (const auto& m : ModsFolders(larp)) {
                const bool isMain = Lower(m) == Lower(main);
                if (!isMain && !IsFile(Join(m, L"shvi_core.dll"))) continue;
                if (const DWORD e = WriteAll(Join(m, L"shvi_core.dll"), core, coreSize)) {
                    Say(Kind::Error, L"could not write " + Join(m, L"shvi_core.dll") + L": " + ErrorText(e) +
                                         (e == ERROR_ACCESS_DENIED ? L" (right click the installer > Run as administrator)" : L""));
                    continue;
                }
                WriteText(Join(m, L"shvi-game-dir.txt"), game);
                Say(Kind::Ok, isMain ? L"core -> " + m : L"older core replaced in " + m);
            }
            // Check and the next install find the game from here.
            MakeDirs(sharedMods);
            WriteText(Join(sharedMods, L"shvi-game-dir.txt"), game);
        }
        // 3. Common mix-ups from manual installs: the menu in a mods folder, or files loose in the game or larp folder.
        std::vector<std::wstring> suspects;
        for (const auto& m : ModsFolders(larp)) suspects.push_back(Join(m, L"trainer.asi"));
        suspects.push_back(Join(game, L"mods\\trainer.asi"));
        suspects.push_back(Join(game, L"trainer.asi"));
        suspects.push_back(Join(game, L"shvi_core.dll"));
        suspects.push_back(Join(Parent(larp), L"shvi_core.dll"));
        const std::wstring moved = Join(dest, L"misplaced-files");
        for (const auto& s : suspects) {
            if (!IsFile(s)) continue;
            MakeDirs(moved);
            const std::wstring to = Join(moved, Leaf(Parent(s)) + L"-" + Leaf(s));
            if (MoveFileExW(s.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED))
                Say(Kind::Note, L"moved a misplaced " + Leaf(s) + L" out of the way: " + s + L" -> " + to);
            else Say(Kind::Note, L"a misplaced " + Leaf(s) + L" is in " + Parent(s) + L": delete it by hand.");
        }
        if (IsDir(Join(dest, L"shvi")))
            Say(Kind::Note, dest + L"\\shvi is a leftover from a manual install (a shvi folder inside shvi). It is not used; you can delete it.");
        const int installErrors = errors;
        Check(game, larp);
        return installErrors == 0;
    }

    bool Uninstall(const std::wstring& gamePicked, const std::wstring& larpPicked) {
        errors = 0;
        if (GameRunning() && !force) {
            Say(Kind::Error, L"The game (larp) is running. Close it first, then press Uninstall again.");
            return false;
        }
        const std::wstring g = IsGameDir(gamePicked) ? gamePicked : KnownGame();
        std::wstring larp = ResolveLarp(larpPicked);
        if (larp.empty()) larp = KnownLarp(g);
        Say(Kind::Head, L"Taking Chiev VI out ...");
        for (const auto& m : ModsFolders(larp)) {
            for (const wchar_t* f : {L"shvi_core.dll", L"shvi-game-dir.txt"}) {
                const std::wstring p = Join(m, f);
                if (!IsFile(p)) continue;
                if (DeleteFileW(p.c_str())) Say(Kind::Ok, L"removed " + p);
                else Say(Kind::Error, L"could not remove " + p + L": " + ErrorText(GetLastError()));
            }
        }
        if (IsGameDir(g)) {
            for (const std::wstring f : {std::wstring(L"shvi\\plugins\\trainer.asi"), std::wstring(L"shvi\\shvi_core.dll"),
                                         std::wstring(L"shvi\\") + kLarpFile}) {
                const std::wstring p = Join(g, f);
                if (!IsFile(p)) continue;
                if (DeleteFileW(p.c_str())) Say(Kind::Ok, L"removed " + p);
                else Say(Kind::Error, L"could not remove " + p + L": " + ErrorText(GetLastError()));
            }
            Say(Kind::Info, L"Your Chiev VI settings and logs stay in " + g + L"\\shvi (delete that folder too if you want).");
        }
        if (!errors) Say(Kind::Ok, L"Chiev VI is off. The game runs as before.");
        return errors == 0;
    }
};

// ------------------------------------------------------------------ without a window (tests)
struct Headless {
    HANDLE log = INVALID_HANDLE_VALUE;
    static void Sink(Kind k, const std::wstring& t, void* user) {
        auto* self = static_cast<Headless*>(user);
        const wchar_t* tag = k == Kind::Ok ? L"  OK    " : k == Kind::Note ? L"  NOTE  " : k == Kind::Error ? L"  ERROR " : L"";
        const std::string line = Narrow(tag + t) + "\r\n";
        DWORD put = 0;
        if (self->log != INVALID_HANDLE_VALUE) WriteFile(self->log, line.data(), static_cast<DWORD>(line.size()), &put, nullptr);
        HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
        if (out && out != INVALID_HANDLE_VALUE) WriteFile(out, line.data(), static_cast<DWORD>(line.size()), &put, nullptr);
    }
};
int RunHeadless(int argc, wchar_t** argv) {
    std::wstring action = L"install", game, larp, lad, logPath;
    bool force = false;
    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        auto next = [&]() { return i + 1 < argc ? std::wstring(argv[++i]) : std::wstring(); };
        if (a == L"--action") action = Lower(next());
        else if (a == L"--game") game = CleanDir(next());
        else if (a == L"--larp") larp = CleanDir(next());
        else if (a == L"--localappdata") lad = CleanDir(next());
        else if (a == L"--log") logPath = next();
        else if (a == L"--force") force = true;
    }
    AttachConsole(ATTACH_PARENT_PROCESS);
    Headless h;
    if (!logPath.empty())
        h.log = CreateFileW(logPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    Installer ins;
    ins.Init(lad);
    ins.force = force;
    ins.sink = &Headless::Sink;
    ins.sinkUser = &h;
    bool ok = false;
    if (action == L"uninstall") ok = ins.Uninstall(game, larp);
    else if (action == L"check") ok = ins.Check(game.empty() ? ins.KnownGame() : game, larp);
    else ok = ins.Install(game, larp);
    if (h.log != INVALID_HANDLE_VALUE) CloseHandle(h.log);
    return ok ? 0 : 1;
}

// ------------------------------------------------------------------ the window
enum : int {
    IDC_GAME = 100, IDC_BROWSE, IDC_STATUS, IDC_LARP, IDC_LARPEXE, IDC_LARPDIR, IDC_LARPSTATUS,
    IDC_INSTALL, IDC_UNINSTALL, IDC_CHECK, IDC_LOG, IDC_CLOSE, IDC_LINK
};
constexpr UINT WM_APP_SEARCH = WM_APP + 1;

struct Ui {
    HWND wnd = nullptr, game = nullptr, status = nullptr, larp = nullptr, larpStatus = nullptr, log = nullptr;
    HFONT font = nullptr, bold = nullptr, big = nullptr;
    int dpi = 96;
    bool gameOk = false, larpOk = false;
    Installer ins;
    int S(int v) const { return MulDiv(v, dpi, 96); }
};
Ui g_ui;

void AppendLog(Kind k, const std::wstring& t, void*) {
    const wchar_t* tag = k == Kind::Ok ? L"\x2714  " : k == Kind::Note ? L"\x2139  " : k == Kind::Error ? L"\x2716  " : L"";
    const std::wstring line = (k == Kind::Head ? L"\r\n" : L"") + std::wstring(tag) + t + L"\r\n";
    const int len = GetWindowTextLengthW(g_ui.log);
    SendMessageW(g_ui.log, EM_SETSEL, len, len);
    SendMessageW(g_ui.log, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(line.c_str()));
}
std::wstring Text(HWND c) {
    const int n = GetWindowTextLengthW(c);
    std::wstring s(static_cast<std::size_t>(n) + 1, L'\0');
    GetWindowTextW(c, s.data(), n + 1);
    s.resize(static_cast<std::size_t>(n));
    return CleanDir(s);
}
void UpdateStatus() {
    const std::wstring d = Text(g_ui.game);
    std::uint32_t stamp = 0;
    const GameKind gk = CheckGame(d, &stamp);
    g_ui.gameOk = gk == GameKind::Ok;
    if (g_ui.gameOk) SetWindowTextW(g_ui.status, (std::wstring(L"\x2714  Game found: ") + kGameBuild + L", the version Chiev VI is made for.").c_str());
    else if (d.empty()) SetWindowTextW(g_ui.status, L"Pick your game folder with Browse (the folder that has game_scarlett_master.exe).");
    else if (gk == GameKind::Other)
        SetWindowTextW(g_ui.status, (L"\x2716  This game is a different version (" + Hex8(stamp) + L"). Chiev VI only works with " + kGameBuild + L".").c_str());
    else if (gk == GameKind::Unreadable) SetWindowTextW(g_ui.status, L"\x2716  Could not read game_scarlett_master.exe (is the file complete?).");
    else SetWindowTextW(g_ui.status, L"\x2716  No game_scarlett_master.exe in that folder. Use Browse to pick the right one.");

    const std::wstring lp = Text(g_ui.larp);
    const std::wstring exe = ResolveLarp(lp);
    const LarpKind lk = CheckLarp(exe);
    g_ui.larpOk = lk == LarpKind::Ok;
    if (lp.empty()) SetWindowTextW(g_ui.larpStatus, L"Pick your larp.exe, or your larp folder (the release's Larp folder, or your source build).");
    else if (lk == LarpKind::Missing) SetWindowTextW(g_ui.larpStatus, L"\x2716  No larp.exe there. Pick larp.exe itself, or the folder that has it.");
    else if (lk == LarpKind::NoLoader) SetWindowTextW(g_ui.larpStatus, L"\x2716  This larp is too old (no mods loader). Chiev VI needs larp 1.1.8 or newer.");
    else SetWindowTextW(g_ui.larpStatus, (L"\x2714  larp found: " + exe).c_str());
    EnableWindow(GetDlgItem(g_ui.wnd, IDC_INSTALL), g_ui.gameOk && g_ui.larpOk);
    InvalidateRect(g_ui.status, nullptr, TRUE);
    InvalidateRect(g_ui.larpStatus, nullptr, TRUE);
}
std::wstring PickPath(bool folder, const wchar_t* title) {
    std::wstring out;
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return out;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | (folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST));
    dlg->SetTitle(title);
    if (!folder) {
        const COMDLG_FILTERSPEC filter[] = {{L"larp.exe", L"larp*.exe"}, {L"Programs (*.exe)", L"*.exe"}};
        dlg->SetFileTypes(2, filter);
    }
    if (SUCCEEDED(dlg->Show(g_ui.wnd))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item))) {
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                out = path;
                CoTaskMemFree(path);
            }
            item->Release();
        }
    }
    dlg->Release();
    return out;
}

HWND Make(const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id, DWORD ex = 0, HFONT f = nullptr) {
    HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, g_ui.S(x), g_ui.S(y), g_ui.S(w), g_ui.S(h), g_ui.wnd,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
    SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(f ? f : g_ui.font), TRUE);
    return c;
}

LRESULT CALLBACK WndProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        g_ui.wnd = wnd;
        HDC dc = GetDC(wnd);
        g_ui.dpi = GetDeviceCaps(dc, LOGPIXELSY);
        ReleaseDC(wnd, dc);
        auto mk = [](int pt, int weight) {
            return CreateFontW(-MulDiv(pt, g_ui.dpi, 72), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        };
        g_ui.font = mk(9, FW_NORMAL);
        g_ui.bold = mk(9, FW_SEMIBOLD);
        g_ui.big = mk(16, FW_BOLD);
        Make(L"STATIC", L"Chiev VI " CHIEV_VERSION_W, 0, 16, 12, 560, 34, -1, 0, g_ui.big);
        Make(L"STATIC",
             L"Free mod menu for GTA VI story mode, for larp 1.1.8 or newer. Point this installer at your game and at your larp; "
             L"it puts the menu in the right places. Nothing is downloaded or sent anywhere.",
             0, 16, 50, 568, 36, -1);
        // Step 1: the game.
        Make(L"STATIC", L"1.  Your game folder (the one with game_scarlett_master.exe in it):", 0, 16, 96, 568, 18, -1, 0, g_ui.bold);
        g_ui.game = Make(L"COMBOBOX", L"", CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL | WS_TABSTOP, 16, 116, 466, 200, IDC_GAME);
        Make(L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, 490, 115, 94, 26, IDC_BROWSE);
        g_ui.status = Make(L"STATIC", L"Looking for your game...", SS_PATHELLIPSIS, 16, 146, 568, 18, IDC_STATUS);
        // Step 2: larp.
        Make(L"STATIC", L"2.  Your larp: pick larp.exe, or your larp folder (release or source build):", 0, 16, 178, 568, 18, -1, 0, g_ui.bold);
        g_ui.larp = Make(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 16, 198, 356, 24, IDC_LARP, WS_EX_CLIENTEDGE);
        Make(L"BUTTON", L"Pick larp.exe...", BS_PUSHBUTTON | WS_TABSTOP, 380, 197, 102, 26, IDC_LARPEXE);
        Make(L"BUTTON", L"Pick folder...", BS_PUSHBUTTON | WS_TABSTOP, 490, 197, 94, 26, IDC_LARPDIR);
        g_ui.larpStatus = Make(L"STATIC", L"", SS_PATHELLIPSIS, 16, 228, 568, 18, IDC_LARPSTATUS);
        // Step 3: install.
        Make(L"STATIC", L"3.", 0, 16, 266, 20, 18, -1, 0, g_ui.bold);
        Make(L"BUTTON", L"Install", BS_DEFPUSHBUTTON | WS_TABSTOP, 40, 258, 150, 34, IDC_INSTALL, 0, g_ui.bold);
        Make(L"BUTTON", L"Uninstall", BS_PUSHBUTTON | WS_TABSTOP, 200, 258, 110, 34, IDC_UNINSTALL);
        Make(L"BUTTON", L"Check", BS_PUSHBUTTON | WS_TABSTOP, 320, 258, 110, 34, IDC_CHECK);
        g_ui.log = Make(L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_TABSTOP, 16, 304, 568, 170, IDC_LOG, WS_EX_CLIENTEDGE);
        Make(L"STATIC", L"github.com/Lechefdev/chiev-vi  \x00B7  free and open source (GPL-3.0)  \x00B7  story mode only", 0, 16, 488, 460, 18, IDC_LINK);
        Make(L"BUTTON", L"Close", BS_PUSHBUTTON | WS_TABSTOP, 490, 482, 94, 28, IDC_CLOSE);
        g_ui.ins.sink = &AppendLog;
        AppendLog(Kind::Info, L"After installing: close this, start larp as usual, load your story save, press F4.", nullptr);
        AppendLog(Kind::Info, L"Not working? Start the game once, open this installer again and press Check.", nullptr);
        PostMessageW(wnd, WM_APP_SEARCH, 0, 0);
        return 0;
    }
    case WM_APP_SEARCH: {
        HCURSOR old = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
        // What the last install used comes first; then a search for the game. larp is never guessed: the user picks it.
        const std::wstring knownGame = g_ui.ins.KnownGame();
        const std::wstring knownLarp = g_ui.ins.KnownLarp(knownGame);
        std::vector<std::wstring> dirs = g_ui.ins.FindGameDirs(knownLarp);
        if (IsGameDir(knownGame)) {
            dirs.erase(std::remove_if(dirs.begin(), dirs.end(), [&](const std::wstring& d) { return Lower(d) == Lower(knownGame); }), dirs.end());
            dirs.insert(dirs.begin(), knownGame);
        }
        for (const auto& d : dirs) SendMessageW(g_ui.game, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(d.c_str()));
        if (!dirs.empty()) SendMessageW(g_ui.game, CB_SETCURSEL, 0, 0);
        if (IsFile(knownLarp)) SetWindowTextW(g_ui.larp, knownLarp.c_str());
        SetCursor(old);
        UpdateStatus();
        if (dirs.size() > 1 && g_ui.gameOk) SetWindowTextW(g_ui.status, L"\x2714  Found more than one game folder: check the one above (click the arrow to change it).");
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HWND c = reinterpret_cast<HWND>(lp);
        HDC dc = reinterpret_cast<HDC>(wp);
        if (c == g_ui.log) break;
        SetBkMode(dc, TRANSPARENT);
        if (c == g_ui.status) SetTextColor(dc, g_ui.gameOk ? RGB(0, 128, 60) : RGB(190, 40, 40));
        if (c == g_ui.larpStatus) SetTextColor(dc, g_ui.larpOk ? RGB(0, 128, 60) : RGB(190, 40, 40));
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
    }
    case WM_COMMAND: {
        const int id = LOWORD(wp);
        const int code = HIWORD(wp);
        if (id == IDC_GAME && (code == CBN_EDITCHANGE || code == CBN_SELCHANGE)) {
            if (code == CBN_SELCHANGE) {
                const LRESULT i = SendMessageW(g_ui.game, CB_GETCURSEL, 0, 0);
                if (i != CB_ERR) {
                    wchar_t buf[MAX_PATH * 2] = {};
                    SendMessageW(g_ui.game, CB_GETLBTEXT, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(buf));
                    SetWindowTextW(g_ui.game, buf);
                }
            }
            UpdateStatus();
        } else if (id == IDC_LARP && code == EN_CHANGE) {
            UpdateStatus();
        } else if (id == IDC_BROWSE) {
            const std::wstring p = PickPath(true, L"Pick your GTA VI folder (the one with game_scarlett_master.exe in it)");
            if (!p.empty()) SetWindowTextW(g_ui.game, p.c_str());
            UpdateStatus();
        } else if (id == IDC_LARPEXE) {
            const std::wstring p = PickPath(false, L"Pick your larp.exe");
            if (!p.empty()) SetWindowTextW(g_ui.larp, p.c_str());
        } else if (id == IDC_LARPDIR) {
            const std::wstring p = PickPath(true, L"Pick your larp folder (the release's Larp folder, or your larp source build)");
            if (!p.empty()) SetWindowTextW(g_ui.larp, p.c_str());
        } else if (id == IDC_INSTALL) {
            SetWindowTextW(g_ui.log, L"");
            HCURSOR old = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
            const bool ok = g_ui.ins.Install(Text(g_ui.game), Text(g_ui.larp));
            SetCursor(old);
            if (ok)
                MessageBoxW(wnd,
                            L"Chiev VI is installed!\n\n1. Start larp the way you always do.\n2. Load your story save.\n"
                            L"3. Press F4 (controller: RB + D-pad left) for the menu.\n\nNot working? Start the game once, then open "
                            L"this installer again and press Check.",
                            kTitle, MB_OK | MB_ICONINFORMATION);
            else MessageBoxW(wnd, L"Something went wrong: read the lines marked \x2716 in the box below.", kTitle, MB_OK | MB_ICONWARNING);
        } else if (id == IDC_UNINSTALL) {
            if (MessageBoxW(wnd, L"Take Chiev VI out? Your settings and logs are kept.", kTitle, MB_YESNO | MB_ICONQUESTION) == IDYES) {
                SetWindowTextW(g_ui.log, L"");
                g_ui.ins.Uninstall(Text(g_ui.game), Text(g_ui.larp));
            }
        } else if (id == IDC_CHECK) {
            SetWindowTextW(g_ui.log, L"");
            std::wstring g = Text(g_ui.game);
            if (!IsGameDir(g)) g = g_ui.ins.KnownGame();
            g_ui.ins.Check(g, Text(g_ui.larp));
        } else if (id == IDC_CLOSE) {
            DestroyWindow(wnd);
        }
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(wnd, msg, wp, lp);
}

int RunWindow(HINSTANCE inst, int show) {
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    g_ui.ins.Init(L"");
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hIconSm = wc.hIcon;
    wc.lpszClassName = L"ChievViSetup";
    RegisterClassExW(&wc);
    HDC dc = GetDC(nullptr);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(nullptr, dc);
    RECT r{0, 0, MulDiv(600, dpi, 96), MulDiv(524, dpi, 96)};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&r, style, FALSE);
    const int w = r.right - r.left, h = r.bottom - r.top;
    HWND wnd = CreateWindowExW(0, wc.lpszClassName, kTitle, style, (GetSystemMetrics(SM_CXSCREEN) - w) / 2,
                               (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h, nullptr, nullptr, inst, nullptr);
    ShowWindow(wnd, show);
    UpdateWindow(wnd);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (IsDialogMessageW(wnd, &m)) continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    const int rc = argv && argc > 1 ? RunHeadless(argc, argv) : RunWindow(inst, show);
    if (argv) LocalFree(argv);
    CoUninitialize();
    return rc;
}
