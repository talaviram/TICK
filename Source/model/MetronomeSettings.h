/*
  ==============================================================================

    MetronomeSettings.h
    Metronome settings, sample editing, and preset/session persistence
    Created: 21 Sep 2019 2:51:34pm
    Author:  Tal Aviram

  ==============================================================================
*/

#pragma once

#include "JuceHeader.h"
#include "TickModel.h"
#include <array>
#include <cstdint>
#include <mutex>
#include <optional>

#include "StateIDs.h"

// The processor owns this model. The editor uses copies of its state and
// commands, and the audio callback only accesses it after a non-blocking lock.
class TickSettings : public juce::ChangeBroadcaster
{
public:
    static constexpr int kMaxBeatAssignments = 64;

    struct BeatAssignment
    {
        int sample = 0;
        float gain = 1.0f;
    };

    struct Transport
    {
        float bpm = 120.0f;
        int numerator = 4;
        int denominator = 4;
        int preCount = 0;
        bool useHost = false;
        bool isPlaying = false;
        uint64_t tempoRevision = 0;
        uint64_t playRevision = 0;
        uint64_t syncRevision = 0;
    };

    struct Display
    {
        bool showWaveform = false;
        bool showBeatNumber = false;
        bool vertical = false;
        juce::Point<int> windowSize { 510, 300 };
    };

    struct SampleInfo
    {
        uint64_t id = 0;
        juce::String name;
        double length = 0.0;
        double start = 0.0;
        double end = 0.0;
        float gain = 1.0f;
    };

    struct PresetInfo
    {
        juce::String name;
        juce::String uuid;
        std::optional<Transport> transport;
    };

    struct Parameters
    {
        float cutoff = 20000.0f;
        float gain = 0.0f;
    };

    TickSettings();

    Transport getTransport() const;
    void setTempo (float);
    void setNumerator (int);
    void setDenominator (int);
    void setPlaying (bool);
    void setPreCount (int);
    void setHostSync (bool);

    Display getDisplay() const;
    void setShowWaveform (bool);
    void setShowBeatNumber (bool);
    void setVerticalLayout (bool);
    void setWindowSize (juce::Point<int>);

    BeatAssignment getBeat (int beat) const;
    void setBeatGain (int beat, float);
    void assignSample (int beat, int sample, bool applyToFollowingBeats = false, uint64_t expectedId = 0);

    int getSampleCount() const;
    std::optional<SampleInfo> getSample (int index) const;
    struct SampleWaveform
    {
        std::shared_ptr<const float> source;
        int length = 0;
        uint64_t id = 0;
    };

    std::optional<SampleWaveform> getSampleWaveform (int index) const;
    void setSampleGain (int index, uint64_t id, float gain);
    void setSampleRange (int index, uint64_t id, double start, double end);
    void removeSample (int index, uint64_t expectedId = 0);
    bool importSample (const juce::File&, int beat, uint64_t replaceId = 0);
    bool importSample (const juce::URL&, int beat, uint64_t replaceId = 0);
    bool importSample (const juce::String&, std::unique_ptr<juce::InputStream>, int beat, uint64_t replaceId = 0);

    juce::String getPresetName() const;
    juce::String getPresetId() const;
    bool isDirty() const;
    void clear();

    static std::optional<PresetInfo> inspectArchive (juce::ZipFile&);
    bool loadPreset (const juce::File&);
    bool savePreset (const juce::File&, bool discardTransport);
    std::optional<Parameters> loadSession (juce::ZipFile&);
    bool saveSession (juce::OutputStream&, Parameters) const;

private:
    friend class TickAudioProcessor;

    struct Sample
    {
        SampleInfo info() const;
        std::shared_ptr<Tick> tick;
        juce::String name;
        uint64_t id = 0;
    };

    static bool validBeat (int);
    static float boundedTempo (float);
    static int boundedNumerator (int);
    static int boundedDenominator (int);

    static constexpr double maxSampleSeconds = 2.0;
    static std::shared_ptr<Tick> readSample (juce::AudioFormatReader&);
    static std::shared_ptr<Tick> readArchiveSample (juce::ZipFile&, int, juce::String&);
    static Transport readArchiveTransport (const juce::ValueTree&);

    void setSampleRate (double);
    void applyPlaybackFeedback (const Transport&, std::optional<float> bpm, std::optional<juce::AudioPlayHead::TimeSignature>, std::optional<bool> playing);
    bool hasSample (int index) const;
    bool addImportedSample (const juce::String&, std::unique_ptr<juce::AudioFormatReader>, int beat, uint64_t replaceId);

    std::optional<Parameters> loadArchive (juce::ZipFile&);
    bool writeArchive (juce::OutputStream&, std::optional<Parameters>, bool discardTransport, const juce::String* name = nullptr) const;

    mutable juce::SpinLock lock;
    std::array<BeatAssignment, kMaxBeatAssignments> beats {};
    Transport transport;
    Display display;
    std::vector<Sample> samples;
    juce::String presetName { "Empty" };
    juce::String presetId;
    bool dirty = false;
    uint64_t nextSampleId = 1;
    double sampleRate = BASE_SAMPLERATE;

    std::mutex importMutex;
    juce::AudioFormatManager formatManager;
};
