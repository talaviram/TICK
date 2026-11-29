#include "MetronomeSettings.h"

#include <algorithm>
#include <cmath>

using namespace juce;

namespace
{
    constexpr auto infoFileName = "Info.xml";
    constexpr int maxInfoBytes = 512 * 1000;
    constexpr int maxWaveBytes = 1024 * 1024;

    Point<int> readWindowSize (const var& value)
    {
        const auto fields = StringArray::fromTokens (value.toString(), ",", {});
        if (fields.size() == 2 && fields[0].containsOnly ("0123456789") && fields[1].containsOnly ("0123456789"))
        {
            const auto width = fields[0].getIntValue();
            const auto height = fields[1].getIntValue();
            if (width > 0 && height > 0)
                return { width, height };
        }
        return TickSettings::Display().windowSize;
    }

    ValueTree readArchiveInfo (ZipFile& archive)
    {
        const auto index = archive.getIndexOfFileName (infoFileName);
        const auto* entry = archive.getEntry (index);
        if (entry == nullptr || entry->uncompressedSize > maxInfoBytes)
            return {};

        const std::unique_ptr<InputStream> stream (archive.createStreamForEntry (index));
        if (stream == nullptr)
            return {};

        MemoryBlock xml;
        if (stream->readIntoMemoryBlock (xml, maxInfoBytes + 1) > maxInfoBytes)
            return {};

        auto tree = ValueTree::fromXml (xml.toString());
        return tree.hasType (IDs::TICK_SETTINGS) ? tree : ValueTree {};
    }

    std::unique_ptr<InputStream> writeWave (const Tick& tick, const TickSettings::SampleInfo& info)
    {
        MemoryBlock block;
        auto stream = std::make_unique<MemoryOutputStream> (block, false);
        StringPairArray metadata;
        metadata.set (WavAudioFormat::riffInfoTitle, info.name);
        metadata.set (WavAudioFormat::riffInfoStartTimecode, String (info.start));
        metadata.set (WavAudioFormat::riffInfoEndTimecode, String (info.end));
        metadata.set (WavAudioFormat::riffInfoComment, String (info.gain));
        WavAudioFormat format;
        std::unique_ptr<AudioFormatWriter> writer (format.createWriterFor (stream.get(), BASE_SAMPLERATE, 1, 32, metadata, 0));
        if (writer == nullptr)
            return {};

        stream.release();
        const float* channels[] { tick.getTickSource() };
        const auto ok = writer->writeFromFloatArrays (channels, 1, tick.getSourceLengthInSamples()) && writer->flush();
        if (! ok)
            return {};

        writer.reset();
        return std::make_unique<MemoryInputStream> (block, true);
    }
} // namespace

TickSettings::Transport TickSettings::readArchiveTransport (const ValueTree& tree)
{
    TickSettings::Transport value;
    value.bpm = boundedTempo (static_cast<float> (tree.getProperty (IDs::bpm, value.bpm)));
    value.numerator = boundedNumerator (static_cast<int> (tree.getProperty (IDs::numerator, value.numerator)));
    value.denominator = boundedDenominator (static_cast<int> (tree.getProperty (IDs::denumerator, value.denominator)));
    value.preCount = std::max (0, static_cast<int> (tree.getProperty (IDs::preCount, value.preCount)));
    return value;
}

std::shared_ptr<Tick> TickSettings::readArchiveSample (ZipFile& archive, int sample, String& name)
{
    const auto index = archive.getIndexOfFileName (String (sample) + ".wav");
    const auto* entry = archive.getEntry (index);
    if (entry == nullptr || entry->uncompressedSize <= 0 || entry->uncompressedSize > maxWaveBytes)
        return {};

    const std::unique_ptr<InputStream> stream (archive.createStreamForEntry (index));
    MemoryBlock wave;
    if (stream == nullptr || stream->readIntoMemoryBlock (wave, maxWaveBytes + 1) != static_cast<size_t> (entry->uncompressedSize))
        return {};

    WavAudioFormat format;
    const std::unique_ptr<AudioFormatReader> reader (format.createReaderFor (new MemoryInputStream (wave, false), true));
    if (reader == nullptr || reader->numChannels != 1 || static_cast<double> (reader->lengthInSamples) > maxSampleSeconds * reader->sampleRate)
        return {};

    auto tick = readSample (*reader);
    if (tick == nullptr)
        return {};

    const auto length = tick->getSourceLengthInSec();
    const auto start = reader->metadataValues.getValue (WavAudioFormat::riffInfoStartTimecode, "0").getDoubleValue();
    const auto end = reader->metadataValues.getValue (WavAudioFormat::riffInfoEndTimecode, String (length)).getDoubleValue();
    const auto gain = reader->metadataValues.getValue (WavAudioFormat::riffInfoComment, "1").getFloatValue();
    if (! std::isfinite (start) || ! std::isfinite (end) || ! std::isfinite (gain)
        || start < 0.0 || start > length || end < 0.0
        || (end > 0.0 && end < start))
        return {};

    // Older versions could save an end position beyond the resampled source.
    tick->setRange (start, end > 0.0 ? std::min (end, length) : length);
    name = reader->metadataValues[WavAudioFormat::riffInfoTitle];
    tick->setGain (gain);
    return tick;
}

