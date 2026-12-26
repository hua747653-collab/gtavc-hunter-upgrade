#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

constexpr int16_t MI_HUNTER = 155;
constexpr uint32_t WEAPONTYPE_MINIGUN = 0x21;
constexpr uint32_t WEAPONTYPE_HELICANNON = 0x23;

constexpr uint8_t STATUS_WRECKED = 5;
constexpr int32_t PEDSTATE_DIE = 0x36;
constexpr int32_t PEDSTATE_DEAD = 0x37;

constexpr uintptr_t ADDR_HUNTER_FIRE_INTERVAL = 0x5981FE;  // 83 C0 3C (add eax, 0x3c)
constexpr uintptr_t ADDR_HUNTER_WEAPON_TYPE = 0x598219;    // 6A 23 (push 0x23)
constexpr uintptr_t ADDR_HUNTER_FIRE_CALL = 0x5982B6;      // E8 85 8E 03 00 (call 0x5D1140)
constexpr uintptr_t ADDR_FIRE_INSTANT_HIT = 0x5D1140;      // __thiscall bool CWeapon::FireInstantHit(CEntity*, CVector*)

constexpr uintptr_t ADDR_HELI_AUTOAIM_CALL = 0x5D1B17;     // E8 E4 88 FF FF (call 0x5CA400)
constexpr uintptr_t ADDR_DO_DRIVEBY_AUTOAIM = 0x5CA400;    // __cdecl void CWeapon::DoDriveByAutoAiming(CPed*, CVehicle*, CVector*, CVector*)

constexpr uintptr_t ADDR_HUNTER_SPREAD_FLD = 0x5D1B66;     // D9 05 00 D4 69 00 (fld dword ptr [0x69D400])

constexpr uintptr_t ADDR_GET_WEAPON_INFO = 0x5D5710;       // __cdecl CWeaponInfo* CWeaponInfo::GetWeaponInfo(uint32_t)
constexpr uintptr_t ADDR_FIND_OBJECTS_IN_RANGE = 0x4D6B90; // __cdecl CWorld::FindObjectsInRange
constexpr uintptr_t ADDR_PROCESS_LINE_OF_SIGHT = 0x4D92D0; // __cdecl CWorld::ProcessLineOfSight
constexpr uintptr_t ADDR_WORLD_IGNORE_ENTITY = 0x9B6E58;   // CEntity* CWorld::pIgnoreEntity

struct CVector {
    float x;
    float y;
    float z;
};

struct Config {
    bool useMinigun = true;
    int32_t damage = 200;
    float range = 120.0f;
    int32_t fireIntervalMs = 25;

    bool autoAimEnabled = true;
    float spread = 0.01f;
    float maxAngleDeg = 30.0f;
    bool lockVehicles = true;
    bool lockPeds = true;
    bool checkLineOfSight = true;
};

Config g_cfg{};
float g_hunterSpread = 0.01f;
float g_maxTanAngle = 0.57735027f;
char g_logPath[MAX_PATH] = {};
char g_iniPath[MAX_PATH] = {};
bool g_installed = false;

using GetWeaponInfoFn = uint8_t*(__cdecl*)(uint32_t weaponType);
using FindObjectsInRangeFn = void(__cdecl*)(
    const CVector* coors, float radius, bool b2D,
    int16_t* outCount, int16_t maxCount, void** outList,
    bool bBuildings, bool bVehicles, bool bPeds, bool bObjects, bool bDummies);
using ProcessLineOfSightFn = bool(__cdecl*)(
    const CVector* origin, const CVector* target,
    void* outColPoint, void** outEntity,
    bool buildings, bool vehicles, bool peds, bool objects, bool dummies,
    bool doSeeThroughCheck, bool doCameraIgnoreCheck, bool doShootThroughCheck);
using DoDriveByAutoAimFn = void(__cdecl*)(void* driver, void* vehicle, CVector* source, CVector* target);
using FireInstantHitFn = bool(__thiscall*)(void* self, void* shooter, CVector* source);

