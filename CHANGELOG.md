# Changelog

All notable changes to Mellonie are documented here. Versions follow semantic versioning.

## [0.3.1] - 2026-11-26

### Fixed
- Windows build: MSVC crashed with an internal compiler error (C1001) while generating code for the factory preset table under LTO. The preset table is now built with one call per preset instead of one large brace-initialised vector, and `FactoryPresets.cpp` is compiled without `/GL` on MSVC. (No Windows build of 0.1.0–0.3.0 had succeeded.)
- macOS CI: the Pickup Learn end-to-end test timed its phases with the wall clock and failed on the slow runner ("No audio is running"). `LearnController` has an optional `clock`; the test now uses the audio time.

## [0.3.0] - 2026-11-26

### Added
- Amp path parallel to the tape sound: three NAM slots in series (NeuralAmpModelerCore v0.6.0: A2 Full / A2 Lite with the A2 fast path, A1, LSTM, combined Full + Lite files) followed by a cabinet IR (zero-latency convolution, low/high cut). Empty or switched-off slots pass the signal through.
- MELLO / AMP blend knob (front panel and new AMP page); default 100 % Mello.
- "Effects work on": Master (default), Mello only or Amp only.
- The display shows the capture type (A2 Full, A2 Lite, A1 WaveNet …); a Full / Lite switch appears only for files that contain both networks.
- NAM models and the IR are embedded in the project state; internal resampling for project rates other than 48 kHz.
- `mellonie-render`: `--nam/--nam2/--nam3/--ir/--amp-mix/--lite`.
- Tests for A2 Full/Lite (combined and separate files), A1/LSTM, resampling, pass-through, alignment in both modes, IR, state round-trip, effects routing.

## [0.2.0] - 2026-11-26

### Added
- Vintage effects rack (new EFFECTS page): Tube Drive (warm, asymmetric, anti-aliased), Console EQ (low boost/attenuation, high, air), Opto Compressor, Phaser (4/6 stages), Opto Tremolo (free or tempo-synced), Rotary speaker (horn + drum, Doppler, speed ramps), Tape Echo (three heads, tempo sync, runaway feedback with tape saturation, wobble, ping-pong).
- Spring reverb as a third reverb type.
- 11 new factory presets in the category "Vintage FX" (46 in total).
- Unit tests for the effects (tube harmonics, echo timing, heads, ping-pong, modulation effects, latency with all effects on).

## [0.1.0] - 2026-11-26

First release.

### Added
- Guitar-to-tape-replay-keyboard engine without MIDI conversion or pitch detection (onset / swell / mute detection only).
- Low-Latency mode (0 samples: time-domain direct path + spectral sustain fill-in) and High-Quality mode (full STFT engine, latency reported to the host).
- 14 sounds (Flute, Violins, 3 Violins, Cello, Mixed / Male / Female / Boys Choir, Trombone, French Horn, Trumpet, Oboe, Clarinet, Alto Sax) as data-driven JSON profiles; 7 factory banks + Custom bank; Station blending.
- Sustain modes (Natural / Sustain), Decay, Hold (freeze), release on string mute, legato refresh on new chords.
- Octave layers (−1 oct, +1 oct, +5th), ensemble (1–8 voices), noise layer (breath, rosin, air, buzz, chiff), dynamic brightness, partial focus.
- Tape machine: tape polyphony bands with per-band wow/flutter/offset, scrape flutter, drift, Speed/Pitch, saturation, head bump, compression, bandwidth, pressure pad, Age/Wear (dropouts), hiss, mains hum, motor noise, key clunk.
- Vintage room/plate reverb, stereo width, dry/wet.
- Pickup Learn (noise floor, hum detection, pickup curve, suggested input gain) with a profile library and 4 built-in profiles.
- Timbre Capture: user sounds from WAV/AIFF/FLAC files, saved to a library and embedded in projects.
- Vintage GUI (walnut cheeks, Bakelite knobs, backlit tape window, VU meter, key lamp, animated keys), service hatch, test-equipment style Learn and Timbre Lab panels, preset browser, tooltips, 75–200 % scaling.
- 35 factory presets, user presets.
- Unit tests, offline render harness with loudness matching, GitHub Actions (macOS universal VST3/AU/Standalone, Windows VST3/Standalone, pluginval, auval, releases on tags).
