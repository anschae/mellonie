// MellonieSnapshot: renders the editor pages to PNG files without a DAW
// (for checking layouts):  MellonieSnapshot out-dir [scale]
// Needs a display (Linux: xvfb-run -a ...).

#include "PluginEditor.h"
#include "model/TestSignals.h"

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "snapshots");
    const float scale = argc > 2 ? (float) std::atof (argv[2]) : 1.0f;
    out.createDirectory();
    mellonie::MellonieProcessor proc;
    proc.setPlayConfigDetails (1, 2, 48000.0, 256);
    proc.prepareToPlay (48000.0, 256);
    // feed a strum so meters / lamps / the adaptive curve show something
    auto sig = mellonie::testsig::make (mellonie::testsig::standardSet()[1], 48000.0);
    juce::MidiBuffer midi;
    for (int pos = 0; pos + 256 <= 48000 * 2; pos += 256)
    {
        juce::AudioBuffer<float> b (2, 256);
        b.copyFrom (0, 0, sig, 0, pos, 256);
        b.copyFrom (1, 0, sig, 0, pos, 256);
        proc.processBlock (b, midi);
    }
    std::unique_ptr<mellonie::MellonieEditor> ed (dynamic_cast<mellonie::MellonieEditor*> (proc.createEditor()));
    ed->setSize ((int) (mellonie::theme::kDesignW * scale), (int) (mellonie::theme::kDesignH * scale));
    auto& v = ed->getView();
    const std::pair<mellonie::MainView::Page, const char*> pages[] = {
        { mellonie::MainView::Page::front, "front" }, { mellonie::MainView::Page::amp, "amp" }, { mellonie::MainView::Page::effects, "effects" }, { mellonie::MainView::Page::service, "service" },
        { mellonie::MainView::Page::learn, "learn" }, { mellonie::MainView::Page::timbre, "timbre" } };
    if (argc > 3)
        proc.loadNamModel (0, juce::File (argv[3])); // optional: .nam files for slots 1 and 2
    if (argc > 4)
        proc.loadNamModel (1, juce::File (argv[4]));
    proc.setParam (mellonie::pid::ampMix, 0.3f);
    proc.setParam (mellonie::pid::tubeOn, 1.0f);
    proc.setParam (mellonie::pid::echoOn, 1.0f);
    for (auto& [pg, name] : pages)
    {
        v.showPage (pg);
        for (int i = 0; i < 10; ++i)
            v.tick();
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        auto f = out.getChildFile (juce::String (name) + ".png");
        f.deleteFile();
        juce::FileOutputStream os (f);
        png.writeImageToStream (img, os);
        std::printf ("wrote %s\n", f.getFullPathName().toRawUTF8());
    }
    ed.reset();
    return 0;
}
