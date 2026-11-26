#!/usr/bin/env python3
"""Generates src/params/ParamList.h (the X-macro parameter table).

RULES (see CLAUDE.md): parameter IDs are permanent once released (v0.1.0).
New parameters are APPENDED to the end of the list. Never rename, reorder
semantics or remove. Choice lists (Params.cpp) are append-only too.
Run:  python3 scripts/gen_params.py  (then commit the regenerated header)

Parameters marked with unit "%" and range 0..2 are *relative* to the current
sound profile (100 % = the sound's own value), see CLAUDE.md "Design decisions".
"""
import os

# kind: F float, I stepped integer, B bool, C choice
# curve: Lin, Log, Sq (quadratic, for ranges starting at 0)
P = []
def F(id, name, mn, mx, d, curve, unit, sec, tip): P.append((id, name, 'F', mn, mx, d, curve, unit, sec, 'none', tip))
def I(id, name, mn, mx, d, unit, sec, tip):        P.append((id, name, 'I', mn, mx, d, 'Lin', unit, sec, 'none', tip))
def B(id, name, d, sec, tip):                      P.append((id, name, 'B', 0, 1, d, 'Lin', '', sec, 'none', tip))
def C(id, name, choices, d, sec, tip):             P.append((id, name, 'C', 0, 0, d, 'Lin', '', sec, choices, tip))

# ---------------------------------------------------------------- global / front panel
C('mode',    'Mode', 'mode', 0, 'global', 'Low Latency (default): zero latency, for playing live. High Quality: full spectral engine, reports its latency to the host (for mixing and rendering).')
C('bank',    'Bank', 'bank', 0, 'global', 'Tape bank: three sounds (tracks A, B, C). "Custom" uses the three sounds you assign in the Custom bank.')
F('station', 'Station', 0, 2, 0, 'Lin', '', 'global', 'Moves the tape heads across the three tracks of the bank: A, A/B, B, B/C, C (equal-power blend).')
F('volume',  'Volume', -36, 12, 0, 'Lin', 'dB', 'global', 'Output volume.')
F('mix',     'Dry/Wet', 0, 1, 1, 'Lin', '%', 'global', 'Dry guitar vs. Mellonie. 100 % = only the tape sound.')
B('bypass',  'Bypass', 0, 'global', 'Bypasses Mellonie (click-free, latency stays compensated).')
C('inputCh', 'Input Channels', 'inputCh', 0, 'input', 'For stereo inputs: sum both channels or use only the left or right one.')

# ---------------------------------------------------------------- input stage & analysis
F('inGain',  'Input Gain', -24, 24, 0, 'Lin', 'dB', 'input', 'Input gain. Pickup Learn suggests a value. Aim for peaks around -12 dB on the input meter.')
F('hpf',     'Input HPF', 20, 120, 35, 'Log', 'Hz', 'input', 'High-pass filter on the input. 35 Hz keeps a 7-string low B (62 Hz) and an 8-string low F# (46 Hz) intact.')
F('gate',    'Gate / Denoise', 0, 1, 0.3, 'Lin', '%', 'input', 'Gentle noise gate plus spectral denoise using the learned noise floor. Important because sustain amplifies hiss and hum.')
C('humFilter','Hum Filter', 'humFilter', 1, 'input', 'Removes mains hum (notches at 50/60 Hz and harmonics). Auto uses the frequency detected by Pickup Learn.')
F('onsetSens','Onset Sensitivity', 0, 1, 0.5, 'Lin', '%', 'input', 'How easily a new note/chord is detected (watch the key lamp). Detects THAT you played, never WHAT.')
B('swellDetect','Detect Swells', 1, 'input', 'Also treats volume swells (slow rise, no pick attack) as soft onsets.')
B('muteRelease','Release on Mute', 1, 'input', 'Muting the strings (palm or hand choke) releases the sustained sound, like letting go of a key.')
F('muteSens', 'Mute Sensitivity', 0, 1, 0.5, 'Lin', '%', 'input', 'How easily a fast level drop counts as a mute. Higher = smaller/slower drops release the sound.')

