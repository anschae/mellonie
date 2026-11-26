# Mellonie

**Mellonie** is a VST3 / AU / Standalone audio plugin that makes a **clean electric guitar** sound like a vintage tape-replay keyboard: flutes, string sections, choirs, brass and reeds — *inspired by classic 1960s/70s tape-replay keyboards*.

It does this by **transforming the actual guitar audio**. There is no MIDI conversion, no pitch detection and no note tracking: Mellonie only detects *that* you played (onsets, swells, mutes), never *what*. That is why it is fully polyphonic — chords, arpeggios and ringing strings all work — and why it can run with **zero latency**.

- 14 sounds: Flute, Violins, 3 Violins, Cello, Mixed / Male / Female / Boys Choir, Trombone, French Horn, Trumpet, Oboe, Clarinet, Alto Sax
- 7 tape banks with three tracks each (A / B / C) plus a **Custom bank**, blended with the **Station** knob
- **Sustain** like holding a key, **Hold** (freeze) for a footswitch, and **muting the strings releases the sound** like letting go of a key
- Tape machine with per-"key" wobble (tape polyphony bands), saturation, head bump, hiss, hum, motor noise, key clunk, Speed/Pitch, Age/Wear
- Ensemble (1–8 voices), octave layers (−1 oct, +1 oct, +5th)
- **Amp path** parallel to the tape sound: three NAM slots in series (A1, **A2 Full / A2 Lite**, LSTM …) → cabinet IR, blended with the **Mello / Amp** knob
- **Vintage effects rack**: warm tube drive, console EQ, opto compressor, phaser, opto tremolo, rotary speaker, three-head tape echo (with ping-pong and tempo sync), room / plate / spring reverb
- **Pickup Learn**: measures your guitar + pickup once and removes its colouration
- **Timbre Capture** (Timbre Lab): build your own tape sounds from recordings you own
- Low-Latency mode (0 samples) for playing, High-Quality mode (full spectral engine, latency reported to the host) for mixing
- 46 factory presets, user presets, resizable vintage GUI (75–200 %)

No samples are included — every sound is a small parametric spectral profile.

---

## Download & installation

Builds are produced automatically by GitHub Actions:

