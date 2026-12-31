
// ================================================================================
// Все обновления тут:
// Бот: https://t.me/imguisource_bot
// Канал: https://t.me/ImGui_Source_FIXNEY (ImGui Source)
// Второй: https://t.me/il2cpp_src (shit src 🧨)
// ================================================================================

// IL2CPP hooks + main-thread tick (cheat logic) for Chicken Gun 6.0.31.
#include "hooks.hpp"
#include "il2cpp.hpp"
#include "log.hpp"
#include "state.hpp"
#include "features.hpp"

#include <dobby.h>
#include <pthread.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>

using namespace cg;

// g_il2cpp_ready is defined in entry.cpp (declared in features.hpp).

// ---- Globals shared with render thread ----
ModConfig g_cfg;
PendingActions g_pending;
char g_weapon_names[MAX_WEAPONS][WEAPON_NAME_LEN];
void* g_weapon_objs[MAX_WEAPONS];
void* g_weapon_ids[MAX_WEAPONS];
int g_weapon_count = 0;

EspSnapshot g_esp[2];
std::atomic<int> g_esp_idx{0};

pthread_mutex_t g_ui_mtx = PTHREAD_MUTEX_INITIALIZER;
UiState g_ui = {};

// ---- Original function trampolines (Dobby) ----
static void (*orig_gic_update)(void*) = nullptr;
static void (*orig_create_bullet)(void*, int) = nullptr;
static void (*orig_reload)(void*) = nullptr;
static void (*orig_apply_damage)(void*, float, int) = nullptr;
static void (*orig_damage_rpc)(void*, float, int) = nullptr;
static void (*orig_update_hp_r)(void*, int16_t, int16_t, int) = nullptr;
static void (*orig_dr_damage)(void*, float, int) = nullptr;

// ---- Cached identity of our player (main thread) ----
static void* g_ourMotor = nullptr;
static int g_ourViewID = 0;

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline bool is_finite(float v) { return v == v && v < 1e18f && v > -1e18f; }

static uint64_t now_ms() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ull + (uint64_t)ts.tv_nsec / 1000000ull;
}

// =====================================================================
// Weapon baseline backup (shootDuration / autoshootAimDelay)
// =====================================================================
struct WeaponBak {
    void* w;
    float shootDuration;
    float autoDelay;
    bool applied;
};
static WeaponBak g_wbak[24] = {};
static int g_wbak_rr = 0;

static WeaponBak* weapon_bak(void* w) {
    if (!w) return nullptr;
    for (int i = 0; i < 24; i++) {
        if (g_wbak[i].w == w) return &g_wbak[i];
    }
    WeaponBak* b = &g_wbak[g_wbak_rr++ % 24];
    b->w = w;
    b->shootDuration = rd<float>((char*)w + WPN_shootDuration);
    b->autoDelay = rd<float>((char*)w + WPN_autoshootAimDelay);
    b->applied = false;
    return b;
}

// =====================================================================
// Movement baseline backup
// =====================================================================
struct MotorBak {
    void* m;
    float gravity;
    float speed;
    float jump;
};
static MotorBak g_mbak = {};

// =====================================================================
// Time scale / FOV state
// =====================================================================
static bool g_timeApplied = false;
static bool g_fovApplied = false;
static float g_fovOrig = 60.f;

// =====================================================================
// Touch polling (main thread / Input API)
// =====================================================================
struct RawTouch {
    uint8_t raw[0x44];
};

static int poll_touches(UiTouch* out) {
    int tc = F<int (*)()>(FN_Input_get_touchCount)();
    if (tc <= 0) return 0;
    if (tc > 10) tc = 10;
    int n = 0;
    for (int i = 0; i < tc; i++) {
        RawTouch t = F<RawTouch (*)(int)>(FN_Input_GetTouch)(i);
        int fid = rd<int>(t.raw + 0x00);
        int phase = rd<int>(t.raw + 0x24);
        float x = rd<float>(t.raw + 0x04);
        float y = rd<float>(t.raw + 0x08);
        if (!is_finite(x) || !is_finite(y)) continue;
        out[n].fingerId = fid;
        out[n].phase = phase;
        out[n].x = x;
        out[n].y = y;
        n++;
    }
    return n;
}

