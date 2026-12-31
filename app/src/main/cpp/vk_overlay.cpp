
// ================================================================================
// Источник: @imguisource_bot | ImGui Source: @ImGui_Source_FIXNEY | shit src 🧨: @il2cpp_src
// ================================================================================

// Vulkan overlay path (best-effort): intercepts device/swapchain creation + present.
// Works reliably only when injected before Unity creates its Vulkan device ("Запустить и внедрить").
#include "features.hpp"
#include "log.hpp"

#include <dlfcn.h>
#include <dobby.h>
#include <pthread.h>
#include <vulkan/vulkan.h>

#include "imgui.h"
#include "backends/imgui_impl_vulkan.h"

#include <cstring>

// ---- Real Vulkan functions ----
static PFN_vkGetInstanceProcAddr g_real_gipa = nullptr;
static PFN_vkGetDeviceProcAddr g_real_gdpa = nullptr;
static PFN_vkCreateDevice g_tramp_create_device = nullptr;
static PFN_vkCreateSwapchainKHR g_tramp_create_swapchain = nullptr;
static PFN_vkQueuePresentKHR g_tramp_queue_present = nullptr;
static PFN_vkAcquireNextImageKHR g_tramp_acquire = nullptr;

static PFN_vkQueuePresentKHR g_real_present = nullptr;
static PFN_vkAcquireNextImageKHR g_real_acquire = nullptr;
static PFN_vkCreateSwapchainKHR g_real_create_swapchain = nullptr;

// ---- Captured state ----
struct VkCap {
    VkInstance instance;
    VkPhysicalDevice phys;
    VkDevice device;
    uint32_t queueFamily;
    bool haveQueueFamily;
    VkFormat format;
    VkExtent2D extent;
    uint32_t minImageCount;
    VkSwapchainKHR swapchain;
    bool createInfoValid;
    uint32_t generation;
    // Queue handle -> queue family map (present queue may differ from queue 0).
    VkQueue queues[8];
    uint32_t queueFamilies[8];
    uint32_t queueCount;
};
static VkCap g_cap = {VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, 0, false,
                      VK_FORMAT_UNDEFINED, {0, 0}, 0, VK_NULL_HANDLE, false, 0,
                      {}, {}, 0};

static uint32_t family_for_queue(VkQueue q) {
    for (uint32_t i = 0; i < g_cap.queueCount && i < 8; i++) {
        if (g_cap.queues[i] == q) return g_cap.queueFamilies[i];
    }
    return g_cap.queueFamily;
}

// ---- Overlay resources ----
struct VkOverlay {
    bool active;
    bool imguiBackendInited;
    VkRenderPass renderPass;
    VkCommandPool cmdPool;
    VkCommandBuffer cmd;
    VkFramebuffer fb[8];
    VkImageView view[8];
    VkImage images[8];
    uint32_t imageCount;
    VkExtent2D extent;
    VkFormat format;
    VkSwapchainKHR builtSc;
    uint32_t builtGen;
};
static VkOverlay g_ov = {};

static pthread_mutex_t g_vk_mtx = PTHREAD_MUTEX_INITIALIZER;
static bool g_vkFatalLogged = false;

// Exported thunk addresses we hooked (values returned by the loader's gdpa for
// WSI commands can point back at these, i.e. at our own hooks).
static void* g_exp_gipa = nullptr;
static void* g_exp_gdpa = nullptr;
static void* g_exp_create_device = nullptr;
static void* g_exp_swapchain = nullptr;
static void* g_exp_acquire = nullptr;
static void* g_exp_present = nullptr;

// Always prefer the Dobby trampoline: it runs the original function body and
// never re-enters our hook. The pointer returned by the loader's
// vkGetDeviceProcAddr may be the (now hooked) exported thunk itself.
static inline PFN_vkQueuePresentKHR real_present() {
    return g_tramp_queue_present ? g_tramp_queue_present : g_real_present;
}

// ---- Forward declarations ----
static VkResult VKAPI_CALL hook_queue_present(VkQueue queue, const VkPresentInfoKHR* pPresentInfo);
static VkResult VKAPI_CALL hook_acquire(VkDevice device, VkSwapchainKHR swapchain, uint64_t timeout,
                                        VkSemaphore semaphore, VkFence fence, uint32_t* pImageIndex);
