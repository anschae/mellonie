#pragma once
// Vintage effects after the tape machine (all zero-latency, stereo in place):
//   TubeDrive -> ConsoleEq -> OptoComp -> Phaser -> Tremolo -> Rotary -> TapeEcho
// Every unit has its own on/off crossfade (no clicks); the echo keeps its
// repeats ringing when switched off (only its input is faded).

#include "dsp/Biquad.h"
#include "dsp/Common.h"

namespace mellonie::dsp
{
// ===========================================================================
/** Warm tube saturation: asymmetric (biased) tanh with first-order ADAA, level
    compensated, a touch of program-dependent "sag" and a warm top-end roll-off. */
class TubeDrive
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        fade.setup (15.0f, sr);
        for (int c = 0; c < 2; ++c)
        {
            dc[c].setup (sr);
            dc[c].reset();
            pre[c].reset();
            post[c].reset();
            x1[c] = 0.0f;
        }
        lastWarmth = -1.0f;
        env = 0.0f;
    }

    void process (float* L, float* R, int n, bool on, float drive, float warmth, float outDb) noexcept
    {
        fade.target = on ? 1.0f : 0.0f;
        if (! on && fade.value <= 0.0f)
            return;
        if (std::abs (warmth - lastWarmth) > 1.0e-3f)
        {
            lastWarmth = warmth;
            // pre-emphasis: slightly less bass into the tube (keeps lows clean), post: warm roll-off
            const auto pc = BiquadCoefs::lowShelf (180.0, 0.6, -3.0 * warmth, sr);
            const auto qc = BiquadCoefs::lowPass (16000.0 - 9000.0 * warmth, 0.6, sr);
            for (int c = 0; c < 2; ++c)
            {
                pre[c].c = pc;
                post[c].c = qc;
            }
        }
        const float k = dbToGain (26.0f * drive);           // up to +26 dB into the tube
        const float bias0 = 0.08f + 0.32f * warmth;          // even harmonics
        const float makeup = dbToGain (outDb);
        const float envC = onePoleCoef (60.0f, sr);
        for (int i = 0; i < n; ++i)
        {
            const float g = fade.next();
            float* ch[2] = { L + i, R + i };
            const float a = 0.5f * (std::abs (*ch[0]) + std::abs (*ch[1])) * k;
            env = a + (env - a) * envC;
            const float bias = bias0 * (1.0f - 0.5f * std::min (1.0f, env)); // sag: bias shifts with level
            const float sech2 = 1.0f - fastTanh (bias) * fastTanh (bias);
            const float comp = 1.0f / std::pow (k * sech2, 0.85f);           // ~level-compensated
            for (int c = 0; c < 2; ++c)
            {
                const float dry = *ch[c];
                float x = pre[c].process (dry) * k + bias;
                float y = adaa (x, c) - fastTanh (bias);
                y = post[c].process (dc[c].process (y * comp)) * makeup;
                *ch[c] = dry + g * (y - dry);
            }
        }
    }

private:
    float adaa (float x, int c) noexcept
    {
        const float xp = x1[c];
        x1[c] = x;
        const float d = x - xp;
        if (std::abs (d) < 1.0e-4f)
            return fastTanh (0.5f * (x + xp));
        return (logCosh (x) - logCosh (xp)) / d;
    }
    static float logCosh (float x) noexcept
    {
        const float a = std::abs (x);
        return a > 9.0f ? a - 0.693147f : std::log (std::cosh (x));
    }
    double sr = 48000.0;
    Fader fade;
    Biquad pre[2], post[2];
    DcBlocker dc[2];
    float x1[2] {};
    float lastWarmth = -1.0f, env = 0.0f;
};

// ===========================================================================
/** Program EQ in the style of 1950s/60s tube equalisers: low boost and low
    attenuation (the classic simultaneous boost/cut), presence, air. */
