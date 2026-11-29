/*
  ==============================================================================

    This file was auto-generated!

    It contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

#include "utils/UtilityFunctions.h"

AudioProcessor::BusesProperties TickAudioProcessor::getDefaultLayout()
{
    // workaround to Ableton Live 10
    if (PluginHostType::getPluginLoadedAs() == AudioProcessor::wrapperType_VST3)
        return BusesProperties()
            .withInput ("Input", AudioChannelSet::stereo(), true)
            .withOutput ("Output", AudioChannelSet::stereo(), true);

    return BusesProperties()
#if ! JucePlugin_IsMidiEffect
#if ! JucePlugin_IsSynth
        .withInput ("Input", AudioChannelSet::stereo(), true)
#endif
        .withOutput ("Output", AudioChannelSet::stereo(), true)
#endif
        ;
}

//==============================================================================
TickAudioProcessor::TickAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
    : AudioProcessor (getDefaultLayout())
#endif
      ,
      parameters (*this, nullptr, Identifier (JucePlugin_Name), { std::make_unique<AudioParameterFloat> (ParameterID (IDs::filterCutoff.toString(), 1), // parameter ID
                                                                                                         "Filter Cutoff", // parameter name
                                                                                                         TickUtils::makeLogarithmicRange<float> (100.0, 20000.0f),
                                                                                                         20000.0f,
                                                                                                         AudioParameterFloatAttributes().withStringFromValueFunction ([] (auto val, auto)
                                                                                                                                                                      { return String (roundToInt (val)) + "Hz"; })
                                                                                                             .withLabel ("Hz")),
                                                                  std::make_unique<AudioParameterFloat> (ParameterID (IDs::masterGain.toString(), 1), // parameter ID
                                                                                                         "Master Gain", // parameter name
                                                                                                         NormalisableRange<float> (-60.0f, 6.0f),
                                                                                                         0.0f,
                                                                                                         AudioParameterFloatAttributes().withStringFromValueFunction ([] (auto val, auto)
                                                                                                                                                                      { return String (roundToInt (val)) + "dB"; })
                                                                                                             .withLabel ("dB")) })
{
    filterCutoff = parameters.getRawParameterValue (IDs::filterCutoff.toString());
    masterGain = parameters.getRawParameterValue (IDs::masterGain.toString());

    // load default preset
    setStateInformation (BinaryData::factory_default_preset, BinaryData::factory_default_presetSize);

    settings.setHostSync (isHostSyncSupported());
    startTimerHz (50);
}

TickAudioProcessor::~TickAudioProcessor()
{
    stopTimer();
}

void TickAudioProcessor::setExternalProps (juce::PropertySet* s)
{
    static_cast<TickAudioProcessorEditor*> (getActiveEditor())->standaloneProps = s;
}

//==============================================================================
const String TickAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool TickAudioProcessor::acceptsMidi() const
{
#if JucePlugin_WantsMidiInput
    return true;
#else
    return false;
#endif
}

bool TickAudioProcessor::producesMidi() const
{
#if JucePlugin_ProducesMidiOutput
    return true;
#else
    return false;
#endif
}

bool TickAudioProcessor::isMidiEffect() const
{
#if JucePlugin_IsMidiEffect
    return true;
#else
    return false;
#endif
}

double TickAudioProcessor::getTailLengthSeconds() const
{
    return 2.0;
}

int TickAudioProcessor::getNumPrograms()
{
    return 1; // NB: some hosts don't cope very well if you tell them there are 0 programs,
        // so this should be at least 1, even if you're not really implementing programs.
}

int TickAudioProcessor::getCurrentProgram()
{
    return 0;
}

void TickAudioProcessor::setCurrentProgram (int /*index*/)
{
}

const String TickAudioProcessor::getProgramName (int /*index*/)
{
    return {};
}

void TickAudioProcessor::changeProgramName (int /*index*/, const String& /*newName*/)
{
}

//==============================================================================
void TickAudioProcessor::prepareToPlay (double sampleRate, int /*samplesPerBlock*/)
{
    settings.setSampleRate (sampleRate);
    tickState.sample.setSize (1, static_cast<int> (std::ceil (2.0 * sampleRate)));
    tickState.sample.clear();
    tickState.clear();
    lpfFilter.reset();
    playheadPosition = {};
    const auto requested = settings.getTransport();
    internalTempo = requested.bpm;
    internalPlaying = requested.isPlaying;
    playRevision = requested.playRevision;
    tempoRevision = requested.tempoRevision;
    syncRevision = requested.syncRevision;
}

