
// ================================================================================
// /// ========================================= ///
// /// Bot: @imguisource_bot
// /// ImGui Source: @ImGui_Source_FIXNEY
// /// shit src 🧨: @il2cpp_src
// /// ========================================= ///
// ================================================================================

// ImGui context, Russian UI (tabs), touch input feeding, FAB tab.
#include "features.hpp"
#include "state.hpp"
#include "il2cpp.hpp"
#include "log.hpp"

#include "imgui.h"
#include <pthread.h>
#include <cstdio>
#include <cstring>

// ---- Embedded font ----
extern const unsigned char g_font_verdana[];
extern const int g_font_verdana_size;

const unsigned char* get_font_data(int* out_size) {
    if (out_size) *out_size = g_font_verdana_size;
    return g_font_verdana;
}

static float g_render_fps = 0.f;
static float g_style_scale = 1.f;

bool ensure_imgui_context() {
    static pthread_mutex_t mtx = PTHREAD_MUTEX_INITIALIZER;
    static bool inited = false;
    pthread_mutex_lock(&mtx);
    if (!inited) {
        if (ImGui::GetCurrentContext() == nullptr) {
            ImGui::CreateContext();
            ImGuiIO& io = ImGui::GetIO();
            io.IniFilename = nullptr;
            io.LogFilename = nullptr;
            io.BackendPlatformName = "cg_android";

            ImFontConfig fc;
            fc.FontDataOwnedByAtlas = false;
            fc.OversampleH = 2;
            fc.OversampleV = 1;
            int fsz = 0;
            const unsigned char* fd = get_font_data(&fsz);
            ImFont* f = io.Fonts->AddFontFromMemoryTTF((void*)fd, fsz, 24.f, &fc, io.Fonts->GetGlyphRangesCyrillic());
            if (!f) io.Fonts->AddFontDefault();
            io.Fonts->Build();

            ImGui::StyleColorsDark();
            ImGuiStyle& st = ImGui::GetStyle();
            st.WindowPadding = ImVec2(14.f, 12.f);
            st.FramePadding = ImVec2(10.f, 7.f);
            st.ItemSpacing = ImVec2(10.f, 9.f);
            st.ItemInnerSpacing = ImVec2(8.f, 6.f);
            st.ScrollbarSize = 18.f;
            st.GrabMinSize = 18.f;
            st.WindowRounding = 10.f;
            st.ChildRounding = 6.f;
            st.FrameRounding = 6.f;
            st.PopupRounding = 6.f;
            st.ScrollbarRounding = 6.f;
            st.GrabRounding = 5.f;
            st.TabRounding = 6.f;
            st.WindowBorderSize = 1.f;
            st.FrameBorderSize = 0.f;
            st.Colors[ImGuiCol_WindowBg] = ImVec4(0.075f, 0.085f, 0.115f, 0.95f);
            st.Colors[ImGuiCol_Border] = ImVec4(0.30f, 0.40f, 0.58f, 0.85f);
            st.Colors[ImGuiCol_Tab] = ImVec4(0.14f, 0.17f, 0.25f, 0.95f);
            st.Colors[ImGuiCol_TabHovered] = ImVec4(0.24f, 0.38f, 0.62f, 0.95f);
            st.Colors[ImGuiCol_TabSelected] = ImVec4(0.20f, 0.34f, 0.58f, 1.00f);
            st.Colors[ImGuiCol_Button] = ImVec4(0.18f, 0.35f, 0.60f, 0.90f);
            st.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.25f, 0.46f, 0.76f, 1.00f);
            st.Colors[ImGuiCol_ButtonActive] = ImVec4(0.30f, 0.55f, 0.90f, 1.00f);
            st.Colors[ImGuiCol_CheckMark] = ImVec4(0.55f, 0.80f, 1.00f, 1.00f);
            st.Colors[ImGuiCol_SliderGrab] = ImVec4(0.45f, 0.70f, 1.00f, 1.00f);
            st.Colors[ImGuiCol_SliderGrabActive] = ImVec4(0.60f, 0.82f, 1.00f, 1.00f);
            st.Colors[ImGuiCol_Header] = ImVec4(0.20f, 0.34f, 0.58f, 0.85f);
            st.Colors[ImGuiCol_HeaderHovered] = ImVec4(0.26f, 0.44f, 0.72f, 0.90f);
            st.Colors[ImGuiCol_HeaderActive] = ImVec4(0.30f, 0.52f, 0.86f, 1.00f);
            g_style_scale = 1.f;
        }
        inited = true;
    }
    pthread_mutex_unlock(&mtx);
    return inited;
}

static void apply_style_scale(float s) {
    if (s == g_style_scale || s <= 0.f) return;
    ImGui::GetStyle().ScaleAllSizes(s / g_style_scale);
    g_style_scale = s;
}

