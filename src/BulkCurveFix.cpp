// BulkCurveFix - Dual-mode Kenshi x64 plugin (Standalone Ogre3D + RE_Kenshi)
// Remaps AppearanceHuman::bulk (+0x1a0) with a C1-smooth rational saturation
// curve (legacy tanh still selectable via CurveMode=0) so characters stay
// naturally proportioned even at Strength 99,999 instead of bloating into blobs.
//
// Zero C++ runtime dependencies: pure Win32 + C runtime headers only.
// Never modifies kenshi_x64.exe on disk; patches only in memory via AOB scan.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

// ---------------------------------------------------------------------------
// Configuration
// ---------------------------------------------------------------------------
struct Config {
    int   enabled;
    int   curveMode;       // 1 = C1-smooth rational saturation (default), 0 = legacy tanh
    float kneeBulk;
    float maxBulk;
    float curveSoftness;   // used when CurveMode = 1
    float over100Span;     // used when CurveMode = 0
    float minBulk;
    float baseScale;
    float femaleBulkScale;
    float muscleMax;
    float femaleMuscleMax;
    int   enableLogging;
};

static Config g_cfg = {
    /* enabled         */ 1,
    /* curveMode       */ 1,
    /* kneeBulk        */ 0.50f,
    /* maxBulk         */ 0.92f,
    /* curveSoftness   */ 1.20f,
    /* over100Span     */ 3.00f,
    /* minBulk         */ -0.35f,
    /* baseScale       */ 1.00f,
    /* femaleBulkScale */ 1.00f,
    /* muscleMax       */ 1.00f,
    /* femaleMuscleMax */ 1.00f,
    /* enableLogging   */ 1
};

// ---------------------------------------------------------------------------
// Globals
// ---------------------------------------------------------------------------
static HMODULE  g_hModule     = NULL;
static volatile LONG g_initState = 0;   // 0=uninit, 1=initializing, 2=ready, 3=stopped
static volatile LONG g_sampleCount = 0;
static CRITICAL_SECTION g_logLock;
static int      g_logLockReady = 0;
static FILE*    g_logFile      = NULL;

typedef void (__fastcall *CalcStatsAppearanceFn)(void* self);
static uint8_t* g_targetAddr       = NULL;
static uint8_t  g_origBytes[14]    = {0};
static uint8_t* g_trampoline       = NULL;
static CalcStatsAppearanceFn g_origFn = NULL;
static int      g_hookInstalled    = 0;

// Verified AOB for AppearanceHuman::calculateStatsAppearance (1.0.68 / 1.0.65)
// 40 53 48 83 EC 60 48 83 B9 D8 00 00 00 00 48 8B D9 0F 84 ?? ?? ?? ?? 48 8B 81 F0 00 00 00
static const uint8_t kAobBytes[30] = {
    0x40, 0x53,
    0x48, 0x83, 0xEC, 0x60,
    0x48, 0x83, 0xB9, 0xD8, 0x00, 0x00, 0x00, 0x00,
    0x48, 0x8B, 0xD9,
    0x0F, 0x84, 0x00, 0x00, 0x00, 0x00,
    0x48, 0x8B, 0x81, 0xF0, 0x00, 0x00, 0x00
};
static const char kAobMask[31] = "xxxxxxxxxxxxxxxxxxx????xxxxxxx";

// ---------------------------------------------------------------------------
// Path & Logging Helpers
// ---------------------------------------------------------------------------
static void GetDirOfModule(HMODULE mod, char* outBuf, size_t outCap) {
    char path[MAX_PATH] = {0};
    DWORD len = GetModuleFileNameA(mod, path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        outBuf[0] = '\0';
        return;
    }
    char* lastSlash = strrchr(path, '\\');
    char* lastFwd   = strrchr(path, '/');
    if (lastFwd > lastSlash) lastSlash = lastFwd;
    if (lastSlash) *lastSlash = '\0';
    strncpy(outBuf, path, outCap - 1);
    outBuf[outCap - 1] = '\0';
}