void TickAudioProcessor::releaseResources()
{
    // When playback stops, you can use this as an opportunity to free up any
    // spare memory, etc.
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool TickAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // standalone can assert due to different layouts!
    if (wrapperType == wrapperType_Standalone)
        return true;

#if JucePlugin_IsMidiEffect
    ignoreUnused (layouts);
    return true;
#else
    // This is the place where you check if the layout is supported.
    // In this template code we only support mono or stereo.
    if (layouts.getMainOutputChannelSet() != AudioChannelSet::mono()
        && layouts.getMainOutputChannelSet() != AudioChannelSet::stereo())
        return false;

        // This checks if the input layout matches the output layout
#if ! JucePlugin_IsSynth
    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;
#endif

    return true;
#endif
}
#endif

bool TickAudioProcessor::isHostSyncSupported() const
{
    return wrapperType != AudioProcessor::wrapperType_Standalone;
}

void TickAudioProcessor::processBlock (AudioSampleBuffer& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    buffer.clear();

    const SpinLock::ScopedTryLockType modelGuard (settings.lock);
    if (! modelGuard.isLocked())
        return;

    const auto requested = settings.transport;
    PlaybackUpdate update;
    update.requested = requested;
    const bool hostSync = isHostSyncSupported() && requested.useHost;

    if (hostSync)
    {
        if (auto* host = getPlayHead())
            playheadPosition = host->getPosition().orFallback (AudioPlayHead::PositionInfo {});
        else
            playheadPosition = {};

        if (const auto bpm = playheadPosition.getBpm(); bpm.hasValue())
            update.bpm = static_cast<float> (*bpm);
        if (const auto meter = playheadPosition.getTimeSignature(); meter.hasValue())
            update.meter = *meter;
    }
    else
    {
        const bool syncChanged = syncRevision != requested.syncRevision;
        const bool playChanged = playRevision != requested.playRevision;
        const bool tempoChanged = tempoRevision != requested.tempoRevision;
        if (playChanged || syncChanged)
            internalPlaying = requested.isPlaying;
        if (tempoChanged || syncChanged)
            internalTempo = requested.bpm;

#if JUCE_IOS
        AbletonLink::Requests requests;
        if (playChanged || syncChanged || playheadPosition.getIsPlaying() != internalPlaying)
            requests.isPlaying = internalPlaying;
        if (tempoChanged || syncChanged)
            requests.bpm = internalTempo;
#endif

        const auto wasPlaying = playheadPosition.getIsPlaying() && ! syncChanged;
        playheadPosition.setIsPlaying (internalPlaying);
        playheadPosition.setTimeSignature (AudioPlayHead::TimeSignature { requested.numerator, requested.denominator });
        playheadPosition.setBpm (internalTempo);
        if (internalPlaying && wasPlaying)
        {
            const auto seconds = buffer.getNumSamples() / getSampleRate();
            playheadPosition.setPpqPosition (playheadPosition.getPpqPosition().orFallback (0.0) + internalTempo / 60.0 * seconds);
            playheadPosition.setTimeInSamples (playheadPosition.getTimeInSamples().orFallback (0) + buffer.getNumSamples());
            playheadPosition.setTimeInSeconds (playheadPosition.getTimeInSeconds().orFallback (0.0) + seconds);
        }
        else
        {
            playheadPosition.setPpqPosition ({});
            playheadPosition.setPpqPositionOfLastBarStart ({});
            playheadPosition.setTimeInSamples ({});
            playheadPosition.setTimeInSeconds ({});
            tickState.clear();
        }

#if JUCE_IOS
        if (m_link.isLinkConnected())
        {
            m_link.linkPosition (playheadPosition, requests);
            internalPlaying = playheadPosition.getIsPlaying();
            internalTempo = static_cast<float> (playheadPosition.getBpm().orFallback (internalTempo));
            update.bpm = internalTempo;
            update.playing = internalPlaying;
        }
#endif
        if (! internalPlaying && requested.isPlaying)
            update.playing = false;
    }

    playRevision = requested.playRevision;
    tempoRevision = requested.tempoRevision;
    syncRevision = requested.syncRevision;

    const auto bpm = playheadPosition.getBpm().orFallback (120.0);
    const auto meter = playheadPosition.getTimeSignature().orFallback (AudioPlayHead::TimeSignature { 4, 4 });
    if (playheadPosition.getIsPlaying() && std::isfinite (bpm) && bpm > 0.0
        && meter.numerator > 0 && meter.denominator > 0 && getSampleRate() > 0.0)
    {
        renderTicks (buffer, meter, bpm, requested, update);
        buffer.applyGain (Decibels::decibelsToGain (masterGain->load()));
    }
    else if (! playheadPosition.getIsPlaying())
    {
        tickState.clear();
    }

    publishPlaybackStatus (update);
}

