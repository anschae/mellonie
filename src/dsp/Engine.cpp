#include "dsp/Engine.h"
#include "model/SoundProfile.h"

namespace mellonie::dsp
{
namespace
{
constexpr float kOctRatios[3] = { 0.5f, 2.0f, 1.5f };
/** Make-up gain of the wet path so Mellonie sits at about the level of the dry guitar
    (measured with the render harness: chords signal, all factory sounds). */
constexpr float kWetMakeupDb = 7.0f;
constexpr float kOctWindowMs[3] = { 50.0f, 28.0f, 34.0f };

/** Generic pickup curve, used as the starting point of adaptive whitening. */
PickupComp::Curve genericCurve()
{
    PickupComp::Curve c {};
    const auto& b = pickups::builtIns();
    if (! b.empty())
        c = b.front().curveDb;
    return c;
}
} // namespace

Engine::Engine()
{
    factory = sounds::factory();
    for (auto& c : currentCurve)
        c.store (0.0f);
    for (auto& w : trackWeight)
        w.store (0.0f);
    core.setLearnCapture (&learn);
    // default custom bank: the first factory bank
    const auto b = sounds::bankSounds (0);
    for (int t = 0; t < 3; ++t)
        custom[(size_t) t] = factory[(size_t) b[(size_t) t]];
    profile.valid = false;
    profile.curveDb = genericCurve();
}

void Engine::prepare (double sampleRate, int maxBlockSize)
{
    sr = sampleRate;
    maxBlock = maxBlockSize;
    params.prepare (sr);
    input.prepare (sr);
    analysis.prepare (sr);
    comp.prepare (sr);
    core.prepare (sr);
    for (int l = 0; l < 3; ++l)
        octShift[(size_t) l].prepare (sr, kOctWindowMs[l]);
    for (auto& t : tracks)
        t.prepare (sr, core.numBins());
    tape.prepare (sr);
    amp.prepare (sr, maxBlock);
    tube.prepare (sr);
    eq.prepare (sr);
    opto.prepare (sr);
    phaser.prepare (sr);
    tremolo.prepare (sr);
    rotary.prepare (sr);
    echo.prepare (sr);
    reverb.prepare (sr);
    const int maxLat = SpectralCore::sizeFor (sr) + 8;
    dryDelay.prepare (maxLat);
    ampDelay.prepare (maxLat);
    rawDelayL.prepare (maxLat);
    rawDelayR.prepare (maxLat);
    bankFade.setup (12.0f, sr);
    modeFade.setup (15.0f, sr);
    bypassFade.setup (20.0f, sr);
    tsFA = onePoleCoef (0.3f, sr);
    tsFR = onePoleCoef (30.0f, sr);
    tsSA = onePoleCoef (8.0f, sr);
    tsSR = onePoleCoef (30.0f, sr);

    // hum detector oscillators: 50/60 Hz x harmonics 1..4, references 17 Hz above and 13 Hz below each
    for (int j = 0; j < 24; ++j)
    {
        const int h = (j % 8) % 4 + 1;
        const double base = (j % 8) < 4 ? 50.0 : 60.0;
        const double f = base * h + (j >= 16 ? -13.0 : (j >= 8 ? 17.0 : 0.0));
        humRot[(size_t) j] = std::polar (1.0, -2.0 * juce::MathConstants<double>::pi * f / sr);
    }

    mode = juce::jlimit (0, 1, params.choice (pid::mode));
    activeMode.store (mode);
    lastCompAmt = -1.0f;
    lastHqTables = -1;
    profileSeen = ~0u;
    currentBank = -1;
    reset();
    updateProfile();
    updateCompensation (true);
}

void Engine::reset()
{
    input.reset();
    analysis.reset();
    comp.reset();
    core.reset();
    for (auto& o : octShift)
        o.reset();
    for (auto& t : tracks)
        t.reset();
    trackWasActive = {};
    tape.reset();
    amp.reset();
    ampDelay.clear();
    ampWasRunning = false;
    tube.prepare (sr);
    eq.prepare (sr);
    opto.prepare (sr);
    phaser.prepare (sr);
    tremolo.prepare (sr);
    rotary.prepare (sr);
    echo.reset();
    reverb.reset();
    dryDelay.clear();
    rawDelayL.clear();
    rawDelayR.clear();
    evHead = evTail = 0;
    sampleTime = 0;
    tsFast = tsSlow = 0.0f;
    bankFade.value = bankFade.target = 1.0f;
    modeFade.value = modeFade.target = 1.0f;
    switching = false;
    bypassFade.value = bypassFade.target = params.on (pid::bypass) ? 1.0f : 0.0f;
    vuAccL = vuAccR = 0.0f;
}

// ---------------------------------------------------------------------------
void Engine::process (juce::AudioBuffer<float>& buffer, int numIn) noexcept
{
    const int total = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2)
    {
        buffer.clear();
        return;
    }
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);
    for (int pos = 0; pos < total; pos += kChunk)
    {
        const int n = std::min (kChunk, total - pos);
        const float* in[2] = { L + pos, (numIn > 1 ? R : L) + pos };
        processChunk (in, numIn, L + pos, R + pos, n);
    }
}

