// Prints AnyApocalypse's tables as TSV for tools/anyapocalypse_check.py (balance checks). No game data.
#include "../anyapocalypse_logic.h"
#include <cstdio>
using namespace anyapocalypse::logic;
int main() {
    for (const auto& m : kMaterials) std::printf("material\t%s\t%d\t%d\t%d\n", m.id, m.stack, m.tier, int(m.kind));
    for (const auto& p : kParts) std::printf("part\t%s\t%d\t%d\n", p.id, int(p.kind), p.tier);
    for (const auto& t : kTools) std::printf("tool\t%s\t%d\n", t.id, t.tier);
    for (const auto& g : kGuns) std::printf("gun\t%s\t%d\n", g.id, g.tier);
    for (const auto& r : own_recipes())
        std::printf("recipe\t%s\t%s\t%d\t%s\t%.1f\t%d\t%d\t%s\n", r.id.c_str(), r.output.c_str(), r.count, kBenchNames[int(r.bench)], r.seconds,
                    r.blueprint ? 1 : 0, r.tier, stacks_text(r.inputs).c_str());
}
