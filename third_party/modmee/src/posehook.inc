// ------------------------------------------------------------------------------------------------
// posehook.inc - reading the played character's skeleton, and a hook on the routine with which the
// game poses a skeleton, so bone offsets (sculpt.inc, jiggle.inc, fit.inc) can be written on top of the game's own pose.
// The game poses a skeleton from an animation frame in one routine (0x4DA5740). A small permanent
// stub runs the routine and then calls back into this core. The stub lives outside this DLL, so the
// core can be rebuilt while the game runs: unloading only clears the callback and waits until no
// thread is inside it. Bone id look-up: address and bytes from Z-ROX's layout (KLVS and Z-ROX).
// ------------------------------------------------------------------------------------------------

const Site S_SKEL_UPDATE{0x04DA4DB0, {0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0x8b, 0x81, 0xd4, 0x01, 0x00, 0x00, 0x85, 0xc0, 0x7e, 0x4a}};
const Site S_SKEL_POSE{0x04DA5740,
                       {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xec, 0x28, 0x01, 0x00, 0x00}};
const Site S_SKEL_WORLD_POS{0x04FB4F10, {0x56, 0x57, 0x48, 0x83, 0xec, 0x68, 0xc5, 0xf8, 0x29, 0x74, 0x24, 0x50, 0x41, 0x83, 0xf8, 0xff}};
const Site S_SKEL_WORLD_ROT{0x05129280, {0x56, 0x57, 0x48, 0x81, 0xec, 0x98, 0x00, 0x00, 0x00, 0xc5, 0x78, 0x29, 0x8c, 0x24, 0x80, 0x00}};


struct StSkel {
    uintptr_t obj = 0, buf = 0, emtx = 0;
    int n = 0;  // posed slots
    uint32_t count = 0, n0 = 0, parts = 0;
    uintptr_t local(int slot) const { return buf + size_t(slot) * 48; }
    uintptr_t global(int slot) const { return buf + size_t(n + 1 + slot) * 48; }  // slot -1 = the root
    uintptr_t slot_tab() const { return buf + size_t(2 * n + 1) * 48; }
    uintptr_t anc_tab() const { return slot_tab() + size_t(count) * 2; }
};
bool st_open(uintptr_t ent, StSkel& s)
{
    s = {};
    uintptr_t vt = 0, fn = 0;
    if (!ent || !rd(ent, vt) || !in_image(vt) || !rd(vt + 0xA8, fn) || !in_image(fn))
        return false;
    const uintptr_t obj = call_getter(fn, ent);
    int32_t n = 0;
    if (obj < 0x10000 || !rd(obj, s.buf) || !rd(obj + 8, s.emtx) || !rd(obj + 0x14, s.parts) || !rd(obj + 0x1D0, s.n0) ||
        !rd(obj + 0x1D4, s.count) || !rd(obj + 0x1D8, n))
        return false;
    if (n <= 0 || n > 2048 || s.count == 0 || s.count > 4096 || s.parts == 0 || s.parts > 48 || s.n0 > s.count)
        return false;
    s.n = n;
    if (!readable(s.buf, size_t(2 * n + 1) * 48 + size_t(s.count) * 4))
        return false;
    s.obj = obj;
    return true;
}

