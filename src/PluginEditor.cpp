#include "PluginEditor.h"
#include "model/FactoryPresets.h"
#include "model/SoundProfile.h"

namespace mellonie
{
using theme::kCheekW;
using theme::kDesignH;
using theme::kDesignW;

MainView::MainView (MellonieProcessor& p) : front (p), hatch (p), effects (p), ampPage (p), learnPanel (p), timbrePanel (p), proc (p)
{
    addAndMakeVisible (front);
    addChildComponent (hatch);
    addChildComponent (effects);
    addChildComponent (ampPage);
    addChildComponent (learnPanel);
    addChildComponent (timbrePanel);
    addAndMakeVisible (tape);
    addAndMakeVisible (keyLamp);
    addAndMakeVisible (vu);
    addAndMakeVisible (keys);
    for (auto* b : { &prevBtn, &nextBtn, &presetBtn, &saveBtn, &ampBtn, &effectsBtn, &serviceBtn, &learnBtn, &timbreBtn })
    {
        b->getProperties().set ("dark", true);
        addAndMakeVisible (*b);
    }
    addChildComponent (nameEntry);

    keyLamp.setTooltip ("Key lamp: flashes on every detected onset. Use it to set the Onset Sensitivity (service hatch).");
    vu.setTooltip ("Output level (0 VU = -18 dBFS RMS).");
    tape.setTooltip ("The three tape tracks of the current bank; the Station knob moves the heads. Click a track to put another sound on it (Custom bank).");
    prevBtn.setTooltip ("Previous preset");
    nextBtn.setTooltip ("Next preset");
    presetBtn.setTooltip ("Preset browser: factory and user presets, save / rename / delete.");
    saveBtn.setTooltip ("Save the current settings as a user preset.");
    ampBtn.setTooltip ("Amp path parallel to the tape sound: three NAM slots in series and a cabinet IR, blended with MELLO / AMP.");
    effectsBtn.setTooltip ("Vintage effects rack: tube drive, console EQ, opto compressor, phaser, tremolo, rotary speaker, tape echo, reverb.");
    serviceBtn.setTooltip ("Opens the service hatch: all detailed adjustments.");
    learnBtn.setTooltip ("Pickup Learn: measure your guitar and pickup once (recommended before playing).");
    timbreBtn.setTooltip ("Timbre Lab: create your own tape sounds from audio files you own.");
    keys.setTooltip ("Decorative keys: a key dips on every detected onset (right-click the logo to hide the animation).");

    prevBtn.onClick = [this] { proc.presets.loadNext (-1); refreshPresetName(); };
    nextBtn.onClick = [this] { proc.presets.loadNext (1); refreshPresetName(); };
    presetBtn.onClick = [this] { showPresetMenu(); };
    saveBtn.onClick = [this]
    {
        auto cur = proc.getPresetName().fromFirstOccurrenceOf ("User / ", false, false);
        nameEntry.show ("SAVE PRESET AS", cur.isEmpty() ? juce::String ("My Preset") : cur, [this] (const juce::String& n)
                        {
                            proc.presets.saveUser (n);
                            refreshPresetName();
                        });
    };
    ampBtn.onClick = [this] { showPage (page == Page::amp ? Page::front : Page::amp); };
    effectsBtn.onClick = [this] { showPage (page == Page::effects ? Page::front : Page::effects); };
    serviceBtn.onClick = [this] { showPage (page == Page::service ? Page::front : Page::service); };
    learnBtn.onClick = [this] { showPage (page == Page::learn ? Page::front : Page::learn); };
    timbreBtn.onClick = [this] { showPage (page == Page::timbre ? Page::front : Page::timbre); };
    tape.onTrackClicked = [this] (int t, juce::Point<int>) { showTrackMenu (t); };
    proc.presets.onChange = [this] { refreshPresetName(); refreshSounds(); };
    juce::Component::SafePointer<MainView> safe (this);
    proc.onSoundsChanged = [safe]
    {
        juce::MessageManager::callAsync ([safe]
        {
            if (safe != nullptr)
                safe->refreshSounds();
        });
    };
    keys.animate = proc.showKeys;
    refreshPresetName();
    refreshSounds();
    showPage (Page::front);
}

MainView::~MainView()
{
    proc.presets.onChange = nullptr;
    proc.onSoundsChanged = nullptr;
}

void MainView::showPage (Page p)
{
    page = p;
    front.setVisible (p == Page::front);
    hatch.setVisible (p == Page::service);
    effects.setVisible (p == Page::effects);
    ampPage.setVisible (p == Page::amp);
    ampBtn.setToggleState (p == Page::amp, juce::dontSendNotification);
    if (p == Page::amp)
        ampPage.refresh();
    effectsBtn.setToggleState (p == Page::effects, juce::dontSendNotification);
    learnPanel.setVisible (p == Page::learn);
    timbrePanel.setVisible (p == Page::timbre);
    serviceBtn.setToggleState (p == Page::service, juce::dontSendNotification);
    learnBtn.setToggleState (p == Page::learn, juce::dontSendNotification);
    timbreBtn.setToggleState (p == Page::timbre, juce::dontSendNotification);
    if (p == Page::timbre)
        timbrePanel.rebuildLibrary();
}

void MainView::resized()
{
    const int x0 = kCheekW, w = kDesignW - 2 * kCheekW;
    woodLeft = makeWoodImage (kCheekW, kDesignH, 0x51u, true);
    woodRight = makeWoodImage (kCheekW, kDesignH, 0x77u, true);
    keyRail = makeWoodImage (w, 12, 0x99u, false);
    logoArea = { x0 + 18, 8, 250, 100 };
    tape.setBounds (x0 + 278, 14, 452, 92);
    keyLamp.setBounds (x0 + 748, 24, 48, 48);
    vu.setBounds (x0 + 812, 12, 196, 96);
    prevBtn.setBounds (x0 + 18, 116, 30, 26);
    presetBtn.setBounds (x0 + 52, 116, 300, 26);
    nextBtn.setBounds (x0 + 356, 116, 30, 26);
    saveBtn.setBounds (x0 + 392, 116, 70, 26);
    timbreBtn.setBounds (x0 + w - 18 - 124, 116, 124, 26);
    learnBtn.setBounds (timbreBtn.getX() - 6 - 136, 116, 136, 26);
    serviceBtn.setBounds (learnBtn.getX() - 6 - 110, 116, 110, 26);
    effectsBtn.setBounds (serviceBtn.getX() - 6 - 100, 116, 100, 26);
    ampBtn.setBounds (effectsBtn.getX() - 6 - 80, 116, 80, 26);
    const juce::Rectangle<int> panel (x0, theme::kPanelTop, w, theme::kPanelBottom - theme::kPanelTop);
    front.setBounds (panel);
    hatch.setBounds (panel);
    effects.setBounds (panel);
    ampPage.setBounds (panel);
    learnPanel.setBounds (panel);
    timbrePanel.setBounds (panel);
    keys.setBounds (x0, theme::kPanelBottom, w, kDesignH - theme::kPanelBottom);
    nameEntry.setBounds (x0 + 18, 110, 640, 38);
}

void MainView::paint (juce::Graphics& g)
{
    const int x0 = kCheekW, w = kDesignW - 2 * kCheekW;
    // header plate
    auto hdr = juce::Rectangle<float> ((float) x0, 0.0f, (float) w, (float) theme::kHeaderH);
    g.setGradientFill (juce::ColourGradient (theme::headerHi, 0.0f, 0.0f, theme::header.darker (0.2f), 0.0f, hdr.getBottom(), false));
    g.fillRect (hdr);
    juce::Random rnd (5);
    for (int i = 0; i < 2500; ++i)
    {
        g.setColour (juce::Colours::white.withAlpha (0.015f * rnd.nextFloat()));
        g.fillRect (hdr.getX() + rnd.nextFloat() * hdr.getWidth(), rnd.nextFloat() * hdr.getHeight(), 1.0f, 1.0f);
    }
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawHorizontalLine (110, hdr.getX() + 12.0f, hdr.getRight() - 12.0f);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawHorizontalLine (111, hdr.getX() + 12.0f, hdr.getRight() - 12.0f);

    // logo (original vintage script) + subtitle
    auto la = logoArea.toFloat();
    g.setFont (theme::scriptFont (64.0f));
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawText ("Mellonie", la.translated (2.0f, 3.0f).withHeight (72.0f), juce::Justification::centredLeft);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff4e6c4), la.getX(), la.getY() + 10.0f, juce::Colour (0xffcfae6c), la.getX(), la.getY() + 70.0f, false));
    g.drawText ("Mellonie", la.withHeight (72.0f), juce::Justification::centredLeft);
    g.setFont (theme::labelFont (15.0f));
    g.setColour (theme::headerText.withAlpha (0.7f));
    g.drawText ("TAPE  REPLAY  INSTRUMENT   -   ANSCHAE", la.withTrimmedTop (72.0f).withHeight (18.0f), juce::Justification::centredLeft);
    g.setFont (theme::labelFont (14.0f));
    g.setColour (theme::headerText.withAlpha (0.8f));
    g.drawText ("KEY", keyLamp.getBounds().translated (0, 46).withHeight (16), juce::Justification::centred);

    // walnut cheeks
    g.drawImageAt (woodLeft, 0, 0);
    g.drawImageAt (woodRight, kDesignW - kCheekW, 0);
    for (int side = 0; side < 2; ++side)
    {
        const float cx = side == 0 ? 0.0f : (float) (kDesignW - kCheekW);
        auto cheek = juce::Rectangle<float> (cx, 0.0f, (float) kCheekW, (float) kDesignH);
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (side == 0 ? 0.0f : 0.35f), cheek.getX(), 0.0f,
                                                 juce::Colours::black.withAlpha (side == 0 ? 0.35f : 0.0f), cheek.getRight(), 0.0f, false));
        g.fillRect (cheek);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawVerticalLine (side == 0 ? 1 : kDesignW - 2, 0.0f, (float) kDesignH);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawVerticalLine (side == 0 ? kCheekW - 1 : kDesignW - kCheekW, 0.0f, (float) kDesignH);
    }
}