static VkResult VKAPI_CALL hook_create_swapchain(VkDevice device, const VkSwapchainCreateInfoKHR* pCreateInfo,
                                                 const VkAllocationCallbacks* pAllocator, VkSwapchainKHR* pSwapchain);
static VkResult VKAPI_CALL hook_create_device(VkPhysicalDevice physicalDevice, const VkDeviceCreateInfo* pCreateInfo,
                                              const VkAllocationCallbacks* pAllocator, VkDevice* pDevice);
static PFN_vkVoidFunction VKAPI_CALL hook_gipa(VkInstance instance, const char* pName);
static PFN_vkVoidFunction VKAPI_CALL hook_gdpa(VkDevice device, const char* pName);

static VkResult VKAPI_CALL hook_create_swapchain_impl(VkDevice device,
                                                      const VkSwapchainCreateInfoKHR* pCreateInfo,
                                                      const VkAllocationCallbacks* pAllocator,
                                                      VkSwapchainKHR* pSwapchain);

// ---- Destroy / rebuild ----
static void vk_destroy_overlay(VkDevice dev) {
    if (!dev) return;
    vkDeviceWaitIdle(dev);
    if (g_ov.imguiBackendInited) {
        if (ImGui::GetCurrentContext()) ImGui_ImplVulkan_Shutdown();
        g_ov.imguiBackendInited = false;
    }
    for (uint32_t i = 0; i < g_ov.imageCount && i < 8; i++) {
        if (g_ov.fb[i]) vkDestroyFramebuffer(dev, g_ov.fb[i], nullptr);
        if (g_ov.view[i]) vkDestroyImageView(dev, g_ov.view[i], nullptr);
        g_ov.fb[i] = VK_NULL_HANDLE;
        g_ov.view[i] = VK_NULL_HANDLE;
    }
    if (g_ov.cmdPool) vkDestroyCommandPool(dev, g_ov.cmdPool, nullptr);
    if (g_ov.renderPass) vkDestroyRenderPass(dev, g_ov.renderPass, nullptr);
    g_ov.cmdPool = VK_NULL_HANDLE;
    g_ov.renderPass = VK_NULL_HANDLE;
    g_ov.cmd = VK_NULL_HANDLE;
    g_ov.imageCount = 0;
    g_ov.active = false;
}

static void vk_check_result(VkResult err) {
    if (err < 0) LOGE("Vulkan backend error: %d", (int)err);
}

