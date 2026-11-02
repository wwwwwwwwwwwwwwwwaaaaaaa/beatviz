#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "TapShared.h"

// BeatViz Tap: put it on the Master mixer track. It does not change the sound.
class BeatVizTapProcessor : public juce::AudioProcessor
{
public:
    BeatVizTapProcessor();

    void prepareToPlay (double sampleRate, int) override { sr = sampleRate; curSlot = -1; curPeak = 0.f; }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "BeatViz Tap"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

private:
    TapShared shared;
    double sr = 44100.0;
    int64_t curSlot = -1;
    float curPeak = 0.f;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatVizTapProcessor)
};
