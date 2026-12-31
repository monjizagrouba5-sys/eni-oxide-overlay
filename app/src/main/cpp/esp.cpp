
// ================================================================================
// Uploaded to @imguisource_bot
// Sub: t.me/ImGui_Source_FIXNEY (ImGui Source)
// Sub: t.me/il2cpp_src (shit src 🧨)
// ================================================================================

// ESP snapshot builder (main thread) + overlay drawing (render thread).
#include "features.hpp"
#include "il2cpp.hpp"
#include "log.hpp"
#include "imgui.h"
#include <cmath>
#include <cstdio>
#include <cstring>

bool g_aim_valid = false;
void* g_aim_motor = nullptr;
cg::Vec3 g_aim_point{};
char g_aim_name[28] = {};

using namespace cg;

static inline bool is_finite(float v) { return v == v && v < 1e18f && v > -1e18f; }
static inline bool finitev(Vec3 v) { return is_finite(v.x) && is_finite(v.y) && is_finite(v.z); }

void update_esp_and_aim(void* gc, void* ourMotor, void* cam, int screenW, int screenH) {
    int next = 1 - g_esp_idx.load(std::memory_order_relaxed);
    EspSnapshot& sn = g_esp[next];
    sn.count = 0;
    sn.screenW = screenW;
    sn.screenH = screenH;
    g_aim_valid = false;
    g_aim_motor = nullptr;

    if (!gc || !cam || screenW <= 0 || screenH <= 0) {
        g_esp_idx.store(next, std::memory_order_release);
        return;
    }

    void* players = rdp(gc, GC_Players);
    int n = list_size(players);
    if (n <= 0) {
        g_esp_idx.store(next, std::memory_order_release);
        return;
    }
    if (n > 64) n = 64;

    void* camTr = F<void* (*)(void*)>(FN_Component_get_transform)(cam);
    Vec3 camPos = camTr ? F<Vec3 (*)(void*)>(FN_Transform_get_position)(camTr) : Vec3{0, 0, 0};

    const float cx = screenW * 0.5f;
    const float cy = screenH * 0.5f;
    const float fovPx = g_cfg.aim_fov * ((float)screenH / 1080.f);
    const float fov2 = fovPx * fovPx;
    float bestD2 = 1e30f;

    int out = 0;
    for (int i = 0; i < n && out < MAX_ENTITIES; i++) {
        void* m = list_get(players, i);
        if (!m || m == ourMotor) continue;

        void* pi = rdp(m, CM_playerInfo);
        int hp = pi ? (int)rd<int16_t>((char*)pi + PI_hitPoints) : 100;
        int maxhp = pi ? (int)rd<uint8_t>((char*)pi + PI_max_hp) : 100;

        bool team = false;
        if (ourMotor) {
            int teamId = rd<int>((char*)m + CM_myTeam);
            team = F<bool (*)(void*, int)>(FN_GC_IsTeamMate)(gc, teamId);
        }
        if (team && !g_cfg.esp_teammates) continue;

        void* tr = F<void* (*)(void*)>(FN_Component_get_transform)(m);
        if (!tr) continue;
        Vec3 pos = F<Vec3 (*)(void*)>(FN_Transform_get_position)(tr);
        if (!finitev(pos)) continue;
        float dist = vdist(pos, camPos);
        if (dist > g_cfg.esp_max_dist) continue;

        float height = 1.8f;
        void* cc = rdp(m, CM_characterController);
        if (cc) {
            float h = F<float (*)(void*)>(FN_CharacterController_get_height)(cc);
            if (h > 0.6f && h < 4.0f) height = h;
        }
        Vec3 headW = {pos.x, pos.y + height, pos.z};
        Vec3 aimW = {pos.x, pos.y + height * 0.58f, pos.z};

        Vec3 feetS = F<Vec3 (*)(void*, Vec3)>(FN_Camera_WorldToScreenPoint)(cam, pos);
        Vec3 headS = F<Vec3 (*)(void*, Vec3)>(FN_Camera_WorldToScreenPoint)(cam, headW);
        Vec3 aimS = F<Vec3 (*)(void*, Vec3)>(FN_Camera_WorldToScreenPoint)(cam, aimW);

        bool onScreen = feetS.z > 0.05f && headS.z > 0.05f && aimS.z > 0.05f &&
                        feetS.x > -240.f && feetS.x < screenW + 240.f &&
                        headS.x > -240.f && headS.x < screenW + 240.f &&
                        feetS.y > -500.f && feetS.y < screenH + 500.f;

        EspEntity& e = sn.ents[out];
        memset(&e, 0, sizeof(e));
        e.valid = true;
        e.teammate = team;
        e.onScreen = onScreen;
        e.world = pos;
        e.aimPoint = aimW;
        e.dist = dist;
        e.hp = hp;
        e.maxhp = maxhp;
        if (onScreen) {
            e.feet = {feetS.x, feetS.y};
            e.head = {headS.x, headS.y};
            e.depthFeet = feetS.z;
            e.depthHead = headS.z;
        }
        if (pi) {
            std::string nm = read_string(rdp(pi, PI_name));
            if (nm.empty()) nm = "player";
            std::strncpy(e.name, nm.c_str(), sizeof(e.name) - 1);
        } else {
            std::strcpy(e.name, "player");
        }
        out++;

        // Silent aim target: closest enemy to crosshair inside FOV circle.
        if (g_cfg.silent_aim && !team && onScreen && hp > 0) {
            float dx = aimS.x - cx;
            float dy = aimS.y - cy;
            float d2 = dx * dx + dy * dy;
            if (d2 <= fov2 && d2 < bestD2) {
                bestD2 = d2;
                g_aim_valid = true;
                g_aim_motor = m;
                g_aim_point = aimW;
                std::strncpy(g_aim_name, e.name, sizeof(g_aim_name) - 1);
                g_aim_name[sizeof(g_aim_name) - 1] = 0;
            }
        }
    }
    sn.count = out;
    g_esp_idx.store(next, std::memory_order_release);
}