class ConsoleEq
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        fade.setup (15.0f, sr);
        for (auto& b : bq)
            b.reset();
        last = {};
        last[0] = -100.0f;
    }

    void process (float* L, float* R, int n, bool on, int lowFreq, float boost, float atten, float high, float air) noexcept
    {
        fade.target = on ? 1.0f : 0.0f;
        if (! on && fade.value <= 0.0f)
            return;
        const std::array<float, 5> now { (float) lowFreq, boost, atten, high, air };
        if (now != last)
        {
            last = now;
            static const double freqs[] = { 30.0, 60.0, 100.0 };
            const double f = freqs[std::clamp (lowFreq, 0, 2)];
            // boost: broad resonant shelf; attenuation: shelf a little higher -> dip above the bump
            const BiquadCoefs c[4] = { BiquadCoefs::lowShelf (f, 0.9, boost, sr), BiquadCoefs::lowShelf (f * 1.6, 0.5, -atten, sr),
                                       BiquadCoefs::peaking (6000.0, 0.7, high, sr), BiquadCoefs::highShelf (16000.0, 0.5, air, sr) };
            for (int k = 0; k < 4; ++k)
            {
                bq[(size_t) k].c = c[k];
                bq[(size_t) k + 4].c = c[k];
            }
        }
        for (int i = 0; i < n; ++i)
        {
            const float g = fade.next();
            float l = L[i], r = R[i];
            for (int k = 0; k < 4; ++k)
            {
                l = bq[(size_t) k].process (l);
                r = bq[(size_t) k + 4].process (r);
            }
            L[i] += g * (l - L[i]);
            R[i] += g * (r - R[i]);
        }
    }

private:
    double sr = 48000.0;
    Fader fade;
    std::array<Biquad, 8> bq;
    std::array<float, 5> last {};
};

// ===========================================================================
/** Opto compressor: soft knee, ~3:1, fast attack, two-stage program-dependent
    release (fast part + slow "memory" part, like an electro-optical cell). */
class OptoComp
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        fade.setup (15.0f, sr);
        envFast = envSlow = 0.0f;
        gr = 1.0f;
    }

    void process (float* L, float* R, int n, bool on, float peak, float gainDb) noexcept
    {
        fade.target = on ? 1.0f : 0.0f;
        if (! on && fade.value <= 0.0f)
            return;
        const float thrDb = -8.0f - 34.0f * peak;
        const float atk = onePoleCoef (10.0f, sr);
        const float relFast = onePoleCoef (60.0f, sr), relSlow = onePoleCoef (1500.0f, sr);
        const float makeup = dbToGain (gainDb);
        for (int i = 0; i < n; ++i)
        {
            const float g = fade.next();
            const float a = std::max (std::abs (L[i]), std::abs (R[i]));
            envFast = a > envFast ? a + (envFast - a) * atk : a + (envFast - a) * relFast;
            envSlow = a > envSlow ? a + (envSlow - a) * onePoleCoef (300.0f, sr) : a + (envSlow - a) * relSlow;
            const float e = std::max (envFast, 0.7f * envSlow);
            const float over = gainToDb (e + 1.0e-9f) - thrDb;
            // soft knee (6 dB), ratio 3:1
            float red = 0.0f;
            if (over > 3.0f) red = over * (1.0f - 1.0f / 3.0f);
            else if (over > -3.0f) red = (over + 3.0f) * (over + 3.0f) / 12.0f * (1.0f - 1.0f / 3.0f);
            const float target = dbToGain (-red);
            gr += (target - gr) * (target < gr ? 0.2f : 0.002f);
            const float wg = gr * makeup;
            L[i] += g * (L[i] * wg - L[i]);
            R[i] += g * (R[i] * wg - R[i]);
        }
    }

    float gainReductionDb() const noexcept { return -gainToDb (gr); }

private:
    double sr = 48000.0;
    Fader fade;
    float envFast = 0, envSlow = 0, gr = 1.0f;
};

