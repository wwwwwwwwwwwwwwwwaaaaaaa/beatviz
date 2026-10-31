#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Analyzer.h"

// BeatViz MIDI: an instrument that makes no sound. Add it to the Channel Rack, put notes in its
// piano roll, and it draws them. Note colour (= MIDI channel) picks the tab.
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

    const juce::String getName() const override { return "BeatViz MIDI"; }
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
    float getParam (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }

    juce::AudioProcessorValueTreeState apvts;
    Analyzer analyzer;
    std::atomic<double> hostBpm { 0.0 };

private:
    int openId[16][128] {};
    int openLane[16][128] {};
    double sr = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatVizProcessor)
};
