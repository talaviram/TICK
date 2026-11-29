/*
  ==============================================================================

    JuceState.h
    Utility wrapper to use model with juce::ValueTree concepts
    Created: 21 Sep 2019 2:51:34pm
    Author:  Tal Aviram

  ==============================================================================
*/

#pragma once

#include "JuceHeader.h"
#include "TickModel.h"
#include <algorithm>
#include <optional>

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

constexpr int defaultWidth = 510;
constexpr int defaultHeight = 300;
typedef juce::Point<int> ViewDiemensions;

template <>
struct juce::VariantConverter<ViewDiemensions>
{
    static ViewDiemensions fromVar (const juce::var& v)
    {
        const auto asStr = v.toString().trim();
        const auto sep = asStr.indexOf (",");
        if (! asStr.containsAnyOf ("0123456789") || (sep <= 0 || (sep > 0 && asStr.lastIndexOf (",") != sep)))
            return { defaultWidth, defaultHeight };

        return { std::stoi (asStr.substring (0, sep).toStdString()), std::stoi (asStr.substring (sep + 1).toStdString()) };
    }

    static juce::var toVar (const ViewDiemensions& v)
    {
        return juce::String::formatted ("%d,%d", v.getX(), v.getY());
    }
};

template <typename Type, typename Constrainer>
struct ConstrainerWrapper
{
    ConstrainerWrapper() = default;

    template <typename OtherType>
    ConstrainerWrapper (const OtherType& other)
    {
        value = Constrainer::constrain (other);
    }

    bool operator== (const ConstrainerWrapper& other) const noexcept { return value == other.value; }
    bool operator!= (const ConstrainerWrapper& other) const noexcept { return value != other.value; }

    operator juce::var() const noexcept
    {
        const auto current = Constrainer::constrain (value);
        const auto rounded = juce::roundToInt (current);
        return juce::String (value, rounded == current ? 0 : 2);
    }
    operator Type() const noexcept { return Constrainer::constrain (value); }

    Type value = Type();
    bool isRounded { false };
};

struct BPMConstrainer
{
    static constexpr auto minBPM = 1.0f;
    static constexpr auto maxBPM = 999.0f;

    static float constrain (const float& v)
    {
        return juce::Range<float> (minBPM, maxBPM).clipValue (v);
    }
};

struct BeatAssignment
{
    juce::CachedValue<int> tickIdx;
    juce::CachedValue<float> gain;
};

//==============================================================================

// wrapping Ticks with juce::ChangeBroadcaster for notifications
struct TicksHolder : public juce::ChangeBroadcaster
{
public:
    TicksHolder()
    {
        formatManager.registerBasicFormats();
    }
    void addTicks (std::vector<std::unique_ptr<Tick>> ticksToAdd, double samplerate)
    {
        ticks.addTicks (std::move (ticksToAdd), samplerate, true);
        sendChangeMessage();
    }

    void addTick (std::unique_ptr<Tick>&& tickToAdd)
    {
        tickToAdd->setSampleRate (sampleRate);
        ticks.addTick (std::move (tickToAdd));
        sendChangeMessage();
    }
    void removeTick (int idx)
    {
        ticks.removeTick (idx);
        sendChangeMessage();
    }
    void replaceTick (int idx, std::unique_ptr<Tick>&& newTick)
    {
        ticks.replaceTick (idx, std::move (newTick));
        sendChangeMessage();
    }
    void clear()
    {
        ticks.clear();
        sendChangeMessage();
    }

    void setSampleRate (double newSampleRate)
    {
        if (sampleRate == newSampleRate)
            return;

        sampleRate = newSampleRate;
        for (auto& tick : ticks)
            tick->setSampleRate (sampleRate);
    }

private:
    Tick* convertAudioToTick (const juce::String& tickName, juce::AudioFormatReader* reader)
    {
        if (reader != nullptr)
        {
            const auto numSamples = (int) std::ceil (std::min<double> (static_cast<double> (reader->lengthInSamples), reader->sampleRate * 2.0));
            juce::AudioSampleBuffer sampleToLoad ((int) reader->numChannels, numSamples);
            reader->read (&sampleToLoad, 0, numSamples, 0, true, true);
            auto tick = new Tick (tickName.toRawUTF8(), sampleToLoad.getArrayOfReadPointers(), numSamples, (int) reader->numChannels, reader->sampleRate);
            return tick;
        }
        return nullptr;
    }

public:
    Tick* importAudioFile (juce::File file)
    {
        jassert (file.exists());
        std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
        return convertAudioToTick (file.getFileNameWithoutExtension(), reader.get());
    }