void Engine::switchMode (int m) noexcept
{
    mode = m;
    activeMode.store (m);
    core.reset();
    for (auto& t : tracks)
        t.reset();
    for (auto& o : octShift)
        o.reset();
    trackWasActive = {};
    evHead = evTail = 0;
    dryDelay.clear();
    rawDelayL.clear();
    rawDelayR.clear();
    lastHqTables = -1;
    updateCompensation (true);
}

void Engine::updateProfile() noexcept
{
    if (profileBox.readIfChanged (profile, profileSeen))
    {
        if (! profile.valid)
            profile.curveDb = genericCurve();
        // learned noise floor -> expected |X| per bin of the raw input
        if (profile.valid && profile.hasNoise)
        {
            auto* t = core.learnedNoiseTable();
            const double binHz = core.binHz(), w2 = core.windowSumSquares();
            for (int k = 0; k < core.numBins(); ++k)
            {
                const float hz = (float) std::max (20.0, k * binHz);
                const double psd = std::pow (10.0, profile.noiseAt (hz) / 10.0);
                t[k] = (float) std::sqrt (psd * sr * w2 * 0.5);
            }
        }
        updateCompensation (true);
    }
}

void Engine::updateCompensation (bool force) noexcept
{
    const float amt = params.cur (pid::compAmt);
    if (! force && profile.valid && std::abs (amt - lastCompAmt) < 0.002f)
        return;
    lastCompAmt = amt;

    PickupComp::Curve pc = profile.curveDb;
    if (! profile.valid && core.hasLongTermSpectrum())
    {
        // adaptive whitening: long-term average spectrum -> 1/6-octave points
        const auto& lt = core.longTermSpectrum();
        const double binHz = core.binHz();
        for (int i = 0; i < PickupProfile::kPoints; ++i)
        {
            const double f = PickupProfile::pointHz (i);
            int k0 = (int) std::floor (f * std::exp2 (-1.0 / 12.0) / binHz);
            int k1 = (int) std::ceil (f * std::exp2 (1.0 / 12.0) / binHz);
            k0 = juce::jlimit (1, core.numBins() - 1, k0);
            k1 = juce::jlimit (k0, core.numBins() - 1, k1);
            double p = 0.0;
            for (int k = k0; k <= k1; ++k)
                p += lt[(size_t) k];
            p /= (double) (k1 - k0 + 1);
            pc[(size_t) i] = (float) (10.0 * std::log10 (std::max (1.0e-20, p)));
        }
        pickups::normalise (pc);
        // keep it gentle: blend with the generic curve and limit the range
        const auto g = genericCurve();
        for (int i = 0; i < PickupProfile::kPoints; ++i)
            pc[(size_t) i] = juce::jlimit (-40.0f, 30.0f, 0.7f * pc[(size_t) i] + 0.3f * g[(size_t) i]);
    }
    usingAdaptive.store (! profile.valid);
    for (int i = 0; i < PickupProfile::kPoints; ++i)
        currentCurve[(size_t) i].store (pc[(size_t) i], std::memory_order_relaxed);

    PickupComp::Curve cc {};
    PickupComp::computeComp (pc, amt, cc);
    comp.setComp (cc);

    // per-bin tables via a log grid (bounded cost at any sample rate)
    constexpr int G = 160;
    std::array<float, G> fitDb {}, exactDb {};
    for (int g = 0; g < G; ++g)
    {
        const double hz = 20.0 * std::pow (1200.0, (double) g / (G - 1)); // 20 Hz .. 24 kHz
        fitDb[(size_t) g] = hz < sr * 0.49 ? (float) comp.responseDb (hz) : 0.0f;
        exactDb[(size_t) g] = comp.curveDb ((float) hz);
    }
    auto* wl = core.whitenTable();
    auto* ch = core.compTable();
    const double binHz = core.binHz();
    const double lo = std::log (20.0), span = std::log (1200.0);
    for (int k = 0; k < core.numBins(); ++k)
    {
        const double hz = std::max (20.0, std::min (24000.0, k * binHz));
        const double pos = (std::log (hz) - lo) / span * (G - 1);
        const int i = std::min (G - 2, (int) pos);
        const float t = (float) (pos - i);
        wl[k] = dbToGain (fitDb[(size_t) i] + t * (fitDb[(size_t) i + 1] - fitDb[(size_t) i]));
        ch[k] = dbToGain (exactDb[(size_t) i] + t * (exactDb[(size_t) i + 1] - exactDb[(size_t) i]));
    }
}