void ui_prepare(int dispW, int dispH) {
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2((float)dispW, (float)dispH);
    io.DisplayFramebufferScale = ImVec2(1.f, 1.f);

    float s = (float)dispH / 1080.f;
    if (s < 0.5f) s = 0.5f;
    apply_style_scale(s);

    UiState st;
    pthread_mutex_lock(&g_ui_mtx);
    st = g_ui;
    pthread_mutex_unlock(&g_ui_mtx);
    g_render_fps = st.fps;

    static bool prevDown = false;
    static bool hadPos = false;
    float sx = st.screenW > 0 ? (float)dispW / (float)st.screenW : 1.f;
    float sy = st.screenH > 0 ? (float)dispH / (float)st.screenH : 1.f;
    float mx = st.uiX * sx;
    float my = (float)dispH - st.uiY * sy;

    bool active = st.menuOpen || st.uiDown || st.uiFinger != -1;
    if (active || prevDown || !hadPos) {
        if (active) {
            io.AddMousePosEvent(mx, my);
            hadPos = true;
        } else if (prevDown) {
            io.AddMousePosEvent(mx, my);
        }
    }
    if (st.uiDown != prevDown) {
        io.AddMouseButtonEvent(0, st.uiDown);
        prevDown = st.uiDown;
    }
}

// =====================================================================
// FAB ("CG" tab)
// =====================================================================
static void draw_fab(ImDrawList* dl, float s) {
    float x = 14.f * s, y = 14.f * s, w = 112.f * s, h = 56.f * s;
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), IM_COL32(25, 30, 46, 225), 12.f * s);
    dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), IM_COL32(90, 160, 255, 255), 12.f * s, 0, 2.5f * s);
    ImFont* font = ImGui::GetFont();
    if (font) {
        float fs = 28.f * s;
        ImVec2 ts = font->CalcTextSizeA(fs, 1000.f, 0.f, "CG");
        dl->AddText(font, fs, ImVec2(x + (w - ts.x) * 0.5f, y + (h - ts.y) * 0.5f),
                    IM_COL32(255, 255, 255, 255), "CG");
    }
}

// =====================================================================
// Menu tabs
// =====================================================================
static void section(const char* title) {
    ImGui::Spacing();
    ImGui::TextColored(ImVec4(0.55f, 0.80f, 1.00f, 1.00f), "%s", title);
    ImGui::Separator();
}

static void draw_tab_visual() {
    ImGui::Checkbox("ESP (видеть игроков)", &g_cfg.esp);
    if (g_cfg.esp) {
        ImGui::Checkbox("Рамка", &g_cfg.esp_box);
        ImGui::SameLine();
        ImGui::Checkbox("Имя", &g_cfg.esp_name);
        ImGui::Checkbox("HP-бар", &g_cfg.esp_hp);
        ImGui::SameLine();
        ImGui::Checkbox("Дистанция", &g_cfg.esp_dist);
        ImGui::Checkbox("Показывать союзников", &g_cfg.esp_teammates);
        ImGui::SliderFloat("Макс. дистанция (м)", &g_cfg.esp_max_dist, 20.f, 1000.f, "%.0f");
    }
    section("Камера");
    ImGui::Checkbox("Изменить FOV", &g_cfg.fov_on);
    if (g_cfg.fov_on) {
        ImGui::SliderFloat("FOV", &g_cfg.fov_value, 40.f, 140.f, "%.0f");
    }
}

static void draw_tab_aim() {
    ImGui::Checkbox("Silent Aim (стрельба в цель)", &g_cfg.silent_aim);
    ImGui::SliderFloat("Радиус FOV (px @1080p)", &g_cfg.aim_fov, 20.f, 500.f, "%.0f");
    ImGui::Spacing();
    ImGui::TextWrapped("Цель выбирается автоматически: ближайший враг к прицелу внутри круга. "
                       "Пули летят в выбранного игрока, даже если прицел не на нём. "
                       "Радиус отображается кругом в центре экрана.");
}

static void draw_tab_combat() {
    ImGui::Checkbox("GodMode (бессмертие)", &g_cfg.godmode);
    ImGui::Checkbox("Множитель урона", &g_cfg.dmg_mult_on);
    if (g_cfg.dmg_mult_on) {
        ImGui::SliderFloat("Урон", &g_cfg.dmg_mult, 1.f, 50.f, "x%.1f");
    }
    ImGui::Checkbox("Быстрая стрельба", &g_cfg.rapid_fire);
    if (g_cfg.rapid_fire) {
        ImGui::SliderFloat("Задержка выстрела (с)", &g_cfg.fire_delay, 0.01f, 0.30f, "%.3f");
    }
    ImGui::Checkbox("Бесконечные патроны", &g_cfg.inf_ammo);
    ImGui::SameLine();
    ImGui::Checkbox("Без перезарядки", &g_cfg.no_reload);
    ImGui::Checkbox("Без разброса", &g_cfg.no_spread);
    ImGui::SameLine();
    ImGui::Checkbox("Без отдачи", &g_cfg.no_recoil);
    ImGui::Checkbox("Бесконечные гранаты", &g_cfg.inf_grenades);
}

