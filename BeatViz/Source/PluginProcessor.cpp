#include "PluginProcessor.h"
#include "PluginEditor.h"

BeatVizProcessor::BeatVizProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout BeatVizProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;

    StringArray presetNames;
    for (auto& p : getPresets()) presetNames.add (p.name);

    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "preset", 1 }, "Preset", presetNames, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "look", 1 }, "Lookahead",
                                                   StringArray { "Off", "0.5 s", "1 s", "2 s", "3 s" }, 1));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "sens", 1 }, "Sensitivity",
                                                  NormalisableRange<float> (0.f, 1.f), 0.5f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "glow", 1 }, "Glow",
                                                  NormalisableRange<float> (0.2f, 2.f), 1.f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "sync", 1 }, "Sync (ms)",
                                                  NormalisableRange<float> (-200.f, 200.f, 1.f), 0.f));
    return l;
}

double BeatVizProcessor::lookaheadSeconds (int choice)
{
    static const double v[] = { 0.0, 0.5, 1.0, 2.0, 3.0 };
    return v[juce::jlimit (0, 4, choice)];
}

bool BeatVizProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto& o = l.getMainOutputChannelSet();
    return (o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono()) && o == l.getMainInputChannelSet();
}

void BeatVizProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    analyzer.prepare (sr);
    mono.assign ((size_t) juce::jmax (samplesPerBlock, 512), 0.f);
    delayBuf.setSize (2, (int) (3.0 * sr) + 64);
    delayBuf.clear();
    writePos = 0;
    lastPreset = lastLook = -1;      // force re-apply in processBlock
}

void BeatVizProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int nch = buffer.getNumChannels();

    const int preset = (int) getParam ("preset");
    if (preset != lastPreset) { analyzer.setPreset (preset); lastPreset = preset; }

    const int look = (int) getParam ("look");
    if (look != lastLook)
    {
        lastLook = look;
        delaySamples = (int) std::lround (lookaheadSeconds (look) * sr);
        delayBuf.clear();
        lookaheadSec.store ((double) delaySamples / sr);
        setLatencySamples (delaySamples);
    }

    analyzer.setSensitivity (getParam ("sens"));
    analyzer.setSyncMs (getParam ("sync"));

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm())
                hostBpm.store (*bpm);

    // 1) analyse the dry input
    if ((int) mono.size() < n) mono.resize ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        float s = 0.f;
        for (int c = 0; c < nch; ++c) s += buffer.getReadPointer (c)[i];
        mono[(size_t) i] = nch > 0 ? s / (float) nch : 0.f;
    }
    analyzer.push (mono.data(), n);
    audioTime.store (analyzer.nowSec());
    audioWall.store (juce::Time::getMillisecondCounterHiRes());

    // 2) delay the audio so the visuals can "see the future" (host compensates via reported latency)
    if (delaySamples > 0)
    {
        const int size = delayBuf.getNumSamples();
        for (int c = 0; c < juce::jmin (nch, 2); ++c)
        {
            float* data = buffer.getWritePointer (c);
            float* dl = delayBuf.getWritePointer (c);
            int w = writePos;
            for (int i = 0; i < n; ++i)
            {
                dl[w] = data[i];
                int r = w - delaySamples;
                if (r < 0) r += size;
                data[i] = dl[r];
                if (++w >= size) w = 0;
            }
        }
        writePos = (writePos + n) % size;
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