static bool vk_rebuild(VkDevice dev, VkQueue queue, VkSwapchainKHR sc) {
    if (!dev || !queue || !sc || !g_cap.phys || !g_cap.haveQueueFamily) return false;
    if (g_ov.active || g_ov.imguiBackendInited) vk_destroy_overlay(dev);

    uint32_t cnt = 0;
    if (vkGetSwapchainImagesKHR(dev, sc, &cnt, nullptr) != VK_SUCCESS || cnt < 2 || cnt > 8) {
        LOGE("vkGetSwapchainImagesKHR count failed: %u", cnt);
        return false;
    }
    VkImage imgs[8];
    if (vkGetSwapchainImagesKHR(dev, sc, &cnt, imgs) != VK_SUCCESS) return false;
    if (g_cap.format == VK_FORMAT_UNDEFINED || g_cap.extent.width == 0 || g_cap.extent.height == 0) {
        LOGE("swapchain format/extent unknown");
        return false;
    }

    bool ok = true;
    VkImageView views[8] = {};
    VkFramebuffer fbs[8] = {};
    for (uint32_t i = 0; i < cnt && ok; i++) {
        VkImageViewCreateInfo ivc = {};
        ivc.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        ivc.image = imgs[i];
        ivc.viewType = VK_IMAGE_VIEW_TYPE_2D;
        ivc.format = g_cap.format;
        ivc.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        ivc.subresourceRange.levelCount = 1;
        ivc.subresourceRange.layerCount = 1;
        if (vkCreateImageView(dev, &ivc, nullptr, &views[i]) != VK_SUCCESS) { ok = false; break; }
    }

    VkRenderPass rp = VK_NULL_HANDLE;
    if (ok) {
        VkAttachmentDescription att = {};
        att.format = g_cap.format;
        att.samples = VK_SAMPLE_COUNT_1_BIT;
        att.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        att.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        VkAttachmentReference ref = {};
        ref.attachment = 0;
        ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

        VkSubpassDescription sub = {};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &ref;

        VkSubpassDependency dep = {};
        dep.srcSubpass = 0;
        dep.dstSubpass = VK_SUBPASS_EXTERNAL;
        dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstStageMask = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
        dep.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        dep.dstAccessMask = 0;

        VkRenderPassCreateInfo rpci = {};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = 1;
        rpci.pAttachments = &att;
        rpci.subpassCount = 1;
        rpci.pSubpasses = &sub;
        rpci.dependencyCount = 1;
        rpci.pDependencies = &dep;
        if (vkCreateRenderPass(dev, &rpci, nullptr, &rp) != VK_SUCCESS) ok = false;
    }

    for (uint32_t i = 0; i < cnt && ok; i++) {
        VkFramebufferCreateInfo fbc = {};
        fbc.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbc.renderPass = rp;
        fbc.attachmentCount = 1;
        fbc.pAttachments = &views[i];
        fbc.width = g_cap.extent.width;
        fbc.height = g_cap.extent.height;
        fbc.layers = 1;
        if (vkCreateFramebuffer(dev, &fbc, nullptr, &fbs[i]) != VK_SUCCESS) { ok = false; break; }
    }

    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    if (ok) {
        VkCommandPoolCreateInfo cpc = {};
        cpc.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        cpc.queueFamilyIndex = family_for_queue(queue);
        cpc.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        if (vkCreateCommandPool(dev, &cpc, nullptr, &pool) != VK_SUCCESS) ok = false;
    }
    if (ok) {
        VkCommandBufferAllocateInfo cba = {};
        cba.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        cba.commandPool = pool;
        cba.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cba.commandBufferCount = 1;
        if (vkAllocateCommandBuffers(dev, &cba, &cmd) != VK_SUCCESS) ok = false;
    }

    if (ok) {
        if (!ensure_imgui_context()) ok = false;
    }
    if (ok) {
        ImGui_ImplVulkan_InitInfo ii = {};
        ii.ApiVersion = VK_API_VERSION_1_0;
        ii.Instance = g_cap.instance;
        ii.PhysicalDevice = g_cap.phys;
        ii.Device = dev;
        ii.QueueFamily = g_cap.queueFamily;
        ii.Queue = queue;
        ii.DescriptorPool = VK_NULL_HANDLE;
        ii.DescriptorPoolSize = 16;
        ii.RenderPass = rp;
        ii.MinImageCount = 2;
        ii.ImageCount = cnt;
        ii.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
        ii.Subpass = 0;
        ii.CheckVkResultFn = vk_check_result;
        if (!ImGui_ImplVulkan_Init(&ii)) ok = false;
    }

    if (!ok) {
        if (g_ov.imguiBackendInited) {
            ImGui_ImplVulkan_Shutdown();
            g_ov.imguiBackendInited = false;
        }
        for (uint32_t i = 0; i < cnt && i < 8; i++) {
            if (fbs[i]) vkDestroyFramebuffer(dev, fbs[i], nullptr);
            if (views[i]) vkDestroyImageView(dev, views[i], nullptr);
        }
        if (pool) vkDestroyCommandPool(dev, pool, nullptr);
        if (rp) vkDestroyRenderPass(dev, rp, nullptr);
        LOGE("Vulkan overlay rebuild failed");
        return false;
    }

    for (uint32_t i = 0; i < cnt; i++) {
        g_ov.view[i] = views[i];
        g_ov.fb[i] = fbs[i];
        g_ov.images[i] = imgs[i];
    }
    g_ov.imageCount = cnt;
    g_ov.extent = g_cap.extent;
    g_ov.format = g_cap.format;
    g_ov.renderPass = rp;
    g_ov.cmdPool = pool;
    g_ov.cmd = cmd;
    g_ov.builtSc = sc;
    g_ov.builtGen = g_cap.generation;
    g_ov.active = true;
    g_ov.imguiBackendInited = true;
    LOGI("Vulkan overlay built: %ux%u fmt=%d images=%u", g_ov.extent.width, g_ov.extent.height,
         (int)g_ov.format, cnt);
    return true;
}

