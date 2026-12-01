#include "Engine.h"

namespace ps
{
namespace
{
inline double smoothstep (double e0, double e1, double x)
{
    const double t = clampd ((x - e0) / (e1 - e0), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}
inline double coefFor (double fs, double ms) { return std::exp (-1.0 / (std::max (0.01, ms) * 0.001 * fs)); }
constexpr double kTwoPi = 2.0 * kPi;
} // namespace

// ============================================================================ Emphasis
void EmphasisFilter::set (double fs, double tau, bool inverse)
{
    const double tauTop = 1.0 / (kTwoPi * 20000.0);
    const double t1 = inverse ? tauTop : tau, t2 = inverse ? tau : tauTop;
    const double K = 2.0 * fs;
    const double d = 1.0 + t2 * K;
    b0 = (1.0 + t1 * K) / d;
    b1 = (1.0 - t1 * K) / d;
    a1 = (1.0 - t2 * K) / d;
}

// ============================================================================ Station
void Station::prepare (double sampleRate)
{
    fs = sampleRate;
    amount = -1; emph = -1;
    for (int c = 0; c < 2; ++c)
    {
        splitLow[c].set (fs, 200.0);
        splitMid[c].set (fs, 3000.0);
        clip[c].s.k = 0.85;
    }
    // 8th-order Butterworth: the pilot-protection low-pass of the stereo encoder
    const double qs[4] = { 0.50979558, 0.60134489, 0.89997622, 2.56291545 };
    const double fc = std::min (15000.0, fs * 0.42);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < 4; ++i) lp[c][i].lowpass (fs, fc, qs[i]);
    reset();
}

void Station::reset()
{
    for (int c = 0; c < 2; ++c)
    {
        splitLow[c].reset(); splitMid[c].reset(); pre[c].reset(); clip[c].reset();
        for (auto& f : lp[c]) f.reset();
    }
    for (auto& e : env) e = 0;
    deepestGrDb = 0;
}

void Station::set (double processing, int emphasisIndex)
{
    if (emphasisIndex != emph)
    {
        emph = emphasisIndex;
        for (auto& p : pre) p.set (fs, emphasisTau (emph), false);
    }
    if (processing == amount) return;
    amount = clampd (processing, 0.0, 1.0);
    drive = dbToGain (15.0 * amount);
    thr = dbToGain (-12.0 * amount);
    ceilingGain = dbToGain (-1.5 * amount) / thr;   // limited level lands just under full modulation
    const double atkMs[3] = { 6.0, 2.0, 1.0 };
    const double relMs[3] = { 320.0, 130.0, 70.0 };
    const double speed = 1.4 - 0.8 * amount;         // hotter processing releases faster: the pump
    for (int b = 0; b < 3; ++b)
    {
        atk[b] = coefFor (fs, atkMs[b]);
        rel[b] = coefFor (fs, relMs[b] * speed);
    }
    bandGain[0] = dbToGain (2.0 * amount);   // a little extra weight
    bandGain[1] = 1.0;
    bandGain[2] = dbToGain (2.5 * amount);   // and the bright "radio" top
}

inline void Station::process (double& l, double& r)
{
    double in[2] = { l, r }, band[3][2];
    for (int c = 0; c < 2; ++c)
    {
        const double lo = splitLow[c].process (in[c]);
        const double rest = in[c] - lo;
        const double mid = splitMid[c].process (rest);
        band[0][c] = lo; band[1][c] = mid; band[2][c] = rest - mid;   // sums back to the input exactly
    }
    double out[2] = { 0, 0 };
    for (int b = 0; b < 3; ++b)
    {
        const double x0 = band[b][0] * drive, x1 = band[b][1] * drive;
        const double e = std::max (std::fabs (x0), std::fabs (x1));   // linked stereo detector
        env[b] = e > env[b] ? e + atk[b] * (env[b] - e) : e + rel[b] * (env[b] - e);
        const double g = env[b] > thr ? thr / env[b] : 1.0;
        if (g < 1.0) deepestGrDb = std::min (deepestGrDb, gainToDb (g));
        out[0] += x0 * g * bandGain[b];
        out[1] += x1 * g * bandGain[b];
    }
    for (int c = 0; c < 2; ++c)
    {
        double y = pre[c].process (out[c] * ceilingGain);
        y = clip[c].process (y);
        for (auto& f : lp[c]) y = f.process (y);
        out[c] = y;
    }
    l = out[0]; r = out[1];
}

// ============================================================================ Interference
void Interference::prepare (double sampleRate)
{
    fs = sampleRate;
    band[0].bandpass (fs, 900.0, 0.6);
    band[1].lowpass (fs, 3000.0, 0.707);
    buzzTone.bandpass (fs, 1200.0, 0.8);
    syllable.set (fs, 5.0);
    reset();
}

void Interference::reset()
{
    rng = Rng (0x51A7E5u);
    syllable.reset (0x777u);
    remain = length = 0;
    activity = 0;
    for (auto& b : band) b.reset();
    buzzTone.reset();
}

void Interference::set (int t, double amt, double perMinute)
{
    type = t;
    amount = clampd (amt, 0.0, 1.0);
    perSample = std::max (0.0, perMinute) / 60.0 / fs;
}

void Interference::startBurst()
{
    const double u = rng.uni();
    double sec;
    switch (type)
    {
        case 0:  sec = 0.08 + 0.7 * u * u; break;   // buzz: short
        case 1:  sec = 0.2 + 1.0 * u; break;        // flutter
        default: sec = 0.4 + 2.1 * u; break;        // crosstalk: longer
    }
    length = remain = std::max (1L, (long) (sec * fs));
    intensity = amount * (0.5 + 0.5 * rng.uni());
    buzzHz = 100.0 + 140.0 * rng.uni();
    gateHz = 6.0 + 5.0 * rng.uni();
    flutterHz = 8.0 + 20.0 * rng.uni();
    whistleHz = 1000.0 + 5000.0 * rng.uni();
    whistleSweep = rng.bi() * 800.0 / fs;
    gatePhase = buzzPhase = flutterPhase = 0;
}

inline double Interference::process (double& addL, double& addR)
{
    addL = addR = 0;
    if (remain <= 0)
    {
        activity = 0;
        if (amount <= 0.0 || perSample <= 0.0 || rng.uni() >= perSample) return 1.0;
        startBurst();
    }
    const long elapsed = length - remain;
    --remain;
    const double env = std::min (1.0, std::min ((double) elapsed / (0.008 * fs), (double) remain / (0.04 * fs)));
    const double k = env * intensity;
    activity = (float) k;

    double add = 0, gain = 1;
    if (type == 0)
    {
        buzzPhase += buzzHz / fs; if (buzzPhase >= 1) buzzPhase -= 1;
        gatePhase += gateHz / fs; if (gatePhase >= 1) gatePhase -= 1;
        const double gate = gatePhase < 0.45 ? 1.0 : 0.0;
        const double tone = buzzTone.process (buzzPhase < 0.5 ? 1.0 : -1.0);
        add = tone * gate * k * 0.5;
        gain = 1.0 - 0.25 * k * gate;
    }
    else if (type == 1)
    {
        flutterPhase += flutterHz / fs; if (flutterPhase >= 1) flutterPhase -= 1;
        const double m = 0.5 + 0.5 * std::sin (kTwoPi * flutterPhase);
        gain = 1.0 - 0.9 * k * m;
        add = rng.bi() * k * (m > 0.85 ? 0.08 : 0.015);
    }
    else
    {
        const double n = band[1].process (band[0].process (rng.bi()));
        const double syl = std::max (0.0, syllable.next());
        whistleHz = clampd (whistleHz + whistleSweep, 600.0, std::min (8000.0, fs * 0.4));
        whistlePhase += whistleHz / fs; if (whistlePhase >= 1) whistlePhase -= 1;
        add = (n * (0.2 + 2.0 * syl) * 0.5 + std::sin (kTwoPi * whistlePhase) * 0.05) * k;
        gain = 1.0 - 0.3 * k;
    }
    addL = addR = add;
    return gain;
}

// ============================================================================ Receiver
void Receiver::prepare (double sampleRate)
{
    fs = sampleRate;
    strength.setTime (fs, 0.08);
    stereo.setTime (fs, 0.15);
    drift.set (fs, 0.12);
    fade.set (fs, 0.4);
    picket.set (fs, 9.0);
    for (int c = 0; c < 2; ++c)
    {
        noiseHp[c].set (fs, 2000.0);
        noiseLp[c].lowpass (fs, std::min (15000.0, fs * 0.42), 0.707);
        dcBlock[c].set (fs, 8.0);
    }
    emph = -1;
    set (s);
    strength.snap (s.strength);
    stereo.snap (s.stereo);
    updateFilters (s.strength);
    reset();
}

void Receiver::reset()
{
    noiseRng = Rng (0xC0FFEEu);
    drift.reset (0xD21F7u); fade.reset (0xFADEu); picket.reset (0x91C3u);
    for (int c = 0; c < 2; ++c)
    {
        noiseHp[c].reset(); noiseLp[c].reset(); dcBlock[c].reset(); highBlend[c].reset(); de[c].reset();
    }
    strength.snap (s.strength);
    stereo.snap (s.stereo);
    updateFilters (s.strength);
    whistlePhase = 0;
    filterCount = 0;
}

void Receiver::set (const Settings& n)
{
    s = n;
    s.strength = clampd (s.strength, 0.0, 1.0);
    strength.target = s.strength;
    stereo.target = clampd (s.stereo, 0.0, 1.0);
    if (s.emphasis != emph)
    {
        emph = s.emphasis;
        for (auto& d : de) d.set (fs, emphasisTau (emph), true);
    }
}

void Receiver::updateFilters (double st)
{
    // high blend: a weak signal closes the receiver's top end, from 15 kHz down to about 2.7 kHz
    const double fc = std::min (15000.0, fs * 0.42) * (0.18 + 0.82 * smoothstep (0.0, 0.6, st));
    for (auto& f : highBlend) f.lowpass (fs, fc, 0.707);
    hissGain = s.hiss * dbToGain (-36.0) + dbToGain (-84.0 + 66.0 * std::pow (1.0 - st, 1.6));
}

inline void Receiver::process (double& l, double& r)
{
    const double st = strength.next();
    if (--filterCount <= 0) { filterCount = 32; updateFilters (st); }

    const double weak = 1.0 - st;
    dial = s.drift * drift.next();
    mistune = std::fabs (dial) * 0.7 + s.drift * 0.3;
    const double fadeGain = 1.0 - weak * weak * 0.5 * (0.5 + 0.5 * fade.next());
    const double pick = 1.0 - weak * weak * weak * 0.6 * std::max (0.0, picket.next());
    const double sb = stereo.next() * smoothstep (0.3, 0.75, st);

    double M = 0.5 * (l + r), S = 0.5 * (l - r);
    // off-centre detector: even-order bend plus a soft compression of the peaks
    if (mistune > 0.0)
    {
        auto bend = [this] (double x) { const double y = x + 0.5 * mistune * x * x; return y / (1.0 + 0.8 * mistune * std::fabs (y)); };
        M = bend (M); S = bend (S);
    }
    const double hn = hissGain * (1.0 + 2.5 * mistune);
    const double nM = noiseLp[0].process (noiseHp[0].process (noiseRng.bi())) * hn;
    const double nS = noiseLp[1].process (noiseHp[1].process (noiseRng.bi())) * hn * 4.0;   // stereo is ~12 dB noisier
    const double prog = fadeGain * pick;
    M = M * prog + nM;
    S = (S * prog + nS) * sb;

    if (mistune > 0.02)
    {
        whistlePhase += (1500.0 + 2500.0 * std::fabs (dial)) / fs;
        if (whistlePhase >= 1) whistlePhase -= 1;
        M += std::sin (kTwoPi * whistlePhase) * dbToGain (-50.0) * mistune * mistune;
    }

    double out[2] = { M + S, M - S };
    for (int c = 0; c < 2; ++c)
        out[c] = dcBlock[c].process (highBlend[c].process (de[c].process (out[c])));
    l = out[0]; r = out[1];

    meterStrength = (float) (st * prog);
    meterStereo = (float) sb;
    meterDial = (float) dial;
}

// ============================================================================ Cassette
void Cassette::prepare (double sampleRate)
{
    fs = sampleRate;
    baseDelay = std::max (8, (int) std::lround (0.004 * fs));
    for (auto& d : line) d.setMaxSamples (2 * baseDelay + 8);
    wowDrift.set (fs, 0.3);
    for (auto& sh : shaper) sh.s.setBias (0.12);
    wowAmt = satAmt = -1;
    set (0.3, 0.35);
    reset();
}

void Cassette::reset()
{
    for (auto& d : line) d.reset();
    for (auto& sh : shaper) sh.reset();
    for (int c = 0; c < 2; ++c) { bump[c].reset(); hf[c].reset(); }
    wowPhase = flutPhase1 = flutPhase2 = 0;
    wowDrift.reset (0xAB12u);
    hissRng = Rng (0x7A9Eu);
}

void Cassette::set (double wow, double sat)
{
    wowAmt = clampd (wow, 0.0, 1.0);
    if (sat == satAmt) return;
    satAmt = clampd (sat, 0.0, 1.0);
    satDrive = 1.0 + 5.0 * satAmt;
    for (int c = 0; c < 2; ++c)
    {
        bump[c].peak (fs, 70.0, 0.9, 1.0 + 2.5 * satAmt);
        hf[c].lowpass (fs, std::min (13000.0 - 6000.0 * satAmt, fs * 0.42), 0.6);
    }
}

inline void Cassette::process (double& l, double& r, double tapeMix)
{
    line[0].push (l);
    line[1].push (r);
    const double dryL = line[0].at (baseDelay), dryR = line[1].at (baseDelay);
    if (tapeMix <= 0.0) { l = dryL; r = dryR; return; }

    wowPhase += 0.55 / fs; if (wowPhase >= 1) wowPhase -= 1;
    flutPhase1 += 7.1 / fs; if (flutPhase1 >= 1) flutPhase1 -= 1;
    flutPhase2 += 12.7 / fs; if (flutPhase2 >= 1) flutPhase2 -= 1;
    const double dWow = wowAmt * 0.0016 * fs * (0.7 * std::sin (kTwoPi * wowPhase) + 0.3 * wowDrift.next());
    const double dFlut = wowAmt * fs * (25.0e-6 * std::sin (kTwoPi * flutPhase1) + 10.0e-6 * std::sin (kTwoPi * flutPhase2));
    const double d = (double) baseDelay + tapeMix * (dWow + dFlut);

    double y[2] = { line[0].read (d), line[1].read (d) };
    const double hiss = dbToGain (-68.0);
    for (int c = 0; c < 2; ++c)
    {
        double v = shaper[c].process (y[c] * satDrive) / satDrive;
        v = hf[c].process (bump[c].process (v));
        y[c] = v + hissRng.bi() * hiss;
    }
    l = dryL + tapeMix * (y[0] - dryL);
    r = dryR + tapeMix * (y[1] - dryR);
}

// ============================================================================ Engine
Engine::Engine()
{
    const auto* d = paramDefs();
    for (int i = 0; i < NumParams; ++i) values[(size_t) i] = d[i].def;
}

Engine::Effective Engine::effective() const
{
    const double w = clampd (values[WeakSignal], 0.0, 1.0);
    Effective e;
    e.strength = values[Strength] * (1.0 - 0.92 * w);
    e.drift = values[Drift] + (1.0 - values[Drift]) * 0.65 * w;
    e.hiss = values[Hiss] + (1.0 - values[Hiss]) * 0.25 * w;
    e.intfAmount = values[IntfAmount] + (1.0 - values[IntfAmount]) * 0.6 * w;
    e.intfRate = values[IntfRate] + (60.0 - values[IntfRate]) * 0.3 * w;
    return e;
}

void Engine::prepare (double sampleRate, int block)
{
    fs = sampleRate;
    maxBlock = std::max (1, block);
    station.prepare (fs);
    receiver.prepare (fs);
    interference.prepare (fs);
    cassette.prepare (fs);
    for (auto& d : dryDelay) d.setMaxSamples (cassette.baseDelaySamples() + 8);
    for (auto* sm : { &inGain, &outGain, &mix, &tapeOn }) sm->setTime (fs, 0.02);
    update();
    inGain.snap (inGain.target); outGain.snap (outGain.target); mix.snap (mix.target); tapeOn.snap (tapeOn.target);
    reset();
}

void Engine::reset()
{
    station.reset();
    interference.reset();
    cassette.reset();
    for (auto& d : dryDelay) d.reset();
    update();
    receiver.reset();
}

void Engine::update()
{
    const auto e = effective();
    station.set (values[Processing], (int) values[Emphasis]);
    interference.set ((int) values[IntfType], e.intfAmount, e.intfRate);
    Receiver::Settings rs;
    rs.strength = e.strength; rs.drift = e.drift; rs.hiss = e.hiss;
    rs.stereo = values[StereoBlend]; rs.emphasis = (int) values[Emphasis];
    receiver.set (rs);
    cassette.set (values[Wow], values[TapeSat]);
    inGain.target = dbToGain (values[InGain]);
    outGain.target = dbToGain (values[OutGain]);
    mix.target = clampd (values[Mix], 0.0, 1.0);
    tapeOn.target = values[CassetteOn] > 0.5f ? 1.0 : 0.0;
}

void Engine::process (const float* inL, const float* inR, float* outL, float* outR, int numSamples)
{
    update();
    const int lat = cassette.baseDelaySamples();
    float peak = 0, burst = 0;
    for (int i = 0; i < numSamples; ++i)
    {
        const double g = inGain.next();
        double l = inL[i] * g, r = inR[i] * g;
        dryDelay[0].push (l); dryDelay[1].push (r);

        station.process (l, r);
        double aL, aR;
        const double ig = interference.process (aL, aR);
        l = l * ig + aL; r = r * ig + aR;
        burst = std::max (burst, interference.activity);
        receiver.process (l, r);
        cassette.process (l, r, tapeOn.next());

        const double m = mix.next(), og = outGain.next();
        const double yl = (dryDelay[0].at (lat) + m * (l - dryDelay[0].at (lat))) * og;
        const double yr = (dryDelay[1].at (lat) + m * (r - dryDelay[1].at (lat))) * og;
        outL[i] = (float) yl;
        outR[i] = (float) yr;
        peak = std::max (peak, (float) std::max (std::fabs (yl), std::fabs (yr)));
    }
    outPeak.store (std::max (outPeak.load(), peak));
    grDb.store ((float) std::min ((double) grDb.load(), station.deepestGrDb));
    station.deepestGrDb = 0;
    strengthMeter.store (receiver.meterStrength);
    stereoMeter.store (receiver.meterStereo);
    dialMeter.store (receiver.meterDial);
    burstMeter.store (std::max (burstMeter.load(), burst));
}
} // namespace ps
