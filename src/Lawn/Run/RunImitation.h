#pragma once

#include "../../ConstEnums.h"
#include "RunBuffs.h"

class RunState;

namespace RunImitation {
// Marker bytes occupy existing alignment space in the legacy raw lawn types.
inline constexpr unsigned char Primary = 0xA7;
inline constexpr unsigned char Alternate = 0xA8;
inline constexpr unsigned char Valid(unsigned char value)
{
    return value == Primary || value == Alternate ? value : 0;
}

inline constexpr bool HasForms(SeedType seed)
{
    return seed == SEED_SNOWPEA || seed == SEED_WALLNUT || seed == SEED_KERNELPULT ||
        seed == SEED_STARFRUIT || seed == SEED_CABBAGEPULT || seed == SEED_SUNSHROOM;
}

inline thread_local const RunState* owner = nullptr;
inline thread_local SeedType seed = SEED_NONE;
inline thread_local unsigned char form = 0;

class Scope
{
    const RunState* previousOwner;
    SeedType previousSeed;
    unsigned char previousForm;
public:
    Scope(const RunState* run, SeedType type, unsigned char newForm)
        : previousOwner(owner), previousSeed(seed), previousForm(form)
    {
        owner = run;
        seed = type;
        form = run ? Valid(newForm) : 0;
    }
    ~Scope()
    {
        owner = previousOwner;
        seed = previousSeed;
        form = previousForm;
    }
};

inline bool Supports(int id)
{
    constexpr int base = RUN_BUFF_COUNT + RUN_PLANT_UPGRADE_COUNT;
    const bool alternate = form == Alternate;
    switch (seed)
    {
    case SEED_SNOWPEA:
        if (id == RUN_BUFF_COUNT + RUN_UPGRADE_SNOWPEA) return alternate;
        if (id == base + RUN_BUFF2_FROSTPIERCE) return !alternate;
        break;
    case SEED_WALLNUT:
        if (id == base + RUN_BUFF2_NUT_BOWLING) return alternate;
        if (id == RUN_BUFF_COUNT + RUN_UPGRADE_WALLNUT || id == base + RUN_BUFF2_THORNS ||
            id == base + RUN_BUFF2_WALLNUT_AID) return !alternate;
        break;
    case SEED_KERNELPULT:
        if (id == RUN_BUFF_COUNT + RUN_UPGRADE_KERNELPULT) return alternate;
        if (id == base + RUN_BUFF2_BUTTERFEAST || id == base + RUN_BUFF2_BUTTER_SPLASH ||
            id == base + RUN_BUFF2_BUTTER_HEAVY) return !alternate;
        break;
    case SEED_STARFRUIT:
        if (id == RUN_BUFF_COUNT + RUN_UPGRADE_STARFRUIT) return !alternate;
        if (id == base + RUN_BUFF2_STAR_PIERCE) return alternate;
        break;
    case SEED_SUNSHROOM:
        if (id == base + RUN_BUFF2_SUNSHROOM_TAP) return !alternate;
        if (id == base + RUN_BUFF2_BOOSTGROW) return alternate;
        break;
    case SEED_CABBAGEPULT:
        if (id == base + RUN_BUFF2_CABBAGE_BOWL) return alternate;
        if (id == base + RUN_BUFF2_HEAVYTOSS) return !alternate;
        break;
    default:
        break;
    }
    return true;
}
}
