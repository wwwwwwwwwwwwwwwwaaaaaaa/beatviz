#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "Presets.h"
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

struct VizEvent
{
    int type = 0;      // 0 = note start, 1 = note end
    int lane = 0;
    int id = 0;
    double t = 0.0;    // position in beats (host quarter notes)
    float midi = 0.f;
    int vel = 0;
};

// Collects MIDI notes from the audio thread for the GUI: note events, a pulse "waveform"
// for the bottom strip, a kick trigger for the shake, and the detected key (from the notes played).
class Analyzer
{
public:
    Analyzer() : fifo (2048), netFifo (2048)
    {
        store.resize (2048);
        netStore.resize (2048);
        for (auto& v : waveId)  v.store (-1);
        for (auto& v : waveVal) v.store (0.f);
    }

    // ---- audio thread ----
    void reset()
    {
        fifo.reset();
        netFifo.reset();
        chroma.fill (0.0);
        notesSeen = 0;
        keyIndex.store (-1);
    }

    int newNoteId() { return ++nextId; }

    void noteOn (int lane, int id, double beat, double wallSec, int midi, int vel)
    {
        emit (0, lane, id, beat, (float) midi, vel);
        pulse (wallSec, (float) vel / 127.f);
        if (midi < 48) kickTrigger.store (std::max (kickTrigger.load(), (float) vel / 127.f));

        chroma[(size_t) (midi % 12)] += (double) vel / 127.0;
        if (++notesSeen >= 4) detectKey();
    }

    void noteEnd (int lane, int id, double t, int midi) { emit (1, lane, id, t, (float) midi, 0); }

    // ---- GUI thread ----
    int popEvents (VizEvent* dst, int maxN)
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (maxN, s1, n1, s2, n2);
        int c = 0;
        for (int i = 0; i < n1; ++i) dst[c++] = store[(size_t) (s1 + i)];
        for (int i = 0; i < n2; ++i) dst[c++] = store[(size_t) (s2 + i)];
        fifo.finishedRead (n1 + n2);
        return c;
    }

    // the network sender (BeatViz Viewer link) reads its own copy of every event
    int popNetEvents (VizEvent* dst, int maxN)
    {
        int s1, n1, s2, n2;
        netFifo.prepareToRead (maxN, s1, n1, s2, n2);
        int c = 0;
        for (int i = 0; i < n1; ++i) dst[c++] = netStore[(size_t) (s1 + i)];
        for (int i = 0; i < n2; ++i) dst[c++] = netStore[(size_t) (s2 + i)];
        netFifo.finishedRead (n1 + n2);
        return c;
    }

    float getWave (int64_t slot) const
    {
        if (slot < 0) return 0.f;
        const size_t i = (size_t) (slot % kWaveN);
        return waveId[i].load() == slot ? waveVal[i].load() : 0.f;
    }

    std::atomic<int> keyIndex { -1 };      // 0..11 major root, 12..23 minor root
    std::atomic<float> kickTrigger { 0.f };

private:
    static constexpr int kWaveN = 4096;

    void emit (int type, int lane, int id, double t, float midi, int vel)
    {
        int s1, n1, s2, n2;
        fifo.prepareToWrite (1, s1, n1, s2, n2);
        if (n1 > 0)
        {
            store[(size_t) s1] = { type, lane, id, t, midi, vel };
            fifo.finishedWrite (1);
        }
        int a1, b1, a2, b2;
        netFifo.prepareToWrite (1, a1, b1, a2, b2);
        if (b1 > 0)
        {
            netStore[(size_t) a1] = { type, lane, id, t, midi, vel };
            netFifo.finishedWrite (1);
        }
    }

    // a decaying burst of bars in the bottom strip for every note hit
    void pulse (double t, float amp)
    {
        const int64_t s0 = (int64_t) std::floor (t * 100.0);
        for (int i = 0; i < 45; ++i)
        {
            const int64_t k = s0 + i;
            const size_t idx = (size_t) (k % kWaveN);
            if (waveId[idx].load() != k) { waveId[idx].store (k); waveVal[idx].store (0.f); }
            const float jitter = 0.55f + 0.45f * (float) std::fmod (std::abs (std::sin ((double) k * 12.9898) * 43758.5453), 1.0);
            waveVal[idx].store (std::max (waveVal[idx].load(), amp * std::exp (-(float) i * 0.07f) * jitter));
        }
    }

    // Krumhansl-Schmuckler key finding on the notes that were played
    void detectKey()
    {
        static const double maj[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
        static const double mnr[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
        double tot = 0; for (double c : chroma) tot += c;
        if (tot < 1e-3) return;

        auto corr = [&] (int idx)
        {
            const double* prof = idx < 12 ? maj : mnr;
            const int root = idx % 12;
            double mc = tot / 12.0, mp = 0; for (int i = 0; i < 12; ++i) mp += prof[i]; mp /= 12.0;
            double num = 0, dc = 0, dp = 0;
            for (int pc = 0; pc < 12; ++pc)
            {
                const double a = chroma[(size_t) pc] - mc, b = prof[(pc - root + 12) % 12] - mp;
                num += a * b; dc += a * a; dp += b * b;
            }
            return num / (std::sqrt (dc * dp) + 1e-12);
        };

        int best = 0; double bc = -2;
        for (int i = 0; i < 24; ++i) { const double c = corr (i); if (c > bc) { bc = c; best = i; } }
        const int cur = keyIndex.load();
        if (cur < 0 || best == cur || bc > corr (cur) + 0.05) keyIndex.store (best);
    }

    juce::AbstractFifo fifo, netFifo;
    std::vector<VizEvent> store, netStore;
    std::array<std::atomic<int64_t>, kWaveN> waveId;
    std::array<std::atomic<float>, kWaveN> waveVal;
    std::array<double, 12> chroma {};
    int notesSeen = 0, nextId = 0;
};
