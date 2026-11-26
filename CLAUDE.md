# CLAUDE.md — Mellonie

Guidance for Claude sessions working in this repo. **Keep this file up to date** after every milestone, bug fix or design decision — the user continues development across many sessions and relies on it.

## What Mellonie is
A VST3 / AU / Standalone **audio effect** that turns a **clean electric guitar** into a vintage tape-replay keyboard (flutes, strings, choirs, brass, reeds) by **transforming the guitar audio**.

**Hard rules**
- **No MIDI conversion, no pitch detection, no note tracking** of the live guitar. Allowed: onset / swell / mute (level) detection — *that* something was played, never *what*. Pitch estimation is allowed only in Timbre Capture (offline, on reference files).
- Polyphonic (chords, arpeggios, ringing strings).
- **Playability first**: defaults favour latency, response and feel; authentic "flaws" are options.
- **No samples** shipped; sounds are parametric profiles. **No 8-second tape limit** (deliberately not implemented).
- **Naming**: the trademark of the original instrument must not appear anywhere (code, GUI, presets, docs). README may only say "inspired by classic 1960s/70s tape-replay keyboards". No song or band names in preset names. (The tests check names via a constructed string.)

## User context
- Andreas (GitHub `anschae`), guitarist (mostly 7-string, also 8-string; low B ≈ 61.7 Hz, low F# ≈ 46 Hz). Clean DI.
- DAWs: **Cubase** (main, VST3), **Logic Pro** (AU). Standalone for practising.
- Gets builds from GitHub Actions artifacts — does not build locally. **CI must stay green on `main`.**
- Sister projects (same toolchain/conventions): `anschae/synthia`, `anschae/irene`, `anschae/prog-delay`, `anschae/schimmer`.

## Identity
Product `Mellonie` · Manufacturer `anschae` · Manufacturer code `Ansc` (shared with Synthia / IRene / Prog Delay, taken from `anschae/synthia/CMakeLists.txt`) · Plugin code `Mlni` · Bundle id `com.anschae.mellonie` · AU type `aufx`.

## Build & CI
- JUCE **8.0.15** (pinned, same as Synthia), Catch2 v3.16.1, **NeuralAmpModelerCore v0.6.0** (MIT, fetched without submodules, compiled as OBJECT library `MLNamCore` — NAM registers its architectures with static initialisers, a STATIC library drops them: "No config parser registered"), **Eigen 3.4.0** (gitlab archive; locally `-DFETCHCONTENT_SOURCE_DIR_EIGEN=/usr/include/eigen3` from `libeigen3-dev`, gitlab is blocked in the cloud sandbox), CMake ≥ 3.24, C++20. Defines `NAM_SAMPLE_FLOAT`, `NAM_ENABLE_A2_FAST`. Third-party list: THIRD_PARTY.md.
- Targets: `Mellonie` (VST3, AU on macOS, Standalone), `MellonieRender` (`mellonie-render` CLI), `MellonieTests` (Catch2), `MellonieSnapshot` (GUI → PNG, `ML_BUILD_TOOLS=ON`).
- Local build (Linux/macOS):
  ```sh
  cmake -S . -B build-dev -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DML_BUILD_TOOLS=ON \
        -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE -DFETCHCONTENT_SOURCE_DIR_CATCH2=/path/to/Catch2 \
        -DFETCHCONTENT_SOURCE_DIR_NAMCORE=/path/to/NeuralAmpModelerCore -DFETCHCONTENT_SOURCE_DIR_EIGEN=/usr/include/eigen3
  cmake --build build-dev --parallel
  ./build-dev/MellonieTests_artefacts/RelWithDebInfo/MellonieTests
  xvfb-run -a build-dev/MellonieSnapshot_artefacts/RelWithDebInfo/MellonieSnapshot /tmp/snap   # front/service/learn/timbre.png
  ```
  Release uses LTO (slow link). Linux deps: `libasound2-dev libx11-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libfreetype-dev libfontconfig1-dev libgl1-mesa-dev xvfb`.
- `.github/workflows/build.yml` (mirrors Synthia): jobs **linux** (tests, render harness with loudness check, pluginval 10 under xvfb), **macos** (universal arm64+x86_64, min 11, tests, ad-hoc codesign, pluginval 10, `auval -strict -v aufx Mlni Ansc`), **windows** (x64, static MSVC runtime check, tests, pluginval 10), **package** (checks zips; on `v*` tags creates/updates the GitHub Release). Artifacts: `Mellonie-macOS.zip`, `Mellonie-Windows.zip` (incl. `mellonie-render`).
- pluginval strictness 10 passes locally on Linux (in-process, xvfb).

## Signal flow
```
input (mono; stereo summed or L/R) -> gain
 -> InputStage: 24 dB/oct HPF (35 Hz) -> hum notches (f, 2f, 3f, 4f; Auto = learned 50/60 Hz) -> gentle expander (threshold = noise floor + 9 dB)
 -> Analysis (5 bands 110/300/780/1900/4800 Hz): onsets (fast-vs-slow env rise AND >x dB within 6 ms),
    swells (slow rise, no transient), mutes (fast drop > 9..24 dB within 60 ms, confirmed after 20 ms; broadband choke rule)
 -> [LL] PickupComp: 10 min-phase peaking biquads fitted to the compensation curve
 -> transient suppressor (fast/slow envelope ratio)
 -> [LL] time-domain octave layers (2-tap grain shifters, 50/28/34 ms windows)
 -> SpectralCore (shared STFT, Hann, hop N/4, N = 2048 @ 44.1/48k, x2 / x4 at higher SR):
      [HQ] exact compensation per bin; denoise (learned floor or min tracking);
      SuperFlux-style per-band flux (energy fraction + band growth > 3 dB) confirms onsets;
      HELD spectrum: follows rising energy (20 ms), decays (Decay = -20 dB time; Natural = 0.6 s; Hold = no decay, only grows),
      per band: legato refresh on onsets (2 x legato + 30 ms), release on mute (Release x sound releaseMul)
      fill = max(0, held - current) with phase continuation (synced to analysis phase while the bin is live)
      per active track: LL = fill only, HQ = current + fill; spectral octave layers (bin remap + PV phases);
      partial focus (peak sharpening); target envelope table -> iFFT -> OLA ring per track
 -> Track A/B/C (only tracks with station weight > 0):
      LL: direct = EnvelopeShape cascade(input + octave layers); tone = direct + spectral fill
      HQ: tone = spectral output
      -> dynamic brightness (level -> SVF LP + gentle drive) -> noise layer (noise x signal = sidebands around partials;
         coloured breath / rosin / air / buzz; onset chiff) -> attack swell (onset dip + rise over attack) -> Ensemble (1-8 voices, stereo)
      x equal-power station weight x levelTrim x wet make-up (+7 dB)
 -> TapeMachine: LR4 bands (1-4) with per-band wow/flutter/scrape/drift + static offset (ramping delay, reflected at 0/6 ms),
    onset in a band re-randomises that band -> speed/pitch (grain shifter) -> head bump -> ADAA tanh saturation
    -> compression -> bandwidth (4th-order LP) + pressure pad (onset LP sweep) -> age (level wobble, dropouts) -> hiss/hum/motor/clunk
 -> AmpPath (parallel, from the conditioned input): amp in -> [resample to 48 kHz if needed] NAM 1 -> 2 -> 3 (empty/off = pass)
    -> [resample back] -> IR (juce Convolution NonUniform 256, mono, normalised) -> low/high cut -> amp out; HQ: delayed to match N
 -> buses: Mello (tape out) and Amp, blended linearly by ampMix; fxRoute decides which bus gets the effects (0 master, 1 Mello, 2 amp)
 -> Effects (dsp/Effects.h, each with on/off crossfade; Engine::applyEffects incl. reverb): TubeDrive (biased ADAA tanh, sag, level comp) -> ConsoleEq
    (low boost/atten shelves, 6 kHz, 16 kHz air) -> OptoComp (3:1 soft knee, two-stage release) -> Phaser (4/6 first-order
    allpasses + feedback, 50/50) -> Tremolo (opto lag) -> Rotary (drive, 800 Hz split, horn/drum Doppler + AM, 2 mics, speed ramps)
    -> TapeEcho (3 heads 1x/2x/3x, speed inertia = glide, wow/flutter, tone + tanh in the feedback, ping-pong = cross-fed L/R lines)
 -> Reverb (8-line FDN room/plate, or 2 dispersive springs) -> width (M/S) -> dry/wet (dry delayed by latency) -> volume -> bypass crossfade
```
HQ: events for everything after the STFT are delayed by N (event queue), dry and bypass paths are delayed by N; latency = N is reported via an APVTS listener on `mode` + AsyncUpdater (never a permanent processor timer — see Synthia's pluginval crash). Mode switches fade out (15 ms), reset, fade in.

## File layout
```
scripts/gen_params.py        parameter table generator -> src/params/ParamList.h (X-macro). APPEND ONLY.
scripts/gen_pickups.py       generic pickup profiles -> resources/pickups/*.json
resources/sounds/*.json      the 14 factory sound profiles (BinaryData). levelTrim is set by the calibration (see below).
resources/pickups/*.json     built-in pickup profiles; resources/fonts/*.ttf + OFL licences
src/params/Params.*          ParamSpec, pid::, choice lists (append-only), formatting/parsing, APVTS layout
src/dsp/Common.h             helpers (DelayLine, Svf, OnePole, Fader, Rng, sinCycle ...)   Biquad.h  RBJ biquads + magnitude
src/dsp/ParamState.h         audio-thread parameter smoothing (per 32-sample chunk, normalised domain)
src/dsp/AmpPath.*            NAM slots (lock-free model hand-over: pending -> active -> retired, deleted on the message thread), Lagrange stream resampler, IR
src/dsp/InputStage.h  Analysis.h  PickupComp.h  SpectralCore.h  EnvelopeShape.h  Shifters.h  Ensemble.h  Track.h  Tape.h  Effects.h  Reverb.h
src/dsp/SeqLock.h            message thread -> audio thread hand-over of SoundData / PickupProfile (no locks, no allocation)
src/dsp/Engine.*             the complete signal flow (chunks <= 32 samples), event delay, meters, learn time-domain part
src/model/SoundData.h        trivially copyable sound profile   SoundProfile.*  JSON, factory list, bank table, user library
src/model/PickupProfile.*    pickup profile + JSON + library    LearnController.*  Pickup Learn state machine (message thread)
src/model/PresetManager.*    user presets (*.mellonie XML in Documents/Mellonie/Presets)   FactoryPresets.*  35 presets as diffs
src/model/TestSignals.h      Karplus-Strong test guitar (render harness + tests)
src/capture/TimbreCapture.*  offline analysis (YIN, cepstral true envelope, HNR, vibrato, attack/release, beating) + envelope fit
src/ui/Theme.h LookAndFeel.* Widgets.* (Knob, ToggleSwitch, ParamCombo, Lamp, VuMeter, LevelMeter, TapeWindow, KeysRow, Scope, NameEntry)
src/ui/Panels.*              FrontPanel, AmpPage (NAM 1-3 + IR units), EffectsPage (rack of vintage units), ServiceHatch, PickupLearnPanel, TimbreLabPanel
src/PluginProcessor.*        APVTS, engine, state (custom bank + pickup), latency      src/PluginEditor.*  MainView 1180x700, scaled 75-200 %
tools/Render.cpp             mellonie-render      tools/Snapshot.cpp  editor -> PNG
tests/                       CoreTests (params, STFT identity, latency, robustness, state, JSON, onsets/mute, sustain, presets),
                             LearnCaptureTests (Pickup Learn end-to-end, Timbre Capture on a synthetic instrument),
                             AmpTests (A2 Full/Lite combined + separate files, A1, LSTM, resampling, pass-through + alignment, IR, state, routing),
                             EffectsTests (tube harmonics, echo timing/heads/ping-pong, spring/modulation effects, LL latency with all FX)
```

## Sound profile schema (`"schema": 1`, same for factory and user sounds)
```json
{ "schema": 1, "id": "flute", "name": "Flute", "family": "Woodwind", "user": false,
  "envelope": { "tilt": -10, "lowCut": 170, "hfCap": 6500,
                "formants": [ { "f": 750, "g": 5, "q": 0.8 } ],      // up to 8 peaking resonances (Hz, dB, Q)
                "curveHz": [..], "curveDb": [..] },                   // optional: captured curve (display only)
  "sharpen": 0.75, "dynBright": 0.2, "drive": 0.0,                    // 0..1
  "noise": { "type": "breath|rosin|air|buzz", "partial": 0.16, "partialBw": 260, "colour": 0.07,
             "colourHz": 2200, "colourQ": 0.6, "chiff": 0.45, "chiffHz": 2800 },
  "attackMs": 30, "releaseMul": 1.0,
  "ensemble": { "voices": 1, "detune": 3, "vibRate": 5.0, "vibDepth": 7, "vibRandom": 0.3, "vibDelay": 220 },
  "octave": { "down": 0, "up": 0, "fifth": 0 },                       // intrinsic, added to the knobs
  "tape": { "hfMul": 1.0, "wowMul": 1.0 },
  "levelTrim": 1.8 }                                                  // dB, from the calibration
```
The envelope is the desired **output** envelope; the engine subtracts the reference tilt the compensated guitar has (`kRefTiltDbPerOct` = −3 dB/oct above 200 Hz). `EnvelopeShape` builds the cascade (4 high shelves for the tilt, HP low cut, 4th-order LP HF cap, resonances) and normalises it (power average 100 Hz–8 kHz of a reference-tilted spectrum). Pickup profile JSON: `schema, name, freqs[55] (30 Hz–16 kHz, 1/6 oct), curveDb, noisePsdDb (one-sided PSD dB re 1/Hz), noiseRmsDb, humHz, peakDb, rmsDb`.

## Design decisions
- 2026-11-26: Manufacturer code `Ansc` reused from Synthia (repo was readable); plugin code `Mlni`.
- Parameters (124 since v0.3.0) are all automatable; IDs permanent from v0.1.0. Sound-specific values are **relative** knobs (`%`/`x` of the sound: attack, partial focus, dynamic brightness, breath, chiff, ensemble detune / vibrato), so blending two tracks keeps each sound's character. Decay/Release/Legato are absolute (shared held spectrum); Release is scaled by the weighted `releaseMul` of the active tracks.
- Custom bank sounds and the pickup profile are **state, not parameters** (complete JSON embedded in the project state; presets carry the custom bank but not the pickup profile).
- Bank choice: 7 factory banks + "Custom" at index 7 (`kCustomBank`). New factory banks must be appended **after** Custom (choice lists are stored by index).
- Low-Latency mode reports 0 latency. The spectral fill-in lags by N but only adds decayed energy; the tape band delays (1–7 ms) and the ensemble voice 0 (1 ms) are not reported, like a real tape path.
- Decay = time to fade by **20 dB** (−30 dB felt too fast to be useful against a ringing guitar); top of the range = infinite. Natural mode = 0.6 s.
- Hold = held spectrum only grows (no decay, no release, no refresh): play on top of a frozen chord.
- Onset detection: a short-STFT spectral flux in the time-domain detector produced false onsets from beating of ringing strings; removed. Envelope rise + 6 ms rise rate catches every pick in the top band (pick noise); the main STFT's SuperFlux (energy fraction + band growth) adds per-band refreshes for the sustain engine.
- Pickup compensation: `comp = amount × (ref − curve)`, limited to +12/−15 dB, no boost in the top octave or below 45 Hz. Without a profile: adaptive (8 s long-term spectrum, blended 70/30 with the Generic curve, refit every 0.5 s).
- Learn: the gate and hum notches are bypassed while learning; hum = strongest of 4 harmonics ≥ 15 dB above two neighbour references; frames < noise + 15 dB are excluded from the strum average.
- Noise layer "around the partials" = signal × low-passed noise (sidebands of width `partialBw` around every partial) — no pitch needed.
- Octave layers: LL = time-domain grain shifters (inherent lag ~half the window, layered under the direct sound); HQ/fill = spectral bin remapping (formant-preserving by construction because the target envelope is applied after shifting).
- Loudness: `mellonie-render --suite --calibrate resources/sounds` rewrites `levelTrim` (run 2–3 times; nonlinear tape stages). Current state: all 14 sounds within ±0.1 dB (LL, chords), HQ within ~1.5 dB of LL. Wet make-up +7 dB puts Mellonie near the dry guitar level.
- GUI: everything vector-drawn; procedural walnut texture (cached images); fonts Lobster / Bebas Neue / Cutive Mono (OFL). Design size 1180×700, scale 75–200 % stored in the session (`uiScale`), key animation flag `showKeys`.
- v0.2.0 effects (Andreas' choice): tube drive, console EQ, opto comp, phaser, tremolo, rotary, tape echo with ping-pong, spring reverb. All vintage-style, zero latency, off by default (so the loudness calibration is unaffected). Order fixed (see signal flow). The processor passes the host BPM to the engine (`setTempo`, fallback 120); synced echo time is clamped to 1000 ms (head 1). The echo keeps ringing when switched off (only the send is faded). Rotary speed is a 2-entry choice so it can be a footswitch.
- v0.3.0 amp path (Andreas): NAM 1 -> 2 -> 3 -> IR **in series**, empty slots pass through; must play **A2 Full and A2 Lite** (separate files and combined "SlimmableContainer" files). The display shows the capture type (A2 Full / A2 Lite / A1 … detected from the JSON: A2 = dilations 1,3,7,17,41,101,239…, 8 ch Full, 3 ch Lite). The Full/Lite switch (`namSizeN`) is only shown for combined files; `SetSlimmableSize` is called on the message thread (thread-safe, not RT-safe), via the processor's AsyncUpdater.
  Blend `ampMix`: linear, 0 = 100 % Mello (default) ... 1 = 100 % amp (assumed; Andreas wrote "0/50" for the right end, read as 0 Mello / 100 amp). Effects routing `fxRoute`: Master (default), Mello only, Amp only.
  NAM output normalised to -26 dB loudness (NAM plugin uses -18) so the amp sits at the tape sound's level. NAM chain runs at 48 kHz; other host rates use a Lagrange stream resampler (~10-20 samples, not reported in LL; HQ compensates). Models + IR are embedded in the state (JSON text / base64 file), the file path is preferred if it still exists.
  CPU (cloud Xeon, 48 kHz): Mello + A2 Full ≈ 12 % of a core, + A2 Lite ≈ 6 %, three A2 Full in series ≈ 40 %.
- No modal loops (plugin builds): name entry is an inline bar, menus use `showMenuAsync`, file chooser `launchAsync`.

## Rules
- **MSVC crash on big aggregate tables**: one large brace-initialised `std::vector<FactoryPreset>` crashed the MSVC of the runner (VS 18; C1001 under LTCG, access violation without). Presets are added with one `add (p, ...)` call each in `makePresets()`, and `FactoryPresets.cpp` is compiled with `/GL-`. Keep that pattern for new presets and other big static tables.
- **Tests must not depend on wall-clock speed** (the macOS runner is slow). `LearnController::clock` lets tests drive the phases with audio time.
- Real-time safety: no allocation, locks, I/O or logging on the audio thread; preallocate in `prepare`; `ScopedNoDenormals`; smooth all parameters; any block size; 44.1–192 kHz.
- Parameter IDs and choice-list orders are permanent. Bump `kStateVersion` + add a migration in `MellonieProcessor::migrate` when the state layout changes.
- Never run a permanent `juce::Timer` in the processor (Learn's timer runs only while learning).
- After changing anything that affects levels: re-run the calibration and the preset level check (`mellonie-render --presets`).
- Non-ASCII UI strings: `juce::CharPointer_UTF8 ("\x..")`.

## Status
- [x] 1 Skeleton, CMake, CI, params framework
- [x] 2 Input stage, analysis (onsets / swells / mutes), state
- [x] 3 Tape machine, ensemble, output (reverb, width, dry/wet)
- [x] 4 Low-latency tone engine (direct path + spectral sustain fill-in), sustain modes, Hold
- [x] 5 HQ STFT engine, octave layers, latency reporting & mode switching
- [x] 6 Sound profile system, 14 sounds, 7 banks + Custom, station blending
- [x] 7 Pickup Learn
- [x] 8 Timbre Capture
- [x] 9 Vintage GUI (front, service hatch, Learn, Timbre Lab, preset browser), 35 factory presets
- [x] 10 Tuning pass (loudness), docs — **v0.1.0**
- [x] v0.2.0: vintage effects rack + spring reverb + 11 presets (46 total)
- [x] v0.3.0: amp path (3 NAM slots in series + IR), Mello/Amp blend, effects routing

**Measured** (cloud Xeon 2.1 GHz, RelWithDebInfo, 48 kHz, block 128): LL one track ≈ 3.7 % of one core, two blended tracks incl. a 6-voice ensemble ≈ 6 %; HQ one track ≈ 3.6 %. Apple Silicon is 2–3× faster per core.

## Known limitations / TODO
- **Nobody has played it yet.** All tuning was done on a synthetic Karplus-Strong guitar. Next: Andreas plays real DIs through it (`mellonie-render my_di.wav factory:"…" out.wav`), then tune by ear: onset/mute thresholds (`Analysis.h`), noise-layer levels, formant tables in `resources/sounds/*.json`, attack swell, sustain defaults.
- Partial focus (peak sharpening) is not possible in the LL direct path (only in the fill-in and in HQ).
- Mute detection is per band with a broadband rule; very soft mutes or slow fades are not detected (by design — they look like natural decay).
- Spectral octave layers on the fill use the dominant-component frequency per bin (can sound phasey on dense chords); the LL time-domain shifters warble slightly (grain shifter).
- Changing Tape Polyphony while playing reconfigures the crossovers instantly (possible click).
- Effects are tuned on synthetic signals only (same caveat as above): check tube drive amounts, rotary balance, echo levels by ear.
- Ideas: per-band ("per-key") attack swell, MIDI-learn inside the plugin for Hold, preset tags/favourites, waveform-based "tape end" option, more sounds (Organ, Vibes), A/B compare.
