// ------------------------------------------------------------------------------------------------
// Modmee jiggle: the played character's breast and butt bones follow the body on a damped spring.
// Each time the game poses the skeleton (the pose hook), the bone's place given by the animation is
// the spring's target; the bone lags behind it and swings back. The offset is written on top of the
// game's own value, so animation, body sliders and looks keep working. 0 = the game's own motion.
// Only the character the player plays is touched (always an adult: see the checks in plugin.cpp).
// ------------------------------------------------------------------------------------------------
struct JgCtl {
    const char *key, *label;
    float lo, hi, def;
};
const JgCtl JG_CTLS[] = {
    {"breast", "Breast bounce", 0.f, 2.f, 0.f},
    {"butt", "Butt bounce", 0.f, 2.f, 0.f},
    {"soft", "Bounce softness", 0.f, 1.f, 0.5f},
    {"settle", "Bounce settling", 0.f, 1.f, 0.5f},
};
constexpr int JG_N = static_cast<int>(std::size(JG_CTLS));
float g_jg_v[JG_N] = {0.f, 0.f, 0.5f, 0.5f};
bool g_jg_dirty = true;
constexpr float JG_MAX_OFF = 0.05f;  // metres a bone may leave its place
std::string g_jg_bone[2][2] = {{"sec_l_full_breast", "sec_r_full_breast"}, {"bm_l_butt", "bm_r_butt"}};

