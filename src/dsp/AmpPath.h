#pragma once
// Amp path, parallel to the tape sound: the conditioned guitar ->
//   NAM slot 1 -> NAM slot 2 -> NAM slot 3 -> cabinet IR -> low/high cut -> output.
// Empty or switched-off slots pass the signal through.
//
// NAM models (NeuralAmpModelerCore, v0.6.0) run at 48 kHz (the rate NAM models
// are trained at). At other host rates the chain is wrapped in a streaming
// Lagrange resampler (a few samples of latency). A2 models come as a
// "SlimmableContainer" with A2-Full and A2-Lite; Size = Full / Lite selects
// the sub-model (SetSlimmableSize is designed to be called off the audio thread).
//
// Model hand-over is lock-free: the message thread builds and resets a model,
// publishes it in `pending`; the audio thread swaps it in and parks the old one
// in `retired`, which the message thread deletes later (collectGarbage / next load).

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <memory>
#include "dsp/Biquad.h"
#include "dsp/Common.h"

namespace nam { class DSP; }

namespace mellonie::dsp
{
struct NamModelInfo
{
    juce::String name, architecture, error;
    juce::String typeFull, typeLite; // display type, e.g. "A2 Full"; typeLite only for combined files
    double sampleRate = 48000.0;
    bool slimmable = false, hasLoudness = false;
    float loudness = 0.0f;
    bool loaded = false;
};

class AmpPath
{
public:
    static constexpr int kSlots = 3;
    static constexpr double kModelRate = 48000.0;
    static constexpr int kMaxModelFrames = 512;

    AmpPath();
    ~AmpPath();

    // ---- message thread ------------------------------------------------------
    /** Loads a .nam file into a slot. Returns false (and info.error) on failure. */
    bool loadModel (int slot, const juce::File& file, bool lite);
    /** Loads a model from its JSON text (embedded in the plugin state). */
    bool loadModelFromJson (int slot, const juce::String& json, const juce::String& name, bool lite);
    void clearModel (int slot);
    /** A2 / slimmable models: Full (false) or Lite (true). */
    void setSlotLite (int slot, bool lite);
    const NamModelInfo& info (int slot) const { return infos[(size_t) juce::jlimit (0, kSlots - 1, slot)]; }

    /** Cabinet IR (WAV / AIFF / FLAC). The file data is kept for the plugin state. */
    bool loadIR (const juce::File& file, juce::String& error);
    bool loadIRFromData (const juce::MemoryBlock& data, const juce::String& name, juce::String& error);
    void clearIR();
    juce::String irName() const { return irFileName; }
    const juce::MemoryBlock& irData() const { return irFileData; }
    bool hasIR() const { return irLoaded.load(); }

    /** Frees models the audio thread has retired (message thread). */
    void collectGarbage();

    // ---- audio thread --------------------------------------------------------
    void prepare (double sampleRate, int maxBlock); // not concurrent with process()
    void reset();

    struct SlotSettings
    {
        bool on = true;
        float inDb = 0.0f, outDb = 0.0f;
    };
    struct Settings
    {
        float inDb = 0.0f, outDb = 0.0f;
        std::array<SlotSettings, kSlots> slots;
        bool irOn = true;
        float lowCut = 20.0f, highCut = 20000.0f;
    };

    /** Mono in -> mono out (n <= kChunk). */
    void process (const float* in, float* out, int n, const Settings& s) noexcept;

    /** Latency of the amp path in host samples (resampler only; 0 at 48 kHz). */
    int latencySamples() const noexcept { return resampling ? resamplerLatency : 0; }
    /** True if at least one model is active in the audio thread. */
    bool modelsActive() const noexcept { return anyActive; }

private:
    struct Model
    {
        std::unique_ptr<nam::DSP> dsp;
        float normDb = 0.0f;
        juce::String json; // kept for the plugin state
    };

    /** Streaming resampler with a fixed prefill (Lagrange). */
    struct Stream
    {
        juce::LagrangeInterpolator interp;
        std::vector<float> fifo;
        int count = 0, prefill = 8;
        double speed = 1.0; // input samples per output sample
        void prepare (double spd, int size)
        {
            speed = spd;
            fifo.assign ((size_t) size, 0.0f);
            reset();
        }
        void reset()
        {
            interp.reset();
            std::fill (fifo.begin(), fifo.end(), 0.0f);
            count = prefill;
        }
        void push (const float* x, int n) noexcept
        {
            n = std::min (n, (int) fifo.size() - count);
            std::copy (x, x + n, fifo.begin() + count);
            count += n;
        }
        void pull (float* y, int m) noexcept
        {
            const int need = (int) std::ceil (m * speed) + 2;
            if (count < need) // should not happen; keep it safe
            {
                std::fill (y, y + m, 0.0f);
                return;
            }
            const int used = interp.process (speed, fifo.data(), y, m);
            const int u = std::min (used, count);
            std::move (fifo.begin() + u, fifo.begin() + count, fifo.begin());
            count -= u;
        }
    };

    void publish (int slot, Model* m);
    void runChain (float* x, int m, const Settings& s) noexcept;
    bool finishLoad (int slot, std::unique_ptr<nam::DSP> dsp, const juce::String& json, const juce::String& name, bool lite);

    std::array<NamModelInfo, kSlots> infos;
    std::array<Model*, kSlots> current {};             // message thread: latest published model
    std::array<std::atomic<Model*>, kSlots> pending {};
    std::array<std::atomic<Model*>, kSlots> retired {};
    std::array<Model*, kSlots> active {};               // audio thread
    static Model clearMarker;

    double sr = 48000.0;
    bool resampling = false;
    int resamplerLatency = 0;
    double acc = 0.0;
    Stream up, down;
    std::vector<float> modelA, modelB, work;
    bool anyActive = false, lastAnyActive = false;
    std::array<float, kSlots> slotIn {}, slotOut {};
    float gIn = 1.0f, gOut = 1.0f;

    juce::dsp::Convolution conv { juce::dsp::Convolution::NonUniform { 256 } };
    std::atomic<bool> irLoaded { false };
    juce::String irFileName;
    juce::MemoryBlock irFileData;
    bool convPrepared = false;
    Biquad lowCut, highCut;
    float lastLow = -1.0f, lastHigh = -1.0f;
};
} // namespace mellonie::dsp
