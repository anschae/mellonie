#pragma once
// Tape machine. On the real instrument every key has its own tape, so every
// note has its own small pitch offset and wobble. Without knowing notes we use
// "tape polyphony bands": the signal is split with Linkwitz-Riley crossovers
// (1-4 bands) and every band gets its own wow/flutter phases and a small
// static pitch offset (a slowly ramping delay, reflected before it runs out of
// range). An onset in a band re-randomises only that band (offset glide +
// new rate/depth), so chords sound like separate tapes.
//
// Chain: bands (modulated delays) -> sum -> speed/pitch shifter -> head bump ->
// saturation (ADAA tanh, slight asymmetry) -> compression -> bandwidth +
// pressure pad -> age (level instability, dropouts) -> + hiss / hum / motor / key clunk.
//
// The band delays add 1-7 ms of modulation delay to the wet signal (not
// reported as latency, like the tape path of a real machine).

#include "dsp/Analysis.h"
#include "dsp/Biquad.h"
#include "dsp/Shifters.h"

namespace mellonie::dsp
{
class TapeMachine
{
public:
    static constexpr int kMaxBands = 4;

    struct Settings
    {
        float speedCents = 0, toneHz = 10000, age = 0.15f;
        float wow = 0.3f, wowRate = 0.7f, flutter = 0.15f, flutterRate = 9.0f, scrape = 0.1f, drift = 0.3f;
        int bands = 3;
        float bandOffset = 2.0f; // cents
        float saturation = 0.3f, headBump = 2.0f, comp = 0.3f;
        float hiss = 0.08f, hum = 0.0f, humHz = 50.0f, motor = 0.0f, clunk = 0.0f, pad = 0.25f;
        float hfMul = 1.0f, wowMul = 1.0f; // from the active sounds
    };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        const int maxDelay = (int) (0.03 * sr) + 64;
        for (auto& b : band)
            for (auto& l : b.line)
                l.prepare (maxDelay);
        for (auto& s : shifter)
            s.prepare (sr, 60.0f);
        rng.seed (0x7A9Eu);
        for (int i = 0; i < kMaxBands; ++i)
            randomise (i, true);
        speedFade.setup (30.0f, sr);
        dc[0].setup (sr);
        dc[1].setup (sr);
        lastBands = -1;
        lastTone = -1.0f;
        lastBump = -100.0f;
        reset();
    }

    void reset() noexcept
    {
        for (auto& b : band)
        {
            for (auto& l : b.line)
                l.clear();
            for (auto& x : b.lp)
                x.reset();
            for (auto& x : b.hp)
                x.reset();
            b.ramp = 0.5f * rampMax();
        }
        for (auto& s : shifter)
            s.reset();
        for (int c = 0; c < 2; ++c)
        {
            bump[c].reset();
            lp1[c].reset();
            lp2[c].reset();
            pad[c].reset();
            dc[c].reset();
            sx1[c] = 0.0f;
        }
        compEnv = 0.0f;
        padEnv = 0.0f;
        clunkEnv = 0.0f;
        clunkPh = 0.0f;
        dropEnv = 1.0f;
        dropTarget = 1.0f;
        dropLeft = 0.0f;
        lvlRand = 0.0f;
        lvlTarget = 0.0f;
        motorLp.reset();
        hissHp.reset();
    }

