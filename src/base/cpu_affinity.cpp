#include "base/cpu_affinity.h"

#include "base/log.h"

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#if defined(__linux__) || defined(__ANDROID__)
#include <dirent.h>
#include <sched.h>
#include <unistd.h>
#include <cstdio>
#define GT3R_AFFINITY_LINUX 1
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace gt3r::cpu_affinity {

namespace {

std::vector<int> g_cores; // (empty: not set)

[[maybe_unused]] long max_freq(int cpu) {
#ifdef GT3R_AFFINITY_LINUX
    char path[96];
    std::snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", cpu);
    FILE* f = std::fopen(path, "r");
    if (!f) return -1;
    long khz = -1;
    if (std::fscanf(f, "%ld", &khz) != 1) khz = -1;
    std::fclose(f);
    return khz;
#else
    (void)cpu;
    return -1;
#endif
}

int cpu_count() {
#ifdef GT3R_AFFINITY_LINUX
    const long n = sysconf(_SC_NPROCESSORS_CONF);
    return n > 0 ? int(n) : 1;
#elif defined(_WIN32)
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    return int(si.dwNumberOfProcessors);
#else
    return 1;
#endif
}

// "little", "little:<n>", "big", "big:<n>", "fast" (every core but the slowest kind: on 1+3+4 or 2+6 designs the
// big and middle cores; nothing to choose where all cores are alike), or a list "0-3,6".
std::vector<int> parse(const std::string& v) {
    std::vector<int> cores;
    const int n = cpu_count();
    if (v == "fast") {
        long low = -1;
        std::vector<long> freq(static_cast<size_t>(n));
        for (int c = 0; c < n; ++c) {
            freq[size_t(c)] = max_freq(c);
            if (freq[size_t(c)] > 0 && (low < 0 || freq[size_t(c)] < low)) low = freq[size_t(c)];
        }
        for (int c = 0; c < n; ++c)
            if (freq[size_t(c)] > low) cores.push_back(c);
        return cores;
    }
    const bool little = v.rfind("little", 0) == 0, big = v.rfind("big", 0) == 0;
    if (little || big) {
        std::vector<long> freq(static_cast<size_t>(n));
        long pick = -1;
        for (int c = 0; c < n; ++c) {
            freq[size_t(c)] = max_freq(c);
            if (freq[size_t(c)] > 0 && (pick < 0 || (little ? freq[size_t(c)] < pick : freq[size_t(c)] > pick))) pick = freq[size_t(c)];
        }
        for (int c = 0; c < n; ++c)
            if (pick > 0 && freq[size_t(c)] == pick) cores.push_back(c);
        if (const size_t colon = v.find(':'); colon != std::string::npos) {
            const int want = std::atoi(v.c_str() + colon + 1);
            if (want > 0 && size_t(want) < cores.size()) cores.resize(size_t(want));
        }
        return cores;
    }
    size_t i = 0;
    while (i < v.size()) {
        char* end = nullptr;
        const long a = std::strtol(v.c_str() + i, &end, 10);
        if (end == v.c_str() + i) break;
        long b = a;
        i = size_t(end - v.c_str());
        if (i < v.size() && v[i] == '-') {
            b = std::strtol(v.c_str() + i + 1, &end, 10);
            i = size_t(end - v.c_str());
        }
        for (long c = a; c <= b; ++c)
            if (c >= 0 && c < n) cores.push_back(int(c));
        if (i < v.size() && v[i] == ',') ++i;
        else break;
    }
    return cores;
}

// Every thread of the process: how many were set.
int set_all() {
#ifdef GT3R_AFFINITY_LINUX
    cpu_set_t set;
    CPU_ZERO(&set);
    for (int c : g_cores) CPU_SET(c, &set);
    int done = sched_setaffinity(0, sizeof set, &set) == 0 ? 1 : 0;
    if (DIR* d = opendir("/proc/self/task")) {
        while (dirent* e = readdir(d)) {
            const int tid = std::atoi(e->d_name);
            if (tid > 0 && sched_setaffinity(tid, sizeof set, &set) == 0) ++done;
        }
        closedir(d);
    }
    return done;
#elif defined(_WIN32)
    DWORD_PTR mask = 0;
    for (int c : g_cores)
        if (c < int(sizeof(DWORD_PTR) * 8)) mask |= DWORD_PTR(1) << c;
    return SetProcessAffinityMask(GetCurrentProcess(), mask) ? 1 : 0;
#else
    return 0;
#endif
}

} // namespace

void apply_from_env() {
    const char* e = std::getenv("GT3R_CPU_CORES");
    if (!e || !*e) return;
    g_cores = parse(e);
    if (g_cores.empty()) {
        LOG_WARN("CPU cores (GT3R_CPU_CORES=%s): none of this system's %d matches; all kept", e, cpu_count());
        return;
    }
    std::string list, freqs;
    for (int c : g_cores) {
        list += (list.empty() ? "" : ",") + std::to_string(c);
        const long khz = max_freq(c);
        freqs += (freqs.empty() ? "" : ",") + (khz > 0 ? std::to_string(khz / 1000) : std::string("?"));
    }
    const int threads = set_all();
    LOG_INFO("CPU cores (GT3R_CPU_CORES=%s): %zu of %d kept: %s (top MHz %s); %d threads set", e, g_cores.size(), cpu_count(), list.c_str(),
             freqs.c_str(), threads);
}

void reapply() {
    if (!g_cores.empty()) set_all();
}

bool active() { return !g_cores.empty(); }

void audio_thread() {
    thread_local bool done = false;
    if (done) return;
    done = true;
    const char* e = std::getenv("GT3R_AUDIO_CORES");
    if (!e || !*e) return;
    if (active()) {
        LOG_INFO("Audio thread cores (GT3R_AUDIO_CORES=%s): not set, GT3R_CPU_CORES holds every thread", e);
        return;
    }
    const std::vector<int> cores = parse(e);
    std::string list, freqs;
    for (int c : cores) {
        list += (list.empty() ? "" : ",") + std::to_string(c);
        const long khz = max_freq(c);
        freqs += (freqs.empty() ? "" : ",") + (khz > 0 ? std::to_string(khz / 1000) : std::string("?"));
    }
    bool ok = false;
#ifdef GT3R_AFFINITY_LINUX
    if (!cores.empty()) {
        cpu_set_t set;
        CPU_ZERO(&set);
        for (int c : cores) CPU_SET(c, &set);
        ok = sched_setaffinity(0, sizeof set, &set) == 0;
    }
#endif
    if (ok) LOG_INFO("Audio thread cores (GT3R_AUDIO_CORES=%s): the mixing thread on %s (top MHz %s)", e, list.c_str(), freqs.c_str());
    else LOG_WARN("Audio thread cores (GT3R_AUDIO_CORES=%s): not set (cores '%s' of %d)", e, list.c_str(), cpu_count());
}

void game_thread() {
    thread_local bool done = false;
    if (done) return;
    done = true;
    const char* e = std::getenv("GT3R_GAME_CORES");
#ifdef __ANDROID__
    const std::string v = e && *e ? e : "fast";
#else
    const std::string v = e && *e ? e : "";
#endif
    if (v.empty() || v == "off" || v == "0") return;
    if (active()) {
        LOG_INFO("Game thread cores (GT3R_GAME_CORES=%s): not set, GT3R_CPU_CORES holds every thread", v.c_str());
        return;
    }
    const std::vector<int> cores = parse(v);
    if (cores.empty() || int(cores.size()) >= cpu_count()) {
        LOG_INFO("Game thread cores (GT3R_GAME_CORES=%s): every core alike, not set", v.c_str());
        return;
    }
    std::string list, freqs;
    for (int c : cores) {
        list += (list.empty() ? "" : ",") + std::to_string(c);
        const long khz = max_freq(c);
        freqs += (freqs.empty() ? "" : ",") + (khz > 0 ? std::to_string(khz / 1000) : std::string("?"));
    }
    bool ok = false;
#ifdef GT3R_AFFINITY_LINUX
    cpu_set_t set;
    CPU_ZERO(&set);
    for (int c : cores) CPU_SET(c, &set);
    ok = sched_setaffinity(0, sizeof set, &set) == 0;
#endif
    if (ok) LOG_INFO("Game thread cores (GT3R_GAME_CORES=%s): the game thread on %s of %d (top MHz %s); GT3R_GAME_CORES=off leaves it to the system",
                     v.c_str(), list.c_str(), cpu_count(), freqs.c_str());
    else LOG_WARN("Game thread cores (GT3R_GAME_CORES=%s): not set", v.c_str());
}

} // namespace gt3r::cpu_affinity
