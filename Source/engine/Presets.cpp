// Factory presets. Each preset lists only what differs from the parameter defaults.
//
// Choice indices, for reference:
//   emphasis:  0 50 us, 1 75 us
//   intf_type: 0 Buzz, 1 Flutter, 2 Crosstalk
#include "Engine.h"
#include <cstring>

namespace ps
{
int paramIndex (const char* id)
{
    const auto* d = paramDefs();
    for (int i = 0; i < NumParams; ++i)
        if (std::strcmp (d[i].id, id) == 0) return i;
    return -1;
}

namespace
{
const char* const kAir = "On Air";
const char* const kWeak = "Weak Signal";
const char* const kTape = "Tape Packs";
const char* const kFx = "Intros & FX";
const char* const kUtil = "Utility";

std::vector<Preset> build()
{
    return {
        // ------------------------------------------------------------ On Air
        { "Tower Block FM", kAir, { {"processing",0.6f}, {"strength",0.85f}, {"drift",0.15f}, {"hiss",0.2f} } },
        { "Clean Rig, Good Aerial", kAir, { {"processing",0.45f}, {"strength",1.0f}, {"drift",0.0f}, {"hiss",0.05f} } },
        { "Slammed Jungle Station", kAir, { {"processing",1.0f}, {"strength",0.8f}, {"drift",0.2f}, {"hiss",0.25f} } },
        { "Sunday Garage Show", kAir, { {"processing",0.7f}, {"strength",0.9f}, {"drift",0.1f}, {"hiss",0.12f}, {"stereo",0.8f} } },
        { "Rave Hotline", kAir, { {"processing",0.85f}, {"strength",0.7f}, {"drift",0.3f}, {"hiss",0.3f}, {"intf_amount",0.25f}, {"intf_rate",6} } },
        { "Across the Water (75us)", kAir, { {"processing",0.65f}, {"emphasis",1}, {"strength",0.85f} } },

        // ------------------------------------------------------------ Weak Signal
        { "Edge of Range", kWeak, { {"processing",0.7f}, {"strength",0.45f}, {"drift",0.35f}, {"hiss",0.35f} } },
        { "Mono and Fading", kWeak, { {"processing",0.7f}, {"strength",0.3f}, {"drift",0.25f}, {"hiss",0.3f} } },
        { "Back Bedroom Aerial", kWeak, { {"processing",0.75f}, {"strength",0.5f}, {"drift",0.4f}, {"hiss",0.3f}, {"intf_type",1}, {"intf_amount",0.35f}, {"intf_rate",10} } },
        { "Lift Shaft", kWeak, { {"processing",0.8f}, {"strength",0.2f}, {"drift",0.5f}, {"hiss",0.4f}, {"intf_type",1}, {"intf_amount",0.5f}, {"intf_rate",18} } },
        { "Barely Tuned In", kWeak, { {"processing",0.8f}, {"weak",0.85f} } },

        // ------------------------------------------------------------ Tape Packs
        { "Tape Pack C90", kTape, { {"processing",0.75f}, {"strength",0.8f}, {"drift",0.2f}, {"hiss",0.25f}, {"cass_on",1}, {"cass_wow",0.3f}, {"cass_sat",0.4f} } },
        { "Fifth Generation Dub", kTape, { {"processing",0.8f}, {"strength",0.75f}, {"hiss",0.35f}, {"cass_on",1}, {"cass_wow",0.6f}, {"cass_sat",0.7f} } },
        { "Walkman on the Bus", kTape, { {"processing",0.7f}, {"strength",0.6f}, {"drift",0.3f}, {"cass_on",1}, {"cass_wow",0.85f}, {"cass_sat",0.5f} } },
        { "Car Stereo Recording", kTape, { {"processing",0.9f}, {"strength",0.65f}, {"drift",0.25f}, {"stereo",0.6f}, {"cass_on",1}, {"cass_wow",0.45f}, {"cass_sat",0.55f},
                                          {"intf_type",1}, {"intf_amount",0.3f}, {"intf_rate",5} } },

        // ------------------------------------------------------------ Intros & FX
        { "Intro: Tuning In", kFx, { {"processing",0.8f}, {"weak",1.0f}, {"intf_type",2}, {"intf_amount",0.4f} } },
        { "Breakdown Radio", kFx, { {"processing",0.9f}, {"strength",0.4f}, {"drift",0.45f}, {"hiss",0.35f}, {"stereo",0.0f} } },
        { "Neighbour's Station", kFx, { {"processing",0.7f}, {"strength",0.6f}, {"intf_type",2}, {"intf_amount",0.7f}, {"intf_rate",14} } },
        { "Phone on the Speaker", kFx, { {"processing",0.7f}, {"strength",0.75f}, {"intf_type",0}, {"intf_amount",0.7f}, {"intf_rate",20} } },
        { "Half Wet Air", kFx, { {"processing",0.8f}, {"strength",0.55f}, {"drift",0.3f}, {"hiss",0.3f}, {"mix",0.5f} } },

        // ------------------------------------------------------------ Utility
        { "Processing Only", kUtil, { {"processing",0.7f}, {"strength",1.0f}, {"drift",0.0f}, {"hiss",0.0f} } },
        { "Transparent", kUtil, { {"processing",0.0f}, {"strength",1.0f}, {"drift",0.0f}, {"hiss",0.0f} } },
        { "Mono Check", kUtil, { {"processing",0.0f}, {"strength",1.0f}, {"drift",0.0f}, {"hiss",0.0f}, {"stereo",0.0f} } },
    };
}
} // namespace

const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> p = build();
    return p;
}

const std::vector<std::string>& presetBanks()
{
    static const std::vector<std::string> b { kAir, kWeak, kTape, kFx, kUtil };
    return b;
}

std::array<float, NumParams> presetValues (const Preset& p)
{
    std::array<float, NumParams> v {};
    const auto* d = paramDefs();
    for (int i = 0; i < NumParams; ++i) v[(size_t) i] = d[i].def;
    for (const auto& kv : p.values)
    {
        const int idx = paramIndex (kv.first.c_str());
        if (idx >= 0) v[(size_t) idx] = kv.second;
    }
    return v;
}
} // namespace ps
