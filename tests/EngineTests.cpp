// Engine tests: parameter table and presets, latency and the dry path, near-transparency with
// everything clean, broadcast processing loudness and ceiling, the 15 kHz stereo cutoff, signal
// strength (hiss and stereo collapse), the Weak Signal macro, interference bursts, cassette wow,
// determinism, every preset stable at several sample rates, and CPU headroom.
#include "Engine.h"
#include <chrono>
#include <cstdio>
#include <set>
#include <string>

using namespace ps;

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL %s:%d: ", __FILE__, __LINE__); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

static double fs = 48000;

static std::array<float, NumParams> clean()
{
    auto v = presetValues (Preset { "", "", {} });
    v[Processing] = 0; v[Strength] = 1; v[Drift] = 0; v[Hiss] = 0; v[IntfAmount] = 0; v[CassetteOn] = 0; v[WeakSignal] = 0;
    return v;
}

static void setAll (Engine& e, const std::array<float, NumParams>& v) { for (int i = 0; i < NumParams; ++i) e.setParam (i, v[(size_t) i]); }

static void prep (Engine& e, const std::array<float, NumParams>& v) { setAll (e, v); e.prepare (fs, 256); }

// Runs a stereo signal through the engine in blocks of 256, in place.
static void run (Engine& e, std::vector<float>& l, std::vector<float>& r)
{
    for (size_t pos = 0; pos < l.size(); pos += 256)
    {
        const int n = (int) std::min<size_t> (256, l.size() - pos);
        e.process (l.data() + pos, r.data() + pos, l.data() + pos, r.data() + pos, n);
    }
}

static std::vector<float> sine (double freq, double peakDb, double seconds)
{
    std::vector<float> x ((size_t) (seconds * fs));
    const double a = dbToGain (peakDb);
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (a * std::sin (2 * kPi * freq * (double) i / fs));
    return x;
}

static double rms (const std::vector<float>& x, size_t from, size_t to)
{
    double s = 0; size_t n = 0;
    for (size_t i = from; i < to && i < x.size(); ++i) { s += (double) x[i] * x[i]; ++n; }
    return std::sqrt (s / (double) std::max<size_t> (1, n));
}

static double peak (const std::vector<float>& x, size_t from = 0)
{
    double p = 0;
    for (size_t i = from; i < x.size(); ++i) p = std::max (p, (double) std::fabs (x[i]));
    return p;
}

static bool finite (const std::vector<float>& x) { for (float v : x) if (! std::isfinite (v)) return false; return true; }

// ---------------------------------------------------------------- tests
static void testTable()
{
    std::set<std::string> ids;
    const auto* d = paramDefs();
    for (int i = 0; i < NumParams; ++i)
    {
        CHECK (ids.insert (d[i].id).second, "duplicate id %s", d[i].id);
        CHECK (d[i].def >= d[i].min && d[i].def <= d[i].max, "default out of range: %s", d[i].id);
        CHECK (paramIndex (d[i].id) == i, "paramIndex mismatch for %s", d[i].id);
    }
    CHECK (paramIndex ("nope") == -1, "unknown id should be -1");

    std::set<std::string> names, banks (presetBanks().begin(), presetBanks().end());
    CHECK (factoryPresets().size() >= 20, "expected at least 20 presets, got %d", (int) factoryPresets().size());
    for (const auto& p : factoryPresets())
    {
        CHECK (names.insert (p.name).second, "duplicate preset name %s", p.name.c_str());
        CHECK (banks.count (p.bank) == 1, "preset %s has unknown bank %s", p.name.c_str(), p.bank.c_str());
        for (const auto& kv : p.values)
        {
            const int idx = paramIndex (kv.first.c_str());
            CHECK (idx >= 0, "preset %s: unknown id %s", p.name.c_str(), kv.first.c_str());
            if (idx >= 0) CHECK (kv.second >= d[idx].min && kv.second <= d[idx].max, "preset %s: %s out of range", p.name.c_str(), kv.first.c_str());
        }
    }
}