    /** Processes a stereo chunk in place. ev = (delayed) events of this chunk. */
    void process (float* L, float* R, int n, const Events& ev, const Settings& s) noexcept
    {
        configure (s);
        const float dt = 1.0f / (float) sr;
        const float cToRatio = 0.000577623f;
        const float ageFl = 1.0f + 2.0f * s.age;

        // onsets: re-randomise the bands that saw an onset; pressure pad + clunk
        if (ev.onsetMask != 0)
            for (int b = 0; b < kBands; ++b)
                if ((ev.onsetMask & (1u << b)) != 0)
                    randomise (tapeBandOf (b), false);
        if (ev.onset)
        {
            padEnv = std::max (padEnv, s.pad * (0.4f + 0.6f * ev.strength));
            if (s.clunk > 0.0f)
            {
                clunkEnv = 1.0f;
                clunkPh = 0.0f;
            }
        }

        // per-band modulation amplitudes (in samples) for this chunk
        const float wowC = s.wow * 12.0f * s.wowMul * (1.0f + 0.5f * s.age);
        const float flC = s.flutter * 6.0f * s.wowMul * ageFl;
        const float scC = s.scrape * 1.5f * ageFl;
        const float rmax = rampMax();
        for (int bi = 0; bi < nb; ++bi)
        {
            auto& b = band[(size_t) bi];
            const float wr = s.wowRate * b.rateMul, fr = s.flutterRate * b.flRateMul, srr = 55.0f * b.flRateMul;
            b.wowAmp = wowC * b.depthMul * cToRatio / (kTwoPi * wr) * (float) sr;
            b.flAmp = flC * b.depthMul * cToRatio / (kTwoPi * fr) * (float) sr;
            b.scAmp = scC * cToRatio / (kTwoPi * srr) * (float) sr;
            b.wowInc = wr * dt;
            b.flInc = fr * dt;
            b.scInc = srr * dt;
            // static offset: glide towards the target; reflect before the ramp runs out of range
            const float tgt = b.offTarget * s.bandOffset;
            b.offset += (tgt - b.offset) * std::min (1.0f, (float) n / (0.03f * (float) sr));
            if (b.ramp < 0.1f * rmax && b.offTarget > 0.0f) b.offTarget = -std::abs (b.offTarget);
            if (b.ramp > 0.9f * rmax && b.offTarget < 0.0f) b.offTarget = std::abs (b.offTarget);
            b.rampRate = 1.0f - std::exp2 (b.offset / 1200.0f);
            // drift: slow random delay wander
            b.driftTimer -= (float) n * dt;
            if (b.driftTimer <= 0.0f)
            {
                b.driftTimer = 1.5f + 1.5f * rng.uni();
                b.driftTarget = rng.uni();
            }
            const float dc1 = 1.0f - std::exp (-(float) n * dt / 0.8f);
            b.drift1 += (b.driftTarget - b.drift1) * dc1;
            b.drift2 += (b.drift1 - b.drift2) * dc1;
        }
        const float driftAmp = s.drift * 0.004f * (float) sr;
        const float baseD = 0.0005f * (float) sr + 2.0f;

        for (int i = 0; i < n; ++i)
        {
            float bandL[kMaxBands], bandR[kMaxBands];
            split (L[i], R[i], bandL, bandR);
            float yl = 0.0f, yr = 0.0f;
            for (int bi = 0; bi < nb; ++bi)
            {
                auto& b = band[(size_t) bi];
                b.wowPh += b.wowInc; b.wowPh -= std::floor (b.wowPh);
                b.flPh += b.flInc; b.flPh -= std::floor (b.flPh);
                b.scPh += b.scInc; b.scPh -= std::floor (b.scPh);
                b.ramp = clamp (b.ramp + b.rampRate, 0.0f, rmax);
                const float d = baseD + b.ramp + b.wowAmp * (1.0f + sinCycle (b.wowPh)) + b.flAmp * (1.0f + sinCycle (b.flPh))
                              + b.scAmp * (1.0f + sinCycle (b.scPh)) + driftAmp * b.drift2;
                b.line[0].push (bandL[bi]);
                b.line[1].push (bandR[bi]);
                yl += b.line[0].read (d);
                yr += b.line[1].read (d);
            }
            L[i] = yl;
            R[i] = yr;
        }

        // ---- speed / pitch (crossfaded in when used)
        const bool useSpeed = std::abs (s.speedCents) > 0.5f;
        speedFade.target = useSpeed ? 1.0f : 0.0f;
        if (useSpeed || speedFade.value > 0.0f)
        {
            const float ratio = std::exp2 (s.speedCents / 1200.0f);
            for (int i = 0; i < n; ++i)
            {
                const float g = speedFade.next();
                const float sl = shifter[0].process (L[i], ratio), srt = shifter[1].process (R[i], ratio);
                L[i] += g * (sl - L[i]);
                R[i] += g * (srt - R[i]);
            }
        }
        else
        {
            for (int i = 0; i < n; ++i)
            {
                shifter[0].process (L[i], 1.0f);
                shifter[1].process (R[i], 1.0f);
            }
        }

        // ---- head bump, saturation, compression, bandwidth, pad, age, noises
        const float k = 1.0f + 3.0f * s.saturation;
        const float bias = 0.12f * s.saturation;
        const float biasOut = fastTanh (bias);
        const float ratio = 1.0f + 3.0f * s.comp;
        const float thr = dbToGain (-20.0f);
        const float cA = onePoleCoef (15.0f, sr), cR = onePoleCoef (200.0f, sr);
        const float makeup = dbToGain (4.0f * s.comp);
        const float padDecay = std::exp (-(float) n / (0.04f * (float) sr));
        const float padHz = 20000.0f * std::exp2 (-4.0f * padEnv);
        pad[0].setup (padHz, sr);
        pad[1].setup (padHz, sr);
        padEnv *= padDecay;

        // age: level instability + dropouts
        lvlTimer -= (float) n * dt;
        if (lvlTimer <= 0.0f)
        {
            lvlTimer = 0.3f + 0.7f * rng.uni();
            lvlTarget = rng.bi();
        }
        lvlRand += (lvlTarget - lvlRand) * std::min (1.0f, (float) n * dt / 0.4f);
        const float lvlGain = dbToGain (s.age * 1.5f * lvlRand);
        if (s.age > 0.6f && dropLeft <= 0.0f && rng.uni() < (s.age - 0.6f) * 3.0f * (float) n * dt)
        {
            dropLeft = 0.04f + 0.11f * rng.uni();
            dropTarget = dbToGain (-6.0f - 14.0f * rng.uni() * (s.age - 0.6f) / 0.4f);
        }
        if (dropLeft > 0.0f)
        {
            dropLeft -= (float) n * dt;
            if (dropLeft <= 0.0f)
                dropTarget = 1.0f;
        }
        const float dropC = 1.0f - std::exp (-dt / 0.012f);

        const float hissG = s.hiss * 0.02f;
        const float humG = s.hum * 0.012f;
        const float motorG = s.motor * 0.03f;
        const float clunkG = s.clunk * 0.15f;
        const float clunkDecay = std::exp (-1.0f / (0.045f * (float) sr));
        const float humInc = s.humHz * dt;

        for (int i = 0; i < n; ++i)
        {
            dropEnv += (dropTarget - dropEnv) * dropC;
            float in[2] = { L[i], R[i] };
            float det = std::max (std::abs (in[0]), std::abs (in[1]));
            compEnv = det > compEnv ? det + (compEnv - det) * cA : det + (compEnv - det) * cR;
            float cg = 1.0f;
            if (s.comp > 0.001f && compEnv > thr)
                cg = std::pow (compEnv / thr, 1.0f / ratio - 1.0f);
            cg *= makeup * lvlGain * dropEnv;
            for (int c = 0; c < 2; ++c)
            {
                float x = bump[c].process (in[c]);
                if (s.saturation > 0.001f)
                    x = (adaa (k * x + bias, c) - biasOut) / k;
                x = dc[c].process (x);
                x *= cg;
                x = lp2[c].process (lp1[c].process (x));
                x = pad[c].lp (x);
                in[c] = x;
            }
            // noises
            float nz = 0.0f;
            if (hissG > 0.0f)
                nz += hissG * hissHp.hp (rng.bi());
            if (humG > 0.0f)
            {
                humPh += humInc;
                humPh -= std::floor (humPh);
                nz += humG * (sinCycle (humPh) + 0.5f * sinCycle (2.0f * humPh) + 0.3f * sinCycle (3.0f * humPh) + 0.15f * sinCycle (5.0f * humPh));
            }
            if (motorG > 0.0f)
            {
                motorPh += 7.3f * dt;
                motorPh -= std::floor (motorPh);
                whinePh += (1130.0f + 6.0f * sinCycle (motorPh)) * dt;
                whinePh -= std::floor (whinePh);
                nz += motorG * (motorLp.lp (rng.bi()) * 3.0f * (1.0f + 0.4f * sinCycle (motorPh)) + 0.01f * sinCycle (whinePh));
            }
            if (clunkG > 0.0f && clunkEnv > 1.0e-4f)
            {
                clunkPh += 95.0f * dt;
                nz += clunkG * clunkEnv * (sinCycle (clunkPh) + (clunkEnv > 0.75f ? 0.6f * rng.bi() : 0.0f));
                clunkEnv *= clunkDecay;
            }
            L[i] = in[0] + nz;
            R[i] = in[1] + nz * 0.97f;
        }
    }