// =====================================================================
// Weapon catalogue (from PlayerWeaponManager.gunPrefabsdata)
// =====================================================================
static void update_weapon_list(void* pwm) {
    if (!pwm) return;
    void* list = F<void* (*)(void*)>(FN_PWM_get_gunPrefabsdata)(pwm);
    if (!list) return;
    int n = list_size(list);
    if (n <= 0) return;
    if (n > MAX_WEAPONS) n = MAX_WEAPONS;

    bool same = false;
    pthread_mutex_lock(&g_ui_mtx);
    if (n == g_weapon_count) {
        same = true;
        for (int i = 0; i < n; i++) {
            if (g_weapon_objs[i] != list_get(list, i)) { same = false; break; }
        }
    }
    pthread_mutex_unlock(&g_ui_mtx);
    if (same) return;

    int out = 0;
    for (int i = 0; i < n && out < MAX_WEAPONS; i++) {
        void* p = list_get(list, i);
        if (!p) continue;
        void* idStr = F<void* (*)(void*)>(FN_BasePreview_get_id)(p);
        if (!idStr) continue;
        std::string nm = read_string(idStr);
        if (nm.empty()) continue;
        pthread_mutex_lock(&g_ui_mtx);
        g_weapon_objs[out] = p;
        g_weapon_ids[out] = idStr;
        std::strncpy(g_weapon_names[out], nm.c_str(), WEAPON_NAME_LEN - 1);
        g_weapon_names[out][WEAPON_NAME_LEN - 1] = 0;
        pthread_mutex_unlock(&g_ui_mtx);
        out++;
    }
    pthread_mutex_lock(&g_ui_mtx);
    g_weapon_count = out;
    pthread_mutex_unlock(&g_ui_mtx);
    LOGI("weapon catalogue: %d entries", out);
}

