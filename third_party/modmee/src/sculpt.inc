// ------------------------------------------------------------------------------------------------
// Modmee face shape: sliders that move and scale the played character's OWN head bones (head, jaw,
// chin, cheeks, eyes, ears, teeth, neck). Nobody's look is copied. The offsets are written on top of the
// game's pose each time the game poses the skeleton (the pose hook), so animation keeps working.
//
// ADULTS ONLY, fixed in code: the ranges are small and the head and the eyes can only grow a little
// (FS_HEAD_MAX, FS_EYE_MAX); with the size floor of the creator (CC_MIN_SIZE) no child-like
// proportions can be made. Do not widen these or add a switch.
// ------------------------------------------------------------------------------------------------
enum { FS_SW, FS_SU, FS_SF, FS_SA, FS_MS, FS_MU, FS_MF, FS_MB };  // scale side/up/forward/all, move side (mirrored)/up/forward/back
constexpr float FS_HEAD_MAX = 0.10f, FS_EYE_MAX = 0.12f;
struct FsCtl {
    const char *key, *label, *sect, *bone[2];
    int kind;
    float lo, hi;
    bool rnd;  // "Surprise me" moves it
};
const FsCtl FS_CTLS[] = {
    {"head_w", "Head width", "Head", {"bm_head", nullptr}, FS_SW, -0.15f, FS_HEAD_MAX, true},
    {"head_h", "Head height", "Head", {"bm_head", nullptr}, FS_SU, -0.15f, FS_HEAD_MAX, true},
    {"head_d", "Head depth", "Head", {"bm_head", nullptr}, FS_SF, -0.15f, FS_HEAD_MAX, true},
    {"jaw_s", "Jaw size", "Jaw and chin", {"fb_jaw", nullptr}, FS_SA, -0.12f, 0.12f, true},
    {"jaw_w", "Jaw width", "Jaw and chin", {"fb_jaw", nullptr}, FS_SW, -0.25f, 0.25f, true},
    {"jaw_f", "Jaw forward", "Jaw and chin", {"fb_jaw", nullptr}, FS_MF, -0.012f, 0.012f, true},
    {"jaw_u", "Jaw height", "Jaw and chin", {"fb_jaw", nullptr}, FS_MU, -0.012f, 0.012f, true},
    {"chin_s", "Chin size", "Jaw and chin", {"bm_chin", nullptr}, FS_SA, -0.30f, 0.30f, true},
    {"chin_w", "Chin width", "Jaw and chin", {"bm_chin", nullptr}, FS_SW, -0.30f, 0.30f, true},
    {"chin_f", "Chin forward", "Jaw and chin", {"bm_chin", nullptr}, FS_MF, -0.012f, 0.012f, true},
    {"chin_u", "Chin height", "Jaw and chin", {"bm_chin", nullptr}, FS_MU, -0.012f, 0.012f, true},
    {"cheek_s", "Cheek fullness", "Cheeks", {"bm_l_cheek", "bm_r_cheek"}, FS_SA, -0.30f, 0.30f, true},
    {"cheek_o", "Cheeks out", "Cheeks", {"bm_l_cheek", "bm_r_cheek"}, FS_MS, -0.010f, 0.010f, true},
    {"cheek_u", "Cheek height", "Cheeks", {"bm_l_cheek", "bm_r_cheek"}, FS_MU, -0.010f, 0.010f, true},
    {"eye_s", "Eye size", "Eyes", {"fb_l_eyeball", "fb_r_eyeball"}, FS_SA, -0.12f, FS_EYE_MAX, true},
    {"eye_o", "Eyes apart", "Eyes", {"fb_l_eyeball", "fb_r_eyeball"}, FS_MS, -0.004f, 0.004f, true},
    {"eye_u", "Eye height", "Eyes", {"fb_l_eyeball", "fb_r_eyeball"}, FS_MU, -0.004f, 0.004f, true},
    {"eye_f", "Eye depth", "Eyes", {"fb_l_eyeball", "fb_r_eyeball"}, FS_MF, -0.004f, 0.004f, true},
    {"iris_s", "Iris size", "Eyes", {"fb_l_iris", "fb_r_iris"}, FS_SA, -0.25f, 0.25f, false},
    {"pupil_s", "Pupil size", "Eyes", {"fb_l_pupil", "fb_r_pupil"}, FS_SA, -0.50f, 0.80f, false},
    {"ear_s", "Ear size", "Ears", {"earrig_l_canal", "earrig_r_canal"}, FS_SA, -0.25f, 0.30f, true},
    {"ear_o", "Ears out", "Ears", {"earrig_l_canal", "earrig_r_canal"}, FS_MS, -0.008f, 0.008f, true},
    {"ear_u", "Ear height", "Ears", {"earrig_l_canal", "earrig_r_canal"}, FS_MU, -0.008f, 0.008f, true},
    {"ear_lobe", "Earlobe size", "Ears", {"earrig_l_lobe", "earrig_r_lobe"}, FS_SA, -0.40f, 0.60f, true},
    {"ear_top_u", "Ear tips: height", "Ears", {"earrig_l_top", "earrig_r_top"}, FS_MU, -0.006f, 0.008f, true},
    {"ear_top_o", "Ear tips: out", "Ears", {"earrig_l_top", "earrig_r_top"}, FS_MS, -0.006f, 0.008f, true},
    {"teeth_s", "Teeth size", "Teeth", {"fb_teeth_root_top", "fb_teeth_root_bot"}, FS_SA, -0.12f, 0.15f, false},
    {"occ", "Back of the head", "Head and neck", {"bm_occipitalis", nullptr}, FS_MB, -0.010f, 0.012f, true},
    {"throat", "Throat (Adam's apple)", "Head and neck", {"bm_throat2", nullptr}, FS_MF, -0.008f, 0.010f, true},
    {"neck_w", "Neck sides", "Head and neck", {"bm_l_mastoid2", "bm_r_mastoid2"}, FS_MS, -0.008f, 0.010f, true},
};
constexpr int FS_N = static_cast<int>(std::size(FS_CTLS));
float g_fs_v[FS_N] = {};
bool g_fs_dirty = true;

