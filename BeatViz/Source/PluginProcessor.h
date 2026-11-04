#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Analyzer.h"

// BeatViz MIDI: an instrument that makes no sound. Add it to the Channel Rack, put notes in its
// piano roll, and it draws them. Note colour (= MIDI channel) picks the tab.
class BeatVizProcessor : public juce::AudioProcessor
{
public:
    explicit BeatVizProcessor (bool enableViewerLink = true);   // the Viewer app uses false
    void clearSeen() { for (auto& c : seenCount) c.store (0); }
    ~BeatVizProcessor() override;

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

    void refreshLinkState();                    // (used by tests; normally a timer does this)
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    float getParam (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }

    juce::AudioProcessorValueTreeState apvts;
    Analyzer analyzer;
    std::atomic<double> hostBpm { 0.0 };
    std::atomic<double> hostPpq { 0.0 };        // song position in beats at the start of the last block
    std::atomic<double> hostWall { 0.0 };       // wall clock (s) when that block started
    std::atomic<bool> hostPlaying { false };
    std::atomic<int> beatsPerBar { 4 };
    std::atomic<double> linkLastRx { 0.0 };     // (Viewer app) wall clock when data last arrived from the plugin
    std::atomic<double> loopAuto { 0.0 };
    std::array<std::atomic<int>, 16> seenCount;   // notes heard per note colour (1..16 -> index 0..15)       // loop length in beats found by watching the song position jump back

private:
    struct ViewerLink;
    std::unique_ptr<ViewerLink> link;
    int openId[16][128][kLanes] {};      // note id per channel / note / tab (0 = not playing)
    double sr = 44100.0;
    double lastPpq = -1.0, cycleStart = 0.0;
    bool haveCycle = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatVizProcessor)
};
