// GENERIC. Crash reports: starts shvi_crash.exe and installs the unhandled-exception filter
// that hands a crash to it.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace shvi::crash {

struct GuardOptions {
    std::wstring helperPath;
    std::wstring shviDir;
    std::vector<std::wstring> logDirs;
    const void* titleBase = nullptr;
    std::uint64_t titleSize = 0;
    std::wstring titleName;
    std::wstring titleVersion;
    std::wstring coreVersion;
    bool ui = true;
};

// Returns false if the helper did not start or the filter hook failed; nothing is installed then.
bool InstallGuard(const GuardOptions& options, std::string* error);

}  // namespace shvi::crash