void TickAudioProcessor::renderTicks (AudioBuffer<float>& buffer, const AudioPlayHead::TimeSignature& meter, double bpm, const TickSettings::Transport& requested, PlaybackUpdate& update)
{
    const auto ppq = playheadPosition.getPpqPosition().orFallback (0.0);
    const auto lastBarStart = playheadPosition.getPpqPositionOfLastBarStart().orFallback (0.0);
    const auto position = ppq - lastBarStart;
    if (! std::isfinite (position))
        return;

    const auto beatsPerSecond = bpm / 60.0;
    const auto samplesPerBeat = getSampleRate() / beatsPerSecond;
    const auto quartersPerTick = 4.0 / meter.denominator;
    const auto samplesPerTick = quartersPerTick * samplesPerBeat;
    if (! std::isfinite (samplesPerTick) || samplesPerTick < 1.0 || ! std::isfinite (position / quartersPerTick))
        return;

    const auto blockLength = buffer.getNumSamples() / samplesPerBeat;
    const auto tickLength = roundToInt (std::min (std::ceil (samplesPerTick),
                                                  static_cast<double> (std::numeric_limits<int>::max() / 2)));

    if ((! isHostSyncSupported() || ! requested.useHost) && requested.preCount > 0
        && std::floor ((position + 2.0 * blockLength) / quartersPerTick / meter.numerator) >= requested.preCount)
    {
        internalPlaying = false;
        update.playing = false;
    }

    if (settings.samples.empty())
    {
        tickState.clear();
        return;
    }

    tickState.tickStartPosition = 0;
    const auto phase = std::fmod (position, quartersPerTick);
    auto nextTick = phase == 0.0 ? 0.0 : quartersPerTick - phase;
    while (nextTick < blockLength)
    {
        const auto startSample = roundToInt (nextTick * samplesPerBeat);
        nextTick += quartersPerTick;
        tickState.beat = roundToInt (std::floor (std::fmod ((position + nextTick) / quartersPerTick, meter.numerator)));
        if (tickState.beat <= 0)
            tickState.beat += meter.numerator;

        const auto beat = static_cast<size_t> (jlimit (1, TickSettings::kMaxBeatAssignments, tickState.beat) - 1);
        const auto& assignment = settings.beats[beat];
        const auto sample = static_cast<size_t> (jlimit (0, static_cast<int> (settings.samples.size()) - 1, assignment.sample));
        const auto& tick = *settings.samples[sample].tick;
        const auto length = tick.getLengthInSamples();
        if (length <= 0)
        {
            tickState.currentSample = -1;
            continue;
        }

        // The buffer reserves room for a two-second sample in prepareToPlay.
        tickState.sample.setSize (1, length, false, false, true);
        tickState.sample.copyFrom (0, 0, tick.getTickAudioBuffer(), length);
        tickState.sample.applyGain (tick.getGain());
        const auto cutoff = std::min (static_cast<double> (filterCutoff->load()), 0.49 * getSampleRate());
        lpfFilter.setCoefficients (IIRCoefficients::makeLowPass (getSampleRate(), cutoff));
        lpfFilter.processSamples (tickState.sample.getWritePointer (0), length);
        if (tickState.currentSample >= 0)
            TickUtils::fadeOut (tickState.sample);
        TickUtils::processClip (tickState.sample);
        tickState.beatGain = assignment.gain;
        tickState.addTickSample (buffer, startSample, tickLength);
    }
    tickState.fillTickSample (buffer);
}