// ===========================================================================
/** 4/6-stage first-order allpass phaser with feedback; 50/50 mix (classic notches). */
class Phaser
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        fade.setup (20.0f, sr);
        reset();
    }
    void reset() noexcept
    {
        for (auto& s : st)
            s.fill (0.0f);
        fb[0] = fb[1] = 0.0f;
        ph = 0.0f;
    }

    void process (float* L, float* R, int n, bool on, float rate, float depth, float feedback, int stages, float spread) noexcept
    {
        fade.target = on ? 1.0f : 0.0f;
        if (! on && fade.value <= 0.0f)
            return;
        const int ns = stages == 1 ? 6 : 4;
        const float inc = rate / (float) sr;
        const float lo = 160.0f, hi = 160.0f * std::exp2 (1.0f + 3.6f * depth);
        for (int i = 0; i < n; ++i)
        {
            const float g = fade.next();
            ph += inc;
            ph -= std::floor (ph);
            float* io[2] = { L + i, R + i };
            for (int c = 0; c < 2; ++c)
            {
                float p = ph + (c == 1 ? 0.25f * spread : 0.0f);
                p -= std::floor (p);
                // triangle-ish (smoothed) sweep, exponential in frequency
                const float tri = 0.5f - 0.5f * std::cos (kTwoPi * p);
                const float f = lo * std::pow (hi / lo, tri);
                const float t = std::tan (kPi * std::min (f, (float) sr * 0.45f) / (float) sr);
                const float a = (t - 1.0f) / (t + 1.0f);
                const float dry = *io[c];
                float x = dry + feedback * fb[c];
                for (int k = 0; k < ns; ++k)
                {
                    // first-order allpass: y = a*x + s; s = x - a*y
                    const float y = a * x + st[(size_t) c][(size_t) k];
                    st[(size_t) c][(size_t) k] = x - a * y;
                    x = y;
                }
                fb[c] = sanitize (x);
                const float wet = 0.5f * (dry + x);
                *io[c] = dry + g * (wet - dry);
            }
        }
    }

private:
    double sr = 48000.0;
    Fader fade;
    std::array<std::array<float, 6>, 2> st {};
    float fb[2] {}, ph = 0.0f;
};

// ===========================================================================
/** Opto-style amp tremolo: sine LFO through an asymmetric "light cell" lag. */
class Tremolo
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        fade.setup (20.0f, sr);
        ph = 0.0f;
        cell = 0.0f;
    }

    void process (float* L, float* R, int n, bool on, float rateHz, float depth) noexcept
    {
        fade.target = on ? 1.0f : 0.0f;
        if (! on && fade.value <= 0.0f)
            return;
        const float inc = rateHz / (float) sr;
        const float up = onePoleCoef (4.0f, sr), down = onePoleCoef (12.0f, sr);
        for (int i = 0; i < n; ++i)
        {
            const float g = fade.next();
            ph += inc;
            ph -= std::floor (ph);
            const float lfo = 0.5f + 0.5f * sinCycle (ph);
            cell = lfo > cell ? lfo + (cell - lfo) * up : lfo + (cell - lfo) * down;
            const float gain = 1.0f - depth * cell * g;
            L[i] *= gain;
            R[i] *= gain;
        }
    }

private:
    double sr = 48000.0;
    Fader fade;
    float ph = 0.0f, cell = 0.0f;
};

// ===========================================================================
/** Rotary speaker: tube drive -> 800 Hz crossover -> horn (Doppler + directivity,
    fast inertia) and drum (mostly amplitude, slow inertia, counter-rotating) ->
    two microphones (stereo spread). Speed changes ramp like the real motors. */