    Tick* importURL (juce::URL url)
    {
#if JUCE_ANDROID
        auto androidDocument = juce::AndroidDocument::fromDocument (url);
        auto stream = androidDocument.createInputStream();
#else
        std::unique_ptr<juce::InputStream> stream (juce::URLInputSource (url).createInputStream());
#endif
        jassert (stream != nullptr);
        auto name = url.getFileName().upToLastOccurrenceOf (".", false, false);
        std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (std::move (stream)));
        return convertAudioToTick (name, reader.get());
    }

    Tick* importAudioStream (const juce::String& name, std::unique_ptr<juce::InputStream> stream)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (std::move (stream)));
        return convertAudioToTick (name, reader.get());
    }

    spin_lock& getLock() { return ticks.inuseLock; }

    size_t getNumOfTicks() { return ticks.getNumOfTicks(); }

    typedef typename std::vector<std::unique_ptr<Tick>>::iterator iterator;
    typedef typename std::vector<std::unique_ptr<Tick>>::const_iterator const_iterator;

    Tick& operator[] (std::size_t idx) { return ticks[idx]; }
    const Tick& operator[] (std::size_t idx) const { return ticks[idx]; }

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

    juce::MemoryInputStream* getTickAsWave (int index)
    {
        const auto idx = static_cast<size_t> (index);
        auto* wav = new juce::MemoryOutputStream();
        juce::StringPairArray meta;
        // our non-standard meta data
        meta.set (juce::WavAudioFormat::riffInfoTitle, juce::String (ticks[idx].getName()));
        meta.set (juce::WavAudioFormat::riffInfoStartTimecode, juce::String (ticks[idx].getStartInSec()));
        meta.set (juce::WavAudioFormat::riffInfoEndTimecode, juce::String (ticks[idx].getEndInSec()));
        meta.set (juce::WavAudioFormat::riffInfoComment, juce::String (ticks[idx].getGain()));
        std::unique_ptr<juce::AudioFormatWriter> writer;
        writer.reset (juce::WavAudioFormat().createWriterFor (wav, BASE_SAMPLERATE, 1, 32, meta, 0));
        float* src[1];
        src[0] = ticks[idx].getTickSource();
        const auto result = writer->write ((const int**) src, ticks[idx].getSourceLengthInSamples());
        jassertquiet (result);
        writer->flush();
        return new juce::MemoryInputStream (wav->getData(), wav->getDataSize(), true);
    }

    // this expects specific WAVE with the proper metadata.
    static std::unique_ptr<Tick> createTickFromWave (juce::InputStream* input)
    {
        if (input == nullptr)
            return {};
        std::unique_ptr<juce::AudioFormatReader> reader (juce::WavAudioFormat().createReaderFor (input, true));
        if (reader == nullptr || reader->sampleRate <= 0 || reader->lengthInSamples <= 0
            || static_cast<double> (reader->lengthInSamples) > 2.0 * reader->sampleRate)
            return {};
        juce::AudioBuffer<float> wavData;
        wavData.setSize (1, (int) reader->lengthInSamples);
        reader->read (&wavData, 0, (int) reader->lengthInSamples, 0, true, false);
        auto tick = std::make_unique<Tick> (reader->metadataValues.getValue (juce::WavAudioFormat::riffInfoTitle, "").toRawUTF8(), wavData.getArrayOfReadPointers(), wavData.getNumSamples(), 1, reader->sampleRate);
        const auto start = reader->metadataValues.getValue (juce::WavAudioFormat::riffInfoStartTimecode, "0.0").getDoubleValue();
        const auto end = reader->metadataValues.getValue (juce::WavAudioFormat::riffInfoEndTimecode, "0.0").getDoubleValue();
        const auto gain = (float) reader->metadataValues.getValue (juce::WavAudioFormat::riffInfoComment, "1.0").getDoubleValue();
        const auto boundedEnd = end > 0.0 ? std::min (end, tick->getSourceLengthInSec()) : tick->getSourceLengthInSec();
        tick->setRange (std::clamp (start, 0.0, boundedEnd), boundedEnd);
        tick->setGain (gain);
        return tick;
    }

