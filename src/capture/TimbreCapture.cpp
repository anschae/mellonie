#include "capture/TimbreCapture.h"
#include <juce_dsp/juce_dsp.h>
#include "dsp/EnvelopeShape.h"

namespace mellonie
{
namespace
{
float median (std::vector<float> v, float def)
{
    if (v.empty())
        return def;
    std::sort (v.begin(), v.end());
    return v[v.size() / 2];
}

/** YIN pitch estimate. Returns f0 (0 = unvoiced) and writes the aperiodicity (0 = periodic). */
float yin (const float* x, int n, double sr, float& aperiodicity)
{
    const int maxTau = std::min (n / 2, (int) (sr / 45.0));
    const int minTau = std::max (2, (int) (sr / 2000.0));
    std::vector<float> d ((size_t) maxTau + 1, 0.0f);
    for (int tau = 1; tau <= maxTau; ++tau)
    {
        double s = 0.0;
        for (int i = 0; i < n / 2; ++i)
        {
            const float df = x[i] - x[i + tau];
            s += (double) df * df;
        }
        d[(size_t) tau] = (float) s;
    }
    // cumulative mean normalised difference
    std::vector<float> c ((size_t) maxTau + 1, 1.0f);
    double run = 0.0;
    for (int tau = 1; tau <= maxTau; ++tau)
    {
        run += d[(size_t) tau];
        c[(size_t) tau] = run > 0.0 ? (float) (d[(size_t) tau] * tau / run) : 1.0f;
    }
    int best = -1;
    for (int tau = minTau; tau < maxTau; ++tau)
        if (c[(size_t) tau] < 0.15f)
        {
            while (tau + 1 < maxTau && c[(size_t) tau + 1] < c[(size_t) tau])
                ++tau;
            best = tau;
            break;
        }
    if (best < 0)
    {
        best = (int) (std::min_element (c.begin() + minTau, c.end()) - c.begin());
        aperiodicity = c[(size_t) best];
        if (aperiodicity > 0.35f)
            return 0.0f;
    }
    aperiodicity = c[(size_t) best];
    // parabolic interpolation
    float t = (float) best;
    if (best > 1 && best < maxTau)
    {
        const float a = c[(size_t) best - 1], b = c[(size_t) best], cc = c[(size_t) best + 1];
        const float den = a - 2.0f * b + cc;
        if (std::abs (den) > 1.0e-9f)
            t += 0.5f * (a - cc) / den;
    }
    return (float) (sr / t);
}
} // namespace

bool TimbreCapture::analyseSignal (const float* x, int n, double sr, Accum& acc)
{
    if (n < (int) (0.3 * sr))
        return false;

    // ---- level envelope (10 ms windows, 5 ms hop)
    const int eh = std::max (1, (int) (0.005 * sr)), ew = 2 * eh;
    std::vector<float> env;
    for (int i = 0; i + ew <= n; i += eh)
    {
        double s = 0.0;
        for (int k = 0; k < ew; ++k)
            s += (double) x[i + k] * x[i + k];
        env.push_back ((float) std::sqrt (s / ew));
    }
    if (env.empty())
        return false;
    const float mx = *std::max_element (env.begin(), env.end());
    if (mx < 1.0e-5f)
        return false;
    int i10 = 0, i90 = 0;
    while (i10 < (int) env.size() && env[(size_t) i10] < 0.1f * mx) ++i10;
    i90 = i10;
    while (i90 < (int) env.size() && env[(size_t) i90] < 0.9f * mx) ++i90;
    acc.attacks.push_back ((float) (i90 - i10) * 5.0f);
    int last = (int) env.size() - 1;
    while (last > i90 && env[(size_t) last] < 0.35f * mx) --last;
    const int s0 = std::min (last, i90 + 10); // 50 ms after the attack
    if (last - s0 < 20)                       // need >= 100 ms of steady state
        return false;
    std::vector<float> steady (env.begin() + s0, env.begin() + last + 1);
    const float steadyLevel = median (steady, mx);
    // release: last frame above 0.7 x steady level -> first frame below 0.1 x
    int rs = (int) env.size() - 1;
    while (rs > s0 && env[(size_t) rs] < 0.7f * steadyLevel) --rs;
    int re = rs;
    while (re < (int) env.size() && env[(size_t) re] >= 0.1f * steadyLevel) ++re;
    if (re < (int) env.size())
        acc.releases.push_back ((float) (re - rs) * 0.005f);

    // ---- STFT over the steady part
    const int order = sr > 50000.0 ? 13 : 12;
    const int N = 1 << order, hop = N / 4;
    juce::dsp::FFT fft (order);
    std::vector<std::complex<float>> a ((size_t) N), b ((size_t) N);
    std::vector<float> win ((size_t) N), L ((size_t) N), E ((size_t) N);
    for (int i = 0; i < N; ++i)
        win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * 3.14159265f * (float) i / (float) N);
    const double binHz = sr / N;
    const int start = s0 * eh, end = std::min (n - N, last * eh);
    std::vector<float> f0track, bandE;
    for (int pos = start; pos <= end; pos += hop)
    {
        float aper = 1.0f;
        const float f0 = yin (x + pos, std::min (N, (int) (0.05 * sr) * 2), sr, aper);
        for (int i = 0; i < N; ++i)
            a[(size_t) i] = { x[pos + i] * win[(size_t) i], 0.0f };
        fft.perform (a.data(), b.data(), false);
        double tot = 0.0, harm = 0.0, cenNum = 0.0;
        for (int k = 0; k < N; ++k)
        {
            const float m = std::abs (b[(size_t) k]);
            L[(size_t) k] = std::log (m + 1.0e-9f);
        }
        // band energy (beating measure) and harmonic/noise split
        double be = 0.0;
        for (int k = 1; k < N / 2; ++k)
        {
            const double hz = k * binHz;
            const double p = std::norm (b[(size_t) k]);
            if (hz >= 500.0 && hz <= 3000.0)
                be += p;
            if (hz < 80.0)
                continue;
            tot += p;
            bool isHarm = false;
            if (f0 > 0.0f && aper < 0.25f)
            {
                const double h = std::round (hz / f0);
                isHarm = h >= 1.0 && std::abs (hz - h * f0) <= f0 * 0.12 + binHz;
            }
            if (isHarm)
                harm += p;
            else
                cenNum += p * hz;
        }
        if (f0 > 0.0f && aper < 0.25f)
        {
            acc.harm += harm;
            acc.noise += tot - harm;
            acc.noiseCentroidNum += cenNum;
            acc.noiseCentroidDen += tot - harm;
            f0track.push_back (f0);
            acc.f0s.push_back (f0);
        }
        bandE.push_back ((float) be);

        // true envelope: iterative cepstral smoothing (lifter below the pitch period)
        const int qc = juce::jlimit (8, N / 4, (int) (0.7 * sr / (f0 > 0.0f ? f0 : 300.0f)));
        E = L;
        for (int it = 0; it < 6; ++it)
        {
            for (int k = 0; k < N; ++k)
                a[(size_t) k] = { std::max (L[(size_t) k], E[(size_t) k]), 0.0f };
            fft.perform (a.data(), b.data(), true); // cepstrum
            for (int q = qc; q <= N - qc; ++q)
                b[(size_t) q] = {};
            fft.perform (b.data(), a.data(), false);
            for (int k = 0; k < N; ++k)
                E[(size_t) k] = a[(size_t) k].real();
        }
        // sample the envelope on the grid (dB), normalised per frame (mean 200 Hz .. 4 kHz)
        std::array<float, Accum::kGrid> g {};
        double mean = 0.0;
        int cnt = 0;
        for (int i = 0; i < Accum::kGrid; ++i)
        {
            const double hz = gridHz (i);
            const double kpos = std::min ((double) N / 2 - 2, hz / binHz);
            const int k0 = (int) kpos;
            const float t = (float) (kpos - k0);
            const float e = E[(size_t) k0] + t * (E[(size_t) k0 + 1] - E[(size_t) k0]);
            g[(size_t) i] = 8.685889f * e; // ln -> dB
            if (hz >= 200.0 && hz <= 4000.0)
            {
                mean += g[(size_t) i];
                ++cnt;
            }
        }
        mean /= std::max (1, cnt);
        for (int i = 0; i < Accum::kGrid; ++i)
            acc.envSum[(size_t) i] += g[(size_t) i] - mean;
        ++acc.envFrames;
    }

