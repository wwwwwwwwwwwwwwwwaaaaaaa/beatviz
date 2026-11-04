// Headless test: simulates FL (song position, MIDI notes, master audio), renders snapshots.
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/TapProcessor.h"
#include "../Source/ViewerReceiver.h"

static void setP (BeatVizProcessor& proc, const char* id, float v)
{
    auto* p = proc.apvts.getParameter (id);
    p->setValueNotifyingHost (p->convertTo0to1 (v));
}

static void savePng (const juce::Image& img, const juce::String& name)
{
    if (juce::SystemStats::getEnvironmentVariable ("BEATVIZ_PNG", "").isEmpty()) return;     // pictures only when asked for
    juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (name);
    out.deleteFile();
    juce::FileOutputStream fos (out);
    juce::PNGImageFormat().writeImageToStream (img, fos);
    std::printf ("wrote %s\n", out.getFullPathName().toRawUTF8());
}

struct TestHead : public juce::AudioPlayHead
{
    double ppq = 0.0, bpm = 142.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setPpqPosition (ppq);
        i.setBpm (bpm);
        i.setIsPlaying (true);
        i.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
        return i;
    }
};

static int keyOf (const std::vector<std::pair<int, double>>& notes, int bassNote)
{
    Analyzer a;
    int id = 0;
    double beat = 0.0;
    for (int rep = 0; rep < 6; ++rep)
    {
        a.noteOn (2, ++id, beat, 0.0, bassNote, 110);
        for (auto& n : notes) { a.noteOn (1, ++id, beat, 0.0, n.first, 90); a.noteEnd (1, id, beat + n.second, n.first); }
        a.noteEnd (2, 1, beat + 4.0, bassNote);
        beat += 4.0;
    }
    return a.keyIndex.load();
}

