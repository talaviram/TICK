#include "MetronomeSettings.h"

#include <algorithm>
#include <cmath>

using namespace juce;

bool TickSettings::validBeat (int index)
{
    return isPositiveAndBelow (index, TickSettings::kMaxBeatAssignments);
}

float TickSettings::boundedTempo (float bpm)
{
    return std::isfinite (bpm) ? jlimit (1.0f, 999.0f, bpm) : 120.0f;
}

int TickSettings::boundedNumerator (int numerator)
{
    return jlimit (1, TickSettings::kMaxBeatAssignments, numerator);
}

int TickSettings::boundedDenominator (int denominator)
{
    return jlimit (1, 128, denominator);
}

TickSettings::TickSettings()
{
    formatManager.registerBasicFormats();
}

TickSettings::Transport TickSettings::getTransport() const
{
    const SpinLock::ScopedLockType guard (lock);
    return transport;
}

void TickSettings::setTempo (float bpm)
{
    const SpinLock::ScopedLockType guard (lock);
    bpm = boundedTempo (bpm);
    if (transport.bpm != bpm)
    {
        transport.bpm = bpm;
        ++transport.tempoRevision;
        dirty = true;
    }
}

void TickSettings::setNumerator (int numerator)
{
    const SpinLock::ScopedLockType guard (lock);
    numerator = boundedNumerator (numerator);
    dirty |= transport.numerator != numerator;
    transport.numerator = numerator;
}

void TickSettings::setDenominator (int denominator)
{
    const SpinLock::ScopedLockType guard (lock);
    denominator = boundedDenominator (denominator);
    dirty |= transport.denominator != denominator;
    transport.denominator = denominator;
}

void TickSettings::setPlaying (bool playing)
{
    const SpinLock::ScopedLockType guard (lock);
    if (transport.isPlaying != playing)
    {
        transport.isPlaying = playing;
        ++transport.playRevision;
    }
}

void TickSettings::setPreCount (int bars)
{
    const SpinLock::ScopedLockType guard (lock);
    bars = std::max (0, bars);
    dirty |= transport.preCount != bars;
    transport.preCount = bars;
}

void TickSettings::setHostSync (bool useHost)
{
    const SpinLock::ScopedLockType guard (lock);
    if (transport.useHost != useHost)
    {
        transport.useHost = useHost;
        ++transport.syncRevision;
        dirty = true;
    }
}

void TickSettings::applyPlaybackFeedback (const Transport& rendered, std::optional<float> bpm, std::optional<AudioPlayHead::TimeSignature> meter, std::optional<bool> playing)
{
    const SpinLock::ScopedLockType guard (lock);
    if (transport.syncRevision != rendered.syncRevision)
        return;

    if (bpm && transport.tempoRevision == rendered.tempoRevision)
    {
        const auto next = boundedTempo (*bpm);
        dirty |= transport.bpm != next;
        transport.bpm = next;
    }
    if (meter && transport.useHost)
    {
        const auto numerator = boundedNumerator (meter->numerator);
        const auto denominator = boundedDenominator (meter->denominator);
        dirty |= transport.numerator != numerator || transport.denominator != denominator;
        transport.numerator = numerator;
        transport.denominator = denominator;
    }
    if (playing && transport.playRevision == rendered.playRevision)
        transport.isPlaying = *playing;
}

TickSettings::Display TickSettings::getDisplay() const
{
    const SpinLock::ScopedLockType guard (lock);
    return display;
}

void TickSettings::setShowWaveform (bool show)
{
    const SpinLock::ScopedLockType guard (lock);
    dirty |= display.showWaveform != show;
    display.showWaveform = show;
}

void TickSettings::setShowBeatNumber (bool show)
{
    const SpinLock::ScopedLockType guard (lock);
    dirty |= display.showBeatNumber != show;
    display.showBeatNumber = show;
}

void TickSettings::setVerticalLayout (bool vertical)
{
    const SpinLock::ScopedLockType guard (lock);
    dirty |= display.vertical != vertical;
    display.vertical = vertical;
}

void TickSettings::setWindowSize (Point<int> size)
{
    const SpinLock::ScopedLockType guard (lock);
    dirty |= display.windowSize != size;
    display.windowSize = size;
}