inline CVector VecSub(const CVector& a, const CVector& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

inline CVector VecAdd(const CVector& a, const CVector& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

inline CVector VecScale(const CVector& v, float s) {
    return {v.x * s, v.y * s, v.z * s};
}

inline float VecDot(const CVector& a, const CVector& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline float VecLen(const CVector& v) {
    return std::sqrt(VecDot(v, v));
}

void LogLine(const char* fmt, ...) {
    if (g_logPath[0] == '\0') {
        return;
    }
    FILE* f = std::fopen(g_logPath, "a");
    if (!f) {
        return;
    }
    SYSTEMTIME st{};
    GetLocalTime(&st);
    std::fprintf(f, "[%02u:%02u:%02u.%03u] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    va_list args;
    va_start(args, fmt);
    std::vfprintf(f, fmt, args);
    va_end(args);
    std::fputc('\n', f);
    std::fclose(f);
}

bool InitPaths(HMODULE hModule) {
    char modulePath[MAX_PATH] = {};
    DWORD len = GetModuleFileNameA(hModule, modulePath, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return false;
    }
    char* slash = std::strrchr(modulePath, '\\');
    if (!slash) {
        return false;
    }
    *slash = '\0';
    std::snprintf(g_iniPath, sizeof(g_iniPath), "%s\\HunterUpgrade.ini", modulePath);
    std::snprintf(g_logPath, sizeof(g_logPath), "%s\\HunterUpgrade.log", modulePath);

    FILE* f = std::fopen(g_logPath, "w");
    if (f) {
        std::fclose(f);
    }
    return true;
}

float ReadIniFloat(const char* section, const char* key, float defaultVal) {
    char defBuf[64];
    char outBuf[64];
    std::snprintf(defBuf, sizeof(defBuf), "%.6f", static_cast<double>(defaultVal));
    GetPrivateProfileStringA(section, key, defBuf, outBuf, sizeof(outBuf), g_iniPath);
    char* endPtr = nullptr;
    float v = std::strtof(outBuf, &endPtr);
    if (endPtr == outBuf || !std::isfinite(v)) {
        return defaultVal;
    }
    return v;
}

void LoadConfig() {
    g_cfg.useMinigun = GetPrivateProfileIntA("Weapon", "UseMinigun", 1, g_iniPath) != 0;
    g_cfg.damage = std::clamp(static_cast<int32_t>(GetPrivateProfileIntA("Weapon", "Damage", 200, g_iniPath)), 1, 5000);
    g_cfg.range = std::clamp(ReadIniFloat("Weapon", "Range", 120.0f), 20.0f, 300.0f);
    g_cfg.fireIntervalMs = std::clamp(static_cast<int32_t>(GetPrivateProfileIntA("Weapon", "FireIntervalMs", 25, g_iniPath)), 1, 127);

    g_cfg.autoAimEnabled = GetPrivateProfileIntA("AutoAim", "Enabled", 1, g_iniPath) != 0;
    g_cfg.spread = std::clamp(ReadIniFloat("AutoAim", "Spread", 0.01f), 0.0f, 1.0f);
    g_cfg.maxAngleDeg = std::clamp(ReadIniFloat("AutoAim", "MaxAngleDeg", 30.0f), 1.0f, 80.0f);
    g_cfg.lockVehicles = GetPrivateProfileIntA("AutoAim", "LockVehicles", 1, g_iniPath) != 0;
    g_cfg.lockPeds = GetPrivateProfileIntA("AutoAim", "LockPeds", 1, g_iniPath) != 0;
    g_cfg.checkLineOfSight = GetPrivateProfileIntA("AutoAim", "CheckLineOfSight", 1, g_iniPath) != 0;

    g_hunterSpread = g_cfg.spread;
    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    g_maxTanAngle = std::tan(g_cfg.maxAngleDeg * kDegToRad);

    LogLine(
        "Config loaded from %s | UseMinigun=%d Damage=%d Range=%.1f FireIntervalMs=%d | "
        "AutoAim=%d Spread=%.4f MaxAngleDeg=%.1f LockVehicles=%d LockPeds=%d CheckLOS=%d",
        g_iniPath,
        g_cfg.useMinigun ? 1 : 0,
        g_cfg.damage,
        static_cast<double>(g_cfg.range),
        g_cfg.fireIntervalMs,
        g_cfg.autoAimEnabled ? 1 : 0,
        static_cast<double>(g_cfg.spread),
        static_cast<double>(g_cfg.maxAngleDeg),
        g_cfg.lockVehicles ? 1 : 0,
        g_cfg.lockPeds ? 1 : 0,
        g_cfg.checkLineOfSight ? 1 : 0);
}

bool CheckBytes(uintptr_t addr, const uint8_t* expected, size_t len, const char* label) {
    const auto* actual = reinterpret_cast<const uint8_t*>(addr);
    if (std::memcmp(actual, expected, len) == 0) {
        return true;
    }
    char expStr[64] = {};
    char actStr[64] = {};
    size_t epos = 0;
    size_t apos = 0;
    for (size_t i = 0; i < len && epos + 4 < sizeof(expStr) && apos + 4 < sizeof(actStr); ++i) {
        epos += static_cast<size_t>(std::snprintf(expStr + epos, sizeof(expStr) - epos, "%02X ", expected[i]));
        apos += static_cast<size_t>(std::snprintf(actStr + apos, sizeof(actStr) - apos, "%02X ", actual[i]));
    }
    LogLine("Signature mismatch at %s (0x%08X): expected [%s], actual [%s]",
            label, static_cast<unsigned int>(addr), expStr, actStr);
    return false;
}

bool PatchMemory(uintptr_t addr, const void* data, size_t len) {
    DWORD oldProtect = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(addr), len, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        LogLine("VirtualProtect failed at 0x%08X (err=%lu)",
                static_cast<unsigned int>(addr), static_cast<unsigned long>(GetLastError()));
        return false;
    }
    std::memcpy(reinterpret_cast<void*>(addr), data, len);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<const void*>(addr), len);
    DWORD dummy = 0;
    VirtualProtect(reinterpret_cast<void*>(addr), len, oldProtect, &dummy);
    return true;
}

bool PatchRelCall(uintptr_t callSite, const void* targetFn) {
    const int32_t rel = static_cast<int32_t>(
        reinterpret_cast<uintptr_t>(targetFn) - (callSite + 5));
    uint8_t patch[5];
    patch[0] = 0xE8;
    std::memcpy(patch + 1, &rel, sizeof(rel));
    return PatchMemory(callSite, patch, sizeof(patch));
}

bool __fastcall HunterFireInstantHitHook(void* self, void* /*edx*/, void* shooter, CVector* source) {
    auto getWeaponInfo = reinterpret_cast<GetWeaponInfoFn>(ADDR_GET_WEAPON_INFO);
    auto origFireInstantHit = reinterpret_cast<FireInstantHitFn>(ADDR_FIRE_INSTANT_HIT);

    const uint32_t weaponType = *reinterpret_cast<uint32_t*>(self);
    uint8_t* info = getWeaponInfo(weaponType);

    float origRange = 0.0f;
    int32_t origDamage = 0;
    const bool validWeapon = info && (weaponType == WEAPONTYPE_MINIGUN || weaponType == WEAPONTYPE_HELICANNON);

    if (validWeapon) {
        origRange = *reinterpret_cast<float*>(info + 0x04);
        origDamage = *reinterpret_cast<int32_t*>(info + 0x14);
        *reinterpret_cast<float*>(info + 0x04) = g_cfg.range;
        *reinterpret_cast<int32_t*>(info + 0x14) = g_cfg.damage;
    }

    const bool result = origFireInstantHit(self, shooter, source);

    if (validWeapon) {
        *reinterpret_cast<float*>(info + 0x04) = origRange;
        *reinterpret_cast<int32_t*>(info + 0x14) = origDamage;
    }
    return result;
}

struct Candidate {
    CVector aimPoint;
    float score;
};

void CollectCandidates(
    void* driver,
    void* vehicle,
    const CVector& source,
    const CVector& dir,
    float rayLen,
    bool isVehicle,
    Candidate* outList,
    int& outCount,
    int maxOut) {
    constexpr int16_t kQueryMax = 64;
    void* entities[kQueryMax] = {};
    int16_t count = 0;

    auto findObjects = reinterpret_cast<FindObjectsInRangeFn>(ADDR_FIND_OBJECTS_IN_RANGE);
    findObjects(&source, rayLen, true, &count, kQueryMax, entities,
                false, isVehicle, !isVehicle, false, false);

    if (count > kQueryMax) {
        count = kQueryMax;
    }

    for (int16_t i = 0; i < count && outCount < maxOut; ++i) {
        void* ent = entities[i];
        if (!ent || ent == vehicle || ent == driver) {
            continue;
        }
        auto* bytes = static_cast<uint8_t*>(ent);

        if (isVehicle) {
            const uint8_t status = static_cast<uint8_t>(bytes[0x50] >> 3);
            if (status == STATUS_WRECKED) {
                continue;
            }
        } else {
            const int32_t pedState = *reinterpret_cast<int32_t*>(bytes + 0x244);
            if (pedState == PEDSTATE_DIE || pedState == PEDSTATE_DEAD) {
                continue;
            }
            void* attachedTo = *reinterpret_cast<void**>(bytes + 0x5A0);
            if (attachedTo == vehicle) {
                continue;
            }
        }

        const CVector pos = *reinterpret_cast<CVector*>(bytes + 0x34);
        const CVector aimPoint = {pos.x, pos.y, pos.z + 0.35f};

        const CVector toEnt = VecSub(aimPoint, source);
        const float proj = VecDot(toEnt, dir);
        if (proj <= 2.0f) {
            continue;
        }
        const float dist = VecLen(toEnt);
        if (dist <= 2.0f || dist > rayLen) {
            continue;
        }

        const CVector perp = VecSub(toEnt, VecScale(dir, proj));
        const float lineDist = VecLen(perp);
        const float denom = dist > 5.0f ? dist : 5.0f;
        const float tanAngle = lineDist / denom;
        if (tanAngle >= g_maxTanAngle) {
            continue;
        }

        const float score = isVehicle ? (tanAngle * 0.85f) : tanAngle;
        outList[outCount++] = {aimPoint, score};
    }
}

bool HasClearLineOfSight(void* ignoreVehicle, const CVector& from, const CVector& to) {
    auto processLOS = reinterpret_cast<ProcessLineOfSightFn>(ADDR_PROCESS_LINE_OF_SIGHT);
    auto** ignorePtr = reinterpret_cast<void**>(ADDR_WORLD_IGNORE_ENTITY);
    void* prevIgnore = *ignorePtr;
    *ignorePtr = ignoreVehicle;

    uint8_t colPoint[64] = {};
    void* hitEntity = nullptr;
    const bool blocked = processLOS(
        &from, &to, colPoint, &hitEntity,
        true, false, false, true, false,
        true, false, true);

    *ignorePtr = prevIgnore;
    return !blocked;
}

void __cdecl HunterSmartAutoAim(void* driver, void* vehicle, CVector* source, CVector* target) {
    auto origAutoAim = reinterpret_cast<DoDriveByAutoAimFn>(ADDR_DO_DRIVEBY_AUTOAIM);

    if (!vehicle || !source || !target || !g_cfg.autoAimEnabled) {
        origAutoAim(driver, vehicle, source, target);
        return;
    }

    const int16_t modelIndex = *reinterpret_cast<int16_t*>(static_cast<uint8_t*>(vehicle) + 0x5C);
    if (modelIndex != MI_HUNTER) {
        origAutoAim(driver, vehicle, source, target);
        return;
    }

    const CVector delta = VecSub(*target, *source);
    const float rayLen = VecLen(delta);
    if (rayLen < 1.0f) {
        return;
    }
    const CVector dir = VecScale(delta, 1.0f / rayLen);

    constexpr int kMaxCandidates = 128;
    Candidate candidates[kMaxCandidates];
    int candidateCount = 0;

    if (g_cfg.lockVehicles) {
        CollectCandidates(driver, vehicle, *source, dir, rayLen, true,
                          candidates, candidateCount, kMaxCandidates);
    }
    if (g_cfg.lockPeds) {
        CollectCandidates(driver, vehicle, *source, dir, rayLen, false,
                          candidates, candidateCount, kMaxCandidates);
    }

    if (candidateCount == 0) {
        return;
    }

    std::sort(candidates, candidates + candidateCount,
              [](const Candidate& a, const Candidate& b) { return a.score < b.score; });

    for (int i = 0; i < candidateCount; ++i) {
        const CVector& aimPt = candidates[i].aimPoint;
        if (g_cfg.checkLineOfSight && !HasClearLineOfSight(vehicle, *source, aimPt)) {
            continue;
        }
        const CVector toBest = VecSub(aimPt, *source);
        const float dist = VecLen(toBest);
        if (dist > 0.01f) {
            *target = VecAdd(*source, VecScale(toBest, rayLen / dist));
        }
        return;
    }
}

bool InstallPatches() {
    static const uint8_t kSigInterval[3] = {0x83, 0xC0, 0x3C};
    static const uint8_t kSigWeaponType[2] = {0x6A, 0x23};
    static const uint8_t kSigFireCall[5] = {0xE8, 0x85, 0x8E, 0x03, 0x00};
    static const uint8_t kSigAutoAimCall[5] = {0xE8, 0xE4, 0x88, 0xFF, 0xFF};
    static const uint8_t kSigSpreadFld[6] = {0xD9, 0x05, 0x00, 0xD4, 0x69, 0x00};

    const bool ok =
        CheckBytes(ADDR_HUNTER_FIRE_INTERVAL, kSigInterval, sizeof(kSigInterval), "FireInterval") &&
        CheckBytes(ADDR_HUNTER_WEAPON_TYPE, kSigWeaponType, sizeof(kSigWeaponType), "WeaponType") &&
        CheckBytes(ADDR_HUNTER_FIRE_CALL, kSigFireCall, sizeof(kSigFireCall), "FireInstantHitCall") &&
        CheckBytes(ADDR_HELI_AUTOAIM_CALL, kSigAutoAimCall, sizeof(kSigAutoAimCall), "AutoAimCall") &&
        CheckBytes(ADDR_HUNTER_SPREAD_FLD, kSigSpreadFld, sizeof(kSigSpreadFld), "HunterSpreadFld");

    if (!ok) {
        LogLine("Aborting patch install because one or more signatures failed (is this gta-vc.exe 1.0 US?).");
        return false;
    }

    const uint8_t intervalByte = static_cast<uint8_t>(g_cfg.fireIntervalMs);
    if (!PatchMemory(ADDR_HUNTER_FIRE_INTERVAL + 2, &intervalByte, 1)) {
        return false;
    }

    if (g_cfg.useMinigun) {
        const uint8_t minigunId = static_cast<uint8_t>(WEAPONTYPE_MINIGUN);
        if (!PatchMemory(ADDR_HUNTER_WEAPON_TYPE + 1, &minigunId, 1)) {
            return false;
        }
    }

    if (!PatchRelCall(ADDR_HUNTER_FIRE_CALL, reinterpret_cast<const void*>(&HunterFireInstantHitHook))) {
        return false;
    }

    if (g_cfg.autoAimEnabled) {
        if (!PatchRelCall(ADDR_HELI_AUTOAIM_CALL, reinterpret_cast<const void*>(&HunterSmartAutoAim))) {
            return false;
        }
        const uint32_t spreadPtr = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_hunterSpread));
        if (!PatchMemory(ADDR_HUNTER_SPREAD_FLD + 2, &spreadPtr, sizeof(spreadPtr))) {
            return false;
        }
    }

    LogLine("All patches installed successfully.");
    return true;
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID /*lpvReserved*/) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinstDLL);
        if (!g_installed) {
            InitPaths(hinstDLL);
            LogLine("HunterUpgrade.asi attached.");
            LoadConfig();
            g_installed = InstallPatches();
        }
    }
    return TRUE;
}
