/*
  ==============================================================================

    TickModel.cpp
    Created: 13 Sep 2019 9:36:39am
    Author:  Tal Aviram

  ==============================================================================
*/

#include "TickModel.h"

#include "../libsamplerate/src/samplerate.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <utility>

static const auto maxSamples = 2.0 * BASE_SAMPLERATE;

static std::atomic<uint64_t> nextIdentity { 1 };

Tick::Tick (const char* tickName, const float* const* audioToSave, const int numOfSamples, const int numOfChannels, double sampleRate) : identity (nextIdentity.fetch_add (1, std::memory_order_relaxed)), name (tickName), lastSampleRate (BASE_SAMPLERATE), resampled ({}), numOfResampledSamples (0), startPosInSec (0), endPosInSec (numOfSamples / BASE_SAMPLERATE)
{
    // limit to sample up to 2 seconds.
    const auto samplesToRead = fmin (numOfSamples, 2.0 * sampleRate);
    const auto resampleRatio = BASE_SAMPLERATE / sampleRate;
    numOfTickSamples = static_cast<size_t> (fmin (round (samplesToRead * resampleRatio), maxSamples));

    endPosInSec = getSourceLengthInSec();
    sample = std::make_unique<float[]> (numOfTickSamples); // this also zeros out samples.
    auto summing_buffer = std::make_unique<float[]> (numOfTickSamples);
    const auto gainFactor = 1.0f / numOfChannels;

    for (auto ch = 0; ch < numOfChannels; ch++)
    {
        // needs resample?
        if (resampleRatio != 1.0)
        {
            mono_resample (audioToSave[ch], summing_buffer.get(), resampleRatio, (size_t) numOfSamples, numOfTickSamples);
        }
        else
        {
            memcpy (summing_buffer.get(), audioToSave[ch], numOfTickSamples * sizeof (float));
        }

        // sum inputs
        for (size_t sidx = 0; sidx < numOfTickSamples; sidx++)
            sample[sidx] = gainFactor * summing_buffer[sidx];
    }
}

Tick::Tick (const float* const* source, int length, int channels, double rate)
    : Tick ("", source, length, channels, rate)
{
}

std::string Tick::getName() const
{
    return name;
}

void Tick::mono_resample (const float* src, float* dst, double ratio, const size_t numOfInSamples, const size_t numOfOutSamples)
{
    SRC_DATA src_data;
    src_data.data_in = src;
    src_data.input_frames = (long) numOfInSamples;
    src_data.src_ratio = ratio;
    src_data.output_frames = static_cast<long> (numOfOutSamples);
    src_data.data_out = dst;
    // resample single channel
    [[maybe_unused]] const auto res = src_simple (&src_data, SRC_SINC_BEST_QUALITY, 1);
    assert (res == 0);
}

int Tick::getLengthInSamples() const
{
    const auto capacity = resampled ? numOfResampledSamples : getSourceLengthInSamples();
    if (endPosInSec <= 0.0)
        return capacity;
    const auto start = std::clamp (static_cast<int> (round (startPosInSec * getSampleRate())), 0, capacity);
    const auto end = std::clamp (static_cast<int> (round (endPosInSec * getSampleRate())), start, capacity);
    return end - start;
}

int Tick::getSourceLengthInSamples() const
{
    return static_cast<int> (numOfTickSamples);
}

double Tick::getSourceLengthInSec() const
{
    return getSourceLengthInSamples() / BASE_SAMPLERATE;
}

void Tick::setSampleRate (double newSampleRate)
{
    lastSampleRate = newSampleRate;
    const auto newRatio = newSampleRate / BASE_SAMPLERATE;
    numOfResampledSamples = 0;
    resampled.reset();

    if (newRatio == 1.0)
        return;

    numOfResampledSamples = static_cast<int> (round (numOfTickSamples * newRatio));
    resampled = std::make_unique<float[]> (static_cast<size_t> (numOfResampledSamples));
    mono_resample (sample.get(), resampled.get(), newRatio, (size_t) numOfTickSamples, (size_t) numOfResampledSamples);
}

double Tick::getSampleRate() const
{
    return lastSampleRate;
}

float* Tick::getTickAudioBuffer()
{
    return const_cast<float*> (std::as_const (*this).getTickAudioBuffer());
}

const float* Tick::getTickAudioBuffer() const
{
    const auto startPos = (int) round (getSampleRate() * startPosInSec);
    if (resampled)
        return resampled.get() + startPos;
    return sample.get() + startPos;
}

float* Tick::getTickSource()
{
    return sample.get();
}

const float* Tick::getTickSource() const
{
    return sample.get();
}

double Tick::getStartInSec() const
{
    return startPosInSec;
}

double Tick::getEndInSec() const
{
    return endPosInSec;
}

void Tick::setRange (double startInSec, double endInSec)
{
    assert (startInSec >= 0 && round (endInSec * BASE_SAMPLERATE) <= numOfTickSamples);
    startPosInSec = startInSec;
    endPosInSec = endInSec;
}

float Tick::getGain() const
{
    return gain;
}

void Tick::setGain (float newGain)
{
    gain = newGain;
}

void Ticks::addTick (std::unique_ptr<Tick>&& tickToAdd)
{
    const scoped_lock sl (inuseLock);
    ticks.push_back (std::move (tickToAdd));
    printf ("Tick was added!\n");
}

void Ticks::replaceTick (const int idx, std::unique_ptr<Tick>&& newTick)
{
    const scoped_lock sl (inuseLock);
    ticks[(size_t) idx] = std::move (newTick);
    printf ("Tick was replaced!\n");
}

void Ticks::removeTick (int idx)
{
    const scoped_lock sl (inuseLock);
    assert (idx >= 0 && idx < (int) ticks.size());
    ticks.erase (ticks.begin() + idx);
    printf ("Tick was removed!\n");
}

void Ticks::clear()
{
    const scoped_lock sl (inuseLock);
    ticks.clear();
    printf ("Tick was cleared!\n");
}

void Ticks::addTicks (std::vector<std::unique_ptr<Tick>> ticksToAdd, const double samplerate, const bool clearTicks)
{
    const scoped_lock sl (inuseLock);
    if (clearTicks)
        ticks.clear();

    for (auto& tick : ticksToAdd)
    {
        tick->setSampleRate (samplerate > 0 ? samplerate : BASE_SAMPLERATE);
        ticks.push_back (std::move (tick));
    }
    ticksToAdd.clear();
}

size_t Ticks::getNumOfTicks() const
{
    return ticks.size();
}