struct alignas(16) StV4 {
    float x = 0, y = 0, z = 0, w = 0;
};
bool st_world_pos(uintptr_t obj, int bone, StV4& out)
{
    __try {
        reinterpret_cast<void (*)(uintptr_t, StV4*, int)>(g_base + S_SKEL_WORLD_POS.rva)(obj, &out, bone);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool st_world_rot(uintptr_t obj, int bone, StV4& out)
{
    __try {
        reinterpret_cast<void (*)(uintptr_t, StV4*, int)>(g_base + S_SKEL_WORLD_ROT.rva)(obj, &out, bone);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

const Site S_BONE_ID_TO_IDX{0x000746E0, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x38}};
int un_bone_idx(uintptr_t skel, uint32_t id)
{
    int ix = -1;
    __try {
        if (!reinterpret_cast<bool (*)(uintptr_t, uint32_t, int*)>(g_base + S_BONE_ID_TO_IDX.rva)(skel, id, &ix))
            ix = -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ix = -1;
    }
    return ix;
}

uint32_t st_bone_id(const char* lower) { return vise::game::joaat32(std::string(lower)); }

inline void st_qrot(const float* q, const float* v, float* o)
{
    const float tx = 2 * (q[1] * v[2] - q[2] * v[1]), ty = 2 * (q[2] * v[0] - q[0] * v[2]), tz = 2 * (q[0] * v[1] - q[1] * v[0]);
    const float x = v[0] + q[3] * tx + (q[1] * tz - q[2] * ty);
    const float y = v[1] + q[3] * ty + (q[2] * tx - q[0] * tz);
    const float z = v[2] + q[3] * tz + (q[0] * ty - q[1] * tx);
    o[0] = x, o[1] = y, o[2] = z;
}

constexpr uint64_t ST_HOOK_MAGIC = 0x314845454D444F4DULL;  // "MODMEEH1"
struct StHook {
    uint64_t magic;
    uint64_t target;
    void* volatile cb;        // void (*)(uintptr_t skeleton), or null
    volatile LONG busy;       // threads inside the callback
    uint32_t installed;
    uint8_t saved[24];        // the routine's first bytes
    uint64_t tramp;           // address of tramp_code (for the stub's indirect call)
    RUNTIME_FUNCTION rf;
    uint8_t unwind[12];
    uint8_t stub[0x60];
    uint8_t tramp_code[0x40];
};
constexpr size_t ST_PATCH_LEN = 19;  // 8 pushes + sub rsp: whole instructions, nothing position-dependent
StHook* g_hook = nullptr;

void st_emit(uint8_t*& p, std::initializer_list<uint8_t> b)
{
    for (uint8_t x : b)
        *p++ = x;
}
void st_rel(uint8_t*& p, const volatile void* target)
{
    const int32_t rel = static_cast<int32_t>(reinterpret_cast<intptr_t>(const_cast<void*>(target)) - reinterpret_cast<intptr_t>(p + 4));
    memcpy(p, &rel, 4);
    p += 4;
}
void st_hook_build(StHook* h, uintptr_t target, size_t patch = ST_PATCH_LEN, uint64_t magic = ST_HOOK_MAGIC)
{
    memset(h, 0, sizeof *h);
    h->magic = magic;
    h->target = target;
    memcpy(h->saved, reinterpret_cast<const void*>(target), patch);
    uint8_t* t = h->tramp_code;  // the routine's own first instructions, then on into the routine
    memcpy(t, h->saved, patch);
    t += patch;
    st_emit(t, {0xFF, 0x25, 0, 0, 0, 0});
    const uint64_t back = target + patch;
    memcpy(t, &back, 8);
    h->tramp = reinterpret_cast<uint64_t>(h->tramp_code);
    uint8_t* p = h->stub;
    st_emit(p, {0x53, 0x56, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCB});      // push rbx; push rsi; sub rsp,28h; mov rbx,rcx
    st_emit(p, {0xFF, 0x15});                                                // call [tramp]
    st_rel(p, &h->tramp);
    st_emit(p, {0x48, 0x89, 0xC6, 0xF0, 0xFF, 0x05});                        // mov rsi,rax; lock inc [busy]
    st_rel(p, &h->busy);
    st_emit(p, {0x48, 0x8B, 0x05});                                          // mov rax,[cb]
    st_rel(p, &h->cb);
    st_emit(p, {0x48, 0x85, 0xC0, 0x74, 0x05, 0x48, 0x89, 0xD9, 0xFF, 0xD0});  // test rax,rax; jz +5; mov rcx,rbx; call rax
    st_emit(p, {0xF0, 0xFF, 0x0D});                                          // lock dec [busy]
    st_rel(p, &h->busy);
    st_emit(p, {0x48, 0x89, 0xF0, 0x48, 0x83, 0xC4, 0x28, 0x5E, 0x5B, 0xC3});  // mov rax,rsi; add rsp,28h; pop rsi; pop rbx; ret
    // unwind data for the stub, so the system can walk through it
    const uint8_t uw[12] = {0x01, 0x06, 0x03, 0x00, 0x06, 0x42, 0x02, 0x60, 0x01, 0x30, 0x00, 0x00};
    memcpy(h->unwind, uw, sizeof uw);
    const auto base = reinterpret_cast<uintptr_t>(h);
    h->rf.BeginAddress = static_cast<DWORD>(reinterpret_cast<uintptr_t>(h->stub) - base);
    h->rf.EndAddress = static_cast<DWORD>(reinterpret_cast<uintptr_t>(p) - base);
    h->rf.UnwindData = static_cast<DWORD>(reinterpret_cast<uintptr_t>(h->unwind) - base);
}
// Writes n bytes over code while every other thread is held, and only if none of them is inside
// the first `guard` bytes. Nothing in the held part allocates or takes a lock.
int st_patch_code(uintptr_t target, const uint8_t* bytes, size_t n, size_t guard)
{
    std::vector<HANDLE> th;
    th.reserve(1024);
    const DWORD pid = GetCurrentProcessId(), me = GetCurrentThreadId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return -1;
    THREADENTRY32 te{};
    te.dwSize = sizeof te;
    if (Thread32First(snap, &te))
        do {
            if (te.th32OwnerProcessID == pid && te.th32ThreadID != me && th.size() < 1024)
                if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, te.th32ThreadID))
                    th.push_back(h);
        } while (Thread32Next(snap, &te));
    CloseHandle(snap);
    std::vector<char> held(th.size(), 0);
    int result = 0;
    for (size_t i = 0; i < th.size(); ++i)
        held[i] = SuspendThread(th[i]) != static_cast<DWORD>(-1);
    for (size_t i = 0; i < th.size() && result == 0; ++i) {
        if (!held[i])
            continue;
        CONTEXT c;
        c.ContextFlags = CONTEXT_CONTROL;
        if (GetThreadContext(th[i], &c) && c.Rip >= target && c.Rip < target + guard)
            result = -2;  // a thread is inside those bytes right now: try again later
    }
    if (result == 0) {
        DWORD old = 0;
        if (VirtualProtect(reinterpret_cast<void*>(target), n, PAGE_EXECUTE_READWRITE, &old)) {
            memcpy(reinterpret_cast<void*>(target), bytes, n);
            VirtualProtect(reinterpret_cast<void*>(target), n, old, &old);
            FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(target), n);
            result = 1;
        } else
            result = -3;
    }
    for (size_t i = 0; i < th.size(); ++i)
        if (held[i])
            ResumeThread(th[i]);
    for (HANDLE h : th)
        CloseHandle(h);
    return result == 1 ? static_cast<int>(th.size()) : result;
}
StHook* st_hook_find()
{
    char v[40] = {};
    if (!GetEnvironmentVariableA("MODMEE_POSE_HOOK", v, sizeof v))
        return nullptr;
    const auto a = static_cast<uintptr_t>(_strtoui64(v, nullptr, 16));
    StHook probe{};
    if (a < 0x10000 || !readable(a, sizeof(StHook)) || !safe_read(a, &probe, sizeof probe) || probe.magic != ST_HOOK_MAGIC ||
        probe.target != g_base + S_SKEL_POSE.rva)
        return nullptr;
    return reinterpret_cast<StHook*>(a);
}
// Puts the stub in place (once per game run). Returns "" or the reason it did not.
std::string st_hook_install()
{
    if (g_hook && g_hook->installed)
        return "";
    if (!g_hook)
        g_hook = st_hook_find();
    if (g_hook && g_hook->installed) {
        logf("pose hook: from an earlier core build found at %p - using it", static_cast<void*>(g_hook));
        return "";
    }
    if (!site_ok(S_SKEL_POSE) || !site_ok(S_SKEL_UPDATE))
        return "the pose routine is not what this build expects";
    const uintptr_t target = g_base + S_SKEL_POSE.rva;
    if (!g_hook) {
        auto* h = static_cast<StHook*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!h)
            return "no memory for the stub";
        st_hook_build(h, target);
        FlushInstructionCache(GetCurrentProcess(), h, 0x1000);
        if (!RtlAddFunctionTable(&h->rf, 1, reinterpret_cast<DWORD64>(h)))
            logf("pose hook: could not register the stub's unwind data (continuing)");
        char v[40];
        snprintf(v, sizeof v, "%llx", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(h)));
        SetEnvironmentVariableA("MODMEE_POSE_HOOK", v);
        g_hook = h;
    }
    uint8_t jmp[ST_PATCH_LEN];
    memset(jmp, 0x90, sizeof jmp);
    jmp[0] = 0xFF;
    jmp[1] = 0x25;
    jmp[2] = jmp[3] = jmp[4] = jmp[5] = 0;
    const uint64_t to = reinterpret_cast<uint64_t>(g_hook->stub);
    memcpy(jmp + 6, &to, 8);
    int r = -2;
    for (int tries = 0; tries < 20 && r == -2; ++tries)
        r = st_patch_code(target, jmp, sizeof jmp, ST_PATCH_LEN);
    if (r < 0)
        return r == -1 ? "could not list the threads" : r == -2 ? "a thread stayed inside the routine's first bytes" : "could not make the code writable";
    g_hook->installed = 1;
    logf("pose hook: in place at %p (stub %p, %d threads held for the write)", reinterpret_cast<void*>(target), static_cast<void*>(g_hook->stub), r);
    return "";
}


void fs_pose(uintptr_t skel);
void fs_fault();
void jg_pose(uintptr_t skel);
extern std::atomic<uint32_t> g_jg_faults;
void jg_fault();
void cf_pose(uintptr_t skel);
void cf_fault();
void hl_pose(uintptr_t skel);
void hl_fault();
void st_pose_cb(uintptr_t skel)
{
    __try {
        hl_pose(skel);
        fs_pose(skel);
        jg_pose(skel);
        cf_pose(skel);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        hl_fault();
        fs_fault();
        jg_fault();
        cf_fault();
    }
}
void st_hook_attach()
{
    if (g_hook && g_hook->installed)
        InterlockedExchangePointer(&g_hook->cb, reinterpret_cast<void*>(&st_pose_cb));
}
// Clears the callback and waits until no thread is inside it (needed before this DLL is replaced).
void st_hook_detach()
{
    if (!g_hook)
        g_hook = st_hook_find();
    if (!g_hook)
        return;
    InterlockedExchangePointer(&g_hook->cb, nullptr);
    for (int i = 0; i < 2000 && g_hook->busy > 0; ++i)
        Sleep(1);
}
