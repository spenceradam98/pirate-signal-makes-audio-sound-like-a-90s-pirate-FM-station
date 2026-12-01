# Pirate Signal: design

## Signal path
The chain follows a real pirate broadcast from the studio to a cassette in someone's bedroom.

1. **Station processing.** A three-band limiter (complementary one-pole splits at 200 Hz and 3 kHz, so
   the bands always sum back to the input exactly). Processing raises the drive (up to +15 dB) and
   lowers the threshold (to -12 dB), and shortens the release times (320/130/70 ms scaled by 1.4 down
   to 0.6), which is the pumping, breathing loudness of 90s FM. A small low and high tilt adds the
   bright, heavy "radio" balance.
2. **Pre-emphasis and composite clipper.** The limited signal is pre-emphasised (50 us or 75 us shelf,
   bounded near 20 kHz) and soft-clipped at 100% modulation (knee clip with first-order ADAA). The
   highs are boosted before the clipper, so they clip first: the dull, crunchy cymbals of hot FM.
3. **15 kHz stereo cutoff.** An 8th-order Butterworth low-pass at 15 kHz (the stereo encoder's pilot
   protection filter).
4. **Interference.** Poisson bursts at Rate per minute, each with its own length and strength:
   Buzz (gated pulse buzz, the "dit-dit" of a nearby transmitter or phone), Flutter (deep fast AM with
   noise spikes, aircraft and multipath) and Crosstalk (an adjacent station: band-limited babble with a
   syllable envelope plus a sweeping heterodyne whistle).
5. **Receiver.** Signal strength drives everything a weak FM signal does: hiss rises (white noise
   high-passed at 2 kHz before de-emphasis, so it lands where FM hiss lives; about 12 dB worse in the
   stereo difference channel), the stereo decoder blends to mono below about 75% strength, the
   high-blend filter closes from 15 kHz down to about 2.7 kHz, and slow fading and fast multipath
   "picket fence" flutter appear. Tuning drift is a slow random mistuning: the detector runs
   off-centre, adding an even-order bend and soft compression, more noise, and a faint whistle.
   Then the de-emphasis, the exact inverse of the pre-emphasis, so an unclipped signal comes out flat.
6. **Cassette (optional).** Wow (0.55 Hz plus random drift) and flutter (7.1 Hz and 12.7 Hz) on a
   cubic-interpolated delay line, biased tanh saturation (ADAA), head bump near 70 Hz, HF loss and a
   little tape hiss. The delay line always runs at a 4 ms base delay, so latency is constant; the dry
   signal is delayed to match.

## Weak Signal macro
One knob for intros and breakdowns. At 100% it scales Signal Strength down by 92% and pushes Tuning
Drift, Hiss, Interference amount and Burst Rate up towards their maximums, so the whole chain moves
together from clean to barely tuned in.

## Differences from other plugins
- wax-press and platterbox model vinyl (RIAA, groove, surface noise); nothing here is vinyl.
- tapehead-echo is a tape echo; the cassette here is a recording medium with no repeats.
- iron-bus is a transparent bus finisher; Pirate Signal's limiter is a deliberate broadcast effect.

## Tests
`tests/EngineTests.cpp` checks the parameter table and presets, the constant latency and bit-exact
dry path, near-transparency with everything clean (within 0.5 dB at 100 Hz, 1 kHz, 5 kHz), that full
processing is at least 5 dB louder on dynamic material while staying near full modulation, the 15 kHz
cutoff (17.5 kHz at least 25 dB down), stereo collapse and hiss rising with weaker signal, the Weak
Signal macro being monotonic, audible bursts for every interference type (and none at Amount 0),
cassette wow spreading the period of a tone, deterministic replay after reset, every preset stable at
44.1, 48 and 96 kHz, and CPU headroom (at least 20x real time).