void MainView::mouseUp (const juce::MouseEvent& e)
{
    if (logoArea.contains (e.getPosition()))
        showLogoMenu();
}

void MainView::refreshPresetName()
{
    presetBtn.setButtonText (proc.getPresetName());
}

void MainView::refreshSounds()
{
    tape.setNames (proc.currentTrackNames());
    const int b = juce::roundToInt (proc.getParam (pid::bank));
    tape.setBankName (choicesFor (ChoiceList::bank)[b]);
    lastBank = b;
}

void MainView::tick()
{
    auto& e = proc.engine;
    vu.push (std::max (e.vuL.load(), e.vuR.load()));
    front.inputMeter.push (e.inPeak.exchange (0.0f));
    const int on = e.onsetCount.load();
    if (on != lastOnsets)
    {
        lastOnsets = on;
        lampLevel = 1.0f;
        keys.trigger();
    }
    lampLevel *= 0.82f;
    keyLamp.setLevel (lampLevel);
    keys.tick();
    tape.setStation (proc.getParam (pid::station));
    if (juce::roundToInt (proc.getParam (pid::bank)) != lastBank)
        refreshSounds();
    if (page == Page::front)
        front.tick();
    else if (page == Page::effects)
        effects.tick();
    else if (page == Page::amp)
        ampPage.tick();
}

