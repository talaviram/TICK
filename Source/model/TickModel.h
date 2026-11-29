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

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// https://www.youtube.com/watch?v=Q0vrQFyAdWI
// TODO: optimize!
class spin_lock
{
public:
    void lock() noexcept
    {
        while (flag.test_and_set())
            ;
    }
    void unlock() noexcept { flag.clear(); }
    bool try_lock() noexcept { return ! flag.test_and_set(); }

private:
    std::atomic_flag flag = ATOMIC_FLAG_INIT;
};

class scoped_lock
{
public:
    scoped_lock (spin_lock& l) : lock (l) { lock.lock(); }
    ~scoped_lock() { lock.unlock(); }

private:
    spin_lock& lock;
};

static const double BASE_SAMPLERATE = 44100.0;

/* A mono (single-channel) audio sample of up to 2.0seconds.
   Stored as (float) 32bit / 44.1khz.
 */
struct Tick
{
public:
    /* Constructor for tick. */
    Tick (const char* name, const float* const* audioToSave, int numOfSamples, int numOfChannels = 1, double sampleRate = BASE_SAMPLERATE);
    Tick (const float* const* audioToSave, int numOfSamples, int numOfChannels, double sampleRate);

    std::string getName() const;
    uint64_t getIdentity() const { return identity; }

    // Due to use of juce::AudioBuffer we return non-consts...

    /* Returns pointer to audio samples buffer.
       (It'll be resampled to last sample rate set)
       If range is set, this will point from the start pos sample.
     */
    float* getTickAudioBuffer();
    const float* getTickAudioBuffer() const;
    /* Returns length in samples.
       If range is set, length will be based on end pos.
     */
    int getLengthInSamples() const;

    /* Returns base stored data in 44.1khz
     */
    float* getTickSource();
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

    const uint64_t identity;
    std::string name;
    double lastSampleRate;

    std::unique_ptr<float[]> sample, resampled;
    size_t numOfTickSamples;
    int numOfResampledSamples;

    float gain { 1.0f };

    // allows fine tune within sample.
    double startPosInSec, endPosInSec;
};

//==============================================================================

struct Ticks
{
public:
    void addTick (std::unique_ptr<Tick>&& tickToAdd);
    void removeTick (int idx);
    void replaceTick (int idx, std::unique_ptr<Tick>&& newTick);

    void addTicks (std::vector<std::unique_ptr<Tick>> ticks, const double samplerate, bool clearTicks);

    Tick& operator[] (std::size_t idx) { return *ticks[idx]; }
    const Tick& operator[] (std::size_t idx) const { return *ticks[idx]; }

    typedef typename std::vector<std::unique_ptr<Tick>>::iterator iterator;
    typedef typename std::vector<std::unique_ptr<Tick>>::const_iterator const_iterator;

    //==============================================================================
    /** Returns a pointer to the first element in the array.
     This method is provided for compatibility with standard C++ iteration mechanisms.
     */
    inline iterator begin() noexcept
    {
        return ticks.begin();
    }

    /** Returns a pointer to the first element in the array.
     This method is provided for compatibility with standard C++ iteration mechanisms.
     */
    inline const_iterator begin() const noexcept
    {
        return ticks.begin();
    }

    /** Returns a pointer to the element which follows the last element in the array.
     This method is provided for compatibility with standard C++ iteration mechanisms.
     */
    inline iterator end() noexcept
    {
        return ticks.end();
    }

    /** Returns a pointer to the element which follows the last element in the array.
     This method is provided for compatibility with standard C++ iteration mechanisms.
     */
    inline const_iterator end() const noexcept
    {
        return ticks.end();
    }

    /** Returns a pointer to the first element in the array.
     This method is provided for compatibility with the standard C++ containers.
     */
    inline iterator data() noexcept
    {
        return begin();
    }

    /** Returns a pointer to the first element in the array.
     This method is provided for compatibility with the standard C++ containers.
     */
    inline const_iterator data() const noexcept
    {
        return begin();
    }

    void clear();
    size_t getNumOfTicks() const;

    spin_lock inuseLock;

private:
    std::vector<std::unique_ptr<Tick>> ticks;
};
