#include <cstring>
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
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Source",
                                                   StringArray { "Auto", "Audio only", "MIDI only" }, 0));
    StringArray chans { "Any" };
    for (int c = 1; c <= 16; ++c) chans.add (String (c));
    for (int i = 0; i < 4; ++i)
    {
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { "ch" + String (i), 1 }, "Tab " + String (i + 1) + " MIDI channel", chans, i + 1));
        l.add (std::make_unique<AudioParameterBool> (ParameterID { "show" + String (i), 1 }, "Show tab " + String (i + 1), true));
    }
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
    std::memset (openId, 0, sizeof (openId));
    midiHold = 0.0;
}

void BeatVizProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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

    // 0) MIDI notes (exact notes from FL's piano roll, if routed to this plugin)
    {
        static const char* chIds[4] = { "ch0", "ch1", "ch2", "ch3" };
        const int mode = (int) getParam ("mode");
        int chSel[4];
        for (int i = 0; i < 4; ++i) chSel[i] = (int) getParam (chIds[i]);
        const double base = analyzer.nowSec();
        bool gotNote = false;

        auto laneFor = [&] (int ch)
        {
            for (int i = 0; i < 4; ++i) if (chSel[i] == ch) return i;
            for (int i = 0; i < 4; ++i) if (chSel[i] == 0) return i;
            return -1;
        };
        auto endNote = [&] (int ch0, int note, double t)
        {
            if (openId[ch0][note] != 0)
            {
                analyzer.injectEvent (1, openLane[ch0][note], openId[ch0][note], t, (float) note, 0);
                openId[ch0][note] = 0;
            }
        };

        if (mode != 1)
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
                    openId[ch0][note] = id; openLane[ch0][note] = lane;
                    analyzer.injectEvent (0, lane, id, t, (float) note, m.getVelocity());
                    gotNote = true;
                }
                else if (m.isNoteOff())
                    endNote (m.getChannel() - 1, m.getNoteNumber(), t);
                else if (m.isAllNotesOff() || m.isAllSoundOff())
                    for (int c = 0; c < 16; ++c) for (int nn = 0; nn < 128; ++nn) endNote (c, nn, t);
            }

        if (gotNote) midiHold = 3.0 * sr; else midiHold = juce::jmax (0.0, midiHold - n);
        const bool useMidi = mode == 2 || (mode == 0 && midiHold > 0.0);
        analyzer.setDetect (! useMidi);
    }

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
