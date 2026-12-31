
// ================================================================================
// --------------------------------------------------
// * Telegram Bot: @imguisource_bot
// * ImGui Source: t.me/ImGui_Source_FIXNEY
// * shit src 🧨: t.me/il2cpp_src
// --------------------------------------------------
// ================================================================================

#pragma once

#include <pthread.h>
#include "config.hpp"

// UI state shared between the main-thread tick (writer) and the render thread (reader).
extern pthread_mutex_t g_ui_mtx;
extern UiState g_ui;
