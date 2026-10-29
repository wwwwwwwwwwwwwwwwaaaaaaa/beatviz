// Headless test: feeds a synthetic 142 BPM beat through the plugin, prints detected notes,
// and renders a snapshot of the editor for each preset.
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <random>

static const char* noteName (int m)
{
    static const char* n[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    return n[((m % 12) + 12) % 12];
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 44100.0;
    const int block = 512;
    BeatVizProcessor proc;
    proc.setPlayConfigDetails (2, 2, sr, block);
    proc.prepareToPlay (sr, block);

    std::mt19937 rng (1);
    std::uniform_real_distribution<float> uni (-1.f, 1.f);
    const double beat = 60.0 / 142.0;
    const float twoPi = juce::MathConstants<float>::twoPi;
    auto freq = [] (int midi) { return 440.f * std::pow (2.f, (midi - 69) / 12.f); };
    const int arp[4] = { 76, 79, 83, 86 };             // E5 G5 B5 D6
    const int bassN[4] = { 40, 40, 43, 38 };           // E2 E2 G2 D2
    const int chordN[3] = { 52, 55, 59 };              // E3 G3 B3

    auto render = [&] (int presetIdx, double seconds, std::vector<VizEvent>* log)
    {
        auto* pp = proc.apvts.getParameter ("preset");
        pp->setValueNotifyingHost (pp->convertTo0to1 ((float) presetIdx));
        proc.prepareToPlay (sr, block);
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        int64_t pos = 0;
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        ed->setSize (501, 892);
        auto* edv = dynamic_cast<BeatVizEditor*> (ed.get());
        const int blocks = (int) (seconds * sr / block);
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < block; ++i, ++pos)
            {
                const double t = (double) pos / sr;
                const double eighth = beat / 2.0;
                const int e = (int) (t / eighth);
                const double te = t - e * eighth;
                float s = 0.f;
                // 808
                const int bi = (int) (t / beat); const double tb = t - bi * beat;
                s += 0.6f * std::sin (twoPi * freq (bassN[bi % 4]) * (float) tb) * std::exp (-(float) tb * 3.f);
                // pluck arp
                s += 0.25f * std::sin (twoPi * freq (arp[e % 4]) * (float) te) * std::exp (-(float) te * 18.f);
                // chords (2 beat swells)
                const double tc = std::fmod (t, beat * 4);
                for (int c = 0; c < 3; ++c) s += 0.12f * std::sin (twoPi * freq (chordN[c]) * (float) t) * (tc < beat * 3 ? 1.f : 0.f);
                // hats
                const double th = std::fmod (t, beat / 4);
                s += 0.15f * uni (rng) * std::exp (-(float) th * 60.f);
                buf.setSample (0, i, s); buf.setSample (1, i, s);
            }
            proc.processBlock (buf, midi);
            if (log) { VizEvent ev[128]; int n; while ((n = proc.analyzer.popEvents (ev, 128)) > 0) for (int i = 0; i < n; ++i) log->push_back (ev[i]); }
            else if (b % 6 == 0) edv->updateNow();
        }
        if (log) return juce::Image();
        edv->updateNow();
        return ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.f);
    };

    // 1) detection printout (preset 0)
    std::vector<VizEvent> log;
    render (0, 5.0, &log);
    std::printf ("Detected note starts (preset Ginseng), first 40:\n");
    int shown = 0;
    for (auto& e : log)
        if (e.type == 0 && (e.lane==2 || shown++ < 25) && e.t < 3.0)
            std::printf ("  t=%.3f lane=%d (%s) note=%s%d vel=%d\n", e.t, e.lane, getPresets()[0].lanes[(size_t) e.lane].name,
                         noteName ((int) e.midi), (int) e.midi / 12 - 1, e.vel);
    int perLane[4] = {};
    for (auto& e : log) if (e.type == 0) ++perLane[e.lane];
    std::printf ("starts per lane: %d %d %d %d\n", perLane[0], perLane[1], perLane[2], perLane[3]);

    // 2) snapshots
    for (int p = 0; p < 3; ++p)
    {
        auto img = render (p, 7.0, nullptr);
        juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile ("preview_" + juce::String (p) + ".png");
        out.deleteFile();
        juce::FileOutputStream fos (out);
        juce::PNGImageFormat().writeImageToStream (img, fos);
        std::printf ("wrote %s\n", out.getFullPathName().toRawUTF8());
    }
    return 0;
}
