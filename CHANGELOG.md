# Changelog

All notable changes to Mellonie are documented here. Versions follow semantic versioning.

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
