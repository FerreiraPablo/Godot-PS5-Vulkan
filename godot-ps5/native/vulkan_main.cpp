// SPDX-License-Identifier: GPL-3.0-or-later
// Native PS5 Vulkan (RADV 1.4) launcher for Godot 4.7.2.
// Boots an external .pck via /data/GodotPS5/launch.txt, or falls back to
// /app0/assets/godot/visual-smoke.pck.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <errno.h>
#include <string>
#include <sys/stat.h>

extern "C" long syscall(long, ...) { errno = ENOSYS; return -1; }
extern "C" int mkfifo(const char *, mode_t) { errno = ENOSYS; return -1; }

#define GODOT_PS5_NATIVE_IO 1
#include "pck_launch_config.hpp"

extern "C" {
int godot_ps5_run_pack(const char *);
int sceSystemServiceHideSplashScreen(void);
int sceSystemServiceLoadExec(const char *, char *const *);
int sceKernelDebugOutText(int, const char *);
}

namespace {
constexpr const char *logpath = "/data/GodotPS5/vulkan-runtime.log";

void record(const char *name, int value = -1) {
    if (FILE *f = std::fopen(logpath, "ab")) {
        if (value >= 0) std::fprintf(f, "[GodotPS5 VK] %s=%d\n", name, value);
        else std::fprintf(f, "[GodotPS5 VK] %s\n", name);
        std::fclose(f);
    }
    char line[256];
    if (value >= 0) std::snprintf(line, sizeof(line), "[GodotPS5 VK] %s=%d\n", name, value);
    else std::snprintf(line, sizeof(line), "[GodotPS5 VK] %s\n", name);
    sceKernelDebugOutText(0, line);
}

void record_pack(const char *source, const char *path) {
    if (FILE *f = std::fopen(logpath, "ab")) {
        std::fprintf(f, "[GodotPS5 VK] PACK_SOURCE=%s PACK=%s\n", source, path);
        std::fclose(f);
    }
}
} // namespace

int main() {
    mkdir("/data/GodotPS5", 0755);
    mkdir("/data/GodotPS5/radv-shader-cache", 0755);
    setenv("MESA_DISK_CACHE_DIR", "/data/GodotPS5/radv-shader-cache", 1);
    setenv("MESA_SHADER_CACHE_DIR", "/data/GodotPS5/radv-shader-cache", 1);

    (void)freopen("/data/GodotPS5/vulkan-stdout.log", "ab", stdout);
    (void)freopen("/data/GodotPS5/vulkan-stderr.log", "ab", stderr);

    static char m26_stdout_buffer[128 * 1024];
    static char m26_stderr_buffer[128 * 1024];
    bool m26_unbuffered = false;
    const int m26_fd = sceKernelOpen("/data/GodotPS5/m26_log_mode.txt", O_RDONLY | O_NOFOLLOW, 0);
    if (m26_fd >= 0) {
        char mode[24]{};
        const long n = sceKernelRead(m26_fd, mode, sizeof(mode));
        sceKernelClose(m26_fd);
        if (n > 0 && n < static_cast<long>(sizeof(mode))) {
            std::string value(mode, static_cast<size_t>(n));
            while (!value.empty() && (value.back() == '\n' || value.back() == '\r')) value.pop_back();
            m26_unbuffered = (value == "unbuffered");
        }
    }
    if (m26_unbuffered) {
        setvbuf(stdout, nullptr, _IONBF, 0);
        setvbuf(stderr, nullptr, _IONBF, 0);
    } else {
        setvbuf(stdout, m26_stdout_buffer, _IOFBF, sizeof(m26_stdout_buffer));
        setvbuf(stderr, m26_stderr_buffer, _IOFBF, sizeof(m26_stderr_buffer));
    }

    record("M26_IO_A_B_MODE", m26_unbuffered ? 0 : 1);
    record("BOOT");

    constexpr char bundled[] = "/app0/assets/godot/visual-smoke.pck";
    const std::string requested = godot_ps5::read_launch_txt();
    const bool external = !requested.empty() &&
                          godot_ps5::trusted_external_path(requested) &&
                          godot_ps5::valid_godot4_pack(requested);
    const std::string pack = external ? requested : std::string(bundled);
    record_pack(external ? "CONFIG" : "BUNDLED_VISUAL", pack.c_str());
    record("ENTER_GODOT_VULKAN");

    int result = godot_ps5_run_pack(pack.c_str());
    record("GODOT_RETURN", result);
    std::fflush(stdout);
    std::fflush(stderr);
    record("NORMAL_SHUTDOWN");
    sceSystemServiceLoadExec("exit", nullptr);
    return result;
}