# ---------------------------------------------------------------- pickup compensation
F('compAmt', 'Pickup Compensation', 0, 1, 0.8, 'Lin', '%', 'pickup', 'How much of the learned guitar/pickup colouration is removed before the tape sound is shaped.')

# ---------------------------------------------------------------- tone engine
F('attack',  'Attack', 0.25, 4, 1, 'Log', 'x', 'tone', 'Attack time relative to the sound (x1 = the sound\'s own attack, 15-35 ms). Longer = softer, more keyboard-like.')
F('attackDepth','De-Pluck', 0, 1, 0.6, 'Lin', '%', 'tone', 'How far the level dips at a new onset before swelling in. Removes the plucked character.')
F('transient','Transient Suppress', 0, 1, 0.5, 'Lin', '%', 'tone', 'Suppresses the pick transient before the tone engine.')
F('sharpen', 'Partial Focus', 0, 2, 1, 'Lin', '%', 'tone', 'Spectral peak sharpening relative to the sound: keeps the partials, removes the noise between them (sustain tail / HQ mode).')
F('dynBright','Dynamic Brightness', 0, 2, 1, 'Lin', '%', 'tone', 'Level-dependent brightness relative to the sound (strong for brass): play harder = brighter.')
F('tilt',    'Timbre Tilt', -1, 1, 0, 'Lin', '', 'tone', 'Tilts the whole tone darker (-) or brighter (+), about +-4 dB per octave.')
F('formant', 'Formant Shift', -7, 7, 0, 'Lin', 'st', 'tone', 'Moves all resonances of the sound up or down (semitones). Small values = different instrument size.')
F('noiseAmt','Breath / Noise', 0, 2, 1, 'Lin', '%', 'tone', 'Level of the noise layer (breath, bow rosin, vocal air, lip buzz) relative to the sound.')
F('chiffAmt','Chiff', 0, 2, 1, 'Lin', '%', 'tone', 'Onset chiff/attack noise relative to the sound (mainly flutes and reeds).')

# ---------------------------------------------------------------- sustain
C('sustMode','Sustain Mode', 'sustMode', 1, 'sustain', 'Natural: follows the guitar, slightly stretched. Sustain: the spectrum is held and fades over the Decay time.')
F('decay',   'Decay', 0.2, 30, 3, 'Log', 's', 'sustain', 'Sustain mode: time until a held sound has faded by 20 dB. Fully right = infinite.')
F('release', 'Release', 20, 3000, 250, 'Log', 'ms', 'sustain', 'Fade-out time when you mute the strings (scaled a little per sound).')
B('hold',    'Hold', 0, 'sustain', 'Infinite freeze while on: map a footswitch to it via your host\'s MIDI learn / quick controls.')
F('legato',  'Legato', 10, 400, 60, 'Log', 'ms', 'sustain', 'Crossfade time when a new onset replaces the held sound (per band), so old chords do not hang.')
F('sustLevel','Sustain Level', 0, 1.5, 1, 'Lin', '%', 'sustain', 'Level of the sustained tail relative to the attack.')

# ---------------------------------------------------------------- octave layers
F('octDown', 'Octave Down', 0, 1, 0, 'Sq', '%', 'octave', 'Adds a layer one octave down (pitch shifting, no pitch detection). Added to the sound\'s own octave layer.')
F('octUp',   'Octave Up', 0, 1, 0, 'Sq', '%', 'octave', 'Adds a layer one octave up.')
F('octFifth','Fifth Up', 0, 1, 0, 'Sq', '%', 'octave', 'Adds a layer a fifth up.')

