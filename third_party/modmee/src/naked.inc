// naked.inc - the "Naked" switch of the look-only build: the player's clothes off while the body is adjusted, and
// back on when switched off. The look they wear, minus the clothing (zt::CLOTHING / zt::WARDROBE and what the game
// defines as an item), goes on through an outfit request; the saved look goes back on the same way. This is how
// Z-ROX takes clothes off (people.rs change_tagged, lib.rs worn_clothes). Credit: KLVS and Z-ROX (GPL-3.0).
// The player only (Lucia or Jason, adults); anything from a child's wardrobe: nothing is taken off.
const Site NK_ITEMDEF_FIND{0x00B1ED80, {0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0x89, 0xd6, 0x48, 0x89, 0xcf, 0xe8, 0x80, 0xfb, 0xe1, 0xff}};
const Site NK_ITEMDEF_REG_READ{0x03339ED9, {0x48, 0x8b, 0x05, 0xc0, 0xd6, 0x87, 0x07}};
constexpr uint32_t NK_ITEMDEF_REGISTRY = 0x0ABB75A0;
constexpr uint32_t NK_TYPE_WEAPON = 0xE68A4A98u, NK_KIND_HAIR = 0xB9B40A57u;
constexpr uint32_t NK_JASON_LAYER = 0x7D49E472u;  // his own bare lower layer: stays on
int g_nk_def = -1;                                // -1 not checked, 0 not this build, 1 ok
bool nk_has(const uint32_t* t, size_t n, uint32_t h) { return std::binary_search(t, t + n, h); }
uint32_t nk_def_find(uintptr_t reg, uint32_t h)  // 0: no such item; ~0: fault
{
    auto find = reinterpret_cast<uintptr_t (*)(uintptr_t, uint32_t)>(g_base + NK_ITEMDEF_FIND.rva);
    uint32_t type = 0;
    __try {
        const uintptr_t rec = find(reg, h);
        if (rec && !safe_read(rec + 0x10, &type, sizeof type))
            type = 0;
        else if (rec && !type)
            type = 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        type = 0xFFFFFFFFu;
    }
    return type;
}
bool nk_defined_clothing(uint32_t h)
{
    if (h == NK_JASON_LAYER || nk_has(zt::PUBIC, std::size(zt::PUBIC), h))
        return false;
    if (g_nk_def < 0)
        g_nk_def = site_ok(NK_ITEMDEF_FIND) && site_ok(NK_ITEMDEF_REG_READ) ? 1 : 0;
    uintptr_t reg = 0;
    if (g_nk_def != 1 || !rd(g_base + NK_ITEMDEF_REGISTRY, reg) || reg < 0x10000)
        return false;
    const uint32_t t = nk_def_find(reg, h);
    if (t == 0xFFFFFFFFu) {
        g_nk_def = 0;
        logf("naked: reading the item definitions faulted - switched off");
        return false;
    }
    return t && t != NK_TYPE_WEAPON && t != NK_KIND_HAIR;
}
struct NkState {
    enum St { None, Strip, Off, Restore } st = None;
    vise::NativeHandle ped{};
    std::vector<Item> saved;
    uint32_t coll = 0xFFFFFFFF;
    std::pair<uint64_t, uint64_t> id{};
    double at = 0;
} g_nk;
void nk_drop()
{
    if (coll_valid(g_nk.coll))
        coll_release(g_nk.coll);
    g_nk.coll = 0xFFFFFFFF;
}
extern bool g_ol_bare;  // other_look.inc: with a person's whole look on, Naked goes through the look itself
bool ol_naked(bool on);
bool un_manual_on() { return g_ol_bare || g_nk.st == NkState::Strip || g_nk.st == NkState::Off; }
const char* un_manual_set(bool on)
{
    if (on) {
        if (g_nk.st == NkState::None && ol_naked(true))
            return "Clothes come off in a moment.";
        if (g_nk.st != NkState::None)
            return g_nk.st == NkState::Restore ? "Still dressing again: try in a moment." : "Already off.";
        const auto me = player_ped();
        if (!me.valid() || !exists(me))
            return "No player yet.";
        const auto worn = capture(me);
        std::vector<Item> bare;
        bool child = false;
        for (const auto& it : worn) {
            child = child || nk_has(zt::CHILD_ITEMS, std::size(zt::CHILD_ITEMS), it.h);
            const bool known = nk_has(zt::CLOTHING, std::size(zt::CLOTHING), it.h) || nk_has(zt::WARDROBE, std::size(zt::WARDROBE), it.h) ||
                               it.h == 0x016A3A89u || it.h == 0xD4E2C10Du || it.h == 0x08006A1Cu;
            const bool body = nk_has(zt::HEADS, std::size(zt::HEADS), it.h) || nk_has(zt::BODY_UPPER, std::size(zt::BODY_UPPER), it.h) ||
                              nk_has(zt::BODY_LOWER, std::size(zt::BODY_LOWER), it.h) || nk_has(zt::APPEAR, std::size(zt::APPEAR), it.h);
            if (!(known || (!body && nk_defined_clothing(it.h))))
                bare.push_back(it);  // stays on
        }
        if (child || worn.empty() || bare.empty() || bare.size() == worn.size()) {
            logf("naked: nothing taken off (%zu items worn, %zu would stay%s)", worn.size(), bare.size(), child ? ", refused" : "");
            return "Nothing could be taken off.";
        }
        g_nk.coll = coll_new();
        if (!coll_valid(g_nk.coll))
            return "No free outfit: try again.";
        int refused = 0;
        std::string ref;
        insert_items(g_nk.coll, bare, &refused, &ref);
        if (refused > 0) {
            logf("naked: the game refused %d of the body items (%s); nothing taken off", refused, ref.c_str());
            nk_drop();
            return "Nothing could be taken off.";
        }
        internal_request(g_nk.coll);
        g_nk.id = coll_request_id(g_nk.coll);
        g_nk.ped = me;
        g_nk.saved = worn;
        g_nk.st = NkState::Strip;
        g_nk.at = g_now;
        logf("naked: asked for the look without %zu clothing items", worn.size() - bare.size());
        return "Clothes come off in a moment.";
    }
    if (ol_naked(false))
        return "Dressing again.";
    if (g_nk.st != NkState::Off)
        return g_nk.st == NkState::Strip ? "Still coming off: try in a moment." : "Already dressed.";
    g_nk.coll = coll_new();
    if (!coll_valid(g_nk.coll))
        return "No free outfit: try again.";
    insert_items(g_nk.coll, g_nk.saved, nullptr, nullptr);
    internal_request(g_nk.coll);
    g_nk.id = coll_request_id(g_nk.coll);
    g_nk.st = NkState::Restore;
    g_nk.at = g_now;
    return "Dressing again.";
}
void nk_tick()
{
    if (g_nk.st == NkState::None)
        return;
    if (!exists(g_nk.ped)) {  // another character, a load
        nk_drop();
        g_nk = NkState{};
        return;
    }
    if (g_nk.st != NkState::Strip && g_nk.st != NkState::Restore)
        return;
    const bool strip = g_nk.st == NkState::Strip;
    if (!request_loaded(g_nk.id)) {
        if (g_now - g_nk.at > (strip ? 8.0 : 30.0)) {
            logf("naked: the look did not load - %s", strip ? "clothes stay on" : "NOT dressed again");
            nk_drop();
            g_nk = NkState{};
        }
        return;
    }
    const bool ok = apply_request(g_nk.ped, g_nk.id);
    logf("naked: %s=%d after %.2f s", strip ? "clothes off" : "dressed again", ok, g_now - g_nk.at);
    nk_drop();
    if (strip && ok)
        g_nk.st = NkState::Off;
    else
        g_nk = NkState{};
}
// Unload: the clothes go back on at once.
void nk_shutdown()
{
    if (g_nk.st == NkState::Off && exists(g_nk.ped)) {
        const uint32_t c = coll_new();
        if (coll_valid(c)) {
            insert_items(c, g_nk.saved, nullptr, nullptr);
            const bool ok = coll_force_apply(c, g_nk.ped);
            coll_release(c);
            logf("naked: unload - dressed again at once (%d)", ok);
        }
    }
    nk_drop();
    g_nk = NkState{};
}