private:
    double sampleRate { BASE_SAMPLERATE };
    juce::AudioFormatManager formatManager;
    Ticks ticks;
};

//==============================================================================

struct View
{
    juce::Value windowSize; // desktop only
};

// Transport State
// can be pulled from host or be internal
struct Transport : public juce::Value::Listener
{
    Transport()
    {
        meterAsText.addListener (this);
    }

    ~Transport() override
    {
        meterAsText.removeListener (this);
    }

    juce::CachedValue<int> numerator;
    juce::CachedValue<int> denumerator;
    juce::CachedValue<ConstrainerWrapper<float, BPMConstrainer>> bpm;
    juce::CachedValue<bool> isPlaying;
    juce::CachedValue<int> preCount;

    juce::Value meterAsText;
    // manage meter as text
    void valueChanged (juce::Value& value) override
    {
        juce::String meterToParse = value.getValue();
        DBG ("new unparsed: " << meterToParse);
        auto num = meterToParse.upToFirstOccurrenceOf ("/", false, true).trim().getIntValue();
        auto denum = meterToParse.fromFirstOccurrenceOf ("/", false, true).trim().getIntValue();
        if (num > 0 && denum > 0)
        {
            DBG ("new val -> " << juce::String (num) << " / " << juce::String (denum));
            numerator.setValue (juce::jlimit (1, /* TODO: refactor cpp/h and use TickSettings::kMaxBeatAssignments */ 64, num), nullptr);
            denumerator.setValue (juce::jlimit (1, 128, denum), nullptr);
        }
        else
        {
            meterAsText.setValue (juce::String (numerator.get()) + "/" + juce::String (denumerator.get()));
        }
    }
};

// Contains settings of current click/ticks
class TickSettings : public juce::ValueTree::Listener, public juce::ChangeListener
{
public:
    static const auto kMaxBeatAssignments = 64;
    static const auto kMaxTicks = 16;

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

    Transport getTransport() const
    {
        return { static_cast<float> (transport.bpm.get()), transport.numerator.get(), transport.denumerator.get(), transport.preCount.get(), useHostTransport.get(), transport.isPlaying.get() };
    }

    void setTempo (float bpm) { transport.bpm.setValue (bpm, nullptr); }
    void setNumerator (int value) { transport.numerator.setValue (juce::jlimit (1, kMaxBeatAssignments, value), nullptr); }
    void setDenominator (int value) { transport.denumerator.setValue (juce::jlimit (1, 128, value), nullptr); }
    void setPlaying (bool playing) { transport.isPlaying.setValue (playing, nullptr); }
    void setPreCount (int bars) { transport.preCount.setValue (bars, nullptr); }
    void setHostSync (bool sync) { useHostTransport.setValue (sync, nullptr); }

    Display getDisplay() const
    {
        return { showWaveform.get(), showBeatNumber.get(), isVertical.get(), juce::VariantConverter<ViewDiemensions>::fromVar (view.windowSize.getValue()) };
    }
    void setShowWaveform (bool show) { showWaveform.setValue (show, nullptr); }
    void setShowBeatNumber (bool show) { showBeatNumber.setValue (show, nullptr); }
    void setVerticalLayout (bool vertical) { isVertical.setValue (vertical, nullptr); }
    void setWindowSize (juce::Point<int> size) { view.windowSize.setValue (juce::VariantConverter<ViewDiemensions>::toVar (size)); }

    struct BeatAssignment
    {
        int sample = 0;
        float gain = 1.0f;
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

    struct SampleWaveform
    {
        std::shared_ptr<const float> source;
        int length = 0;
        uint64_t id = 0;
    };

    BeatAssignment getBeat (int beat) const
    {
        if (! juce::isPositiveAndBelow (beat, kMaxBeatAssignments))
            return {};
        const auto& entry = beatAssignments[beat];
        return { entry.tickIdx.get(), entry.gain.get() };
    }

    void setBeatGain (int beat, float gain)
    {
        if (juce::isPositiveAndBelow (beat, kMaxBeatAssignments))
            beatAssignments[beat].gain = juce::jlimit (0.0f, 1.0f, gain);
    }

    void assignSample (int beat, int sample, bool onward = false, uint64_t expectedId = 0)
    {
        const auto info = getSample (sample);
        if (! juce::isPositiveAndBelow (beat, kMaxBeatAssignments) || ! info || (expectedId != 0 && info->id != expectedId))
            return;

        for (auto index = beat; index < (onward ? kMaxBeatAssignments : beat + 1); ++index)
            beatAssignments[index].tickIdx = sample;
    }

