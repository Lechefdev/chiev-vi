// other_look.inc - "A person's whole look" for Jason: another adult's head, skin and body parts on him, his own
// clothes kept, and his own look back at a click. A small machine of its own beside Lucia's swap (which is not
// touched): it reads the person (someone in the world, or a hidden copy 10 m below that is deleted right after),
// keeps their pieces in memory, and puts them on through an outfit request.
// ADULTS ONLY, fail closed, fixed in code: the same check as "Become someone" (src_adult: a head from the game
// data's list of adult heads, nothing from a child's wardrobe, adult body length), and only for Jason himself.
// Credit: KLVS and Z-ROX (GPL-3.0) for the item tables and the outfit calls.
constexpr uint32_t OL_JASON = 0x072B3FF4u;  // joaat32("player_jason")
bool ol_clothing(uint32_t h)
{
    if (is_wearable(h) || h == 0x016A3A89u || h == 0xD4E2C10Du || h == 0x08006A1Cu)
        return true;
    if (is_known_identity(h))
        return false;
    return nk_defined_clothing(h);
}
struct OlState {
    enum St { Off, Find, Spawn, WaitSpawn, Hide, Settle, Hold, Apply, On, Back } st = Off;
    uint32_t who = 0;         // the character this state is for
    bool loaded = false;      // his file was read
    uint64_t model = 0;       // the person's model
    std::string label;        // their name for the panel
    vise::NativeHandle pick{}, src{};
    bool ours = false;
    bool kill = false;        // the hidden copy is done with: deleted at the next tick inside its own script
    double keep = 0;          // when the person's model was last asked for (it keeps their pieces usable)
    uintptr_t owner = 0;
    SpawnTask task;
    double at = 0, t0 = 0, next = 0;
    int settle = 0, tries = 0;
    std::vector<Item> last_cap;
    std::vector<Item> items;  // the person's pieces that go onto him (no clothes)
    std::vector<Item> own;    // his own pieces that came off (no clothes)
    std::vector<Item> settled;  // what he showed after the look went on: only a change from this is put right
    std::vector<std::pair<uint32_t, float>> dofs, merged;
    uint32_t hold = 0xFFFFFFFF, coll = 0xFFFFFFFF;
    std::pair<uint64_t, uint64_t> hold_id{}, id{};
    bool was_on = false;      // a look was on when another was asked for
} g_ol;
bool ol_on() { return g_ol.st == OlState::On; }
bool ol_busy() { return g_ol.st != OlState::Off && g_ol.st != OlState::On; }
const char* ol_label() { return g_ol.label.c_str(); }
std::filesystem::path ol_file(uint32_t who)
{
    wchar_t fn[48];
    swprintf(fn, 48, L"modmee_whole_%08x.txt", who);
    return g_dir / fn;
}
void ol_save()
{
    if (!g_ol.who)
        return;
    if (g_ol.st != OlState::On) {
        DeleteFileW(ol_file(g_ol.who).c_str());
        return;
    }
    if (FILE* f = _wfopen(ol_file(g_ol.who).c_str(), L"wb")) {
        fprintf(f, "model %016llx\nlabel %s\n", (unsigned long long)g_ol.model, g_ol.label.c_str());
        for (const auto& i : g_ol.items)
            fprintf(f, "item %08x %08x\n", i.h, i.v);
        for (const auto& i : g_ol.own)
            fprintf(f, "own %08x %08x\n", i.h, i.v);
        for (const auto& [id, v] : g_ol.dofs)
            fprintf(f, "dof %08x %.6f\n", id, v);
        fclose(f);
    }
}
void ol_drop(uint32_t& c)
{
    if (coll_valid(c))
        coll_release(c);
    c = 0xFFFFFFFF;
}
// The person's pieces stay in memory through a collection that is kept requested.
bool ol_hold_make()
{
    ol_drop(g_ol.hold);
    g_ol.hold = coll_new();
    if (!coll_valid(g_ol.hold))
        return false;
    for (const auto& i : g_ol.items)
        coll_insert(g_ol.hold, i.h, i.v);
    internal_request(g_ol.hold);
    g_ol.hold_id = coll_request_id(g_ol.hold);
    return true;
}
void ol_load(uint32_t who)
{
    ol_drop(g_ol.hold);
    ol_drop(g_ol.coll);
    g_ol = OlState{};
    g_ol.who = who;
    g_ol.loaded = true;
    if (who != OL_JASON)
        return;
    FILE* f = _wfopen(ol_file(who).c_str(), L"rb");
    if (!f)
        return;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        unsigned a = 0, b = 0;
        unsigned long long m = 0;
        float v = 0;
        if (sscanf(line, "model %llx", &m) == 1)
            g_ol.model = m;
        else if (!strncmp(line, "label ", 6))
            g_ol.label = trim(line + 6);
        else if (sscanf(line, "item %x %x", &a, &b) == 2 && g_ol.items.size() < 400)
            g_ol.items.push_back({a, b});
        else if (sscanf(line, "own %x %x", &a, &b) == 2 && g_ol.own.size() < 400)
            g_ol.own.push_back({a, b});
        else if (sscanf(line, "dof %x %f", &a, &v) == 2 && g_ol.dofs.size() < 2000)
            g_ol.dofs.emplace_back(a, v);
    }
    fclose(f);
    // what was saved is checked again: only pieces with an adult head among them, nothing of a child's
    bool head = model_adult(g_ol.model), child = model_child(g_ol.model);
    for (const auto& i : g_ol.items) {
        head = head || std::binary_search(std::begin(zt::HEADS), std::end(zt::HEADS), i.h);
        child = child || std::binary_search(std::begin(zt::CHILD_ITEMS), std::end(zt::CHILD_ITEMS), i.h);
    }
    if (!head || child || g_ol.own.empty()) {
        logf("whole look: the saved look for %08x is not usable - his own look stays", who);
        const uint32_t w = g_ol.who;
        g_ol = OlState{};
        g_ol.who = w;
        g_ol.loaded = true;
        return;
    }
    ol_hold_make();
    g_ol.st = OlState::On;
    g_ol.next = g_now + 3.0;
    logf("whole look: %08x wears the look of %s since an earlier start (%zu pieces, %zu of his own put aside)", who, g_ol.label.c_str(), g_ol.items.size(), g_ol.own.size());
}
void ol_fail(const char* why)
{
    logf("whole look: stopped - %s", why);
    g_cc_note = std::string("Could not take that look: ") + why + ".";
    ol_drop(g_ol.coll);
    if (g_ol.src.valid() && g_ol.ours)
        g_ol.kill = true;  // deleted from inside its own script (ol_tick)
    else
        g_ol.src = {};
    g_ol.pick = {};
    if (g_ol.was_on && !g_ol.own.empty()) {  // the look he wore before stays on
        g_ol.st = OlState::On;
        g_ol.next = g_now + 2.0;
    } else {
        ol_drop(g_ol.hold);
        g_ol.st = OlState::Off;
    }
}
// Asked for from the panel. kind 0: his own look back, 1: the nearest person, 2: a person from the list.
void ol_ask(int kind, uint64_t model, const std::string& label)
{
    if (g_who_played != OL_JASON || g_ol.who != OL_JASON) {
        g_cc_note = "This page works for Lucia and Jason.";
        return;
    }
    if (ol_busy() || (g_ol.src.valid() && g_ol.ours)) {
        g_cc_note = "Still busy with the last choice: try in a moment.";
        return;
    }
    const auto me = player_ped();
    if (!me.valid() || !exists(me))
        return;
    if (kind == 0) {
        if (g_ol.st != OlState::On) {
            g_cc_note = "He already wears his own look.";
            return;
        }
        g_ol.st = OlState::Back;
        g_ol.at = g_now;
        g_ol.tries = 0;
        g_cc_note = "His own look comes back in a moment.";
        return;
    }
    g_ol.was_on = g_ol.st == OlState::On;
    g_ol.pick = {};
    if (kind == 1) {
        uintptr_t p = 0;
        vise::NativeHandle g{};
        uint64_t m = 0;
        float d = 0;
        if (!nearest_person(me, p, g, m, d)) {
            g_cc_note = "Nobody within 4 m.";
            return;
        }
        std::string why;
        if (!src_adult(capture(g), p, m, why)) {
            logf("whole look: the person %.1f m away (model %016llx) is refused - %s", d, (unsigned long long)m, why.c_str());
            g_cc_note = "Refused: adults only.";
            return;
        }
        g_ol.pick = g;
        model = m;
        g_ol.label = "the person next to him";
    } else {
        if (!model || model_id_of(model) == INVALID_MODEL_ID) {
            g_cc_note = "That is not a person model this game knows.";
            return;
        }
        g_ol.label = label;
    }
    g_ol.model = model;
    g_ol.st = OlState::Find;
    g_ol.t0 = g_ol.at = g_now;
    g_ol.tries = 0;
    g_ol.settle = 0;
    g_ol.last_cap.clear();
    logf("whole look: asked for the look of %s (model %016llx)", g_ol.label.c_str(), (unsigned long long)model);
}
// What he should wear with the look on: his clothes as they are now, and the person's pieces.
std::vector<Item> ol_want(const std::vector<Item>& cur, const std::vector<Item>& pieces)
{
    std::vector<Item> w;
    for (const auto& i : cur)
        if (ol_clothing(i.h))
            w.push_back(i);
    for (const auto& i : pieces)
        if (!contains(w, i.h))
            w.push_back(i);
    return w;
}
bool ol_same_pieces(const std::vector<Item>& a, const std::vector<Item>& b)
{
    std::vector<uint32_t> x, y;
    for (const auto& i : a)
        if (!ol_clothing(i.h))
            x.push_back(i.h);
    for (const auto& i : b)
        if (!ol_clothing(i.h))
            y.push_back(i.h);
    std::sort(x.begin(), x.end());
    std::sort(y.begin(), y.end());
    return x == y;
}
// His own body-control values with the person's on top, for the body sliders to work from.
const std::vector<std::pair<uint32_t, float>>* ol_shape(const std::vector<std::pair<uint32_t, float>>& own)
{
    if (g_ol.st != OlState::On || g_ol.dofs.empty() || g_ol.who != g_who_played)
        return &own;
    if (g_ol.merged.size() != own.size()) {
        g_ol.merged = own;
        int n = 0;
        for (auto& [id, v] : g_ol.merged) {
            const auto it = std::find_if(g_ol.dofs.begin(), g_ol.dofs.end(), [&](const auto& q) { return q.first == id; });
            if (it != g_ol.dofs.end())
                v = it->second, ++n;
        }
        logf("whole look: %d of his %zu body controls take the person's values", n, own.size());
    }
    return &g_ol.merged;
}
bool un_manual_on();
void ol_tick()
{
    const uint32_t who = g_who_played;
    if (!who)
        return;
    if (!g_ol.loaded || g_ol.who != who) {
        if (g_ol.src.valid() && g_ol.ours) {  // a hidden copy of ours is still there: deleted first, from inside its own script
            if (!in_owner_script(g_ol.owner))
                return;
            delete_ped(g_ol.src);
        }
        ol_load(who);
    }
    OlState& o = g_ol;
    if (o.kill && o.src.valid() && o.ours) {  // the hidden copy is done with
        if (in_owner_script(o.owner)) {
            if (exists(o.src))
                delete_ped(o.src);
            o.src = {};
            o.ours = o.kill = false;
        } else if (g_now - o.at > 120) {  // its script is gone: left alone, never touched from another script
            o.src = {};
            o.ours = o.kill = false;
        }
    }
    if (who != OL_JASON || o.st == OlState::Off)
        return;
    // the person's model stays asked for while their look is wanted or worn: their pieces stay usable
    if (o.model && o.st >= OlState::Settle && g_now - o.keep > 2.0) {
        request_model(o.model);
        o.keep = g_now;
    }
    const auto me = player_ped();
    if (!me.valid() || !exists(me))
        return;
    switch (o.st) {
    case OlState::Find: {
        auto found = peds_of_model(o.model, me);
        if (o.pick.valid()) {
            const auto it = std::find_if(found.begin(), found.end(), [&](const auto& f) { return f.second.lo == o.pick.lo && f.second.hi == o.pick.hi; });
            if (it != found.end())
                std::swap(*it, found.front());
            o.pick = {};
        }
        if (!found.empty()) {
            o.src = found.front().second;
            o.ours = false;
            o.kill = false;
            logf("whole look: found them in the world after %.2f s", g_now - o.t0);
            o.at = g_now - 10;
            o.st = OlState::Settle;
            return;
        }
        if (g_now < o.next)
            return;
        o.next = g_now + 0.25;
        request_model(o.model);
        if (!model_loaded(o.model)) {
            if (g_now - o.t0 > 25)
                ol_fail("that person's model did not load in 25 s");
            return;
        }
        if (!g_spawn_ok) {
            ol_fail("this game build is not the one the hidden copy was made for");
            return;
        }
        logf("whole look: their model loaded after %.2f s", g_now - o.t0);
        o.st = OlState::Spawn;
        o.at = g_now;
        return;
    }
    case OlState::Spawn: {
        auto pos = coords_of(me);
        if (pos.x == 0 && pos.y == 0 && pos.z == 0)
            return;
        pos.z -= 10.f;
        // only some of the game's scripts can make a ped: tried every tick until one of those is running
        if (!spawn_ped(o.model, pos, 0.f, o.task).empty()) {
            if (g_now - o.at > 30)
                ol_fail("a hidden copy of that person could not be made");
            return;
        }
        o.st = OlState::WaitSpawn;
        return;
    }
    case OlState::WaitSpawn: {
        vise::NativeHandle h{};
        const int r = spawn_poll(o.task, h, 20.0);
        if (r == 0)
            return;
        if (r < 0 || !exists(h)) {
            if (++o.tries >= 3)
                ol_fail("the hidden copy did not appear");
            else
                o.st = OlState::Spawn, o.at = g_now;
            return;
        }
        o.src = h;
        o.ours = true;
        o.kill = false;
        logf("whole look: the hidden copy is there after %.2f s", g_now - o.t0);
        o.owner = o.task.prog;
        o.at = g_now;
        o.st = OlState::Hide;
        return;
    }
    case OlState::Hide: {
        if (!in_owner_script(o.owner)) {
            if (g_now - o.at > 30) {  // left alone: it is never touched from another script
                o.src = {};
                o.ours = false;
                ol_fail("the hidden copy's script stopped running");
            }
            return;
        }
        if (!exists(o.src)) {
            o.src = {};
            o.ours = false;
            ol_fail("the hidden copy is gone");
            return;
        }
        hide_ped(o.src);
        o.at = g_now;
        o.st = OlState::Settle;
        return;
    }
    case OlState::Settle: {
        if (o.ours && !in_owner_script(o.owner))
            return;  // a ped of ours is only touched from inside its own script
        if (g_now < o.next)
            return;
        o.next = g_now + 0.15;
        if (!exists(o.src)) {
            o.src = {};
            o.ours = false;
            ol_fail("that person is gone");
            return;
        }
        if (g_now - o.at < 0.3)
            return;
        const auto outfit = capture(o.src);
        if (!outfit.empty() && outfit == o.last_cap)
            ++o.settle;
        else
            o.settle = 0;
        o.last_cap = outfit;
        if (o.settle < 2 && g_now - o.at < 20)
            return;
        uint32_t ca = coll_new();
        std::vector<Item> all;
        if (coll_valid(ca) && coll_capture_appearance(ca, o.src))
            all = coll_items(ca);
        for (const auto& i : outfit)
            if (!contains(all, i.h)) {
                all.push_back(i);
                if (coll_valid(ca))
                    coll_insert(ca, i.h, i.v);
            }
        const uintptr_t mp = ped_ptr_of(o.src, o.model);
        std::string why;
        const bool adult = src_adult(all, mp, o.model, why);  // on what was just read; anything unreadable is a no
        std::vector<std::pair<uint32_t, float>> dofs;
        if (adult)
            dofs = read_body(mp);
        // The collection read from the person themself is the one kept requested: their pieces stay in memory
        // after a hidden copy is deleted (a collection filled by hand afterwards was refused 5 pieces).
        if (adult && coll_valid(ca)) {
            ol_drop(o.hold);
            o.hold = ca;
            ca = 0xFFFFFFFF;
            internal_request(o.hold);
            o.hold_id = coll_request_id(o.hold);
        }
        ol_drop(ca);
        // a hidden copy stays until the look is on (the game refused pieces of a person no longer there);
        // someone in the world is not ours and is let go of here
        if (!o.ours)
            o.src = {};
        if (!adult) {
            logf("whole look: model %016llx is refused - %s", (unsigned long long)o.model, why.c_str());
            logf("whole look: what was read from them (%zu items): %s", all.size(), dump(all).c_str());
            ol_fail("refused: adults only");
            return;
        }
        std::vector<Item> pieces;
        for (const auto& i : all) {
            if (ol_clothing(i.h))
                continue;
            if (is_body_mesh(i.h) && !g_cfg.body_meshes)
                continue;
            pieces.push_back(i);
        }
        if (pieces.size() < 3) {
            ol_fail("that person's look could not be read");
            return;
        }
        logf("whole look: read %zu items from %s after %.2f s, %zu of them go onto him, %zu body controls", all.size(), o.label.c_str(), g_now - o.t0, pieces.size(), dofs.size());
        o.items = pieces;
        o.dofs = dofs;
        o.merged.clear();
        o.st = OlState::Hold;
        o.at = g_now;
        return;
    }
    case OlState::Hold: {
        if (!coll_valid(o.hold)) {
            ol_fail("no free outfit");
            return;
        }
        if (!request_loaded(o.hold_id)) {
            if (g_now - o.at > 30)
                ol_fail("that person's pieces did not load in 30 s");
            return;
        }
        if (un_manual_on()) {
            ol_fail("switch Naked off first");
            return;
        }
        const auto cur = capture(me);
        bool child = false;
        for (const auto& i : cur)
            child = child || std::binary_search(std::begin(zt::CHILD_ITEMS), std::end(zt::CHILD_ITEMS), i.h);
        if (cur.empty() || child) {
            ol_fail("what he wears could not be read");
            return;
        }
        if (!o.was_on || o.own.empty()) {  // his own pieces, put aside once: never those of a look he already wears
            o.own.clear();
            for (const auto& i : cur)
                if (!ol_clothing(i.h))
                    o.own.push_back(i);
        }
        const auto want = ol_want(cur, o.items);
        o.coll = coll_new();
        int refused = 0;
        std::string ref;
        if (!coll_valid(o.coll)) {
            ol_fail("no free outfit");
            return;
        }
        insert_items(o.coll, want, &refused, &ref);
        if (refused > 0) {
            ol_drop(o.coll);
            if (g_now - o.at > 8) {
                logf("whole look: the game refused %d pieces (%s)", refused, ref.c_str());
                ol_fail("the game refused some of that person's pieces");
            }
            return;
        }
        internal_request(o.coll);
        o.id = coll_request_id(o.coll);
        o.st = OlState::Apply;
        o.at = g_now;
        return;
    }
    case OlState::Apply:
    case OlState::Back: {
        if (o.st == OlState::Back && !coll_valid(o.coll)) {
            if (un_manual_on()) {
                g_cc_note = "Switch Naked off first.";
                o.st = OlState::On;
                return;
            }
            const auto cur = capture(me);
            if (cur.empty())
                return;
            const auto want = ol_want(cur, o.own);
            o.coll = coll_new();
            if (!coll_valid(o.coll))
                return;
            int refused = 0;
            insert_items(o.coll, want, &refused, nullptr);
            internal_request(o.coll);
            o.id = coll_request_id(o.coll);
            o.at = g_now;
            return;
        }
        if (!request_loaded(o.id)) {
            if (g_now - o.at > 30) {
                ol_drop(o.coll);
                if (o.st == OlState::Back) {
                    logf("whole look: his own look did not load in 30 s - the person's look stays on");
                    g_cc_note = "His own look did not load: try again.";
                    o.st = OlState::On;
                } else
                    ol_fail("the look did not load in 30 s");
            }
            return;
        }
        const bool ok = apply_request(me, o.id);
        ol_drop(o.coll);
        if (o.st == OlState::Back) {
            logf("whole look: his own look back=%d after %.2f s", ok, g_now - o.at);
            if (ok) {
                ol_drop(o.hold);
                const uint32_t w = o.who;
                g_ol = OlState{};
                g_ol.who = w;
                g_ol.loaded = true;
                ol_save();
                g_cc_note = "His own look is back.";
            } else {
                o.st = OlState::On;
                g_cc_note = "His own look could not be put back: try again.";
            }
            return;
        }
        logf("whole look: the look of %s on=%d after %.2f s (%.2f s since asked)", o.label.c_str(), ok, g_now - o.at, g_now - o.t0);
        if (o.src.valid() && o.ours)
            o.kill = true;
        if (!ok) {
            ol_fail("the game did not put the look on");
            return;
        }
        o.st = OlState::On;
        o.was_on = false;
        o.settled.clear();
        o.next = g_now + 2.0;
        ol_save();
        g_cc_note = "He now wears the look of " + o.label + ".";
        return;
    }
    case OlState::On: {
        // The game puts his own head back with other clothes or after a cut: the look is put on again, with the
        // clothes he wears then. Only a change from what he showed after the last time counts.
        if (g_now < o.next || un_manual_on())
            return;
        o.next = g_now + 1.5;
        const auto cur = capture(me);
        if (cur.empty())
            return;
        if (o.settled.empty()) {
            o.settled = cur;
            return;
        }
        if (ol_same_pieces(cur, o.settled)) {
            if (g_now - o.at > 60)
                o.tries = 0;
            return;
        }
        if (ol_same_pieces(cur, ol_want(cur, o.items))) {
            o.settled = cur;
            return;
        }
        if (o.tries >= 4) {
            if (o.tries == 4)
                ++o.tries, logf("whole look: the game keeps changing his pieces back - left as it is until the next choice");
            return;
        }
        if (o.kill)
            return;  // the last hidden copy is not deleted yet: wait for that first
        ++o.tries;
        logf("whole look: his pieces changed - putting the look of %s on again (%d)", o.label.c_str(), o.tries);
        // From the start, with the person (or a hidden copy) there again: their pieces are refused by the game
        // when nobody of that model exists (log 12-08 02:17, Abe Gonzales: 3 pieces refused on every retry).
        o.was_on = true;
        o.st = OlState::Find;
        o.t0 = o.at = g_now;
        o.next = 0;
        o.settle = 0;
        o.last_cap.clear();
        return;
    }
    default:
        return;
    }
}
// Unload: nothing of ours is left behind in the world; the look he wears stays (it is saved and held again).
void ol_shutdown()
{
    if (g_ol.src.valid() && g_ol.ours && in_owner_script(g_ol.owner))
        delete_ped(g_ol.src);
    ol_drop(g_ol.coll);
    ol_drop(g_ol.hold);
    g_ol = OlState{};
}