static void vk_image_barrier(VkCommandBuffer cmd, VkImage img, VkImageLayout oldL, VkImageLayout newL,
                             VkAccessFlags srcA, VkAccessFlags dstA, VkPipelineStageFlags srcS,
                             VkPipelineStageFlags dstS) {
    VkImageMemoryBarrier b = {};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcAccessMask = srcA;
    b.dstAccessMask = dstA;
    b.oldLayout = oldL;
    b.newLayout = newL;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    b.subresourceRange.levelCount = 1;
    b.subresourceRange.layerCount = 1;
    vkCmdPipelineBarrier(cmd, srcS, dstS, 0, 0, nullptr, 0, nullptr, 1, &b);
}

static int g_frameNo = 0;
static int g_presentCalls = 0;

static bool vk_render_frame(VkQueue queue, uint32_t imgIdx) {
    if (!g_ov.active || imgIdx >= g_ov.imageCount) return false;
    if (!ImGui::GetCurrentContext()) return false;
    VkDevice dev = g_cap.device;
    g_frameNo++;
    bool vb = g_frameNo <= 6;
    if (vb) LOGI("vk frame %d: enter img=%u/%u q=%p", g_frameNo, imgIdx, g_ov.imageCount, (void*)queue);

    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2((float)g_ov.extent.width, (float)g_ov.extent.height);
    io.DisplayFramebufferScale = ImVec2(1.f, 1.f);
    ImGui_ImplVulkan_NewFrame();
    if (vb) LOGI("vk frame %d: backend NewFrame ok", g_frameNo);
    ui_prepare((int)g_ov.extent.width, (int)g_ov.extent.height);
    ImGui::NewFrame();
    draw_frame((int)g_ov.extent.width, (int)g_ov.extent.height);
    ImGui::Render();
    if (vb) LOGI("vk frame %d: imgui render ok", g_frameNo);

    VkCommandBuffer cmd = g_ov.cmd;
    // Previous frame's submit must be finished before resetting its command pool.
    vkQueueWaitIdle(queue);
    vkResetCommandPool(dev, g_ov.cmdPool, 0);
    VkCommandBufferBeginInfo bi = {};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(cmd, &bi) != VK_SUCCESS) return false;
    if (vb) LOGI("vk frame %d: cmd begin ok", g_frameNo);

    vk_image_barrier(cmd, g_ov.images[imgIdx], VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                     VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                     VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);

    VkRenderPassBeginInfo rpbi = {};
    rpbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rpbi.renderPass = g_ov.renderPass;
    rpbi.framebuffer = g_ov.fb[imgIdx];
    rpbi.renderArea.offset.x = 0;
    rpbi.renderArea.offset.y = 0;
    rpbi.renderArea.extent = g_ov.extent;
    vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
    if (vb) LOGI("vk frame %d: renderpass begin ok", g_frameNo);
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmd);
    if (vb) LOGI("vk frame %d: drawdata ok", g_frameNo);
    // RenderPass finalLayout is already VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    // no extra barrier is needed (and a mismatched oldLayout would be invalid).
    vkCmdEndRenderPass(cmd);

    if (vkEndCommandBuffer(cmd) != VK_SUCCESS) return false;
    if (vb) LOGI("vk frame %d: cmd end, submitting", g_frameNo);

    VkSubmitInfo si = {};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    VkResult sr = vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE);
    if (vb) LOGI("vk frame %d: submit=%d", g_frameNo, (int)sr);
    if (sr == VK_SUCCESS) vkQueueWaitIdle(queue);
    if (vb) LOGI("vk frame %d: done", g_frameNo);
    return sr == VK_SUCCESS;
}

