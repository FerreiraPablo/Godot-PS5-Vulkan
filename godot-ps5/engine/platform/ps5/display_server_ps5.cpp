// SPDX-License-Identifier: MIT
// Native Godot DisplayServerPS5 supporting Vulkan (RADV) and GLES3 (ps5-opengl).
#include "display_server_ps5.h"

#include "core/error/error_macros.h"
#include "core/os/memory.h"
#include "servers/rendering/dummy/rasterizer_dummy.h"
#include <cstdio>

#ifdef VULKAN_ENABLED
#include "servers/rendering/renderer_rd/renderer_compositor_rd.h"
extern "C" int sceSystemServiceHideSplashScreen(void);
#endif

#ifdef GODOT_PS5_NATIVE_GLES3
#include "drivers/gles3/rasterizer_gles3.h"
#include "graphics_hooks_ps5.h"
#include <platform_egl.h>
static GodotPS5GraphicsHooks ps5_graphics = {};
extern "C" void godot_ps5_set_graphics_hooks(const GodotPS5GraphicsHooks *hooks) {
    ps5_graphics = hooks ? *hooks : GodotPS5GraphicsHooks{};
}
#endif

#if defined(GODOT_PS5_NATIVE_GLES3) || defined(VULKAN_ENABLED)
bool DisplayServerPS5::context_ready = false;
#endif

Vector<String> DisplayServerPS5::get_rendering_drivers_func() {
    Vector<String> drivers;
#ifdef VULKAN_ENABLED
    drivers.push_back("vulkan");
#endif
#ifdef GODOT_PS5_NATIVE_GLES3
    drivers.push_back("opengl3");
#endif
#if !defined(VULKAN_ENABLED) && !defined(GODOT_PS5_NATIVE_GLES3)
    drivers.push_back("dummy");
#endif
    return drivers;
}

