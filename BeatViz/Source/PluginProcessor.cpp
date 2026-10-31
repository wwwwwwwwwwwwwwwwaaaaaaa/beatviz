#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cstring>

BeatVizProcessor::BeatVizProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout BeatVizProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;

    StringArray presetNames;
    for (auto& p : getPresets()) presetNames.add (p.name);
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "preset", 1 }, "Style", presetNames, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "glow", 1 }, "Glow", NormalisableRange<float> (0.2f, 2.f), 1.f));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "dir", 1 }, "Scroll direction",
                                                   StringArray { "Left to right", "Right to left" }, 0));

    StringArray chans { "Any" };
    for (int c = 1; c <= 16; ++c) chans.add (String (c));
    for (int i = 0; i < 4; ++i)
    {
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { "ch" + String (i), 1 }, "Tab " + String (i + 1) + " MIDI channel", chans, i + 1));
        l.add (std::make_unique<AudioParameterBool> (ParameterID { "show" + String (i), 1 }, "Show tab " + String (i + 1), true));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { "lo" + String (i), 1 }, "Tab " + String (i + 1) + " lowest note",
                                                      NormalisableRange<float> (0.f, 108.f, 1.f), (float) getPresets()[0].pitchLo[(size_t) i]));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { "span" + String (i), 1 }, "Tab " + String (i + 1) + " note range",
                                                      NormalisableRange<float> (6.f, 60.f, 1.f), 24.f));
    }
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "noteY", 1 }, "Notes up/down", NormalisableRange<float> (-0.3f, 0.3f), 0.f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "noteSpread", 1 }, "Notes spread", NormalisableRange<float> (0.4f, 2.f), 1.f));
    return l;
}

bool BeatVizProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void BeatVizProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    std::memset (openId, 0, sizeof (openId));
    analyzer.reset();
}

void BeatVizProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();                                   // this plugin makes no sound

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm())
                hostBpm.store (*bpm);

    static const char* chIds[4] = { "ch0", "ch1", "ch2", "ch3" };
    int chSel[4];
    for (int i = 0; i < 4; ++i) chSel[i] = (int) getParam (chIds[i]);

    // all timestamps use the wall clock so the display keeps scrolling even if FL pauses this plugin
    const double base = juce::Time::getMillisecondCounterHiRes() * 0.001;

    auto laneFor = [&] (int ch)
    {
        for (int i = 0; i < 4; ++i) if (chSel[i] == ch) return i;       // exact channel match first
        for (int i = 0; i < 4; ++i) if (chSel[i] == 0) return i;        // then a tab set to "Any"
        return -1;
    };
    auto endNote = [&] (int ch0, int note, double t)
    {
        if (openId[ch0][note] != 0)
        {
            analyzer.noteEnd (openLane[ch0][note], openId[ch0][note], t, note);
            openId[ch0][note] = 0;
        }
    };

    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const double t = base + (double) meta.samplePosition / sr;
        if (m.isNoteOn())
        {
            const int ch0 = m.getChannel() - 1, note = m.getNoteNumber();
            const int lane = laneFor (m.getChannel());
            if (lane < 0) continue;
            endNote (ch0, note, t);
            const int id = analyzer.newNoteId();
            openId[ch0][note] = id;
            openLane[ch0][note] = lane;
            analyzer.noteOn (lane, id, t, note, m.getVelocity());
        }
        else if (m.isNoteOff())
            endNote (m.getChannel() - 1, m.getNoteNumber(), t);
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            for (int c = 0; c < 16; ++c)
                for (int n = 0; n < 128; ++n)
                    endNote (c, n, t);
    }
}

juce::AudioProcessorEditor* BeatVizProcessor::createEditor() { return new BeatVizEditor (*this); }

void BeatVizProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void BeatVizProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BeatVizProcessor(); }
