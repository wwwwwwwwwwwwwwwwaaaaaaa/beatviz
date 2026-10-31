// Headless test: sends MIDI notes into the plugin, checks the events, and renders snapshots.
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

static const char* noteName (int m)
{
    static const char* n[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    return n[((m % 12) + 12) % 12];
}

static void setP (BeatVizProcessor& proc, const char* id, float v)
{
    auto* p = proc.apvts.getParameter (id);
    p->setValueNotifyingHost (p->convertTo0to1 (v));
}

static void savePng (const juce::Image& img, const juce::String& name)
{
    juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (name);
    out.deleteFile();
    juce::FileOutputStream fos (out);
    juce::PNGImageFormat().writeImageToStream (img, fos);
    std::printf ("wrote %s\n", out.getFullPathName().toRawUTF8());
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 44100.0;
    const int block = 512;
    BeatVizProcessor proc;
    proc.setPlayConfigDetails (0, 2, sr, block);
    proc.prepareToPlay (sr, block);

    // channel 1: melody arp (E4 G4 B4 D5), channel 2: pad chord, channel 3: 808 line, channel 4: high plucks
    const double beat = 60.0 / 142.0;
    const int arp[4] = { 64, 67, 71, 74 }, bass[4] = { 40, 40, 43, 38 }, hi[4] = { 76, 79, 83, 86 };

    auto run = [&] (double seconds, BeatVizEditor* ed, std::vector<VizEvent>* log)
    {
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        const int blocks = (int) (seconds * sr / block);
        int lastEighth = -1, lastBeat = -1;
        for (int b = 0; b < blocks; ++b)
        {
            midi.clear();
            const double t = (double) b * block / sr;
            const int eighth = (int) std::floor (t / (beat / 2)), bt = (int) std::floor (t / beat);
            if (eighth != lastEighth)
            {
                if (lastEighth >= 0) midi.addEvent (juce::MidiMessage::noteOff (1, arp[lastEighth % 4]), 5);
                midi.addEvent (juce::MidiMessage::noteOn (1, arp[eighth % 4], (juce::uint8) 100), 10);
                midi.addEvent (juce::MidiMessage::noteOn (4, hi[eighth % 4], (juce::uint8) 80), 10);
                midi.addEvent (juce::MidiMessage::noteOff (4, hi[eighth % 4]), 200);
                lastEighth = eighth;
            }
            if (bt != lastBeat)
            {
                if (lastBeat >= 0) midi.addEvent (juce::MidiMessage::noteOff (3, bass[lastBeat % 4]), 5);
                midi.addEvent (juce::MidiMessage::noteOn (3, bass[bt % 4], (juce::uint8) 120), 10);
                if (bt % 4 == 0) for (int n : { 52, 55, 59 }) midi.addEvent (juce::MidiMessage::noteOn (2, n, (juce::uint8) 70), 10);
                lastBeat = bt;
            }
            proc.processBlock (buf, midi);
            if (log) { VizEvent ev[128]; int n; while ((n = proc.analyzer.popEvents (ev, 128)) > 0) for (int i = 0; i < n; ++i) log->push_back (ev[i]); }
            else if (ed)
            {
                // run in real time so the wall-clock scrolling matches the notes
                juce::Thread::sleep ((int) (1000.0 * block / sr));
                if (b % 5 == 0) ed->updateNow();
            }
        }
        if (ed) ed->updateNow();
    };

    // 1) event check
    std::vector<VizEvent> log;
    run (3.0, nullptr, &log);
    int starts[4] = {}, ends = 0;
    for (auto& e : log) { if (e.type == 0) ++starts[e.lane]; else ++ends; }
    std::printf ("starts per tab: %d %d %d %d, ends: %d, key index: %d\n", starts[0], starts[1], starts[2], starts[3], ends, proc.analyzer.keyIndex.load());
    int shown = 0;
    for (auto& e : log) if (e.type == 0 && shown++ < 6)
        std::printf ("  tab %d note %s%d vel %d\n", e.lane + 1, noteName ((int) e.midi), (int) e.midi / 12 - 1, e.vel);

    // 2) one picture per style (real-time run, ~4 s each)
    for (int p = 0; p < 3; ++p)
    {
        setP (proc, "preset", (float) p);
        proc.prepareToPlay (sr, block);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        ed->setSize (501, 892);
        auto* e = dynamic_cast<BeatVizEditor*> (ed.get());
        e->updateNow();                                   // picks up the style defaults
        run (4.0, e, nullptr);
        savePng (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.f), "preview_style" + juce::String (p) + ".png");
        if (p == 0)
            for (int pg = 0; pg < 3; ++pg)
            {
                e->openSettings (pg);
                e->updateNow();
                savePng (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.f), "preview_page" + juce::String (pg) + ".png");
            }
    }

    // 3) reversed direction
    setP (proc, "preset", 0); setP (proc, "dir", 1);
    proc.prepareToPlay (sr, block);
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        ed->setSize (501, 892);
        auto* e = dynamic_cast<BeatVizEditor*> (ed.get());
        e->updateNow();
        run (4.0, e, nullptr);
        savePng (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.f), "preview_reversed.png");
    }
    return 0;
}