    // ---- vibrato (f0 track in cents, high-passed)
    const double frameSec = hop / sr;
    if ((int) f0track.size() * frameSec >= 0.8)
    {
        const float med = median (f0track, 100.0f);
        std::vector<float> cents;
        for (float f : f0track)
            cents.push_back (1200.0f * std::log2 (f / med));
        const int w = std::max (3, (int) (0.4 / frameSec));
        std::vector<float> hp;
        for (int i = 0; i < (int) cents.size(); ++i)
        {
            double s = 0.0;
            int c = 0;
            for (int k = std::max (0, i - w / 2); k <= std::min ((int) cents.size() - 1, i + w / 2); ++k)
            {
                s += cents[(size_t) k];
                ++c;
            }
            hp.push_back (cents[(size_t) i] - (float) (s / c));
        }
        int zc = 0;
        double ss = 0.0;
        for (size_t i = 1; i < hp.size(); ++i)
        {
            if ((hp[i - 1] < 0.0f) != (hp[i] < 0.0f))
                ++zc;
            ss += hp[i] * hp[i];
        }
        const float rate = (float) (zc * 0.5 / (hp.size() * frameSec));
        const float depth = (float) std::sqrt (2.0 * ss / std::max<size_t> (1, hp.size()));
        if (rate >= 3.0f && rate <= 9.0f && depth >= 2.0f && depth < 80.0f)
        {
            acc.vibRates.push_back (rate);
            acc.vibDepths.push_back (depth);
        }
    }

