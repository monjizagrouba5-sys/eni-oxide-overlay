
// ================================================================================
// >> TG BOT: @imguisource_bot
// >> CHANNEL: @ImGui_Source_FIXNEY (ImGui Source)
// >> BACKUP: @il2cpp_src (shit src 🧨)
// ================================================================================

// Library entry point: hooks renderers, waits for libil2cpp.so, installs IL2CPP hooks.
#include "features.hpp"
#include "il2cpp.hpp"
#include "log.hpp"

#include <pthread.h>
#include <unistd.h>
#include <cstdio>

extern "C" bool g_il2cpp_ready = false;

static pthread_mutex_t g_boot_mtx = PTHREAD_MUTEX_INITIALIZER;

static void try_install_il2cpp() {
    pthread_mutex_lock(&g_boot_mtx);
    if (!g_il2cpp_ready) {
        if (cg::init_il2cpp()) {
            LOGI("libil2cpp base = %p", (void*)cg::g_base);
            install_il2cpp_hooks();
        }
    }
    pthread_mutex_unlock(&g_boot_mtx);
}

static void* bootstrap_thread(void*) {
    // Give the process a moment when injected very early during app startup.
    usleep(5000);

    LOGI("bootstrap: installing render hooks");
    bool gl_ok = false;
    bool vk_ok = false;

    // Early injection happens while the app is still starting; both the graphics
    // libraries and libil2cpp.so may appear later. Retry for up to ~90 seconds.
    for (int i = 0; i < 1800; i++) {
        if (!gl_ok && i < 400) gl_ok = install_gl_hook();
        if (!vk_ok && i < 400) vk_ok = install_vk_hooks();
        if (!g_il2cpp_ready) try_install_il2cpp();
        if (g_il2cpp_ready && (gl_ok || vk_ok || i >= 400)) break;
        usleep(50000);
    }
    if (g_il2cpp_ready) {
        LOGI("bootstrap: ready (gl=%d vk=%d)", (int)gl_ok, (int)vk_ok);
    } else {
        LOGE("bootstrap: timed out waiting for libil2cpp.so (gl=%d vk=%d)", (int)gl_ok, (int)vk_ok);
    }
    return nullptr;
}

__attribute__((constructor)) static void cgmod_entry() {
    LOGI("libcheat.so loaded, pid=%d", (int)getpid());
    pthread_t th;
    if (pthread_create(&th, nullptr, bootstrap_thread, nullptr) == 0) {
        pthread_detach(th);
    } else {
        bootstrap_thread(nullptr);
    }
}

void uninstall_all_hooks() {}
