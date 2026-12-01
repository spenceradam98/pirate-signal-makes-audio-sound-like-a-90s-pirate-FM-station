// Pirate Signal engine: a 90s pirate FM station, off-air, onto a cassette.
// The chain follows the real signal path:
//   Station  ->  broadcast multiband limiter, FM pre-emphasis, composite clipper, 15 kHz stereo cutoff
//   Air      ->  signal strength (stereo blend to mono, hiss, high blend, multipath flutter),
//                tuning drift, interference bursts
//   Receiver ->  FM de-emphasis
//   Cassette ->  wow and flutter, tape saturation, head bump, HF loss (optional)
// Plain C++17, no JUCE, so it can be unit tested.
#pragma once

#include "Dsp.h"
#include "Params.h"
#include <atomic>
#include <string>
#include <utility>
#include <vector>

namespace ps
{
// ---------------------------------------------------------------- Emphasis
// First-order FM pre-emphasis shelf (1 + s*tau1) / (1 + s*tau2), via the bilinear transform.
// tau2 puts the shelf's top near 20 kHz (as a real broadcast pre-emphasis network does) so the
// filter stays bounded. The receiver's de-emphasis is the exact inverse, so a signal that is not
// clipped on the way comes out flat.
struct EmphasisFilter
{
    double b0 = 1, b1 = 0, a1 = 0, x1 = 0, y1 = 0;
    void set (double fs, double tau, bool inverse);
    void reset() { x1 = y1 = 0; }
    inline double process (double x) { const double y = b0 * x + b1 * x1 - a1 * y1; x1 = x; y1 = y; return y; }
};

// ---------------------------------------------------------------- Station: the transmitter's processing
// Three-band limiter (complementary splits at 200 Hz and 3 kHz, so the bands always sum back to the
// input), driven harder as Processing rises: release times are short, so the station "breathes" and
// pumps the way loud FM did. Then pre-emphasis, a soft composite clipper at 100% modulation (it clips
// the pre-emphasised highs hardest, the classic dull, crunchy cymbals of hot FM) and an 8th-order
// 15 kHz low-pass (the stereo pilot protection filter).
class Station
{
public:
    void prepare (double fs);
    void reset();
    void set (double processing, int emphasisIndex);
    inline void process (double& l, double& r);

    double deepestGrDb = 0;   // deepest band gain reduction since the last read (dB, <= 0)

private:
    double fs = 48000, amount = -1;
    int emph = -1;
    double drive = 1, thr = 1, ceilingGain = 1;
    double atk[3] {}, rel[3] {}, bandGain[3] { 1, 1, 1 };
    double env[3] {};
    OnePoleLP splitLow[2], splitMid[2];
    EmphasisFilter pre[2];
    Adaa<KneeClip> clip[2];
    Biquad lp[2][4];
};

// ---------------------------------------------------------------- Interference bursts
// Random bursts (Poisson, Rate per minute). Each burst has its own length, strength and colour.
//   Buzz      gated pulse buzz (the "dit-dit-dit" of a nearby transmitter or phone)
//   Flutter   deep, fast amplitude flutter with noise spikes (aircraft and multipath)
//   Crosstalk an adjacent station bleeding through: band-limited babble and a heterodyne whistle
class Interference
{
public:
    void prepare (double fs);
    void reset();
    void set (int type, double amount, double perMinute);
    // Returns the gain to apply to the programme and writes the interference signal to add.
    inline double process (double& addL, double& addR);

    float activity = 0;   // envelope of the current burst, 0..1 (for the UI)

private:
    void startBurst();
    double fs = 48000, amount = 0, perSample = 0;
    int type = 0;
    Rng rng { 0x51A7E5u };
    long remain = 0, length = 0;
    double intensity = 0, buzzHz = 150, buzzPhase = 0, gatePhase = 0, gateHz = 8;
    double flutterPhase = 0, flutterHz = 15, whistleHz = 3000, whistlePhase = 0, whistleSweep = 0;
    Wander syllable { 0x777u };
    Biquad band[2], buzzTone;
};

// ---------------------------------------------------------------- Air + receiver
// Signal strength sets the receiver's world: hiss rises (worse in the stereo difference channel, as
// on a real FM receiver), the stereo decoder blends towards mono, the high-blend filter closes, and
// multipath flutter and slow fading appear. Tuning drift is a slow random mistuning: the detector
// runs off-centre, so it adds asymmetric distortion, a little more noise and a faint whistle.
class Receiver
{
public:
    void prepare (double fs);
    void reset();
    struct Settings { double strength = 1, drift = 0, stereo = 1, hiss = 0; int emphasis = 0; };
    void set (const Settings&);
    inline void process (double& l, double& r);