    // ---- beating (ensemble) measure: variation of the band energy around its moving average
    if (bandE.size() > 10)
    {
        double s = 0.0;
        int c = 0;
        for (size_t i = 3; i + 3 < bandE.size(); ++i)
        {
            double avg = 0.0;
            for (size_t k = i - 3; k <= i + 3; ++k)
                avg += bandE[k];
            avg /= 7.0;
            if (avg > 0.0)
            {
                const double r = std::sqrt (bandE[i] / avg) - 1.0;
                s += r * r;
                ++c;
            }
        }
        if (c > 0)
        {
            acc.beat += std::sqrt (s / c);
            ++acc.beatCount;
        }
    }
    ++acc.files;
    return true;
}

TimbreCapture::Result TimbreCapture::finish (const Accum& acc)
{
    Result r;
    if (acc.envFrames < 4)
    {
        r.message = "No usable sustained sound found. Use files with sustained notes (at least ~0.5 s).";
        return r;
    }
    r.ok = true;
    r.filesUsed = acc.files;
    float mx = -1.0e9f;
    for (int i = 0; i < Accum::kGrid; ++i)
    {
        r.hz.push_back (gridHz (i));
        r.db.push_back ((float) (acc.envSum[(size_t) i] / acc.envFrames));
        mx = std::max (mx, r.db.back());
    }
    for (auto& d : r.db)
        d -= mx;

    auto& s = r.sound;
    s = SoundData {};
    s.user = true;
    s.setFamily ("User");
    fitEnvelope (r.hz, r.db, s);
    s.numCurve = std::min (SoundData::kMaxCurve, (int) r.hz.size());
    for (int i = 0; i < s.numCurve; ++i)
    {
        s.curveHz[(size_t) i] = r.hz[(size_t) i];
        s.curveDb[(size_t) i] = r.db[(size_t) i];
    }

    // noise layer from the harmonic-to-noise ratio
    const double ratio = acc.harm + acc.noise > 0.0 ? acc.noise / (acc.harm + acc.noise) : 0.1;
    r.hnrDb = (float) (10.0 * std::log10 (std::max (1.0e-9, acc.harm) / std::max (1.0e-9, acc.noise)));
    s.noiseType = r.hnrDb < 6.0f ? NoiseType::air : NoiseType::breath;
    s.noisePartial = juce::jlimit (0.01f, 0.3f, (float) (0.5 * ratio));
    s.noiseColour = juce::jlimit (0.005f, 0.25f, (float) (0.4 * ratio));
    s.noiseBw = 200.0f;
    s.colourHz = juce::jlimit (500.0f, 8000.0f, (float) (acc.noiseCentroidDen > 0.0 ? acc.noiseCentroidNum / acc.noiseCentroidDen : 2500.0));
    s.colourQ = 0.7f;
    s.chiff = 0.0f;
    s.sharpen = r.hnrDb > 20.0f ? 0.6f : 0.35f;
    s.dynBright = 0.3f;

    // articulation
    s.attackMs = juce::jlimit (10.0f, 120.0f, median (acc.attacks, 25.0f));
    s.releaseMul = juce::jlimit (0.25f, 4.0f, median (acc.releases, 0.25f) / 0.25f);

    // vibrato / ensemble
    s.vibRate = median (acc.vibRates, 5.0f);
    s.vibDepth = juce::jlimit (0.0f, 40.0f, median (acc.vibDepths, 3.0f));
    s.vibRandom = 0.3f;
    s.vibDelayMs = 200.0f;
    const float beat = acc.beatCount > 0 ? (float) (acc.beat / acc.beatCount) : 0.0f;
    if (beat > 0.12f) { s.ensVoices = 6; s.detune = 12.0f; }
    else if (beat > 0.06f) { s.ensVoices = 3; s.detune = 8.0f; }
    else { s.ensVoices = 1; s.detune = 3.0f; }
    r.f0Median = median (acc.f0s, 0.0f);
    r.message = "Analysed " + juce::String (acc.files) + " file(s): " + juce::String (s.numFormants) + " resonances, HNR "
              + juce::String (r.hnrDb, 1) + " dB" + (acc.vibRates.empty() ? juce::String() : ", vibrato " + juce::String (s.vibRate, 1) + " Hz")
              + ", " + juce::String (s.ensVoices) + " voice(s).";
    return r;
}

