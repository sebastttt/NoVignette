// NoVignette.asi - Removes GTA VI (Xbox Series 1.0.2.1) vignette and dark screen edges/borders
// (radial vignette + edge tint vignette + vertical/horizontal screen gradient in PS_Composite & BilateralGrid).
// Always active (no toggle hotkey).

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

// Build 1.0.2.1 constants (verified against game_scarlett_master.exe)
#define BUILD_STAMP              0x6AF783D4u
#define BUILD_IMAGE_SIZE         0x0B06D000u

#define RVA_SET_POSTFX_CB_CALL   0x00A9E920ull
#define RVA_SET_CB_TARGET        0x00A9EB60ull
#define RVA_PACK_GRAD_TARGET     0x025F2A60ull

#define POSTFX_CB_HASH           0x4EE7C63Fu
#define POSTFX_CB_SIZE           0x570ull

#define NUM_GRAD_CALLS           4

typedef void (*SetCbFn)(uint64_t vars, uint64_t ctx, uint32_t hash, const void* data, uint64_t size);
typedef void (*PackGradFn)(uint64_t src, uint64_t dst);
typedef void* (*GetGameBaseFn)(void);

static volatile LONG g_started = 0;
static volatile LONG g_stop_thread = 0;
static volatile LONG g_logged_cb = 0;
static volatile LONG g_logged_grad = 0;

static uint64_t g_base = 0;
static SetCbFn g_orig_set_cb = NULL;
static PackGradFn g_orig_pack_grad = NULL;
static uint8_t* g_stub = NULL;
static int32_t g_orig_cb_rel = 0;
static int32_t g_orig_grad_rel[NUM_GRAD_CALLS] = { 0, 0, 0, 0 };
static bool g_patched_cb = false;
static bool g_patched_grad[NUM_GRAD_CALLS] = { false, false, false, false };
static HMODULE g_self = NULL;

static const uint64_t kGradCallRvas[NUM_GRAD_CALLS] = {
    0x017BF1D4ull,
    0x017BF567ull,
    0x017BF971ull,
    0x017BFFEDull,
};

static const uint8_t kGradExpected[NUM_GRAD_CALLS][5] = {
    { 0xE8, 0x87, 0x38, 0xE3, 0x00 },
    { 0xE8, 0xF4, 0x34, 0xE3, 0x00 },
    { 0xE8, 0xEA, 0x30, 0xE3, 0x00 },
    { 0xE8, 0x6E, 0x2A, 0xE3, 0x00 },
};

static void write_log(const char* msg) {
    wchar_t path[MAX_PATH];
    DWORD n = GetModuleFileNameW(g_self, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH - 16) return;
    wchar_t* slash = path + n;
    while (slash > path && *slash != L'\\' && *slash != L'/') --slash;
    if (*slash == L'\\' || *slash == L'/') ++slash;
    lstrcpyW(slash, L"NoVignette.log");

    HANDLE h = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    char buf[512];
    int len = wsprintfA(buf, "[%02u:%02u:%02u] %s\r\n", st.wHour, st.wMinute, st.wSecond, msg);
    if (len > 0) {
        DWORD written = 0;
        WriteFile(h, buf, (DWORD)len, &written, NULL);
    }
    CloseHandle(h);
}

static inline bool ptr_ok(uint64_t at) {
    return at >= 0x10000ull && (at >> 47) == 0 && (at & 3ull) == 0;
}

static inline uint16_t rd_u16(uint64_t addr) {
    uint16_t v;
    memcpy(&v, (const void*)(uintptr_t)addr, sizeof(v));
    return v;
}

static inline uint32_t rd_u32(uint64_t addr) {
    uint32_t v;
    memcpy(&v, (const void*)(uintptr_t)addr, sizeof(v));
    return v;
}

static inline float rd_f32(uint64_t addr) {
    float v;
    memcpy(&v, (const void*)(uintptr_t)addr, sizeof(v));
    return v;
}

static inline void wr_u32(uint64_t addr, uint32_t v) {
    memcpy((void*)(uintptr_t)addr, &v, sizeof(v));
}

static inline void wr_f32(uint64_t addr, float v) {
    memcpy((void*)(uintptr_t)addr, &v, sizeof(v));
}

static void hook_set_postfx_cb(uint64_t vars, uint64_t ctx, uint32_t hash, const void* data, uint64_t size) {
    if (hash == POSTFX_CB_HASH &&
        size == POSTFX_CB_SIZE &&
        ptr_ok((uint64_t)(uintptr_t)data)) {
        _Alignas(16) uint8_t cb[POSTFX_CB_SIZE];
        memcpy(cb, data, POSTFX_CB_SIZE);

        uint64_t base = (uint64_t)(uintptr_t)cb;
        if (InterlockedCompareExchange(&g_logged_cb, 1, 0) == 0) {
            int rad_milli = (int)(rd_f32(base + 0x22Cull) * 1000.0f);
            int tint_milli = (int)(rd_f32(base + 0x26Cull) * 1000.0f);
            char msg[192];
            wsprintfA(msg, "first PostFX CB neutralized (orig radial_milli=%d, tint_milli=%d)", rad_milli, tint_milli);
            write_log(msg);
        }

        // Neutralize radial vignette (0x22C) and edge-darkening tint vignette (0x260..0x26C)
        wr_u32(base + 0x22Cull, 0u);
        wr_f32(base + 0x260ull, 1.0f);
        wr_f32(base + 0x264ull, 1.0f);
        wr_f32(base + 0x268ull, 1.0f);
        wr_u32(base + 0x26Cull, 0u);

        g_orig_set_cb(vars, ctx, hash, cb, size);
        return;
    }
    g_orig_set_cb(vars, ctx, hash, data, size);
}

