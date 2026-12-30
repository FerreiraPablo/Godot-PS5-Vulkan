// SPDX-License-Identifier: GPL-3.0-or-later
// Native PS5 Vulkan (RADV 1.4) launcher for Godot 4.7.2.
// Default runtime mode: boots an external .pck via /data/GodotPS5/launch.txt,
// or falls back to /app0/assets/godot/visual-smoke.pck.
// Standalone mode (-DGODOT_PS5_STANDALONE_PCK='"/app0/assets/godot/<game>.pck"'
// and -DGODOT_PS5_DATA_DIR_DEFAULT='"/data/<Game>"'): skips launch.txt and boots
// the embedded PCK directly with its own isolated /data/<Game> directory.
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

#ifndef GODOT_PS5_DATA_DIR_DEFAULT
#define GODOT_PS5_DATA_DIR_DEFAULT "/data/GodotPS5"
#endif

extern "C" {
int godot_ps5_run_pack(const char *);
int sceSystemServiceHideSplashScreen(void);
int sceSystemServiceLoadExec(const char *, char *const *);
int sceKernelDebugOutText(int, const char *);
}

namespace {
std::string g_runtime_log;

void record(const char *name, int value = -1) {
    if (!g_runtime_log.empty()) {
        if (FILE *f = std::fopen(g_runtime_log.c_str(), "ab")) {
            if (value >= 0) std::fprintf(f, "[GodotPS5 VK] %s=%d\n", name, value);
            else std::fprintf(f, "[GodotPS5 VK] %s\n", name);
            std::fclose(f);
        }
    }
    char line[256];
    if (value >= 0) std::snprintf(line, sizeof(line), "[GodotPS5 VK] %s=%d\n", name, value);
    else std::snprintf(line, sizeof(line), "[GodotPS5 VK] %s\n", name);
    sceKernelDebugOutText(0, line);
}

void record_pack(const char *source, const char *path) {
    if (!g_runtime_log.empty()) {
        if (FILE *f = std::fopen(g_runtime_log.c_str(), "ab")) {
            std::fprintf(f, "[GodotPS5 VK] PACK_SOURCE=%s PACK=%s\n", source, path);
            std::fclose(f);
        }
    }
}
} // namespace

int main() {
    const std::string data_dir = GODOT_PS5_DATA_DIR_DEFAULT;
    const std::string cache_dir = data_dir + "/radv-shader-cache";
    g_runtime_log = data_dir + "/vulkan-runtime.log";

    mkdir(data_dir.c_str(), 0755);
    mkdir(cache_dir.c_str(), 0755);
    setenv("GODOT_PS5_DATA_DIR", data_dir.c_str(), 1);
    setenv("MESA_DISK_CACHE_DIR", cache_dir.c_str(), 1);
    setenv("MESA_SHADER_CACHE_DIR", cache_dir.c_str(), 1);

    const std::string out_log = data_dir + "/vulkan-stdout.log";
    const std::string err_log = data_dir + "/vulkan-stderr.log";
    (void)freopen(out_log.c_str(), "ab", stdout);
    (void)freopen(err_log.c_str(), "ab", stderr);

    static char m26_stdout_buffer[128 * 1024];
    static char m26_stderr_buffer[128 * 1024];
    bool m26_unbuffered = false;
    const std::string mode_path = data_dir + "/m26_log_mode.txt";
    const int m26_fd = sceKernelOpen(mode_path.c_str(), O_RDONLY | O_NOFOLLOW, 0);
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

#ifdef GODOT_PS5_STANDALONE_PCK
    const std::string pack = GODOT_PS5_STANDALONE_PCK;
    record_pack("STANDALONE_EMBEDDED", pack.c_str());
#else
    constexpr char bundled[] = "/app0/assets/godot/visual-smoke.pck";
    const std::string requested = godot_ps5::read_launch_txt();
    const bool external = !requested.empty() &&
                          godot_ps5::trusted_external_path(requested) &&
                          godot_ps5::valid_godot4_pack(requested);
    const std::string pack = external ? requested : std::string(bundled);
    record_pack(external ? "CONFIG" : "BUNDLED_VISUAL", pack.c_str());
#endif
    record("ENTER_GODOT_VULKAN");

    int result = godot_ps5_run_pack(pack.c_str());
    record("GODOT_RETURN", result);
    std::fflush(stdout);
    std::fflush(stderr);
    record("NORMAL_SHUTDOWN");
    sceSystemServiceLoadExec("exit", nullptr);
    return result;
}