// ---- Hook implementations ----
static VkResult VKAPI_CALL hook_create_device(VkPhysicalDevice physicalDevice, const VkDeviceCreateInfo* pCreateInfo,
                                              const VkAllocationCallbacks* pAllocator, VkDevice* pDevice) {
    PFN_vkCreateDevice real = g_tramp_create_device;
    if (!real && g_real_gipa && g_cap.instance)
        real = (PFN_vkCreateDevice)g_real_gipa(g_cap.instance, "vkCreateDevice");
    if (!real) return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r = real(physicalDevice, pCreateInfo, pAllocator, pDevice);
    if (r == VK_SUCCESS && pDevice) {
        g_cap.phys = physicalDevice;
        g_cap.device = *pDevice;
        g_cap.queueCount = 0;
        g_cap.haveQueueFamily = false;
        if (pCreateInfo) {
            for (uint32_t qi = 0; qi < pCreateInfo->queueCreateInfoCount && qi < 8; qi++) {
                const VkDeviceQueueCreateInfo& qci = pCreateInfo->pQueueCreateInfos[qi];
                if (qi == 0) {
                    g_cap.queueFamily = qci.queueFamilyIndex;
                    g_cap.haveQueueFamily = true;
                }
                for (uint32_t j = 0; j < qci.queueCount && g_cap.queueCount < 8; j++) {
                    VkQueue q = VK_NULL_HANDLE;
                    vkGetDeviceQueue(*pDevice, qci.queueFamilyIndex, j, &q);
                    if (q) {
                        g_cap.queues[g_cap.queueCount] = q;
                        g_cap.queueFamilies[g_cap.queueCount] = qci.queueFamilyIndex;
                        g_cap.queueCount++;
                    }
                }
            }
        }
        LOGI("vkCreateDevice: dev=%p phys=%p qfam=%u queues=%u", (void*)*pDevice, (void*)physicalDevice,
             g_cap.queueFamily, g_cap.queueCount);
    }
    return r;
}

static VkResult VKAPI_CALL hook_create_swapchain_impl(VkDevice device,
                                                      const VkSwapchainCreateInfoKHR* pCreateInfo,
                                                      const VkAllocationCallbacks* pAllocator,
                                                      VkSwapchainKHR* pSwapchain) {
    PFN_vkCreateSwapchainKHR real = g_tramp_create_swapchain ? g_tramp_create_swapchain : g_real_create_swapchain;
    if (!real && g_real_gdpa && device)
        real = (PFN_vkCreateSwapchainKHR)g_real_gdpa(device, "vkCreateSwapchainKHR");
    if (!real) return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r = real(device, pCreateInfo, pAllocator, pSwapchain);
    if (r == VK_SUCCESS && pCreateInfo && pSwapchain) {
        g_cap.device = device;
        g_cap.format = pCreateInfo->imageFormat;
        g_cap.extent = pCreateInfo->imageExtent;
        g_cap.minImageCount = pCreateInfo->minImageCount;
        g_cap.swapchain = *pSwapchain;
        g_cap.createInfoValid = true;
        g_cap.generation++;
        LOGI("vkCreateSwapchainKHR: sc=%p fmt=%d %ux%u min=%u gen=%u", (void*)*pSwapchain,
             (int)pCreateInfo->imageFormat, pCreateInfo->imageExtent.width, pCreateInfo->imageExtent.height,
             pCreateInfo->minImageCount, g_cap.generation);
    }
    return r;
}

static VkResult VKAPI_CALL hook_create_swapchain(VkDevice device, const VkSwapchainCreateInfoKHR* pCreateInfo,
                                                 const VkAllocationCallbacks* pAllocator, VkSwapchainKHR* pSwapchain) {
    return hook_create_swapchain_impl(device, pCreateInfo, pAllocator, pSwapchain);
}

static VkResult VKAPI_CALL hook_acquire(VkDevice device, VkSwapchainKHR swapchain, uint64_t timeout,
                                        VkSemaphore semaphore, VkFence fence, uint32_t* pImageIndex) {
    static int acqNo = 0;
    int an = ++acqNo;
    PFN_vkAcquireNextImageKHR real = g_tramp_acquire ? g_tramp_acquire : g_real_acquire;
    if (!real && g_real_gdpa && device) real = (PFN_vkAcquireNextImageKHR)g_real_gdpa(device, "vkAcquireNextImageKHR");
    if (device) { g_cap.device = device; g_cap.swapchain = swapchain; }
    VkResult ar = real ? real(device, swapchain, timeout, semaphore, fence, pImageIndex) : VK_ERROR_INITIALIZATION_FAILED;
    if (an <= 6) LOGI("acquire #%d: real=%p -> %d img=%d", an, (void*)real, (int)ar,
                      pImageIndex ? (int)*pImageIndex : -1);
    return ar;
}

