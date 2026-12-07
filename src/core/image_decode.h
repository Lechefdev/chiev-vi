// GENERIC (Windows). Picture files (PNG, JPEG, WebP: whatever Windows Imaging Component reads) decoded to
// straight-alpha RGBA8 on one background thread, for the overlay's UI_DRAW_IMAGE textures. Pictures are
// scaled down so the longer side is at most kMaxSide pixels (menu cards never need more).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace shvi::imgdec {

inline constexpr std::uint32_t kMaxSide = 384;

struct Pixels {
    std::vector<std::uint8_t> rgba;  // w * h * 4, rows top to bottom
    std::uint32_t w = 0, h = 0;
};

enum class State { Pending, Ready, Failed };

// Non-blocking. The first call queues the decode; Ready moves the pixels into *out once (a later call
// queues the file again); Failed stays failed (unreadable or not a picture).
State Request(const std::string& utf8Path, Pixels* out);

}  // namespace shvi::imgdec
