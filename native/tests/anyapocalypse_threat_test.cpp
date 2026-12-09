// Tests for anyapocalypse_threat.h: noise heat, its decay, the events and their cooldowns, spawn spots, raiders.
#include "anyapocalypse_threat.h"
#include <cstdio>
#include <set>
#include <string>

using namespace anyapocalypse::threat;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

struct Run { int wanders = 0, hordes = 0; double first_horde = -1, first_wander = -1, max_heat = 0; int biggest = 0; };
// A base with `metres` of steady noise for `seconds` (one tick a second), events decided every second.
static Run run_steady(double metres, double seconds, double start_age = 1000) {
    Base b; Run r;
    for (int t = 0; t < int(seconds); ++t) {
        decay(b, 1);
        add(b, Source::Generator, heat_of(metres, true, 1), 0, 0, 0, metres);
        r.max_heat = std::max(r.max_heat, b.heat);
        Decision d = decide(b, t, start_age + t, uint64_t(t) * 2654435761ull);
        if (d.event == Event::Wanderers) { ++r.wanders; if (r.first_wander < 0) r.first_wander = t; }
        if (d.event == Event::Horde) { ++r.hordes; if (r.first_horde < 0) r.first_horde = t; r.biggest = std::max(r.biggest, d.count); }
    }
    return r;
}