static VkResult VKAPI_CALL hook_queue_present(VkQueue queue, const VkPresentInfoKHR* pPresentInfo) {
    PFN_vkQueuePresentKHR real = real_present();
    if (!real) {
        if (g_real_gdpa && g_cap.device) {
            g_real_present = (PFN_vkQueuePresentKHR)g_real_gdpa(g_cap.device, "vkQueuePresentKHR");
            real = real_present();
        }
        if (!real) return VK_SUCCESS;
    }
    // Re-entrancy guard: if the "real" path somehow routes back into the hooked
    // export, skip the overlay and just present.
    static thread_local int t_depth = 0;
    if (t_depth > 0) {
        static bool reLogged = false;
        if (!reLogged) { reLogged = true; LOGI("present re-entered (depth=%d) via real=%p", t_depth, (void*)real); }
        return real(queue, pPresentInfo);
    }
    t_depth++;
    int pc = ++g_presentCalls;
    bool pvb = pc <= 4;
    if (pPresentInfo && pPresentInfo->swapchainCount > 0 && g_cap.device && g_cap.createInfoValid &&
        g_cap.haveQueueFamily) {
        VkSwapchainKHR sc = pPresentInfo->pSwapchains[0];
        uint32_t imgIdx = pPresentInfo->pImageIndices[0];
        if (pvb) LOGI("present #%d: sc=%p img=%u active=%d gen=%u", pc, (void*)sc, imgIdx, (int)g_ov.active,
                      g_cap.generation);
        bool initFailed = false;
        pthread_mutex_lock(&g_vk_mtx);
        if (!g_ov.active || g_ov.builtSc != sc || g_ov.builtGen != g_cap.generation) {
            if (!vk_rebuild(g_cap.device, queue, sc)) initFailed = true;
        }
        if (g_ov.active && !initFailed) {
            vk_render_frame(queue, imgIdx);
        }
        pthread_mutex_unlock(&g_vk_mtx);
        if (initFailed && !g_vkFatalLogged) {
            g_vkFatalLogged = true;
            LOGE("Vulkan overlay unavailable for this swapchain (format/extent?)");
        }
        if (pvb) LOGI("present #%d: overlay done, calling real", pc);
    } else if (pvb) {
        LOGI("present #%d: skipped (info=%p scCount=%u dev=%p valid=%d qf=%d)", pc, (void*)pPresentInfo,
              pPresentInfo ? pPresentInfo->swapchainCount : 0, g_cap.device, (int)g_cap.createInfoValid,
              (int)g_cap.haveQueueFamily);
    }
    VkResult pr = real(queue, pPresentInfo);
    if (pvb) LOGI("present #%d: real -> %d", pc, (int)pr);
    t_depth--;
    return pr;
}