class Rotary
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        fade.setup (25.0f, sr);
        hornLine.prepare ((int) (0.004 * sr) + 8);
        drumLine.prepare ((int) (0.004 * sr) + 8);
        const auto lp = BiquadCoefs::lowPass (800.0, 0.7071, sr), hp = BiquadCoefs::highPass (800.0, 0.7071, sr);
        lp1.c = lp2.c = lp;
        hp1.c = hp2.c = hp;
        cab.c = BiquadCoefs::lowPass (6500.0, 0.7, sr);
        lp1.reset(); lp2.reset(); hp1.reset(); hp2.reset(); cab.reset();
        hornHz = 0.8f;
        drumHz = 0.67f;
        hornPh = drumPh = 0.0f;
        hornLine.clear();
        drumLine.clear();
    }

    void process (float* L, float* R, int n, bool on, bool fast, float drive, float spread, float mix) noexcept
    {
        fade.target = on ? 1.0f : 0.0f;
        if (! on && fade.value <= 0.0f)
            return;
        const float hornT = fast ? 6.8f : 0.8f, drumT = fast ? 5.9f : 0.67f;
        const float dt = 1.0f / (float) sr;
        const float hornC = 1.0f - std::exp (-dt / (fast ? 0.6f : 1.0f));
        const float drumC = 1.0f - std::exp (-dt / (fast ? 3.0f : 4.5f));
        const float k = 1.0f + 6.0f * drive;
        const float hornDepth = 0.00045f * (float) sr, drumDepth = 0.00018f * (float) sr;
        const float micA = kPi * 0.5f * spread; // angle between the microphones
        for (int i = 0; i < n; ++i)
        {
            const float g = fade.next();
            hornHz += (hornT - hornHz) * hornC;
            drumHz += (drumT - drumHz) * drumC;
            hornPh += hornHz * dt; hornPh -= std::floor (hornPh);
            drumPh -= drumHz * dt; drumPh -= std::floor (drumPh); // counter-rotating
            float x = 0.5f * (L[i] + R[i]);
            x = fastTanh (k * x) / std::sqrt (k);
            const float lo = lp2.process (lp1.process (x));
            const float hi = cab.process (hp2.process (hp1.process (x)));
            hornLine.push (hi);
            drumLine.push (lo);
            float out[2];
            for (int m = 0; m < 2; ++m)
            {
                const float off = (m == 0 ? -micA : micA) / kTwoPi;
                const float hp = hornPh + off, dp = drumPh + off;
                // horn: Doppler (path length) + directivity (louder when facing the mic)
                const float hs = sinCycle (hp), hc = sinCycle (hp + 0.25f);
                const float hornOut = hornLine.readLinear (2.0f + hornDepth * (1.0f + hs)) * (0.62f + 0.38f * hc);
                const float drumOut = drumLine.readLinear (2.0f + drumDepth * (1.0f + sinCycle (dp))) * (0.8f + 0.2f * sinCycle (dp + 0.25f));
                out[m] = (hornOut + drumOut) * 0.95f;
            }
            const float wl = L[i] + mix * (out[0] - L[i]);
            const float wr = R[i] + mix * (out[1] - R[i]);
            L[i] += g * (wl - L[i]);
            R[i] += g * (wr - R[i]);
        }
    }

private:
    double sr = 48000.0;
    Fader fade;
    DelayLine hornLine, drumLine;
    Biquad lp1, lp2, hp1, hp2, cab;
    float hornHz = 0.8f, drumHz = 0.67f, hornPh = 0, drumPh = 0;
};

// ===========================================================================
/** Tape echo: three playback heads (1x, 2x, 3x), tape speed smoothing (pitch glide),
    wow/flutter, a tone-shaped and saturated feedback path; optional ping-pong. */