    void addChangeListener (juce::ChangeListener* listener) { ticksHolder.addChangeListener (listener); }
    void removeChangeListener (juce::ChangeListener* listener) { ticksHolder.removeChangeListener (listener); }

    int getSampleCount() const
    {
        const scoped_lock guard (ticksHolder.getLock());
        return static_cast<int> (ticksHolder.getNumOfTicks());
    }

    std::optional<SampleInfo> getSample (int index) const
    {
        const scoped_lock guard (ticksHolder.getLock());
        if (index < 0 || static_cast<size_t> (index) >= ticksHolder.getNumOfTicks())
            return std::nullopt;

        const auto& tick = ticksHolder[static_cast<size_t> (index)];
        return SampleInfo { tick.getIdentity(), tick.getName(), tick.getSourceLengthInSec(), tick.getStartInSec(), tick.getEndInSec(), tick.getGain() };
    }

    std::optional<SampleWaveform> getSampleWaveform (int index) const
    {
        const scoped_lock guard (ticksHolder.getLock());
        if (index < 0 || static_cast<size_t> (index) >= ticksHolder.getNumOfTicks())
            return std::nullopt;

        auto& tick = ticksHolder[static_cast<size_t> (index)];
        const auto length = tick.getSourceLengthInSamples();
        std::shared_ptr<float[]> data (new float[static_cast<size_t> (length)]);
        std::copy_n (tick.getTickSource(), length, data.get());
        return SampleWaveform { std::shared_ptr<const float> (data, data.get()), length, tick.getIdentity() };
    }

    void setSampleGain (int index, uint64_t id, float gain)
    {
        const scoped_lock guard (ticksHolder.getLock());
        if (index >= 0 && static_cast<size_t> (index) < ticksHolder.getNumOfTicks())
        {
            auto& sample = ticksHolder[static_cast<size_t> (index)];
            if (sample.getIdentity() == id)
                sample.setGain (gain);
        }
    }

    void setSampleRange (int index, uint64_t id, double start, double end)
    {
        const scoped_lock guard (ticksHolder.getLock());
        if (index >= 0 && static_cast<size_t> (index) < ticksHolder.getNumOfTicks())
        {
            auto& sample = ticksHolder[static_cast<size_t> (index)];
            if (sample.getIdentity() == id)
                sample.setRange (start, end);
        }
    }

    void removeSample (int index, uint64_t expectedId = 0)
    {
        const auto info = getSample (index);
        if (! info || (expectedId != 0 && info->id != expectedId))
            return;

        ticksHolder.removeTick (index);
        for (auto& assignment : beatAssignments)
        {
            const auto assigned = assignment.tickIdx.get();
            if (assigned > index)
                assignment.tickIdx = assigned - 1;
            else if (assigned == index)
                assignment.tickIdx = juce::jmax (0, index - 1);
        }
    }

    bool importSample (const juce::File& file, int beat, uint64_t replaceId = 0)
    {
        return storeImportedTick (std::unique_ptr<Tick> (ticksHolder.importAudioFile (file)), beat, replaceId);
    }

    bool importSample (const juce::URL& url, int beat, uint64_t replaceId = 0)
    {
        return storeImportedTick (std::unique_ptr<Tick> (ticksHolder.importURL (url)), beat, replaceId);
    }

    bool importSample (const juce::String& name, std::unique_ptr<juce::InputStream> input, int beat, uint64_t replaceId = 0)
    {
        return input != nullptr && storeImportedTick (std::unique_ptr<Tick> (ticksHolder.importAudioStream (name, std::move (input))), beat, replaceId);
    }

    struct PresetInfo
    {
        juce::String name;
        juce::String uuid;
        std::optional<Transport> transport;
    };

    juce::String getPresetName() const { return presetName.get(); }
    juce::String getPresetId() const { return presetHash; }

    static std::optional<PresetInfo> inspectArchive (juce::ZipFile& archive)
    {
        const auto tree = readArchiveInfo (archive);
        if (! tree.isValid())
            return std::nullopt;

        PresetInfo info;
        info.name = tree.getProperty (IDs::presetName);
        info.uuid = tree.getProperty (IDs::uuid);
        if (const auto time = tree.getChildWithName (IDs::TRANSPORT); time.isValid())
        {
            Transport transportData;
            transportData.bpm = time.getProperty (IDs::bpm, transportData.bpm);
            transportData.numerator = time.getProperty (IDs::numerator, transportData.numerator);
            transportData.denominator = time.getProperty (IDs::denumerator, transportData.denominator);
            info.transport = transportData;
        }
        return info;
    }

