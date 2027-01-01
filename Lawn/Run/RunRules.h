#pragma once

// UI tiers stay separate from the legacy 0..2 finale health index. A zero
// profile keeps the old difficulty * scale calculation for existing runs.
struct RunRules {
    enum Tier { LEGACY, CASUAL, EASY, STANDARD, HIGH, NIGHTMARE };
    enum { COUNT = 5, FROM_NIGHT = 2 };
    int tier = LEGACY;
    bool random = false;
    unsigned overrides = 0;

    struct Options {
        int scale, tempo, plants, boss, ladder, boosts, speed, first;
        unsigned Differences(const Options& other) const {
            return (scale != other.scale) | ((tempo != other.tempo) << 1) |
                ((plants != other.plants) << 2) | ((boss != other.boss) << 3) |
                ((ladder != other.ladder) << 4) | ((boosts != other.boosts) << 5) |
                ((speed != other.speed) << 6) | ((first != other.first) << 7);
        }
        void Keep(const Options& custom, unsigned mask) {
            if (mask & 1) scale = custom.scale;
            if (mask & 2) tempo = custom.tempo;
            if (mask & 4) plants = custom.plants;
            if (mask & 8) boss = custom.boss;
            if (mask & 16) ladder = custom.ladder;
            if (mask & 32) boosts = custom.boosts;
            if (mask & 64) speed = custom.speed;
            if (mask & 128) first = custom.first;
        }
    };

    static constexpr bool Valid(int value) { return value >= CASUAL && value <= NIGHTMARE; }
    static constexpr int Health(int value) { return value == NIGHTMARE ? 2 : value == EASY || value == CASUAL ? 0 : 1; }

    static Options Defaults(int value, bool endless) {
        // scale, tempo, ZomBotany, giant boss, ladder, enemy picks, speed, first wave (0=30s, 1=18s, 2=60s)
        static constexpr Options table[COUNT] = {
            {0, 2, 0,          0, 2, 0, 0, 2},
            {1, 2, 0,          1, 2, 0, 0, 0},
            {1, 1, 0,          2, 0, 1, 0, 0},
            {1, 1, FROM_NIGHT, 2, 0, 1, 1, 0},
            {1, 1, 1,          2, 0, 2, 2, 1}
        };
        if (!Valid(value)) value = STANDARD;
        Options result = table[value - CASUAL];
        if (endless) {
            result.boss = value == CASUAL ? 0 : value <= STANDARD ? 1 : 2;
            result.ladder = 0;
        }
        return result;
    }

    // The two START bytes keep their original values in bits 0..1.
    // The spare 12 bits carry the tier, random toggle and eight custom fields.
    // On disk v31 stores the same two bytes together after the v30 suffix.
    unsigned Extra() const { return unsigned(tier) | (random ? 8u : 0u) | (overrides << 4); }
    int PlantByte(int plants) const { return (plants & 3) | int((Extra() >> 6) << 2); }
    int BuffByte(int mult) const { return (mult & 3) | int((Extra() & 63) << 2); }
    static bool Decode(int plants, int buffs, RunRules& out) {
        if (unsigned(plants) > 255 || unsigned(buffs) > 255 || (plants & 3) == 3 || (buffs & 3) == 3)
            return false;
        const unsigned extra = ((plants >> 2) << 6) | (buffs >> 2);
        const int tier = extra & 7;
        if (!Valid(tier) && (extra != 0 || plants > 1)) return false;
        out = {tier, (extra & 8) != 0, extra >> 4};
        return true;
    }
};
