/*
  ==============================================================================

    This file was auto-generated!

    It contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>

#include "model/AbletonLink.h"
#include "model/MetronomeSettings.h"

//==============================================================================
/**
*/
class TickAudioProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    //==============================================================================
    TickAudioProcessor();
    ~TickAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    static BusesProperties getDefaultLayout();

#ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
#endif

    void processBlock (juce::AudioSampleBuffer&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    struct PlaybackStatus
    {
        juce::AudioPlayHead::PositionInfo position;
        double beatPosition = 0.0;
    };

    PlaybackStatus getPlaybackStatus() const;
    TickSettings& getModel() { return settings; }
    juce::AudioProcessorValueTreeState& getAPVTS() { return parameters; }

    void setExternalProps (juce::PropertySet* s);

#if JUCE_IOS
    AbletonLink m_link;
#endif

private:
    bool isHostSyncSupported() const;
    void timerCallback() override;

    struct PlaybackUpdate
    {
        PlaybackStatus status;
        TickSettings::Transport requested;
        std::optional<float> bpm;
        std::optional<juce::AudioPlayHead::TimeSignature> meter;
        std::optional<bool> playing;
        uint64_t sequence = 0;
    };

    void publishPlaybackStatus (PlaybackUpdate&);
    void renderTicks (juce::AudioBuffer<float>&, const juce::AudioPlayHead::TimeSignature&, double bpm, const TickSettings::Transport&, PlaybackUpdate&);

    TickSettings settings;
    std::recursive_mutex sessionMutex;
    juce::AudioPlayHead::PositionInfo playheadPosition;
    mutable juce::SpinLock playbackStatusLock;
    PlaybackUpdate latestPlayback;
    uint64_t lastFeedbackSequence = 0;
    bool internalPlaying = false;
    float internalTempo = 120.0f;
    uint64_t playRevision = 0, tempoRevision = 0, syncRevision = 0;

    struct TickState
    {
        int currentSample = -1;
        int tickLengthInSamples = 0;
        int tickStartPosition = 0;
        int beat = 0;
        float beatGain = 1.0f;
        juce::AudioSampleBuffer sample;

        void fillTickSample (juce::AudioBuffer<float>& bufferToFill);
        void addTickSample (juce::AudioBuffer<float>& bufferToFill, int startPos, int endPos);
        void clear();
    } tickState;

    juce::IIRFilter lpfFilter;
    //==============================================================================
    // Parameters
    std::atomic<float>* filterCutoff;
    std::atomic<float>* masterGain;
    juce::AudioProcessorValueTreeState parameters;
    //==============================================================================
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TickAudioProcessor)
};