std::optional<TickSettings::PresetInfo> TickSettings::inspectArchive (ZipFile& archive)
{
    const auto tree = readArchiveInfo (archive);
    if (! tree.isValid())
        return std::nullopt;

    PresetInfo info;
    info.name = tree.getProperty (IDs::presetName);
    info.uuid = tree.getProperty (IDs::uuid);
    if (const auto time = tree.getChildWithName (IDs::TRANSPORT); time.isValid())
        info.transport = readArchiveTransport (time);
    return info;
}

bool TickSettings::loadPreset (const File& file)
{
    ZipFile archive (file);
    return loadArchive (archive).has_value();
}

std::optional<TickSettings::Parameters> TickSettings::loadSession (ZipFile& archive)
{
    return loadArchive (archive);
}

std::optional<TickSettings::Parameters> TickSettings::loadArchive (ZipFile& archive)
{
    const auto tree = readArchiveInfo (archive);
    if (! tree.isValid())
        return std::nullopt;

    const auto count = static_cast<int> (tree.getProperty (IDs::numOfTicks, 0));
    if (count < 0 || count >= archive.getNumEntries())
        return std::nullopt;

    std::array<std::optional<BeatAssignment>, kMaxBeatAssignments> assignments;
    for (auto child : tree)
    {
        if (! child.hasType (IDs::BEAT))
            continue;

        const auto index = static_cast<int> (child.getProperty (IDs::index, -1));
        const auto sample = static_cast<int> (child.getProperty (IDs::tickId, 0));
        const auto gain = static_cast<float> (child.getProperty (IDs::gain, 1.0f));
        if (! validBeat (index) || sample < 0 || ! std::isfinite (gain))
            return std::nullopt;

        assignments[static_cast<size_t> (index)] = BeatAssignment { sample, jlimit (0.0f, 1.0f, gain) };
    }

    std::vector<Sample> loaded;
    loaded.reserve (static_cast<size_t> (count));
    for (auto i = 0; i < count; ++i)
    {
        String name;
        if (auto tick = readArchiveSample (archive, i, name))
            loaded.push_back ({ std::move (tick), std::move (name) });
        else
            return std::nullopt;
    }

    Parameters parameters;
    parameters.cutoff = tree.getProperty (IDs::filterCutoff, parameters.cutoff);
    parameters.gain = tree.getProperty (IDs::masterGain, parameters.gain);
    if (! std::isfinite (parameters.cutoff) || ! std::isfinite (parameters.gain))
        return std::nullopt;
    parameters.cutoff = jlimit (100.0f, 20000.0f, parameters.cutoff);
    parameters.gain = jlimit (-60.0f, 6.0f, parameters.gain);

    const auto time = tree.getChildWithName (IDs::TRANSPORT);
    const auto loadedTransport = readArchiveTransport (time);
    const String name = tree.getProperty (IDs::presetName, "Empty");
    const String uuid = tree.getProperty (IDs::uuid);
    for (;;)
    {
        double rate;
        {
            const SpinLock::ScopedLockType guard (lock);
            rate = sampleRate;
        }
        for (auto& sample : loaded)
            sample.tick->setSampleRate (rate);

        const SpinLock::ScopedLockType guard (lock);
        if (sampleRate != rate)
            continue;

        for (auto& sample : loaded)
            sample.id = nextSampleId++;
        samples.swap (loaded);
        for (size_t i = 0; i < beats.size(); ++i)
        {
            if (assignments[i])
                beats[i] = *assignments[i];
            beats[i].sample = jlimit (0, std::max (0, count - 1), beats[i].sample);
        }
        presetName = name;
        presetId = uuid;
        display.showWaveform = tree.getProperty (IDs::showWaveform, display.showWaveform);
        display.showBeatNumber = tree.getProperty (IDs::showBeatNumber, display.showBeatNumber);
        display.vertical = tree.getProperty (IDs::isVertical, display.vertical);
        if (tree.hasProperty (IDs::viewSize))
            display.windowSize = readWindowSize (tree[IDs::viewSize]);
        if (time.isValid())
        {
            transport.bpm = loadedTransport.bpm;
            transport.numerator = loadedTransport.numerator;
            transport.denominator = loadedTransport.denominator;
            transport.preCount = loadedTransport.preCount;
            transport.useHost = tree.getProperty (IDs::useHostTransport, false);
            ++transport.tempoRevision;
            ++transport.syncRevision;
        }
        dirty = false;
        break;
    }
    sendChangeMessage();
    return parameters;
}