// ---------------------------------------------------------------------------
void MainView::showPresetMenu()
{
    juce::PopupMenu m;
    const auto entries = proc.presets.list();
    std::map<juce::String, juce::PopupMenu> cats;
    juce::StringArray order;
    for (int i = 0; i < (int) entries.size(); ++i)
    {
        const auto& en = entries[(size_t) i];
        const auto cat = en.factory ? en.category : juce::String ("User");
        if (! order.contains (cat))
            order.add (cat);
        cats[cat].addItem (i + 1, en.name, true, en.displayName() == proc.getPresetName());
    }
    for (auto& c : order)
        m.addSubMenu (c, cats[c]);
    m.addSeparator();
    const bool isUser = proc.getPresetName().startsWith ("User / ");
    m.addItem (10001, "Save As...");
    m.addItem (10002, "Rename...", isUser);
    m.addItem (10003, "Delete", isUser);
    m.addItem (10004, "Init (defaults)");
    m.addSeparator();
    m.addItem (10005, "Show Preset Folder");
    juce::Component::SafePointer<MainView> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBtn), [safe, entries] (int r)
    {
        if (safe == nullptr || r == 0)
            return;
        auto& self = *safe;
        auto findCurrent = [&]() -> const PresetManager::Entry*
        {
            for (auto& en : entries)
                if (! en.factory && en.displayName() == self.proc.getPresetName())
                    return &en;
            return nullptr;
        };
        if (r <= (int) entries.size())
            self.proc.presets.load (entries[(size_t) r - 1]);
        else if (r == 10001)
            self.saveBtn.triggerClick();
        else if (r == 10002)
        {
            if (auto* en = findCurrent())
            {
                auto copy = *en;
                self.nameEntry.show ("RENAME PRESET", copy.name, [safe, copy] (const juce::String& n)
                                     {
                                         if (safe != nullptr)
                                             safe->proc.presets.renameUser (copy, n);
                                     });
            }
        }
        else if (r == 10003)
        {
            if (auto* en = findCurrent())
            {
                self.proc.presets.deleteUser (*en);
                self.proc.setPresetName ("Init");
            }
        }
        else if (r == 10004)
            self.proc.presets.loadInit();
        else if (r == 10005)
        {
            auto f = PresetManager::getUserFolder();
            f.createDirectory();
            f.revealToUser();
        }
        self.refreshPresetName();
        self.refreshSounds();
    });
}