# ---------------------------------------------------------------- ensemble
F('ensAmt',  'Ensemble', 0, 1, 0.7, 'Lin', '%', 'ensemble', 'Amount of the multi-voice ensemble ("3 Violins", "8 Choir"...): detune, vibrato and stereo spread.')
I('ensVoices','Voices', 0, 8, 0, '', 'ensemble', 'Number of ensemble voices. 0 = use the sound\'s own number.')
F('ensDetune','Detune', 0, 2, 1, 'Lin', '%', 'ensemble', 'Detune spread between the voices, relative to the sound.')
F('vibDepth','Vibrato Depth', 0, 2, 1, 'Lin', '%', 'ensemble', 'Per-voice vibrato depth relative to the sound.')
F('vibRate', 'Vibrato Rate', 0.5, 2, 1, 'Log', 'x', 'ensemble', 'Vibrato rate relative to the sound.')
F('vibDelay','Vibrato Delay', 0, 2, 1, 'Lin', '%', 'ensemble', 'How long after an onset the vibrato fades in, relative to the sound.')
F('ensRandom','Voice Randomness', 0, 1, 0.5, 'Lin', '%', 'ensemble', 'Random variation of vibrato, timbre and level between the voices.')
F('ensSpread','Stereo Spread', 0, 1, 0.7, 'Lin', '%', 'ensemble', 'Spreads the ensemble voices across the stereo field.')

# ---------------------------------------------------------------- tape machine
F('speed',   'Speed / Pitch', -100, 100, 0, 'Lin', 'ct', 'tape', 'Tape speed: shifts pitch and formants together, like the speed control of the old machines.')
F('tone',    'Tone', 2000, 20000, 10000, 'Log', 'Hz', 'tape', 'Tape bandwidth (high-frequency roll-off).')
F('age',     'Age / Wear', 0, 1, 0.15, 'Lin', '%', 'tape', 'Worn tapes: more flutter, duller highs, level instability; dropouts above 60 %.')
F('wowDepth','Wow', 0, 1, 0.3, 'Lin', '%', 'tape', 'Slow pitch wobble of the tape.')
F('wowRate', 'Wow Rate', 0.3, 3, 0.7, 'Log', 'Hz', 'tape', 'Wow rate.')
F('flutter', 'Flutter', 0, 1, 0.15, 'Lin', '%', 'tape', 'Fast pitch wobble.')
F('flutterRate','Flutter Rate', 5, 15, 9, 'Log', 'Hz', 'tape', 'Flutter rate.')
F('scrape',  'Scrape Flutter', 0, 1, 0.1, 'Lin', '%', 'tape', 'Very fast, subtle tape scrape modulation (a grainy shimmer).')
F('drift',   'Drift', 0, 1, 0.3, 'Lin', '%', 'tape', 'Random slow pitch drift.')
I('tapeBands','Tape Polyphony', 1, 4, 3, '', 'tape', 'Number of independent "tapes" (frequency bands). Each band gets its own wobble and pitch offset, re-randomised on onsets in that band, so chords sound like separate tapes.')
F('bandOffset','Tape Offsets', 0, 10, 2, 'Lin', 'ct', 'tape', 'Maximum static pitch offset of each tape band (cents).')
F('saturation','Saturation', 0, 1, 0.3, 'Lin', '%', 'tape', 'Soft, level-dependent tape saturation (anti-aliased).')
F('headBump','Head Bump', 0, 6, 2, 'Lin', 'dB', 'tape', 'Low-frequency bump of the replay head (~100 Hz).')
F('tapeComp','Tape Compression', 0, 1, 0.3, 'Lin', '%', 'tape', 'Gentle tape compression.')

