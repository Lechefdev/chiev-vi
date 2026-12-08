// ------------------------------------------------------------------------------------------------
// Modmee character creator (F5): an own panel over the game window with the body size and every
// body control as a slider. What is chosen lives in modmee_character.txt next to the ini, so it
// comes back after every load, every restart and in every save.
//
// ADULTS ONLY, fixed in code and not a setting: the size never goes below Lucia's own (CC_MIN_SIZE),
// the base look is always one that passed src_adult, and no head or wardrobe piece of a child is
// offered here. Do not add a switch for any of this.
//
// The game gives its body controls no names: "Measure" changes one control at a time on the player,
// looks which bones moved and names the slider after them (modmee_controls.txt).
// ------------------------------------------------------------------------------------------------
// the look-only build has no pose hook: no Face shape page there
struct FsCtl {
    const char *key, *label;
    float lo, hi;
    int kind;
};
const FsCtl FS_CTLS[1] = {{"", "", 0, 0, 0}};
constexpr int FS_N = 0;
enum { FS_SW, FS_SU, FS_SF, FS_SA, FS_MS, FS_MU, FS_MF };
float g_fs_v[1] = {};
bool g_fs_dirty = false;
void fs_tick() {}
void fs_shutdown() {}
int fs_find(const std::string&) { return -1; }
struct CcCtl {
    uint32_t id = 0;
    float effect = 0;
    bool rev = false;  // raising the game's value makes the part smaller: the slider runs the other way (a minus sign in the file)
    std::string group, label;
};
std::vector<CcCtl> g_cc_ctls;
std::vector<std::string> g_cc_groups;
bool g_cc_dirty = false;
double g_cc_save_at = 0;