    float meterStrength = 1, meterStereo = 1, meterDial = 0;

private:
    void updateFilters (double strength);
    double fs = 48000;
    Settings s;
    int emph = -1, filterCount = 0;
    Smoothed strength, stereo;
    double hissGain = 0, mistune = 0, dial = 0;
    double fadePhase = 0;
    Rng noiseRng { 0xC0FFEEu };
    Wander drift { 0xD21F7u }, fade { 0xFADEu }, picket { 0x91C3u };
    OnePoleHP noiseHp[2], dcBlock[2];
    Biquad noiseLp[2], highBlend[2];
    EmphasisFilter de[2];
    double whistlePhase = 0;
};

// ---------------------------------------------------------------- Cassette
// The tape pack: wow (slow, with random drift) and flutter (two faster components) on a modulated
// delay, a biased tanh saturation, head bump near 70 Hz, HF loss, and a little extra tape hiss.
// The delay line always runs, at a fixed base delay, so latency doesn't change when it is switched.
class Cassette
{
public:
    void prepare (double fs);
    void reset();
    void set (double wow, double sat);
    // Reads the delayed signal; when 'tape' is false it returns the exact base delay with no colour.
    inline void process (double& l, double& r, double tapeMix);
    int baseDelaySamples() const { return baseDelay; }

private:
    double fs = 48000, wowAmt = -1, satAmt = -1;
    int baseDelay = 192;
    DelayLine line[2];
    double wowPhase = 0, flutPhase1 = 0, flutPhase2 = 0, satDrive = 1;
    Wander wowDrift { 0xAB12u };
    Rng hissRng { 0x7A9Eu };
    Adaa<BiasedTanh> shaper[2];
    Biquad bump[2], hf[2];
};

// ---------------------------------------------------------------- Engine
class Engine
{
public:
    Engine();

    void prepare (double sampleRate, int maxBlock);
    void reset();

    // Parameter values in their natural units (as in the ParamDef table).
    void setParam (int index, float value) { if (index >= 0 && index < NumParams) values[(size_t) index] = value; }
    float getParam (int index) const { return values[(size_t) index]; }

    // Safe in place (out may equal in).
    void process (const float* inL, const float* inR, float* outL, float* outR, int numSamples);

    // Constant latency (the cassette's base delay; the dry signal is delayed to match).
    int latencySamples() const { return cassette.baseDelaySamples(); }

    // The effective settings after the Weak Signal macro (exposed for the tests and the UI).
    struct Effective { double strength, drift, hiss, intfAmount, intfRate; };
    Effective effective() const;

    // Metering for the UI (written on the audio thread, read by the UI).
    std::atomic<float> outPeak { 0 }, grDb { 0 }, strengthMeter { 1 }, stereoMeter { 1 }, dialMeter { 0 }, burstMeter { 0 };

private:
    void update();

    double fs = 48000;
    int maxBlock = 512;
    std::array<float, NumParams> values {};

    Station station;
    Receiver receiver;
    Interference interference;
    Cassette cassette;
    DelayLine dryDelay[2];

    Smoothed inGain, outGain, mix, tapeOn;
};

// ---------------------------------------------------------------- Presets
struct Preset
{
    std::string name;
    std::string bank;
    std::vector<std::pair<std::string, float>> values;   // overrides on top of the parameter defaults
};

const std::vector<Preset>& factoryPresets();
const std::vector<std::string>& presetBanks();

// Full parameter vector for a preset (defaults + overrides).
std::array<float, NumParams> presetValues (const Preset&);
} // namespace ps