# ---------------------------------------------------------------- tape noises
F('hiss',    'Hiss', 0, 1, 0.08, 'Sq', '%', 'noises', 'Tape hiss.')
F('humLevel','Mains Hum', 0, 1, 0, 'Sq', '%', 'noises', 'Synthesised mains hum.')
C('humFreq', 'Hum Frequency', 'humFreq', 0, 'noises', 'Mains frequency of the synthesised hum.')
F('motor',   'Motor Noise', 0, 1, 0, 'Sq', '%', 'noises', 'Capstan motor rumble and whine.')
F('clunk',   'Key Clunk', 0, 1, 0, 'Sq', '%', 'noises', 'A mechanical key clunk on every detected onset.')
F('padSoft', 'Pressure Pad', 0, 1, 0.25, 'Lin', '%', 'noises', 'Softens the very start of each onset (the tape is pressed against the head).')

# ---------------------------------------------------------------- output
F('rvMix',   'Reverb', 0, 1, 0.15, 'Lin', '%', 'output', 'Vintage room/plate reverb amount.')
C('rvType',  'Reverb Type', 'rvType', 1, 'output', 'Room, plate or spring (spring = the drippy, twangy spring tank).')
F('rvSize',  'Reverb Size', 0, 1, 0.5, 'Lin', '%', 'output', 'Reverb size.')
F('rvDecay', 'Reverb Decay', 0.2, 8, 1.6, 'Log', 's', 'output', 'Reverb decay time.')
F('rvDamp',  'Reverb Damping', 0, 1, 0.5, 'Lin', '%', 'output', 'High-frequency damping of the reverb tail.')
F('width',   'Stereo Width', 0, 2, 1, 'Lin', '%', 'output', 'Stereo width of the output (0 = mono).')

# ---------------------------------------------------------------- APPEND NEW PARAMETERS BELOW THIS LINE ONLY