void TickAudioProcessor::publishPlaybackStatus (PlaybackUpdate& update)
{
    const auto ppq = playheadPosition.getPpqPosition().orFallback (0.0);
    const auto meter = playheadPosition.getTimeSignature().orFallback (AudioPlayHead::TimeSignature { 4, 4 });
    update.status.position = playheadPosition;
    update.status.beatPosition = tickState.beat;
    if (meter.denominator > 0 && std::isfinite (ppq))
    {
        const auto quartersPerBeat = 4.0 / meter.denominator;
        update.status.beatPosition += std::fmod (ppq, quartersPerBeat) / quartersPerBeat;
    }

    const SpinLock::ScopedTryLockType guard (playbackStatusLock);
    if (guard.isLocked())
    {
        update.sequence = latestPlayback.sequence + 1;
        latestPlayback = update;
    }
}

TickAudioProcessor::PlaybackStatus TickAudioProcessor::getPlaybackStatus() const
{
    const SpinLock::ScopedLockType guard (playbackStatusLock);
    return latestPlayback.status;
}

void TickAudioProcessor::timerCallback()
{
    PlaybackUpdate update;
    {
        const SpinLock::ScopedLockType guard (playbackStatusLock);
        update = latestPlayback;
    }

    if (update.sequence != lastFeedbackSequence)
    {
        lastFeedbackSequence = update.sequence;
        if (update.bpm || update.meter || update.playing)
            settings.applyPlaybackFeedback (update.requested, update.bpm, update.meter, update.playing);
    }
}

//==============================================================================
bool TickAudioProcessor::hasEditor() const
{
    return true;
}

AudioProcessorEditor* TickAudioProcessor::createEditor()
{
    return new TickAudioProcessorEditor (*this);
}

//==============================================================================
void TickAudioProcessor::getStateInformation (MemoryBlock& destData)
{
    const std::lock_guard<std::recursive_mutex> guard (sessionMutex);
    MemoryBlock archive;
    {
        MemoryOutputStream stream (archive, false);
        if (! settings.saveSession (stream, { filterCutoff->load(), masterGain->load() }))
            return;
    }
    destData = std::move (archive);
}

void TickAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return;

    const std::lock_guard<std::recursive_mutex> guard (sessionMutex);
    MemoryInputStream stream (data, static_cast<size_t> (sizeInBytes), false);
    ZipFile archive (stream);
    if (const auto loaded = settings.loadSession (archive))
    {
        auto* cutoff = parameters.getParameter (IDs::filterCutoff);
        cutoff->setValueNotifyingHost (cutoff->convertTo0to1 (loaded->cutoff));
        auto* gain = parameters.getParameter (IDs::masterGain);
        gain->setValueNotifyingHost (gain->convertTo0to1 (loaded->gain));
    }
}

void TickAudioProcessor::TickState::addTickSample (AudioBuffer<float>& bufferToFill, int startPos, int length)
{
    currentSample = 0;
    tickStartPosition = startPos;
    tickLengthInSamples = length;
    fillTickSample (bufferToFill);
    tickStartPosition = -1;
}

void TickAudioProcessor::TickState::fillTickSample (AudioBuffer<float>& bufferToFill)
{
    if (tickStartPosition < 0 || tickStartPosition >= bufferToFill.getNumSamples())
        return; // fillTick was consumed

    if (currentSample < 0)
        return; // not active tick.

    auto constrainedLength = jmin (tickLengthInSamples - currentSample, sample.getNumSamples() - currentSample, bufferToFill.getNumSamples() - tickStartPosition);
    if (constrainedLength <= 0)
    {
        currentSample = -1;
        return;
    }
    const auto maxSampleChannelIndex = sample.getNumChannels() - 1;
    for (auto ch = 0; ch < bufferToFill.getNumChannels(); ch++)
    {
        bufferToFill.copyFrom (ch, tickStartPosition, sample, jlimit (0, maxSampleChannelIndex, ch), currentSample, constrainedLength);
    }

    bufferToFill.applyGain (beatGain);

    currentSample += constrainedLength;
    if (currentSample == sample.getNumSamples())
    {
        currentSample = -1; // mark as not valid.
    }
}

void TickAudioProcessor::TickState::clear()
{
    currentSample = -1;
    tickLengthInSamples = tickStartPosition = beat = 0;
}

//==============================================================================
// This creates new instances of the plugin..
AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TickAudioProcessor();
}