int main() {
    // Heat and decay.
    CHECK(heat_of(60, true, 1) > 0.99 && heat_of(60, true, 1) < 1.01);   // 60 m steady: 1 heat a second
    CHECK(heat_of(100, false, 1) == 25);                                    // an impulse: 0.25 x metres once
    CHECK(heat_of(0, true, 1) == 0 && heat_of(50, true, 0) == 0);
    {
        Base b; b.heat = 400; decay(b, kHalfLife); CHECK(std::fabs(b.heat - 200) < 1e-6);
        decay(b, 0); CHECK(std::fabs(b.heat - 200) < 1e-6);
        Base c; add(c, Source::Gunshot, 1e9, 1, 2, 3, 110); CHECK(c.heat == kHeatMax && c.loud_x == 1 && c.loud_m == 110);
        add(c, Source::Torch, 5, 9, 9, 9, 20); CHECK(c.loud_x == 1);         // the louder source stays the target
        CHECK(c.by_source[int(Source::Gunshot)] > 0 && c.by_source[int(Source::Torch)] == 5);
    }
    // Zone.
    {
        Base b; b.x = 100; b.z = 100;
        CHECK(in_zone(b, 100 + kBaseRadius - 1, 100) && !in_zone(b, 100 + kBaseRadius + 1, 100));
    }
    // A wood generator (50 m): wanderers first, then a horde after roughly 10-20 minutes, never two inside the cooldown.
    {
        Run r = run_steady(50, 3600);
        CHECK(r.first_wander > 0 && r.first_horde > r.first_wander);
        std::printf("wood generator: first wanderers %.0f s, first horde %.0f s, hordes/h %d\n", r.first_wander, r.first_horde, r.hordes);
        CHECK(r.first_horde > 600 && r.first_horde < 1800);
        CHECK(r.hordes >= 1 && r.hordes <= int(3600 / kHordeCooldown) + 1);
        CHECK(r.biggest >= 6 && r.biggest <= 14);
        CHECK(r.max_heat < 700);
    }
    // A diesel generator (25 m) alone never brings a horde; it still draws wanderers now and then.
    {
        Run r = run_steady(25, 4 * 3600);
        CHECK(r.hordes == 0 && r.wanders >= 1);
        CHECK(r.wanders <= int(4 * 3600 / kWanderCooldown) + 1);
    }
    // Quiet is quiet: no events at all.
    { Run r = run_steady(0, 3600); CHECK(r.hordes == 0 && r.wanders == 0); }
    // Two hours of the loudest steady noise: cooldowns keep it to a fun rate.
    {
        Run r = run_steady(200, 7200);
        CHECK(r.hordes <= int(7200 / kHordeCooldown) + 1 && r.hordes >= 3);
    }
    // No events in the first minutes of a session, however loud.
    {
        Base b; b.heat = kHeatMax;
        CHECK(decide(b, 10, kQuietAfterLoad - 1, 1).event == Event::None);
        Decision d = decide(b, 10, kQuietAfterLoad + 1, 1);
        CHECK(d.event == Event::Horde && d.count == 14);
        CHECK(b.heat == kHeatMax - kHordeSpend);
        CHECK(decide(b, 11, 1000, 1).event == Event::None);                // horde and wander cooldowns both started
        CHECK(decide(b, 11 + kWanderCooldown, 1000, 1).event == Event::Wanderers);
        CHECK(decide(b, 11 + kHordeCooldown, 1000, 1).event == Event::Horde);
    }
    // Gunshots: ten shots near a quiet base are enough for wanderers, not a horde.
    {
        Base b;
        for (int i = 0; i < 10; ++i) add(b, Source::Gunshot, heat_of(kGunshotNoise, false, 0), 0, 0, 0, kGunshotNoise);
        CHECK(b.heat >= kWanderHeat && b.heat < kHordeHeat);
        CHECK(decide(b, 0, 1000, 0).event == Event::Wanderers);
    }
    // Sizes and labels.
    CHECK(horde_size(kHordeHeat) == 6 && horde_size(kHeatMax) == 14 && horde_size(0) == 6);
    for (uint64_t r = 0; r < 8; ++r) { int n = wander_size(400, r); CHECK(n >= 3 && n <= 4); CHECK(wander_size(160, r) >= 2 && wander_size(160, r) <= 3); }
    CHECK(std::string(heat_label(0)) == "Quiet" && std::string(heat_label(kHordeHeat)).find("horde") != std::string::npos);
    CHECK(engine_noise(0) == 20 && engine_noise(1) == 80 && engine_noise(5) == 80);
    CHECK(continuous(Source::Generator) && continuous(Source::VehicleEngine) && !continuous(Source::Gunshot) && !continuous(Source::Chainsaw));
    CHECK(std::string(source_name(Source::Gunshot)) == "gunshot" && std::string(source_name(Source::Tool)) == "tool");
    CHECK(wild_chance(50, true) < wild_chance(50, false) && wild_count(45) == 2 && wild_count(20) == 1);
    // Spawn ring, line of sight, compass.
    for (int i = 0; i < 50; ++i) {
        Point p = ring_point(1000, 2000, kSpawnMin, kSpawnMax, i / 50.0, (i * 7 % 50) / 50.0);
        double d = std::hypot(p.x - 1000, p.z - 2000);
        CHECK(d >= kSpawnMin - 1e-9 && d <= kSpawnMax + 1e-9);
    }
    CHECK(out_of_sight(0, 0, {{100, 0}}) && !out_of_sight(0, 0, {{10, 10}}) && out_of_sight(0, 0, {}));
    CHECK(std::string(compass(0, 1)) == "north" && std::string(compass(1, 0)) == "east" && std::string(compass(0, -1)) == "south");
    CHECK(std::string(compass(-1, 0)) == "west" && std::string(compass(1, 1)) == "north-east" && std::string(compass(-1, -1)) == "south-west");
    // Raiders: value, chance, sizes, outfits (never military), cooldowns.
    CHECK(base_value(4, 1, 3) == 17 && base_value(-1, 0, 0) == 0);
    CHECK(raid_chance(kRaidMinValue - 1) == 0 && raid_chance(kRaidMinValue) > 0.019 && raid_chance(1000) == 0.10);
    for (uint64_t r = 0; r < 64; ++r) {
        int n = raid_size(int(r), r * 977); CHECK(n >= 2 && n <= 4);
        int m = roam_size(r * 31); CHECK(m >= 2 && m <= 4);
    }
    std::set<int> outfits;
    for (int v : {0, 12, 30, 60}) for (int i = 0; i < 100; ++i) { int o = outfit_for(i % 2 == 0, v, i / 100.0); CHECK(o >= 0 && o <= kOutfitMax); outfits.insert(o); }
    CHECK(!outfits.count(4) && !outfits.count(5) && outfits.count(3));
    CHECK(roam_chance(true) > roam_chance(false) && roam_chance(true) < 0.1);
    {
        Base b; b.value = 40;
        CHECK(!raid_roll(b, 5000, kQuietAfterLoad, -1e9, 0, 0, 1).go);           // too early in the session
        RaidRoll r = raid_roll(b, 5000, 2000, -1e9, 0, 0, 1);
        CHECK(r.go && r.count >= 2 && r.count <= 4 && b.last_raid == 5000);
        CHECK(!raid_roll(b, 5000 + kRaidCooldown - 1, 9000, -1e9, 0, 0, 1).go);  // per-base cooldown
        Base c; c.value = 40;
        CHECK(!raid_roll(c, 6000, 9000, 5000, 0, 0, 1).go);                       // another base was just raided
        CHECK(!raid_roll(c, 9000, 9000, -1e9, kMaxRaiders, 0, 1).go);             // enough raiders about
        CHECK(raid_roll(c, 9000, 9000, -1e9, kMaxRaiders - 1, 0, 1).count == 1);
        Base poor; poor.value = 5;
        CHECK(!raid_roll(poor, 9000, 9000, -1e9, 0, 0, 1).go);                    // nothing worth taking
        Base rich; rich.value = 100;
        CHECK(!raid_roll(rich, 9000, 9000, -1e9, 0, 0.5, 1).go);                  // the dice say no
    }
    if (failures) { std::printf("anyapocalypse_threat_test: %d failure(s)\n", failures); return 1; }
    std::printf("anyapocalypse_threat_test: ok\n");
    return 0;
}
