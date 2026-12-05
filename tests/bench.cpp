// SPDX-License-Identifier: MIT
// Native benchmark of the actual header-only instruments; see docs/testing/benchmark.md.
#include "../core/instrument.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace {
using namespace chipcore;
using Timer = std::chrono::steady_clock;
constexpr int block = 128, batch = 2048, maxBlocks = 262144, repeats = 3, rate = 44100;
constexpr double minCpuSecs = .32; // this WSL CPU clock ticks in ~15.6 ms quanta
struct Case { int chip, lane, banks, instances, voices, stress; };
struct Trial { double cpu, wall, p99, max, signal; int blocks; };

double cpuSeconds() {
#ifdef _WIN32
    // MS's std::clock reports wall time. Sum actual process user + kernel times.
    FILETIME created{}, exited{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user))
        throw std::runtime_error("CPU timer unavailable");
    auto sec = [](FILETIME t) { return (double(t.dwHighDateTime)*4294967296. + t.dwLowDateTime)*1e-7; };
    return sec(kernel) + sec(user);
#else
    const auto ticks = std::clock();
    if (ticks == std::clock_t(-1)) throw std::runtime_error("CPU timer unavailable");
    return double(ticks) / CLOCKS_PER_SEC;
#endif
}
std::unique_ptr<Instrument> make(const Case& c, int instance) {
    auto v = std::make_unique<Instrument>();
    v->prepare(rate);
    for (int p = 0; p < kParamCount; ++p) v->setParam(p, params[p].def);
    v->setParam(Chip, float(c.chip));
    v->setParam(Lane, float(c.lane));
    v->setParam(Stack, float(c.banks - 1));
    v->setParam(Decay, 0); // Hold every occupied physical channel for the entire trial.
    if (c.stress) {
        v->setParam(Run, 1); v->setParam(Length, 4); v->setParam(Ticks, 1);
        v->setParam(Clock, 2); v->tempo(1000);  // upper bound accepted by the shared core
        v->setParam(Step1, -24); v->setParam(Step2, 24);
        v->setParam(Step3, -17); v->setParam(Step4, 19);
        v->setParam(Bend, 1); v->setParam(Pins, 2);
        for (int p = ClockLift; p <= BusBleed; ++p) v->setParam(p, 100);
        // All six faults remain active. At max drag, fewer tracker ticks execute.
        if (c.stress == 2) v->setParam(TickDrag, 1);
    }
    for (int i = 0; i < c.voices; ++i) v->noteOn(52 + i * 5 + instance, 127);
    if (v->activeVoices() != c.voices) throw std::runtime_error("incorrect setup: physical lane not held");
    return v;
}

Trial measure(const Case& c) {
    std::vector<std::unique_ptr<Instrument>> engines;
    for (int i = 0; i < c.instances; ++i) engines.push_back(make(c, i));
    std::array<float, block> l{}, r{};
    for (int i = 0; i < 128; ++i)
        for (auto& engine : engines) engine->render(l.data(), r.data(), block);
    std::vector<double> budgets(maxBlocks);
    double signal = 0;
    double cpu0 = cpuSeconds();
    auto begin = Timer::now();
    int blocks = 0;
    double cpu1 = cpu0;
    do {
        for (int i = blocks; i < blocks + batch; ++i) {
            const auto start = Timer::now();
            for (auto& engine : engines) {
                engine->render(l.data(), r.data(), block);
                // Read a rotating frame of each stereo output from each engine. Count this overhead.
                int j = (i * 13) % block;
                signal += std::abs(l[j]) + std::abs(r[j]);
            }
            budgets[i] = std::chrono::duration<double, std::micro>(Timer::now() - start).count();
        }
        blocks += batch;
        cpu1 = cpuSeconds();
    } while (blocks < maxBlocks && cpu1 - cpu0 < minCpuSecs);
    auto end = Timer::now();
    if (cpu1 - cpu0 < minCpuSecs) throw std::runtime_error("timing target not met");
    if (!std::isfinite(signal) || signal <= 0.) throw std::runtime_error("timed workload was non-finite or silent");
    for (auto& e : engines) if (e->activeVoices() != c.voices) throw std::runtime_error("voice count changed");
    budgets.resize(blocks);
    std::sort(budgets.begin(), budgets.end());
    const double audioSecs = double(blocks * block) / rate;
    return {100. * (cpu1 - cpu0) / audioSecs,
            100. * std::chrono::duration<double>(end - begin).count() / audioSecs,
            budgets[(blocks * 99 + 99) / 100 - 1], budgets.back(), signal, blocks};
}

void report(const Case& c, const char* label) {
    std::array<Trial, repeats> a{};
    for (auto& t : a) t = measure(c);
    std::sort(a.begin(), a.end(), [](const Trial& x, const Trial& y){return x.cpu < y.cpu;});
    const Trial& t = a[repeats / 2];
    std::cout << chips[c.chip] << ',' << label << ',' << c.lane << ',' << c.instances << ',' << c.voices
              << ',' << t.cpu << ',' << t.wall << ',' << t.p99 << ',' << t.max << ',' << t.signal << ',' << t.blocks << '\n';
}
} // namespace

int main() {
    try {
#if defined(__clang__)
        std::cout << "Clang " << __clang_version__;
#elif defined(__GNUC__)
        std::cout << "GCC " << __VERSION__;
#elif defined(_MSC_VER)
        std::cout << "MSVC " << _MSC_VER;
#else
        std::cout << "unidentified C++ compiler";
#endif
        std::cout << "; sizeof(Instrument)=" << sizeof(Instrument) << "; " << rate
                  << " Hz, " << block << " frames, >= " << minCpuSecs << " CPU seconds x " << repeats
                  << " trials; median CPU trial.\n";
        std::cout << "profile,scenario,lane,instances,held_per_instance,cpu_pct,wall_pct,p99_us,max_us,signal,blocks\n"
                  << std::fixed << std::setprecision(3);
        for (int chip = 0; chip < 7; ++chip) {
            int tone = chip == 6 ? 4 : chip < 4 ? 2 : 3;
            report({chip,0,1,1,1,0}, "single note");
            report({chip,0,1,1,tone,0}, "full authentic");
            report({chip,0,2,1,2*tone,0}, "full expanded");
            report({chip,0,2,1,2*tone,1}, "all faults at max");
            report({chip,0,2,1,2*tone,2}, "fast macro and faults");
            report({chip,0,2,4,2*tone,2}, "four fast stressed");
            int noise = chip == 6 ? 4 : chip == 4 ? 3 : 1;
            report({chip,2,2,1,2*noise,2}, "noise fast stressed");
        }
        return 0;
    } catch (const std::exception& e) { std::cerr << "benchmark failed: " << e.what() << '\n'; return 1; }
}