static PFN_vkVoidFunction VKAPI_CALL hook_gipa(VkInstance instance, const char* pName) {
    if (instance) g_cap.instance = instance;
    if (pName) {
        static int s_gipaLog = 0;
        if (s_gipaLog < 4) { s_gipaLog++; LOGI("vkGetInstanceProcAddr(%p, %s)", (void*)instance, pName); }
        if (!strcmp(pName, "vkGetInstanceProcAddr")) return (PFN_vkVoidFunction)hook_gipa;
        if (!strcmp(pName, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)hook_gdpa;
        if (!strcmp(pName, "vkCreateDevice")) return (PFN_vkVoidFunction)hook_create_device;
        // Some engines resolve device-level WSI commands through the instance
        // dispatcher instead of vkGetDeviceProcAddr; intercept both paths.
        if (!strcmp(pName, "vkCreateSwapchainKHR")) return (PFN_vkVoidFunction)hook_create_swapchain;
        if (!strcmp(pName, "vkAcquireNextImageKHR")) return (PFN_vkVoidFunction)hook_acquire;
        if (!strcmp(pName, "vkQueuePresentKHR")) return (PFN_vkVoidFunction)hook_queue_present;
    }
    return g_real_gipa ? g_real_gipa(instance, pName) : nullptr;
}

static PFN_vkVoidFunction VKAPI_CALL hook_gdpa(VkDevice device, const char* pName) {
    PFN_vkVoidFunction fn = g_real_gdpa ? g_real_gdpa(device, pName) : nullptr;
    if (device) g_cap.device = device;
    if (!pName) return fn;
    if (!strcmp(pName, "vkQueuePresentKHR")) {
        static bool l = false;
        if (!l) { l = true; LOGI("gdpa present: fn=%p export=%p tramp=%p", (void*)fn, g_exp_present, (void*)g_tramp_queue_present); }
        if (fn && (void*)fn != g_exp_present) g_real_present = (PFN_vkQueuePresentKHR)fn;
        return (PFN_vkVoidFunction)hook_queue_present;
    }
    if (!strcmp(pName, "vkAcquireNextImageKHR")) {
        static bool l = false;
        if (!l) { l = true; LOGI("gdpa acquire: fn=%p export=%p tramp=%p", (void*)fn, g_exp_acquire, (void*)g_tramp_acquire); }
        if (fn && (void*)fn != g_exp_acquire) g_real_acquire = (PFN_vkAcquireNextImageKHR)fn;
        return (PFN_vkVoidFunction)hook_acquire;
    }
    if (!strcmp(pName, "vkCreateSwapchainKHR")) {
        static bool l = false;
        if (!l) { l = true; LOGI("gdpa swapchain: fn=%p export=%p tramp=%p", (void*)fn, g_exp_swapchain, (void*)g_tramp_create_swapchain); }
        if (fn && (void*)fn != g_exp_swapchain) g_real_create_swapchain = (PFN_vkCreateSwapchainKHR)fn;
        return (PFN_vkVoidFunction)hook_create_swapchain;
    }
    return fn;
}

// ---- Install ----
static void* vk_sym(void* lib, const char* name) {
    void* s = lib ? dlsym(lib, name) : nullptr;
    if (!s) s = dlsym(RTLD_DEFAULT, name);
    return s;
}

static int vk_hook_one(void* sym, void* hook, void** tramp, const char* name) {
    if (!sym) {
        LOGE("vkHook: %s not found", name);
        return 0;
    }
    int r = DobbyHook(sym, hook, tramp);
    if (r == 0) {
        LOGI("vkHook: %s @%p ok tramp=%p", name, sym, *tramp);
        return 1;
    }
    LOGE("vkHook: %s @%p failed r=%d", name, sym, r);
    return 0;
}

bool install_vk_hooks() {
    static bool installed = false;
    if (installed) return true;
    static bool missingLogged = false;
    void* lib = dlopen("libvulkan.so", RTLD_NOW | RTLD_NOLOAD);
    if (!lib) lib = dlopen("libvulkan.so", RTLD_NOW);
    if (!lib) {
        if (!missingLogged) {
            missingLogged = true;
            LOGI("libvulkan.so not available (game probably uses OpenGL ES)");
        }
        return false;
    }

    void* p_gipa = vk_sym(lib, "vkGetInstanceProcAddr");
    void* p_gdpa = vk_sym(lib, "vkGetDeviceProcAddr");
    void* p_cd = vk_sym(lib, "vkCreateDevice");
    void* p_cs = vk_sym(lib, "vkCreateSwapchainKHR");
    void* p_ac = vk_sym(lib, "vkAcquireNextImageKHR");
    void* p_pr = vk_sym(lib, "vkQueuePresentKHR");
    // Publish export addresses before hooking (another game thread may race).
    g_exp_gipa = p_gipa;
    g_exp_gdpa = p_gdpa;
    g_exp_create_device = p_cd;
    g_exp_swapchain = p_cs;
    g_exp_acquire = p_ac;
    g_exp_present = p_pr;

    int ok = 0;
    ok += vk_hook_one(p_gipa, (void*)hook_gipa, (void**)&g_real_gipa, "vkGetInstanceProcAddr");
    ok += vk_hook_one(p_gdpa, (void*)hook_gdpa, (void**)&g_real_gdpa, "vkGetDeviceProcAddr");
    ok += vk_hook_one(p_cd, (void*)hook_create_device, (void**)&g_tramp_create_device, "vkCreateDevice");
    ok += vk_hook_one(p_cs, (void*)hook_create_swapchain, (void**)&g_tramp_create_swapchain, "vkCreateSwapchainKHR");
    ok += vk_hook_one(p_ac, (void*)hook_acquire, (void**)&g_tramp_acquire, "vkAcquireNextImageKHR");
    ok += vk_hook_one(p_pr, (void*)hook_queue_present, (void**)&g_tramp_queue_present, "vkQueuePresentKHR");
    installed = ok > 0;
    LOGI("Vulkan hooks installed: %d/6 (lib=%p) trapPresent=%p", ok, lib, (void*)g_tramp_queue_present);
    return installed;
}