static void testLatencyAndDry()
{
    Engine e;
    auto v = presetValues (factoryPresets()[0]);
    v[Mix] = 0;
    prep (e, v);
    const int lat = e.latencySamples();
    CHECK (lat == (int) std::lround (0.004 * fs), "latency %d", lat);
    auto l = sine (440, -12, 0.3), r = sine (660, -12, 0.3);
    const auto l0 = l, r0 = r;
    run (e, l, r);
    double err = 0;
    for (size_t i = (size_t) lat; i < l.size(); ++i)
        err = std::max (err, (double) std::max (std::fabs (l[i] - l0[i - (size_t) lat]), std::fabs (r[i] - r0[i - (size_t) lat])));
    CHECK (err < 1.0e-6, "Mix 0 should be the input delayed by the latency (err %g)", err);
}

static void testCleanIsNearTransparent()
{
    for (double f : { 100.0, 1000.0, 5000.0 })
    {
        Engine e;
        prep (e, clean());
        auto l = sine (f, -18, 1.0), r = l;
        const double inRms = rms (l, 0, l.size());
        run (e, l, r);
        const double diffDb = gainToDb (rms (l, l.size() / 2, l.size()) / inRms);
        CHECK (std::fabs (diffDb) < 0.5, "clean chain at %.0f Hz changed level by %.2f dB", f, diffDb);
    }
}

static void testProcessingLoudness()
{
    // a dynamic programme: a 200 Hz tone whose level steps between -30 and -6 dB, with a 4 kHz partial
    auto makeProgramme = [] ()
    {
        std::vector<float> x ((size_t) (3.0 * fs));
        for (size_t i = 0; i < x.size(); ++i)
        {
            const double t = (double) i / fs;
            const double lvl = dbToGain (((int) (t * 4) % 4) * -8.0 - 6.0);
            x[i] = (float) (lvl * (0.8 * std::sin (2 * kPi * 200 * t) + 0.2 * std::sin (2 * kPi * 4000 * t)));
        }
        return x;
    };
    double rmsAt[2] {}, pk[2] {};
    for (int k = 0; k < 2; ++k)
    {
        Engine e;
        auto v = clean();
        v[Processing] = k == 0 ? 0.0f : 1.0f;
        prep (e, v);
        auto l = makeProgramme(), r = l;
        run (e, l, r);
        rmsAt[k] = gainToDb (rms (l, (size_t) fs, l.size()));
        pk[k] = peak (l, (size_t) fs);
        CHECK (finite (l), "processing %d produced non-finite output", k);
    }
    CHECK (rmsAt[1] - rmsAt[0] > 5.0, "full processing should be much louder (%.1f vs %.1f dB RMS)", rmsAt[1], rmsAt[0]);
    CHECK (pk[1] < 1.3, "processed peak should stay near full modulation (%.2f)", pk[1]);

    // a +6 dB input slammed into the limiter: still bounded, and the meter shows gain reduction
    Engine e;
    auto v = clean();
    v[Processing] = 1;
    prep (e, v);
    auto l = sine (300, 6, 1.0), r = l;
    run (e, l, r);
    CHECK (peak (l, (size_t) (fs * 0.5)) < 1.3, "hot input peak %.2f", peak (l, (size_t) (fs * 0.5)));
    CHECK (e.grDb.load() < -6.0f, "expected heavy gain reduction, meter shows %.1f dB", e.grDb.load());
}

static void testStereoCutoff()
{
    Engine e;
    prep (e, clean());
    auto l = sine (17500, -20, 1.0), r = l;
    const double in = rms (l, 0, l.size());
    run (e, l, r);
    const double att = gainToDb (rms (l, l.size() / 2, l.size()) / in);
    CHECK (att < -25.0, "17.5 kHz should be well above the 15 kHz cutoff (only %.1f dB down)", att);
}

static double sideToMid (double strength)
{
    Engine e;
    auto v = clean();
    v[Strength] = (float) strength;
    prep (e, v);
    auto l = sine (500, -12, 1.5);
    std::vector<float> r (l.size(), 0.0f);   // hard-left source
    run (e, l, r);
    std::vector<float> m (l.size()), s (l.size());
    for (size_t i = 0; i < l.size(); ++i) { m[i] = 0.5f * (l[i] + r[i]); s[i] = 0.5f * (l[i] - r[i]); }
    return gainToDb (rms (s, l.size() / 2, l.size()) / std::max (1.0e-12, rms (m, l.size() / 2, l.size())));
}