class TapeEcho
{
public:
    static constexpr float kMaxSeconds = 3.2f;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& l : line)
            l.prepare ((int) (kMaxSeconds * sr) + 16);
        sendFade.setup (20.0f, sr);
        reset();
    }
    void reset() noexcept
    {
        for (auto& l : line)
            l.clear();
        for (int c = 0; c < 2; ++c)
        {
            lp[c].reset();
            hp[c].reset();
        }
        timeS = -1.0f;
        wowPh = flPh = 0.0f;
        tail = 0.0f;
    }

    struct Settings
    {
        bool on = false;
        int heads = 0;          // index into the "echoHeads" list
        float timeMs = 320.0f;  // head 1
        float repeat = 0.4f, mix = 0.3f, tone = 0.0f, wow = 0.3f;
        bool pingPong = false;
    };

    void process (float* L, float* R, int n, const Settings& s) noexcept
    {
        sendFade.target = s.on ? 1.0f : 0.0f;
        if (! s.on && sendFade.value <= 0.0f && tail < 1.0e-6f)
            return;
        static const uint8_t headMask[] = { 1, 2, 4, 3, 6, 5, 7 };
        const uint8_t mask = headMask[std::clamp (s.heads, 0, 6)];
        int nh = 0;
        for (int h = 0; h < 3; ++h)
            nh += (mask >> h) & 1;
        const float headNorm = 1.0f / std::sqrt ((float) std::max (1, nh));
        const float lpHz = 2600.0f * std::exp2 (1.4f * s.tone), hpHz = 90.0f * std::exp2 (-0.6f * s.tone);
        for (int c = 0; c < 2; ++c)
        {
            lp[c].setup (lpHz, sr);
            hp[c].setup (hpHz, sr);
        }
        const float target = std::clamp (s.timeMs, 20.0f, 1000.0f) * 0.001f * (float) sr;
        if (timeS < 0.0f)
            timeS = target;
        const float tc = 1.0f - std::exp (-1.0f / (0.25f * (float) sr)); // tape speed inertia -> glide
        const float maxD = kMaxSeconds * (float) sr - 8.0f;
        const float wowAmp = s.wow * 0.0025f * (float) sr * 0.4f, flAmp = s.wow * 0.00025f * (float) sr;
        const float fbk = s.repeat;
        float peak = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float send = sendFade.next();
            timeS += (target - timeS) * tc;
            wowPh += 0.55f / (float) sr; wowPh -= std::floor (wowPh);
            flPh += 6.3f / (float) sr; flPh -= std::floor (flPh);
            const float mod = wowAmp * (1.0f + sinCycle (wowPh)) + flAmp * (1.0f + sinCycle (flPh));
            const float in = 0.5f * (L[i] + R[i]) * send;
            float tapL = 0.0f, tapR = 0.0f;
            for (int h = 0; h < 3; ++h)
            {
                if (((mask >> h) & 1) == 0)
                    continue;
                const float d = std::min (maxD, timeS * (float) (h + 1) + mod + 2.0f);
                if (s.pingPong)
                {
                    tapL += line[0].readLinear (d);
                    tapR += line[1].readLinear (d);
                }
                else
                {
                    const float v = line[0].readLinear (d);
                    const float pan = h == 0 ? -0.25f : (h == 1 ? 0.25f : 0.0f); // gentle head spread
                    tapL += v * (1.0f - pan);
                    tapR += v * (1.0f + pan);
                }
            }
            tapL *= headNorm;
            tapR *= headNorm;
            // feedback path: tone + tape saturation (keeps runaway echoes in check)
            auto shape = [&] (float v, int c) { return 1.2f * fastTanh (0.85f * lp[c].lp (hp[c].hp (v))); };
            if (s.pingPong)
            {
                // L line: input + repeats from R; R line: repeats from L -> alternating sides
                const float fl = shape (tapR, 0), fr = shape (tapL, 1);
                line[0].push (sanitize (in + fbk * fl));
                line[1].push (sanitize (fbk * fr));
            }
            else
            {
                const float fm = shape (0.5f * (tapL + tapR), 0);
                line[0].push (sanitize (in + fbk * fm));
                line[1].push (0.0f);
            }
            L[i] += s.mix * tapL;
            R[i] += s.mix * tapR;
            peak = std::max (peak, std::abs (tapL) + std::abs (tapR) + std::abs (in));
        }
        tail = peak;
    }

private:
    double sr = 48000.0;
    std::array<DelayLine, 2> line;
    Fader sendFade;
    OnePole lp[2], hp[2];
    float timeS = -1.0f, wowPh = 0, flPh = 0, tail = 0;
};
} // namespace mellonie::dsp