void draw_esp(ImDrawList* dl, int dispW, int dispH) {
    int idx = g_esp_idx.load(std::memory_order_acquire);
    const EspSnapshot& sn = g_esp[idx];
    if (!sn.screenW || !sn.screenH || sn.count <= 0) return;

    const float kx = (float)dispW / (float)sn.screenW;
    const float ky = (float)dispH / (float)sn.screenH;
    float s = dispH / 1080.f;
    if (s < 0.5f) s = 0.5f;
    ImFont* font = ImGui::GetFont();
    const float tsz = 17.f * s;

    for (int i = 0; i < sn.count; i++) {
        const EspEntity& e = sn.ents[i];
        if (!e.valid || !e.onScreen) continue;

        // Unity screen space (origin bottom-left) -> ImGui display space (origin top-left).
        float fx = e.feet.x * kx;
        float fy = (sn.screenH - e.feet.y) * ky;
        float hx = e.head.x * kx;
        float hy = (sn.screenH - e.head.y) * ky;

        float top = fy < hy ? fy : hy;
        float bot = fy > hy ? fy : hy;
        float h = bot - top;
        if (h < 6.f * s) h = 6.f * s;
        float w = h * 0.52f;
        if (w < 12.f * s) w = 12.f * s;
        float cxm = (fx + hx) * 0.5f;

        ImU32 col = e.teammate ? IM_COL32(80, 170, 255, 255) : IM_COL32(255, 70, 70, 255);

        if (g_cfg.esp_box) {
            dl->AddRect(ImVec2(cxm - w * 0.5f - s, top - s), ImVec2(cxm + w * 0.5f + s, bot + s),
                        IM_COL32(0, 0, 0, 170), 0.f, 0, 3.0f * s);
            dl->AddRect(ImVec2(cxm - w * 0.5f, top), ImVec2(cxm + w * 0.5f, bot), col, 0.f, 0, 1.6f * s);
        }

        if (g_cfg.esp_hp && e.maxhp > 0) {
            float frac = (float)e.hp / (float)e.maxhp;
            if (frac < 0.f) frac = 0.f;
            if (frac > 1.f) frac = 1.f;
            float bw = 5.f * s;
            float x0 = cxm - w * 0.5f - bw - 4.f * s;
            dl->AddRectFilled(ImVec2(x0 - 1.5f * s, top - 1.5f * s), ImVec2(x0 + bw + 1.5f * s, bot + 1.5f * s),
                              IM_COL32(0, 0, 0, 180));
            float hh = h * frac;
            ImU32 hc = frac > 0.5f ? IM_COL32(70, 220, 90, 255)
                                   : (frac > 0.25f ? IM_COL32(240, 200, 60, 255) : IM_COL32(240, 60, 60, 255));
            dl->AddRectFilled(ImVec2(x0, bot - hh), ImVec2(x0 + bw, bot), hc);
        }

        if (g_cfg.esp_name && e.name[0] && font) {
            ImVec2 ts = font->CalcTextSizeA(tsz, 10000.f, 0.f, e.name);
            ImVec2 tp(cxm - ts.x * 0.5f, top - ts.y - 6.f * s);
            dl->AddText(font, tsz, ImVec2(tp.x + 1.3f, tp.y + 1.3f), IM_COL32(0, 0, 0, 220), e.name);
            dl->AddText(font, tsz, tp, IM_COL32(255, 255, 255, 255), e.name);
        }

        if (g_cfg.esp_dist && font) {
            char buf[48];
            std::snprintf(buf, sizeof(buf), "%.0f m", e.dist);
            ImVec2 ts = font->CalcTextSizeA(tsz, 10000.f, 0.f, buf);
            ImVec2 tp(cxm - ts.x * 0.5f, bot + 5.f * s);
            dl->AddText(font, tsz, ImVec2(tp.x + 1.3f, tp.y + 1.3f), IM_COL32(0, 0, 0, 220), buf);
            dl->AddText(font, tsz, tp, IM_COL32(235, 235, 235, 255), buf);
        }
    }
}