static void testSignalStrength()
{
    const double strong = sideToMid (1.0), weak = sideToMid (0.2);
    CHECK (strong > -1.0, "full signal should keep a hard-left source in stereo (S/M %.1f dB)", strong);
    CHECK (weak < -20.0, "weak signal should blend to mono (S/M %.1f dB)", weak);

    double noise[2] {};
    const double st[2] = { 1.0, 0.3 };
    for (int k = 0; k < 2; ++k)
    {
        Engine e;
        auto v = clean();
        v[Strength] = (float) st[k];
        prep (e, v);
        std::vector<float> l ((size_t) fs, 0.0f), r = l;
        run (e, l, r);
        noise[k] = gainToDb (rms (l, l.size() / 4, l.size()));
    }
    CHECK (noise[1] - noise[0] > 20.0, "hiss should rise as the signal weakens (%.1f vs %.1f dB)", noise[1], noise[0]);
    CHECK (noise[0] < -70.0, "a full-strength signal should be quiet (%.1f dB)", noise[0]);

    // the Hiss knob on its own
    Engine e;
    auto v = clean();
    v[Hiss] = 1;
    prep (e, v);
    std::vector<float> l ((size_t) fs, 0.0f), r = l;
    run (e, l, r);
    const double h = gainToDb (rms (l, l.size() / 4, l.size()));
    CHECK (h > -60.0 && h < -25.0, "full Hiss should be audible but not loud (%.1f dB)", h);
}

