// Arabic for a left-to-right text renderer (ImGui draws code points as they come, without shaping or
// bidirectional order). Shape() picks each letter's joined form from the Arabic Presentation Forms-B block
// (isolated, final, initial, medial; lam-alef ligatures), then puts the line in visual order: the whole line
// reversed, with runs of Latin letters and digits kept left to right. Good enough for menu text.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace trainer::arabic {

struct Forms {
    char32_t base, isolated, final, initial, medial;  // 0 = no such form (right-joining letters have no initial/medial)
};
inline constexpr Forms kForms[] = {
    {0x0621, 0xFE80, 0, 0, 0},          {0x0622, 0xFE81, 0xFE82, 0, 0},     {0x0623, 0xFE83, 0xFE84, 0, 0},
    {0x0624, 0xFE85, 0xFE86, 0, 0},     {0x0625, 0xFE87, 0xFE88, 0, 0},     {0x0626, 0xFE89, 0xFE8A, 0xFE8B, 0xFE8C},
    {0x0627, 0xFE8D, 0xFE8E, 0, 0},     {0x0628, 0xFE8F, 0xFE90, 0xFE91, 0xFE92}, {0x0629, 0xFE93, 0xFE94, 0, 0},
    {0x062A, 0xFE95, 0xFE96, 0xFE97, 0xFE98}, {0x062B, 0xFE99, 0xFE9A, 0xFE9B, 0xFE9C}, {0x062C, 0xFE9D, 0xFE9E, 0xFE9F, 0xFEA0},
    {0x062D, 0xFEA1, 0xFEA2, 0xFEA3, 0xFEA4}, {0x062E, 0xFEA5, 0xFEA6, 0xFEA7, 0xFEA8}, {0x062F, 0xFEA9, 0xFEAA, 0, 0},
    {0x0630, 0xFEAB, 0xFEAC, 0, 0},     {0x0631, 0xFEAD, 0xFEAE, 0, 0},     {0x0632, 0xFEAF, 0xFEB0, 0, 0},
    {0x0633, 0xFEB1, 0xFEB2, 0xFEB3, 0xFEB4}, {0x0634, 0xFEB5, 0xFEB6, 0xFEB7, 0xFEB8}, {0x0635, 0xFEB9, 0xFEBA, 0xFEBB, 0xFEBC},
    {0x0636, 0xFEBD, 0xFEBE, 0xFEBF, 0xFEC0}, {0x0637, 0xFEC1, 0xFEC2, 0xFEC3, 0xFEC4}, {0x0638, 0xFEC5, 0xFEC6, 0xFEC7, 0xFEC8},
    {0x0639, 0xFEC9, 0xFECA, 0xFECB, 0xFECC}, {0x063A, 0xFECD, 0xFECE, 0xFECF, 0xFED0}, {0x0641, 0xFED1, 0xFED2, 0xFED3, 0xFED4},
    {0x0642, 0xFED5, 0xFED6, 0xFED7, 0xFED8}, {0x0643, 0xFED9, 0xFEDA, 0xFEDB, 0xFEDC}, {0x0644, 0xFEDD, 0xFEDE, 0xFEDF, 0xFEE0},
    {0x0645, 0xFEE1, 0xFEE2, 0xFEE3, 0xFEE4}, {0x0646, 0xFEE5, 0xFEE6, 0xFEE7, 0xFEE8}, {0x0647, 0xFEE9, 0xFEEA, 0xFEEB, 0xFEEC},
    {0x0648, 0xFEED, 0xFEEE, 0, 0},     {0x0649, 0xFEEF, 0xFEF0, 0, 0},     {0x064A, 0xFEF1, 0xFEF2, 0xFEF3, 0xFEF4},
    {0x067E, 0xFB56, 0xFB57, 0xFB58, 0xFB59}, {0x0686, 0xFB7A, 0xFB7B, 0xFB7C, 0xFB7D}, {0x0698, 0xFB8A, 0xFB8B, 0, 0},
    {0x06A9, 0xFB8E, 0xFB8F, 0xFB90, 0xFB91}, {0x06AF, 0xFB92, 0xFB93, 0xFB94, 0xFB95}, {0x06CC, 0xFBFC, 0xFBFD, 0xFBFE, 0xFBFF},
};
inline const Forms* Find(char32_t c) {
    for (const Forms& f : kForms)
        if (f.base == c) return &f;
    return nullptr;
}
inline bool Transparent(char32_t c) { return (c >= 0x064B && c <= 0x065F) || c == 0x0670; }  // harakat
inline bool IsArabic(char32_t c) { return (c >= 0x0600 && c <= 0x06FF) || (c >= 0xFB50 && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFF); }
// joins to the letter after it (in logical order)
inline bool JoinsNext(char32_t c) {
    if (c == 0x0640) return true;  // tatweel
    const Forms* f = Find(c);
    return f && f->initial;
}
// joins to the letter before it
inline bool JoinsPrev(char32_t c) {
    if (c == 0x0640) return true;
    const Forms* f = Find(c);
    return f && f->final;
}