static void draw_tab_move() {
    ImGui::Checkbox("Speed Hack", &g_cfg.speed_hack);
    if (g_cfg.speed_hack) {
        ImGui::SliderFloat("Скорость", &g_cfg.speed_mult, 1.f, 8.f, "x%.2f");
    }
    ImGui::Checkbox("High Jump", &g_cfg.high_jump);
    if (g_cfg.high_jump) {
        ImGui::SliderFloat("Прыжок", &g_cfg.jump_mult, 1.f, 8.f, "x%.2f");
    }
    ImGui::Checkbox("Полёт / зависание (антигравитация)", &g_cfg.fly);
    if (ImGui::Button("Вверх +3м", ImVec2(150.f, 0.f))) g_pending.action.store(2);
    ImGui::SameLine();
    if (ImGui::Button("Вниз -3м", ImVec2(150.f, 0.f))) g_pending.action.store(3);
    section("Время");
    ImGui::Checkbox("Ускорение времени", &g_cfg.time_scale_on);
    if (g_cfg.time_scale_on) {
        ImGui::SliderFloat("TimeScale", &g_cfg.time_scale, 0.2f, 4.f, "%.2f");
    }
    section("Персонаж");
    if (ImGui::Button("Респавн", ImVec2(180.f, 0.f))) g_pending.action.store(1);
}

static void draw_tab_weapons() {
    ImGui::TextWrapped("Выбери оружие из списка игры и нажми «Выдать». Работает в матче, когда персонаж жив.");

    int count = 0;
    char cur[WEAPON_NAME_LEN];
    std::strcpy(cur, "(нет)");

    pthread_mutex_lock(&g_ui_mtx);
    count = g_weapon_count;
    if (g_cfg.weapon_idx < 0) g_cfg.weapon_idx = 0;
    if (g_cfg.weapon_idx >= count) g_cfg.weapon_idx = count > 0 ? 0 : 0;
    if (count > 0 && g_cfg.weapon_idx < count) {
        std::strncpy(cur, g_weapon_names[g_cfg.weapon_idx], WEAPON_NAME_LEN - 1);
        cur[WEAPON_NAME_LEN - 1] = 0;
    }
    if (ImGui::BeginCombo("Оружие", cur)) {
        for (int i = 0; i < count; i++) {
            bool sel = (i == g_cfg.weapon_idx);
            if (ImGui::Selectable(g_weapon_names[i], sel)) g_cfg.weapon_idx = i;
            if (sel) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    pthread_mutex_unlock(&g_ui_mtx);

    if (count <= 0) {
        ImGui::TextColored(ImVec4(1.f, 0.65f, 0.30f, 1.f), "Список оружия ещё не загружен (нужно зайти в матч).");
    } else {
        if (ImGui::Button("Выдать оружие", ImVec2(220.f, 0.f))) {
            g_pending.give_weapon.store(g_cfg.weapon_idx);
        }
        ImGui::SameLine();
        ImGui::Text("Доступно: %d", count);
    }
}

static void draw_menu(int dispW, int dispH, float s) {
    float w = 760.f * s;
    float h = 840.f * s;
    if (w > dispW - 16.f * s) w = dispW - 16.f * s;
    if (h > dispH - 16.f * s) h = dispH - 16.f * s;
    ImVec2 pos(30.f * s, 78.f * s);
    if (pos.x + w > dispW - 8.f * s) pos.x = dispW - w - 8.f * s;
    if (pos.y + h > dispH - 8.f * s) pos.y = dispH - h - 8.f * s;
    if (pos.x < 0.f) pos.x = 0.f;
    if (pos.y < 0.f) pos.y = 0.f;

    ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
    ImGui::Begin("##cgmod_menu", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);

    ImGui::TextColored(ImVec4(0.50f, 0.76f, 1.00f, 1.00f), "CHICKEN GUN 6.0.31  |  MOD MENU");
    ImGui::SameLine();
    float bw = 110.f * s;
    float avail = ImGui::GetContentRegionAvail().x;
    if (avail > bw) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + avail - bw);
    if (ImGui::Button("Закрыть", ImVec2(bw, 0.f))) {
        g_cfg.menu_open.store(false);
    }
    ImGui::Separator();

    if (ImGui::BeginTabBar("cg_tabs", ImGuiTabBarFlags_None)) {
        if (ImGui::BeginTabItem("Визуал")) { draw_tab_visual(); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Аим")) { draw_tab_aim(); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Бой")) { draw_tab_combat(); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Движение")) { draw_tab_move(); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Оружие")) { draw_tab_weapons(); ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }

    ImGui::Separator();
    ImGui::Text("FPS: %.0f   |   Цель: %s", g_render_fps, g_aim_valid ? g_aim_name : "нет");
    ImGui::End();
}

void draw_frame(int dispW, int dispH) {
    if (dispW <= 0 || dispH <= 0) return;
    float s = (float)dispH / 1080.f;
    if (s < 0.5f) s = 0.5f;

    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    draw_fab(bg, s);

    if (g_cfg.menu_open.load(std::memory_order_relaxed)) {
        draw_menu(dispW, dispH, s);
    }
    if (g_cfg.esp && g_il2cpp_ready) {
        draw_esp(bg, dispW, dispH);
    }
    if (g_cfg.silent_aim) {
        draw_aim_fov(bg, dispW, dispH);
    }
}