int main (int argc, char** argv)
{
    if (argc > 1 && juce::String (argv[1]) == "key")
    {
        // C minor: bass C2, chords Cm / Ab / Eb / Bb tones and a melody  ->  expect 12 (C minor)
        std::printf ("C minor idea -> key index %d (12 = C minor)\n", keyOf ({ { 60, 3.0 }, { 63, 3.0 }, { 67, 3.0 }, { 68, 1.0 }, { 70, 1.0 }, { 65, 1.0 }, { 72, 2.0 } }, 36));
        // C major: bass C2, C E G, plus F A D tones  ->  expect 0 (C major)
        std::printf ("C major idea -> key index %d (0 = C major)\n", keyOf ({ { 60, 3.0 }, { 64, 3.0 }, { 67, 3.0 }, { 65, 1.0 }, { 69, 1.0 }, { 62, 1.0 }, { 72, 2.0 } }, 36));
        // A minor
        std::printf ("A minor idea -> key index %d (21 = A minor)\n", keyOf ({ { 57, 3.0 }, { 60, 3.0 }, { 64, 3.0 }, { 62, 1.0 }, { 65, 1.0 }, { 67, 1.0 } }, 33));
        return 0;
    }
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 44100.0;
    const int block = 512;
    const double loopBeats = 8.0;      // a 2-bar pattern that loops (song position jumps back)

    // a fake blurry "photo" for the background test
    {
        juce::Image img (juce::Image::RGB, 640, 1138, true);
        juce::Graphics g (img);
        g.fillAll (juce::Colour (0xff14121a));
        juce::Random r (7);
        for (int i = 0; i < 16; ++i)
        {
            g.setColour (juce::Colour::fromHSV (r.nextFloat(), 0.6f, 0.5f + 0.5f * r.nextFloat(), 1.f));
            g.fillEllipse (r.nextFloat() * 600.f, r.nextFloat() * 1100.f, 40.f + r.nextFloat() * 160.f, 40.f + r.nextFloat() * 160.f);
        }
        juce::File f ("/tmp/bg_test.png"); f.deleteFile();
        juce::FileOutputStream fos (f);
        juce::PNGImageFormat().writeImageToStream (img, fos);
    }

    BeatVizProcessor proc;
    BeatVizTapProcessor tap;
    TestHead head;
    proc.setPlayHead (&head);
    proc.setPlayConfigDetails (0, 2, sr, block);
    tap.setPlayConfigDetails (2, 2, sr, block);
    proc.prepareToPlay (sr, block);
    tap.prepareToPlay (sr, block);

    // melody on colour 1 (E4 G4 B4 D5), 808 on colour 3, pad chord on colour 2, plucks on colour 4
    const int arp[4] = { 64, 67, 71, 74 }, bass[4] = { 40, 40, 43, 38 }, hi[4] = { 76, 79, 83, 86 };

    auto run = [&] (double seconds, BeatVizEditor* ed)
    {
        juce::AudioBuffer<float> buf (2, block), audio (2, block);
        juce::MidiBuffer midi;
        const int blocks = (int) (seconds * sr / block);
        for (int b = 0; b < blocks; ++b)
        {
            midi.clear();
            const double beatsPerBlock = (double) block / sr * head.bpm / 60.0;
            const double p0 = head.ppq, p1 = p0 + beatsPerBlock;
            // events on 1/2-beat steps inside this block
            for (double st = std::ceil (p0 * 2.0) / 2.0; st < p1 - 1e-9; st += 0.5)
            {
                const int pos = (int) ((st - p0) / beatsPerBlock * block);
                const int e = (int) std::lround (std::fmod (st, loopBeats) * 2.0);
                midi.addEvent (juce::MidiMessage::noteOn (1, arp[e % 4], (juce::uint8) 100), pos);
                midi.addEvent (juce::MidiMessage::noteOff (1, arp[e % 4]), juce::jmin (block - 1, pos + 90));
                if (e % 2 == 0) midi.addEvent (juce::MidiMessage::noteOn (4, hi[(e / 2) % 4], (juce::uint8) 80), pos);
                if (e % 2 == 0) midi.addEvent (juce::MidiMessage::noteOff (4, hi[(e / 2) % 4]), juce::jmin (block - 1, pos + 120));
                if (e % 4 == 0) midi.addEvent (juce::MidiMessage::noteOn (3, bass[(e / 4) % 4], (juce::uint8) 120), pos);
                if (e % 4 == 3) midi.addEvent (juce::MidiMessage::noteOff (3, bass[(e / 4) % 4]), pos);
                if (e == 0) for (int n : { 52, 55, 59 }) midi.addEvent (juce::MidiMessage::noteOn (2, n, (juce::uint8) 70), pos);
                if (e == 12) for (int n : { 52, 55, 59 }) midi.addEvent (juce::MidiMessage::noteOff (2, n), pos);
            }
            proc.processBlock (buf, midi);

            // fake master audio: a "kick" every beat
            audio.clear();
            for (int i = 0; i < block; ++i)
            {
                const double beat = p0 + (double) i / block * beatsPerBlock;
                const double ph = beat - std::floor (beat);
                const float v = (float) (0.8 * std::exp (-ph * 9.0) * std::sin (6.28318 * 55.0 * ph));
                audio.setSample (0, i, v); audio.setSample (1, i, v);
            }
            juce::MidiBuffer none;
            tap.processBlock (audio, none);

            head.ppq = p1;
            if (head.ppq >= loopBeats) head.ppq -= loopBeats;       // pattern loops
            juce::Thread::sleep ((int) (1000.0 * block / sr));
            if (ed && b % 5 == 0) ed->updateNow();
        }
        if (ed) ed->updateNow();
    };

    auto snap = [&] (juce::AudioProcessorEditor& ed, const juce::String& name)
    {
        savePng (ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.f), name);
    };

    // pass 1: Ginseng, plain; loop length auto
    setP (proc, "preset", 0);
    // like a real session: the tabs point at colours that never send anything, until Auto-assign fixes it
    setP (proc, "ch0", 6); setP (proc, "ch1", 11); setP (proc, "ch2", 3); setP (proc, "ch3", 15);
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        ed->setSize (501, 892);
        auto* e = dynamic_cast<BeatVizEditor*> (ed.get());
        e->updateNow();
        std::printf ("start: lo0=%.0f span0=%.0f\n", proc.getParam ("lo0"), proc.getParam ("span0"));
        run (1.5, e);
        e->openSettings (0); e->updateNow(); snap (*ed, "preview_tabs_before.png");
        e->pressAutoAssign(); e->closeSettings();   // one click: tabs follow the colours that were heard
        run (0.5, e);
        std::printf ("after 2s: lo0=%.0f span0=%.0f\n", proc.getParam ("lo0"), proc.getParam ("span0"));
        snap (*ed, "preview_first.png");
        run (9.0, e);                                 // a few passes: pattern learned
        std::printf ("after learn: lo0=%.0f span0=%.0f\n", proc.getParam ("lo0"), proc.getParam ("span0"));
        snap (*ed, "preview_learned.png");
        e->debugDump();
        for (int f = 0; f < 8; ++f) { run (0.1, e); snap (*ed, "frame_" + juce::String (f) + ".png"); }
        e->fitToNotes(); run (1.0, e); snap (*ed, "preview_fit.png");
        for (int pg = 1; pg < 4; ++pg) {
            std::printf ("page %d: lo0=%.0f span0=%.0f\n", pg, proc.getParam ("lo0"), proc.getParam ("span0")); e->openSettings (pg); e->updateNow(); snap (*ed, "preview_page" + juce::String (pg) + ".png"); }
        std::printf ("auto loop beats found: %.2f\n", proc.loopAuto.load());
    }

    // pass 2: backdrop with a picture, picked colour, cinema bars
    proc.apvts.state.setProperty ("bgPath", "/tmp/bg_test.png", nullptr);
    proc.apvts.state.setProperty ("bgColour", juce::Colour (0xff3a8cff).toString(), nullptr);
    setP (proc, "bars", 1);
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        ed->setSize (501, 892);
        auto* e = dynamic_cast<BeatVizEditor*> (ed.get());
        e->updateNow();
        run (9.0, e);
        snap (*ed, "preview_backdrop.png");
    }
    // the Viewer app: the plugin sends everything over UDP, a second processor mirrors it
    {
        std::mutex mtx;
        std::vector<std::function<void()>> queue;
        BeatVizProcessor viewerProc (false);
        ViewerReceiver rx (viewerProc, [&] (std::function<void()> f) { std::lock_guard<std::mutex> l (mtx); queue.push_back (std::move (f)); });
        std::printf ("viewer port bound: %d\n", (int) rx.portIsFree());

        proc.apvts.state.setProperty ("title", "viewer test", nullptr);
        std::unique_ptr<juce::AudioProcessorEditor> ed1 (proc.createEditor()), ed2 (viewerProc.createEditor());
        ed1->setSize (501, 892); ed2->setSize (501, 892);
        auto* e1 = dynamic_cast<BeatVizEditor*> (ed1.get());
        auto* e2 = dynamic_cast<BeatVizEditor*> (ed2.get());
        e2->setViewerMode (true);
        e1->updateNow(); e2->updateNow();
        snap (*ed2, "viewer_waiting.png");

        for (int i = 0; i < 6; ++i)
        {
            proc.refreshLinkState();
            run (1.5, e1);
            { std::lock_guard<std::mutex> l (mtx); for (auto& f : queue) f(); queue.clear(); }
            e2->updateNow();
        }
        for (int i = 0; i < 6; ++i)       // drive both editors for a few seconds, draining the receiver's queue
        {
            run (0.25, e1);
            { std::lock_guard<std::mutex> l (mtx); for (auto& f : queue) f(); queue.clear(); }
            e2->updateNow();
        }
        snap (*ed1, "viewer_plugin_side.png");
        snap (*ed2, "viewer_app_side.png");
        std::printf ("viewer got title: %s, preset %d, bpm %.0f\n", viewerProc.apvts.state.getProperty ("title").toString().toRawUTF8(),
                     (int) viewerProc.getParam ("preset"), viewerProc.hostBpm.load());
    }

    // how fast is painting at big sizes?
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        for (auto sz : { std::pair<int,int> { 405, 721 }, { 720, 1280 }, { 1080, 1920 } })
        {
            ed->setSize (sz.first, sz.second);
            auto* e = dynamic_cast<BeatVizEditor*> (ed.get());
            e->updateNow();
            double total = 0;
            for (int i = 0; i < 4; ++i)
            {
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.f);
                total += juce::Time::getMillisecondCounterHiRes() - t0;
            }
            std::printf ("paint %dx%d: %.1f ms per frame\n", sz.first, sz.second, total / 4.0);
        }
    }
    return 0;
}
