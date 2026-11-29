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