static void testWeakMacro()
{
    Engine e;
    setAll (e, clean());
    e.setParam (Strength, 0.9f);
    double lastS = 2, lastD = -1;
    for (float w : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
    {
        e.setParam (WeakSignal, w);
        const auto eff = e.effective();
        CHECK (eff.strength < lastS && eff.drift > lastD, "Weak Signal should lower strength and raise drift monotonically");
        lastS = eff.strength; lastD = eff.drift;
    }
    CHECK (lastS < 0.1, "Weak Signal at 100%% should leave the signal barely tuned in (%.2f)", lastS);
}

static void testInterference()
{
    for (int type = 0; type < 3; ++type)
    {
        Engine e;
        auto v = clean();
        v[IntfType] = (float) type; v[IntfAmount] = 1; v[IntfRate] = 60;
        prep (e, v);
        std::vector<float> l ((size_t) (6 * fs), 0.0f), r = l;
        // a steady tone so the flutter type (which modulates the programme) has something to work on
        if (type == 1) { l = sine (400, -12, 6); r = l; }
        run (e, l, r);
        CHECK (finite (l), "interference type %d non-finite", type);
        // energy in 10 ms windows: bursts make some windows differ a lot from the quietest ones
        double lo = 1e9, hi = 0;
        const size_t win = (size_t) (0.01 * fs);
        for (size_t p = (size_t) fs / 2; p + win < l.size(); p += win)
        {
            const double x = rms (l, p, p + win);
            lo = std::min (lo, x); hi = std::max (hi, x);
        }
        CHECK (gainToDb (hi) - gainToDb (std::max (lo, 1.0e-9)) > 6.0, "type %d: no audible bursts (%.1f to %.1f dB)", type, gainToDb (lo), gainToDb (hi));
    }
    // amount 0: nothing happens even at the highest rate
    Engine e;
    auto v = clean();
    v[IntfAmount] = 0; v[IntfRate] = 60;
    prep (e, v);
    std::vector<float> l ((size_t) (3 * fs), 0.0f), r = l;
    run (e, l, r);
    CHECK (peak (l) < dbToGain (-70.0), "no interference expected at amount 0 (peak %g)", peak (l));
}

// mean absolute deviation of the zero-crossing intervals (samples): wow and flutter spread them out
static double crossingSpread (bool tape, float wow)
{
    Engine e;
    auto v = clean();
    v[CassetteOn] = tape ? 1.0f : 0.0f; v[Wow] = wow; v[TapeSat] = 0;
    prep (e, v);
    auto l = sine (1000, -12, 4), r = l;
    run (e, l, r);
    std::vector<double> xs;
    for (size_t i = (size_t) fs; i + 1 < l.size(); ++i)
        if (l[i] <= 0 && l[i + 1] > 0) xs.push_back ((double) i + l[i] / (l[i] - l[i + 1]));
    double mean = 0; for (size_t i = 1; i < xs.size(); ++i) mean += xs[i] - xs[i - 1];
    mean /= (double) (xs.size() - 1);
    double dev = 0; for (size_t i = 1; i < xs.size(); ++i) dev += std::fabs (xs[i] - xs[i - 1] - mean);
    return dev / (double) (xs.size() - 1);
}

static void testCassette()
{
    const double off = crossingSpread (false, 1), still = crossingSpread (true, 0), wobbly = crossingSpread (true, 1);
    CHECK (wobbly > 4 * std::max (off, still) && wobbly > 0.01, "wow should spread the period (off %.4f, wow 0 %.4f, wow 1 %.4f)", off, still, wobbly);
}

static void testDeterminism()
{
    auto v = presetValues (factoryPresets()[0]);
    v[IntfAmount] = 0.6f; v[CassetteOn] = 1;
    Engine e;
    prep (e, v);
    auto l1 = sine (220, -10, 1), r1 = l1, l2 = l1, r2 = l1;
    run (e, l1, r1);
    e.reset();
    run (e, l2, r2);
    double d = 0; for (size_t i = 0; i < l1.size(); ++i) d = std::max (d, (double) std::fabs (l1[i] - l2[i]));
    CHECK (d == 0.0, "reset should replay identically (max diff %g)", d);
}

static void testPresetsStable()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        fs = rate;
        for (const auto& p : factoryPresets())
        {
            Engine e;
            prep (e, presetValues (p));
            Rng rng (7);
            std::vector<float> l ((size_t) (2 * fs)), r (l.size());
            for (size_t i = 0; i < l.size(); ++i)
            {
                const double t = (double) i / fs;
                l[i] = (float) (0.5 * std::sin (2 * kPi * 110 * t) + 0.2 * rng.bi());
                r[i] = (float) (0.5 * std::sin (2 * kPi * 165 * t) + 0.2 * rng.bi());
            }
            run (e, l, r);
            CHECK (finite (l) && finite (r), "preset %s non-finite at %.0f Hz", p.name.c_str(), rate);
            CHECK (peak (l) < 3.0 && peak (r) < 3.0, "preset %s peak %.2f at %.0f Hz", p.name.c_str(), std::max (peak (l), peak (r)), rate);
            CHECK (rms (l, l.size() / 2, l.size()) > 1.0e-3, "preset %s is silent at %.0f Hz", p.name.c_str(), rate);
        }
    }
    fs = 48000;
}

static void testCpu()
{
    auto v = presetValues (factoryPresets()[0]);
    v[CassetteOn] = 1; v[IntfAmount] = 0.5f; v[Processing] = 1;
    Engine e;
    prep (e, v);
    const double seconds = 20;
    auto l = sine (100, -6, seconds), r = l;
    const auto t0 = std::chrono::steady_clock::now();
    run (e, l, r);
    const double el = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("CPU: %.1f s of stereo audio in %.3f s (%.0fx real time)\n", seconds, el, seconds / el);
    CHECK (el < seconds / 20.0, "too slow: %.3f s for %.0f s of audio", el, seconds);
}

int main()
{
    testTable();
    testLatencyAndDry();
    testCleanIsNearTransparent();
    testProcessingLoudness();
    testStereoCutoff();
    testSignalStrength();
    testWeakMacro();
    testInterference();
    testCassette();
    testDeterminism();
    testPresetsStable();
    testCpu();
    if (failures == 0) std::printf ("All engine tests passed.\n");
    else std::printf ("%d failure(s).\n", failures);
    return failures == 0 ? 0 : 1;
}