    bool loadPreset (const juce::File& file)
    {
        juce::ZipFile archive (file);
        return loadFromArchive (archive, ticksHolder, true);
    }

    bool savePreset (const juce::File& file, bool discardTransport)
    {
        juce::TemporaryFile temporary (file);
        const auto oldName = presetName.get();
        presetName = file.getFileNameWithoutExtension();
        bool saved = false;
        {
            juce::FileOutputStream stream (temporary.getFile());
            saved = stream.openedOk() && saveToArchive (stream, ticksHolder, discardTransport)
                    && stream.getStatus().wasOk();
        }
        if (saved && temporary.overwriteTargetFileWithTemporary())
            return true;

        presetName = oldName;
        return false;
    }

    // Tick uses existing standards
    // The settings are basically and XML
    // And each sample (tick) is a 32bit/44.1khz mono WAVE
    // with metadata for start/end and name.
    bool saveToArchive (juce::OutputStream& streamToWrite, TicksHolder& ticks, const bool discardTransport = false, const bool isPreset = true)
    {
        auto stateToStore = state.createCopy();
        if (discardTransport)
        {
            stateToStore.removeChild (stateToStore.getChildWithName (IDs::TRANSPORT), nullptr);
        }
        else
        {
            stateToStore.getChildWithName (IDs::TRANSPORT).setProperty (IDs::isPlaying, false, nullptr);
        }
        const auto uuid = juce::Uuid();
        if (isDirty || presetHash.isEmpty())
            stateToStore.setProperty (IDs::uuid, uuid.toDashedString(), nullptr);
        else
            stateToStore.setProperty (IDs::uuid, presetHash, nullptr);

        // don't store host state in preset.
        if (isPreset)
        {
            stateToStore.removeProperty (IDs::showWaveform, nullptr);
            stateToStore.removeProperty (IDs::showBeatNumber, nullptr);
            stateToStore.removeProperty (IDs::viewSize, nullptr);
            stateToStore.removeProperty (IDs::isVertical, nullptr);
            // we don't really use APVTS so we manually add it
            stateToStore.removeProperty (IDs::filterCutoff, nullptr);
            stateToStore.removeProperty (IDs::masterGain, nullptr);
        }

        juce::String stateUuid = stateToStore.getProperty (IDs::uuid);
        jassert (stateUuid.isNotEmpty());

        auto xml = stateToStore.createXml();
        juce::MemoryOutputStream stream;
        DBG (xml->toString());
        xml->writeTo (stream);
        juce::ZipFile::Builder builder;
        auto inputStream = new juce::MemoryInputStream (stream.getData(), stream.getDataSize(), false);
        builder.addEntry (inputStream, 5, "Info.xml", juce::Time::getCurrentTime());
        for (size_t i = 0; i < ticks.getNumOfTicks(); i++)
        {
            builder.addEntry (ticks.getTickAsWave ((int) i), 5, juce::String (i) + ".wav", juce::Time::getCurrentTime());
        }
        const auto success = builder.writeToStream (streamToWrite, nullptr);
        streamToWrite.flush();
        return success;
    }

    bool loadFromArchive (juce::ZipFile& archive, TicksHolder& ticks, bool /*isPreset*/)
    {
        const auto tree = readArchiveInfo (archive);
        if (! tree.isValid())
            return false;

        const auto count = static_cast<int> (tree.getProperty (IDs::numOfTicks, 0));
        if (count < 0 || count >= archive.getNumEntries())
            return false;

        for (auto child : tree)
            if (child.hasType (IDs::BEAT) && ! juce::isPositiveAndBelow (static_cast<int> (child.getProperty (IDs::index, -1)), kMaxBeatAssignments))
                return false;

        std::vector<std::unique_ptr<Tick>> decoded;
        for (auto i = 0; i < count; ++i)
        {
            const auto index = archive.getIndexOfFileName (juce::String (i) + ".wav");
            const auto* entry = archive.getEntry (index);
            if (entry == nullptr || entry->uncompressedSize > 1024 * 1024)
                return false;
            auto tick = ticks.createTickFromWave (archive.createStreamForEntry (index));
            if (tick == nullptr)
                return false;
            decoded.push_back (std::move (tick));
        }

        load (tree);
        ticks.addTicks (std::move (decoded), samplerate);
        isDirty.store (false);
        return true;
    }

