// The parameter table: the single source of truth for the engine, the plugin's
// AudioProcessorValueTreeState, the presets and the editor.
#pragma once

namespace ps
{
enum class Kind { Float, Choice, Bool };

struct ParamDef
{
    const char* id;
    const char* name;
    Kind kind;
    float min, max, def;
    float centre;          // value shown at 12 o'clock for skewed ranges (0 = linear)
    const char* unit;
    const char* choices;   // '|' separated, for Choice
};

// X(enumName, id, display name, kind, min, max, default, centre, unit, choices)
#define PS_PARAMS(X) \
    X (InGain,      "in_gain",      "Input",            Float, -24, 24, 0, 0, "dB", "") \
    X (Processing,  "processing",   "Processing",       Float,  0, 1, 0.5f, 0, "%", "") \
    X (Emphasis,    "emphasis",     "Emphasis",         Choice, 0, 1, 0, 0, "", "50 us|75 us") \
    X (Strength,    "strength",     "Signal Strength",  Float,  0, 1, 0.85f, 0, "%", "") \
    X (Drift,       "drift",        "Tuning Drift",     Float,  0, 1, 0.15f, 0, "%", "") \
    X (StereoBlend, "stereo",       "Stereo / Mono",    Float,  0, 1, 1, 0, "%", "") \
    X (Hiss,        "hiss",         "Hiss",             Float,  0, 1, 0.2f, 0, "%", "") \
    X (IntfType,    "intf_type",    "Interference Type", Choice, 0, 2, 0, 0, "", "Buzz|Flutter|Crosstalk") \
    X (IntfAmount,  "intf_amount",  "Interference",     Float,  0, 1, 0, 0, "%", "") \
    X (IntfRate,    "intf_rate",    "Burst Rate",       Float,  1, 60, 8, 8, "/min", "") \
    X (CassetteOn,  "cass_on",      "Cassette On",      Bool,   0, 1, 0, 0, "", "") \
    X (Wow,         "cass_wow",     "Wow & Flutter",    Float,  0, 1, 0.3f, 0, "%", "") \
    X (TapeSat,     "cass_sat",     "Tape Saturation",  Float,  0, 1, 0.35f, 0, "%", "") \
    X (WeakSignal,  "weak",         "Weak Signal",      Float,  0, 1, 0, 0, "%", "") \
    X (Mix,         "mix",          "Mix",              Float,  0, 1, 1, 0, "%", "") \
    X (OutGain,     "out_gain",     "Output",           Float, -24, 24, 0, 0, "dB", "")

enum P : int
{
#define PS_ENUM(e, ...) e,
    PS_PARAMS (PS_ENUM)
#undef PS_ENUM
    NumParams
};

inline const ParamDef* paramDefs()
{
#define PS_DEF(e, id, name, kind, mn, mx, df, ct, unit, ch) ParamDef { id, name, Kind::kind, (float) (mn), (float) (mx), (float) (df), (float) (ct), unit, ch },
    static const ParamDef defs[NumParams] = { PS_PARAMS (PS_DEF) };
#undef PS_DEF
    return defs;
}

// Index for an id string, or -1.
int paramIndex (const char* id);

// FM pre-emphasis time constants (seconds): 50 us (Europe, UK) or 75 us (Americas).
inline double emphasisTau (int index) { return index == 1 ? 75.0e-6 : 50.0e-6; }
} // namespace ps
