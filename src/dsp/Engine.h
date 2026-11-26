#pragma once
// The complete Mellonie signal flow (see CLAUDE.md "Signal flow"). Runs in
// chunks of <= 32 samples; parameters are smoothed per chunk.
//
//  input (sum/select, gain) -> InputStage (HPF, hum notches, gate)
//    -> Analysis (per-band onsets, swells, mutes)            [events]
//    -> [LL] PickupComp (min-phase biquads)                  ("whitening")
//    -> transient suppressor
//    -> [LL] time-domain octave layers
//    -> SpectralCore (shared STFT: held spectrum, fill-in / full HQ engine)
//    -> Track A/B/C (only those with station weight > 0)
//    -> station blend -> TapeMachine -> Reverb -> width -> dry/wet -> volume
//
// In HIGH-QUALITY mode the latency is the STFT size N; events for the
// time-domain stages after the STFT are delayed by N, and so is the dry path.

#include <juce_audio_basics/juce_audio_basics.h>
#include "dsp/Analysis.h"
#include "dsp/AmpPath.h"
#include "dsp/Effects.h"
#include "dsp/InputStage.h"
#include "dsp/ParamState.h"
#include "dsp/PickupComp.h"
#include "dsp/Reverb.h"
#include "dsp/SeqLock.h"
#include "dsp/Shifters.h"
#include "dsp/SpectralCore.h"
#include "dsp/Tape.h"
#include "dsp/Track.h"
#include "model/PickupProfile.h"
#include "model/SoundData.h"

namespace mellonie::dsp
{
class Engine
{
public:
    Engine();

    void attachParameter (int index, std::atomic<float>* p) noexcept { params.attach (index, p); }
    void prepare (double sampleRate, int maxBlock);
    void reset();

    /** buffer: >= 2 channels (outputs), numIn = number of valid input channels (1 or 2). */
    void process (juce::AudioBuffer<float>& buffer, int numIn) noexcept;

    /** Host tempo (audio thread, before process); <= 0 = unknown (synced effects fall back to 120 BPM). */
    void setTempo (double bpm) noexcept { tempo = bpm > 20.0 && bpm < 400.0 ? bpm : tempo; }

    static int latencyFor (int mode, double sampleRate) noexcept { return mode == 1 ? SpectralCore::sizeFor (sampleRate) : 0; }
    double getTailSeconds() const noexcept { return 8.0; }

    // ---- message thread -> audio thread
    /** Custom bank: the sound for track 0..2. */
    void setCustomSound (int track, const SoundData& s) noexcept { customBox[(size_t) juce::jlimit (0, 2, track)].write (s); }
    /** Pickup profile (valid = false -> adaptive whitening). */
    void setPickupProfile (const PickupProfile& p) noexcept { profileBox.write (p); }

    LearnCapture learn;
    /** NAM 1 -> 2 -> 3 -> IR (models / IR are loaded on the message thread, see AmpPath). */
    AmpPath amp;

    // ---- audio thread -> UI (relaxed atomics)
    std::atomic<float> inPeak { 0.0f }, vuL { 0.0f }, vuR { 0.0f }, sustainMeter { 0.0f };
    std::atomic<int> onsetCount { 0 };
    std::atomic<int> activeMode { 0 };
    std::array<std::atomic<float>, PickupProfile::kPoints> currentCurve; // pickup curve in use (dB), for the Learn display
    std::atomic<bool> usingAdaptive { true };
    std::array<std::atomic<float>, 3> trackWeight;

    ParamState params;

    /** For tests and the render harness. */
    const SpectralCore& getCore() const noexcept { return core; }

private:
    void processChunk (const float* const* in, int numIn, float* outL, float* outR, int n) noexcept;
    void updateSounds() noexcept;
    void updateProfile() noexcept;
    void updateCompensation (bool force) noexcept;
    void switchMode (int m) noexcept;
    void applyEffects (float* L, float* R, int n) noexcept;

    double sr = 48000.0;
    int maxBlock = 512;

    InputStage input;
    Analysis analysis;
    PickupComp comp;
    SpectralCore core;
    std::array<GrainShifter, 3> octShift;
    std::array<Track, 3> tracks;
    TapeMachine tape;
    TubeDrive tube;
    ConsoleEq eq;
    OptoComp opto;
    Phaser phaser;
    Tremolo tremolo;
    Rotary rotary;
    TapeEcho echo;
    Reverb reverb;
    double tempo = 120.0;

    // sounds
    std::vector<SoundData> factory;
    std::array<SeqLockBox<SoundData>, 3> customBox;
    std::array<SoundData, 3> custom {};
    std::array<unsigned, 3> customSeen { ~0u, ~0u, ~0u };
    std::array<int, 3> trackKey { -1, -1, -1 }; // factory index, or 1000 + slot
    std::array<unsigned, 3> trackKeyVersion {};
    std::array<bool, 3> trackWasActive {};
    int currentBank = -1;
    Fader bankFade;
    int pendingBank = -1;
    bool customChanged = false;

    // pickup profile / compensation
    SeqLockBox<PickupProfile> profileBox;
    unsigned profileSeen = ~0u;
    PickupProfile profile;
    float lastCompAmt = -1.0f;
    double adaptTimer = 0.0;
    int lastHqTables = -1;

    // mode switching
    int mode = 0;
    Fader modeFade;
    bool switching = false;

    // event delay (HQ)
    struct Pending
    {
        int64_t due;
        Events ev;
    };
    std::array<Pending, 512> evQueue {};
    int evHead = 0, evTail = 0;
    int64_t sampleTime = 0;

    // transient suppressor
    float tsFast = 0, tsSlow = 0, tsFA = 0, tsFR = 0, tsSA = 0, tsSR = 0;

    // dry / bypass
    DelayLine dryDelay, rawDelayL, rawDelayR;
    Fader bypassFade;

    // learn (time domain)
    int lastLearnRunning = 0, learnPhaseStarted = 0;
    std::array<std::complex<double>, 24> humOsc {}, humRot {};
    std::array<std::complex<double>, 24> humSum {};

    // scratch (chunk sized)
    std::array<float, kChunk> monoIn {}, cond {}, measure {}, whitened {}, coreIn {}, dryMono {};
    std::array<std::array<float, kChunk>, 3> octBuf {}, specOut {};
    std::array<float, kChunk> trL {}, trR {}, wetL {}, wetR {}, rvL {}, rvR {}, ampBuf {}, fxL {}, fxR {};
    DelayLine ampDelay;
    bool ampWasRunning = false;
    float vuAccL = 0, vuAccR = 0;
};
} // namespace mellonie::dsp