void TimbreCapture::fitEnvelope (const std::vector<float>& hz, const std::vector<float>& db, SoundData& s)
{
    const int n = (int) hz.size();
    if (n < 4)
        return;
    // tilt: regression of dB over log2(f) between 200 Hz and 6 kHz
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    int c = 0;
    for (int i = 0; i < n; ++i)
        if (hz[(size_t) i] >= 200.0f && hz[(size_t) i] <= 6000.0f)
        {
            const double x = std::log2 (hz[(size_t) i] / 1000.0);
            sx += x; sy += db[(size_t) i]; sxx += x * x; sxy += x * db[(size_t) i];
            ++c;
        }
    double slope = c > 1 ? (c * sxy - sx * sy) / std::max (1.0e-9, c * sxx - sx * sx) : -6.0;
    double icpt = c > 0 ? (sy - slope * sx) / c : 0.0;
    s.tilt = (float) juce::jlimit (-24.0, 12.0, slope);

    const float mx = *std::max_element (db.begin(), db.end());
    // low cut: first point (from below) within 20 dB of the low-mid maximum
    float lowMax = -200.0f;
    for (int i = 0; i < n; ++i)
        if (hz[(size_t) i] >= 100.0f && hz[(size_t) i] <= 1000.0f)
            lowMax = std::max (lowMax, db[(size_t) i]);
    int lo = 0;
    while (lo < n - 1 && db[(size_t) lo] < lowMax - 20.0f)
        ++lo;
    s.lowCut = juce::jlimit (30.0f, 800.0f, hz[(size_t) lo] * 0.8f);
    int hi = n - 1;
    while (hi > 0 && db[(size_t) hi] < mx - 30.0f)
        --hi;
    s.hfCap = juce::jlimit (1500.0f, 18000.0f, hz[(size_t) hi] * 1.2f);

    // residual peaks -> resonances
    std::vector<float> res ((size_t) n);
    for (int i = 0; i < n; ++i)
        res[(size_t) i] = db[(size_t) i] - (float) (icpt + slope * std::log2 (hz[(size_t) i] / 1000.0));
    std::vector<float> sm = res;
    for (int i = 1; i < n - 1; ++i)
        sm[(size_t) i] = 0.25f * res[(size_t) i - 1] + 0.5f * res[(size_t) i] + 0.25f * res[(size_t) i + 1];
    struct Pk { int i; float h; };
    std::vector<Pk> peaks;
    for (int i = 1; i < n - 1; ++i)
        if (sm[(size_t) i] > 2.5f && sm[(size_t) i] >= sm[(size_t) i - 1] && sm[(size_t) i] >= sm[(size_t) i + 1]
            && hz[(size_t) i] > s.lowCut * 1.2f && hz[(size_t) i] < s.hfCap * 0.9f)
            peaks.push_back ({ i, sm[(size_t) i] });
    std::sort (peaks.begin(), peaks.end(), [] (const Pk& a, const Pk& b) { return a.h > b.h; });
    s.numFormants = 0;
    for (const auto& p : peaks)
    {
        if (s.numFormants >= 6)
            break;
        bool farEnough = true;
        for (int k = 0; k < s.numFormants; ++k)
        {
            const float ratio = hz[(size_t) p.i] / s.formants[(size_t) k].f;
            if (ratio < 1.25f && ratio > 0.8f)
                farEnough = false;
        }
        if (! farEnough)
            continue;
        int a = p.i, b = p.i;
        while (a > 0 && sm[(size_t) a] > p.h * 0.5f) --a;
        while (b < n - 1 && sm[(size_t) b] > p.h * 0.5f) ++b;
        const float bw = std::max (1.0f, hz[(size_t) b] - hz[(size_t) a]);
        auto& f = s.formants[(size_t) s.numFormants++];
        f.f = hz[(size_t) p.i];
        f.g = p.h;
        f.q = juce::jlimit (0.5f, 8.0f, f.f / bw);
    }

    // refine gains and tilt against the real cascade response
    dsp::EnvelopeShape shape;
    shape.prepare (48000.0);
    auto refDb = [] (float f) { return f <= 200.0f ? 0.0f : kRefTiltDbPerOct * std::log2 (f / 200.0f); };
    for (int it = 0; it < 10; ++it)
    {
        shape.build (s, 0.0f, 0.0f);
        std::vector<float> err ((size_t) n);
        double mean = 0;
        int m = 0;
        for (int i = 0; i < n; ++i)
        {
            err[(size_t) i] = db[(size_t) i] - (shape.responseDb (hz[(size_t) i]) + refDb (hz[(size_t) i]));
            if (hz[(size_t) i] >= 200.0f && hz[(size_t) i] <= 6000.0f)
            {
                mean += err[(size_t) i];
                ++m;
            }
        }
        mean /= std::max (1, m);
        // tilt correction from the slope of the error
        double ex = 0, ey = 0, exx = 0, exy = 0;
        int ec = 0;
        for (int i = 0; i < n; ++i)
            if (hz[(size_t) i] >= 200.0f && hz[(size_t) i] <= 6000.0f)
            {
                const double x = std::log2 (hz[(size_t) i] / 1000.0);
                ex += x; ey += err[(size_t) i]; exx += x * x; exy += x * err[(size_t) i];
                ++ec;
            }
        const double es = ec > 1 ? (ec * exy - ex * ey) / std::max (1.0e-9, ec * exx - ex * ex) : 0.0;
        s.tilt = (float) juce::jlimit (-24.0, 12.0, s.tilt + 0.6 * es);
        for (int k = 0; k < s.numFormants; ++k)
        {
            auto& f = s.formants[(size_t) k];
            int best = 0;
            for (int i = 1; i < n; ++i)
                if (std::abs (std::log (hz[(size_t) i] / f.f)) < std::abs (std::log (hz[(size_t) best] / f.f)))
                    best = i;
            f.g = juce::jlimit (-24.0f, 24.0f, f.g + 0.6f * (err[(size_t) best] - (float) mean));
        }
    }
}

