#include "TestHelpers.h"
#include "dsp/Effects.h"
#include "dsp/Reverb.h"

using namespace testutil;
using namespace mellonie;

namespace
{
double toneLevel (const std::vector<float>& x, double hz, double sr, int start)
{
    double re = 0, im = 0;
    const int n = (int) x.size() - start;
    for (int i = start; i < (int) x.size(); ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * (i - start) / n);
        re += x[(size_t) i] * w * std::cos (2.0 * juce::MathConstants<double>::pi * hz * i / sr);
        im += x[(size_t) i] * w * std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / sr);
    }
    return 4.0 * std::sqrt (re * re + im * im) / n;
}
} // namespace

TEST_CASE ("Tube drive: warm even harmonics, roughly level-compensated, clean when off", "[effects]")
{
    const double sr = 48000.0;
    dsp::TubeDrive t;
    t.prepare (sr);
    const int n = 48000;
    std::vector<float> l ((size_t) n), r ((size_t) n), in ((size_t) n);
    for (int i = 0; i < n; ++i)
        in[(size_t) i] = l[(size_t) i] = r[(size_t) i] = 0.25f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * i / sr);
    for (int pos = 0; pos < n; pos += 32)
        t.process (l.data() + pos, r.data() + pos, 32, true, 0.6f, 0.6f, 0.0f);
    const double f1 = toneLevel (l, 220.0, sr, 4800), h2 = toneLevel (l, 440.0, sr, 4800), h3 = toneLevel (l, 660.0, sr, 4800);
    INFO ("fundamental " << f1 << " h2 " << h2 << " h3 " << h3);
    REQUIRE (h2 > f1 * 0.01);     // even harmonics present (> -40 dB)
    REQUIRE (f1 > 0.25 * 0.35);   // within ~ -9 dB of the input
    REQUIRE (f1 < 0.25 * 2.5);
    REQUIRE (allFinite (juce::AudioBuffer<float> (std::array<float*, 1> { l.data() }.data(), 1, n)));

    dsp::TubeDrive off;
    off.prepare (sr);
    std::vector<float> a = in, b = in;
    for (int pos = 0; pos < n; pos += 32)
        off.process (a.data() + pos, b.data() + pos, 32, false, 1.0f, 1.0f, 12.0f);
    REQUIRE (a == in);
}

TEST_CASE ("Tape echo: repeat time, heads, ping-pong alternates sides", "[effects]")
{
    const double sr = 48000.0;
    auto run = [&] (bool ping, int heads, float repeat)
    {
        dsp::TapeEcho e;
        e.prepare (sr);
        dsp::TapeEcho::Settings s;
        s.on = true;
        s.heads = heads;
        s.timeMs = 100.0f;
        s.repeat = repeat;
        s.mix = 1.0f;
        s.wow = 0.0f;
        s.pingPong = ping;
        const int n = (int) (0.6 * sr);
        std::vector<float> l ((size_t) n, 0.0f), r ((size_t) n, 0.0f);
        for (int i = 0; i < 48; ++i) // short burst (the feedback path band-limits)
            l[(size_t) i + 100] = r[(size_t) i + 100] = 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / sr);
        for (int pos = 0; pos < n; pos += 32)
            e.process (l.data() + pos, r.data() + pos, std::min (32, n - pos), s);
        return std::make_pair (l, r);
    };
    auto energy = [&] (const std::vector<float>& x, double t0, double t1)
    {
        double e = 0;
        for (int i = (int) (t0 * sr); i < (int) (t1 * sr); ++i)
            e += (double) x[(size_t) i] * x[(size_t) i];
        return e;
    };
    // head 1, no feedback: one echo at ~100 ms
    auto [l1, r1] = run (false, 0, 0.0f);
    REQUIRE (energy (l1, 0.095, 0.115) > 100.0 * energy (l1, 0.03, 0.09));
    REQUIRE (energy (l1, 0.195, 0.215) < 0.01 * energy (l1, 0.095, 0.115));
    // head 2 only: echo at ~200 ms
    auto [l2, r2] = run (false, 1, 0.0f);
    REQUIRE (energy (l2, 0.195, 0.215) > 100.0 * energy (l2, 0.095, 0.115));
    // ping-pong: 1st repeat left, 2nd repeat right
    auto [lp, rp] = run (true, 0, 0.7f);
    REQUIRE (energy (lp, 0.095, 0.115) > 10.0 * energy (rp, 0.095, 0.115));
    REQUIRE (energy (rp, 0.195, 0.215) > 10.0 * energy (lp, 0.195, 0.215));
}