// =====================================================================
// Cheat application (main thread, once per GIC tick)
// =====================================================================
static void apply_cheats(void* gic, void* gc, void* ourMotor, void* fpCam, void* cam) {
    (void)gc;
    (void)gic;

    // ---- Time scale ----
    if (g_cfg.time_scale_on) {
        F<void (*)(float)>(FN_Time_setTimeScale)(clampf(g_cfg.time_scale, 0.05f, 10.f));
        g_timeApplied = true;
    } else if (g_timeApplied) {
        F<void (*)(float)>(FN_Time_setTimeScale)(1.f);
        g_timeApplied = false;
    }

    // ---- Camera FOV ----
    if (fpCam) {
        if (g_cfg.fov_on) {
            if (!g_fovApplied) {
                g_fovOrig = rd<float>((char*)fpCam + FPC_normalFOV);
                g_fovApplied = true;
            }
            float v = clampf(g_cfg.fov_value, 20.f, 150.f);
            wr<float>((char*)fpCam + FPC_normalFOV, v);
            if (cam) F<void (*)(void*, float)>(FN_Camera_set_fieldOfView)(cam, v);
        } else if (g_fovApplied) {
            wr<float>((char*)fpCam + FPC_normalFOV, g_fovOrig);
            if (cam && g_fovOrig > 1.f && g_fovOrig < 179.f) {
                F<void (*)(void*, float)>(FN_Camera_set_fieldOfView)(cam, g_fovOrig);
            }
            g_fovApplied = false;
        }
    }

    if (!ourMotor) return;

    // ---- GodMode: keep HP/armor pinned to max ----
    void* pi = rdp(ourMotor, CM_playerInfo);
    if (g_cfg.godmode && pi) {
        uint8_t mh = rd<uint8_t>((char*)pi + PI_max_hp);
        uint8_t ma = rd<uint8_t>((char*)pi + PI_max_armor);
        if (mh > 0) wr<int16_t>((char*)pi + PI_hitPoints, (int16_t)mh);
        if (ma > 0) wr<int16_t>((char*)pi + PI_armor, (int16_t)ma);
    }

    // ---- Movement ----
    if (g_mbak.m != ourMotor) {
        g_mbak.m = ourMotor;
        g_mbak.gravity = rd<float>((char*)ourMotor + CM_Gravity);
        g_mbak.speed = rd<float>((char*)ourMotor + CM_SpeedValue);
        g_mbak.jump = rd<float>((char*)ourMotor + CM_JumpSpeed);
    }
    float gv = is_finite(g_mbak.gravity) ? g_mbak.gravity : 20.f;
    float sp = is_finite(g_mbak.speed) ? g_mbak.speed : 5.f;
    float jp = is_finite(g_mbak.jump) ? g_mbak.jump : 5.f;
    if (g_cfg.fly) gv = 0.f;
    if (g_cfg.speed_hack) sp *= clampf(g_cfg.speed_mult, 0.1f, 20.f);
    if (g_cfg.high_jump) jp *= clampf(g_cfg.jump_mult, 0.1f, 20.f);
    if (is_finite(gv)) wr<float>((char*)ourMotor + CM_Gravity, gv);
    if (is_finite(sp)) wr<float>((char*)ourMotor + CM_SpeedValue, sp);
    if (is_finite(jp)) wr<float>((char*)ourMotor + CM_JumpSpeed, jp);
    if (g_cfg.fly) {
        // Freeze vertical velocity -> hover / neutral buoyancy.
        wr<float>((char*)ourMotor + CM_vertVelocity, 0.f);
    }

    // ---- Weapons ----
    void* pwm = rdp(ourMotor, CM_playerWeaponManager);
    if (!pwm) return;
    update_weapon_list(pwm);

    if (g_cfg.inf_grenades) {
        int mg = rd<int>((char*)pwm + PWM_MAX_GRENADES);
        int ms = rd<int>((char*)pwm + PWM_MAX_SMOKE);
        int mm = rd<int>((char*)pwm + PWM_MAX_MOLOTOV);
        if (mg > 0) wr<int>((char*)pwm + PWM_grenadesCount, mg);
        if (ms > 0) wr<int>((char*)pwm + PWM_smokeCount, ms);
        if (mm > 0) wr<int>((char*)pwm + PWM_molotovCount, mm);
    }

    void* w = rdp(pwm, PWM_CurrentWeapon);
    if (!w) return;

    if (g_cfg.inf_ammo) {
        int maxA = rd<int>((char*)w + WPN_MAX_AMMO);
        if (maxA > 0) wr<int>((char*)w + WPN_ammo, maxA);
    }
    if (g_cfg.no_reload || g_cfg.inf_ammo) {
        wr<uint8_t>((char*)w + WPN_isReloading, 0);
    }
    WeaponBak* b = weapon_bak(w);
    if (b) {
        if (g_cfg.rapid_fire) {
            float d = clampf(g_cfg.fire_delay, 0.005f, 1.f);
            wr<float>((char*)w + WPN_shootDuration, d);
            wr<float>((char*)w + WPN_autoshootAimDelay, 0.f);
            b->applied = true;
        } else if (b->applied) {
            if (is_finite(b->shootDuration)) wr<float>((char*)w + WPN_shootDuration, b->shootDuration);
            if (is_finite(b->autoDelay)) wr<float>((char*)w + WPN_autoshootAimDelay, b->autoDelay);
            b->applied = false;
        }
    }
}

// =====================================================================
// Pending menu actions (posted by render thread, executed here)
// =====================================================================
static void process_actions(void* gic, void* ourMotor) {
    int gw = g_pending.give_weapon.exchange(-1, std::memory_order_acq_rel);
    if (gw >= 0 && gw < g_weapon_count && ourMotor) {
        void* pwm = rdp(ourMotor, CM_playerWeaponManager);
        void* idStr = g_weapon_ids[gw];
        if (pwm && idStr) {
            LOGI("give weapon idx=%d id=%s", gw, g_weapon_names[gw]);
            F<void (*)(void*, void*)>(FN_PWM_AddWeapon)(pwm, idStr);
            F<void (*)(void*, void*)>(FN_PWM_SelectWeaponStr)(pwm, idStr);
        }
    }

    int act = g_pending.action.exchange(0, std::memory_order_acq_rel);
    if (act && ourMotor) {
        if (act == 1) {
            LOGI("respawn");
            F<void (*)(void*)>(FN_CM_Respawn)(ourMotor);
        } else if (act == 2 || act == 3) {
            void* tr = F<void* (*)(void*)>(FN_Component_get_transform)(ourMotor);
            if (tr) {
                Vec3 p = F<Vec3 (*)(void*)>(FN_Transform_get_position)(tr);
                p.y += (act == 2 ? 3.f : -3.f);
                F<void (*)(void*, Vec3)>(FN_Transform_set_position)(tr, p);
            }
        } else if (act == 4 && gic) {
            F<void (*)(void*)>(FN_GIC_StopAll)(gic);
        }
    }
}

