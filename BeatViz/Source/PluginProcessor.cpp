#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "LinkProtocol.h"
#include <cstring>

// ---- sends notes, song position and settings to the BeatViz Viewer app (same computer, UDP) ----
struct BeatVizProcessor::ViewerLink : private juce::Thread, private juce::Timer
{
    explicit ViewerLink (BeatVizProcessor& p) : Thread ("BeatViz viewer link"), proc (p)
    {
        startTimer (250);
        startThread();
    }

    ~ViewerLink() override
    {
        stopTimer();
        stopThread (1000);
    }

    void timerCallback() override { refreshState(); }

    void refreshState()                  // message thread: safe place to read the settings tree
    {
        if (auto xml = proc.apvts.copyState().createXml())
        {
            const juce::String text = xml->toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
            const juce::ScopedLock sl (lock);
            if (text != cache) { cache = text; dirty = true; }
        }
    }

    void run() override
    {
        juce::DatagramSocket socket (false);
        double lastState = 0.0;
        while (! threadShouldExit())
        {
            sendTransport (socket);
            sendEvents (socket);

            const double now = juce::Time::getMillisecondCounterHiRes();
            juce::String text;
            {
                const juce::ScopedLock sl (lock);
                if ((dirty || now - lastState > 1500.0) && cache.isNotEmpty()) { text = cache; dirty = false; }
            }
            if (text.isNotEmpty()) { lastState = now; sendState (socket, text); }
            wait (10);
        }
    }

    void sendTransport (juce::DatagramSocket& socket)
    {
        const double wall = juce::Time::getMillisecondCounterHiRes() * 0.001;
        double bpm = proc.hostBpm.load(); if (bpm <= 0.0) bpm = 120.0;
        const double age = wall - proc.hostWall.load();
        const bool playing = proc.hostPlaying.load() && age < 1.0;
        bvlink::Header h { bvlink::kMagic, bvlink::Transport, 0, 1 };
        bvlink::TransportPkt t { proc.hostPpq.load() + (playing ? age * bpm / 60.0 : 0.0), bpm, proc.loopAuto.load(),
                                 proc.beatsPerBar.load(), playing ? 1 : 0 };
        char buf[sizeof (h) + sizeof (t)];
        std::memcpy (buf, &h, sizeof (h));
        std::memcpy (buf + sizeof (h), &t, sizeof (t));
        socket.write ("127.0.0.1", bvlink::kPort, buf, (int) sizeof (buf));
    }

    void sendEvents (juce::DatagramSocket& socket)
    {
        VizEvent ev[40];
        int n;
        while ((n = proc.analyzer.popNetEvents (ev, 40)) > 0)
        {
            bvlink::Header h { bvlink::kMagic, bvlink::Events, 0, (uint16_t) n };
            std::vector<char> buf (sizeof (h) + (size_t) n * sizeof (bvlink::EventPkt));
            std::memcpy (buf.data(), &h, sizeof (h));
            for (int i = 0; i < n; ++i)
            {
                bvlink::EventPkt e { ev[i].type, ev[i].lane, ev[i].id, ev[i].vel, ev[i].t, ev[i].midi };
                std::memcpy (buf.data() + sizeof (h) + (size_t) i * sizeof (e), &e, sizeof (e));
            }
            socket.write ("127.0.0.1", bvlink::kPort, buf.data(), (int) buf.size());
        }
    }

    void sendState (juce::DatagramSocket& socket, const juce::String& text)
    {
        const auto len = (int) text.getNumBytesAsUTF8();
        if (len <= 0 || len > 60000) return;
        bvlink::Header h { bvlink::kMagic, bvlink::State, 0, 0 };
        std::vector<char> buf (sizeof (h) + (size_t) len);
        std::memcpy (buf.data(), &h, sizeof (h));
        std::memcpy (buf.data() + sizeof (h), text.toRawUTF8(), (size_t) len);
        socket.write ("127.0.0.1", bvlink::kPort, buf.data(), (int) buf.size());
    }

    BeatVizProcessor& proc;
    juce::CriticalSection lock;
    juce::String cache;
    bool dirty = false;
};

BeatVizProcessor::BeatVizProcessor (bool enableViewerLink)
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    clearSeen();
    if (enableViewerLink) link = std::make_unique<ViewerLink> (*this);
}

BeatVizProcessor::~BeatVizProcessor() = default;

void BeatVizProcessor::refreshLinkState() { if (link != nullptr) link->refreshState(); }