static void OpenLogFile(const char* exeDir) {
    if (!g_cfg.enableLogging) return;
    char logPath[MAX_PATH * 2];
    if (exeDir[0]) {
        snprintf(logPath, sizeof(logPath), "%s\\BulkCurveFix.log", exeDir);
    } else {
        snprintf(logPath, sizeof(logPath), "BulkCurveFix.log");
    }
    g_logFile = fopen(logPath, "w");
}

static void LogMsg(const char* fmt, ...) {
    if (!g_cfg.enableLogging || !g_logFile) return;
    if (g_logLockReady) EnterCriticalSection(&g_logLock);
    SYSTEMTIME st;
    GetLocalTime(&st);
    fprintf(g_logFile, "[%02d:%02d:%02d.%03d] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_logFile, fmt, ap);
    va_end(ap);
    fprintf(g_logFile, "\n");
    fflush(g_logFile);
    if (g_logLockReady) LeaveCriticalSection(&g_logLock);
}

// ---------------------------------------------------------------------------
// INI Loader
// ---------------------------------------------------------------------------
static int FileExistsA(const char* path) {
    DWORD attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES) && ((attr & FILE_ATTRIBUTE_DIRECTORY) == 0);
}

static float ReadIniFloat(const char* iniPath, const char* key, float defVal, float minVal, float maxVal) {
    char defBuf[64];
    char buf[64];
    snprintf(defBuf, sizeof(defBuf), "%.6f", defVal);
    GetPrivateProfileStringA("BulkCurveFix", key, defBuf, buf, (DWORD)sizeof(buf), iniPath);
    char* endPtr = NULL;
    float v = strtof(buf, &endPtr);
    if (endPtr == buf || !isfinite(v)) return defVal;
    if (v < minVal) v = minVal;
    if (v > maxVal) v = maxVal;
    return v;
}

static int ReadIniInt(const char* iniPath, const char* key, int defVal) {
    return (int)GetPrivateProfileIntA("BulkCurveFix", key, defVal, iniPath);
}

static void LoadConfig(char* outIniPath, size_t outCap) {
    char dllDir[MAX_PATH] = {0};
    char exeDir[MAX_PATH] = {0};
    GetDirOfModule(g_hModule, dllDir, sizeof(dllDir));
    GetDirOfModule(NULL, exeDir, sizeof(exeDir));

    char cand[3][MAX_PATH * 2];
    snprintf(cand[0], sizeof(cand[0]), "%s\\BulkCurveFix.ini", dllDir);
    snprintf(cand[1], sizeof(cand[1]), "%s\\BulkCurveFix.ini", exeDir);
    snprintf(cand[2], sizeof(cand[2]), "%s\\mods\\BulkCurveFix\\BulkCurveFix.ini", exeDir);

    const char* chosen = NULL;
    for (int i = 0; i < 3; ++i) {
        if (cand[i][0] && FileExistsA(cand[i])) {
            chosen = cand[i];
            break;
        }
    }

    if (!chosen) {
        strncpy(outIniPath, "(defaults - no INI found)", outCap - 1);
        outIniPath[outCap - 1] = '\0';
        return;
    }

    strncpy(outIniPath, chosen, outCap - 1);
    outIniPath[outCap - 1] = '\0';

    g_cfg.enabled         = ReadIniInt(chosen, "Enabled", 1) ? 1 : 0;
    g_cfg.curveMode       = ReadIniInt(chosen, "CurveMode", 1) ? 1 : 0;
    g_cfg.kneeBulk        = ReadIniFloat(chosen, "KneeBulk", 0.50f, 0.0f, 10.0f);
    g_cfg.maxBulk         = ReadIniFloat(chosen, "MaxBulk", 0.92f, 0.0f, 10.0f);
    g_cfg.curveSoftness   = ReadIniFloat(chosen, "CurveSoftness", 1.20f, 0.10f, 50.0f);
    g_cfg.over100Span     = ReadIniFloat(chosen, "Over100Span", 3.00f, 0.10f, 50.0f);
    g_cfg.minBulk         = ReadIniFloat(chosen, "MinBulk", -0.35f, -2.0f, 1.0f);
    g_cfg.baseScale       = ReadIniFloat(chosen, "BaseScale", 1.00f, 0.10f, 5.0f);
    g_cfg.femaleBulkScale = ReadIniFloat(chosen, "FemaleBulkScale", 1.00f, 0.0f, 2.0f);
    g_cfg.muscleMax       = ReadIniFloat(chosen, "MuscleMax", 1.00f, 0.0f, 1.0f);
    g_cfg.femaleMuscleMax = ReadIniFloat(chosen, "FemaleMuscleMax", 1.00f, 0.0f, 1.0f);
    g_cfg.enableLogging   = ReadIniInt(chosen, "EnableLogging", 1) ? 1 : 0;
}