TEST_CASE ("Spring reverb, rotary, phaser, tremolo, console stay finite and do something", "[effects]")
{
    const double sr = 48000.0;
    const int n = 96000;
    std::vector<float> l ((size_t) n, 0.0f), r ((size_t) n, 0.0f);
    juce::Random rnd (1);
    for (int i = 0; i < 4800; ++i)
        l[(size_t) i] = r[(size_t) i] = 0.4f * (rnd.nextFloat() * 2.0f - 1.0f);
    // spring
    dsp::Reverb rv;
    rv.prepare (sr);
    dsp::Reverb::Settings rs;
    rs.type = 2;
    rs.decay = 2.0f;
    std::vector<float> wl ((size_t) n), wr ((size_t) n);
    for (int pos = 0; pos < n; pos += 32)
        rv.process (l.data() + pos, r.data() + pos, wl.data() + pos, wr.data() + pos, 32, rs);
    double tail = 0, late = 0;
    for (int i = 9600; i < 19200; ++i) tail += wl[(size_t) i] * wl[(size_t) i];
    for (int i = 86400; i < 96000; ++i) late += wl[(size_t) i] * wl[(size_t) i];
    REQUIRE (tail > 1.0e-4);
    REQUIRE (late < tail * 0.05);
    for (float v : wl) REQUIRE (std::isfinite (v));

    // modulation effects on a steady sine: output must vary over time and stay finite
    std::vector<float> sl ((size_t) n), sr2 ((size_t) n);
    for (int i = 0; i < n; ++i)
        sl[(size_t) i] = sr2[(size_t) i] = 0.3f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1500.0 * i / sr);
    dsp::ConsoleEq eq; eq.prepare (sr);
    dsp::OptoComp oc; oc.prepare (sr);
    dsp::Phaser ph; ph.prepare (sr);
    dsp::Tremolo tr; tr.prepare (sr);
    dsp::Rotary ro; ro.prepare (sr);
    for (int pos = 0; pos < n; pos += 32)
    {
        eq.process (sl.data() + pos, sr2.data() + pos, 32, true, 1, 6.0f, 4.0f, 3.0f, 4.0f);
        oc.process (sl.data() + pos, sr2.data() + pos, 32, true, 0.7f, 6.0f);
        ph.process (sl.data() + pos, sr2.data() + pos, 32, true, 1.0f, 0.8f, 0.5f, 1, 0.5f);
        tr.process (sl.data() + pos, sr2.data() + pos, 32, true, 5.0f, 0.6f);
        ro.process (sl.data() + pos, sr2.data() + pos, 32, true, true, 0.3f, 0.8f, 1.0f);
    }
    float mn = 1.0e9f, mx = 0.0f;
    for (int blk = 2; blk < n / 960; ++blk)
    {
        double e = 0;
        for (int i = blk * 960; i < (blk + 1) * 960; ++i)
        {
            REQUIRE (std::isfinite (sl[(size_t) i]));
            REQUIRE (std::isfinite (sr2[(size_t) i]));
            e += sl[(size_t) i] * sl[(size_t) i];
        }
        mn = std::min (mn, (float) e);
        mx = std::max (mx, (float) e);
    }
    REQUIRE (mx > mn * 2.0f); // audible modulation
    double diff = 0;
    for (int i = 4800; i < n; ++i)
        diff += std::abs (sl[(size_t) i] - sr2[(size_t) i]);
    REQUIRE (diff > 1.0); // stereo (rotary mics, phaser spread)
}

TEST_CASE ("All effects on: low-latency mode still reports 0 samples, output finite", "[effects][latency]")
{
    Rig r (48000.0, 128, 1);
    for (int i : { (int) pid::tubeOn, (int) pid::eqOn, (int) pid::compOn, (int) pid::phOn, (int) pid::trOn, (int) pid::rotOn, (int) pid::echoOn, (int) pid::echoPing })
        r.set (i, 1.0f);
    r.set (pid::rvType, 2.0f);
    r.set (pid::echoSync, 6.0f); // 1/4
    r.prepare();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
    REQUIRE (r.proc.getLatencySamples() == 0);
    auto out = r.run (plucks (48000.0, 110.0f, 1.0, 0.5, 0.4f));
    REQUIRE (allFinite (out));
    REQUIRE (peak (out) > 1.0e-3f);
    REQUIRE (peak (out) < 4.0f);
}
