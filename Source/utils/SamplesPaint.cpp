#include "SamplesPaint.h"

SamplesPaint::SamplesPaint (TickSettings& settings)
    : thumbCache (4), state (settings)
{
    state.addChangeListener (this);
    changeListenerCallback (nullptr);
}

SamplesPaint::~SamplesPaint()
{
    state.removeChangeListener (this);
}

void SamplesPaint::changeListenerCallback (juce::ChangeBroadcaster*)
{
    thumbnails.clear();
    const auto count = state.getSampleCount();
    for (auto i = 0; i < count; ++i)
    {
        const auto waveform = state.getSampleWaveform (i);
        if (! waveform)
            break;

        auto thumbnail = std::make_unique<juce::AudioThumbnail> (1, audioFormatManager, thumbCache);
        const auto length = waveform->length;
        juce::AudioBuffer<float> buffer (1, length);
        buffer.copyFrom (0, 0, waveform->source.get(), length);
        thumbnail->reset (1, BASE_SAMPLERATE);
        thumbnail->addBlock (0, buffer, 0, length);
        thumbnails.push_back ({ waveform->id, std::move (thumbnail) });
    }
    sendChangeMessage();
}

void SamplesPaint::drawTick (juce::Graphics& g, juce::Rectangle<int> bounds, const int idx, const float scale, juce::Colour baseColour)
{
    if (idx < 0 || static_cast<size_t> (idx) >= thumbnails.size())
        return;

    const auto& cached = thumbnails[static_cast<size_t> (idx)];
    const auto sample = state.getSample (idx);
    if (! sample || sample->length <= 0.0 || cached.sampleId != sample->id)
        return;

    const auto width = bounds.getWidth();
    const auto gain = sample->gain * scale;
    g.setColour (baseColour.withAlpha (0.3f));
    if (sample->start > 0.0)
        cached.thumbnail->drawChannels (g, bounds.removeFromLeft (static_cast<int> (width * sample->start / sample->length)), 0.0, sample->start, gain);
    if (sample->end < sample->length)
        cached.thumbnail->drawChannels (g, bounds.removeFromRight (static_cast<int> (width * (1.0 - sample->end / sample->length))), sample->end, sample->length, gain);
    g.setColour (baseColour);
    if (sample->end > sample->start)
        cached.thumbnail->drawChannels (g, bounds, sample->start, sample->end, gain);
}