// ---------------------------------------------------------------------------
// Curve Remapping Function
// ---------------------------------------------------------------------------
static float RemapBulk(float rawBulk, int isFemale, const Config* cfg) {
    if (!isfinite(rawBulk)) return 0.0f;

    float mapped;
    if (rawBulk <= cfg->kneeBulk) {
        mapped = rawBulk * cfg->baseScale;
    } else {
        float baseKnee = cfg->kneeBulk * cfg->baseScale;
        float headroom = cfg->maxBulk - baseKnee;
        float delta = rawBulk - cfg->kneeBulk;
        if (headroom <= 0.0f) {
            mapped = baseKnee;
        } else if (cfg->curveMode == 1) {
            // Smooth rational saturation: gentle long tail all the way to Str 99,999
            float denom = delta + (headroom / cfg->baseScale) * cfg->curveSoftness;
            mapped = baseKnee + headroom * (delta / denom);
        } else {
            // Legacy tanh curve
            mapped = baseKnee + headroom * tanhf(delta / cfg->over100Span);
        }
    }

    // Only scale positive bulk for females so negative skinny values aren't distorted
    if (isFemale && mapped > 0.0f) {
        mapped *= cfg->femaleBulkScale;
    }

    if (mapped < cfg->minBulk) mapped = cfg->minBulk;
    return mapped;
}

// ---------------------------------------------------------------------------
// Detour Hook
// ---------------------------------------------------------------------------
static void __fastcall Hook_CalculateStatsAppearance(void* self) {
    g_origFn(self);

    if (!self || !g_cfg.enabled) return;

    uint8_t* base = (uint8_t*)self;
    // Early-return guard mirrors vanilla (+0xd8 = Ogre::Entity*)
    void* entity = *(void**)(base + 0xD8);
    if (!entity) return;

    float* pBulk   = (float*)(base + 0x1A0);
    float* pMuscle = (float*)(base + 0x1A4);
    int isFemale   = (base[0x140] != 0) ? 1 : 0;

    float rawBulk = *pBulk;
    float newBulk = RemapBulk(rawBulk, isFemale, &g_cfg);
    *pBulk = newBulk;

    float maxMuscle = isFemale ? g_cfg.femaleMuscleMax : g_cfg.muscleMax;
    if (isfinite(*pMuscle)) {
        if (*pMuscle < 0.0f) *pMuscle = 0.0f;
        if (*pMuscle > maxMuscle) *pMuscle = maxMuscle;
    } else {
        *pMuscle = 0.0f;
    }

    if (g_cfg.enableLogging && rawBulk > g_cfg.kneeBulk) {
        LONG n = InterlockedIncrement(&g_sampleCount);
        if (n <= 20) {
            LogMsg("[Sample %ld] isFemale=%d rawBulk=%.4f -> newBulk=%.4f (muscle=%.3f)",
                   n, isFemale, rawBulk, newBulk, *pMuscle);
        }
    }
}

