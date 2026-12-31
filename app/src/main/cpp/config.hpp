
// ================================================================================
// ##################################################
// # Bot: t.me/imguisource_bot
// # Main: t.me/ImGui_Source_FIXNEY (ImGui Source)
// # Two: t.me/il2cpp_src (shit src 🧨)
// ##################################################
// ================================================================================

// Cheat configuration + shared state between main-thread tick and render thread.
#pragma once

#include <atomic>
#include <cstdint>
#include "il2cpp.hpp"

struct ModConfig {
    std::atomic<bool> menu_open{false};

    // ---- Visual ----
    bool esp = false;
    bool esp_box = true;
    bool esp_name = true;
    bool esp_hp = true;
    bool esp_dist = true;
    bool esp_teammates = false;
    float esp_max_dist = 300.f;

    // ---- Aim ----
    bool silent_aim = false;
    float aim_fov = 140.f; // circle radius in px at 1080p screen height

    // ---- Combat ----
    bool godmode = false;
    bool dmg_mult_on = false;
    float dmg_mult = 2.0f;
    bool rapid_fire = false;
    float fire_delay = 0.05f;
    bool inf_ammo = false;
    bool no_reload = false;
    bool no_recoil = false;
    bool no_spread = false;
    bool inf_grenades = false;

    // ---- Movement ----
    bool speed_hack = false;
    float speed_mult = 1.6f;
    bool high_jump = false;
    float jump_mult = 1.8f;
    bool fly = false;
    bool time_scale_on = false;
    float time_scale = 1.5f;

    // ---- Camera FOV ----
    bool fov_on = false;
    float fov_value = 95.f;

    // ---- Weapons ----
    int weapon_idx = 0;

    // ---- UI prefs ----
    int tab = 0;
};

struct PendingActions {
    // index into g_weapon_objs, -1 = none
    std::atomic<int> give_weapon{-1};
    // 1 = respawn, 2 = fly up (+3m), 3 = fly down (-3m), 4 = force stop shooting
    std::atomic<int> action{0};
};

extern ModConfig g_cfg;
extern PendingActions g_pending;

// Floating "CG" tab rectangle, in ImGui display coordinates derived from screen height.
// Used both by the main-thread touch router and the renderer.
inline void cg_tab_rect(int screenH, float* x, float* y, float* w, float* h) {
    float s = (float)screenH / 1080.f;
    if (s < 0.5f) s = 0.5f;
    *x = 14.f * s;
    *y = 14.f * s;
    *w = 112.f * s;
    *h = 56.f * s;
}

// ux/uy are Unity screen coordinates (pixels, origin bottom-left).
inline bool cg_in_tab(float ux, float uy, int screenW, int screenH) {
    (void)screenW;
    float x, y, w, h;
    cg_tab_rect(screenH, &x, &y, &w, &h);
    float iy = (float)screenH - uy;
    return ux >= x && ux <= x + w && iy >= y && iy <= y + h;
}

// Weapon catalogue shared between render thread (UI) and main tick (actions).
constexpr int MAX_WEAPONS = 160;
constexpr int WEAPON_NAME_LEN = 48;
extern char g_weapon_names[MAX_WEAPONS][WEAPON_NAME_LEN];
extern void* g_weapon_objs[MAX_WEAPONS]; // PlayerGunPrefabData*
extern void* g_weapon_ids[MAX_WEAPONS];  // Il2CppString* (cached id)
extern int g_weapon_count;

// ---- Snapshot types ----
constexpr int MAX_ENTITIES = 32;

struct EspEntity {
    bool valid;
    bool teammate;
    bool onScreen;
    cg::Vec3 world;      // feet / root position
    cg::Vec3 aimPoint;   // world point used for silent aim
    cg::Vec2 feet;       // Unity screen space (origin bottom-left, px)
    cg::Vec2 head;       // Unity screen space
    float depthFeet; // z from WorldToScreenPoint
    float depthHead;
    float dist;
    int hp;
    int maxhp;
    char name[28];
};

struct EspSnapshot {
    int count;
    int screenW;
    int screenH;
    EspEntity ents[MAX_ENTITIES];
};

extern EspSnapshot g_esp[2];
extern std::atomic<int> g_esp_idx;

struct UiTouch {
    int fingerId;
    int phase; // 0 Began, 1 Moved, 2 Stationary, 3 Ended, 4 Canceled
    float x, y; // Unity screen px (origin bottom-left)
};

struct UiState {
    int screenW, screenH;
    UiTouch touches[10];
    int touchCount;
    int uiFinger;     // finger routed to ImGui (-1 none)
    bool uiDown;
    float uiX, uiY;   // last ImGui finger pos in Unity screen px
    bool menuOpen;
    uint32_t frame;
    float fps;
};
