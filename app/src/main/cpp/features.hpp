
// ================================================================================
// Source provider: @imguisource_bot
// Channel: t.me/ImGui_Source_FIXNEY (ImGui Source)
// Channel: t.me/il2cpp_src (shit src 🧨)
// ================================================================================

// Cross-module feature declarations.
#pragma once

#include "config.hpp"

struct ImDrawList;

// ---- Main thread (GIC tick) ----
// Builds ESP snapshot + selects silent-aim target.
void update_esp_and_aim(void* gc, void* ourMotor, void* cam, int screenW, int screenH);

// Silent-aim target (main thread only).
extern bool g_aim_valid;
extern void* g_aim_motor;
extern cg::Vec3 g_aim_point;
extern char g_aim_name[28];

// ---- Render thread ----
// Creates the ImGui context + font atlas once (thread-safe).
bool ensure_imgui_context();
// Feeds touch snapshot into ImGui IO. Call after backend NewFrame, before ImGui::NewFrame.
void ui_prepare(int dispW, int dispH);
// Draws tab + menu + ESP for the current ImGui frame (between NewFrame and Render).
void draw_frame(int dispW, int dispH);
// Draws ESP overlay into the background draw list.
void draw_esp(ImDrawList* dl, int dispW, int dispH);
// Silent-aim rotation for a bullet pivot transform (main thread, inside CreateBullet hook).
bool compute_silent_aim_quat(void* pivotTransform, cg::Vec3 target, cg::Quat* out);
// FOV circle overlay.
void draw_aim_fov(ImDrawList* dl, int dispW, int dispH);

// Embedded font (font_data.cpp)
const unsigned char* get_font_data(int* out_size);

// ---- Hooks ----
bool install_il2cpp_hooks();
bool install_gl_hook();
bool install_vk_hooks();
void uninstall_all_hooks();

// Renders overlay frame data. Defined per renderer.
extern "C" bool g_il2cpp_ready;