# ---------------------------------------------------------------- v0.2.0: vintage effects (signal order:
# tape -> tube drive -> console EQ -> opto comp -> phaser -> tremolo -> rotary -> tape echo -> reverb)
B('tubeOn',  'Tube Drive On', 0, 'tube', 'Warm tube saturation after the tape machine.')
F('tubeDrive','Tube Drive', 0, 1, 0.35, 'Lin', '%', 'tube', 'How hard the tube stage is driven: from a touch of warmth to a fat, compressed glow.')
F('tubeWarmth','Tube Warmth', 0, 1, 0.5, 'Lin', '%', 'tube', 'Bias asymmetry (even harmonics) and a gentle top-end roll-off. Higher = rounder, warmer.')
F('tubeOut', 'Tube Output', -12, 12, 0, 'Lin', 'dB', 'tube', 'Output level of the tube stage (the drive is roughly level-compensated).')
B('eqOn',    'Console EQ On', 0, 'console', 'Program EQ in the style of 1950s/60s tube equalisers.')
C('eqLowFreq','EQ Low Frequency', 'eqLowFreq', 1, 'console', 'Frequency of the low shelf.')
F('eqLowBoost','EQ Low Boost', 0, 12, 0, 'Lin', 'dB', 'console', 'Low-frequency boost. Boost AND attenuate together for the classic tight, round bass.')
F('eqLowAtten','EQ Low Atten', 0, 12, 0, 'Lin', 'dB', 'console', 'Low-frequency attenuation (a little above the boost frequency).')
F('eqHigh',  'EQ High', -10, 10, 0, 'Lin', 'dB', 'console', 'Presence / treble around 6 kHz.')
F('eqAir',   'EQ Air', 0, 8, 0, 'Lin', 'dB', 'console', 'Gentle, open top-end shelf (16 kHz).')
B('compOn',  'Opto Comp On', 0, 'console', 'Smooth opto compressor (program-dependent release).')
F('compPeak','Peak Reduction', 0, 1, 0.4, 'Lin', '%', 'console', 'How much the opto compressor squeezes.')
F('compGain','Comp Gain', 0, 18, 3, 'Lin', 'dB', 'console', 'Make-up gain of the compressor.')
B('phOn',    'Phaser On', 0, 'phaser', 'Slow 70s-style phaser (classic on string pads).')
F('phRate',  'Phaser Rate', 0.03, 5, 0.25, 'Log', 'Hz', 'phaser', 'Sweep speed.')
F('phDepth', 'Phaser Depth', 0, 1, 0.75, 'Lin', '%', 'phaser', 'Sweep range.')
F('phFeedback','Phaser Feedback', 0, 0.9, 0.35, 'Lin', '%', 'phaser', 'Resonance: more pronounced, vocal sweep.')
C('phStages','Phaser Stages', 'phStages', 0, 'phaser', '4 stages (smooth, two notches) or 6 stages (deeper, three notches).')
F('phSpread','Phaser Stereo', 0, 1, 0.5, 'Lin', '%', 'phaser', 'Phase offset between left and right sweep.')
B('trOn',    'Tremolo On', 0, 'tremolo', 'Soft opto-style amp tremolo.')
C('trSync',  'Tremolo Sync', 'noteSync', 0, 'tremolo', 'Free rate or synced to the host tempo.')
F('trRate',  'Tremolo Rate', 0.5, 12, 4.5, 'Log', 'Hz', 'tremolo', 'Tremolo speed (when not synced).')
F('trDepth', 'Tremolo Depth', 0, 1, 0.5, 'Lin', '%', 'tremolo', 'Tremolo depth.')
B('rotOn',   'Rotary On', 0, 'rotary', 'Rotary speaker cabinet (horn + drum, Doppler, two microphones).')
C('rotSpeed','Rotary Speed', 'rotSpeed', 0, 'rotary', 'Slow (chorale) or fast (tremolo), with realistic speed-up and slow-down. Map a footswitch to it.')
F('rotDrive','Rotary Drive', 0, 1, 0.2, 'Lin', '%', 'rotary', 'Tube amp drive of the cabinet.')
F('rotSpread','Rotary Mic Spread', 0, 1, 0.7, 'Lin', '%', 'rotary', 'Stereo spread of the two microphones.')
F('rotMix',  'Rotary Mix', 0, 1, 1, 'Lin', '%', 'rotary', 'Cabinet vs. direct signal.')
B('echoOn',  'Tape Echo On', 0, 'echo', 'Tape echo with three playback heads, saturation and wobble in the repeats. Switching off lets the repeats die out.')
C('echoHeads','Echo Heads', 'echoHeads', 0, 'echo', 'Which playback heads are active (head 2 and 3 are 2x and 3x the time of head 1).')
F('echoTime','Echo Time', 40, 1000, 320, 'Log', 'ms', 'echo', 'Repeat time of head 1 (tape speed). Turning it while playing gives the classic pitch glide.')
C('echoSync','Echo Sync', 'noteSync', 0, 'echo', 'Free time or head 1 synced to the host tempo.')
F('echoRepeat','Echo Repeat', 0, 1.1, 0.4, 'Lin', '%', 'echo', 'Feedback. Above 100 % the echo runs away (tape saturation keeps it in check).')
F('echoMix', 'Echo Intensity', 0, 1, 0.3, 'Lin', '%', 'echo', 'Level of the echoes.')
F('echoTone','Echo Tone', -1, 1, 0, 'Lin', '', 'echo', 'Darker (-) or brighter (+) repeats.')
F('echoWow', 'Echo Wobble', 0, 1, 0.3, 'Lin', '%', 'echo', 'Wow and flutter of the echo tape.')
B('echoPing','Echo Ping-Pong', 0, 'echo', 'Repeats alternate between left and right.')