String TickSettings::getPresetName() const
{
    const SpinLock::ScopedLockType guard (lock);
    return presetName;
}

String TickSettings::getPresetId() const
{
    const SpinLock::ScopedLockType guard (lock);
    return presetId;
}

bool TickSettings::isDirty() const
{
    const SpinLock::ScopedLockType guard (lock);
    return dirty;
}

void TickSettings::clear()
{
    std::vector<Sample> removed;
    {
        const SpinLock::ScopedLockType guard (lock);
        presetName = "Empty";
        presetId.clear();
        beats = {};
        removed.swap (samples);
        dirty = true;
    }
    sendChangeMessage();
}

std::shared_ptr<Tick> TickSettings::readSample (AudioFormatReader& reader)
{
    if (! std::isfinite (reader.sampleRate) || reader.sampleRate < 1000 || reader.sampleRate > 768000
        || reader.lengthInSamples <= 0 || reader.numChannels == 0 || reader.numChannels > 64)
        return {};

    const auto length = static_cast<int> (std::min (reader.lengthInSamples, static_cast<int64> (maxSampleSeconds * reader.sampleRate)));
    AudioBuffer<float> data (static_cast<int> (reader.numChannels), length);
    if (! reader.read (data.getArrayOfWritePointers(), data.getNumChannels(), 0, length))
        return {};

    auto tick = std::make_shared<Tick> (data.getArrayOfReadPointers(), length, data.getNumChannels(), reader.sampleRate);
    if (tick->getSourceLengthInSamples() == 0)
        return {};

    tick->setRange (0.0, tick->getSourceLengthInSec());
    return tick;
}

TickSettings::BeatAssignment TickSettings::getBeat (int beat) const
{
    const SpinLock::ScopedLockType guard (lock);
    return validBeat (beat) ? beats[static_cast<size_t> (beat)] : BeatAssignment {};
}

void TickSettings::setBeatGain (int beat, float gain)
{
    if (! validBeat (beat) || ! std::isfinite (gain))
        return;

    const SpinLock::ScopedLockType guard (lock);
    auto& assignment = beats[static_cast<size_t> (beat)];
    gain = jlimit (0.0f, 1.0f, gain);
    dirty |= assignment.gain != gain;
    assignment.gain = gain;
}

void TickSettings::assignSample (int beat, int sample, bool onward, uint64_t expectedId)
{
    const SpinLock::ScopedLockType guard (lock);
    if (! validBeat (beat) || ! hasSample (sample) || (expectedId != 0 && samples[static_cast<size_t> (sample)].id != expectedId))
        return;

    for (auto i = beat; i < (onward ? kMaxBeatAssignments : beat + 1); ++i)
    {
        auto& assignment = beats[static_cast<size_t> (i)];
        dirty |= assignment.sample != sample;
        assignment.sample = sample;
    }
}

bool TickSettings::hasSample (int index) const
{
    return index >= 0 && static_cast<size_t> (index) < samples.size();
}

TickSettings::SampleInfo TickSettings::Sample::info() const
{
    return { id, name, tick->getSourceLengthInSec(), tick->getStartInSec(), tick->getEndInSec(), tick->getGain() };
}

int TickSettings::getSampleCount() const
{
    const SpinLock::ScopedLockType guard (lock);
    return static_cast<int> (samples.size());
}

std::optional<TickSettings::SampleInfo> TickSettings::getSample (int index) const
{
    const SpinLock::ScopedLockType guard (lock);
    if (hasSample (index))
        return samples[static_cast<size_t> (index)].info();
    return std::nullopt;
}

std::optional<TickSettings::SampleWaveform> TickSettings::getSampleWaveform (int index) const
{
    const SpinLock::ScopedLockType guard (lock);
    if (! hasSample (index))
        return std::nullopt;

    const auto& sample = samples[static_cast<size_t> (index)];
    return SampleWaveform { std::shared_ptr<const float> (sample.tick, sample.tick->getTickSource()),
                            sample.tick->getSourceLengthInSamples(),
                            sample.id };
}

