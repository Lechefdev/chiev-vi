// ------------------------------------------------------------------------------------------------
// Modmee clothes fit: the clothes are adjusted to the body, not the body to the clothes. A garment hangs
// on bones of its own (GM_...), set in rings around the chest, waist, hips, legs and shoulders. Each time
// the game poses the skeleton, those bones are moved outward (or inward) from the body bone they hang on,
// by so many centimetres per region. The offset goes on top of the game's own value. 0 = the game's fit.
// Only the character the player plays is touched.
// ------------------------------------------------------------------------------------------------
struct CfCtl {
    const char *key, *label;
    float lo;  // centimetres; the build rows only go up from the character's own (never narrower or shorter)
};
const CfCtl CF_CTLS[] = {
    {"chest", "Clothes at the chest", -6.f}, {"waist", "Clothes at the waist", -6.f}, {"hips", "Clothes at the hips", -6.f},
    {"legs", "Clothes at the legs", -6.f},   {"shoulders", "Clothes at the shoulders and neck", -6.f}, {"bust", "Bust of the clothes", -6.f},
    // build: body bones moved along their own line, so the body and what is worn on it move together
    {"shoulderw", "Shoulder width (each side)", 0.f}, {"arms", "Arm length", 0.f},
};
constexpr int CF_AXIAL = 6;  // groups from here on move along the bone, not outward from it
constexpr int CF_N = static_cast<int>(std::size(CF_CTLS));
constexpr float FIT_LO = -6.f, FIT_HI = 10.f;  // centimetres
float g_cf_v[CF_N] = {};
bool g_cf_dirty = true;
struct CfBone {
    const char* name;
    int grp;
};
const CfBone CF_BONES[] = {
    {"gm_bra_c_spine4_c", 5},
    {"gm_bra_l_breast01_c", 5},
    {"gm_bra_l_breast02_c", 5},
    {"gm_bra_l_breast02_i", 5},
    {"gm_bra_l_breast02_o", 5},
    {"gm_bra_l_breast03_c", 5},
    {"gm_bra_l_breast03_i", 5},
    {"gm_bra_l_breast03_o", 5},
    {"gm_bra_l_breast04_c", 5},
    {"gm_bra_l_breast04_i", 5},
    {"gm_bra_l_strap01_c", 5},
    {"gm_bra_r_breast01_c", 5},
    {"gm_bra_r_breast02_c", 5},
    {"gm_bra_r_breast02_i", 5},
    {"gm_bra_r_breast02_o", 5},
    {"gm_bra_r_breast03_c", 5},
    {"gm_bra_r_breast03_i", 5},
    {"gm_bra_r_breast03_o", 5},
    {"gm_bra_r_breast04_c", 5},
    {"gm_bra_r_breast04_i", 5},
    {"gm_bra_r_strap01_c", 5},
    {"gm_l01_c_pelvis_cb", 2},
    {"gm_l01_c_pelvis_cf", 2},
    {"gm_l01_c_pelvis_cm", 2},
    {"gm_l01_c_pelvis_l", 2},
    {"gm_l01_c_pelvis_lb", 2},
    {"gm_l01_c_pelvis_lf", 2},
    {"gm_l01_c_pelvis_r", 2},
    {"gm_l01_c_pelvis_rb", 2},
    {"gm_l01_c_pelvis_rf", 2},
    {"gm_l01_c_spine0_cb", 1},
    {"gm_l01_c_spine0_cf", 1},
    {"gm_l01_c_spine0_l", 1},
    {"gm_l01_c_spine0_lb", 1},
    {"gm_l01_c_spine0_lf", 1},
    {"gm_l01_c_spine0_r", 1},
    {"gm_l01_c_spine0_rb", 1},
    {"gm_l01_c_spine0_rf", 1},
    {"gm_l01_c_spine1_cb", 1},
    {"gm_l01_c_spine1_cf", 1},
    {"gm_l01_c_spine1_l", 1},
    {"gm_l01_c_spine1_lb", 1},
    {"gm_l01_c_spine1_lf", 1},
    {"gm_l01_c_spine1_r", 1},
    {"gm_l01_c_spine1_rb", 1},
    {"gm_l01_c_spine1_rf", 1},
    {"gm_l01_l_knee_cb", 3},
    {"gm_l01_l_knee_cf", 3},
    {"gm_l01_l_knee_i", 3},
    {"gm_l01_l_knee_o", 3},
    {"gm_l01_l_thigh01_cb", 3},
    {"gm_l01_l_thigh01_cf", 3},
    {"gm_l01_l_thigh01_i", 3},
    {"gm_l01_l_thigh01_o", 3},
    {"gm_l01_l_thigh02_cb", 3},
    {"gm_l01_l_thigh02_cf", 3},
    {"gm_l01_l_thigh02_i", 3},
    {"gm_l01_l_thigh02_o", 3},
    {"gm_l01_l_thighbutt_cb", 2},
    {"gm_l01_r_knee_cb", 3},
    {"gm_l01_r_knee_cf", 3},
    {"gm_l01_r_knee_i", 3},
    {"gm_l01_r_knee_o", 3},
    {"gm_l01_r_thigh01_cb", 3},
    {"gm_l01_r_thigh01_cf", 3},
    {"gm_l01_r_thigh01_i", 3},
    {"gm_l01_r_thigh01_o", 3},
    {"gm_l01_r_thigh02_cb", 3},
    {"gm_l01_r_thigh02_cf", 3},
    {"gm_l01_r_thigh02_i", 3},
    {"gm_l01_r_thigh02_o", 3},
    {"gm_l01_r_thighbutt_cb", 2},
    {"gm_u01_c_neck1_cb", 4},
    {"gm_u01_c_neck1_cf", 4},
    {"gm_u01_c_neck1_lb", 4},
    {"gm_u01_c_neck1_lf", 4},
    {"gm_u01_c_neck1_rb", 4},
    {"gm_u01_c_neck1_rf", 4},
    {"gm_u01_c_pelvis_cb", 2},
    {"gm_u01_c_pelvis_cf", 2},
    {"gm_u01_c_pelvis_l", 2},
    {"gm_u01_c_pelvis_lb", 2},
    {"gm_u01_c_pelvis_lf", 2},
    {"gm_u01_c_pelvis_r", 2},
    {"gm_u01_c_pelvis_rb", 2},
    {"gm_u01_c_pelvis_rf", 2},
    {"gm_u01_c_spine0_cb", 1},
    {"gm_u01_c_spine0_cf", 1},
    {"gm_u01_c_spine0_l", 1},
    {"gm_u01_c_spine0_lb", 1},
    {"gm_u01_c_spine0_lf", 1},
    {"gm_u01_c_spine0_r", 1},
    {"gm_u01_c_spine0_rb", 1},
    {"gm_u01_c_spine0_rf", 1},
    {"gm_u01_c_spine1_cb", 1},
    {"gm_u01_c_spine1_cf", 1},
    {"gm_u01_c_spine1_l", 1},
    {"gm_u01_c_spine1_lb", 1},
    {"gm_u01_c_spine1_lf", 1},
    {"gm_u01_c_spine1_r", 1},
    {"gm_u01_c_spine1_rb", 1},
    {"gm_u01_c_spine1_rf", 1},
    {"gm_u01_c_spine3_cb", 0},
    {"gm_u01_c_spine3_cf", 0},
    {"gm_u01_c_spine3_l", 0},
    {"gm_u01_c_spine3_lb", 0},
    {"gm_u01_c_spine3_lf", 0},
    {"gm_u01_c_spine3_r", 0},
    {"gm_u01_c_spine3_rb", 0},
    {"gm_u01_c_spine3_rf", 0},
    {"gm_u01_c_spine4_cb", 0},
    {"gm_u01_c_spine4_cf", 0},
    {"gm_u01_c_spine4_lb", 0},
    {"gm_u01_c_spine4_lf", 0},
    {"gm_u01_c_spine4_rb", 0},
    {"gm_u01_c_spine4_rf", 0},
    {"gm_u01_c_spine5_cb", 0},
    {"gm_u01_c_spine5_cf", 0},
    {"gm_u01_c_spine5_lb", 0},
    {"gm_u01_c_spine5_lf", 0},
    {"gm_u01_c_spine5_rb", 0},
    {"gm_u01_c_spine5_rf", 0},
    {"gm_u01_c_thigh01_cb", 3},
    {"gm_u01_c_thigh01_cf", 3},
    {"gm_u01_c_trap", 4},
    {"gm_u01_l_armpit", 0},
    {"gm_u01_l_delt_b", 4},
    {"gm_u01_l_delt_f", 4},
    {"gm_u01_l_delt_o", 4},
    {"gm_u01_l_thigh01_cb", 3},
    {"gm_u01_l_thigh01_cf", 3},
    {"gm_u01_l_thigh01_o", 3},
    {"gm_u01_l_trap", 4},
    {"gm_u01_r_armpit", 0},
    {"gm_u01_r_delt_b", 4},
    {"gm_u01_r_delt_f", 4},
    {"gm_u01_r_delt_o", 4},
    {"gm_u01_r_thigh01_cb", 3},
    {"gm_u01_r_thigh01_cf", 3},
    {"gm_u01_r_thigh01_o", 3},
    {"gm_u01_r_trap", 4},
    {"skel_l_upperarm", 6},
    {"skel_r_upperarm", 6},
    {"skel_l_forearm", 7},
    {"skel_r_forearm", 7},
    {"skel_l_hand", 7},
    {"skel_r_hand", 7}
};
struct CfEnt {
    int slot = -1, grp = 0, pslot = -1, fol = -1;  // fol: the jiggle spring this bone goes along with, fw: how much of it
    float fw = 0;
    float bt[3] = {}, lt[3] = {};
    bool seen = false;
};
struct CfSet {
    uintptr_t skel = 0;
    int n = 0, slots = 0;
    float off[CF_N] = {};  // metres
    CfEnt e[std::size(CF_BONES)];
};
CfSet g_cf_sets[2];
std::atomic<CfSet*> g_cf_live{nullptr};
std::atomic<uint32_t> g_cf_hits{0}, g_cf_wrote{0};
void cf_fault() { g_cf_live.store(nullptr, std::memory_order_release); }
// Which jiggle spring a garment bone lies over: 0/1 left/right breast, 2/3 left/right butt; -1 none.
int cf_follow(const char* n, float& w)
{
    const std::string s = n;
    auto has = [&](const char* k) { return s.find(k) != std::string::npos; };
    w = 1.f;
    if (has("gm_bra_l_"))
        return 0;
    if (has("gm_bra_r_"))
        return 1;
    if (has("thighbutt"))
        return has("_l_thighbutt") ? 2 : 3;
    w = 0.6f;
    if (has("spine4_lf") || has("spine5_lf"))
        return 0;
    if (has("spine4_rf") || has("spine5_rf"))
        return 1;
    if (has("pelvis_lb") || has("gm_u01_l_thigh01_cb") || has("gm_l01_l_thigh01_cb"))
        return 2;
    if (has("pelvis_rb") || has("gm_u01_r_thigh01_cb") || has("gm_l01_r_thigh01_cb"))
        return 3;
    return -1;
}
bool cf_need()
{
    for (float v : g_cf_v)
        if (v != 0)
            return true;
    return jg_any();
}
// Called by the pose hook on whatever thread posed this skeleton.
void cf_pose(uintptr_t skel)
{
    CfSet* S = g_cf_live.load(std::memory_order_acquire);
    if (!S || S->skel != skel)
        return;
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8);
    if (!buf || n != S->slots)
        return;
    uint32_t wrote = 0;
    const JgSet* J = g_jg_live.load(std::memory_order_acquire);
    const bool swing = J && J->skel == skel;  // g_jg_out is of this pass
    for (int i = 0; i < S->n; ++i) {
        CfEnt& e = S->e[i];
        if (e.slot < 0 || e.slot >= n)
            continue;
        float jl[3] = {0, 0, 0};  // the swing of the body under this bone, in the bone's own parent space
        if (swing && e.fol >= 0 && e.pslot >= 0 && e.pslot < n) {
            const float* P = reinterpret_cast<const float*>(buf + static_cast<size_t>(n + 1 + e.pslot) * 48);
            const float qc[4] = {-P[0], -P[1], -P[2], P[3]};
            const float wo[3] = {g_jg_out[e.fol][0] * e.fw, g_jg_out[e.fol][1] * e.fw, g_jg_out[e.fol][2] * e.fw};
            st_qrot(qc, wo, jl);
            for (int a = 0; a < 3; ++a)
                jl[a] = std::fabs(P[8 + a]) > 1e-3f ? jl[a] / P[8 + a] : 0.f;
            if (!std::isfinite(jl[0] + jl[1] + jl[2]))
                jl[0] = jl[1] = jl[2] = 0;
        }
        float* d = reinterpret_cast<float*>(buf + static_cast<size_t>(e.slot) * 48);
        if (!e.seen || d[4] != e.lt[0] || d[5] != e.lt[1] || d[6] != e.lt[2])  // the game wrote its own again: that is the base
            e.bt[0] = d[4], e.bt[1] = d[5], e.bt[2] = d[6];
        if (e.grp >= CF_AXIAL) {  // longer along its own line; the arm length is shared by upper arm and forearm
            const float al = std::sqrt(e.bt[0] * e.bt[0] + e.bt[1] * e.bt[1] + e.bt[2] * e.bt[2]);
            const float ao = std::max(0.f, S->off[e.grp]) * (e.grp == 7 ? 0.5f : 1.f);
            if (!std::isfinite(al) || al < 0.01f)
                continue;
            const float k = 1.f + ao / al;
            const float at[3] = {e.bt[0] * k, e.bt[1] * k, e.bt[2] * k};
            d[4] = at[0], d[5] = at[1], d[6] = at[2];
            memcpy(e.lt, at, 12);
            e.seen = true;
            ++wrote;
            continue;
        }
        // outward: away from the body bone's own line (its x axis runs along the bone)
        const float len = std::sqrt(e.bt[1] * e.bt[1] + e.bt[2] * e.bt[2]);
        if (!std::isfinite(len))
            continue;
        float o = len < 0.01f ? 0.f : S->off[e.grp];
        if (o < -len * 0.8f)
            o = -len * 0.8f;  // never through the bone
        const float ul = len < 0.01f ? 1.f : len;
        const float nt[3] = {e.bt[0] + jl[0], e.bt[1] + e.bt[1] / ul * o + jl[1], e.bt[2] + e.bt[2] / ul * o + jl[2]};
        d[4] = nt[0], d[5] = nt[1], d[6] = nt[2];
        memcpy(e.lt, nt, 12);
        e.seen = true;
        ++wrote;
    }
    if (wrote)
        reinterpret_cast<void (*)(uintptr_t)>(g_base + S_SKEL_UPDATE.rva)(skel);
    g_cf_wrote.store(wrote, std::memory_order_relaxed);
    g_cf_hits.fetch_add(1, std::memory_order_relaxed);
}
bool cf_any()
{
    for (float v : g_cf_v)
        if (v != 0)
            return true;
    return false;
}
double g_cf_proof_at = 0;
uint32_t g_cf_proof_hits = 0;
void cf_bind(bool say)
{
    CfSet* live = g_cf_live.load();
    if (!cf_need()) {
        if (live) {
            g_cf_live.store(nullptr, std::memory_order_release);  // the game writes its own values again on the next pose
            if (say)
                logf("clothes fit: off - the game's own fit");
        }
        return;
    }
    StSkel s;
    const uintptr_t pp = player_ptr();
    if (!pp || !site_ok(S_BONE_ID_TO_IDX) || !st_open(pp, s))
        return;
    CfSet* S = live == &g_cf_sets[0] ? &g_cf_sets[1] : &g_cf_sets[0];
    *S = {};
    S->skel = s.obj, S->slots = s.n;
    for (int c = 0; c < CF_N; ++c)
        S->off[c] = std::clamp(g_cf_v[c], CF_CTLS[c].lo, FIT_HI) * 0.01f;
    int per[CF_N] = {};
    int followers = 0;
    for (const CfBone& b : CF_BONES) {
        float fw = 0;
        int fol = cf_follow(b.name, fw);
        if (fol >= 0 && g_jg_v[fol / 2] <= 0)
            fol = -1;
        if (S->off[b.grp] == 0 && fol < 0)
            continue;
        const int bi = un_bone_idx(s.obj, st_bone_id(b.name));
        int16_t slot = -1, pslot = -1;
        if (bi < 0 || bi >= static_cast<int>(s.count) || !rd(s.slot_tab() + size_t(bi) * 2, slot) || slot < 0 || slot >= s.n)
            continue;
        if (const int pb = fs_parent(s, bi); fol >= 0 && (pb < 0 || pb >= static_cast<int>(s.count) || !rd(s.slot_tab() + size_t(pb) * 2, pslot) || pslot < 0 || pslot >= s.n))
            fol = -1, pslot = -1;
        if (S->off[b.grp] == 0 && fol < 0)
            continue;
        CfEnt& e = S->e[S->n++];
        e.slot = slot, e.grp = b.grp;
        followers += fol >= 0;
        ++per[b.grp];
        if (live && live->skel == S->skel)  // keep what is known about the game's own values
            for (int i = 0; i < live->n; ++i)
                if (live->e[i].slot == slot)
                    e = live->e[i], e.grp = b.grp;
        e.pslot = pslot, e.fol = fol, e.fw = fw;
    }
    static int said_fol = -1;
    if (followers != said_fol) {
        said_fol = followers;
        logf("clothes fit: %d garment bones go along with the bounce", followers);
    }
    g_cf_live.store(S, std::memory_order_release);
    if (const std::string why = st_hook_install(); !why.empty()) {
        if (say)
            logf("clothes fit: cannot be applied - %s", why.c_str());
        return;
    }
    st_hook_attach();
    if (say) {
        static double said_at = -10;
        if (g_now - said_at > 0.5)  // not on every step of a drag
            logf("clothes fit: bound to skeleton %p - %d bones (chest %d waist %d hips %d legs %d shoulders %d bust %d, build %d %d); cm: %.1f %.1f %.1f %.1f %.1f %.1f, build %.1f %.1f",
                 reinterpret_cast<void*>(s.obj), S->n, per[0], per[1], per[2], per[3], per[4], per[5], per[6], per[7], g_cf_v[0], g_cf_v[1], g_cf_v[2], g_cf_v[3],
                 g_cf_v[4], g_cf_v[5], g_cf_v[6], g_cf_v[7]);
        said_at = g_now;
        g_cf_proof_at = g_now + 2.0;
        g_cf_proof_hits = g_cf_hits.load();
    }
}
void cf_tick()
{
    static uintptr_t last_skel = 0;
    static int last_slots = 0;
    static double next_look = 0;
    CfSet* live = g_cf_live.load();
    static float jg_was[2] = {-1, -1};
    if (jg_was[0] != g_jg_v[0] || jg_was[1] != g_jg_v[1]) {  // the bounce was switched: other bones go along with it
        const bool edge = (jg_was[0] > 0) != (g_jg_v[0] > 0) || (jg_was[1] > 0) != (g_jg_v[1] > 0);
        jg_was[0] = g_jg_v[0], jg_was[1] = g_jg_v[1];
        if (edge)
            last_skel = 0;
    }
    if (!cf_need() && !live && !g_cf_dirty)
        return;
    bool again = g_cf_dirty;
    if (g_now >= next_look) {  // another body or other clothes (the garment bones come and go with them): bind again
        next_look = g_now + 1.0;
        StSkel s;
        if (cf_need() && st_open(player_ptr(), s) && (s.obj != last_skel || s.n != last_slots || !live)) {
            last_skel = s.obj, last_slots = s.n;
            again = true;
        }
    }
    if (again) {
        const bool say = g_cf_dirty;
        g_cf_dirty = false;
        cf_bind(say);
    }
    if (g_cf_proof_at > 0 && g_now >= g_cf_proof_at) {
        g_cf_proof_at = 0;
        logf("clothes fit: %u pose passes in the last 2 seconds, %u garment bones written in the last one", g_cf_hits.load() - g_cf_proof_hits, g_cf_wrote.load());
    }
}
void cf_shutdown()
{
    if (g_cf_live.load()) {
        g_cf_live.store(nullptr, std::memory_order_release);
        Sleep(40);
    }
}
// "fit <region> <cm>", "fit all <cm>", "fit off" in the command file.
bool cf_cmd(const std::string& op)
{
    std::vector<std::string> w;
    for (size_t i = 0; i < op.size();) {
        const size_t j = op.find(' ', i);
        if (j != i)
            w.push_back(op.substr(i, j == std::string::npos ? j : j - i));
        if (j == std::string::npos)
            break;
        i = j + 1;
    }
    if (w.empty() || w[0] != "fit")
        return false;
    if (w.size() == 2 && w[1] == "off") {
        for (float& v : g_cf_v)
            v = 0;
    } else if (w.size() == 3) {
        const float v = static_cast<float>(atof(w[2].c_str()));
        bool hit = false;
        for (int c = 0; c < CF_N; ++c)
            if (w[1] == CF_CTLS[c].key || (w[1] == "all" && c < 5))
                g_cf_v[c] = std::clamp(v, CF_CTLS[c].lo, FIT_HI), hit = true;
        if (!hit) {
            logf("clothes fit: no region '%s' (chest waist hips legs shoulders bust all)", w[1].c_str());
            return true;
        }
    } else {
        logf("clothes fit: fit <chest|waist|hips|legs|shoulders|bust|all> <cm>, or fit off");
        return true;
    }
    g_cf_dirty = true;
    return true;
}