bool TickSettings::savePreset (const File& file, bool discardTransport)
{
    const auto name = file.getFileNameWithoutExtension();
    TemporaryFile temporary (file);
    {
        FileOutputStream stream (temporary.getFile());
        if (stream.failedToOpen() || ! writeArchive (stream, std::nullopt, discardTransport, &name)
            || stream.getStatus().failed())
            return false;
    }
    if (! temporary.overwriteTargetFileWithTemporary())
        return false;

    const SpinLock::ScopedLockType guard (lock);
    dirty |= presetName != name;
    presetName = name;
    return true;
}

bool TickSettings::saveSession (OutputStream& stream, Parameters parameters) const
{
    return writeArchive (stream, parameters, false);
}

bool TickSettings::writeArchive (OutputStream& stream, std::optional<Parameters> parameters, bool discardTransport, const String* name) const
{
    struct ArchiveSample
    {
        std::shared_ptr<const Tick> source;
        SampleInfo info;
    };
    std::vector<ArchiveSample> snapshot;
    std::array<BeatAssignment, kMaxBeatAssignments> assignments;
    Transport time;
    Display view;
    String title, uuid;
    {
        const SpinLock::ScopedLockType guard (lock);
        title = name != nullptr ? *name : presetName;
        uuid = dirty || title != presetName ? String {} : presetId;
        assignments = beats;
        time = transport;
        view = display;
        snapshot.reserve (samples.size());
        for (const auto& sample : samples)
            snapshot.push_back ({ sample.tick, sample.info() });
    }

    ValueTree tree (IDs::TICK_SETTINGS);
    tree.setProperty (IDs::presetName, title, nullptr);
    tree.setProperty (IDs::uuid, uuid.isEmpty() ? Uuid().toDashedString() : uuid, nullptr);
    tree.setProperty (IDs::numOfTicks, static_cast<int> (snapshot.size()), nullptr);
    tree.setProperty (IDs::useHostTransport, time.useHost, nullptr);
    for (size_t i = 0; i < assignments.size(); ++i)
    {
        ValueTree beat (IDs::BEAT);
        beat.setProperty (IDs::index, static_cast<int> (i), nullptr);
        beat.setProperty (IDs::tickId, assignments[i].sample, nullptr);
        beat.setProperty (IDs::gain, assignments[i].gain, nullptr);
        tree.appendChild (beat, nullptr);
    }
    if (! discardTransport)
    {
        ValueTree child (IDs::TRANSPORT);
        child.setProperty (IDs::isPlaying, false, nullptr);
        child.setProperty (IDs::bpm, time.bpm, nullptr);
        child.setProperty (IDs::numerator, time.numerator, nullptr);
        child.setProperty (IDs::denumerator, time.denominator, nullptr);
        child.setProperty (IDs::preCount, time.preCount, nullptr);
        tree.appendChild (child, nullptr);
    }
    if (parameters)
    {
        tree.setProperty (IDs::showWaveform, view.showWaveform, nullptr);
        tree.setProperty (IDs::showBeatNumber, view.showBeatNumber, nullptr);
        tree.setProperty (IDs::isVertical, view.vertical, nullptr);
        tree.setProperty (IDs::viewSize, String (view.windowSize.x) + "," + String (view.windowSize.y), nullptr);
        tree.setProperty (IDs::filterCutoff, parameters->cutoff, nullptr);
        tree.setProperty (IDs::masterGain, parameters->gain, nullptr);
    }

    const auto now = Time::getCurrentTime();
    ZipFile::Builder builder;
    MemoryOutputStream info;
    tree.createXml()->writeTo (info);
    builder.addEntry (new MemoryInputStream (info.getMemoryBlock(), true), 5, infoFileName, now);
    for (size_t i = 0; i < snapshot.size(); ++i)
    {
        auto wave = writeWave (*snapshot[i].source, snapshot[i].info);
        if (wave == nullptr)
            return false;
        builder.addEntry (wave.release(), 5, String (static_cast<int> (i)) + ".wav", now);
    }
    const auto success = builder.writeToStream (stream, nullptr);
    stream.flush();
    return success;
}