void Engine::updateSounds() noexcept
{
    for (int t = 0; t < 3; ++t)
        if (customBox[(size_t) t].readIfChanged (custom[(size_t) t], customSeen[(size_t) t]) && currentBank == kCustomBank)
            customChanged = true;

    const int bank = juce::jlimit (0, kCustomBank, params.choice (pid::bank));
    auto apply = [this] (int b)
    {
        currentBank = b;
        const auto ids = sounds::bankSounds (b);
        for (int t = 0; t < 3; ++t)
        {
            const SoundData& s = b == kCustomBank ? custom[(size_t) t] : factory[(size_t) juce::jlimit (0, (int) factory.size() - 1, ids[(size_t) t])];
            tracks[(size_t) t].setSound (s);
            trackKey[(size_t) t] = b == kCustomBank ? 1000 + t : ids[(size_t) t];
        }
        customChanged = false;
    };
    if (currentBank < 0)
    {
        apply (bank);
        return;
    }
    if (bank != currentBank || customChanged)
    {
        pendingBank = bank;
        bankFade.target = 0.0f;
        if (bankFade.value <= 0.0f)
        {
            apply (pendingBank);
            bankFade.target = 1.0f;
        }
    }
}

// ---------------------------------------------------------------------------
void Engine::processChunk (const float* const* in, int numIn, float* outL, float* outR, int n) noexcept
{
    params.beginChunk (n, nullptr);
    const auto& p = params;

    updateProfile();
    updateSounds();
    if (std::abs (p.cur (pid::compAmt) - lastCompAmt) >= 0.002f)
        updateCompensation (true);
    if (! profile.valid)
    {
        adaptTimer += (double) n / sr;
        if (adaptTimer >= 0.5)
        {
            adaptTimer = 0.0;
            updateCompensation (true);
        }
    }

    // ---- mode switching (fade out, switch, fade in)
    const int wantMode = juce::jlimit (0, 1, p.choice (pid::mode));
    if (wantMode != mode)
    {
        modeFade.target = 0.0f;
        if (modeFade.value <= 0.0f)
        {
            switchMode (wantMode);
            modeFade.target = 1.0f;
        }
    }
    const bool hq = mode == 1;
    const int latency = latencyFor (mode, sr);

    // ---- input (copy before the outputs are written: in-place buffers)
    const int sel = p.choice (pid::inputCh);
    std::array<float, kChunk> rawL {}, rawR {};
    for (int i = 0; i < n; ++i)
    {
        const float l = in[0][i], r = in[1][i];
        rawL[(size_t) i] = l;
        rawR[(size_t) i] = numIn > 1 ? r : l;
        float x = l;
        if (numIn > 1)
            x = sel == 0 ? 0.5f * (l + r) : (sel == 1 ? l : r);
        monoIn[(size_t) i] = x * dbToGain (p.interp (pid::inGain, i, n));
    }

    const int learnRunning = learn.running.load (std::memory_order_acquire);
    float humHz = 0.0f;
    switch (p.choice (pid::humFilter))
    {
        case 1: humHz = profile.valid ? profile.humHz : 0.0f; break;
        case 2: humHz = 50.0f; break;
        case 3: humHz = 60.0f; break;
        default: break;
    }
    const float floorDb = (profile.valid && profile.hasNoise) ? profile.noiseRmsDb : -75.0f;
    input.setup (p.cur (pid::hpf), learnRunning != 0 ? 0.0f : humHz, learnRunning != 0 ? 0.0f : p.cur (pid::gate), floorDb);
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        cond[(size_t) i] = input.process (monoIn[(size_t) i]);
        peak = std::max (peak, std::abs (monoIn[(size_t) i]));
    }
    if (peak > inPeak.load (std::memory_order_relaxed))
        inPeak.store (peak, std::memory_order_relaxed);

    // ---- Pickup Learn: time-domain measurements (level, hum)
    if (learnRunning != lastLearnRunning)
    {
        lastLearnRunning = learnRunning;
    }
    if (learnRunning != 0 && learnRunning != learnPhaseStarted)
    {
        learnPhaseStarted = learnRunning;
        learn.sumSq = 0.0;
        learn.samples = 0;
        learn.peak.store (0.0f);
        for (int j = 0; j < 24; ++j)
        {
            humOsc[(size_t) j] = { 1.0, 0.0 };
            humSum[(size_t) j] = {};
        }
    }
    if (learnRunning == 0)
        learnPhaseStarted = 0;
    if (learnRunning != 0)
    {
        float pk = learn.peak.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
        {
            const double x = cond[(size_t) i];
            learn.sumSq += x * x;
            pk = std::max (pk, (float) std::abs (x));
            if (learnRunning == LearnCapture::silence)
                for (int j = 0; j < 24; ++j)
                {
                    humSum[(size_t) j] += (double) monoIn[(size_t) i] * humOsc[(size_t) j];
                    humOsc[(size_t) j] *= humRot[(size_t) j];
                }
        }
        learn.samples += n;
        learn.peak.store (pk, std::memory_order_relaxed);
        if (learnRunning == LearnCapture::silence)
        {
            for (int j = 0; j < 24; ++j)
                humOsc[(size_t) j] /= std::abs (humOsc[(size_t) j]);
            for (int j = 0; j < 8; ++j)
            {
                learn.humAcc[(size_t) j] = std::norm (humSum[(size_t) j]);
                learn.humRef[(size_t) j] = 0.5 * (std::norm (humSum[(size_t) j + 8]) + std::norm (humSum[(size_t) j + 16]));
            }
        }
    }

    // ---- analysis (onsets, swells, mutes)
    Analysis::Settings as;
    as.onsetSens = p.cur (pid::onsetSens);
    as.muteSens = p.cur (pid::muteSens);
    as.swell = p.on (pid::swellDetect);
    as.mute = p.on (pid::muteRelease);
    as.floorDb = (profile.valid && profile.hasNoise) ? profile.noiseRmsDb : -120.0f;
    const Events ev = analysis.process (cond.data(), n, as);
    if (ev.onset || ev.swell)
        onsetCount.fetch_add (1, std::memory_order_relaxed);

    // delayed events for the stages after the STFT (HQ)
    Events evD;
    if (hq)
    {
        if (ev.any())
        {
            const int next = (evTail + 1) % (int) evQueue.size();
            if (next != evHead)
            {
                evQueue[(size_t) evTail] = { sampleTime + latency, ev };
                evTail = next;
            }
        }
        while (evHead != evTail && evQueue[(size_t) evHead].due < sampleTime + n)
        {
            evD.merge (evQueue[(size_t) evHead].ev);
            evHead = (evHead + 1) % (int) evQueue.size();
        }
    }
    else
        evD = ev;
    sampleTime += n;

    // ---- compensation (LL), transient suppressor
    const float tsAmt = p.cur (pid::transient) * 1.5f;
    for (int i = 0; i < n; ++i)
    {
        float x = hq ? cond[(size_t) i] : comp.process (cond[(size_t) i]);
        whitened[(size_t) i] = x;
        const float a = std::abs (x);
        tsFast = a > tsFast ? a + (tsFast - a) * tsFA : a + (tsFast - a) * tsFR;
        tsSlow = a > tsSlow ? a + (tsSlow - a) * tsSA : a + (tsSlow - a) * tsSR;
        float g = 1.0f;
        if (tsAmt > 0.001f && tsFast > 1.0e-7f && tsSlow < tsFast)
            g = std::max (0.1f, std::pow (tsSlow / tsFast, tsAmt));
        coreIn[(size_t) i] = x * g;
    }

    // ---- station weights
    const float stn = p.cur (pid::station);
    std::array<float, 3> w {};
    if (stn <= 1.0f)
    {
        w[0] = std::cos (stn * kPi * 0.5f);
        w[1] = std::sin (stn * kPi * 0.5f);
    }
    else
    {
        w[1] = std::cos ((stn - 1.0f) * kPi * 0.5f);
        w[2] = std::sin ((stn - 1.0f) * kPi * 0.5f);
    }
    for (int t = 0; t < 3; ++t)
        trackWeight[(size_t) t].store (w[(size_t) t], std::memory_order_relaxed);

    // ---- per-track settings, weighted sound values for shared stages
    float relMul = 0.0f, atkMs = 0.0f, wsum = 0.0f, hfMul = 0.0f, wowMul = 0.0f;
    std::array<Track::Settings, 3> tset {};
    const int binsN = core.numBins();
    const double binHz = core.binHz();
    bool anyOct = false;
    for (int t = 0; t < 3; ++t)
    {
        const bool active = w[(size_t) t] > 1.0e-4f;
        auto& tr = tracks[(size_t) t];
        if (active && ! trackWasActive[(size_t) t])
            tr.reset();
        trackWasActive[(size_t) t] = active;
        auto& cs = core.trackSettings[(size_t) t];
        cs.active = active;
        if (! active)
            continue;
        tr.updateShape (p.cur (pid::formant), p.cur (pid::tilt) * 4.0f, binsN, binHz);
        const auto& s = tr.getSound();
        auto& st = tset[(size_t) t];
        st.hq = hq;
        st.attackScale = p.cur (pid::attack);
        st.attackDepth = p.cur (pid::attackDepth);
        st.dynBright = p.cur (pid::dynBright);
        st.noise = p.cur (pid::noiseAmt);
        st.chiff = p.cur (pid::chiffAmt);
        st.oct = { clamp (p.cur (pid::octDown) + s.octDown, 0.0f, 1.0f),
                   clamp (p.cur (pid::octUp) + s.octUp, 0.0f, 1.0f),
                   clamp (p.cur (pid::octFifth) + s.octFifth, 0.0f, 1.0f) };
        for (float o : st.oct)
            anyOct = anyOct || o > 1.0e-4f;
        const int pv = (int) p.cur (pid::ensVoices);
        st.ens.voices = pv > 0 ? pv : s.ensVoices;
        st.ens.amount = p.cur (pid::ensAmt);
        st.ens.detuneCents = s.detune * p.cur (pid::ensDetune);
        st.ens.vibRate = s.vibRate * p.cur (pid::vibRate);
        st.ens.vibCents = s.vibDepth * p.cur (pid::vibDepth);
        st.ens.vibDelayMs = s.vibDelayMs * p.cur (pid::vibDelay);
        st.ens.random = clamp (s.vibRandom * 2.0f * p.cur (pid::ensRandom), 0.0f, 1.0f);
        st.ens.spread = p.cur (pid::ensSpread);

        cs.env = tr.envTable();
        cs.sharpen = s.sharpen * p.cur (pid::sharpen);
        cs.oct = st.oct;
        cs.level = p.cur (pid::sustLevel);

        const float wt = w[(size_t) t];
        relMul += wt * s.releaseMul;
        atkMs += wt * s.attackMs * st.attackScale;
        hfMul += wt * s.tapeHfMul;
        wowMul += wt * s.tapeWowMul;
        wsum += wt;
    }
    if (wsum > 0.0f)
    {
        relMul /= wsum;
        atkMs /= wsum;
        hfMul /= wsum;
        wowMul /= wsum;
    }
    else
    {
        relMul = hfMul = wowMul = 1.0f;
        atkMs = 25.0f;
    }

    // ---- spectral core
    auto& cset = core.settings;
    cset.hq = hq;
    cset.hold = p.on (pid::hold);
    cset.natural = p.choice (pid::sustMode) == 0;
    cset.infinite = decayIsInfinite (p.cur (pid::decay));
    cset.decaySec = p.cur (pid::decay);
    cset.releaseSec = p.cur (pid::release) * 0.001f * relMul;
    cset.legatoSec = p.cur (pid::legato) * 0.001f;
    cset.fillRampSec = atkMs * 0.001f + 0.04f;
    cset.gate = p.cur (pid::gate);
    cset.onsetSens = p.cur (pid::onsetSens);
    cset.useLearnedNoise = profile.valid && profile.hasNoise;
    core.addEvents (ev);
    float* outs[3] = { core.trackSettings[0].active ? specOut[0].data() : nullptr,
                       core.trackSettings[1].active ? specOut[1].data() : nullptr,
                       core.trackSettings[2].active ? specOut[2].data() : nullptr };
    core.process (coreIn.data(), n, outs);
    sustainMeter.store (core.heldLevel(), std::memory_order_relaxed);

    // ---- time-domain octave layers (LL)
    if (! hq)
    {
        for (int l = 0; l < 3; ++l)
            for (int i = 0; i < n; ++i)
                octBuf[(size_t) l][(size_t) i] = octShift[(size_t) l].process (coreIn[(size_t) i], kOctRatios[l]);
    }
    juce::ignoreUnused (anyOct);
    const float* octPtr[3] = { octBuf[0].data(), octBuf[1].data(), octBuf[2].data() };

    // ---- tracks
    std::fill (wetL.begin(), wetL.begin() + n, 0.0f);
    std::fill (wetR.begin(), wetR.begin() + n, 0.0f);
    for (int t = 0; t < 3; ++t)
    {
        if (! core.trackSettings[(size_t) t].active)
            continue;
        auto& tr = tracks[(size_t) t];
        tr.process (coreIn.data(), octPtr, specOut[(size_t) t].data(), n, evD, tset[(size_t) t], trL.data(), trR.data());
        const float g0 = w[(size_t) t] * dbToGain (tr.getSound().levelTrim + kWetMakeupDb);
        for (int i = 0; i < n; ++i)
        {
            const float g = g0 * bankFade.value;
            wetL[(size_t) i] += trL[(size_t) i] * g;
            wetR[(size_t) i] += trR[(size_t) i] * g;
        }
    }
    for (int i = 0; i < n; ++i)
    {
        const float f = bankFade.next();
        juce::ignoreUnused (f);
    }

    // ---- tape
    TapeMachine::Settings ts;
    ts.speedCents = p.cur (pid::speed);
    ts.toneHz = p.cur (pid::tone);
    ts.age = p.cur (pid::age);
    ts.wow = p.cur (pid::wowDepth);
    ts.wowRate = p.cur (pid::wowRate);
    ts.flutter = p.cur (pid::flutter);
    ts.flutterRate = p.cur (pid::flutterRate);
    ts.scrape = p.cur (pid::scrape);
    ts.drift = p.cur (pid::drift);
    ts.bands = (int) p.cur (pid::tapeBands);
    ts.bandOffset = p.cur (pid::bandOffset);
    ts.saturation = p.cur (pid::saturation);
    ts.headBump = p.cur (pid::headBump);
    ts.comp = p.cur (pid::tapeComp);
    ts.hiss = p.cur (pid::hiss);
    ts.hum = p.cur (pid::humLevel);
    ts.humHz = p.choice (pid::humFreq) == 1 ? 60.0f : 50.0f;
    ts.motor = p.cur (pid::motor);
    ts.clunk = p.cur (pid::clunk);
    ts.pad = p.cur (pid::padSoft);
    ts.hfMul = hfMul;
    ts.wowMul = wowMul;
    tape.process (wetL.data(), wetR.data(), n, evD, ts);

    // ---- amp path (NAM 1 -> 2 -> 3 -> IR), parallel to the tape sound
    const float mixA = p.cur (pid::ampMix);
    const bool ampRuns = mixA > 1.0e-4f || ampWasRunning;
    ampWasRunning = mixA > 1.0e-4f;
    if (ampRuns)
    {
        AmpPath::Settings as2;
        as2.inDb = p.cur (pid::ampIn);
        as2.outDb = p.cur (pid::ampOut);
        static constexpr int onIds[3] = { pid::namOn1, pid::namOn2, pid::namOn3 };
        static constexpr int inIds[3] = { pid::namIn1, pid::namIn2, pid::namIn3 };
        static constexpr int outIds[3] = { pid::namOut1, pid::namOut2, pid::namOut3 };
        for (int k = 0; k < 3; ++k)
            as2.slots[(size_t) k] = { p.on (onIds[k]), p.cur (inIds[k]), p.cur (outIds[k]) };
        as2.irOn = p.on (pid::irOn);
        as2.lowCut = p.cur (pid::irLowCut);
        as2.highCut = p.cur (pid::irHighCut);
        amp.process (cond.data(), ampBuf.data(), n, as2);
        // HQ: align with the delayed tape sound
        const int d = std::max (0, latency - amp.latencySamples());
        for (int i = 0; i < n; ++i)
        {
            ampDelay.push (ampBuf[(size_t) i]);
            ampBuf[(size_t) i] = ampDelay.at (d);
        }
    }
    else
        std::fill (ampBuf.begin(), ampBuf.begin() + n, 0.0f);

    // ---- buses: Mello (wetL/R) and amp; the effects section works on the chosen bus
    const int route = p.choice (pid::fxRoute); // 0 master, 1 Mello only, 2 amp only
    std::array<float, kChunk> gM {}, gA {};
    for (int i = 0; i < n; ++i)
    {
        const float b = p.interp (pid::ampMix, i, n);
        gM[(size_t) i] = 1.0f - b;
        gA[(size_t) i] = b;
    }
    if (route == 0)
    {
        for (int i = 0; i < n; ++i)
        {
            const float a = ampBuf[(size_t) i] * gA[(size_t) i];
            wetL[(size_t) i] = wetL[(size_t) i] * gM[(size_t) i] + a;
            wetR[(size_t) i] = wetR[(size_t) i] * gM[(size_t) i] + a;
        }
        applyEffects (wetL.data(), wetR.data(), n);
    }
    else if (route == 1)
    {
        applyEffects (wetL.data(), wetR.data(), n);
        for (int i = 0; i < n; ++i)
        {
            const float a = ampBuf[(size_t) i] * gA[(size_t) i];
            wetL[(size_t) i] = wetL[(size_t) i] * gM[(size_t) i] + a;
            wetR[(size_t) i] = wetR[(size_t) i] * gM[(size_t) i] + a;
        }
    }
    else
    {
        for (int i = 0; i < n; ++i)
            fxL[(size_t) i] = fxR[(size_t) i] = ampBuf[(size_t) i];
        applyEffects (fxL.data(), fxR.data(), n);
        for (int i = 0; i < n; ++i)
        {
            wetL[(size_t) i] = wetL[(size_t) i] * gM[(size_t) i] + fxL[(size_t) i] * gA[(size_t) i];
            wetR[(size_t) i] = wetR[(size_t) i] * gM[(size_t) i] + fxR[(size_t) i] * gA[(size_t) i];
        }
    }

    // ---- width, dry/wet, volume, bypass
    const bool byp = p.on (pid::bypass);
    bypassFade.target = byp ? 1.0f : 0.0f;
    float accL = 0.0f, accR = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float width = p.interp (pid::width, i, n);
        const float m = 0.5f * (wetL[(size_t) i] + wetR[(size_t) i]);
        const float sd = 0.5f * (wetL[(size_t) i] - wetR[(size_t) i]) * width;
        const float mf = modeFade.next();
        float l = (m + sd) * mf, r = (m - sd) * mf;

        dryDelay.push (monoIn[(size_t) i]);
        rawDelayL.push (rawL[(size_t) i]);
        rawDelayR.push (rawR[(size_t) i]);
        const float dry = dryDelay.at (latency);
        const float mix = p.interp (pid::mix, i, n);
        const float vol = dbToGain (p.interp (pid::volume, i, n));
        l = (dry * (1.0f - mix) + l * mix) * vol;
        r = (dry * (1.0f - mix) + r * mix) * vol;

        const float b = bypassFade.next();
        if (b > 0.0f)
        {
            l += b * (rawDelayL.at (latency) - l);
            r += b * (rawDelayR.at (latency) - r);
        }
        l = sanitize (l);
        r = sanitize (r);
        outL[i] = l;
        outR[i] = r;
        accL += l * l;
        accR += r * r;
    }
    // VU ballistics (~300 ms)
    const float vc = std::exp (-(float) n / (0.3f * (float) sr));
    vuAccL = accL / (float) n + (vuAccL - accL / (float) n) * vc;
    vuAccR = accR / (float) n + (vuAccR - accR / (float) n) * vc;
    vuL.store (std::sqrt (vuAccL), std::memory_order_relaxed);
    vuR.store (std::sqrt (vuAccR), std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
void Engine::applyEffects (float* L, float* R, int n) noexcept
{
    const auto& p = params;
    tube.process (L, R, n, p.on (pid::tubeOn), p.cur (pid::tubeDrive), p.cur (pid::tubeWarmth), p.cur (pid::tubeOut));
    eq.process (L, R, n, p.on (pid::eqOn), p.choice (pid::eqLowFreq), p.cur (pid::eqLowBoost), p.cur (pid::eqLowAtten), p.cur (pid::eqHigh), p.cur (pid::eqAir));
    opto.process (L, R, n, p.on (pid::compOn), p.cur (pid::compPeak), p.cur (pid::compGain));
    phaser.process (L, R, n, p.on (pid::phOn), p.cur (pid::phRate), p.cur (pid::phDepth), p.cur (pid::phFeedback), p.choice (pid::phStages), p.cur (pid::phSpread));
    {
        const double beats = noteSyncBeats (p.choice (pid::trSync));
        const float rate = beats > 0.0 ? (float) (tempo / 60.0 / beats) : p.cur (pid::trRate);
        tremolo.process (L, R, n, p.on (pid::trOn), rate, p.cur (pid::trDepth));
    }
    rotary.process (L, R, n, p.on (pid::rotOn), p.choice (pid::rotSpeed) == 1, p.cur (pid::rotDrive), p.cur (pid::rotSpread), p.cur (pid::rotMix));
    {
        TapeEcho::Settings es;
        es.on = p.on (pid::echoOn);
        es.heads = p.choice (pid::echoHeads);
        const double beats = noteSyncBeats (p.choice (pid::echoSync));
        es.timeMs = beats > 0.0 ? (float) (beats * 60000.0 / tempo) : p.cur (pid::echoTime);
        es.repeat = p.cur (pid::echoRepeat);
        es.mix = p.cur (pid::echoMix);
        es.tone = p.cur (pid::echoTone);
        es.wow = p.cur (pid::echoWow);
        es.pingPong = p.on (pid::echoPing);
        echo.process (L, R, n, es);
    }
    const float rvMix = p.cur (pid::rvMix);
    if (rvMix > 0.0005f)
    {
        Reverb::Settings rs;
        rs.type = p.choice (pid::rvType);
        rs.size = p.cur (pid::rvSize);
        rs.decay = p.cur (pid::rvDecay);
        rs.damping = p.cur (pid::rvDamp);
        reverb.process (L, R, rvL.data(), rvR.data(), n, rs);
        const float dryG = 1.0f - 0.35f * rvMix, wetG = 1.3f * rvMix;
        for (int i = 0; i < n; ++i)
        {
            L[i] = L[i] * dryG + rvL[(size_t) i] * wetG;
            R[i] = R[i] * dryG + rvR[(size_t) i] * wetG;
        }
    }
}
} // namespace mellonie::dsp