    float rampMax() const noexcept { return 0.006f * (float) sr; }

private:
    struct Band
    {
        std::array<DelayLine, 2> line;
        std::array<Biquad, 4> lp, hp; // crossover filters (LR4 = 2 x Butterworth) per channel: [ch*2 + stage]
        float wowPh = 0, flPh = 0, scPh = 0;
        float wowInc = 0, flInc = 0, scInc = 0, wowAmp = 0, flAmp = 0, scAmp = 0;
        float rateMul = 1, flRateMul = 1, depthMul = 1;
        float offset = 0, offTarget = 0, ramp = 0, rampRate = 0;
        float driftTimer = 0, driftTarget = 0.5f, drift1 = 0.5f, drift2 = 0.5f;
    };

    void randomise (int bi, bool initial) noexcept
    {
        auto& b = band[(size_t) bi];
        b.rateMul = 0.8f + 0.4f * rng.uni();
        b.flRateMul = 0.85f + 0.3f * rng.uni();
        b.depthMul = 0.7f + 0.6f * rng.uni();
        float o = 0.25f + 0.75f * rng.uni();
        // move away from the nearer end of the ramp range
        o = b.ramp < 0.5f * rampMax() ? -o : o;
        b.offTarget = o;
        if (initial)
        {
            b.wowPh = rng.uni();
            b.flPh = rng.uni();
            b.scPh = rng.uni();
            b.driftTimer = rng.uni();
        }
    }