# ---------------------------------------------------------------- v0.3.0: amp path (NAM x3 in series -> IR), parallel to Mellonie
F('ampMix',  'Mello / Amp', 0, 1, 0, 'Lin', '%', 'amp', 'Blend between the tape sound (Mello) and the guitar through the amp path (NAM 1 -> 2 -> 3 -> IR): left = 100 % Mello, middle = 50/50, right = 100 % amp.')
C('fxRoute', 'Effects On', 'fxRoute', 0, 'amp', 'Where the effects section (tube ... reverb) works: on the master bus (Mello + amp), only on Mello or only on the amp path.')
F('ampIn',   'Amp Input', -24, 24, 0, 'Lin', 'dB', 'amp', 'Level of the guitar into the amp path (into NAM slot 1).')
F('ampOut',  'Amp Output', -24, 12, 0, 'Lin', 'dB', 'amp', 'Output level of the amp path (after the IR).')
B('namOn1',  'NAM 1 On', 1, 'amp', 'Slot 1 active. An empty or inactive slot passes the signal through.')
F('namIn1',  'NAM 1 Input', -24, 24, 0, 'Lin', 'dB', 'amp', 'Input level into the model in slot 1 (how hard you drive it).')
F('namOut1', 'NAM 1 Output', -24, 24, 0, 'Lin', 'dB', 'amp', 'Output level of slot 1 (models with loudness data are normalised first).')
C('namSize1','NAM 1 Size', 'namSize', 0, 'amp', 'Only for combined A2 files that contain both networks: play Full (best quality) or Lite (much less CPU). Separate A2-Full / A2-Lite files and all other models ignore it.')
B('namOn2',  'NAM 2 On', 1, 'amp', 'Slot 2 active. An empty or inactive slot passes the signal through.')
F('namIn2',  'NAM 2 Input', -24, 24, 0, 'Lin', 'dB', 'amp', 'Input level into the model in slot 2.')
F('namOut2', 'NAM 2 Output', -24, 24, 0, 'Lin', 'dB', 'amp', 'Output level of slot 2.')
C('namSize2','NAM 2 Size', 'namSize', 0, 'amp', 'Only for combined A2 files that contain both networks: play Full (best quality) or Lite (much less CPU). Separate A2-Full / A2-Lite files and all other models ignore it.')
B('namOn3',  'NAM 3 On', 1, 'amp', 'Slot 3 active. An empty or inactive slot passes the signal through.')
F('namIn3',  'NAM 3 Input', -24, 24, 0, 'Lin', 'dB', 'amp', 'Input level into the model in slot 3.')
F('namOut3', 'NAM 3 Output', -24, 24, 0, 'Lin', 'dB', 'amp', 'Output level of slot 3.')
C('namSize3','NAM 3 Size', 'namSize', 0, 'amp', 'Only for combined A2 files that contain both networks: play Full (best quality) or Lite (much less CPU). Separate A2-Full / A2-Lite files and all other models ignore it.')
B('irOn',    'IR On', 1, 'amp', 'Cabinet IR active. Without an IR (or when off) the signal passes through.')
F('irLowCut','IR Low Cut', 20, 500, 20, 'Log', 'Hz', 'amp', 'High-pass after the IR (20 Hz = off).')
F('irHighCut','IR High Cut', 2000, 20000, 20000, 'Log', 'Hz', 'amp', 'Low-pass after the IR (20 kHz = off).')

def esc(s): return s.replace('\\', '\\\\').replace('"', '\\"')
ids = [p[0] for p in P]
assert len(ids) == len(set(ids)), 'duplicate id'
out = ['// GENERATED by scripts/gen_params.py -- do not edit by hand.',
       '// X (id, name, kind, min, max, def, curve, unit, section, choices, tooltip)',
       '#pragma once', '', '#define MELLONIE_PARAMS(X) \\']
for (id, name, kind, mn, mx, d, curve, unit, sec, ch, tip) in P:
    out.append(f'    X ({id}, "{esc(name)}", {kind}, {float(mn)}f, {float(mx)}f, {float(d)}f, {curve}, "{unit}", {sec}, {ch}, "{esc(tip)}") \\')
out.append('')
here = os.path.dirname(os.path.abspath(__file__))
open(os.path.join(here, '..', 'src', 'params', 'ParamList.h'), 'w').write('\n'.join(out) + '\n')
print(len(P), 'parameters')