struct JgEnt {
    int slot = -1, pslot = -1, grp = 0, side = 0;
    float bt[3] = {}, lt[3] = {}, x[3] = {}, v[3] = {};
    bool seen = false, init = false;
};
struct JgSet {
    uintptr_t skel = 0;
    int n = 0, slots = 0;
    float amt[2] = {}, k = 0, c = 0;
    int64_t last = 0;
    JgEnt e[4];
};
JgSet g_jg_sets[2];
std::atomic<JgSet*> g_jg_live{nullptr};
std::atomic<uint32_t> g_jg_hits{0}, g_jg_faults{0};
// The swing of this pose pass in object space, per spring (left breast, right breast, left butt, right butt): the
// clothes over them get the same push (fit.inc). Written and read on the posing thread, one pass after the other.
float g_jg_out[4][3] = {};
std::atomic<int> g_jg_peak{0}, g_jg_kick{0};  // peak: largest offset written, in 1/100 mm
void jg_fault()
{
    g_jg_live.store(nullptr, std::memory_order_release);
    g_jg_faults.fetch_add(1, std::memory_order_relaxed);
}
// Called by the pose hook on whatever thread posed this skeleton.
void jg_pose(uintptr_t skel)
{
    JgSet* S = g_jg_live.load(std::memory_order_acquire);
    if (!S || S->skel != skel)
        return;
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8);
    if (!buf || n != S->slots)
        return;
    static double qpf = 0;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (qpf == 0) {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        qpf = static_cast<double>(f.QuadPart);
    }
    double dt = S->last ? static_cast<double>(now.QuadPart - S->last) / qpf : 0;
    const bool fresh = dt <= 0 || dt > 0.25;  // first pass, or the game stood still (pause, loading): start from rest
    const bool again = !fresh && dt < 0.002;  // a second pass in the same frame: the same offset goes on again, no time passes
    if (!again)
        S->last = now.QuadPart;
    dt = again ? 0 : std::min(dt, 1.0 / 30);
    const auto upd = reinterpret_cast<void (*)(uintptr_t)>(g_base + S_SKEL_UPDATE.rva);
    upd(skel);  // the object-space transforms of this pose (the parents' places are read from them)
    const int kick = g_jg_kick.exchange(0);
    bool wrote = false;
    memset(g_jg_out, 0, sizeof g_jg_out);
    for (int i = 0; i < S->n; ++i) {
        JgEnt& e = S->e[i];
        if (e.slot < 0 || e.slot >= n || e.pslot < 0 || e.pslot >= n)
            continue;
        float* d = reinterpret_cast<float*>(buf + static_cast<size_t>(e.slot) * 48);
        const float* P = reinterpret_cast<const float*>(buf + static_cast<size_t>(n + 1 + e.pslot) * 48);
        if (!e.seen || d[4] != e.lt[0] || d[5] != e.lt[1] || d[6] != e.lt[2])  // the game wrote its own again: that is the base
            e.bt[0] = d[4], e.bt[1] = d[5], e.bt[2] = d[6];
        const float sv[3] = {e.bt[0] * P[8], e.bt[1] * P[9], e.bt[2] * P[10]};
        float r[3];
        st_qrot(P, sv, r);
        const float pt[3] = {P[4] + r[0], P[5] + r[1], P[6] + r[2]};
        if (!std::isfinite(pt[0] + pt[1] + pt[2]))
            continue;
        const float dx = e.x[0] - pt[0], dy = e.x[1] - pt[1], dz = e.x[2] - pt[2];
        if (fresh || !e.init || dx * dx + dy * dy + dz * dz > 0.3f * 0.3f) {
            memcpy(e.x, pt, 12);
            e.v[0] = e.v[1] = e.v[2] = 0;
            e.init = true;
        }
        if (kick)
            e.v[2] += 1.2f;  // "jiggle kick": a push upwards, to see the spring work
        const int steps = again ? 0 : std::max(1, static_cast<int>(std::ceil(dt * 240.0)));
        const float h = steps ? static_cast<float>(dt / steps) : 0.f;
        for (int s = 0; s < steps; ++s)
            for (int a = 0; a < 3; ++a) {
                e.v[a] += (-S->k * (e.x[a] - pt[a]) - S->c * e.v[a]) * h;
                e.x[a] += e.v[a] * h;
            }
        float off[3] = {(e.x[0] - pt[0]) * S->amt[e.grp], (e.x[1] - pt[1]) * S->amt[e.grp], (e.x[2] - pt[2]) * S->amt[e.grp]};
        float len = std::sqrt(off[0] * off[0] + off[1] * off[1] + off[2] * off[2]);
        if (!std::isfinite(len)) {
            e.init = false;
            continue;
        }
        if (len > JG_MAX_OFF) {
            for (float& o : off)
                o *= JG_MAX_OFF / len;
            len = JG_MAX_OFF;
        }
        memcpy(g_jg_out[(e.grp * 2 + e.side) & 3], off, 12);
        const float qc[4] = {-P[0], -P[1], -P[2], P[3]};
        float lo[3];
        st_qrot(qc, off, lo);
        for (int a = 0; a < 3; ++a)
            lo[a] = std::fabs(P[8 + a]) > 1e-3f ? lo[a] / P[8 + a] : 0.f;
        const float nt[3] = {e.bt[0] + lo[0], e.bt[1] + lo[1], e.bt[2] + lo[2]};
        if (!std::isfinite(nt[0] + nt[1] + nt[2]))
            continue;
        d[4] = nt[0], d[5] = nt[1], d[6] = nt[2];
        memcpy(e.lt, nt, 12);
        e.seen = true;
        wrote = true;
        const int um = static_cast<int>(len * 100000.f);
        if (um > g_jg_peak.load(std::memory_order_relaxed))
            g_jg_peak.store(um, std::memory_order_relaxed);
    }
    if (wrote)
        upd(skel);
    g_jg_hits.fetch_add(1, std::memory_order_relaxed);
}
bool jg_any() { return g_jg_v[0] > 0 || g_jg_v[1] > 0; }
double g_jg_proof_at = 0;
uint32_t g_jg_proof_hits = 0;
// (Re)binds the springs to the played character's skeleton. Game thread.
void jg_bind(bool say)
{
    JgSet* live = g_jg_live.load();
    if (!jg_any()) {
        if (live) {
            g_jg_live.store(nullptr, std::memory_order_release);  // the game writes its own values again on the next pose
            if (say)
                logf("jiggle: off - the game's own motion");
        }
        return;
    }
    StSkel s;
    const uintptr_t pp = player_ptr();
    if (!pp || !site_ok(S_BONE_ID_TO_IDX) || !st_open(pp, s))
        return;
    JgSet* S = live == &g_jg_sets[0] ? &g_jg_sets[1] : &g_jg_sets[0];
    *S = {};
    S->skel = s.obj, S->slots = s.n;
    S->amt[0] = std::clamp(g_jg_v[0], 0.f, 2.f), S->amt[1] = std::clamp(g_jg_v[1], 0.f, 2.f);
    const float hz = 6.0f - 3.5f * std::clamp(g_jg_v[2], 0.f, 1.f);       // soft: slower swing
    const float zeta = 0.45f - 0.37f * std::clamp(g_jg_v[3], 0.f, 1.f);  // settling 0: stops at once, 1: swings on
    const float w = 6.2831853f * hz;
    S->k = w * w, S->c = 2.f * zeta * w;
    int missing = 0;
    auto slot_of = [&](int b) {
        int16_t slot = -1;
        if (b < 0 || b >= static_cast<int>(s.count) || !rd(s.slot_tab() + size_t(b) * 2, slot) || slot < 0 || slot >= s.n)
            return -1;
        return static_cast<int>(slot);
    };
    for (int g = 0; g < 2; ++g)
        for (int k = 0; k < 2; ++k) {
            if (S->amt[g] <= 0)
                continue;
            const int b = un_bone_idx(s.obj, st_bone_id(g_jg_bone[g][k].c_str()));
            const int sl = slot_of(b), ps = b >= 0 ? slot_of(fs_parent(s, b)) : -1;
            if (sl < 0 || ps < 0) {
                ++missing;
                continue;
            }
            JgEnt& e = S->e[S->n++];
            e.slot = sl, e.pslot = ps, e.grp = g, e.side = k;
            if (live && live->skel == S->skel)  // keep what is known about the game's own values, and the swing
                for (int i = 0; i < live->n; ++i)
                    if (live->e[i].slot == sl)
                        e = live->e[i], e.grp = g, e.side = k;
        }
    S->last = 0;
    g_jg_live.store(S, std::memory_order_release);
    if (const std::string why = st_hook_install(); !why.empty()) {
        if (say)
            logf("jiggle: cannot be applied - %s", why.c_str());
        return;
    }
    st_hook_attach();
    if (say) {
        logf("jiggle: bound to skeleton %p - %d bones on springs (%d not on this body), breast %.2f butt %.2f, %.1f swings a second, damping %.2f",
             reinterpret_cast<void*>(s.obj), S->n, missing, S->amt[0], S->amt[1], hz, zeta);
        g_jg_proof_at = g_now + 3.0;
        g_jg_proof_hits = g_jg_hits.load();
        g_jg_peak.store(0);
    }
}
void jg_tick()
{
    static uintptr_t last_skel = 0;
    static double next_look = 0;
    JgSet* live = g_jg_live.load();
    if (!jg_any() && !live && !g_jg_dirty)
        return;
    bool again = g_jg_dirty;
    if (g_now >= next_look) {  // another body (a look change, a load): bind again
        next_look = g_now + 1.0;
        StSkel s;
        if (jg_any() && st_open(player_ptr(), s) && (s.obj != last_skel || (live && live->slots != s.n) || !live)) {
            last_skel = s.obj;
            again = true;
        }
    }
    if (again) {
        const bool say = g_jg_dirty;
        g_jg_dirty = false;
        jg_bind(say);
    }
    if (g_jg_proof_at > 0 && g_now >= g_jg_proof_at) {
        g_jg_proof_at = 0;
        logf("jiggle: %u pose passes in the last 3 seconds, largest swing written %.1f mm%s", g_jg_hits.load() - g_jg_proof_hits, g_jg_peak.load() / 100.f,
             g_jg_faults.load() ? " - a fault stopped it" : "");
    }
}
// Before this DLL is swapped: the springs stop; the game writes its own values on its next pose.
void jg_shutdown()
{
    if (g_jg_live.load()) {
        g_jg_live.store(nullptr, std::memory_order_release);
        Sleep(40);
    }
    st_hook_detach();
}
int jg_find(const std::string& key)
{
    for (int c = 0; c < JG_N; ++c)
        if (key == JG_CTLS[c].key)
            return c;
    return -1;
}
// "jiggle <key> <value>", "jiggle kick", "jiggle bones <breast|butt> <left bone> <right bone>", "jiggle off"
bool jg_cmd(const std::string& op)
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
    if (w.empty() || w[0] != "jiggle")
        return false;
    if (w.size() >= 2 && w[1] == "kick") {
        g_jg_kick.store(1);
        g_jg_peak.store(0);
        g_jg_proof_at = g_now + 3.0;
        g_jg_proof_hits = g_jg_hits.load();
        logf("jiggle: a push upwards on every spring");
        return true;
    }
    if (w.size() >= 5 && w[1] == "bones") {
        const int g = w[2] == "butt" ? 1 : 0;
        g_jg_bone[g][0] = w[3], g_jg_bone[g][1] = w[4];
        logf("jiggle: %s bones are now '%s' and '%s'", g ? "butt" : "breast", w[3].c_str(), w[4].c_str());
    } else if (w.size() >= 2 && w[1] == "off") {
        g_jg_v[0] = g_jg_v[1] = 0;
    } else if (w.size() >= 3) {
        const int c = jg_find(w[1]);
        if (c < 0) {
            logf("jiggle: no setting '%s'", w[1].c_str());
            return true;
        }
        g_jg_v[c] = std::clamp(static_cast<float>(atof(w[2].c_str())), JG_CTLS[c].lo, JG_CTLS[c].hi);
        logf("jiggle: %s = %.2f", JG_CTLS[c].label, g_jg_v[c]);
    }
    g_jg_dirty = true;
    return true;
}