// =====================================================================
// Main tick (called from GameInputController.UpdateMouseDeltaMove)
// =====================================================================
static float s_fps = 0.f;
static int s_frames = 0;
static uint64_t s_stat_t = 0;

static void tick_body(void* gic) {
    uint64_t t0 = now_ms();

    int sw = F<int (*)()>(FN_Screen_get_width)();
    int sh = F<int (*)()>(FN_Screen_get_height)();
    if (sw <= 0) sw = 1920;
    if (sh <= 0) sh = 1080;

    UiTouch cur[10];
    int tc = poll_touches(cur);

    bool blockInput = false;
    bool opened_now = false;
    bool menu = g_cfg.menu_open.load();

    // ---- Touch state machine: route touches to ImGui only inside menu/FAB ----
    pthread_mutex_lock(&g_ui_mtx);
    UiState& u = g_ui;
    int finger = u.uiFinger;
    const UiTouch* act = nullptr;
    if (finger != -1) {
        for (int i = 0; i < tc; i++) {
            if (cur[i].fingerId == finger) { act = &cur[i]; break; }
        }
        if (!act) finger = -1;
    }
    if (finger == -1) {
        for (int i = 0; i < tc; i++) {
            if (cur[i].phase != 0) continue; // Began only
            if (menu || cg_in_tab(cur[i].x, cur[i].y, sw, sh)) {
                finger = cur[i].fingerId;
                act = &cur[i];
                if (!menu) { menu = true; opened_now = true; }
                break;
            }
        }
    }
    bool down = false;
    if (finger != -1 && act) {
        down = (act->phase == 0 || act->phase == 1 || act->phase == 2);
        u.uiX = act->x;
        u.uiY = act->y;
    }
    bool fingerActive = (finger != -1 && down);
    u.uiFinger = fingerActive ? finger : -1;
    u.uiDown = down;
    u.menuOpen = menu;
    u.screenW = sw;
    u.screenH = sh;
    u.touchCount = tc;
    for (int i = 0; i < tc; i++) u.touches[i] = cur[i];
    u.frame++;
    s_frames++;
    if (t0 - s_stat_t >= 1000ull) {
        s_fps = (float)s_frames * 1000.f / (float)(t0 - s_stat_t);
        s_frames = 0;
        s_stat_t = t0;
    }
    u.fps = s_fps;
    pthread_mutex_unlock(&g_ui_mtx);

    if (opened_now) {
        g_cfg.menu_open.store(true);
        if (gic) F<void (*)(void*)>(FN_GIC_StopAll)(gic);
    }

    blockInput = menu || fingerActive;

    // Block game input while menu is open or a UI finger is down.
    if (blockInput && gic) {
        wr<Vec2>((char*)gic + GIC_mouseDelta, Vec2{0.f, 0.f});
        wr<Vec2>((char*)gic + GIC_joystickDelta, Vec2{0.f, 0.f});
        wr<Vec2>((char*)gic + GIC_moveOffset, Vec2{0.f, 0.f});
        wr<uint8_t>((char*)gic + GIC_isMousePressed, 0);
    }

    // ---- Resolve game singletons ----
    void* gc = get_object(SLOT_GameController);
    void* ourMotor = gc ? rdp(gc, GC_OurPlayer) : nullptr;
    if (!ourMotor) {
        void* fpc = get_object(SLOT_FPSCamera);
        if (fpc) ourMotor = F<void* (*)(void*)>(FN_FPSCam_get_ourPlayer)(fpc);
    }
    g_ourMotor = ourMotor;
    if (ourMotor) {
        void* pv = F<void* (*)(void*, void*)>(FN_CM_GetPhotonView)(ourMotor, nullptr);
        g_ourViewID = pv ? rd<int>((char*)pv + PV_ViewID) : 0;
    } else {
        g_ourViewID = 0;
    }

    void* fpCam = get_object(SLOT_FPSCamera);
    static int s_tickNo = 0;
    int tk = ++s_tickNo;
    bool tvb = tk <= 3;
    if (tvb) LOGI("tick #%d: gc=%p ourMotor=%p fpCam=%p sw=%d sh=%d", tk, gc, ourMotor, fpCam, sw, sh);
    void* cam = fpCam ? F<void* (*)(void*)>(FN_FPSCam_get_cam)(fpCam) : nullptr;
    if (!cam) cam = F<void* (*)()>(FN_Camera_get_main)();
    if (tvb) LOGI("tick #%d: cam=%p", tk, cam);

    apply_cheats(gic, gc, ourMotor, fpCam, cam);
    if (tvb) LOGI("tick #%d: apply_cheats done", tk);

    if (g_cfg.esp || g_cfg.silent_aim) {
        update_esp_and_aim(gc, ourMotor, cam, sw, sh);
    } else {
        g_aim_valid = false;
        g_aim_motor = nullptr;
    }

    process_actions(gic, ourMotor);

    if (!blockInput && orig_gic_update) orig_gic_update(gic);
}