constexpr uint32_t PERSCHAR_JASON = 0x072B3FF4u;  // joaat32("player_jason")
uint32_t g_cc_who = 0;  // whose choices are loaded: every story character has their own file
std::filesystem::path cc_char_file()
{
    if (!g_cc_who || g_cc_who == PERSCHAR_LUCIA)
        return g_dir / L"modmee_character.txt";
    wchar_t n[48];
    swprintf(n, 48, L"modmee_character_%08x.txt", g_cc_who);
    return g_dir / n;
}
bool cc_other() { return g_cc_who && g_cc_who != PERSCHAR_LUCIA; }
// the body sliders' names: measured per character; one who was never measured shows Lucia's list
std::filesystem::path cc_ctl_file(bool for_write = false)
{
    // The player's own measured list, else the list that came with the mod (so nobody has to measure first).
    std::error_code ec;
    const auto own_l = g_dir / L"modmee_controls.txt", def_l = g_dir / L"modmee_controls_default.txt";
    const auto lucia = for_write || std::filesystem::exists(own_l, ec) || !std::filesystem::exists(def_l, ec) ? own_l : def_l;
    if (!cc_other())
        return lucia;
    wchar_t n[48], d[56];
    swprintf(n, 48, L"modmee_controls_%08x.txt", g_cc_who);
    swprintf(d, 56, L"modmee_controls_default_%08x.txt", g_cc_who);
    if (for_write || std::filesystem::exists(g_dir / n, ec))
        return g_dir / n;
    return std::filesystem::exists(g_dir / d, ec) ? g_dir / d : lucia;
}
// the size the slider starts from: Lucia's (or the look's), or the other character's own
float cc_size_base()
{
    if (cc_other())
        return g_other_size > 0 ? g_other_size : 1.f;
    return g_cfg.enabled && g_mandy_frame > 0 ? g_mandy_frame : CC_MIN_SIZE;
}
float cc_size_now()
{
    const float base = cc_size_base();
    if (cc_other())
        return g_cc_size > 0 ? std::clamp(g_cc_size, std::max(base, CC_MIN_SIZE), CC_MAX_SIZE) : base;
    return cc_frame(base);
}
void cc_save()
{
    const auto tmp = g_dir / L"modmee_character.tmp";
    if (FILE* f = _wfopen(tmp.c_str(), L"wb")) {
        fprintf(f, "# Modmee character creator: what you chose on F5. Delete this file to go back to the base look.\n");
        fprintf(f, "size %.4f\n", g_cc_size);
        if (g_cc_head)
            fprintf(f, "head %08x\n", g_cc_head);
        for (auto& [id, v] : g_cc_over)
            fprintf(f, "c %08x %.4f\n", id, v);
        for (int c = 0; c < FS_N; ++c)
            if (g_fs_v[c] != 0)
                fprintf(f, "face %s %.5f\n", FS_CTLS[c].key, g_fs_v[c]);
        for (int c = 0; c < JG_N; ++c)
            if (g_jg_v[c] != JG_CTLS[c].def)
                fprintf(f, "jiggle %s %.3f\n", JG_CTLS[c].key, g_jg_v[c]);
        for (int c = 0; c < CF_N; ++c)
            if (g_cf_v[c] != 0)
                fprintf(f, "fit %s %.1f\n", CF_CTLS[c].key, g_cf_v[c]);
        fclose(f);
        MoveFileExW(tmp.c_str(), cc_char_file().c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    g_cc_dirty = false;
}
void cc_load()
{
    g_cc_over.clear();
    g_cc_size = 0;
    g_cc_head = 0;
    for (int c = 0; c < FS_N; ++c)
        g_fs_v[c] = 0;
    g_fs_dirty = true;
    for (int c = 0; c < JG_N; ++c)
        g_jg_v[c] = JG_CTLS[c].def;
    for (float& x : g_cf_v)
        x = 0;
    g_cf_dirty = true;
    g_jg_dirty = true;
    if (FILE* f = _wfopen(cc_char_file().c_str(), L"rb")) {
        char line[160];
        while (fgets(line, sizeof line, f)) {
            unsigned id = 0;
            float v = 0;
            char key[40] = {};
            if (sscanf(line, "face %39s %f", key, &v) == 2) {
                if (const int c = fs_find(key); c >= 0 && std::isfinite(v))
                    g_fs_v[c] = std::clamp(v, FS_CTLS[c].lo, FS_CTLS[c].hi);
            } else if (sscanf(line, "jiggle %39s %f", key, &v) == 2) {
                if (const int c = jg_find(key); c >= 0 && std::isfinite(v))
                    g_jg_v[c] = std::clamp(v, JG_CTLS[c].lo, JG_CTLS[c].hi);
            } else if (sscanf(line, "fit %39s %f", key, &v) == 2) {
                for (int c = 0; c < CF_N; ++c)
                    if (std::isfinite(v) && !strcmp(key, CF_CTLS[c].key))
                        g_cf_v[c] = std::clamp(v, CF_CTLS[c].lo, FIT_HI);
            } else if (sscanf(line, "head %x", &id) == 1)
                g_cc_head = std::binary_search(std::begin(zt::HEADS), std::end(zt::HEADS), id) ? id : 0;  // adult heads only
            else if (sscanf(line, "size %f", &v) == 1)
                g_cc_size = v > 0 ? std::clamp(v, CC_MIN_SIZE, CC_MAX_SIZE) : 0;
            else if (sscanf(line, "c %x %f", &id, &v) == 2 && std::isfinite(v) && g_cc_over.size() < 2000)
                g_cc_over[id] = std::clamp(v, CC_MIN_CTL, CC_MAX_CTL);
        }
        fclose(f);
        logf("creator: %zu body sliders and size %.3f read from %ls", g_cc_over.size(), g_cc_size, cc_char_file().filename().c_str());
    } else
        logf("creator: no %ls yet - this character starts with the game's own look", cc_char_file().filename().c_str());
}
std::string cc_lower(std::string s)
{
    for (auto& ch : s)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}
// gcheadscale (both inputs): never offered here. Head size has its own capped sliders on "Face shape" (FS_HEAD_MAX).
constexpr uint32_t CC_HEAD_SCALE[2] = {0x9c978205u, 0x5ebebbe7u};
// sliders that only move teeth or the tongue, or move next to nothing, are not shown (they stay in the file)
bool cc_hidden(const CcCtl& c)
{
    if (c.id == CC_HEAD_SCALE[0] || c.id == CC_HEAD_SCALE[1])
        return true;
    if (c.effect < 0.02f)
        return true;
    const std::string l = cc_lower(c.label);
    return l.find("teeth") != std::string::npos || l.find("tongue") != std::string::npos || l.find("facing dir") != std::string::npos;
}
// the measured names carry rig words: say them in plain words
std::string cc_nice(const std::string& label)
{
    std::string out, word;
    auto flush = [&]() {
        if (word.empty())
            return;
        const std::string l = cc_lower(word);
        std::string put = word;
        if (l == "gm" || l == "l01" || l == "xh" || l == "sec" || l == "cb" || l == "cf" || l == "c" || l == "rig" || l == "face")
            put.clear();
        else if (l == "l")
            put = "left";
        else if (l == "r")
            put = "right";
        else if (l == "bot")
            put = "lower";
        else if (l == "lo")
            put = "lower";
        if (!put.empty()) {
            if (!out.empty() && out.back() != ' ')
                out += ' ';
            out += put;
        }
        word.clear();
    };
    for (char ch : label) {
        if (ch == ' ')
            flush();
        else
            word += ch;
    }
    flush();
    if (out.empty())
        return label;
    out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
    return out;
}
// The game's own names of its body controls: each control has a rig input for values above zero and, for some, one
// for values below zero (driven by the amount). From the body-shape table of SixNG (holdmysocks/SixNG,
// crates/sixng-core/src/bodyshape.rs CONTROLS, GPL-3.0), the library behind OpenVI (TheoBIET/OpenVI). These names
// replace the guessed ones of the measurement; a slider without a name here goes to the group "Unnamed (guessed)".
struct CcName {
    uint32_t id;
    const char* group;
    const char* label;
};
const CcName CC_NAMES[] = {
    {0x722b3991u, "Back", "Back fat: more"},  // gcweightback
    {0xe79422cfu, "Back", "Back fat: less"},  // gcweightback, below zero
    {0xefc858c0u, "Belly and waist", "Belly fat: more"},  // gcweightbelly
    {0x74a5940eu, "Belly and waist", "Belly fat: less"},  // gcweightbelly, below zero
    {0xb65f7951u, "Hips and butt", "Butt fat: more"},  // gcweightbutt
    {0x1d70bfc2u, "Hips and butt", "Butt fat: less"},  // gcweightbutt, below zero
    {0x4c92b04au, "Legs", "Calves fat: more"},  // gcweightcalf
    {0xb3925c52u, "Legs", "Calves fat: less"},  // gcweightcalf, below zero
    {0xfbc18785u, "Chest", "Chest fat: more"},  // gcweightchest
    {0x47164eb7u, "Chest", "Chest fat: less"},  // gcweightchest, below zero
    {0x7e5f130bu, "Arms and shoulders", "Forearms fat: more"},  // gcweightforearm
    {0x49c5ac98u, "Arms and shoulders", "Forearms fat: less"},  // gcweightforearm, below zero
    {0x0978bf99u, "Hips and butt", "Hips fat: more"},  // gcweighthip
    {0x596b89f1u, "Hips and butt", "Hips fat: less"},  // gcweighthip, below zero
    {0xb0c81e7fu, "Belly and waist", "Love handles fat: more"},  // gcweightmuffin
    {0x9ffec641u, "Belly and waist", "Love handles fat: less"},  // gcweightmuffin, below zero
    {0x334633c1u, "Neck and head", "Neck fat: more"},  // gcweightneck
    {0xefc4dbffu, "Neck and head", "Neck fat: less"},  // gcweightneck, below zero
    {0x6d8264cau, "Arms and shoulders", "Shoulders fat: more"},  // gcweightshoulder
    {0xfb039566u, "Arms and shoulders", "Shoulders fat: less"},  // gcweightshoulder, below zero
    {0x525a6395u, "Legs", "Thighs fat: more"},  // gcweightthigh
    {0x7636ca63u, "Legs", "Thighs fat: less"},  // gcweightthigh, below zero
    {0xc8a41369u, "Arms and shoulders", "Upper arms fat: more"},  // gcweightupperarm
    {0x5a7029e5u, "Arms and shoulders", "Upper arms fat: less"},  // gcweightupperarm, below zero
    {0x083e8443u, "Back", "Back muscle"},  // gcmuscleback
    {0x860a629au, "Belly and waist", "Belly muscle"},  // gcmusclebelly
    {0x2267feebu, "Hips and butt", "Butt muscle"},  // gcmusclebutt
    {0x798aa11fu, "Legs", "Calves muscle"},  // gcmusclecalf
    {0xf8ca1901u, "Chest", "Chest muscle"},  // gcmusclechest
    {0x33c4e1eau, "Arms and shoulders", "Forearms muscle"},  // gcmuscleforearm
    {0xfc1aaed3u, "Hips and butt", "Hips muscle"},  // gcmusclehip
    {0x3f088cd7u, "Belly and waist", "Love handles muscle"},  // gcmusclemuffin
    {0x97d111cfu, "Neck and head", "Neck muscle"},  // gcmuscleneck
    {0xab82da7bu, "Arms and shoulders", "Shoulders muscle"},  // gcmuscleshoulder
    {0x9e37dc2eu, "Legs", "Thighs muscle"},  // gcmusclethigh
    {0x37657a6bu, "Arms and shoulders", "Upper arms muscle"},  // gcmuscleupperarm
    {0x5a502ae2u, "Hips and butt", "Butt size"},  // gcbutt
    {0x377b0101u, "Chest", "Breasts: bigger"},  // gcbreasts
    {0x48f90678u, "Chest", "Breasts: smaller"},  // gcbreasts, below zero
    {0xf9bc636eu, "Chest", "Breasts: higher"},  // gcbreastheight
    {0x12b6dd5fu, "Chest", "Breasts: lower"},  // gcbreastheight, below zero
    {0xb3e7142fu, "Chest", "Breasts: further apart"},  // gcbreastspacing
    {0x36c800c8u, "Chest", "Breasts: closer together"},  // gcbreastspacing, below zero
    {0xa064c82bu, "Chest", "Chest: higher"},  // gcchestheight
    {0x9b89a2b0u, "Chest", "Chest: lower"},  // gcchestheight, below zero
    {0x8a7d0c78u, "Chest", "Breasts: round and high-set"},  // gcplasticbreasts
    {0xb2efcb7fu, "Chest", "Breasts: less round"},  // gcplasticbreasts, below zero
    {0xf9dc7b4cu, "Chest", "Cleavage: more"},  // gccleavage
    {0xc7717edfu, "Chest", "Cleavage: less"},  // gccleavage, below zero
    {0xa1aede2au, "Belly and waist", "Belly roundness"},  // gcbellyround
    {0x6c83d62bu, "Hips and butt", "Hip width"},  // gchipwidth
    {0xa64a2b22u, "Hips and butt", "Hips: higher"},  // gchipheight
    {0xee16a69cu, "Hips and butt", "Hips: lower"},  // gchipheight, below zero
    {0xc0fd5915u, "Arms and shoulders", "Biceps muscle"},  // gcmusclebiceps
    {0xa981e727u, "Arms and shoulders", "Triceps muscle"},  // gcmuscletriceps
};
const char* const CC_UNNAMED = "Unnamed (guessed)";
void cc_names_apply()
{
    int named = 0;
    for (CcCtl& c : g_cc_ctls) {
        const auto it = std::find_if(std::begin(CC_NAMES), std::end(CC_NAMES), [&](const CcName& n) { return n.id == c.id; });
        if (it != std::end(CC_NAMES)) {
            c.group = it->group;
            c.label = it->label;
            c.rev = false;  // the name says which way it goes
            c.effect = std::max(c.effect, 1.f);
            ++named;
        } else
            c.group = CC_UNNAMED;
    }
    if (!g_cc_ctls.empty())
        logf("creator: %d of %zu body sliders carry the game's own names", named, g_cc_ctls.size());
}
void cc_groups()
{
    static const char* ORDER[] = {"Chest", "Belly and waist", "Hips and butt", "Legs", "Arms and shoulders", "Back", "Neck and head", "Other"};
    g_cc_groups.clear();
    for (const char* o : ORDER)
        if (std::any_of(g_cc_ctls.begin(), g_cc_ctls.end(), [&](const CcCtl& c) { return c.group == o && !cc_hidden(c); }))
            g_cc_groups.emplace_back(o);
    for (const auto& c : g_cc_ctls)
        if (!cc_hidden(c) && std::find(g_cc_groups.begin(), g_cc_groups.end(), c.group) == g_cc_groups.end())
            g_cc_groups.push_back(c.group);
}
void cc_ctl_load()
{
    g_cc_ctls.clear();
    if (FILE* f = _wfopen(cc_ctl_file().c_str(), L"rb")) {
        char line[320];
        while (fgets(line, sizeof line, f) && g_cc_ctls.size() < 2000) {
            unsigned id = 0;
            float e = 0;
            int at = 0;
            if (line[0] == '#' || sscanf(line, "%x %f %n", &id, &e, &at) < 2 || !at)
                continue;
            std::string rest = trim(line + at);
            const auto bar = rest.find('|');
            if (bar == std::string::npos)
                continue;
            CcCtl c;
            c.id = id;
            c.effect = std::fabs(e);
            c.rev = e < 0;
            c.group = trim(rest.substr(0, bar));
            c.label = trim(rest.substr(bar + 1));
            if (!c.group.empty() && !c.label.empty())
                g_cc_ctls.push_back(c);
        }
        fclose(f);
    }
    cc_names_apply();
    cc_groups();
}

// ---- the panel: an own window on its own thread. While it is open it is the active window, so the
// game gets neither keys nor mouse (whatever route the runner reads them by), and the mouse works the
// sliders. The game's own window is never changed. The window is destroyed before this DLL is swapped.
struct CcRow {
    std::string text, value;
    int kind = 0;  // 0 button, 1 slider
    float frac = 0, base = -1;
    bool changed = false;
};
struct CcView {
    bool open = false;
    uint32_t ver = 0;
    int sel = 0, tab = 0;
    std::string base, note;
    std::vector<std::string> tabs;
    std::vector<char> tab_changed;
    std::vector<CcRow> rows;
    int grab = -1;  // "Drag on the body": -1 not in this build, 0 off, 1 on
    int busy = 0;   // a look is being taken or put on: 1..8, the lit dot of the spinner; 0 none
};
struct CcEv {
    int type = 0, a = 0;  // 1 tab, 2 slider to f, 3 reset row, 4 button, 5 close, 6 choose row, 7 drag-on-body on/off, 8/9 body dot dragged sideways / up by f, 10 body dot reset
    float f = 0;
};
// "Drag on the body": dots on the played character's body parts, grabbed with the mouse. The game thread
// says where they are on the screen (fractions of the game's picture) and what they stand at; the panel thread draws
// them in a see-through window over the game and sends the drags back.
#define CC_GRAB 1
constexpr float g_cg_fovk = 1.f;  // the camera's angle is used as the game gives it
constexpr bool g_cg_hfov = false, g_cg_rad = true;
constexpr int CG_MAX = 32;
struct CgPub {
    bool on = false;
    int n = 0;
    float x[CG_MAX] = {}, y[CG_MAX] = {}, hs[CG_MAX] = {}, vs[CG_MAX] = {}, as[CG_MAX] = {}, bs[CG_MAX] = {}, cx = 0.5f;
    char ok[CG_MAX] = {}, has[CG_MAX] = {};  // has: 1 sideways, 2 up/down, 4 Shift + sideways, 8 Shift + up/down
    const char* aname[CG_MAX] = {};
    const char* bname[CG_MAX] = {};
    const char* name[CG_MAX] = {};
    const char* hname[CG_MAX] = {};
    const char* vname[CG_MAX] = {};
    uint32_t ver = 0;
};
bool g_cg_on = CC_GRAB != 0;  // game thread; on from the start (the header button switches it off)
struct CcUi {
    HANDLE th = nullptr;
    std::atomic<bool> quit{false};
    std::mutex mx;
    CcView view;
    std::vector<CcEv> ev;
    CgPub grab;
    std::atomic<float> aspect{16.f / 9.f};
} g_ccui;
void cc_ev(int type, int a = 0, float f = 0)
{
    std::lock_guard<std::mutex> lk(g_ccui.mx);
    if (!g_ccui.ev.empty() && g_ccui.ev.back().type == type && g_ccui.ev.back().a == a && type == 2) {
        g_ccui.ev.back().f = f;
        return;
    }
    if (!g_ccui.ev.empty() && g_ccui.ev.back().type == type && g_ccui.ev.back().a == a && (type == 8 || type == 9 || type == 11 || type == 12)) {
        g_ccui.ev.back().f += f;
        return;
    }
    if (g_ccui.ev.size() < 256)
        g_ccui.ev.push_back({type, a, f});
}
BOOL CALLBACK cc_enum(HWND h, LPARAM lp)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW))
        return TRUE;
    RECT r{};
    GetClientRect(h, &r);
    auto* best = reinterpret_cast<std::pair<HWND, long>*>(lp);
    const long area = (r.right - r.left) * (r.bottom - r.top);
    if (area > best->second)
        *best = {h, area};
    return TRUE;
}
std::wstring cc_w(const std::string& s)
{
    std::wstring w(s.size() + 1, L'\0');
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), static_cast<int>(w.size()));
    w.resize(n > 0 ? n - 1 : 0);
    return w;
}
// everything below here is used by the panel thread only
struct CcWin {
    int W = 0, H = 0, scroll = 0, drag = -1, hover_row = -1, hover_tab = -1, last_sel = -1, last_tab = -1;
    float s = 1;
    bool dirty = false, hover_close = false;
    CcView v;
} g_ccw;
int cc_px(float v) { return static_cast<int>(std::lround(v * g_ccw.s)); }
struct CcLay {
    int head, foot, tabw, tabh, cx, cw, top, bot;
};
CcLay cc_lay()
{
    CcLay L{};
    L.head = cc_px(66);
    L.foot = cc_px(62);
    L.tabw = cc_px(210);
    L.tabh = cc_px(42);
    L.cx = L.tabw + cc_px(20);
    L.cw = g_ccw.W - L.cx - cc_px(22);
    L.top = L.head + cc_px(12);
    L.bot = g_ccw.H - L.foot;
    return L;
}
int cc_row_h(const CcRow& r) { return cc_px(r.kind == 1 ? 58 : 50); }
int cc_row_y(int i)
{
    int y = 0;
    for (int k = 0; k < i && k < static_cast<int>(g_ccw.v.rows.size()); ++k)
        y += cc_row_h(g_ccw.v.rows[k]);
    return y;
}
void cc_track(const CcLay& L, int& x0, int& x1)
{
    x0 = L.cx + cc_px(12);
    x1 = L.cx + L.cw - cc_px(12);
}
void cc_paint(HWND wnd)
{
    CcWin& w = g_ccw;
    const CcView& v = w.v;
    const int W = w.W, H = w.H;
    HDC dc = GetDC(wnd);
    if (!dc)
        return;
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, W, H);
    HGDIOBJ ob = SelectObject(mem, bmp);
    auto fill = [&](int x, int y, int ww, int hh, COLORREF c) {
        RECT r{x, y, x + ww, y + hh};
        HBRUSH b = CreateSolidBrush(c);
        FillRect(mem, &r, b);
        DeleteObject(b);
    };
    auto shape = [&](int x, int y, int ww, int hh, int rad, COLORREF c, bool round) {
        HBRUSH b = CreateSolidBrush(c);
        HPEN pn = CreatePen(PS_SOLID, 1, c);
        HGDIOBJ o1 = SelectObject(mem, b), o2 = SelectObject(mem, pn);
        if (round)
            Ellipse(mem, x, y, x + ww, y + hh);
        else
            RoundRect(mem, x, y, x + ww, y + hh, rad, rad);
        SelectObject(mem, o1);
        SelectObject(mem, o2);
        DeleteObject(b);
        DeleteObject(pn);
    };
    // Chiev VI: the Chiev VI menu's colours (sunset pink and orange, deep purple) in place of the violet; nothing else changed.
    const COLORREF BG = RGB(14, 11, 26), SIDE = RGB(22, 16, 38), CARD = RGB(36, 26, 56), SEL = RGB(120, 24, 84), ACC = RGB(255, 45, 149),
                   AMB = RGB(255, 159, 67), TXT = RGB(238, 236, 248), DIM = RGB(150, 146, 172), TRK = RGB(62, 48, 84);
    HFONT f1 = CreateFontW(-cc_px(23), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    HFONT f2 = CreateFontW(-cc_px(16), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    HFONT f3 = CreateFontW(-cc_px(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    HFONT f4 = CreateFontW(-cc_px(16), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    SetBkMode(mem, TRANSPARENT);
    auto text = [&](HFONT f, const std::string& str, int x, int y, int ww, int hh, COLORREF c, UINT fmt) {
        RECT r{x, y, x + ww, y + hh};
        HGDIOBJ o = SelectObject(mem, f);
        SetTextColor(mem, c);
        const std::wstring ws = cc_w(str);
        DrawTextW(mem, ws.c_str(), static_cast<int>(ws.size()), &r, fmt | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        SelectObject(mem, o);
    };
    const CcLay L = cc_lay();
    fill(0, 0, W, H, BG);
    // header
    fill(0, 0, W, L.head, RGB(40, 14, 46));
    fill(0, L.head - cc_px(2), W, cc_px(2), ACC);
    text(f1, "Modmee", cc_px(22), cc_px(8), cc_px(160), cc_px(30), TXT, DT_LEFT);
    text(f2, "Character creator", cc_px(130), cc_px(11), cc_px(300), cc_px(28), ACC, DT_LEFT);
    text(f3, v.base, cc_px(22), cc_px(38), W - cc_px(100), cc_px(20), DIM, DT_LEFT);
    if (v.grab >= 0) {
        shape(W - cc_px(330), cc_px(14), cc_px(262), cc_px(36), cc_px(12), v.grab ? ACC : CARD, false);
        text(f4, v.grab ? "Drag on the body: ON" : "Drag on the body: off", W - cc_px(330), cc_px(14), cc_px(262), cc_px(36), v.grab ? RGB(16, 14, 30) : TXT, DT_CENTER);
    }
    if (w.hover_close)
        shape(W - cc_px(52), cc_px(14), cc_px(36), cc_px(36), cc_px(10), RGB(120, 40, 60), false);
    text(f1, "\xC3\x97", W - cc_px(52), cc_px(12), cc_px(36), cc_px(36), TXT, DT_CENTER);
    // tabs
    fill(0, L.head, L.tabw, H - L.head - L.foot, SIDE);
    for (int i = 0; i < static_cast<int>(v.tabs.size()); ++i) {
        const int y = L.top + i * L.tabh;
        if (y + L.tabh > L.bot)
            break;
        const bool on = i == v.tab;
        if (on || i == w.hover_tab)
            shape(cc_px(8), y + cc_px(2), L.tabw - cc_px(16), L.tabh - cc_px(4), cc_px(10), on ? SEL : RGB(40, 30, 62), false);
        if (on)
            shape(cc_px(8), y + cc_px(9), cc_px(4), L.tabh - cc_px(18), cc_px(4), ACC, false);
        text(on ? f4 : f2, v.tabs[i], cc_px(24), y, L.tabw - cc_px(52), L.tabh, on ? TXT : RGB(205, 200, 225), DT_LEFT);
        if (i < static_cast<int>(v.tab_changed.size()) && v.tab_changed[i])
            shape(L.tabw - cc_px(28), y + L.tabh / 2 - cc_px(4), cc_px(8), cc_px(8), 0, AMB, true);
    }
    // rows
    const int n = static_cast<int>(v.rows.size());
    const int total = cc_row_y(n), room = L.bot - L.top;
    if (v.tab != w.last_tab)
        w.scroll = 0;
    if ((v.sel != w.last_sel || v.tab != w.last_tab) && v.sel >= 0 && v.sel < n && w.drag < 0) {
        const int y0 = cc_row_y(v.sel), h0 = cc_row_h(v.rows[v.sel]);
        if (y0 < w.scroll)
            w.scroll = y0;
        if (y0 + h0 > w.scroll + room)
            w.scroll = y0 + h0 - room;
    }
    w.last_sel = v.sel;
    w.last_tab = v.tab;
    w.scroll = std::clamp(w.scroll, 0, std::max(0, total - room));
    IntersectClipRect(mem, L.tabw, L.top, W, L.bot);
    int x0 = 0, x1 = 0;
    cc_track(L, x0, x1);
    for (int i = 0; i < n; ++i) {
        const CcRow& r = v.rows[i];
        const int y = L.top + cc_row_y(i) - w.scroll, rh = cc_row_h(r);
        if (y + rh < L.top || y > L.bot)
            continue;
        const bool sel = i == v.sel, hov = i == w.hover_row || i == w.drag;
        if (r.kind == 1) {
            if (sel || hov)
                shape(L.cx, y + cc_px(2), L.cw, rh - cc_px(4), cc_px(12), sel ? CARD : RGB(26, 19, 42), false);
            text(sel ? f4 : f2, r.text, x0, y + cc_px(6), L.cw - cc_px(150), cc_px(24), r.changed ? AMB : TXT, DT_LEFT);
            text(f2, r.value, x1 - cc_px(r.changed ? 118 : 64), y + cc_px(6), cc_px(64), cc_px(24), r.changed ? AMB : DIM, DT_RIGHT);
            if (r.changed)
                text(f3, "reset", x1 - cc_px(46), y + cc_px(6), cc_px(46), cc_px(24), ACC, DT_RIGHT);
            const int ty = y + cc_px(40), tw = x1 - x0, kx = x0 + static_cast<int>(tw * std::clamp(r.frac, 0.f, 1.f));
            shape(x0, ty - cc_px(3), tw, cc_px(6), cc_px(6), TRK, false);
            if (kx > x0 + cc_px(3))
                shape(x0, ty - cc_px(3), kx - x0, cc_px(6), cc_px(6), r.changed ? AMB : ACC, false);
            if (r.base >= 0 && r.base <= 1)
                fill(x0 + static_cast<int>(tw * r.base) - cc_px(1), ty - cc_px(7), cc_px(2), cc_px(14), RGB(45, 226, 214));
            const int kr = cc_px(hov ? 10 : 8);
            shape(kx - kr, ty - kr, kr * 2, kr * 2, 0, RGB(250, 250, 255), true);
        } else {
            shape(L.cx, y + cc_px(5), L.cw, rh - cc_px(10), cc_px(12), sel ? SEL : hov ? RGB(52, 38, 78) : RGB(36, 26, 56), false);
            text(f2, r.text, L.cx + cc_px(14), y, L.cw - cc_px(28), rh, TXT, DT_CENTER);
        }
    }
    SelectClipRgn(mem, nullptr);
    if (total > room) {
        const int bh = std::max(cc_px(30), room * room / total), by = L.top + (room - bh) * w.scroll / std::max(1, total - room);
        shape(W - cc_px(9), by, cc_px(5), bh, cc_px(5), TRK, false);
    }
    // footer
    fill(0, H - L.foot, W, 1, TRK);
    if (v.busy) {  // a ring of eight dots, the lit one going round: something is happening
        static const int RX[8] = {0, 7, 10, 7, 0, -7, -10, -7}, RY[8] = {-10, -7, 0, 7, 10, 7, 0, -7};
        const int cx = cc_px(32), cy = H - L.foot + cc_px(18);
        for (int k = 0; k < 8; ++k) {
            const int age = ((v.busy - 1) - k + 8) % 8;
            const int d = cc_px(age == 0 ? 5 : 4);
            shape(cx + cc_px(RX[k]) - d / 2, cy + cc_px(RY[k]) - d / 2, d, d, d, age == 0 ? AMB : age < 3 ? DIM : TRK, true);
        }
    }
    text(f2, v.busy && v.note.empty() ? std::string("Working on the look...") : v.note, cc_px(v.busy ? 52 : 22), H - L.foot + cc_px(6), W - cc_px(v.busy ? 74 : 44), cc_px(24), AMB, DT_LEFT);
    text(f3, "Mouse: drag a slider, click a page, wheel scrolls      Keys: Up/Down, Left/Right, PgUp/PgDn page, Delete reset, Esc close", cc_px(22),
         H - cc_px(30), W - cc_px(44), cc_px(22), DIM, DT_LEFT);
    BitBlt(dc, 0, 0, W, H, mem, 0, 0, SRCCOPY);
    DeleteObject(f1);
    DeleteObject(f2);
    DeleteObject(f3);
    DeleteObject(f4);
    SelectObject(mem, ob);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(wnd, dc);
}
// ---- "Drag on the body": two windows over the game's picture, left of the panel. One catches the mouse (next to
// invisible), one shows the dots (see-through where nothing is drawn, and it never takes the mouse).
struct CgWin {
    HWND catch_w = nullptr, marks_w = nullptr;
    int W = 0, H = 0, GW = 0, GH = 0, hover = -1, drag = -1, axis = 0, lx = 0, ly = 0, ax = 0, ay = 0;
    float sign = 1;
    bool dirty = false, shown = false, alt = false;  // alt: Shift was held when the dot was grabbed
    CgPub p;
} g_cgw;
constexpr COLORREF CG_KEY = RGB(1, 0, 1);
void cg_paint()
{
    CgWin& g = g_cgw;
    const CgPub& p = g.p;
    HDC dc = GetDC(g.marks_w);
    if (!dc)
        return;
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, g.W, g.H);
    HGDIOBJ ob = SelectObject(mem, bmp);
    auto shape = [&](int x, int y, int ww, int hh, int rad, COLORREF c, bool round) {
        HBRUSH b = CreateSolidBrush(c);
        HPEN pn = CreatePen(PS_SOLID, 1, c);
        HGDIOBJ o1 = SelectObject(mem, b), o2 = SelectObject(mem, pn);
        if (round)
            Ellipse(mem, x, y, x + ww, y + hh);
        else
            RoundRect(mem, x, y, x + ww, y + hh, rad, rad);
        SelectObject(mem, o1);
        SelectObject(mem, o2);
        DeleteObject(b);
        DeleteObject(pn);
    };
    {
        RECT r{0, 0, g.W, g.H};
        HBRUSH b = CreateSolidBrush(CG_KEY);
        FillRect(mem, &r, b);
        DeleteObject(b);
    }
    const COLORREF TEAL = RGB(45, 226, 214), PINK = RGB(255, 45, 149), DARK = RGB(14, 11, 26), TXT = RGB(234, 234, 242), DIM = RGB(170, 172, 190);
    HFONT f1 = CreateFontW(-cc_px(13), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
    HFONT f2 = CreateFontW(-cc_px(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
    SetBkMode(mem, TRANSPARENT);
    auto width = [&](HFONT f, const std::string& str) {
        HGDIOBJ o = SelectObject(mem, f);
        const std::wstring ws = cc_w(str);
        SIZE z{};
        GetTextExtentPoint32W(mem, ws.c_str(), static_cast<int>(ws.size()), &z);
        SelectObject(mem, o);
        return static_cast<int>(z.cx);
    };
    auto text = [&](HFONT f, const std::string& str, int x, int y, int ww, int hh, COLORREF c) {
        RECT r{x, y, x + ww, y + hh};
        HGDIOBJ o = SelectObject(mem, f);
        SetTextColor(mem, c);
        const std::wstring ws = cc_w(str);
        DrawTextW(mem, ws.c_str(), static_cast<int>(ws.size()), &r, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        SelectObject(mem, o);
    };
    const int act = g.drag >= 0 ? g.drag : g.hover;
    for (int i = 0; i < p.n; ++i) {
        if (!p.ok[i] || i == act || g.drag >= 0)  // while dragging: nothing on the body but a thin ring
            continue;
        const int px = static_cast<int>(p.x[i] * g.GW), py = static_cast<int>(p.y[i] * g.GH), r = cc_px(6);
        const bool set = std::fabs(p.hs[i]) > 0.005f || std::fabs(p.vs[i]) > 0.005f || std::fabs(p.as[i]) > 0.005f || std::fabs(p.bs[i]) > 0.005f;
        shape(px - r - 2, py - r - 2, 2 * r + 4, 2 * r + 4, 0, DARK, true);
        shape(px - r, py - r, 2 * r, 2 * r, 0, set ? PINK : TEAL, true);
        shape(px - r / 2, py - r / 2, r, r, 0, DARK, true);
    }
    if (act >= 0 && act < p.n && p.ok[act]) {
        const int px = static_cast<int>(p.x[act] * g.GW), py = static_cast<int>(p.y[act] * g.GH), r = cc_px(g.drag >= 0 ? 7 : 9);
        if (g.drag >= 0) {  // a thin ring, the body shows through its middle
            shape(px - r, py - r, 2 * r, 2 * r, 0, PINK, true);
            shape(px - r + 2, py - r + 2, 2 * r - 4, 2 * r - 4, 0, CG_KEY, true);
        } else {
            shape(px - r - 2, py - r - 2, 2 * r + 4, 2 * r + 4, 0, DARK, true);
            shape(px - r, py - r, 2 * r, 2 * r, 0, PINK, true);
            shape(px - r / 3, py - r / 3, 2 * (r / 3), 2 * (r / 3), 0, RGB(255, 255, 255), true);
        }
        // a small label beside the dot, as wide as its words
        char bl[4][160] = {"", "", "", ""};
        const bool sh = g.drag >= 0 ? g.alt : GetAsyncKeyState(VK_SHIFT) < 0;
        if (p.has[act] & 1)
            snprintf(bl[0], sizeof bl[0], "\xE2\x86\x94 %s %+.2f", p.hname[act], p.hs[act]);
        if (p.has[act] & 2)
            snprintf(bl[1], sizeof bl[1], "\xE2\x86\x95 %s %+.2f", p.vname[act], p.vs[act]);
        if (p.has[act] & 4)
            snprintf(bl[2], sizeof bl[2], "Shift \xE2\x86\x94 %s %+.2f", p.aname[act], p.as[act]);
        if (p.has[act] & 8)
            snprintf(bl[3], sizeof bl[3], "Shift \xE2\x86\x95 %s %+.2f", p.bname[act], p.bs[act]);
        const std::string nm = p.name[act] ? p.name[act] : "";
        const int lh = cc_px(17), pad = cc_px(8);
        int lines = 1, bw = width(f1, nm);
        for (const auto& l : bl)
            if (l[0])
                ++lines, bw = std::max(bw, width(f2, l));
        bw += 2 * pad;
        const int bh = lines * lh + pad;
        const int bx = cc_px(16), by = cc_px(16);  // in the corner: never over the body
        shape(bx, by, bw, bh, cc_px(8), DARK, false);
        int ly = by + pad / 2;
        text(f1, nm, bx + pad, ly, bw - 2 * pad, lh, PINK);
        for (int q = 0; q < 4; ++q) {
            if (!bl[q][0])
                continue;
            ly += lh;
            const bool live = g.drag >= 0 ? (g.alt == (q >= 2) && g.axis == (q % 2) + 1) : false;
            text(f2, bl[q], bx + pad, ly, bw - 2 * pad, lh, live ? TEAL : (sh == (q >= 2)) ? TXT : DIM);
        }
    } else if (!p.n) {
        const std::string t = "No dots: the character's body could not be read right now.";
        const int bw = width(f2, t) + cc_px(20), bh = cc_px(24);
        shape(cc_px(16), cc_px(16), bw, bh, cc_px(8), DARK, false);
        text(f2, t, cc_px(26), cc_px(16), bw - cc_px(20), bh, DIM);
    }
    BitBlt(dc, 0, 0, g.W, g.H, mem, 0, 0, SRCCOPY);
    DeleteObject(f1);
    DeleteObject(f2);
    SelectObject(mem, ob);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(g.marks_w, dc);
}
LRESULT cg_catch(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    CgWin& g = g_cgw;
    switch (m) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(g.hover >= 0 || g.drag >= 0 ? 32649 : 32512)));
        return TRUE;
    case WM_ERASEBKGND:
        return 1;
    case WM_CAPTURECHANGED:
        g.drag = -1;
        g.dirty = true;
        return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONDOWN:
    case WM_MOUSEMOVE: {
        const int x = static_cast<short>(LOWORD(lp)), y = static_cast<short>(HIWORD(lp));
        if (m == WM_LBUTTONUP) {
            if (g.drag >= 0)
                ReleaseCapture();
            g.drag = -1;
            g.dirty = true;
            return 0;
        }
        if (g.drag >= 0) {
            if (m != WM_MOUSEMOVE)
                return 0;
            int dx = x - g.lx, dy = y - g.ly;
            g.lx = x, g.ly = y;
            if (!g.axis) {  // the first few pixels decide which of the two it is
                g.ax += dx, g.ay += dy;
                const int thr = cc_px(7);
                if (std::abs(g.ax) < thr && std::abs(g.ay) < thr)
                    return 0;
                const int has = (g.drag < g.p.n ? g.p.has[g.drag] : 0) >> (g.alt ? 2 : 0) & 3;
                g.axis = has == 1 ? 1 : has == 2 ? 2 : std::abs(g.ax) >= std::abs(g.ay) ? 1 : 2;
                dx = g.ax, dy = g.ay;
                g.dirty = true;
            }
            const float per = 1.f / cc_px(240);
            if (g.axis == 1 && dx)
                cc_ev(g.alt ? 11 : 8, g.drag, g.sign * dx * per);
            if (g.axis == 2 && dy)
                cc_ev(g.alt ? 12 : 9, g.drag, -dy * per);
            return 0;
        }
        int best = -1;
        long bd = static_cast<long>(cc_px(46)) * cc_px(46);
        for (int i = 0; i < g.p.n; ++i) {
            if (!g.p.ok[i])
                continue;
            const long ddx = static_cast<long>(g.p.x[i] * g.GW) - x, ddy = static_cast<long>(g.p.y[i] * g.GH) - y;
            if (ddx * ddx + ddy * ddy < bd)
                bd = ddx * ddx + ddy * ddy, best = i;
        }
        if (best != g.hover)
            g.dirty = true;
        g.hover = best;
        if (best >= 0 && m == WM_LBUTTONDOWN) {
            g.drag = best;
            g.alt = GetAsyncKeyState(VK_SHIFT) < 0 && (g.p.has[best] & 12);
            g.axis = 0, g.ax = g.ay = 0, g.lx = x, g.ly = y;
            g.sign = g.p.x[best] < g.p.cx - 0.012f ? -1.f : 1.f;  // a dot left of the body's middle: pulling it outward is "more" too
            SetCapture(h);
            g.dirty = true;
        } else if (best >= 0 && m == WM_RBUTTONDOWN)
            cc_ev(10, best);
        return 0;
    }
    }
    return DefWindowProcW(h, m, wp, lp);
}
LRESULT CALLBACK cc_wndproc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if (h == g_cgw.catch_w && h)
        return cg_catch(h, m, wp, lp);
    if (h == g_cgw.marks_w && h)
        return m == WM_ERASEBKGND ? 1 : m == WM_MOUSEACTIVATE ? MA_NOACTIVATE : DefWindowProcW(h, m, wp, lp);
    CcWin& w = g_ccw;
    switch (m) {
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)));
        return TRUE;
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEWHEEL:
        w.scroll -= static_cast<short>(HIWORD(wp)) * cc_px(58) / 120;
        w.dirty = true;
        return 0;
    case WM_CAPTURECHANGED:
        w.drag = -1;
        w.dirty = true;
        return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_MOUSEMOVE: {
        const int x = static_cast<short>(LOWORD(lp)), y = static_cast<short>(HIWORD(lp));
        const CcLay L = cc_lay();
        int x0 = 0, x1 = 0;
        cc_track(L, x0, x1);
        const float frac = std::clamp(static_cast<float>(x - x0) / std::max(1, x1 - x0), 0.f, 1.f);
        if (m == WM_LBUTTONUP) {
            if (w.drag >= 0)
                ReleaseCapture();
            w.drag = -1;
            w.dirty = true;
            return 0;
        }
        if (w.drag >= 0) {
            if (m == WM_MOUSEMOVE)
                cc_ev(2, w.drag, frac);
            return 0;
        }
        const int n = static_cast<int>(w.v.rows.size());
        int tab = -1, row = -1;
        const bool close = x >= w.W - cc_px(56) && y < L.head;
        if (m == WM_LBUTTONDOWN && w.v.grab >= 0 && x >= w.W - cc_px(330) && x < w.W - cc_px(68) && y >= cc_px(14) && y < cc_px(50)) {
            cc_ev(7);
            return 0;
        }
        if (x < L.tabw && y >= L.top && y < L.bot) {
            tab = (y - L.top) / L.tabh;
            if (tab >= static_cast<int>(w.v.tabs.size()))
                tab = -1;
        } else if (x >= L.tabw && y >= L.top && y < L.bot) {
            for (int i = 0; i < n; ++i) {
                const int ry = L.top + cc_row_y(i) - w.scroll;
                if (y >= ry && y < ry + cc_row_h(w.v.rows[i])) {
                    row = i;
                    break;
                }
            }
        }
        if (tab != w.hover_tab || row != w.hover_row || close != w.hover_close)
            w.dirty = true;
        w.hover_tab = tab;
        w.hover_row = row;
        w.hover_close = close;
        if (m == WM_LBUTTONDOWN) {
            if (close)
                cc_ev(5);
            else if (tab >= 0)
                cc_ev(1, tab);
            else if (row >= 0) {
                const CcRow& r = w.v.rows[row];
                const int ry = L.top + cc_row_y(row) - w.scroll;
                if (r.kind != 1)
                    cc_ev(4, row);
                else if (r.changed && x >= x1 - cc_px(50) && y < ry + cc_px(30))
                    cc_ev(3, row);
                else {
                    cc_ev(6, row);
                    if (y >= ry + cc_px(26)) {
                        w.drag = row;
                        SetCapture(h);
                        cc_ev(2, row, frac);
                    }
                }
            }
        }
        return 0;
    }
    }
    return DefWindowProcW(h, m, wp, lp);
}
DWORD WINAPI cc_ui_thread(void*)
{
    wchar_t cls[64];
    swprintf(cls, 64, L"ModmeeCreator_%lu_%lu", GetCurrentProcessId(), GetTickCount());
    HINSTANCE hi = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&cc_ui_thread), &hi);
    WNDCLASSW wc{};
    wc.lpfnWndProc = &cc_wndproc;  // ours: the window is destroyed (cc_ui_stop) before this DLL is swapped
    wc.hInstance = hi;
    wc.lpszClassName = cls;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    if (!RegisterClassW(&wc))
        return 0;
    HWND wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, cls, L"Modmee", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, hi, nullptr);
    if (!wnd) {
        UnregisterClassW(cls, hi);
        return 0;
    }
    SetLayeredWindowAttributes(wnd, 0, 246, LWA_ALPHA);
    g_ccw = CcWin{};
    g_cgw = CgWin{};
    if (CC_GRAB) {
        g_cgw.catch_w = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, cls, L"Modmee body", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, hi, nullptr);
        g_cgw.marks_w = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, cls, L"Modmee dots", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, hi, nullptr);
        if (g_cgw.catch_w)
            SetLayeredWindowAttributes(g_cgw.catch_w, 0, 1, LWA_ALPHA);
        if (g_cgw.marks_w)
            SetLayeredWindowAttributes(g_cgw.marks_w, CG_KEY, 175, LWA_COLORKEY | LWA_ALPHA);
    }
    auto cg_hide = [&] {
        if (!g_cgw.shown)
            return;
        if (g_cgw.drag >= 0)
            ReleaseCapture();
        g_cgw.drag = g_cgw.hover = -1;
        ShowWindow(g_cgw.catch_w, SW_HIDE);
        ShowWindow(g_cgw.marks_w, SW_HIDE);
        g_cgw.shown = false;
    };
    HWND game = nullptr;
    uint32_t drawn = 0;
    bool shown = false;
    int lw = 0, lh = 0, lx = 0, ly = 0;
    while (!g_ccui.quit.load()) {
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 15, QS_ALLINPUT);
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE))
            DispatchMessageW(&m);
        {
            std::lock_guard<std::mutex> lk(g_ccui.mx);
            if (g_ccui.view.ver != g_ccw.v.ver || g_ccui.view.open != g_ccw.v.open)
                g_ccw.v = g_ccui.view;
            if (g_ccui.grab.ver != g_cgw.p.ver) {
                g_cgw.p = g_ccui.grab;
                g_cgw.dirty = true;
            }
        }
        const CcView& v = g_ccw.v;
        if (!game || !IsWindow(game)) {
            std::pair<HWND, long> best{nullptr, 0};
            EnumWindows(&cc_enum, reinterpret_cast<LPARAM>(&best));
            game = best.first;
        }
        const HWND fg = GetForegroundWindow();
        const bool want = v.open && game && (fg == game || fg == wnd);
        if (!want) {
            cg_hide();
            if (shown) {
                if (g_ccw.drag >= 0)
                    ReleaseCapture();
                ShowWindow(wnd, SW_HIDE);
                shown = false;
                if (fg == wnd && game)
                    SetForegroundWindow(game);  // the game hears keys and mouse again
            }
            continue;
        }
        RECT cr{};
        POINT o{0, 0};
        GetClientRect(game, &cr);
        ClientToScreen(game, &o);
        g_ccw.s = std::clamp(cr.bottom / 1080.f, 1.f, 2.5f);
        const int W = std::min<int>(cc_px(800), cr.right - cc_px(40)), H = cr.bottom - cc_px(110);
        const int x = o.x + cr.right - W - cc_px(28), y = o.y + cc_px(60);  // right edge: characters stand left of centre
        if (W < 300 || H < 240)
            continue;
        if (cr.bottom > 0)
            g_ccui.aspect.store(static_cast<float>(cr.right) / cr.bottom);
        const bool moved = !shown || W != lw || H != lh || x != lx || y != ly;
        if (moved) {
            g_ccw.W = W;
            g_ccw.H = H;
            SetWindowPos(wnd, HWND_TOPMOST, x, y, W, H, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            shown = true;
            lw = W, lh = H, lx = x, ly = y;
        }
        if (fg == game) {  // open and the game is the active window: take keys and mouse away from it
            ClipCursor(nullptr);
            SetForegroundWindow(wnd);
        }
        if (moved || v.ver != drawn || g_ccw.dirty) {
            g_ccw.dirty = false;
            cc_paint(wnd);
            drawn = v.ver;
        }
        const int gw = x - o.x - cc_px(10), gh = cr.bottom;
        if (CC_GRAB && g_cgw.catch_w && g_cgw.marks_w && g_cgw.p.on && gw > 200) {
            if (!g_cgw.shown || moved || gw != g_cgw.W || gh != g_cgw.H) {
                g_cgw.W = gw, g_cgw.H = gh, g_cgw.GW = cr.right, g_cgw.GH = cr.bottom;
                SetWindowPos(g_cgw.catch_w, HWND_TOPMOST, o.x, o.y, gw, gh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
                SetWindowPos(g_cgw.marks_w, HWND_TOPMOST, o.x, o.y, gw, gh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
                g_cgw.shown = true;
                g_cgw.dirty = true;
            }
            if (g_cgw.dirty) {
                g_cgw.dirty = false;
                cg_paint();
            }
        } else
            cg_hide();
    }
    const bool mine = GetForegroundWindow() == wnd;
    if (g_cgw.drag >= 0)
        ReleaseCapture();
    if (g_cgw.catch_w)
        DestroyWindow(g_cgw.catch_w);
    if (g_cgw.marks_w)
        DestroyWindow(g_cgw.marks_w);
    g_cgw.catch_w = g_cgw.marks_w = nullptr;
    DestroyWindow(wnd);
    if (mine && game && IsWindow(game))
        SetForegroundWindow(game);
    UnregisterClassW(cls, hi);
    return 0;
}
void cc_ui_start()
{
    if (g_ccui.th)
        return;
    g_ccui.quit.store(false);
    g_ccui.th = CreateThread(nullptr, 0, &cc_ui_thread, nullptr, 0, nullptr);
}
void cc_ui_stop()
{
    if (!g_ccui.th)
        return;
    g_ccui.quit.store(true);
    WaitForSingleObject(g_ccui.th, INFINITE);  // its window procedure lives in this DLL: never leave before it is gone
    CloseHandle(g_ccui.th);
    g_ccui.th = nullptr;
}

// ---- measuring what each control moves (needs the skeleton reader) -----------------
struct CcMeas {
    int st = 0;  // 0 off, 1 baseline, 2 set, 3 read, 4 settle
    size_t k = 0;
    int wait = 0, frames = 0, slots = 0;
    uintptr_t ped = 0, store = 0;
    std::vector<Dof> dofs;
    std::vector<float> base, lo, hi;
    std::vector<std::string> names;
    std::vector<CcCtl> out;
    float old = 0;
    bool had = false;
    double t0 = 0;
} g_ccm;
void cc_meas_start() { g_cc_note = "This build cannot measure; it uses the list that came with it."; }
void cc_meas_tick() {}
void cc_meas_end(const char*) {}

// ---- the pages and the keys (game thread) --------------------------------------------------------
struct CcState {
    bool open = false, loaded = false;
    int page = -1;  // -1 the first page ("Overall"), -3 "Face shape", -2 "A person's whole look", else a group
    int sel = 0;
    int f_sex = 1, f_age = 0, f_skin = 0;  // Face and skin filters: 0 any; sex 1 women 2 men
    uint32_t f_who = 0;  // the character the Show filter was last set up for: men first for Jason, women first for Lucia
    uint32_t ver = 0;
    std::string last_sig;
} g_cc;
struct CcKey {
    bool was = false;
    double since = 0, next = 0;
};
// one press, then repeats while held
bool cc_key(int vk, CcKey& k, bool repeat)
{
    const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
    bool hit = false;
    if (down && !k.was) {
        hit = true;
        k.since = g_now;
        k.next = g_now + 0.35;
    } else if (down && repeat && g_now >= k.next) {
        hit = true;
        k.next = g_now + (g_now - k.since > 1.5 ? 0.03 : 0.08);
    }
    k.was = down;
    return hit;
}
float cc_base_of(uint32_t id)
{
    for (auto& [i, v] : *g_shape_base)
        if (i == id)
            return v;
    return 0.f;
}
std::vector<const CcCtl*> cc_page_ctls()
{
    std::vector<const CcCtl*> v;
    if (g_cc.page >= 0 && g_cc.page < static_cast<int>(g_cc_groups.size()))
        for (const auto& c : g_cc_ctls)
            if (c.group == g_cc_groups[g_cc.page] && !cc_hidden(c))
                v.push_back(&c);
    std::stable_sort(v.begin(), v.end(), [](const CcCtl* a, const CcCtl* b) { return a->effect > b->effect; });  // what changes most comes first
    return v;
}
// Tabs: Overall, Face shape (when this build has it), A person's whole look, then the body groups.
constexpr int CC_F = FS_N > 0 ? 1 : 0;
constexpr int CC_PAGE_MIN = CC_F ? -3 : -2;
int cc_tab_of(int page) { return page == -1 ? 0 : page == -3 ? 1 : page == -2 ? 1 + CC_F : page + 2 + CC_F; }
int cc_page_of(int tab) { return tab <= 0 ? -1 : (CC_F && tab == 1) ? -3 : tab == 1 + CC_F ? -2 : tab - 2 - CC_F; }
bool cc_fs_scale(int c) { return FS_CTLS[c].kind <= FS_SA; }
#include "people_tags.inc"
const char* const CC_SEX[] = {"everyone", "women", "men"};
const char* const CC_AGE[] = {"any age", "young adult", "middle-aged", "older"};
const char* const CC_SKIN[] = {"any skin type", "cau", "lat", "afr", "asi", "mea", "sas"};
const PTag* cc_tag(const std::string& model)
{
    for (const auto& t : PEOPLE_TAGS)
        if (model == t.name)
            return &t;
    return nullptr;
}
// 1 woman, 2 man, 0 not known: from the head part name, else from the list made by first name (people_tags.inc)
int cc_sex(const std::string& model, const PTag* t)
{
    if (t)
        return t->sex;
    for (const auto& n : PEOPLE_SEX_BY_NAME)
        if (model == n.name)
            return n.sex;
    return 0;
}
constexpr int CC_FACE_FIXED = 6;  // rows above the people on the Face and skin page
// The people the Face and skin page lists (indexes into g_people). A filter on age or skin type shows only the
// people whose head part name is known. Adults only either way: every pick goes through src_adult.
std::vector<int> cc_face_people()
{
    if (g_people.empty())
        people_load();
    if (g_cc.f_who != g_who_played) {  // the list starts on the character's own sex; a click on Show changes it
        g_cc.f_who = g_who_played;
        g_cc.f_sex = g_who_played == 0x072B3FF4u ? 2 : 1;
    }
    std::vector<int> v;
    for (size_t i = 0; i < g_people.size(); ++i) {
        const PTag* t = cc_tag(g_people[i].first);
        if (g_cc.f_age && (!t || t->age != g_cc.f_age))
            continue;
        if (g_cc.f_skin && (!t || t->skin != g_cc.f_skin))
            continue;
        if (g_cc.f_sex && cc_sex(g_people[i].first, t) != g_cc.f_sex)  // only people known to be that; the rest are under "everyone"
            continue;
        v.push_back(static_cast<int>(i));
    }
    return v;
}
void cc_touch()
{
    g_cc_dirty = true;
    g_cc_save_at = g_now + 1.0;
}
void cc_build(CcView& v)
{
    char b[96];
    v.rows.clear();
    v.tabs.clear();
    v.tab_changed.clear();
    v.tabs.emplace_back("Overall");
    v.tab_changed.push_back(g_cc_size > 0 || g_jg_v[0] > 0 || g_jg_v[1] > 0 || cf_any());
    if (CC_F) {
        v.tabs.emplace_back("Face shape");
        bool ch = false;
        for (int c = 0; c < FS_N; ++c)
            ch = ch || g_fs_v[c] != 0;
        v.tab_changed.push_back(ch);
    }
    v.tabs.emplace_back("A person's whole look");
    v.tab_changed.push_back(cc_other() ? ol_on() : !g_cfg.enabled ? false : !src_default());
    for (const auto& g : g_cc_groups) {
        bool ch = false;
        for (const auto& c : g_cc_ctls)
            ch = ch || (c.group == g && g_cc_over.count(c.id));
        v.tabs.push_back(g);
        v.tab_changed.push_back(ch);
    }
    g_cc.page = std::clamp(g_cc.page, CC_PAGE_MIN, static_cast<int>(g_cc_groups.size()) - 1);
    v.tab = cc_tab_of(g_cc.page);
    if (cc_other())
        v.base = g_cc_who != PERSCHAR_JASON ? "This character: their own look, with their own settings"
                 : ol_on()                  ? std::string("Jason: wearing the look of ") + ol_label() + "   (change it on the page 'A person's whole look')"
                                            : "Jason: his own look   (another person's: on the page 'A person's whole look')";
    else
    v.base = std::string("Base look: ") + (!g_cfg.enabled ? "Lucia" : src_default() ? "Mandy" : "someone else") + "   (change it on the page 'A person's whole look')";
    if (g_cc.page == -3) {
        // Her own head bones, moved and scaled: nobody's look is copied.
        for (int c = 0; c < FS_N; ++c) {
            const FsCtl& k = FS_CTLS[c];
            CcRow r;
            r.kind = 1;
            r.text = k.label;
            if (cc_fs_scale(c))
                snprintf(b, sizeof b, "%+.0f %%", g_fs_v[c] * 100.f);
            else
                snprintf(b, sizeof b, "%+.1f mm", g_fs_v[c] * 1000.f);
            r.value = b;
            r.frac = (g_fs_v[c] - k.lo) / (k.hi - k.lo);
            r.base = (0 - k.lo) / (k.hi - k.lo);
            r.changed = g_fs_v[c] != 0;
            v.rows.push_back(r);
        }
        CcRow r;
        r.kind = 0;
        r.text = "Reset the face shape";
        v.rows.push_back(r);
    } else if (g_cc.page == -2 && g_cc_who != PERSCHAR_JASON && cc_other()) {
        CcRow r;
        r.kind = 0;
        r.text = "Another person's look goes onto Lucia and Jason only";
        v.rows.push_back(r);
    } else if (g_cc.page == -2 && cc_other()) {
        // Jason: the person's head, skin and body parts go onto him, his clothes stay (other_look.inc). Adults only.
        CcRow r;
        r.kind = 0;
        r.text = ol_on() ? std::string("Jason's own look   (now: ") + ol_label() + ")" : ol_busy() ? "Jason's own look   (busy...)" : "Jason's own look   (on now)";
        v.rows.push_back(r);
        r.text = "The nearest person (stand within 4 m)";
        v.rows.push_back(r);
        r.text = std::string("Show: ") + CC_SEX[g_cc.f_sex] + (g_cc.f_sex ? "   (people whose name does not say are under everyone)" : "") + "   (click to change)";
        v.rows.push_back(r);
        r.text = std::string("Age: ") + CC_AGE[g_cc.f_age] + "   (click to change)";
        v.rows.push_back(r);
        r.text = std::string("Skin type: ") + CC_SKIN[g_cc.f_skin] + "   (click to change)";
        v.rows.push_back(r);
        for (int i : cc_face_people()) {
            r.text = g_people[i].second;
            if (const PTag* t = cc_tag(g_people[i].first))
                r.text += std::string("   -   ") + (t->sex == 1 ? "woman" : "man") + ", " + CC_AGE[t->age] + ", " + CC_SKIN[t->skin];
            else if (const int sx = cc_sex(g_people[i].first, nullptr))
                r.text += std::string("   -   ") + (sx == 1 ? "woman" : "man");
            v.rows.push_back(r);
        }
    } else if (g_cc.page == -2) {
        // The game has no face, skin or age sliders: all three are built into the head and body parts. So a face
        // comes with its person: their head, skin and age go onto her, the body sliders and size stay on top.
        CcRow r;
        r.kind = 0;
        r.text = "Lucia's own face and skin";
        v.rows.push_back(r);
        r.text = "Mandy";
        v.rows.push_back(r);
        r.text = "The nearest person (stand within 4 m)";
        v.rows.push_back(r);
        r.text = std::string("Show: ") + CC_SEX[g_cc.f_sex] + (g_cc.f_sex ? "   (people whose name does not say are under everyone)" : "") + "   (click to change)";
        v.rows.push_back(r);
        r.text = std::string("Age: ") + CC_AGE[g_cc.f_age] + "   (click to change)";
        v.rows.push_back(r);
        r.text = std::string("Skin type: ") + CC_SKIN[g_cc.f_skin] + "   (click to change)";
        v.rows.push_back(r);
        for (int i : cc_face_people()) {
            r.text = g_people[i].second;
            if (const PTag* t = cc_tag(g_people[i].first))
                r.text += std::string("   -   ") + (t->sex == 1 ? "woman" : "man") + ", " + CC_AGE[t->age] + ", " + CC_SKIN[t->skin];
            else if (const int sx = cc_sex(g_people[i].first, nullptr))
                r.text += std::string("   -   ") + (sx == 1 ? "woman" : "man");
            v.rows.push_back(r);
        }
    } else if (g_cc.page < 0) {
        CcRow r;
        r.kind = 1;
        r.text = "Body size";
        const float base = cc_size_base();
        const float size = cc_size_now();
        snprintf(b, sizeof b, "%.3f", size);
        r.value = b;
        r.frac = (size - CC_MIN_SIZE) / (CC_MAX_SIZE - CC_MIN_SIZE);
        r.base = (base - CC_MIN_SIZE) / (CC_MAX_SIZE - CC_MIN_SIZE);
        r.changed = g_cc_size > 0;
        v.rows.push_back(r);
        r = {};
        r.kind = 0;
        r.text = g_cc_ctls.empty() ? "No slider list found (the modmee_controls_default files belong next to the mod)" : "Body sliders: the list that came with the mod";
        v.rows.push_back(r);
        r.text = "Reset everything to the base look";
        v.rows.push_back(r);
        r.text = un_manual_on() ? "Naked: ON (click to dress again)" : "Naked: off (click to take the clothes off while adjusting)";
        v.rows.push_back(r);
        for (int c = 0; c < JG_N; ++c) {  // jiggle: 0 is the game's own motion
            const JgCtl& k = JG_CTLS[c];
            r = {};
            r.kind = 1;
            r.text = k.label;
            if (c < 2 && g_jg_v[c] <= 0)
                r.value = "off";
            else {
                snprintf(b, sizeof b, "%.0f %%", g_jg_v[c] * 100.f);
                r.value = b;
            }
            r.frac = (g_jg_v[c] - k.lo) / (k.hi - k.lo);
            r.base = (k.def - k.lo) / (k.hi - k.lo);
            r.changed = g_jg_v[c] != k.def;
            v.rows.push_back(r);
        }
        for (int c = 0; c < CF_N; ++c) {  // clothes fit: centimetres outward (+) or inward (-), 0 is the game's own fit
            r = {};
            r.kind = 1;
            r.text = CF_CTLS[c].label;
            if (g_cf_v[c] == 0)
                r.value = "as made";
            else {
                snprintf(b, sizeof b, "%+.1f cm", g_cf_v[c]);
                r.value = b;
            }
            r.frac = (g_cf_v[c] - CF_CTLS[c].lo) / (FIT_HI - CF_CTLS[c].lo);
            r.base = (0 - CF_CTLS[c].lo) / (FIT_HI - CF_CTLS[c].lo);
            r.changed = g_cf_v[c] != 0;
            v.rows.push_back(r);
        }
    } else {
        for (const CcCtl* c : cc_page_ctls()) {
            CcRow r;
            r.kind = 1;
            r.text = cc_nice(c->label);
            const auto it = g_cc_over.find(c->id);
            const float base = cc_base_of(c->id);
            const float val = it != g_cc_over.end() ? it->second : base;
            snprintf(b, sizeof b, "%.2f", val);
            r.value = b;
            r.frac = (val - CC_MIN_CTL) / (CC_MAX_CTL - CC_MIN_CTL);
            r.base = (base - CC_MIN_CTL) / (CC_MAX_CTL - CC_MIN_CTL);
            if (c->rev)
                r.frac = 1.f - r.frac, r.base = 1.f - r.base;  // to the right is always bigger
            r.changed = it != g_cc_over.end();
            v.rows.push_back(r);
        }
    }
    g_cc.sel = std::clamp(g_cc.sel, 0, std::max(0, static_cast<int>(v.rows.size()) - 1));
    v.sel = g_cc.sel;
    v.note = g_cc_note;
    v.open = g_cc.open;
    v.grab = CC_GRAB ? (g_cg_on ? 1 : 0) : -1;
    const bool busy = ol_busy() || (g_who_played != 0x072B3FF4u && g_cfg.enabled && (g_bc_want.load() != -1 || g_stage == Stage::WaitModel || g_stage == Stage::BuildMandy));
    v.busy = busy ? 1 + static_cast<int>(g_now * 10.0) % 8 : 0;
}
void cc_publish()
{
    CcView v;
    cc_build(v);
    std::string sig = v.base + "|" + v.note + "|" + std::to_string(v.sel) + "|" + std::to_string(v.tab) + (v.open ? "o" : "c") + std::to_string(v.grab) + "b" + std::to_string(v.busy);
    for (size_t i = 0; i < v.tabs.size(); ++i)
        sig += v.tabs[i] + (v.tab_changed[i] ? "*" : "") + ",";
    for (auto& r : v.rows)
        sig += r.text + "=" + r.value + (r.changed ? "*" : "") + ";";
    if (sig == g_cc.last_sig)
        return;
    g_cc.last_sig = sig;
    v.ver = ++g_cc.ver;
    std::lock_guard<std::mutex> lk(g_ccui.mx);
    g_ccui.view = std::move(v);
}
void cc_toggle()
{
    g_cc.open = !g_cc.open;
    if (g_cc.open) {
        cc_ui_start();
        if (g_cc_ctls.empty())
            cc_ctl_load();
        if (g_cc_ctls.empty() && g_cc_note.empty())
            g_cc_note = "No slider list found: the modmee_controls_default files belong next to the mod.";
    }
    logf("creator: %s", g_cc.open ? "opened (the panel takes keyboard and mouse from the game)" : "closed");
    cc_publish();
}
void cc_reset_all()
{
    g_cc_over.clear();
    g_cc_size = 0;
    for (int c = 0; c < FS_N; ++c)
        g_fs_v[c] = 0;
    g_fs_dirty = true;
    for (int c = 0; c < JG_N; ++c)
        g_jg_v[c] = JG_CTLS[c].def;
    g_jg_dirty = true;
    for (float& x : g_cf_v)
        x = 0;
    g_cf_dirty = true;
    g_cc_retry_all = true;
    cc_touch();
    g_cc_note = "Everything is back at the base look.";
    logf("creator: reset to the base look");
}
// one slider to a value; row is the row on the page shown
constexpr int CC_OV0 = 4;  // page Overall: the first slider row after size, measure, reset, naked
void cc_set_row(int row, bool have_frac, float frac, int step, bool reset)
{
    if (g_cc.page == -2)
        return;  // no sliders there
    if (g_cc.page == -3) {
        if (row < 0 || row >= FS_N)
            return;
        const FsCtl& k = FS_CTLS[row];
        const float unit = cc_fs_scale(row) ? 0.01f : 0.0005f;  // 1 % or half a millimetre a step
        float nv = reset ? 0 : have_frac ? k.lo + frac * (k.hi - k.lo) : g_fs_v[row] + step * unit;
        nv = std::round(nv / unit) * unit;
        if (std::fabs(nv) < unit * 0.5f)
            nv = 0;
        g_fs_v[row] = std::clamp(nv, k.lo, k.hi);
        g_fs_dirty = true;
        cc_touch();
        return;
    }
    if (g_cc.page < 0) {
        if (row >= CC_OV0 && row < CC_OV0 + JG_N) {
            const JgCtl& k = JG_CTLS[row - CC_OV0];
            float nv = reset ? k.def : have_frac ? k.lo + frac * (k.hi - k.lo) : g_jg_v[row - CC_OV0] + step * 0.05f;
            g_jg_v[row - CC_OV0] = std::clamp(std::round(nv * 20.f) / 20.f, k.lo, k.hi);
            g_jg_dirty = true;
            cc_touch();
            return;
        }
        if (row >= CC_OV0 + JG_N && row < CC_OV0 + JG_N + CF_N) {
            float& x = g_cf_v[row - CC_OV0 - JG_N];
            const float lo = CF_CTLS[row - CC_OV0 - JG_N].lo;
            const float nv = reset ? 0.f : have_frac ? lo + frac * (FIT_HI - lo) : x + step * 0.5f;
            x = std::clamp(std::round(nv * 2.f) / 2.f, lo, FIT_HI);
            g_cf_dirty = true;
            cc_touch();
            return;
        }
        if (row != 0)
            return;
        if (reset)
            g_cc_size = 0;
        else {
            const float cur = cc_size_now();
            const float nv = have_frac ? CC_MIN_SIZE + frac * (CC_MAX_SIZE - CC_MIN_SIZE) : cur + step * 0.005f;
            g_cc_size = std::clamp(std::round(nv * 1000.f) / 1000.f, cc_other() ? std::max(cc_size_base(), CC_MIN_SIZE) : CC_MIN_SIZE, CC_MAX_SIZE);  // never below Lucia's own size, and never below the character's own
        }
        cc_touch();
        return;
    }
    const auto ctls = cc_page_ctls();
    if (row < 0 || row >= static_cast<int>(ctls.size()))
        return;
    const uint32_t id = ctls[row]->id;
    if (reset) {
        if (g_cc_over.erase(id)) {
            g_cc_retry.insert(id);
            cc_touch();
        }
        return;
    }
    if (ctls[row]->rev)
        frac = 1.f - frac, step = -step;
    const auto it = g_cc_over.find(id);
    const float cur = it != g_cc_over.end() ? it->second : cc_base_of(id);
    const float nv = have_frac ? std::round((CC_MIN_CTL + frac * (CC_MAX_CTL - CC_MIN_CTL)) * 100.f) / 100.f : std::round((cur + step * 0.05f) * 20.f) / 20.f;
    g_cc_over[id] = std::clamp(nv, CC_MIN_CTL, CC_MAX_CTL);
    g_cc_retry.insert(id);
    cc_touch();
}
#if CC_GRAB
// ---- "Drag on the body", game thread: where the dots are, and what a drag does. Each dot sits on a bone (or between
// two) and has up to two of the game's own body controls: one for dragging sideways, one for up and down.
struct CgRegion {
    const char* name;
    int who;  // 0 everyone, 1 Lucia, 2 the others
    const char* a;  // the dot sits at bone a, or t of the way from a to b
    const char* b;
    float t;
    uint32_t hm, hl;  // sideways: the "more" and the "less" input (0: none)
    const char* hname;
    uint32_t vm, vl;  // up/down
    const char* vname;
    uint32_t am, al;  // Shift + sideways
    const char* aname;
    uint32_t bm, bl;  // Shift + up/down
    const char* bname;
};
const CgRegion CG_REGIONS[] = {
    {"Neck", 0, "skel_neck1", nullptr, 0, 0x334633c1u, 0xefc4dbffu, "Neck fat", 0x97d111cfu, 0, "Neck muscle", 0, 0, nullptr, 0, 0, nullptr},
    {"Shoulder", 0, "skel_l_upperarm", nullptr, 0, 0x6d8264cau, 0xfb039566u, "Shoulders fat", 0xab82da7bu, 0, "Shoulders muscle", 0, 0, nullptr, 0, 0, nullptr},
    {"Shoulder", 0, "skel_r_upperarm", nullptr, 0, 0x6d8264cau, 0xfb039566u, "Shoulders fat", 0xab82da7bu, 0, "Shoulders muscle", 0, 0, nullptr, 0, 0, nullptr},
    {"Chest", 2, "skel_spine3", nullptr, 0, 0xfbc18785u, 0x47164eb7u, "Chest fat", 0xf8ca1901u, 0, "Chest muscle", 0, 0, nullptr, 0xa064c82bu, 0x9b89a2b0u, "Chest height"},
    {"Breasts", 1, "sec_l_full_breast", nullptr, 0, 0x377b0101u, 0x48f90678u, "Breast size", 0xf9bc636eu, 0x12b6dd5fu, "Breast height", 0xb3e7142fu, 0x36c800c8u, "Breasts apart", 0x8a7d0c78u, 0xb2efcb7fu,
     "Round and high-set"},
    {"Chest", 1, "sec_r_full_breast", nullptr, 0, 0xf9dc7b4cu, 0xc7717edfu, "Cleavage", 0xa064c82bu, 0x9b89a2b0u, "Chest height", 0xfbc18785u, 0x47164eb7u, "Chest fat", 0xf8ca1901u, 0, "Chest muscle"},
    {"Upper arm", 0, "skel_l_upperarm", "skel_l_forearm", 0.5f, 0xc8a41369u, 0x5a7029e5u, "Upper arms fat", 0x37657a6bu, 0, "Upper arms muscle", 0xa981e727u, 0, "Triceps muscle", 0xc0fd5915u, 0, "Biceps muscle"},
    {"Upper arm", 0, "skel_r_upperarm", "skel_r_forearm", 0.5f, 0xc8a41369u, 0x5a7029e5u, "Upper arms fat", 0x37657a6bu, 0, "Upper arms muscle", 0xa981e727u, 0, "Triceps muscle", 0xc0fd5915u, 0, "Biceps muscle"},
    {"Forearm", 0, "skel_l_forearm", "skel_l_hand", 0.45f, 0x7e5f130bu, 0x49c5ac98u, "Forearms fat", 0x33c4e1eau, 0, "Forearms muscle", 0, 0, nullptr, 0, 0, nullptr},
    {"Forearm", 0, "skel_r_forearm", "skel_r_hand", 0.45f, 0x7e5f130bu, 0x49c5ac98u, "Forearms fat", 0x33c4e1eau, 0, "Forearms muscle", 0, 0, nullptr, 0, 0, nullptr},
    {"Belly", 0, "skel_spine0", "skel_spine1", 0.5f, 0xefc858c0u, 0x74a5940eu, "Belly fat", 0x860a629au, 0, "Belly muscle", 0xa1aede2au, 0, "Belly roundness", 0, 0, nullptr},
    {"Love handles", 0, "skel_l_thigh", "skel_spine1", 0.55f, 0xb0c81e7fu, 0x9ffec641u, "Love handles fat", 0x3f088cd7u, 0, "Love handles muscle", 0, 0, nullptr, 0, 0, nullptr},
    {"Love handles", 0, "skel_r_thigh", "skel_spine1", 0.55f, 0xb0c81e7fu, 0x9ffec641u, "Love handles fat", 0x3f088cd7u, 0, "Love handles muscle", 0, 0, nullptr, 0, 0, nullptr},
    {"Hips", 0, "skel_l_thigh", nullptr, 0, 0x0978bf99u, 0x596b89f1u, "Hips fat", 0xfc1aaed3u, 0, "Hips muscle", 0x6c83d62bu, 0, "Hip width", 0xa64a2b22u, 0xee16a69cu, "Hip height"},
    {"Hips", 0, "skel_r_thigh", nullptr, 0, 0x0978bf99u, 0x596b89f1u, "Hips fat", 0xfc1aaed3u, 0, "Hips muscle", 0x6c83d62bu, 0, "Hip width", 0xa64a2b22u, 0xee16a69cu, "Hip height"},
    {"Butt", 0, "skel_pelvis", nullptr, 0, 0xb65f7951u, 0x1d70bfc2u, "Butt fat", 0x5a502ae2u, 0, "Butt size", 0, 0, nullptr, 0x2267feebu, 0, "Butt muscle"},
    {"Thigh", 0, "skel_l_thigh", "skel_l_calf", 0.5f, 0x525a6395u, 0x7636ca63u, "Thighs fat", 0x9e37dc2eu, 0, "Thighs muscle", 0, 0, nullptr, 0, 0, nullptr},
    {"Thigh", 0, "skel_r_thigh", "skel_r_calf", 0.5f, 0x525a6395u, 0x7636ca63u, "Thighs fat", 0x9e37dc2eu, 0, "Thighs muscle", 0, 0, nullptr, 0, 0, nullptr},
    {"Calf", 0, "skel_l_calf", "skel_l_foot", 0.4f, 0x4c92b04au, 0xb3925c52u, "Calves fat", 0x798aa11fu, 0, "Calves muscle", 0, 0, nullptr, 0, 0, nullptr},
    {"Calf", 0, "skel_r_calf", "skel_r_foot", 0.4f, 0x4c92b04au, 0xb3925c52u, "Calves fat", 0x798aa11fu, 0, "Calves muscle", 0, 0, nullptr, 0, 0, nullptr},
    {"Back", 0, "skel_spine2", nullptr, 0, 0x722b3991u, 0xe79422cfu, "Back fat", 0x083e8443u, 0, "Back muscle", 0, 0, nullptr, 0, 0, nullptr},
};
constexpr int CG_N = static_cast<int>(std::size(CG_REGIONS));
static_assert(CG_N <= CG_MAX);
int g_cg_map[CG_MAX] = {};  // dot on the screen -> row of CG_REGIONS, as last told to the panel
int g_cg_shown = 0;
bool cg_has(uint32_t id)
{
    return id && std::any_of(g_cc_ctls.begin(), g_cc_ctls.end(), [&](const CcCtl& c) { return c.id == id && !cc_hidden(c); });
}
float cg_val(uint32_t id)
{
    const auto it = g_cc_over.find(id);
    return it != g_cc_over.end() ? it->second : cc_base_of(id);
}
// one value for a control with a "more" and a "less" input: above zero is more, below zero is less
float cg_pair(uint32_t m, uint32_t l)
{
    if (!cg_has(m))
        return 0;
    return (cg_val(m) - cc_base_of(m)) - (cg_has(l) ? cg_val(l) - cc_base_of(l) : 0.f);
}
void cg_pair_add(uint32_t m, uint32_t l, float d, bool reset)
{
    if (!cg_has(m))
        return;
    const bool hl = cg_has(l);
    const float bm = cc_base_of(m), bl = hl ? cc_base_of(l) : 0.f;
    const float lo = hl ? -(CC_MAX_CTL - bl) : CC_MIN_CTL - bm, hi = CC_MAX_CTL - bm;
    const float s = reset ? 0.f : std::clamp(cg_pair(m, l) + d, std::min(lo, 0.f), std::max(hi, 0.f));
    auto put = [](uint32_t id, float v, float base) {
        if (std::fabs(v - base) < 1e-4f) {
            if (!g_cc_over.erase(id))
                return;
        } else
            g_cc_over[id] = std::clamp(v, CC_MIN_CTL, CC_MAX_CTL);
        g_cc_retry.insert(id);
    };
    put(m, bm + (hl ? std::max(s, 0.f) : s), bm);
    if (hl)
        put(l, bl + std::max(-s, 0.f), bl);
    cc_touch();
}
void cg_event(const CcEv& e)
{
    if (e.a < 0 || e.a >= g_cg_shown)
        return;
    const CgRegion& r = CG_REGIONS[g_cg_map[e.a]];
    if (e.type == 8)
        cg_pair_add(r.hm, r.hl, e.f, false);
    else if (e.type == 9)
        cg_pair_add(r.vm, r.vl, e.f, false);
    else if (e.type == 11)
        cg_pair_add(r.am, r.al, e.f, false);
    else if (e.type == 12)
        cg_pair_add(r.bm, r.bl, e.f, false);
    else {
        cg_pair_add(r.hm, r.hl, 0, true);
        cg_pair_add(r.vm, r.vl, 0, true);
        cg_pair_add(r.am, r.al, 0, true);
        cg_pair_add(r.bm, r.bl, 0, true);
    }
}
void cg_tick()
{
    static bool was = false;
    static uint32_t ver = 0;
    static double say_at = 0;
    if (!(g_cg_on && g_cc.open)) {
        if (was) {
            std::lock_guard<std::mutex> lk(g_ccui.mx);
            g_ccui.grab = CgPub{};
            g_ccui.grab.ver = ++ver;
        }
        was = false;
        return;
    }
    was = true;
    CgPub p;
    p.on = true;
    StSkel s;
    const uintptr_t pp = player_ptr();
    vise::NativeCall c1{}, c2{}, c3{};
    c2.push_i32(2);
    const bool ok = pp && site_ok(S_BONE_ID_TO_IDX) && site_ok(S_SKEL_WORLD_POS) && st_open(pp, s) && call(0x13D4BE90ACAD1FDAULL, c1) &&  // GET_FINAL_RENDERED_CAM_COORD
                    call(0x7A22D9359FD97A42ULL, c2) && call(0xE1AF7095FB508868ULL, c3);                                                 // ..._ROT (order 2), ..._FOV
    if (ok) {
        const vise::Vec3 cam = c1.return_vec3(), rot = c2.return_vec3();
        const float fov = c3.return_f32(), aspect = g_ccui.aspect.load();
        const float rk = g_cg_rad ? 1.f : 0.0174532925f, rx = rot.x * rk, rz = rot.z * rk;
        const float f[3] = {-std::sin(rz) * std::cos(rx), std::cos(rz) * std::cos(rx), std::sin(rx)};
        const float r[3] = {std::cos(rz), std::sin(rz), 0.f};
        const float u[3] = {r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]};
        float th = std::tan(std::clamp(fov * g_cg_fovk, 5.f, 150.f) * 0.5f * 0.0174532925f), tw = th * aspect;
        if (g_cg_hfov)
            tw = th, th = tw / aspect;
        auto bone = [&](const char* n, float* o) {
            if (!n)
                return false;
            const int b = un_bone_idx(s.obj, st_bone_id(n));
            StV4 w;
            if (b < 0 || !st_world_pos(s.obj, b, w) || !std::isfinite(w.x + w.y + w.z))
                return false;
            o[0] = w.x, o[1] = w.y, o[2] = w.z;
            return true;
        };
        auto screen = [&](const float* w, float& sx, float& sy) {
            const float d[3] = {w[0] - cam.x, w[1] - cam.y, w[2] - cam.z};
            const float z = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
            if (!(z > 0.05f))
                return false;
            sx = 0.5f + 0.5f * (d[0] * r[0] + d[1] * r[1] + d[2] * r[2]) / (z * tw);
            sy = 0.5f - 0.5f * (d[0] * u[0] + d[1] * u[1] + d[2] * u[2]) / (z * th);
            return std::isfinite(sx + sy) && sx > -0.2f && sx < 1.2f && sy > -0.2f && sy < 1.2f;
        };
        float pel[3] = {0, 0, 0}, px = 0.5f, py = 0.5f;
        const bool pel_bone = bone("skel_pelvis", pel);
        const bool have_pel = pel_bone && screen(pel, px, py);
        if (have_pel)
            p.cx = px;
        const bool lucia = !cc_other();
        for (int i = 0; i < CG_N && p.n < CG_MAX; ++i) {
            const CgRegion& g = CG_REGIONS[i];
            if ((g.who == 1 && !lucia) || (g.who == 2 && lucia))
                continue;
            const int has = (cg_has(g.hm) ? 1 : 0) | (cg_has(g.vm) ? 2 : 0) | (cg_has(g.am) ? 4 : 0) | (cg_has(g.bm) ? 8 : 0);
            if (!has)
                continue;
            const int k = p.n++;
            g_cg_map[k] = i;
            p.name[k] = g.name, p.hname[k] = g.hname, p.vname[k] = g.vname, p.aname[k] = g.aname, p.bname[k] = g.bname;
            p.as[k] = cg_pair(g.am, g.al), p.bs[k] = cg_pair(g.bm, g.bl);
            p.has[k] = static_cast<char>(has);
            p.hs[k] = cg_pair(g.hm, g.hl), p.vs[k] = cg_pair(g.vm, g.vl);
            float a[3], b[3];
            if (!bone(g.a, a))
                continue;
            if (g.b && bone(g.b, b))
                for (int q = 0; q < 3; ++q)
                    a[q] += (b[q] - a[q]) * g.t;
            p.ok[k] = screen(a, p.x[k], p.y[k]) ? 1 : 0;
        }
        if (g_now >= say_at) {
            say_at = g_now + 10.0;
            int vis = 0;
            for (int k = 0; k < p.n; ++k)
                vis += p.ok[k];
            logf("grab: %d dots, %d on the screen; camera %.2f %.2f %.2f, turned %.1f %.1f %.1f, angle %.1f (x%.2f%s), picture %.3f; hips at %.3f %.3f%s; hips in the world %.2f %.2f %.2f (%s), turn in %s", p.n, vis, cam.x, cam.y,
                 cam.z, rot.x, rot.y, rot.z, fov, g_cg_fovk, g_cg_hfov ? ", sideways" : "", aspect, px, py, have_pel ? "" : " (not found)", pel[0], pel[1], pel[2],
                 pel_bone ? "read" : "NOT read", g_cg_rad ? "radians" : "degrees");
        }
    } else if (g_now >= say_at) {
        say_at = g_now + 10.0;
        logf("grab: the body or the camera could not be read (player %d, bone look-up %d, bone positions %d)", pp ? 1 : 0, site_ok(S_BONE_ID_TO_IDX) ? 1 : 0, site_ok(S_SKEL_WORLD_POS) ? 1 : 0);
    }
    g_cg_shown = p.n;
    p.ver = ++ver;
    std::lock_guard<std::mutex> lk(g_ccui.mx);
    g_ccui.grab = p;
}
#endif
void cc_tick()
{
    if (g_cc.loaded && g_who_played && g_who_played != g_cc_who) {  // another story character: their own choices, never the other one's
        if (g_cc_dirty)
            cc_save();  // still to the file of the one played before
        g_cc_who = g_who_played;
        cc_load();
        cc_ctl_load();
        g_cc_retry_all = true;
        g_cc_note = "Another character: this one has their own settings.";
        logf("creator: character %08x is played now - their own file %ls", g_cc_who, cc_char_file().filename().c_str());
    }
    if (!g_cc.loaded && (g_who_played || g_now > 8.0)) {  // wait until it is known who is played
        g_cc.loaded = true;
        g_cc_who = g_who_played;
        cc_load();
        cc_ctl_load();
        if (!g_cc_ctls.empty())
            logf("creator: %zu named body sliders in %zu groups", g_cc_ctls.size(), g_cc_groups.size());
    }
    cc_meas_tick();
    fs_tick();
    jg_tick();
    cf_tick();
    if (g_cc_dirty && g_now >= g_cc_save_at)
        cc_save();
    static CcKey kf5, kup, kdn, kl, kr, kent, kback, kdel, kesc, kpu, kpd;
    // Chiev VI: no F5; the editor is opened from the Chiev VI menu (Appearance > Character Editor (By Modmee)).
    (void)kf5;
    ChievShared* chs = chiev_shared();
    const bool f5 = chs && InterlockedExchange(&chs->open_request, 0) != 0;
    if (chs) {
        chs->open = g_cc.open ? 1 : 0;
        chs->in_use = (g_cfg.enabled || ol_on() || g_cc_size > 0.0001f || !g_cc_over.empty() || g_cc.open) ? 1 : 0;
        chs->alive = static_cast<LONG>(GetTickCount());
    }
    DWORD pid = 0;
    if (HWND w = GetForegroundWindow())
        GetWindowThreadProcessId(w, &pid);
    const bool front = pid == GetCurrentProcessId();
    if (f5 && front)
        cc_toggle();
    std::vector<CcEv> evs;
    {
        std::lock_guard<std::mutex> lk(g_ccui.mx);
        evs.swap(g_ccui.ev);
    }
#if CC_GRAB
    cg_tick();
#endif
    if (!g_cc.open) {
        kup.was = kdn.was = kl.was = kr.was = kent.was = kback.was = kdel.was = kesc.was = kpu.was = kpd.was = true;  // a key held while opening does nothing
        return;
    }
    const int ngroups = static_cast<int>(g_cc_groups.size());
    auto button = [&](int row) {
        if (g_cc.page == -3) {
            if (row == FS_N) {
                for (int c = 0; c < FS_N; ++c)
                    g_fs_v[c] = 0;
                g_fs_dirty = true;
                cc_touch();
                g_cc_note = "The face shape is back at the game's own.";
            }
            return;
        }
        if (g_cc.page == -2) {
            if (cc_other() && g_cc_who != PERSCHAR_JASON) {
                g_cc_note = "Another person's look goes onto Lucia and Jason only.";
                return;
            }
            if (cc_other()) {  // Jason: rows are his own look, the nearest person, three filters, then the people
                if (row == 0)
                    ol_ask(0, 0, "");
                else if (row == 1)
                    ol_ask(1, 0, "");
                else if (row == 2)
                    g_cc.f_sex = (g_cc.f_sex + 1) % 3;
                else if (row == 3)
                    g_cc.f_age = (g_cc.f_age + 1) % 4;
                else if (row == 4)
                    g_cc.f_skin = (g_cc.f_skin + 1) % 7;
                else {
                    const auto ppl = cc_face_people();
                    const int k = row - 5;
                    if (k >= 0 && k < static_cast<int>(ppl.size())) {
                        g_cc_note = "Taking the look of " + g_people[ppl[k]].second + " (adults only; it can take some seconds to load).";
                        ol_ask(2, vise::game::model_hash64(g_people[ppl[k]].first.c_str()), g_people[ppl[k]].second);
                    }
                }
                if (row >= 2 && row <= 4)
                    g_cc.sel = row;
                cc_touch();
                return;
            }
            if (row == 0) {
                g_bc_want.store(-4);
                g_cc_note = "Lucia's own face and skin.";
            } else if (row == 1) {
                g_bc_want.store(-3);
                g_cc_note = "Mandy's face and skin.";
            } else if (row == 2) {
                g_bc_want.store(-2);
                g_cc_note = "Taking the look of the nearest person (adults only; nobody within 4 m: nothing happens).";
            } else if (row == 3)
                g_cc.f_sex = (g_cc.f_sex + 1) % 3;
            else if (row == 4)
                g_cc.f_age = (g_cc.f_age + 1) % 4;
            else if (row == 5)
                g_cc.f_skin = (g_cc.f_skin + 1) % 7;
            else {
                const auto ppl = cc_face_people();
                const int k = row - CC_FACE_FIXED;
                if (k >= 0 && k < static_cast<int>(ppl.size())) {
                    g_bc_want.store(ppl[k]);
                    g_cc_note = "Taking the face and skin of " + g_people[ppl[k]].second + " (adults only; it can take some seconds to load).";
                }
            }
            if (row >= 3 && row <= 5)
                g_cc.sel = row;
            return;
        }
        if (g_cc.page >= 0)
            return;
        if (row == 1) {
            g_cc_note.clear();
            cc_meas_start();
        } else if (row == 2)
            cc_reset_all();
        else if (row == 3)
            g_cc_note = un_manual_set(!un_manual_on());
    };
    for (const CcEv& e : evs) {
        if (e.type == 5) {
            if (g_cc.open)
                cc_toggle();
            return;
        }
        if (g_ccm.st)
            continue;  // measuring: hands off
        if (e.type == 1) {
            g_cc.page = std::clamp(cc_page_of(e.a), CC_PAGE_MIN, ngroups - 1);
            g_cc.sel = 0;
        } else if (e.type == 6)
            g_cc.sel = e.a;
        else if (e.type == 2) {
            g_cc.sel = e.a;
            cc_set_row(e.a, true, std::clamp(e.f, 0.f, 1.f), 0, false);
        } else if (e.type == 3)
            cc_set_row(e.a, false, 0, 0, true);
#if CC_GRAB
        else if (e.type == 7) {
            g_cg_on = !g_cg_on;
            g_cc_note = g_cg_on ? "Drag on the body is on: grab a dot and drag. Hold Shift for a dot's other controls. Right-click resets a dot." : "";
            logf("grab: drag on the body %s", g_cg_on ? "on" : "off");
        } else if (e.type >= 8 && e.type <= 12)
            cg_event(e);
#endif
        else if (e.type == 4) {
            g_cc.sel = e.a;
            button(e.a);
        }
    }
    const bool up = cc_key(VK_UP, kup, true), dn = cc_key(VK_DOWN, kdn, true), lf = cc_key(VK_LEFT, kl, true), rt = cc_key(VK_RIGHT, kr, true),
               en = cc_key(VK_RETURN, kent, false), bk = cc_key(VK_BACK, kback, false) | cc_key(VK_ESCAPE, kesc, false), del = cc_key(VK_DELETE, kdel, false),
               pu = cc_key(VK_PRIOR, kpu, true), pd = cc_key(VK_NEXT, kpd, true);
    if (front && !g_ccm.st) {
        CcView v;
        cc_build(v);
        const int n = static_cast<int>(v.rows.size());
        if (up && n)
            g_cc.sel = (g_cc.sel + n - 1) % n;
        if (dn && n)
            g_cc.sel = (g_cc.sel + 1) % n;
        if (pu || pd) {
            g_cc.page = cc_page_of((cc_tab_of(g_cc.page) + (pd ? 1 : ngroups + 1 + CC_F)) % (ngroups + 2 + CC_F));
            g_cc.sel = 0;
        } else if (g_cc.sel < n && v.rows[g_cc.sel].kind == 1) {
            if (lf || rt)
                cc_set_row(g_cc.sel, false, 0, rt ? 1 : -1, false);
            if (del)
                cc_set_row(g_cc.sel, false, 0, 0, true);
        } else if (en)
            button(g_cc.sel);
        if (bk) {
            cc_toggle();
            return;
        }
    }
    cc_publish();
}
void cc_shutdown()
{
    if (g_ccm.st)
        cc_meas_end("the mod is being reloaded");
    if (g_cc_dirty)
        cc_save();
    fs_shutdown();
    cf_shutdown();
    jg_shutdown();
    cc_ui_stop();
}
