
// ================================================================================
// Uploaded to @imguisource_bot
// Sub: t.me/ImGui_Source_FIXNEY (ImGui Source)
// Sub: t.me/il2cpp_src (shit src 🧨)
// ================================================================================

// Aim helpers: silent-aim rotation computation + FOV circle overlay.
#include "features.hpp"
#include "il2cpp.hpp"
#include "imgui.h"
#include <cmath>

using namespace cg;

// Computes the world rotation for a bullet pivot so that a bullet spawned at the
// pivot flies toward `target`. Returns false if the direction is degenerate.
bool compute_silent_aim_quat(void* pivotTransform, Vec3 target, Quat* out) {
    if (!pivotTransform || !out) return false;
    Vec3 ppos = F<Vec3 (*)(void*)>(FN_Transform_get_position)(pivotTransform);
    Vec3 dir = vsub(target, ppos);
    float len = vlen(dir);
    if (!(len > 0.3f) || !(len < 5000.f)) return false;
    Vec3 up{0.f, 1.f, 0.f};
    // Guard against looking straight up/down where LookRotation(forward, up) degenerates.
    float horiz = std::sqrt(dir.x * dir.x + dir.z * dir.z);
    if (horiz < 0.05f) up = Vec3{0.f, 0.f, 1.f};
    *out = F<Quat (*)(Vec3, Vec3)>(FN_Quaternion_LookRotation)(dir, up);
    return true;
}

void draw_aim_fov(ImDrawList* dl, int dispW, int dispH) {
    if (!dl || dispW <= 0 || dispH <= 0) return;
    float r = g_cfg.aim_fov * ((float)dispH / 1080.f);
    if (r < 4.f) return;
    ImVec2 c(dispW * 0.5f, dispH * 0.5f);
    dl->AddCircle(c, r, IM_COL32(0, 0, 0, 110), 72, 3.0f);
    dl->AddCircle(c, r, IM_COL32(255, 255, 255, 150), 72, 1.5f);
    // Crosshair dot
    dl->AddCircleFilled(c, 2.5f, IM_COL32(255, 255, 255, 180));
    // Target lock marker
    if (g_aim_valid) {
        dl->AddCircleFilled(c, 5.0f, IM_COL32(255, 60, 60, 200));
    }
}
