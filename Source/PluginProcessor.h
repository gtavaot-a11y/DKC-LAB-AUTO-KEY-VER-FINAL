#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "Analyzer.h"

class AutoKeyProcessor : public juce::AudioProcessor, private juce::Thread
{
public:
    AutoKeyProcessor();
    ~AutoKeyProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                    { return true; }
    const juce::String getName() const override        { return "DKC Lab: Auto Key"; }
    bool acceptsMidi() const override                  { return false; }
    bool producesMidi() const override                 { return false; }
    double getTailLengthSeconds() const override       { return 0.0; }
    int getNumPrograms() override                      { return 1; }
    int getCurrentProgram() override                   { return 0; }
    void setCurrentProgram (int) override              {}
    const juce::String getProgramName (int) override   { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    dkc::Result getResult() const;
    void requestReset();

    // Analyses a whole audio file in the background and holds the result. Message thread only.
    void analyseFile (const juce::File&);
    float getFileProgress() const { return fileProgress.load(); }      // below 0 when idle
    juce::String getFileMessage() const;                              // file name, or why it failed

    std::atomic<float> level { 0.0f };    // input peak for the meter
    std::atomic<float> hostBpm { 0.0f };  // 0 if the host does not report one
    juce::AudioProcessorValueTreeState params;

private:
    void run() override;
    static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout();
    void readFile (const juce::File&, int generation);
    void setHold (bool);

    juce::AbstractFifo fifo { 1 };
    std::vector<float> fifoData;
    dkc::Analyzer analyzer;
    std::atomic<bool> resetPending { false };
    std::atomic<float>* hold = nullptr;
    mutable juce::CriticalSection resultLock;
    dkc::Result shared;
    juce::String fileMessage;                       // guarded by resultLock
    std::atomic<float> fileProgress { -1.0f };
    std::atomic<int> generation { 0 };              // bumping it cancels a running file job
    juce::ThreadPool filePool { juce::ThreadPoolOptions{}.withNumberOfThreads (1) };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AutoKeyProcessor)
};