juce::AudioProcessorValueTreeState::ParameterLayout BeatVizProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;

    StringArray presetNames;
    for (auto& p : getPresets()) presetNames.add (p.name);
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "preset", 1 }, "Style", presetNames, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "glow", 1 }, "Glow", NormalisableRange<float> (0.2f, 2.f), 1.f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "blur", 1 }, "Background blur", NormalisableRange<float> (0.f, 1.f), 0.7f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "bgDim", 1 }, "Background darkness", NormalisableRange<float> (0.3f, 0.95f), 0.7f));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bars", 1 }, "Cinema bars", false));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "loopBars", 1 }, "Loop length",
                                                   StringArray { "Auto", "1 bar", "2 bars", "4 bars", "8 bars", "16 bars" }, 0));
    {
        static const char* nm[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        StringArray keys { "Auto" };
        for (int m = 0; m < 2; ++m) for (int i = 0; i < 12; ++i) keys.add (String (nm[i]) + (m == 0 ? " major" : " minor"));
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { "key", 1 }, "Key", keys, 0));
    }
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "view", 1 }, "Notes shown",
                                                   StringArray { "All tabs together", "Selected tab only" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "dir", 1 }, "Scroll direction",
                                                   StringArray { "Left to right", "Right to left" }, 0));

    StringArray chans { "Any" };
    for (int c = 1; c <= 16; ++c) chans.add (String (c));
    for (int i = 0; i < kLanes; ++i)
    {
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { "ch" + String (i), 1 }, "Tab " + String (i + 1) + " MIDI channel", chans, i + 1));
        l.add (std::make_unique<AudioParameterBool> (ParameterID { "show" + String (i), 1 }, "Show tab " + String (i + 1), i < 4));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { "lo" + String (i), 1 }, "Tab " + String (i + 1) + " lowest note",
                                                      NormalisableRange<float> (0.f, 108.f, 1.f), (float) getPresets()[0].pitchLo[(size_t) i]));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { "span" + String (i), 1 }, "Tab " + String (i + 1) + " note range",
                                                      NormalisableRange<float> (6.f, 60.f, 1.f), 24.f));
    }
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "ahead", 1 }, "Preview (beats ahead)", NormalisableRange<float> (0.f, 6.f, 0.5f), 3.f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "trail", 1 }, "Trail (beats)", NormalisableRange<float> (1.f, 7.f, 0.5f), 4.f));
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
    const int n = buffer.getNumSamples();

    // ---- where are we in the song? ----
    double bpm = hostBpm.load(), ppq0 = -1.0;
    bool playing = false;
    int tsNum = 4;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) { bpm = *b; hostBpm.store (bpm); }
            if (auto q = pos->getPpqPosition()) ppq0 = *q;
            playing = pos->getIsPlaying();
            if (auto ts = pos->getTimeSignature()) tsNum = juce::jmax (1, ts->numerator);
        }
    if (bpm <= 0.0) bpm = 120.0;
    const double wall0 = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const bool havePpq = ppq0 >= 0.0;
    if (! havePpq) ppq0 = wall0 * bpm / 60.0;          // no song position from the host: use a free-running clock
    hostPpq.store (ppq0);
    hostWall.store (wall0);
    hostPlaying.store (playing || ! havePpq);
    beatsPerBar.store (tsNum);

    // watch for the song position jumping back: that is the pattern/loop length
    if (havePpq && playing)
    {
        if (lastPpq >= 0.0 && ppq0 < lastPpq - 0.5)
        {
            if (haveCycle)
            {
                const double bars = juce::jmax (1.0, std::round ((lastPpq - cycleStart) / (double) tsNum));
                loopAuto.store (bars * (double) tsNum);
            }
            cycleStart = ppq0;
            haveCycle = true;
        }
        lastPpq = ppq0 + (double) n / sr * bpm / 60.0;
    }
    else { lastPpq = -1.0; haveCycle = false; }

    static const char* chIds[kLanes] = { "ch0", "ch1", "ch2", "ch3", "ch4", "ch5", "ch6", "ch7" };
    int chSel[kLanes];
    for (int i = 0; i < kLanes; ++i) chSel[i] = (int) getParam (chIds[i]);

    // which tabs listen to this note colour? every tab set to it gets the note; if none, tabs set to "Any" do
    auto lanesFor = [&] (int ch)
    {
        int mask = 0;
        for (int i = 0; i < kLanes; ++i) if (chSel[i] == ch) mask |= 1 << i;
        if (mask == 0) for (int i = 0; i < kLanes; ++i) if (chSel[i] == 0) mask |= 1 << i;
        return mask;
    };
    auto beatAt = [&] (int pos) { return ppq0 + (double) pos / sr * bpm / 60.0; };
    auto endNote = [&] (int ch0, int note, double beat)
    {
        for (int lane = 0; lane < kLanes; ++lane)
            if (openId[ch0][note][lane] != 0)
            {
                analyzer.noteEnd (lane, openId[ch0][note][lane], beat, note);
                openId[ch0][note][lane] = 0;
            }
    };

    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const double beat = beatAt (meta.samplePosition);
        if (m.isNoteOn())
        {
            const int ch0 = m.getChannel() - 1, note = m.getNoteNumber();
            seenCount[(size_t) ch0].fetch_add (1);
            const int mask = lanesFor (m.getChannel());
            if (mask == 0) continue;
            endNote (ch0, note, beat);
            for (int lane = 0; lane < kLanes; ++lane)
                if (mask & (1 << lane))
                {
                    const int id = analyzer.newNoteId();
                    openId[ch0][note][lane] = id;
                    analyzer.noteOn (lane, id, beat, wall0 + (double) meta.samplePosition / sr, note, m.getVelocity());
                }
        }
        else if (m.isNoteOff())
            endNote (m.getChannel() - 1, m.getNoteNumber(), beat);
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            for (int c = 0; c < 16; ++c)
                for (int nn = 0; nn < 128; ++nn)
                    endNote (c, nn, beat);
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