    int tapeBandOf (int analysisBand) const noexcept
    {
        const float hz = kBandCentre[analysisBand];
        int b = 0;
        while (b < nb - 1 && hz >= xover[(size_t) b])
            ++b;
        return b;
    }

    void configure (const Settings& s) noexcept
    {
        const int want = std::clamp (s.bands, 1, kMaxBands);
        if (want != lastBands)
        {
            lastBands = want;
            nb = want;
            static const float tables[4][3] = { { 0, 0, 0 }, { 700, 0, 0 }, { 350, 1500, 0 }, { 250, 800, 2500 } };
            for (int i = 0; i < 3; ++i)
                xover[(size_t) i] = tables[nb - 1][i];
            for (int bi = 0; bi < nb - 1; ++bi)
            {
                auto& b = band[(size_t) bi];
                const auto lpc1 = BiquadCoefs::lowPass (xover[(size_t) bi], 0.7071, sr);
                const auto hpc1 = BiquadCoefs::highPass (xover[(size_t) bi], 0.7071, sr);
                for (int c = 0; c < 2; ++c)
                {
                    b.lp[(size_t) c * 2].c = lpc1;
                    b.lp[(size_t) c * 2 + 1].c = lpc1;
                    b.hp[(size_t) c * 2].c = hpc1;
                    b.hp[(size_t) c * 2 + 1].c = hpc1;
                }
            }
        }
        const float tone = clamp (s.toneHz * s.hfMul * (1.0f - 0.6f * s.age), 1000.0f, (float) sr * 0.45f);
        if (std::abs (tone - lastTone) > lastTone * 0.003f)
        {
            lastTone = tone;
            const auto a = BiquadCoefs::lowPass (tone, 0.5412, sr), b = BiquadCoefs::lowPass (tone, 1.3066, sr);
            for (int c = 0; c < 2; ++c)
            {
                lp1[c].c = a;
                lp2[c].c = b;
            }
        }
        if (std::abs (s.headBump - lastBump) > 0.01f)
        {
            lastBump = s.headBump;
            const auto c = BiquadCoefs::peaking (100.0, 1.0, s.headBump, sr);
            bump[0].c = c;
            bump[1].c = c;
        }
        motorLp.setup (45.0f, sr);
        hissHp.setup (900.0f, sr);
    }

    /** Splits into nb bands with a chain of LR4 crossovers. */
    void split (float l, float r, float* bl, float* br) noexcept
    {
        float rest[2] = { l, r };
        for (int bi = 0; bi < nb - 1; ++bi)
        {
            auto& b = band[(size_t) bi];
            for (int c = 0; c < 2; ++c)
            {
                const float x = rest[c];
                const float lo = b.lp[(size_t) c * 2 + 1].process (b.lp[(size_t) c * 2].process (x));
                const float hi = b.hp[(size_t) c * 2 + 1].process (b.hp[(size_t) c * 2].process (x));
                (c == 0 ? bl : br)[bi] = lo;
                rest[c] = hi;
            }
        }
        bl[nb - 1] = rest[0];
        br[nb - 1] = rest[1];
    }

    /** First-order antiderivative anti-aliased tanh. */
    float adaa (float x, int c) noexcept
    {
        const float x1 = sx1[c];
        sx1[c] = x;
        const float d = x - x1;
        if (std::abs (d) < 1.0e-4f)
            return fastTanh (0.5f * (x + x1));
        return (logCosh (x) - logCosh (x1)) / d;
    }
    static float logCosh (float x) noexcept
    {
        const float a = std::abs (x);
        return a > 9.0f ? a - 0.693147f : std::log (std::cosh (x));
    }

    double sr = 48000.0;
    std::array<Band, kMaxBands> band;
    std::array<float, 3> xover {};
    int nb = 1, lastBands = -1;
    float lastTone = -1.0f, lastBump = -100.0f;
    GrainShifter shifter[2];
    Fader speedFade;
    Biquad bump[2], lp1[2], lp2[2];
    OnePole pad[2], motorLp, hissHp;
    DcBlocker dc[2];
    float sx1[2] {};
    Rng rng;
    float compEnv = 0, padEnv = 0, clunkEnv = 0, clunkPh = 0, humPh = 0, motorPh = 0, whinePh = 0;
    float dropEnv = 1, dropTarget = 1, dropLeft = 0, lvlRand = 0, lvlTarget = 0, lvlTimer = 0;
};
} // namespace mellonie::dsp
