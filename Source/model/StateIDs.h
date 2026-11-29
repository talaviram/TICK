#pragma once

#include "JuceHeader.h"

namespace IDs
{
#define DECLARE_ID(name) const juce::Identifier name (#name);

    DECLARE_ID (TICK_SETTINGS)

    DECLARE_ID (presetName)
    DECLARE_ID (uuid)

    DECLARE_ID (viewSize)

    DECLARE_ID (useHostTransport)
    DECLARE_ID (filterCutoff)
    DECLARE_ID (masterGain)
    DECLARE_ID (showWaveform)
    DECLARE_ID (showBeatNumber)
    DECLARE_ID (isVertical)

    DECLARE_ID (BEAT)
    DECLARE_ID (index)
    DECLARE_ID (tickId)
    DECLARE_ID (gain)

    DECLARE_ID (TRANSPORT)
    DECLARE_ID (numerator)
    DECLARE_ID (denumerator)
    DECLARE_ID (bpm)
    DECLARE_ID (isPlaying)
    DECLARE_ID (preCount)

    DECLARE_ID (numOfTicks)

#undef DECLARE_ID
} // namespace IDs
