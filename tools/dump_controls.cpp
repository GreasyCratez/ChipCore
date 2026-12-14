// SPDX-License-Identifier: MIT
// Writes the CHIP page register text (core/chip_controls.h) as JSON for tools/make_skin.py,
// so the skin readouts and the MPC's value text come from one table.
// Usage: dump_controls <out.json>
#include "../core/chip_controls.h"
#include "../core/patch.h"
#include <cstdio>

int main(int argc, char** argv) {
    using namespace chipcore;
    if (argc != 2) { std::fprintf(stderr, "usage: dump_controls out.json\n"); return 2; }
    std::FILE* f = std::fopen(argv[1], "wb");
    if (!f) return 1;
    std::fprintf(f, "{\n  \"chips\": [");
    for (int c = 0; c < kChipCount; ++c) std::fprintf(f, "%s{\"name\": \"%s\", \"family\": %d}", c ? ", " : "", chips[c], familyOf(c));
    std::fprintf(f, "],\n  \"families\": [\n");
    for (int fam = 0; fam < kFamilyCount; ++fam) {
        int chip = 0;
        while (familyOf(chip) != fam) ++chip;
        std::fprintf(f, "    [");
        for (int s = 0; s < 8; ++s) {
            const MacroLabel& m = macroLabels[fam][s];
            if (s) std::fprintf(f, ", ");
            if (!m.name) { std::fprintf(f, "null"); continue; }
            std::fprintf(f, "{\"label\": \"%s\", \"hint\": \"%s\", \"values\": [", m.name, m.hint);
            for (int v = 0; v < 16; ++v) {
                char t[32];
                macroText(chip, s, v, t, sizeof t);
                std::fprintf(f, "%s\"%s\"", v ? ", " : "", t);
            }
            std::fprintf(f, "]}");
        }
        std::fprintf(f, "]%s\n", fam + 1 < kFamilyCount ? "," : "");
    }
    std::fprintf(f, "  ]\n}\n");
    std::fclose(f);
    return 0;
}