// =====================================================================
// Detours
// =====================================================================
static void hook_gic_update(void* gic) {
    static int n = 0;
    int k = ++n;
    if (k <= 3) LOGI("GIC tick #%d: gic=%p", k, gic);
    tick_body(gic);
    if (k <= 3) LOGI("GIC tick #%d: done", k);
}

static void hook_create_bullet(void* self, int pivotIndex) {
    if (!self) {
        if (orig_create_bullet) orig_create_bullet(self, pivotIndex);
        return;
    }
    void* pv = rdp(self, WPN_parentPhotonView);
    bool mine = pv && rd<uint8_t>((char*)pv + PV_isMine) != 0;

    // No spread/recoil: zero gunInfo.errorDelta during bullet creation.
    void* gunInfo = mine ? rdp(self, WPN_gunInfo) : nullptr;
    bool zeroSpread = mine && gunInfo && (g_cfg.no_spread || g_cfg.no_recoil);
    Vec3 savedErr{};
    if (zeroSpread) {
        savedErr = rd<Vec3>((char*)gunInfo + GUNINFO_errorDelta);
        wr<Vec3>((char*)gunInfo + GUNINFO_errorDelta, Vec3{0.f, 0.f, 0.f});
    }

    // Silent aim: rotate the bullet pivot toward the selected target before CreateBullet reads it.
    void* pivot = nullptr;
    Quat savedRot{};
    bool rotated = false;
    if (mine && g_cfg.silent_aim && g_aim_valid) {
        void* pivots = rdp(self, WPN_bulletPivots);
        int len = array_len(pivots);
        int idx = pivotIndex;
        if (idx < 0) idx = 0;
        if (idx < len) {
            pivot = array_get(pivots, idx);
            if (pivot) {
                savedRot = F<Quat (*)(void*)>(FN_Transform_get_rotation)(pivot);
                Quat q{};
                if (compute_silent_aim_quat(pivot, g_aim_point, &q)) {
                    F<void (*)(void*, Quat)>(FN_Transform_set_rotation)(pivot, q);
                    rotated = true;
                }
            }
        }
    }

    if (orig_create_bullet) orig_create_bullet(self, pivotIndex);

    if (rotated && pivot) {
        F<void (*)(void*, Quat)>(FN_Transform_set_rotation)(pivot, savedRot);
    }
    if (zeroSpread && gunInfo) {
        wr<Vec3>((char*)gunInfo + GUNINFO_errorDelta, savedErr);
    }
}

static void hook_reload(void* self) {
    if (g_cfg.no_reload || g_cfg.inf_ammo) return;
    if (orig_reload) orig_reload(self);
}