- **Releases** (tags `v*`): [github.com/anschae/mellonie/releases](https://github.com/anschae/mellonie/releases)
- **Latest build** of `main`: open the **Actions** tab → the latest green *Build* run → *Artifacts* → `Mellonie-macOS` / `Mellonie-Windows`.

The builds are **not signed / notarised**.

### macOS (Cubase, Logic Pro, Standalone)

1. Unzip `Mellonie-macOS.zip`.
2. Copy the plugins:
   - `Mellonie.vst3` → `~/Library/Audio/Plug-Ins/VST3/` (Cubase)
   - `Mellonie.component` → `~/Library/Audio/Plug-Ins/Components/` (Logic Pro)
   - `Mellonie.app` → `/Applications` (Standalone, for practising)
3. Remove the quarantine flag (otherwise macOS refuses to load unsigned plugins):
   ```sh
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Mellonie.vst3
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/Mellonie.component
   xattr -dr com.apple.quarantine /Applications/Mellonie.app
   ```
4. Cubase: *Studio → VST Plug-in Manager → Rescan*. Logic: it appears under *Audio Units → anschae → Mellonie* (if not: restart Logic, or run `auval -a` in Terminal once).

The binaries are universal (Apple Silicon + Intel), macOS 11 or newer.

### Windows (Cubase, Standalone)

1. Unzip `Mellonie-Windows.zip`.
2. Copy `Mellonie.vst3` to `C:\Program Files\Common Files\VST3\`.
3. `Mellonie.exe` is the standalone app (no installation needed). If SmartScreen warns, choose *More info → Run anyway*.

---

## Quick start

1. Put Mellonie on a **mono** track with your **clean guitar DI** (no amp, no distortion before it). Stereo tracks work too (Service hatch → *Input Channels*).
2. Open **PICKUP LEARN** and press **START LEARN**: first 2 s of silence (hands off the strings, volume up), then ~10 s of strumming (open strings ringing, chords up the neck, some high notes). Name the profile and press **SAVE & APPLY**. Press **USE SUGGESTED GAIN** if the input meter is too low or too high.
3. Back on the front panel: choose a **BANK**, turn **STATION** to pick track A, B or C (or blend between them), and play.
4. Mute the strings to stop a note. Map a footswitch to **HOLD** for pads.

### Playing tips

- **Neck pickup**, fingers or thumb, tone control rolled off a little: the softer the attack, the more keyboard-like.
- Play **volume swells** (volume knob or pedal) — Mellonie detects them as soft onsets without a pick attack.
- **Mute the strings** (palm or fretting-hand choke) to release sustained notes, like letting go of a key. Without muting, notes sustain and fade over the *Decay* time.
- New chords replace old ones automatically (per frequency band, with a short legato crossfade), so changes stay clean.
- Map a **footswitch** to *Hold* via your host: Cubase *Quick Controls* / MIDI learn, Logic *Smart Controls* / *Learn*. Hold = infinite freeze; play on top of it.
- Watch the amber **KEY** lamp: it flashes on every detected onset. If it flashes too often or too rarely, adjust *Onset Sensitivity* in the Service hatch.
- Run **Pickup Learn** once per guitar / pickup position and save each profile — you can load them in any project.

---

## Front panel

| Control | What it does |
|---|---|
| **Bank** | Tape bank (three sounds). Position C = the Custom bank. |
| **Station** | Moves the heads across tracks A → A/B → B → B/C → C (equal-power blend). |
| **Volume** | Output level. |
| **Speed / Pitch** | ±100 cents, shifts pitch and formants together like a tape speed control. |
| **Tone** | Tape bandwidth (high-frequency roll-off). |
| **Attack** | Attack time relative to the sound (×1 = the sound's own 15–35 ms). |
| **Sustain** switch | *Natural* follows the guitar, *Sustain* holds the spectrum and fades over *Decay*. |
| **Decay** | Time until a held sound has faded by 20 dB (fully right = infinite). |
| **Hold** | Infinite freeze while on (automatable; map a footswitch). |
| **Ensemble** | Multi-voice detune / vibrato / stereo spread ("3 Violins", "8-voice choir"…). |
| **Age / Wear** | Worn tapes: more flutter, duller highs, level wobble, dropouts above 60 %. |
| **Reverb** | Vintage room / plate. |
| **Mode** | *Low Latency* (default, 0 ms) or *High Quality* (latency shown below the switch). |
| **Input** | Input gain with LED meter (aim for peaks around −12 dB). |

## Amp path (NAM + IR)

Press **AMP**. Your guitar also runs through **NAM 1 → NAM 2 → NAM 3 → Cabinet IR**, in parallel to the tape sound. The **MELLO / AMP** knob (front panel and Amp page) blends them: left = 100 % Mello (default), middle = 50 / 50, right = 100 % amp.

- Load `.nam` captures with **LOAD…** or drag & drop them onto a slot. Every NAM format is played: A2 Full, A2 Lite, A1 (Standard / Lite / Feather / Nano), LSTM and combined files. The display shows the capture type, e.g. **A2 Full** or **A2 Lite**.
- Some A2 files contain *both* networks; for those a **VERSION** switch (Full / Lite) appears — Lite needs about a quarter of the CPU.
- Empty or switched-off slots pass the signal through, so you can use e.g. only slot 1 + IR.
- Per slot: Power, Input (drive), Output. Captures with loudness data are normalised so they sit at about the level of the tape sound.
- **Cabinet IR**: WAV / AIFF / FLAC (stereo IRs are summed to mono), normalised, zero latency, with Low Cut / High Cut. Global *Amp In* / *Amp Out*.
- NAM captures run at 48 kHz; at other project rates Mellonie resamples internally (well under 1 ms).
- Models and IR are **stored inside the project** (and in user presets), so projects work on another computer without the files.
- **Effects work on**: *Master* (default: Mello + amp), *Mello only* or *Amp only* — on the Amp page or in the title bar of the Effects page.

## Effects

Press **EFFECTS** for the effects rack. Every unit has its own power switch and pilot lamp; all of them are zero-latency, so the Low-Latency mode stays at 0 ms. Signal order:

Tape machine (Mello) / amp path → bus selected with *Effects work on* → **Tube Drive** → **Console EQ** → **Opto Comp** → **Phaser** → **Tremolo** → **Rotary** → **Tape Echo** → **Reverb**

| Unit | Controls |
|---|---|
| **Tube Drive** | Drive (a touch of warmth up to a fat glow; roughly level-compensated), Warmth (even harmonics + soft top end), Output |
| **Console EQ** | Low boost and low attenuation at 30 / 60 / 100 Hz (use both together for the classic tight, round bass), High (6 kHz), Air (16 kHz) |
| **Opto Comp** | Peak Reduction, Gain — smooth, program-dependent release |
| **Phaser** | Rate, Depth, Color (feedback), 4 or 6 stages, Stereo |
| **Tremolo** | Speed (free or synced to the host tempo), Intensity — soft, optical |
| **Rotary** | Slow / Fast (with realistic speed-up and slow-down — map a footswitch), Drive, Mic Spread, Mix |
| **Tape Echo** | Heads (1, 2, 3 and combinations; head 2 / 3 = 2× / 3× the time), Time (free 40–1000 ms or synced), Repeat (above 100 % it runs away, tape saturation keeps it musical), Intensity, Tone, Wobble, **Ping-Pong**. Turning *Time* while playing gives the pitch glide of a real tape echo; switching the echo off lets the repeats die out. |
| **Reverb** | Room, Plate or **Spring**; Mix, Size, Decay, Damping |

Click a track name in the **tape window** to put any factory or user sound on that track (switches to the Custom bank). **SERVICE** opens the hatch with all detailed adjustments (detection, de-pluck, partial focus, breath, octave layers, ensemble details, every tape and noise setting, reverb details). Every control has a tooltip; double-click a knob to reset it. Right-click the logo for the window size and to switch off the key animation.

## Low-Latency vs. High-Quality

- **Low Latency** (default): the attack is played by a zero-latency time-domain path (pickup compensation, the sound's resonances, dynamic brightness, breath noise, de-pluck). A spectral engine runs in parallel and only *fills in the energy that has decayed away* (the sustain), so its own delay is never heard on the attack. Reported latency: **0 samples**.
- **High Quality**: everything runs in the spectral domain (2048-point STFT at 44.1/48 kHz, scaled at higher sample rates), including partial focus on the attack and formant-preserving octave layers. The latency (~43 ms at 48 kHz) is reported to the host, which compensates it on playback. Use it for mixing and rendering, not for playing live.

## Pickup Learn

Measures guitar + pickup + cable once: the noise floor (gate / spectral denoise, so the sustain does not hold hiss), mains hum (50/60 Hz, removed automatically when *Hum Filter* = Auto), the long-term spectrum (compensated by *Pickup Compensation*, default 80 %) and your playing level (suggested input gain). Profiles are stored in the project and, when saved, in

- macOS: `~/Library/Application Support/anschae/Mellonie/Pickups/`
- Windows: `%APPDATA%\anschae\Mellonie\Pickups\`

Built-in fallbacks: Generic, Neck Humbucker, Neck Single Coil, Bridge Humbucker. Without a profile Mellonie adapts slowly by itself.

## Timbre Capture (Timbre Lab)

Drag & drop WAV / AIFF / FLAC files you own (sustained notes or phrases of any instrument) onto the Timbre Lab display, or press **LOAD FILES**. Mellonie analyses them offline (here pitch estimation is allowed, because it is not your live guitar): average spectral envelope, breath / noise content, vibrato, attack and release, ensemble size. The result is shown over the current sound; adjust tilt, attack, voices, breath and vibrato, name it, **SAVE SOUND** and assign it to track A, B or C of the Custom bank. User sounds live in `…/anschae/Mellonie/Sounds/` and are embedded in your projects, so projects stay portable. No reference audio ships with Mellonie.

## Presets

46 factory presets in 8 categories (Flutes, Strings, Choirs, Brass, Reeds, Pads & Combos, Worn & Creative, Vintage FX). User presets are saved as `*.mellonie` files in `Documents/Mellonie/Presets` (preset menu → *Show Preset Folder*). Presets include the Custom bank sounds but not the pickup profile (that belongs to your guitar, not to the sound).

---

## Building from source

Requirements: CMake ≥ 3.24, a C++20 compiler (Xcode 14+, Visual Studio 2022, GCC 11+/Clang 14+). JUCE 8.0.15 and Catch2 are fetched automatically.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Linux needs the usual JUCE dependencies (ALSA, X11, FreeType, fontconfig, GL headers); see `.github/workflows/build.yml`.

### Render harness

`mellonie-render` renders synthetic guitar test signals (Karplus-Strong plucked strings: notes across a 7-string range incl. low B, open chords, arpeggios, palm-muted stops, volume swells) through every sound in both modes and reports peak / RMS levels:

```sh
mellonie-render --suite --out renders            # WAVs in renders/ll and renders/hq + level report
mellonie-render --presets                        # every factory preset
mellonie-render my_di.wav factory:"Prog Strings" out.wav --mode hq
```

## Credits

Code: anschae (with Claude). Fonts (SIL Open Font License 1.1, see `resources/fonts/`): Lobster (Pablo Impallari), Bebas Neue (Dharma Type), Cutive Mono (The Cutive Project Authors). Built with [JUCE](https://juce.com).
