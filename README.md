# Pirate Signal

The sound of a 90s tape-recorded pirate FM station (VST3, AU on macOS, Standalone). Put it on a
finished mix, a break or a pad, and it comes back off-air: pumped by the station's limiter, cut at
15 kHz, drifting, hissing and collapsing to mono as the signal weakens, with bursts of interference,
and optionally recorded onto a worn cassette. The **Weak Signal** macro takes it from clean to barely
tuned in for intros and breakdowns. See [docs/DESIGN.md](docs/DESIGN.md).

![Pirate Signal](docs/screenshots/0_Hi-FiSilver.png)

![Themes](docs/screenshots/themes.png)

## Controls

| Section | Controls |
|---|---|
| Station | Input, Processing (multiband broadcast limiter drive), Emphasis (50 us or 75 us); processing VU |
| Air | Signal Strength, Tuning Drift, Stereo / Mono, Hiss; tuner window with drifting dial, strength bars, STEREO and NOISE lamps |
| Interference | Type (Buzz, Flutter, Crosstalk), Amount, Burst Rate (1 to 60 per minute) |
| Cassette | On, Wow & Flutter, Tape Saturation |
| Master | Weak Signal macro, Mix, Output |
| Header | Presets (23 factory in 5 banks, plus user presets), Theme (6) |

Latency is a constant 4 ms (the cassette transport's delay line), reported to the DAW, so switching
the cassette never shifts timing. Double-click any knob to reset it.

**Not the same as:** wax-press and platterbox (vinyl), tapehead-echo (tape echo), iron-bus (bus glue).

## Installers (Mac and Windows)

Every push to GitHub builds both installers in GitHub Actions (`.github/workflows/build.yml`) after the
engine tests pass; pushes to `main` publish them on a Release.

| File | Who it's for | What it installs |
|---|---|---|
| `PirateSignal-<ver>-macOS.pkg` | macOS 11+, Intel and Apple Silicon | VST3, AU, Standalone app |
| `PirateSignal-<ver>-Windows-Setup.exe` | Windows 10/11, 64-bit | VST3 into `C:\Program Files\Common Files\VST3`, Standalone app |

The builds aren't code-signed yet: on Mac right-click the .pkg and choose **Open**; on Windows click
**More info > Run anyway**.

## Build

```
cmake -B build -DCMAKE_BUILD_TYPE=Release            # fetches JUCE 8.0.4
# or: cmake -B build -DJUCE_DIR=/path/to/JUCE
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure  # engine tests
```

Scalar C++ only (no AVX2 or `-march`), macOS 11+ universal, static MSVC runtime. Plugin codes:
manufacturer `Prsg`, plugin `Psg1`. `-DPIRATESIGNAL_BUILD_SNAPSHOTS=ON` builds the screenshot tool
(run under `xvfb-run` on headless Linux).

## Layout

```
Source/engine   plain C++17, no JUCE: station, interference, receiver, cassette, parameter table, presets
Source/plugin   JUCE processor (parameters built from the engine's table), editor and themes
tests/          engine tests (run by ctest and in CI)
tools/          screenshot renderer
```