static void hook_pack_gradient(uint64_t src, uint64_t dst) {
    g_orig_pack_grad(src, dst);

    if (ptr_ok(dst)) {
        if (InterlockedCompareExchange(&g_logged_grad, 1, 0) == 0) {
            write_log("first screen gradient neutralized (PostFX + BilateralGrid)");
        }
        static const uint64_t rgb_offsets[6] = { 0x00ull, 0x10ull, 0x20ull, 0x44ull, 0x54ull, 0x64ull };
        for (int i = 0; i < 6; ++i) {
            uint64_t p = dst + rgb_offsets[i];
            wr_f32(p + 0x00ull, 1.0f);
            wr_f32(p + 0x04ull, 1.0f);
            wr_f32(p + 0x08ull, 1.0f);
        }
    }
}

static bool is_valid_build_image(uint64_t base) {
    if (!base) return false;
    if (rd_u16(base) != 0x5A4Du) return false; // "MZ"
    uint32_t pe = rd_u32(base + 0x3C);
    if (pe < 0x40 || pe > 0x1000) return false;
    if (rd_u32(base + pe) != 0x00004550u) return false; // "PE\0\0"
    uint32_t stamp = rd_u32(base + pe + 8);
    uint32_t img_size = rd_u32(base + pe + 0x18 + 0x38);
    return (stamp == BUILD_STAMP && img_size == BUILD_IMAGE_SIZE);
}

static uint64_t find_game_base(void) {
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    if (vh) {
        GetGameBaseFn fn = (GetGameBaseFn)(void*)GetProcAddress(vh, "getGameBase");
        if (fn) {
            uint64_t b = (uint64_t)(uintptr_t)fn();
            if (is_valid_build_image(b)) return b;
        }
    }
    HMODULE mods[512];
    DWORD needed = 0;
    if (EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &needed)) {
        DWORD count = needed / sizeof(HMODULE);
        if (count > 512) count = 512;
        for (DWORD i = 0; i < count; ++i) {
            uint64_t b = (uint64_t)(uintptr_t)mods[i];
            if (is_valid_build_image(b)) return b;
        }
    }
    return 0;
}

static uint8_t* alloc_near(uint64_t at) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uint64_t gran = si.dwAllocationGranularity ? (uint64_t)si.dwAllocationGranularity : 0x10000ull;
    uint64_t lo = (at > 0x7FF00000ull) ? (at - 0x7FF00000ull) : gran;
    uint64_t hi = at + 0x7FF00000ull;

    for (uint64_t d = gran; d < 0x7FF00000ull; d += gran) {
        for (int sgn = 0; sgn < 2; ++sgn) {
            uint64_t a = sgn ? ((at + d) & ~(gran - 1)) : ((at - d) & ~(gran - 1));
            if (a < lo || a > hi) continue;
            MEMORY_BASIC_INFORMATION mi;
            if (!VirtualQuery((LPCVOID)(uintptr_t)a, &mi, sizeof(mi)) || mi.State != MEM_FREE) continue;
            void* p = VirtualAlloc((LPVOID)(uintptr_t)a, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
            if (p) return (uint8_t*)p;
        }
    }
    return NULL;
}

static bool write_rel32(uint64_t call_site, int32_t rel) {
    void* at = (void*)(uintptr_t)(call_site + 1);
    DWORD old = 0;
    if (!VirtualProtect(at, 4, PAGE_EXECUTE_READWRITE, &old)) return false;
    *(volatile int32_t*)at = rel;
    DWORD tmp = 0;
    VirtualProtect(at, 4, old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), at, 4);
    return true;
}

static void write_trampoline(uint8_t* slot, uint64_t target) {
    static const uint8_t jmp_code[6] = { 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00 };
    memcpy(slot, jmp_code, sizeof(jmp_code));
    memcpy(slot + sizeof(jmp_code), &target, sizeof(target));
}

