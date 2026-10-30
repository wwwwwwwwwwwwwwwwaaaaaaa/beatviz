#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Analyzer.h"

class BeatVizProcessor : public juce::AudioProcessor
{
public:
    BeatVizProcessor();
    ~BeatVizProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "BeatViz"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static double lookaheadSeconds (int choice);

    float getParam (const char* id) const { return apvts.getRawParameterValue (id)->load(); }

    juce::AudioProcessorValueTreeState apvts;
    Analyzer analyzer;

    std::atomic<double> hostBpm { 0.0 };
    std::atomic<double> audioTime { 0.0 };     // input-timeline seconds at the end of the last block
    std::atomic<double> audioWall { 0.0 };     // wall clock (ms) when that was written
    std::atomic<double> lookaheadSec { 0.0 };

private:
    juce::AudioBuffer<float> delayBuf;
    std::vector<float> mono;
    int writePos = 0, delaySamples = 0, lastPreset = -1, lastLook = -1;
    int openId[16][128] {};
    int openLane[16][128] {};
    double midiHold = 0.0;     // samples left in which MIDI counts as 'active' (Auto mode)
    double sr = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatVizProcessor)
};