void TickSettings::setSampleGain (int index, uint64_t id, float gain)
{
    const SpinLock::ScopedLockType guard (lock);
    if (! hasSample (index) || ! std::isfinite (gain))
        return;

    auto& sample = samples[static_cast<size_t> (index)];
    if (sample.id == id)
    {
        dirty |= sample.tick->getGain() != gain;
        sample.tick->setGain (gain);
    }
}

void TickSettings::setSampleRange (int index, uint64_t id, double start, double end)
{
    const SpinLock::ScopedLockType guard (lock);
    if (! hasSample (index) || ! std::isfinite (start) || ! std::isfinite (end))
        return;

    auto& sample = samples[static_cast<size_t> (index)];
    if (sample.id == id)
    {
        const auto length = sample.tick->getSourceLengthInSec();
        end = end <= 0.0 ? length : std::min (length, end);
        start = jlimit (0.0, end, start);
        dirty |= sample.tick->getStartInSec() != start || sample.tick->getEndInSec() != end;
        sample.tick->setRange (start, end);
    }
}

void TickSettings::removeSample (int index, uint64_t expectedId)
{
    std::shared_ptr<Tick> removed;
    {
        const SpinLock::ScopedLockType guard (lock);
        if (! hasSample (index) || (expectedId != 0 && samples[static_cast<size_t> (index)].id != expectedId))
            return;

        removed = std::move (samples[static_cast<size_t> (index)].tick);
        samples.erase (samples.begin() + index);
        for (auto& beat : beats)
        {
            if (beat.sample > index)
                --beat.sample;
            else if (beat.sample == index)
                beat.sample = std::max (0, index - 1);
        }
        dirty = true;
    }
    sendChangeMessage();
}

bool TickSettings::importSample (const File& file, int beat, uint64_t replaceId)
{
    const std::lock_guard<std::mutex> guard (importMutex);
    return addImportedSample (file.getFileNameWithoutExtension(),
                              std::unique_ptr<AudioFormatReader> (formatManager.createReaderFor (file)),
                              beat,
                              replaceId);
}

bool TickSettings::importSample (const URL& url, int beat, uint64_t replaceId)
{
#if JUCE_ANDROID
    auto stream = AndroidDocument::fromDocument (url).createInputStream();
#else
    std::unique_ptr<InputStream> stream (URLInputSource (url).createInputStream());
#endif
    return importSample (url.getFileName().upToLastOccurrenceOf (".", false, false), std::move (stream), beat, replaceId);
}

bool TickSettings::importSample (const String& name, std::unique_ptr<InputStream> stream, int beat, uint64_t replaceId)
{
    if (stream == nullptr)
        return false;

    const std::lock_guard<std::mutex> guard (importMutex);
    return addImportedSample (name, std::unique_ptr<AudioFormatReader> (formatManager.createReaderFor (std::move (stream))), beat, replaceId);
}

bool TickSettings::addImportedSample (const String& name, std::unique_ptr<AudioFormatReader> reader, int beat, uint64_t replaceId)
{
    if (reader == nullptr || (replaceId == 0 && ! validBeat (beat)))
        return false;

    auto tick = readSample (*reader);
    if (tick == nullptr)
        return false;

    std::shared_ptr<Tick> replaced;
    for (;;)
    {
        double rate;
        {
            const SpinLock::ScopedLockType guard (lock);
            rate = sampleRate;
        }
        tick->setSampleRate (rate);

        const SpinLock::ScopedLockType guard (lock);
        if (sampleRate != rate)
            continue;

        if (replaceId == 0)
        {
            samples.push_back ({ std::move (tick), name, nextSampleId++ });
            beats[static_cast<size_t> (beat)].sample = static_cast<int> (samples.size() - 1);
        }
        else
        {
            const auto sample = std::find_if (samples.begin(), samples.end(), [replaceId] (const auto& item)
                                              { return item.id == replaceId; });
            if (sample == samples.end())
                return false;
            replaced = std::move (sample->tick);
            *sample = { std::move (tick), name, nextSampleId++ };
        }

        dirty = true;
        break;
    }
    sendChangeMessage();
    return true;
}

void TickSettings::setSampleRate (double rate)
{
    const SpinLock::ScopedLockType guard (lock);
    if (rate == sampleRate)
        return;

    sampleRate = rate;
    for (auto& sample : samples)
        sample.tick->setSampleRate (rate);
}
