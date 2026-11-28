#include "PluginProcessor.h"
#include "PluginEditor.h"

AutoKeyProcessor::AutoKeyProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      juce::Thread ("DKC analysis"),
      params (*this, nullptr, "DKC_AUTOKEY", makeLayout())
{
    hold = params.getRawParameterValue ("hold");
}

AutoKeyProcessor::~AutoKeyProcessor()
{
    ++generation;
    filePool.removeAllJobs (true, 10000);
    stopThread (4000);
}

juce::AudioProcessorValueTreeState::ParameterLayout AutoKeyProcessor::makeLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "hold", 1 }, "Hold", false));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "tempoMode", 1 }, "Tempo Range",
                                                              juce::StringArray { "Half", "Normal", "Double" }, 1));
    return layout;
}

void AutoKeyProcessor::prepareToPlay (double sampleRate, int)
{
    stopThread (4000);
    const int size = juce::jmax (65536, (int) (sampleRate * 10.0));
    fifoData.assign ((size_t) size, 0.0f);
    fifo.setTotalSize (size);
    fifo.reset();
    analyzer.prepare (sampleRate);
    startThread();
}

void AutoKeyProcessor::releaseResources() { stopThread (4000); }

bool AutoKeyProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == layouts.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

// Audio passes through untouched; a mono copy goes to the analysis thread
void AutoKeyProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int channels = getTotalNumInputChannels(), samples = buffer.getNumSamples();
    for (int c = channels; c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, samples);

    float bpm = 0.0f;
    if (auto* head = getPlayHead())
        if (auto position = head->getPosition())
            if (auto value = position->getBpm())
                bpm = (float) *value;
    hostBpm = bpm;

    if (channels == 0 || samples == 0) return;
    level = buffer.getMagnitude (0, samples);

    const auto scope = fifo.write (juce::jmin (samples, fifo.getFreeSpace()));
    int source = 0;
    auto copy = [&] (int start, int count)
    {
        for (int i = 0; i < count; ++i, ++source)
        {
            float sum = 0.0f;
            for (int c = 0; c < channels; ++c) sum += buffer.getSample (c, source);
            fifoData[(size_t) (start + i)] = sum / (float) channels;
        }
    };
    copy (scope.startIndex1, scope.blockSize1);
    copy (scope.startIndex2, scope.blockSize2);
}

void AutoKeyProcessor::run()
{
    std::vector<float> chunk (2048);
    while (! threadShouldExit())
    {
        if (resetPending.exchange (false))
        {
            analyzer.reset();
            const juce::ScopedLock lock (resultLock);
            shared = {};
        }

        const int ready = juce::jmin (fifo.getNumReady(), (int) chunk.size());
        if (ready == 0) { wait (20); continue; }
        {
            const auto scope = fifo.read (ready);
            std::copy_n (fifoData.begin() + scope.startIndex1, scope.blockSize1, chunk.begin());
            std::copy_n (fifoData.begin() + scope.startIndex2, scope.blockSize2, chunk.begin() + scope.blockSize1);
        }
        if (hold->load() > 0.5f) continue;      // frozen: throw the audio away

        analyzer.process (chunk.data(), ready);
        const auto latest = analyzer.getResult();
        if (latest.key >= 0 || latest.bpm > 0.0f)
        {
            const juce::ScopedLock lock (resultLock);
            if (hold->load() <= 0.5f) shared = latest;   // a file result must not be overwritten
        }
    }
}

dkc::Result AutoKeyProcessor::getResult() const
{
    const juce::ScopedLock lock (resultLock);
    return shared;
}

void AutoKeyProcessor::requestReset()
{
    ++generation;
    fileProgress = -1.0f;
    resetPending = true;
    const juce::ScopedLock lock (resultLock);
    shared = {};
    fileMessage.clear();
}

void AutoKeyProcessor::setHold (bool shouldHold)
{
    if (auto* parameter = params.getParameter ("hold"))
        parameter->setValueNotifyingHost (shouldHold ? 1.0f : 0.0f);
}

juce::String AutoKeyProcessor::getFileMessage() const
{
    const juce::ScopedLock lock (resultLock);
    return fileMessage;
}

void AutoKeyProcessor::analyseFile (const juce::File& file)
{
    setHold (true);
    const int job = ++generation;
    fileProgress = 0.0f;
    {
        const juce::ScopedLock lock (resultLock);
        shared = {};
        fileMessage = file.getFileName();
    }
    filePool.addJob ([this, file, job] { readFile (file, job); });
}

// Runs on the file thread. Long files are limited to their first 10 minutes.
void AutoKeyProcessor::readFile (const juce::File& file, int job)
{
    auto finish = [this, job] (const dkc::Result& r, const juce::String& message)
    {
        const juce::ScopedLock lock (resultLock);
        if (job != generation.load()) return;
        shared = r;
        fileMessage = message;
        fileProgress = -1.0f;
    };

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->sampleRate <= 0 || reader->numChannels == 0)
        return finish ({}, "Cannot read " + file.getFileName());

    const auto length = juce::jmin (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 600.0));
    dkc::Analyzer offline;
    offline.setWholeFileMode (true);
    offline.prepare (reader->sampleRate);

    const int channels = (int) juce::jmin (2u, reader->numChannels);
    juce::AudioBuffer<float> block (channels, 32768);
    std::vector<float> mono ((size_t) block.getNumSamples());
    for (juce::int64 position = 0; position < length; position += block.getNumSamples())
    {
        if (job != generation.load()) return;
        const int count = (int) juce::jmin ((juce::int64) block.getNumSamples(), length - position);
        if (! reader->read (&block, 0, count, position, true, true))
            return finish ({}, "Cannot read " + file.getFileName());
        for (int i = 0; i < count; ++i)
        {
            float sum = 0.0f;
            for (int c = 0; c < channels; ++c) sum += block.getSample (c, i);
            mono[(size_t) i] = sum / (float) channels;
        }
        offline.process (mono.data(), count);
        fileProgress = (float) (position + count) / (float) length;
    }
    const auto r = offline.getResult();
    if (r.key < 0 && r.bpm <= 0.0f)
        return finish ({}, "Not enough audio in " + file.getFileName());
    finish (r, file.getFileName());
}

// The detected key and tempo are saved with the DAW project
void AutoKeyProcessor::getStateInformation (juce::MemoryBlock& data)
{
    auto state = params.copyState();
    const auto r = getResult();
    state.setProperty ("key", r.key, nullptr);
    state.setProperty ("minor", r.minor, nullptr);
    state.setProperty ("bpm", r.bpm, nullptr);
    state.setProperty ("tuning", r.tuningHz, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, data);
}

void AutoKeyProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        const auto state = juce::ValueTree::fromXml (*xml);
        if (! state.hasType (params.state.getType())) return;
        ++generation;
        fileProgress = -1.0f;
        params.replaceState (state);
        const juce::ScopedLock lock (resultLock);
        shared = {};
        shared.key = juce::jlimit (-1, 11, (int) state.getProperty ("key", -1));
        shared.minor = (bool) state.getProperty ("minor", false);
        shared.bpm = (float) state.getProperty ("bpm", 0.0f);
        shared.tuningHz = (float) state.getProperty ("tuning", 440.0f);
    }
}

juce::AudioProcessorEditor* AutoKeyProcessor::createEditor() { return new AutoKeyEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AutoKeyProcessor(); }
