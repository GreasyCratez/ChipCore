// SPDX-License-Identifier: MIT
// Renders every factory program as a short phrase to build/programs/NN.wav and
// prints peak / RMS, so new programs can be levelled against the old ones.
// Usage: program_levels <out-dir>
#include "../core/instrument.h"
#include <cstdio>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
using namespace chipcore;

static void wav(const std::string& path, const std::vector<float>& l, const std::vector<float>& r, int sr) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    const uint32_t n = uint32_t(l.size()), bytes = n * 4;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(1); u16(2); u32(uint32_t(sr)); u32(uint32_t(sr) * 4); u16(4); u16(16);
    std::fwrite("data", 1, 4, f); u32(bytes);
    for (uint32_t i = 0; i < n; ++i) {
        for (float x : {l[i], r[i]}) {
            int v = int(x * 32767.f); v = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
            u16(uint16_t(int16_t(v)));
        }
    }
    std::fclose(f);
}

int main(int argc, char** argv) {
    const std::string out = argc > 1 ? argv[1] : ".";
    const int sr = 44100;
    for (int p = 0; p < kProgramCount; ++p) {
        auto i = std::make_unique<Instrument>();
        for (int j = 0; j < kParamCount; ++j) i->setParam(j, programs[p].values[j]);
        i->prepare(sr);
        const bool drum = programs[p].values[Chip] == 6 && programs[p].values[Lane] == 2;
        // A small phrase: four notes (drums: four hits), then a tail.
        const int notes[] = {57, 60, 64, 67};
        std::vector<float> L, R;
        float peak = 0; double sq = 0;
        for (int k = 0; k < 5; ++k) {
            if (k < 4) i->noteOn(drum ? 48 : notes[k], 110);
            const int len = sr / 3;
            std::vector<float> l(len), r(len);
            for (int s = 0; s < len; s += 128) i->render(l.data() + s, r.data() + s, std::min(128, len - s));
            if (k < 4) i->noteOff(drum ? 48 : notes[k]);
            for (int s = 0; s < len; ++s) {
                peak = std::max(peak, std::max(std::abs(l[s]), std::abs(r[s])));
                sq += .5 * (double(l[s]) * l[s] + double(r[s]) * r[s]);
            }
            L.insert(L.end(), l.begin(), l.end()); R.insert(R.end(), r.begin(), r.end());
        }
        char name[16]; std::snprintf(name, sizeof name, "/%02d.wav", p);
        wav(out + name, L, R, sr);
        std::printf("%2d %-22s peak %.3f rms %.3f\n", p, programs[p].name, peak, std::sqrt(sq / L.size()));
    }
}