DisplayServer *DisplayServerPS5::create_func(
        const String &p_rendering_driver,
        DisplayServerEnums::WindowMode p_mode,
        DisplayServerEnums::VSyncMode p_vsync_mode,
        uint32_t p_flags,
        const Vector2i *p_position,
        const Vector2i &p_resolution,
        int p_screen,
        DisplayServerEnums::Context p_context,
        int64_t p_parent_window,
        Error &r_error) {
    (void)p_mode; (void)p_flags; (void)p_position; (void)p_resolution; (void)p_screen; (void)p_context; (void)p_parent_window;

#ifdef VULKAN_ENABLED
    if (p_rendering_driver == "vulkan") {
        std::fprintf(stderr, "[GodotPS5 VK] DisplayServerPS5::create_func(vulkan)\n");
        std::fflush(stderr);
        DisplayServerPS5 *ds = memnew(DisplayServerPS5);
        ds->rendering_context = memnew(RenderingContextDriverVulkanPS5);
        if (ds->rendering_context->initialize() != OK) {
            ERR_PRINT("[GodotPS5 VK] Failed to initialize RenderingContextDriverVulkanPS5.");
            memdelete(ds);
            r_error = ERR_CANT_CREATE;
            return nullptr;
        }
        RenderingContextDriverVulkanPS5::WindowPlatformData wpd;
        wpd.width = 1920;
        wpd.height = 1080;
        if (ds->rendering_context->window_create(DisplayServerEnums::MAIN_WINDOW_ID, &wpd) != OK) {
            ERR_PRINT("[GodotPS5 VK] Failed to create Vulkan VK_KHR_display window.");
            memdelete(ds);
            r_error = ERR_CANT_CREATE;
            return nullptr;
        }
        ds->display_size = Size2i(int(wpd.actual_width), int(wpd.actual_height));
        ds->rendering_context->window_set_size(DisplayServerEnums::MAIN_WINDOW_ID, ds->display_size.width, ds->display_size.height);
        ds->rendering_context->window_set_vsync_mode(DisplayServerEnums::MAIN_WINDOW_ID, p_vsync_mode);

        ds->rendering_device = memnew(RenderingDevice);
        if (ds->rendering_device->initialize(ds->rendering_context, DisplayServerEnums::MAIN_WINDOW_ID) != OK) {
            ERR_PRINT("[GodotPS5 VK] Failed to initialize RenderingDevice.");
            memdelete(ds->rendering_device);
            ds->rendering_device = nullptr;
            memdelete(ds);
            r_error = ERR_CANT_CREATE;
            return nullptr;
        }
        ds->rendering_device->screen_create(DisplayServerEnums::MAIN_WINDOW_ID);
        RendererCompositorRD::make_current();
        context_ready = true;
        sceSystemServiceHideSplashScreen();
        std::fprintf(stderr, "[GodotPS5 VK] DISPLAY_SERVER_PS5_VULKAN_READY %dx%d\n",
                ds->display_size.width, ds->display_size.height);
        std::fflush(stderr);
        r_error = OK;
        return ds;
    }
#endif

#ifdef GODOT_PS5_NATIVE_GLES3
    if (p_rendering_driver == "opengl3") {
        if (!ps5_graphics.open || !ps5_graphics.swap ||
                !ps5_graphics.close || !ps5_graphics.get_gl_proc) {
            r_error = ERR_UNAVAILABLE;
            ERR_PRINT("[GodotPS5 GLES3] EGL_HOOKS_MISSING");
            return nullptr;
        }
        if (!ps5_graphics.open(1920, 1080)) {
            r_error = ERR_CANT_CREATE;
            ERR_PRINT("[GodotPS5 GLES3] EGL_OPEN_FAILED");
            return nullptr;
        }
        glad_eglGetProcAddress = reinterpret_cast<PFNEGLGETPROCADDRESSPROC>(
                ps5_graphics.get_gl_proc);
        context_ready = true;
        RasterizerGLES3::make_current(true); // Mesa PS5 AGC: OpenGL 4.6 Core
        std::fprintf(stderr, "[GodotPS5 GLES3] DISPLAY_SERVER_PS5_EGL_READY\n");
        r_error = OK;
        return memnew(DisplayServerPS5);
    }
#endif

#if !defined(VULKAN_ENABLED) && !defined(GODOT_PS5_NATIVE_GLES3)
    if (!p_rendering_driver.is_empty() && p_rendering_driver != "dummy") {
        r_error = ERR_UNAVAILABLE;
        ERR_PRINT("PS5 DisplayServer: no graphical backend enabled; refusing non-dummy renderer.");
        return nullptr;
    }
    r_error = OK;
    RasterizerDummy::make_current();
    print_line("[GodotPS5] DISPLAY_SERVER_PS5_DUMMY_REGISTERED_NO_VIDEO");
    return memnew(DisplayServerPS5);
#else
    r_error = ERR_UNAVAILABLE;
    ERR_PRINT("PS5 DisplayServer: unsupported rendering driver requested.");
    return nullptr;
#endif
}

Vector<DisplayServerEnums::WindowID> DisplayServerPS5::get_window_list() const {
    Vector<DisplayServerEnums::WindowID> windows;
    windows.push_back(DisplayServerEnums::MAIN_WINDOW_ID);
    return windows;
}

void DisplayServerPS5::register_ps5_driver() {
    DisplayServer::register_create_function("ps5", create_func, get_rendering_drivers_func);
}

#ifdef GODOT_PS5_NATIVE_GLES3
void DisplayServerPS5::swap_buffers() {
    if (!context_ready || !ps5_graphics.swap) {
        return;
    }
    if (!ps5_graphics.swap()) {
        ERR_PRINT("[GodotPS5 GLES3] EGL_SWAP_FAILED");
        context_ready = false;
    }
}
#endif

#if defined(GODOT_PS5_NATIVE_GLES3) || defined(VULKAN_ENABLED)
DisplayServerPS5::~DisplayServerPS5() {
#ifdef VULKAN_ENABLED
    if (rendering_device) {
        rendering_device->screen_free(DisplayServerEnums::MAIN_WINDOW_ID);
        memdelete(rendering_device);
        rendering_device = nullptr;
    }
    if (rendering_context) {
        rendering_context->window_destroy(DisplayServerEnums::MAIN_WINDOW_ID);
        memdelete(rendering_context);
        rendering_context = nullptr;
    }
    std::fprintf(stderr, "[GodotPS5 VK] VULKAN_CONTEXT_CLOSED\n");
#endif
#ifdef GODOT_PS5_NATIVE_GLES3
    if (ps5_graphics.close) ps5_graphics.close();
    std::fprintf(stderr, "[GodotPS5 GLES3] EGL_CONTEXT_CLOSED\n");
#endif
    context_ready = false;
}
#endif