// ---------------------------------------------------------------------------
// In-Memory PE Code Section AOB Scanner
// ---------------------------------------------------------------------------
static uint8_t* FindUniqueAobInMainModule(const uint8_t* pat, const char* mask, size_t patLen, int* outMatchCount) {
    *outMatchCount = 0;
    uint8_t* modBase = (uint8_t*)GetModuleHandleW(NULL);
    if (!modBase) return NULL;

    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)modBase;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return NULL;

    IMAGE_NT_HEADERS64* nt = (IMAGE_NT_HEADERS64*)(modBase + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return NULL;

    IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    uint8_t* firstMatch = NULL;
    int matchCount = 0;

    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        // Only scan executable code sections (typically .text)
        if (!(sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        if (!(sec[i].Characteristics & IMAGE_SCN_CNT_CODE)) continue;

        uint8_t* start = modBase + sec[i].VirtualAddress;
        size_t size = sec[i].Misc.VirtualSize;
        if (sec[i].SizeOfRawData && sec[i].SizeOfRawData < size) {
            size = sec[i].SizeOfRawData;
        }
        if (size < patLen) continue;

        size_t limit = size - patLen;
        for (size_t off = 0; off <= limit; ++off) {
            if (mask[0] == 'x' && start[off] != pat[0]) continue;
            size_t j = 1;
            for (; j < patLen; ++j) {
                if (mask[j] == 'x' && start[off + j] != pat[j]) break;
            }
            if (j == patLen) {
                if (!firstMatch) firstMatch = start + off;
                ++matchCount;
            }
        }
    }

    *outMatchCount = matchCount;
    return (matchCount == 1) ? firstMatch : NULL;
}

// ---------------------------------------------------------------------------
// 14-Byte x64 Absolute Jump Detour Installer / Restorer
// ---------------------------------------------------------------------------
static void WriteAbsJmp14(uint8_t* dst, const void* target) {
    // jmp qword ptr [rip + 0] ; followed immediately by 8-byte absolute address
    dst[0] = 0xFF;
    dst[1] = 0x25;
    dst[2] = 0x00;
    dst[3] = 0x00;
    dst[4] = 0x00;
    dst[5] = 0x00;
    uint64_t addr = (uint64_t)(uintptr_t)target;
    memcpy(dst + 6, &addr, 8);
}

static int InstallHook(uint8_t* target) {
    // Save original 14 bytes (push rbx; sub rsp, 0x60; cmp qword ptr [rcx+0xd8], 0)
    memcpy(g_origBytes, target, 14);

    g_trampoline = (uint8_t*)VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!g_trampoline) {
        LogMsg("ERROR: VirtualAlloc for trampoline failed (err=%lu)", GetLastError());
        return 0;
    }

    memcpy(g_trampoline, g_origBytes, 14);
    WriteAbsJmp14(g_trampoline + 14, target + 14);
    FlushInstructionCache(GetCurrentProcess(), g_trampoline, 28);

    g_origFn = (CalcStatsAppearanceFn)(void*)g_trampoline;

    DWORD oldProt = 0;
    if (!VirtualProtect(target, 14, PAGE_EXECUTE_READWRITE, &oldProt)) {
        LogMsg("ERROR: VirtualProtect failed (err=%lu)", GetLastError());
        VirtualFree(g_trampoline, 0, MEM_RELEASE);
        g_trampoline = NULL;
        g_origFn = NULL;
        return 0;
    }

    WriteAbsJmp14(target, (const void*)&Hook_CalculateStatsAppearance);

    DWORD dummy = 0;
    VirtualProtect(target, 14, oldProt, &dummy);
    FlushInstructionCache(GetCurrentProcess(), target, 14);

    g_targetAddr = target;
    g_hookInstalled = 1;
    return 1;
}