static bool is_our_motor(void* self) {
    return self && self == g_ourMotor;
}

static void hook_apply_damage(void* self, float val, int fromWhom) {
    if (g_cfg.godmode && is_our_motor(self)) return;
    if (orig_apply_damage) orig_apply_damage(self, val, fromWhom);
}

static void hook_damage_rpc(void* self, float dmg, int fromWhom) {
    if (g_cfg.godmode && is_our_motor(self)) return;
    if (orig_damage_rpc) orig_damage_rpc(self, dmg, fromWhom);
}

static void hook_update_hp_r(void* self, int16_t newHp, int16_t armor, int fromWhom) {
    if (g_cfg.godmode && is_our_motor(self)) {
        void* pi = rdp(self, CM_playerInfo);
        if (pi) {
            uint8_t mh = rd<uint8_t>((char*)pi + PI_max_hp);
            uint8_t ma = rd<uint8_t>((char*)pi + PI_max_armor);
            if (mh > 0) newHp = (int16_t)mh;
            if (ma > 0) armor = (int16_t)ma;
        }
    }
    if (orig_update_hp_r) orig_update_hp_r(self, newHp, armor, fromWhom);
}

// Outgoing damage multiplier: `fromWhom` is Bullet.parentViewID -> our PhotonView.ViewID.
static void hook_dr_damage(void* self, float dmg, int fromWhom) {
    if (g_cfg.dmg_mult_on && fromWhom != 0 && fromWhom == g_ourViewID && is_finite(dmg)) {
        dmg *= clampf(g_cfg.dmg_mult, 1.f, 100.f);
    }
    if (orig_dr_damage) orig_dr_damage(self, dmg, fromWhom);
}

// =====================================================================
// Hook installation
// =====================================================================
// Hook installation is attempted exactly once (when libil2cpp.so is mapped).
// Re-running DobbyHook on already-hooked functions after a partial failure is
// dangerous (re-hooks our own patch) and pointless: RVAs never change.
// g_il2cpp_ready means "libil2cpp mapped, hook installation attempted"; the
// overlay/menu does not depend on it. Individual failed hooks simply never fire.
static bool s_il2cpp_hooks_tried = false;
static int s_il2cpp_hooks_ok = 0;
static int s_il2cpp_hooks_total = 0;

bool install_il2cpp_hooks() {
    if (s_il2cpp_hooks_tried) return s_il2cpp_hooks_ok > 0;
    if (!init_il2cpp()) {
        LOGE("libil2cpp.so base not found");
        return false;
    }
    s_il2cpp_hooks_tried = true;

    int ok = 0, total = 0;
#define CG_HOOK(rva, fn, orig)                                                                        \
    do {                                                                                              \
        total++;                                                                                      \
        int _r = DobbyHook(A(rva), (void*)(fn), (void**)&(orig));                                     \
        if (_r == 0) {                                                                                \
            ok++;                                                                                     \
        } else {                                                                                      \
            LOGE("DobbyHook failed (%d): %s @0x%X", _r, #fn, (unsigned)(rva));                        \
        }                                                                                             \
    } while (0)

    CG_HOOK(FN_GIC_UpdateMouseDeltaMove, hook_gic_update, orig_gic_update);
    CG_HOOK(FN_Weapon_CreateBullet, hook_create_bullet, orig_create_bullet);
    CG_HOOK(FN_Weapon_Reload, hook_reload, orig_reload);
    CG_HOOK(FN_CM_ApplyDamage, hook_apply_damage, orig_apply_damage);
    CG_HOOK(FN_CM_DamageRPC, hook_damage_rpc, orig_damage_rpc);
    CG_HOOK(FN_CM_UpdateHP_R, hook_update_hp_r, orig_update_hp_r);
    CG_HOOK(FN_DamageReciver2_Damage, hook_dr_damage, orig_dr_damage);
#undef CG_HOOK

    s_il2cpp_hooks_ok = ok;
    s_il2cpp_hooks_total = total;
    g_il2cpp_ready = true;
    LOGI("IL2CPP hooks: %d/%d installed, libil2cpp base=%p", ok, total, (void*)g_base);
    return ok > 0;
}