void MainView::showTrackMenu (int track)
{
    juce::PopupMenu m;
    m.addSectionHeader ("Put a sound on track " + juce::String::charToString ((juce::juce_wchar) ('A' + track)) + " (Custom bank)");
    const auto& fs = sounds::factory();
    std::map<juce::String, juce::PopupMenu> fam;
    juce::StringArray order;
    for (int i = 0; i < (int) fs.size(); ++i)
    {
        const juce::String f (fs[(size_t) i].family);
        if (! order.contains (f))
            order.add (f);
        fam[f].addItem (1 + i, juce::String::fromUTF8 (fs[(size_t) i].name));
    }
    for (auto& f : order)
        m.addSubMenu (f, fam[f]);
    const auto user = sounds::loadUserSounds();
    juce::PopupMenu um;
    for (int i = 0; i < (int) user.size(); ++i)
        um.addItem (1001 + i, juce::String::fromUTF8 (user[(size_t) i].name));
    m.addSubMenu ("My Sounds", um, ! user.empty());
    juce::Component::SafePointer<MainView> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&tape), [safe, track, user] (int r)
    {
        if (safe == nullptr || r == 0)
            return;
        auto& self = *safe;
        SoundData s;
        if (r >= 1001 && r - 1001 < (int) user.size())
            s = user[(size_t) (r - 1001)];
        else if (r >= 1 && r <= (int) sounds::factory().size())
            s = sounds::factory()[(size_t) (r - 1)];
        else
            return;
        if (juce::roundToInt (self.proc.getParam (pid::bank)) != kCustomBank)
        {
            const auto cur = self.proc.currentTrackSounds();
            for (int k = 0; k < 3; ++k)
                self.proc.setCustomSound (k, cur[(size_t) k]);
        }
        self.proc.setCustomSound (track, s);
        self.proc.setParam (pid::bank, (float) kCustomBank);
        self.proc.setParam (pid::station, (float) track);
        self.refreshSounds();
    });
}

void MainView::showLogoMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Window size");
    for (int pct : { 75, 100, 125, 150, 175, 200 })
        m.addItem (pct, juce::String (pct) + " %");
    m.addSeparator();
    m.addItem (1, "Animate the keys", true, keys.animate);
    m.addSeparator();
    m.addItem (2, "Mellonie " ML_VERSION_STRING " by anschae", false);
    juce::Component::SafePointer<MainView> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [safe] (int r)
    {
        if (safe == nullptr || r == 0)
            return;
        if (r == 1)
        {
            safe->keys.animate = ! safe->keys.animate;
            safe->proc.showKeys = safe->keys.animate;
        }
        else if (r >= 75 && safe->onScale)
            safe->onScale ((float) r / 100.0f);
    });
}

// ===========================================================================
MellonieEditor::MellonieEditor (MellonieProcessor& p) : AudioProcessorEditor (p), proc (p), view (p)
{
    setLookAndFeel (&lnf);
    tooltips.setLookAndFeel (&lnf);
    addAndMakeVisible (view);
    view.setBounds (0, 0, kDesignW, kDesignH);
    view.onScale = [this] (float s) { setScale (s); };
    constrainer.setFixedAspectRatio ((double) kDesignW / kDesignH);
    constrainer.setSizeLimits ((int) (kDesignW * 0.75), (int) (kDesignH * 0.75), kDesignW * 2, kDesignH * 2);
    setConstrainer (&constrainer);
    setResizable (true, true);
    const float s = juce::jlimit (0.75f, 2.0f, proc.uiScale);
    setSize (juce::roundToInt (kDesignW * s), juce::roundToInt (kDesignH * s));
    startTimerHz (30);
}

MellonieEditor::~MellonieEditor()
{
    stopTimer();
    tooltips.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void MellonieEditor::setScale (float s)
{
    s = juce::jlimit (0.75f, 2.0f, s);
    setSize (juce::roundToInt (kDesignW * s), juce::roundToInt (kDesignH * s));
}

void MellonieEditor::paint (juce::Graphics& g) { g.fillAll (theme::header); }

void MellonieEditor::resized()
{
    const float s = (float) getWidth() / (float) kDesignW;
    proc.uiScale = s;
    view.setTransform (juce::AffineTransform::scale (s));
}

void MellonieEditor::timerCallback()
{
    proc.engine.amp.collectGarbage(); // frees NAM models the audio thread has retired
    view.tick();
}
} // namespace mellonie
