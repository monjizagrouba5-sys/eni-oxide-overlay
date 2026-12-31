#include <jni.h>
#include <string>
#include <android/log.h>
#include <GLES3/gl3.h>

#include "imgui.h"
#include "backends/imgui_impl_opengl3.h"

#define LOG_TAG "ENI_ImGui"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

// متغيرات التفعيلات (Mod Toggles & Variables)
bool g_ShowMenu = true;
bool g_ToggleESPBox = true;
bool g_ToggleESPSkeleton = false;
bool g_ToggleSleeper = true;
bool g_ToggleSulfurOre = true;
bool g_ToggleAimbot = false;
float g_FovValue = 90.0f;
float g_MaxDistance = 300.0f;

static bool g_ImGuiInitialized = false;

static void EnsureImGuiInitialized() {
    if (g_ImGuiInitialized) return;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr; // منع محاولة الكتابة في ملف ini افتراضي على أندرويد
    io.DisplaySize = ImVec2(1280.0f, 720.0f);

    ImGui::StyleColorsDark();

    if (!ImGui_ImplOpenGL3_Init("#version 300 es")) {
        LOGE("Failed to initialize ImGui OpenGL3 backend");
        return;
    }

    g_ImGuiInitialized = true;
    LOGI("ImGui context and OpenGL3 ES backend initialized");
}

// دالة رسم نافذة الـ ImGui مع الجدول والتبويبات
void RenderImGuiPanel() {
    if (!g_ShowMenu) return;

    ImGui::SetNextWindowSize(ImVec2(550, 400), ImGuiCond_FirstUseEver);
    ImGui::Begin(
        "ENI & LO :: Oxide Panel",
        &g_ShowMenu,
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize
    );

    if (ImGui::BeginTabBar("PanelTabs")) {
        // --- تبويب الرؤية والتتبع (Visuals / ESP) ---
        if (ImGui::BeginTabItem("Visuals")) {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.6f, 1.0f), "ESP & World Features");
            ImGui::Separator();

            ImGui::Checkbox("Enable Box ESP", &g_ToggleESPBox);
            ImGui::Checkbox("Enable Skeleton ESP", &g_ToggleESPSkeleton);
            ImGui::Checkbox("Show Sleepers", &g_ToggleSleeper);
            ImGui::Checkbox("Highlight Sulfur Ore", &g_ToggleSulfurOre);

            ImGui::Spacing();
            ImGui::SliderFloat("Max Distance", &g_MaxDistance, 50.0f, 1000.0f, "%.0f m");
            ImGui::EndTabItem();
        }

        // --- تبويب الآيمبوت والقتال (Combat / Aimbot) ---
        if (ImGui::BeginTabItem("Combat")) {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Aimbot Settings");
            ImGui::Separator();

            ImGui::Checkbox("Enable Aimbot", &g_ToggleAimbot);
            ImGui::SliderFloat("FOV Circle", &g_FovValue, 10.0f, 180.0f, "%.1f deg");
            ImGui::EndTabItem();
        }

        // --- تبويب الجدول الإحصائي (Status Table) ---
        if (ImGui::BeginTabItem("Status Table")) {
            ImGui::Spacing();
            ImGui::Text("Active Features Status Table:");
            ImGui::Separator();

            static ImGuiTableFlags flags =
                ImGuiTableFlags_Borders |
                ImGuiTableFlags_RowBg |
                ImGuiTableFlags_SizingFixedFit;

            if (ImGui::BeginTable("StatusTable", 3, flags)) {
                ImGui::TableSetupColumn("Feature Name", ImGuiTableColumnFlags_WidthFixed, 150.0f);
                ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthFixed, 80.0f);
                ImGui::TableSetupColumn("Description", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableHeadersRow();

                auto addRow = [](const char* name, bool active, const char* desc) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted(name);
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextColored(
                        active ? ImVec4(0.0f, 1.0f, 0.0f, 1.0f) : ImVec4(1.0f, 0.0f, 0.0f, 1.0f),
                        active ? "ACTIVE" : "OFF"
                    );
                    ImGui::TableSetColumnIndex(2);
                    ImGui::TextUnformatted(desc);
                };

                addRow("Box ESP", g_ToggleESPBox, "Renders 2D/3D boxes around players");
                addRow("Skeleton ESP", g_ToggleESPSkeleton, "Draws player bone hierarchy");
                addRow("Sleepers", g_ToggleSleeper, "Shows offline or sleeping players");
                addRow("Sulfur Ore", g_ToggleSulfurOre, "Tracks sulfur nodes across map");
                addRow("Aimbot", g_ToggleAimbot, "Target assist within FOV circle");

                ImGui::EndTable();
            }

            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }

    ImGui::End();
}

extern "C" JNIEXPORT void JNICALL
Java_com_eni_oxide_overlay_OverlayHelper_nativeInit(JNIEnv* env, jobject thiz) {
    (void)env;
    (void)thiz;
    EnsureImGuiInitialized();
    LOGI("ENI & LO ImGui Panel Initialized Successfully!");
}

extern "C" JNIEXPORT void JNICALL
Java_com_eni_oxide_overlay_OverlayHelper_nativeResize(JNIEnv* env, jobject thiz, jint width, jint height) {
    (void)env;
    (void)thiz;
    EnsureImGuiInitialized();
    if (width > 0 && height > 0) {
        ImGui::GetIO().DisplaySize = ImVec2((float)width, (float)height);
        glViewport(0, 0, width, height);
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_eni_oxide_overlay_OverlayHelper_nativeRender(JNIEnv* env, jobject thiz) {
    (void)env;
    (void)thiz;
    EnsureImGuiInitialized();
    if (!g_ImGuiInitialized) return;

    ImGui_ImplOpenGL3_NewFrame();
    ImGui::NewFrame();

    RenderImGuiPanel();

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

extern "C" JNIEXPORT void JNICALL
Java_com_eni_oxide_overlay_OverlayHelper_nativeShutdown(JNIEnv* env, jobject thiz) {
    (void)env;
    (void)thiz;
    if (!g_ImGuiInitialized) return;

    ImGui_ImplOpenGL3_Shutdown();
    ImGui::DestroyContext();
    g_ImGuiInitialized = false;
    LOGI("ImGui context destroyed");
}