struct FsEnt {
    int slot = -1, bone = -1;
    float t[3] = {0, 0, 0}, s[3] = {1, 1, 1};
    float lt[3] = {}, bt[3] = {}, ls[3] = {}, bs[3] = {1, 1, 1};
    bool seen = false;
};
constexpr int FS_MAX_ENT = 40;
struct FsSet {
    uintptr_t skel = 0;
    int n = 0, slots = 0;
    FsEnt e[FS_MAX_ENT];
};
FsSet g_fs_sets[2];
std::atomic<FsSet*> g_fs_live{nullptr};
std::atomic<uint32_t> g_fs_hits{0};
// raw test entry ("sculpt raw <bone> <kind 0..6> <value>"): one more bone by name
std::string g_fs_raw_bone;
int g_fs_raw_kind = 0;
float g_fs_raw_v = 0;

// Called by the pose hook on whatever thread posed this skeleton.
void fs_pose(uintptr_t skel)
{
    FsSet* S = g_fs_live.load(std::memory_order_acquire);
    if (!S || S->skel != skel)
        return;
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8);
    if (!buf || n != S->slots)
        return;
    for (int i = 0; i < S->n; ++i) {
        FsEnt& e = S->e[i];
        if (e.slot < 0 || e.slot >= n)
            continue;
        float* d = reinterpret_cast<float*>(buf + static_cast<size_t>(e.slot) * 48);
        if (!e.seen || d[4] != e.lt[0] || d[5] != e.lt[1] || d[6] != e.lt[2])  // the game wrote its own again: that is the base
            e.bt[0] = d[4], e.bt[1] = d[5], e.bt[2] = d[6];
        if (!e.seen || d[8] != e.ls[0] || d[9] != e.ls[1] || d[10] != e.ls[2])
            e.bs[0] = d[8], e.bs[1] = d[9], e.bs[2] = d[10];
        const float nt[3] = {e.bt[0] + e.t[0], e.bt[1] + e.t[1], e.bt[2] + e.t[2]};
        const float ns[3] = {e.bs[0] * e.s[0], e.bs[1] * e.s[1], e.bs[2] * e.s[2]};
        if (!std::isfinite(nt[0] + nt[1] + nt[2] + ns[0] + ns[1] + ns[2]))
            continue;
        d[4] = nt[0], d[5] = nt[1], d[6] = nt[2];
        d[8] = ns[0], d[9] = ns[1], d[10] = ns[2];
        memcpy(e.lt, nt, 12), memcpy(e.ls, ns, 12);
        e.seen = true;
    }
    reinterpret_cast<void (*)(uintptr_t)>(g_base + S_SKEL_UPDATE.rva)(skel);
    g_fs_hits.fetch_add(1, std::memory_order_relaxed);
}
bool fs_any()
{
    for (float v : g_fs_v)
        if (v != 0)
            return true;
    return !g_fs_raw_bone.empty() && g_fs_raw_v != 0;
}
int fs_parent(const StSkel& s, int i)
{
    int16_t parent = -1;
    if (i < static_cast<int>(s.n0)) {
        uintptr_t sd = 0, par0 = 0;
        if (rd(s.obj + 0x18, sd) && sd > 0x10000 && rd(sd + 0x40, par0) && par0 > 0x10000)
            rd(par0 + size_t(i) * 2, parent);
    } else {
        uintptr_t par1 = 0;
        if (rd(s.obj + 0x198, par1) && par1 > 0x10000)
            rd(par1 + size_t(i - s.n0) * 2, parent);
    }
    return parent;
}
double g_fs_proof_at = 0;
uint32_t g_fs_proof_hits = 0;
// (Re)binds the offsets to the played character's skeleton. Game thread.
void fs_bind(bool say)
{
    StSkel s;
    const uintptr_t pp = player_ptr();
    if (!pp || !site_ok(S_BONE_ID_TO_IDX) || !site_ok(S_SKEL_WORLD_POS) || !site_ok(S_SKEL_WORLD_ROT) || !st_open(pp, s))
        return;
    auto idx = [&](const char* n) { return un_bone_idx(s.obj, st_bone_id(n)); };
    auto pos = [&](int b, float* o) {
        StV4 p;
        if (b < 0 || !st_world_pos(s.obj, b, p) || !std::isfinite(p.x + p.y + p.z))
            return false;
        o[0] = p.x, o[1] = p.y, o[2] = p.z;
        return true;
    };
    auto rot = [&](int b, float* q) {
        StV4 p;
        if (b < 0 || !st_world_rot(s.obj, b, p) || !std::isfinite(p.x + p.y + p.z + p.w))
            return false;
        q[0] = p.x, q[1] = p.y, q[2] = p.z, q[3] = p.w;
        return true;
    };
    // the head's own directions in the world right now: side (to her left), up, forward
    float el[3], er[3], hd[3], nk[3];
    if (!pos(idx("fb_l_eyeball"), el) || !pos(idx("fb_r_eyeball"), er) || !pos(idx("skel_head"), hd) || !pos(idx("skel_neck1"), nk)) {
        if (say)
            logf("face shape: this body has no eye, head or neck bones to steer by - nothing applied");
        return;
    }
    auto norm = [](float* v) {
        const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (!(l > 1e-6f))
            return false;
        v[0] /= l, v[1] /= l, v[2] /= l;
        return true;
    };
    float side[3] = {el[0] - er[0], el[1] - er[1], el[2] - er[2]}, up[3] = {hd[0] - nk[0], hd[1] - nk[1], hd[2] - nk[2]};
    if (!norm(side))
        return;
    const float du = up[0] * side[0] + up[1] * side[1] + up[2] * side[2];
    for (int i = 0; i < 3; ++i)
        up[i] -= side[i] * du;
    if (!norm(up))
        return;
    float fwd[3] = {side[1] * up[2] - side[2] * up[1], side[2] * up[0] - side[0] * up[2], side[0] * up[1] - side[1] * up[0]};
    const float em[3] = {(el[0] + er[0]) / 2 - hd[0], (el[1] + er[1]) / 2 - hd[1], (el[2] + er[2]) / 2 - hd[2]};
    if (fwd[0] * em[0] + fwd[1] * em[1] + fwd[2] * em[2] < 0)
        fwd[0] = -fwd[0], fwd[1] = -fwd[1], fwd[2] = -fwd[2];
    const float* DIR[3] = {side, up, fwd};

    FsSet* live = g_fs_live.load();
    FsSet* S = live == &g_fs_sets[0] ? &g_fs_sets[1] : &g_fs_sets[0];
    *S = {};
    S->skel = s.obj, S->slots = s.n;
    int missing = 0;
    auto entry = [&](const char* bone) -> FsEnt* {
        const int b = idx(bone);
        int16_t slot = -1;
        if (b < 0 || b >= static_cast<int>(s.count) || !rd(s.slot_tab() + size_t(b) * 2, slot) || slot < 0 || slot >= s.n)
            return nullptr;
        for (int i = 0; i < S->n; ++i)
            if (S->e[i].slot == slot)
                return &S->e[i];
        if (S->n >= FS_MAX_ENT)
            return nullptr;
        FsEnt& e = S->e[S->n++];
        e.slot = slot, e.bone = b;
        if (live && live->skel == S->skel)  // keep what is known about the game's own values
            for (int i = 0; i < live->n; ++i)
                if (live->e[i].slot == slot && live->e[i].seen) {
                    memcpy(e.lt, live->e[i].lt, 12), memcpy(e.bt, live->e[i].bt, 12);
                    memcpy(e.ls, live->e[i].ls, 12), memcpy(e.bs, live->e[i].bs, 12);
                    e.seen = true;
                }
        return &e;
    };
    auto add = [&](const char* bone, int kind, float v, bool right) {
        FsEnt* e = entry(bone);
        if (!e) {
            ++missing;
            return;
        }
        if (v == 0)
            return;
        if (kind == FS_SA) {
            for (int i = 0; i < 3; ++i)
                e->s[i] *= 1.f + v;
        } else if (kind <= FS_SF) {
            float q[4];
            if (!rot(e->bone, q))
                return;
            const float* want = DIR[kind];
            int best = 0;
            float bd = -1;
            for (int a = 0; a < 3; ++a) {
                const float ax[3] = {a == 0 ? 1.f : 0.f, a == 1 ? 1.f : 0.f, a == 2 ? 1.f : 0.f};
                float w[3];
                st_qrot(q, ax, w);
                const float d = std::fabs(w[0] * want[0] + w[1] * want[1] + w[2] * want[2]);
                if (d > bd)
                    bd = d, best = a;
            }
            e->s[best] *= 1.f + v;
        } else {
            const int pa = fs_parent(s, e->bone);
            float q[4];
            if (!rot(pa, q))
                return;
            const float* want = DIR[kind == FS_MB ? 2 : kind - FS_MS];
            const float sg = (kind == FS_MS && right) || kind == FS_MB ? -1.f : 1.f;
            const float wv[3] = {want[0] * v * sg, want[1] * v * sg, want[2] * v * sg};
            const float qc[4] = {-q[0], -q[1], -q[2], q[3]};
            float lv[3];
            st_qrot(qc, wv, lv);
            if (!std::isfinite(lv[0] + lv[1] + lv[2]))
                return;
            for (int i = 0; i < 3; ++i)
                e->t[i] += lv[i];
        }
    };
    for (int c = 0; c < FS_N; ++c)
        for (int k = 0; k < 2; ++k)
            if (FS_CTLS[c].bone[k])
                add(FS_CTLS[c].bone[k], FS_CTLS[c].kind, std::clamp(g_fs_v[c], FS_CTLS[c].lo, FS_CTLS[c].hi), k == 1);
    if (!g_fs_raw_bone.empty())
        add(g_fs_raw_bone.c_str(), std::clamp(g_fs_raw_kind, 0, 7), std::clamp(g_fs_raw_v, -0.5f, 0.5f), false);
    g_fs_live.store(S, std::memory_order_release);
    if (const std::string why = st_hook_install(); !why.empty()) {
        if (say)
            logf("face shape: cannot be applied - %s", why.c_str());
        return;
    }
    st_hook_attach();
    if (say) {
        logf("face shape: bound to skeleton %p - %d head bones steered, %d of the list not on this body", reinterpret_cast<void*>(s.obj), S->n, missing);
        g_fs_proof_at = g_now + 1.0;
        g_fs_proof_hits = g_fs_hits.load();
    }
}
void fs_tick()
{
    static uintptr_t last_skel = 0;
    static double next_look = 0;
    FsSet* live = g_fs_live.load();
    if (!fs_any() && !live)
        return;
    bool again = g_fs_dirty;
    if (g_now >= next_look) {  // another body (a look change, a load): bind again
        next_look = g_now + 1.0;
        StSkel s;
        if (st_open(player_ptr(), s) && (s.obj != last_skel || (live && live->slots != s.n))) {
            last_skel = s.obj;
            again = true;
        }
    }
    if (again) {
        const bool say = g_fs_dirty;
        g_fs_dirty = false;
        fs_bind(say);
    }
    if (g_fs_proof_at > 0 && g_now >= g_fs_proof_at) {
        g_fs_proof_at = 0;
        live = g_fs_live.load();
        std::string t;
        if (live)
            for (int i = 0; i < live->n; ++i) {
                const FsEnt& e = live->e[i];
                if (e.t[0] == 0 && e.t[1] == 0 && e.t[2] == 0 && e.s[0] == 1 && e.s[1] == 1 && e.s[2] == 1)
                    continue;
                float now[12] = {};
                uintptr_t buf = 0;
                if (rd(live->skel, buf) && buf)
                    safe_read(buf + size_t(e.slot) * 48, now, 48);
                char b[220];
                snprintf(b, sizeof b, " [bone %d: game's place %.4f %.4f %.4f size %.3f %.3f %.3f -> in the skeleton now %.4f %.4f %.4f size %.3f %.3f %.3f]", e.bone, e.bt[0], e.bt[1],
                         e.bt[2], e.bs[0], e.bs[1], e.bs[2], now[4], now[5], now[6], now[8], now[9], now[10]);
                t += b;
            }
        logf("face shape: %u pose passes in the last second;%s", g_fs_hits.load() - g_fs_proof_hits, t.empty() ? " nothing off the game's own values" : t.c_str());
    }
}
// Before this DLL is swapped: the game's own values go back in (a bone the game does not write each frame would keep ours).
void fs_shutdown()
{
    FsSet* live = g_fs_live.load();
    if (!live)
        return;
    for (int i = 0; i < live->n; ++i)
        for (int k = 0; k < 3; ++k)
            live->e[i].t[k] = 0, live->e[i].s[k] = 1;
    Sleep(80);
    g_fs_live.store(nullptr, std::memory_order_release);
    Sleep(20);
}
int fs_find(const std::string& key)
{
    for (int c = 0; c < FS_N; ++c)
        if (key == FS_CTLS[c].key)
            return c;
    return -1;
}
void fs_fault() { g_fs_live.store(nullptr, std::memory_order_release); }  // an offset went wrong inside the game's pose: all of them off