static bool install_hooks(uint64_t base) {
    static const uint8_t expected_cb_call[14] = {
        0x48, 0xC7, 0x44, 0x24, 0x20, 0x70, 0x05, 0x00, 0x00, 0xE8, 0x3B, 0x02, 0x00, 0x00
    };
    static const uint8_t expected_cb_target[7] = {
        0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83
    };
    static const uint8_t expected_grad_target[7] = {
        0x48, 0x81, 0xEC, 0xD8, 0x00, 0x00, 0x00
    };

    if (memcmp((const void*)(uintptr_t)(base + RVA_SET_POSTFX_CB_CALL - 9ull), expected_cb_call, sizeof(expected_cb_call)) != 0) {
        write_log("abort: bytes at PostFX CB call site do not match build 1.0.2.1 (already hooked?)");
        return false;
    }
    if (memcmp((const void*)(uintptr_t)(base + RVA_SET_CB_TARGET), expected_cb_target, sizeof(expected_cb_target)) != 0) {
        write_log("abort: bytes at PostFX CB target do not match build 1.0.2.1");
        return false;
    }
    if (memcmp((const void*)(uintptr_t)(base + RVA_PACK_GRAD_TARGET), expected_grad_target, sizeof(expected_grad_target)) != 0) {
        write_log("abort: bytes at PackPostFXGradient target do not match build 1.0.2.1");
        return false;
    }
    for (int i = 0; i < NUM_GRAD_CALLS; ++i) {
        if (memcmp((const void*)(uintptr_t)(base + kGradCallRvas[i]), kGradExpected[i], 5) != 0) {
            write_log("abort: bytes at PackPostFXGradient call site do not match build 1.0.2.1");
            return false;
        }
    }

    g_stub = alloc_near(base + 0x01000000ull);
    if (!g_stub) {
        write_log("abort: failed to allocate near trampoline page");
        return false;
    }

    uint8_t* stub_cb = g_stub + 0x00;
    uint8_t* stub_grad = g_stub + 0x20;
    write_trampoline(stub_cb, (uint64_t)(uintptr_t)&hook_set_postfx_cb);
    write_trampoline(stub_grad, (uint64_t)(uintptr_t)&hook_pack_gradient);
    FlushInstructionCache(GetCurrentProcess(), g_stub, 0x40);

    int64_t rel_cb = (int64_t)(uint64_t)(uintptr_t)stub_cb - (int64_t)(base + RVA_SET_POSTFX_CB_CALL + 5ull);
    if (rel_cb < INT32_MIN || rel_cb > INT32_MAX) {
        write_log("abort: CB trampoline out of rel32 range");
        return false;
    }

    int32_t rel_grad[NUM_GRAD_CALLS];
    for (int i = 0; i < NUM_GRAD_CALLS; ++i) {
        int64_t r = (int64_t)(uint64_t)(uintptr_t)stub_grad - (int64_t)(base + kGradCallRvas[i] + 5ull);
        if (r < INT32_MIN || r > INT32_MAX) {
            write_log("abort: gradient trampoline out of rel32 range");
            return false;
        }
        rel_grad[i] = (int32_t)r;
        g_orig_grad_rel[i] = (int32_t)rd_u32(base + kGradCallRvas[i] + 1ull);
    }

    g_base = base;
    g_orig_set_cb = (SetCbFn)(uintptr_t)(base + RVA_SET_CB_TARGET);
    g_orig_pack_grad = (PackGradFn)(uintptr_t)(base + RVA_PACK_GRAD_TARGET);
    g_orig_cb_rel = (int32_t)rd_u32(base + RVA_SET_POSTFX_CB_CALL + 1ull);

    if (!write_rel32(base + RVA_SET_POSTFX_CB_CALL, (int32_t)rel_cb)) {
        write_log("abort: VirtualProtect failed on PostFX CB call site");
        return false;
    }
    g_patched_cb = true;

    for (int i = 0; i < NUM_GRAD_CALLS; ++i) {
        if (!write_rel32(base + kGradCallRvas[i], rel_grad[i])) {
            write_log("abort: VirtualProtect failed on PackPostFXGradient call site");
            return false;
        }
        g_patched_grad[i] = true;
    }

    write_log("hooks installed: vignette & dark screen edges OFF (always active)");
    return true;
}

static DWORD WINAPI worker_thread(LPVOID param) {
    (void)param;
    write_log("NoVignette loaded; waiting for GTA VI 1.0.2.1 image...");

    uint64_t base = 0;
    for (int i = 0; i < 1200 && InterlockedCompareExchange(&g_stop_thread, 0, 0) == 0; ++i) {
        base = find_game_base();
        if (base != 0) break;
        Sleep(100);
    }

    if (!base) {
        write_log("timed out waiting for GTA VI 1.0.2.1 image");
        return 0;
    }

    if (!install_hooks(base)) {
        return 0;
    }

    return 0;
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = hinst;
        DisableThreadLibraryCalls(hinst);
        if (InterlockedCompareExchange(&g_started, 1, 0) == 0) {
            HANDLE t = CreateThread(NULL, 0, worker_thread, NULL, 0, NULL);
            if (t) CloseHandle(t);
        }
    } else if (reason == DLL_PROCESS_DETACH) {
        InterlockedExchange(&g_stop_thread, 1);
        if (g_base != 0) {
            if (g_patched_cb) {
                write_rel32(g_base + RVA_SET_POSTFX_CB_CALL, g_orig_cb_rel);
                g_patched_cb = false;
            }
            for (int i = 0; i < NUM_GRAD_CALLS; ++i) {
                if (g_patched_grad[i]) {
                    write_rel32(g_base + kGradCallRvas[i], g_orig_grad_rel[i]);
                    g_patched_grad[i] = false;
                }
            }
        }
    }
    return TRUE;
}
