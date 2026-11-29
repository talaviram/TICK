/*
  ==============================================================================

    TickModel.h
    Provides common models for the actual tick.
    Tick is pretty much a 'one-shot' sample to be played on a specific musical
    division.
    Created: 13 Sep 2019 9:36:39am
    Author:  Tal Aviram

  ==============================================================================
*/

#pragma once

#include <memory>

static const double BASE_SAMPLERATE = 44100.0;

/* A mono (single-channel) audio sample of up to 2.0seconds.
   Stored as (float) 32bit / 44.1khz.
 */
struct Tick
{
public:
    /* Constructor for tick. */
    Tick (const float* const* audioToSave, int numOfSamples, int numOfChannels = 1, double sampleRate = BASE_SAMPLERATE);

    /* Returns pointer to audio samples buffer.
       (It'll be resampled to last sample rate set)
       If range is set, this will point from the start pos sample.
     */
    const float* getTickAudioBuffer() const;
    /* Returns length in samples.
       If range is set, length will be based on end pos.
     */
    int getLengthInSamples() const;

    /* Returns base stored data in 44.1khz
     */
    const float* getTickSource() const;

    int getSourceLengthInSamples() const;
    double getSourceLengthInSec() const;

    /* Resample internal buffer if needed to current samplerate.
       This method *will* allocate memory.
     */
    void setSampleRate (double newSampleRate);
    double getSampleRate() const;

    float getGain() const;
    void setGain (float newGain);

    void setRange (double startInSec, double endInSec);
    double getStartInSec() const;
    double getEndInSec() const;

private:
    void mono_resample (const float* src, float* dst, double ratio, size_t numOfInSamples, size_t numOfOutSamples);

    double lastSampleRate;

    std::unique_ptr<float[]> sample, resampled;
    size_t numOfTickSamples;
    int numOfResampledSamples;

    float gain { 1.0f };

    // allows fine tune within sample.
    double startPosInSec, endPosInSec;
};
