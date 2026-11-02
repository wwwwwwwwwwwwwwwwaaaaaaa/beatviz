#include "TapProcessor.h"

BeatVizTapProcessor::BeatVizTapProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

bool BeatVizTapProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto& o = l.getMainOutputChannelSet();
    return (o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono()) && o == l.getMainInputChannelSet();
}

void BeatVizTapProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;     // audio passes through untouched
    const int n = buffer.getNumSamples(), nch = buffer.getNumChannels();
    const double base = (double) juce::Time::currentTimeMillis() * 0.001;

    for (int i = 0; i < n; ++i)
    {
        float pk = 0.f;
        for (int c = 0; c < nch; ++c) pk = std::max (pk, std::abs (buffer.getReadPointer (c)[i]));
        const int64_t slot = (int64_t) std::floor ((base + (double) i / sr) * 100.0);
        if (slot != curSlot)
        {
            if (curSlot >= 0) shared.write (curSlot, curPeak);
            curSlot = slot;
            curPeak = 0.f;
        }
        curPeak = std::max (curPeak, pk);
    }
    if (curSlot >= 0) { shared.write (curSlot, curPeak); shared.setNewest (curSlot); }
}

namespace
{
    struct TapEditor : public juce::AudioProcessorEditor
    {
        explicit TapEditor (BeatVizTapProcessor& p) : AudioProcessorEditor (&p)
        {
            setSize (340, 110);
            label.setText ("BeatViz Tap\n\nLeave this on the Master track. It doesn't change your sound; "
                           "it just sends the loudness to BeatViz MIDI so its waveform follows your beat.",
                           juce::dontSendNotification);
            label.setJustificationType (juce::Justification::centredLeft);
            label.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.85f));
            addAndMakeVisible (label);
        }
        void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff101014)); }
        void resized() override { label.setBounds (getLocalBounds().reduced (12)); }
        juce::Label label;
    };
}

juce::AudioProcessorEditor* BeatVizTapProcessor::createEditor() { return new TapEditor (*this); }
