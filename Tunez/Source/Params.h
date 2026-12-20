#pragma once
#include "Common.h"

// Effect indices (must match the order of effectDefs() below)
enum FxIndex
{
    FX_REV = 0, FX_VERB, FX_STR, FX_FL, FX_FG, FX_FLT, FX_CR, FX_GT, FX_DL,
    FX_GRN, FX_PIT, FX_STU, FX_TST, FX_SCR, FX_RVB, FX_PHA, FX_WOB, FX_RNG, FX_DRV, FX_RES, FX_APN,
    NUM_FX
};
static constexpr int MAX_PARAMS = 6;

struct ParamDef
{
    juce::String id, label;
};

struct EffectDef
{
    juce::String name, lockId;
    std::vector<ParamDef> params; // params[0] is always the "Amt" of the effect
};

inline const std::vector<EffectDef>& effectDefs()
{
    static const std::vector<EffectDef> defs = {
        { "REVERSE", "lock_rev", { { "rev_amt", "Amt" }, { "rev_size", "Length" } } },
        { "REVERB", "lock_verb", { { "verb_amt", "Amt" }, { "verb_size", "Size" }, { "verb_damp", "Damp" } } },
        { "STRETCH", "lock_str", { { "str_amt", "Amt" }, { "str_speed", "Stretch" }, { "str_grain", "Grain" } } },
        { "FLANGER", "lock_fl", { { "fl_amt", "Amt" }, { "fl_rate", "Rate" }, { "fl_depth", "Depth" }, { "fl_fb", "Feedbk" } } },
        { "FLANGUS", "lock_fg", { { "fg_amt", "Amt" }, { "fg_rate", "Rate" }, { "fg_depth", "Depth" } } },
        { "FILTER", "lock_flt", { { "flt_amt", "Amt" }, { "flt_cut", "Cutoff" }, { "flt_res", "Reso" }, { "flt_move", "Move" }, { "flt_type", "Type" } } },
        { "CRUSH", "lock_cr", { { "cr_amt", "Amt" }, { "cr_bits", "Bits" }, { "cr_down", "Downsmp" } } },
        { "GATE", "lock_gt", { { "gt_amt", "Amt" }, { "gt_div", "Rate" } } },
        { "DELAY", "lock_dl", { { "dl_amt", "Amt" }, { "dl_time", "Time" }, { "dl_fb", "Feedbk" } } },
        { "GRANULAR", "lock_grn", { { "grn_amt", "Amt" }, { "grn_size", "Size" }, { "grn_scat", "Scatter" }, { "grn_pitch", "Pitch" } } },
        { "PITCH", "lock_pit", { { "pit_amt", "Amt" }, { "pit_shift", "Shift" }, { "pit_grain", "Grain" } } },
        { "STUTTER", "lock_stu", { { "stu_amt", "Amt" }, { "stu_rate", "Rate" }, { "stu_chance", "Chance" } } },
        { "TAPE STOP", "lock_tst", { { "tst_amt", "Amt" }, { "tst_time", "Time" }, { "tst_chance", "Chance" } } },
        { "SCRAMBLE", "lock_scr", { { "scr_amt", "Amt" }, { "scr_rate", "Rate" }, { "scr_chaos", "Chaos" } } },
        { "REV VERB", "lock_rvb", { { "rvb_amt", "Amt" }, { "rvb_size", "Length" }, { "rvb_decay", "Decay" } } },
        { "PHASER", "lock_pha", { { "pha_amt", "Amt" }, { "pha_rate", "Rate" }, { "pha_depth", "Depth" }, { "pha_fb", "Feedbk" } } },
        { "WOBBLE", "lock_wob", { { "wob_amt", "Amt" }, { "wob_rate", "Rate" }, { "wob_depth", "Depth" } } },
        { "RING MOD", "lock_rng", { { "rng_amt", "Amt" }, { "rng_freq", "Freq" } } },
        { "DRIVE", "lock_drv", { { "drv_amt", "Amt" }, { "drv_drive", "Drive" }, { "drv_tone", "Tone" } } },
        { "RESONATOR", "lock_res", { { "res_amt", "Amt" }, { "res_pitch", "Pitch" }, { "res_fb", "Feedbk" } } },
        { "AUTOPAN", "lock_apn", { { "apn_amt", "Amt" }, { "apn_rate", "Rate" }, { "apn_mode", "Trem/Pan" } } },
    };
    return defs;
}

// Curated effect combinations. The randomizer sometimes builds a sound around one of these.
struct Recipe
{
    const char* name;
    std::vector<int> fx;
};

inline const std::vector<Recipe>& recipes()
{
    static const std::vector<Recipe> r = {
        { "Dreamy", { FX_STR, FX_RVB, FX_PHA, FX_VERB } },
        { "Glitch Lab", { FX_STU, FX_SCR, FX_CR, FX_TST } },
        { "Outer Space", { FX_GRN, FX_PIT, FX_VERB, FX_DL } },
        { "Robo Party", { FX_RNG, FX_RES, FX_FG } },
        { "Seasick", { FX_WOB, FX_FLT, FX_APN, FX_DL } },
        { "Backwards Day", { FX_REV, FX_RVB, FX_DL } },
        { "Tape Meltdown", { FX_TST, FX_WOB, FX_DRV, FX_CR } },
        { "Swirly", { FX_PHA, FX_FL, FX_APN, FX_GRN } },
        { "Crunchy Cloud", { FX_DRV, FX_GRN, FX_FLT, FX_VERB } },
        { "Time Warp", { FX_STR, FX_SCR, FX_PIT, FX_REV } },
    };
    return r;
}