inline std::u32string Decode(const std::string& s) {
    std::u32string out;
    for (std::size_t i = 0; i < s.size();) {
        const unsigned char b = static_cast<unsigned char>(s[i]);
        char32_t c = b;
        int n = 0;
        if (b >= 0xF0) { c = b & 0x07; n = 3; }
        else if (b >= 0xE0) { c = b & 0x0F; n = 2; }
        else if (b >= 0xC0) { c = b & 0x1F; n = 1; }
        ++i;
        for (int k = 0; k < n && i < s.size(); ++k, ++i) c = (c << 6) | (static_cast<unsigned char>(s[i]) & 0x3F);
        out.push_back(c);
    }
    return out;
}
inline std::string Encode(const std::u32string& s) {
    std::string out;
    for (char32_t c : s) {
        if (c < 0x80) out.push_back(static_cast<char>(c));
        else if (c < 0x800) { out.push_back(static_cast<char>(0xC0 | (c >> 6))); out.push_back(static_cast<char>(0x80 | (c & 0x3F))); }
        else if (c < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (c >> 12)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (c >> 18)));
            out.push_back(static_cast<char>(0x80 | ((c >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        }
    }
    return out;
}

// Arabic letters still in their base (unshaped) form: text already shaped (presentation forms only) is
// left as it is, so shaping twice does not reverse it back.
inline bool HasArabic(const std::string& s) {
    for (char32_t c : Decode(s))
        if (c >= 0x0600 && c <= 0x06FF) return true;
    return false;
}

// Joined forms, still in logical (reading) order.
inline std::u32string Join(const std::u32string& in) {
    std::u32string out;
    const std::size_t n = in.size();
    auto prevLetter = [&](std::size_t i) -> char32_t {
        while (i-- > 0)
            if (!Transparent(in[i])) return in[i];
        return 0;
    };
    auto nextIndex = [&](std::size_t i) -> std::size_t {
        for (++i; i < n; ++i)
            if (!Transparent(in[i])) return i;
        return n;
    };
    for (std::size_t i = 0; i < n; ++i) {
        const char32_t c = in[i];
        const Forms* f = Find(c);
        if (!f) { out.push_back(c); continue; }
        const char32_t p = prevLetter(i);
        const bool joinPrev = p && JoinsNext(p) && f->final;
        const std::size_t ni = nextIndex(i);
        const char32_t nx = ni < n ? in[ni] : 0;
        // lam + alef: one ligature
        if (c == 0x0644 && (nx == 0x0622 || nx == 0x0623 || nx == 0x0625 || nx == 0x0627)) {
            const char32_t iso = nx == 0x0622 ? 0xFEF5 : nx == 0x0623 ? 0xFEF7 : nx == 0x0625 ? 0xFEF9 : 0xFEFB;
            out.push_back(joinPrev ? iso + 1 : iso);
            for (std::size_t k = i + 1; k < ni; ++k) out.push_back(in[k]);  // harakat between them
            i = ni;
            continue;
        }
        const bool joinNext = f->initial && nx && JoinsPrev(nx);
        if (joinPrev && joinNext) out.push_back(f->medial);
        else if (joinPrev) out.push_back(f->final);
        else if (joinNext) out.push_back(f->initial);
        else out.push_back(f->isolated);
    }
    return out;
}

inline char32_t Mirror(char32_t c) {
    switch (c) {
        case '(': return ')';
        case ')': return '(';
        case '[': return ']';
        case ']': return '[';
        case '<': return '>';
        case '>': return '<';
        default: return c;
    }
}
inline bool LeftToRight(char32_t c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= 0xC0 && c < 0x0590);
}

// A whole line: joined, then in visual order for a left-to-right renderer.
inline std::string Shape(const std::string& line) {
    if (!HasArabic(line)) return line;
    std::u32string s = Join(Decode(line));
    std::u32string out(s.rbegin(), s.rend());
    for (char32_t& c : out) c = Mirror(c);
    // runs of Latin letters and digits (with the . , : % / - inside them) read left to right again
    for (std::size_t i = 0; i < out.size();) {
        if (!LeftToRight(out[i])) { ++i; continue; }
        std::size_t j = i;
        while (j < out.size() && (LeftToRight(out[j]) || ((out[j] == '.' || out[j] == ',' || out[j] == ':' || out[j] == '%' ||
                                                           out[j] == '/' || out[j] == '-' || out[j] == ' ') &&
                                                          j + 1 < out.size() && LeftToRight(out[j + 1]))))
            ++j;
        for (std::size_t k = i; k < j; ++k) out[k] = Mirror(out[k]);  // brackets inside a Latin run stay as written
        std::u32string run(out.begin() + static_cast<std::ptrdiff_t>(i), out.begin() + static_cast<std::ptrdiff_t>(j));
        std::copy(run.rbegin(), run.rend(), out.begin() + static_cast<std::ptrdiff_t>(i));
        i = j;
    }
    return Encode(out);
}

}  // namespace trainer::arabic