    TickSettings (TicksHolder& holder) : ticksHolder (holder)
    {
        state = juce::ValueTree (IDs::TICK_SETTINGS);

        // init defaults
        state.setProperty (IDs::presetName, "Empty", nullptr);
        state.setProperty (IDs::numOfTicks, 0, nullptr);
        for (int i = 0; i < kMaxBeatAssignments; i++)
        {
            auto beat = juce::ValueTree (IDs::BEAT);
            beat.setProperty (IDs::index, i, nullptr);
            beat.setProperty (IDs::tickId, 0, nullptr);
            beat.setProperty (IDs::gain, 1.0f, nullptr);
            state.appendChild (beat, nullptr);
        }

        setCachedValues();
#if JUCE_LINUX
        const juce::MessageManagerLock mmLock;
#endif
        state.addListener (this);
        ticksHolder.addChangeListener (this);
    }

    TickSettings (const juce::ValueTree& values, TicksHolder& holder)
        : state (values), ticksHolder (holder)
    {
        setCachedValues();
        state.addListener (this);
    }

    ~TickSettings() override
    {
        ticksHolder.removeChangeListener (this);
        state.removeListener (this);
    }

    void clear()
    {
        for (auto i = 0; i < kMaxBeatAssignments; i++)
        {
            presetName.setValue ("Empty", nullptr);
            beatAssignments[i].gain = 1.0f; // oddly reset to default not working?
            beatAssignments[i].tickIdx.resetToDefault();
            ticksHolder.clear();
        }
    }

    void load (const juce::ValueTree& stateToLoad)
    {
        presetHash = stateToLoad.getProperty (IDs::uuid);
        presetName.setValue (stateToLoad.getProperty (IDs::presetName), nullptr);
        numOfTicks.setValue (stateToLoad.getProperty (IDs::numOfTicks), nullptr);
        if (stateToLoad.hasProperty (IDs::showWaveform))
            showWaveform.setValue (stateToLoad.getProperty (IDs::showWaveform, false), nullptr);
        if (stateToLoad.hasProperty (IDs::showBeatNumber))
            showBeatNumber.setValue (stateToLoad.getProperty (IDs::showBeatNumber, false), nullptr);
        if (stateToLoad.hasProperty (IDs::isVertical))
            isVertical.setValue (stateToLoad.getProperty (IDs::isVertical, false), nullptr);
        cutoffFilter.setValue (stateToLoad.getProperty (IDs::filterCutoff, cutoffFilter.getDefault()), nullptr);
        masterGain.setValue (stateToLoad.getProperty (IDs::masterGain, masterGain.getDefault()), nullptr);
        view.windowSize.setValue (stateToLoad.getProperty (IDs::viewSize));

        // only use this if transport data existed
        const bool loadedUseHostState = stateToLoad.getProperty (IDs::useHostTransport);

        for (auto child : stateToLoad)
        {
            if (child.getType() == IDs::TRANSPORT)
            {
                transport.bpm.setValue (child.getProperty (IDs::bpm), nullptr);
                transport.numerator.setValue (child.getProperty (IDs::numerator), nullptr);
                transport.denumerator.setValue (child.getProperty (IDs::denumerator), nullptr);
                transport.meterAsText = getMeterAsText();
                useHostTransport.setValue (loadedUseHostState, nullptr);
                transport.preCount.setValue (child.getProperty (IDs::preCount), nullptr);
            }
            if (child.getType() == IDs::BEAT)
            {
                auto& assignment = beatAssignments[static_cast<int> (child.getProperty (IDs::index))];
                assignment.tickIdx.setValue (child.getProperty (IDs::tickId), &undoManager);
                assignment.gain.setValue (child.getProperty (IDs::gain), &undoManager);
            }
        }
    }

    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier& vid) override
    {
        if (vid == IDs::isPlaying)
            return;

        isDirty.store (true);
        if (vid == IDs::numerator || vid == IDs::denumerator)
        {
            if (transport.meterAsText.getValue() != getMeterAsText())
            {
                transport.meterAsText.setValue (getMeterAsText());
            }
        }
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        numOfTicks.setValue (static_cast<int> (ticksHolder.getNumOfTicks()), nullptr);
    }