TimbreCapture::Result TimbreCapture::analyse (const juce::Array<juce::File>& files, std::function<void (float)> progress)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    Accum acc;
    int idx = 0;
    juce::StringArray skipped;
    for (const auto& f : files)
    {
        if (progress)
            progress ((float) idx / (float) std::max (1, files.size()));
        ++idx;
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
        if (reader == nullptr)
        {
            skipped.add (f.getFileName());
            continue;
        }
        const int len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 60.0));
        juce::AudioBuffer<float> buf ((int) juce::jlimit (1u, 2u, reader->numChannels), len);
        reader->read (&buf, 0, len, 0, true, buf.getNumChannels() > 1);
        std::vector<float> mono ((size_t) len);
        for (int i = 0; i < len; ++i)
        {
            float v = buf.getSample (0, i);
            if (buf.getNumChannels() > 1)
                v = 0.5f * (v + buf.getSample (1, i));
            mono[(size_t) i] = v;
        }
        if (! analyseSignal (mono.data(), len, reader->sampleRate, acc))
            skipped.add (f.getFileName());
    }
    if (progress)
        progress (1.0f);
    auto r = finish (acc);
    if (skipped.size() > 0)
        r.message << " Skipped: " << skipped.joinIntoString (", ") << ".";
    return r;
}
} // namespace mellonie
