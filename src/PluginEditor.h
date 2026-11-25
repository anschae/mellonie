#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace mellonie
{
class MellonieEditor : public juce::AudioProcessorEditor
{
public:
    explicit MellonieEditor (MellonieProcessor& p) : AudioProcessorEditor (p) { setSize (400, 300); }
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
};
} // namespace mellonie