    ::BeatAssignment beatAssignments[kMaxBeatAssignments];
    juce::CachedValue<juce::String> presetName;

    juce::CachedValue<bool> useHostTransport;
    juce::CachedValue<bool> showWaveform;
    juce::CachedValue<bool> showBeatNumber;
    juce::CachedValue<bool> isVertical;
    juce::CachedValue<float> cutoffFilter;
    juce::CachedValue<float> masterGain;
    juce::CachedValue<int> numOfTicks;
    juce::String presetHash;
    double samplerate { 0 };

    View view;
    ::Transport transport;
    juce::UndoManager undoManager;
    juce::ValueTree state;

    std::atomic_bool isDirty { false };

private:
    static juce::ValueTree readArchiveInfo (juce::ZipFile& archive)
    {
        const auto index = archive.getIndexOfFileName ("Info.xml");
        const auto* entry = archive.getEntry (index);
        if (entry == nullptr || entry->uncompressedSize > 512 * 1000)
            return {};

        const std::unique_ptr<juce::InputStream> stream (archive.createStreamForEntry (index));
        if (stream == nullptr)
            return {};

        const auto tree = juce::ValueTree::fromXml (stream->readString());
        return tree.hasType (IDs::TICK_SETTINGS) ? tree : juce::ValueTree {};
    }

    bool storeImportedTick (std::unique_ptr<Tick> tick, int beat, uint64_t replaceId)
    {
        if (tick == nullptr)
            return false;

        if (replaceId == 0 && juce::isPositiveAndBelow (beat, kMaxBeatAssignments))
        {
            ticksHolder.addTick (std::move (tick));
            beatAssignments[beat].tickIdx = getSampleCount() - 1;
            return true;
        }
        if (replaceId != 0)
        {
            for (auto i = 0; i < getSampleCount(); ++i)
            {
                if (const auto info = getSample (i); info && info->id == replaceId)
                {
                    ticksHolder.replaceTick (i, std::move (tick));
                    return true;
                }
            }
        }
        return false;
    }

    juce::String getMeterAsText()
    {
        return juce::String (transport.numerator.get()) + "/" + juce::String (transport.denumerator.get());
    }

    void setCachedValues()
    {
        {
            presetName.referTo (state, IDs::presetName, nullptr, "Empty");
            useHostTransport.referTo (state, IDs::useHostTransport, nullptr, true);
            showWaveform.referTo (state, IDs::showWaveform, nullptr, false);
            showBeatNumber.referTo (state, IDs::showBeatNumber, nullptr, false);
            isVertical.referTo (state, IDs::isVertical, nullptr, false);
            cutoffFilter.referTo (state, IDs::filterCutoff, nullptr, 20000.0f);
            masterGain.referTo (state, IDs::masterGain, nullptr, 0.0f);
            numOfTicks.referTo (state, IDs::numOfTicks, nullptr, 0);
            view.windowSize.referTo (state.getPropertyAsValue (IDs::viewSize, nullptr));
        }

        for (auto child : state)
        {
            if (child.getType() == IDs::BEAT)
            {
                int index = child.getProperty (IDs::index);
                beatAssignments[index].tickIdx.referTo (child, IDs::tickId, &undoManager);
                beatAssignments[index].gain.referTo (child, IDs::gain, &undoManager, 1.0f);
            }
        }

        {
            auto transportTree = juce::ValueTree (IDs::TRANSPORT);
            transportTree.setProperty (IDs::isPlaying, false, nullptr);
            transportTree.setProperty (IDs::numerator, 4, nullptr);
            transportTree.setProperty (IDs::denumerator, 4, nullptr);
            transportTree.setProperty (IDs::bpm, 120, nullptr);
            transportTree.setProperty (IDs::preCount, 0, nullptr);
            transport.meterAsText.setValue ("4/4");
            state.appendChild (transportTree, nullptr);
            transport.isPlaying.referTo (transportTree, IDs::isPlaying, nullptr);
            transport.numerator.referTo (transportTree, IDs::numerator, nullptr);
            transport.denumerator.referTo (transportTree, IDs::denumerator, nullptr);
            transport.bpm.referTo (transportTree, IDs::bpm, nullptr);
            transport.preCount.referTo (transportTree, IDs::preCount, nullptr);
        }
        jassert (state.isValid());
    }
    TicksHolder& ticksHolder;
};