static void RemoveHook(void) {
    if (!g_hookInstalled || !g_targetAddr) return;

    DWORD oldProt = 0;
    if (VirtualProtect(g_targetAddr, 14, PAGE_EXECUTE_READWRITE, &oldProt)) {
        memcpy(g_targetAddr, g_origBytes, 14);
        DWORD dummy = 0;
        VirtualProtect(g_targetAddr, 14, oldProt, &dummy);
        FlushInstructionCache(GetCurrentProcess(), g_targetAddr, 14);
    }

    g_hookInstalled = 0;
    g_targetAddr = NULL;
    g_origFn = NULL;

    if (g_trampoline) {
        VirtualFree(g_trampoline, 0, MEM_RELEASE);
        g_trampoline = NULL;
    }
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------
static void InitializePlugin(const char* entrySource) {
    if (InterlockedCompareExchange(&g_initState, 1, 0) != 0) {
        return; // Already initialized or initializing (idempotent across dual entry points)
    }

    InitializeCriticalSection(&g_logLock);
    g_logLockReady = 1;

    char exeDir[MAX_PATH] = {0};
    char iniPath[MAX_PATH * 2] = {0};
    GetDirOfModule(NULL, exeDir, sizeof(exeDir));
    LoadConfig(iniPath, sizeof(iniPath));
    OpenLogFile(exeDir);

    LogMsg("BulkCurveFix v1.1 loaded via %s", entrySource);
    LogMsg("Config source: %s", iniPath);
    LogMsg("Params: Enabled=%d CurveMode=%d KneeBulk=%.3f MaxBulk=%.3f CurveSoftness=%.3f Over100Span=%.3f MinBulk=%.3f BaseScale=%.3f FemaleBulkScale=%.3f MuscleMax=%.3f FemaleMuscleMax=%.3f",
           g_cfg.enabled, g_cfg.curveMode, g_cfg.kneeBulk, g_cfg.maxBulk,
           g_cfg.curveSoftness, g_cfg.over100Span,
           g_cfg.minBulk, g_cfg.baseScale, g_cfg.femaleBulkScale,
           g_cfg.muscleMax, g_cfg.femaleMuscleMax);

    if (!g_cfg.enabled) {
        LogMsg("Disabled by configuration; no hook installed.");
        InterlockedExchange(&g_initState, 2);
        return;
    }

    int matches = 0;
    uint8_t* target = FindUniqueAobInMainModule(kAobBytes, kAobMask, sizeof(kAobBytes), &matches);
    if (!target) {
        LogMsg("ERROR: AOB scan found %d matches (expected exactly 1). Aborting safely without patching.", matches);
        InterlockedExchange(&g_initState, 2);
        return;
    }

    uint8_t* modBase = (uint8_t*)GetModuleHandleW(NULL);
    LogMsg("AOB matched uniquely at 0x%p (RVA=0x%llX)", target, (unsigned long long)(target - modBase));

    if (InstallHook(target)) {
        LogMsg("Hook installed successfully (trampoline=0x%p).", g_trampoline);
    }

    InterlockedExchange(&g_initState, 2);
}

static void ShutdownPlugin(void) {
    LONG state = InterlockedExchange(&g_initState, 3);
    if (state != 2) return;

    RemoveHook();
    LogMsg("BulkCurveFix unloaded cleanly (hook removed, total over-100 samples=%ld).", g_sampleCount);

    if (g_logFile) {
        fclose(g_logFile);
        g_logFile = NULL;
    }
    if (g_logLockReady) {
        DeleteCriticalSection(&g_logLock);
        g_logLockReady = 0;
    }
}

// ---------------------------------------------------------------------------
// Exported Entry Points (Dual-Mode)
// ---------------------------------------------------------------------------
// 1. Standalone Ogre3D plugin interface (Plugins_x64.cfg)
extern "C" __declspec(dllexport) void dllStartPlugin(void) {
    InitializePlugin("Ogre:dllStartPlugin");
}

extern "C" __declspec(dllexport) void dllStopPlugin(void) {
    ShutdownPlugin();
}

// 2. RE_Kenshi Steam Workshop plugin interface (exported as ?startPlugin@@YAXXZ via exports.def)
extern "C" void re_kenshi_start_plugin(void) {
    InitializePlugin("RE_Kenshi:startPlugin");
}

// ---------------------------------------------------------------------------
// DllMain (minimal: save HMODULE only, never hook inside DllMain)
// ---------------------------------------------------------------------------
BOOL WINAPI DllMain(HINSTANCE hInst, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        g_hModule = hInst;
        DisableThreadLibraryCalls(hInst);
    }
    return TRUE;
}
