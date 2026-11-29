#pragma once

#include "model/MetronomeSettings.h"

class SamplesPaint
    : public juce::ChangeBroadcaster,
      juce::ChangeListener
{
public:
    SamplesPaint (TickSettings& state);
    ~SamplesPaint() override;

    void drawTick (juce::Graphics& g, juce::Rectangle<int> bounds, int tickIndex, float scale = 1.0f, juce::Colour baseColour = juce::Colours::white.withAlpha (0.3f));

private:
    void changeListenerCallback (juce::ChangeBroadcaster* source) override;

    juce::AudioThumbnailCache thumbCache;
    juce::AudioFormatManager audioFormatManager;
    struct SampleThumbnail
    {
        uint64_t sampleId;
        std::unique_ptr<juce::AudioThumbnail> thumbnail;
    };
    std::vector<SampleThumbnail> thumbnails;
    TickSettings& state;
};
