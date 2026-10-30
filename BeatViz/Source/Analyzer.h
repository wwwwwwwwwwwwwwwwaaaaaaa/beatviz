#pragma once
#include <juce_dsp/juce_dsp.h>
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
    double t = 0.0;    // seconds on the plugin's input timeline
    float midi = 0.f;
    int vel = 0;
};

class Analyzer
{
public:
    Analyzer() : stageA (12), stageB (13), fifo (2048)
    {
        store.resize (2048);
        for (auto& w : waveRing) w.store (0.f);
        for (auto& s : ls) { s.active.reserve (16); s.pending.reserve (16); }
        setPreset (0);
    }

    // ---- audio thread ----
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        const int hop = juce::jmax (128, (int) std::lround (sr * 0.0116));
        stageA.init (hop);
        stageB.init (hop);
        lpCoef = 1.f - std::exp (-juce::MathConstants<float>::twoPi * 140.f / (float) sr);
        reset();
    }

    void setPreset (int idx)
    {
        idx = juce::jlimit (0, (int) getPresets().size() - 1, idx);
        curPreset = &getPresets()[(size_t) idx];
        for (size_t i = 0; i < 4; ++i)
            laneOnB[i] = curPreset->lanes[i].loHz < 400.f;
        resetLanes();
    }

    // MIDI mode: turn audio note-detection off/on and push exact notes in
    void setDetect (bool on)
    {
        if (on == detect) return;
        detect = on;
        if (! on)
        {
            for (int li = 0; li < 4; ++li)
            {
                for (auto& a : ls[(size_t) li].active) emit (1, li, a.id, nowSec(), std::round (a.midiF), 0);
                ls[(size_t) li].active.clear();
                ls[(size_t) li].pending.clear();
            }
        }
        else resetLanes();
    }
    int newNoteId() { return ++nextId; }
    void injectEvent (int type, int lane, int id, double t, float midi, int vel) { emit (type, lane, id, t, midi, vel); }

    void setSensitivity (float s) { sens = juce::jlimit (0.f, 1.f, s); }
    void setSyncMs (float ms)     { syncSec = ms * 0.001; }

    void reset()
    {
        resetLanes();
        total = 0;
        curSlotLocal = 0;
        curPeak = 0.f;
        lp = 0.f;
        std::fill (chroma.begin(), chroma.end(), 0.0);
        for (auto& w : waveRing) w.store (0.f);
        curSlot.store (0);
        fifo.reset();
        keyIndex.store (-1);
    }

    void push (const float* x, int n)
    {
        float accAll = 0.f, accLow = 0.f;
        for (int i = 0; i < n; ++i)
        {
            const float s = x[i];
            ++total;
            lp += lpCoef * (s - lp);
            accAll += s * s;
            accLow += lp * lp;

            const int64_t slot = (int64_t) std::floor ((double) total * 100.0 / sr);
            if (slot != curSlotLocal)
            {
                waveRing[(size_t) (curSlotLocal % kWaveN)].store (curPeak);
                curSlotLocal = slot;
                curPeak = 0.f;
            }
            curPeak = std::max (curPeak, std::abs (s));

            stageA.ring[(size_t) stageA.wpos] = s;
            stageA.wpos = (stageA.wpos + 1) & (stageA.size - 1);
            stageB.ring[(size_t) stageB.wpos] = s;
            stageB.wpos = (stageB.wpos + 1) & (stageB.size - 1);

            if (++stageA.since >= stageA.hop) { stageA.since = 0; processStage (stageA, true); }
            if (++stageB.since >= stageB.hop) { stageB.since = 0; processStage (stageB, false); }
        }

        waveRing[(size_t) (curSlotLocal % kWaveN)].store (curPeak);
        curSlot.store (curSlotLocal);

        if (n > 0)
        {
            const float r  = std::sqrt (accAll / (float) n);
            const float rl = std::sqrt (accLow / (float) n) * 2.f;
            level.store (std::max (r,  level.load()    * 0.85f));
            lowLevel.store (std::max (rl, lowLevel.load() * 0.85f));
        }
    }

    double nowSec() const { return (double) total / sr; }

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

    float getWave (int64_t slot) const
    {
        const int64_t cs = curSlot.load();
        if (slot < 0 || slot > cs || slot < cs - (kWaveN - 16)) return 0.f;
        return waveRing[(size_t) (slot % kWaveN)].load();
    }

    std::atomic<int> keyIndex { -1 };       // 0..11 major root, 12..23 minor root
    std::atomic<float> level { 0.f }, lowLevel { 0.f };

private:
    static constexpr int kWaveN = 4096;

    struct Stage
    {
        explicit Stage (int ord) : order (ord), size (1 << ord), fft (ord) {}
        void init (int hopSamples)
        {
            hop = hopSamples;
            ring.assign ((size_t) size, 0.f);
            work.assign ((size_t) size * 2, 0.f);
            mag.assign ((size_t) size / 2 + 1, 0.f);
            window.resize ((size_t) size);
            for (int i = 0; i < size; ++i)
                window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (size - 1));
            wpos = since = hopIndex = 0;
        }
        int order, size, hop = 512;
        juce::dsp::FFT fft;
        std::vector<float> ring, work, mag, window;
        int wpos = 0, since = 0, hopIndex = 0;
    };

    struct Active  { int id; float midiF; int lastHop; double startT, lastT; };
    struct Pending { float midiF; int count; double firstT; int lastHop; float db; };
    struct LaneState
    {
        std::vector<Active> active;
        std::vector<Pending> pending;
        float refE = -90.f, refPk = -90.f;
        float eh[6] { -120.f, -120.f, -120.f, -120.f, -120.f, -120.f };
        double lastOnset = -10.0;
    };

    void resetLanes()
    {
        for (auto& s : ls)
        {
            s.active.clear(); s.pending.clear();
            s.refE = s.refPk = -90.f; for (auto& v : s.eh) v = -120.f; s.lastOnset = -10.0;
        }
    }

    void emit (int type, int lane, int id, double t, float midi, int vel)
    {
        int s1, n1, s2, n2;
        fifo.prepareToWrite (1, s1, n1, s2, n2);
        if (n1 > 0)
        {
            store[(size_t) s1] = { type, lane, id, t, midi, vel };
            fifo.finishedWrite (1);
        }
    }

    static int velOf (float db, float ref)
    {
        const float rel = db - ref;
        return juce::jlimit (22, 127, (int) std::lround (127.f * (1.f + rel / 45.f)));
    }

    void processStage (Stage& st, bool isA)
    {
        const int N = st.size;
        for (int i = 0; i < N; ++i)
            st.work[(size_t) i] = st.ring[(size_t) ((st.wpos + i) & (N - 1))] * st.window[(size_t) i];
        std::fill (st.work.begin() + N, st.work.end(), 0.f);
        st.fft.performFrequencyOnlyForwardTransform (st.work.data(), true);
        const float norm = 4.f / (float) N;
        for (int k = 0; k <= N / 2; ++k) st.mag[(size_t) k] = st.work[(size_t) k] * norm;
        ++st.hopIndex;

        const double tEnd = (double) total / sr;
        const double stamp = tEnd - (isA ? 0.2 : 0.33) * (double) N / sr + syncSec;
        for (int li = 0; li < 4; ++li)
            if (laneOnB[(size_t) li] == ! isA)
                processLane (st, li, stamp);

        if (isA) updateChroma (st);
    }

    void processLane (Stage& st, int li, double stamp)
    {
        if (! detect) return;
        const LaneDef& L = curPreset->lanes[(size_t) li];
        LaneState& S = ls[(size_t) li];
        const float binHz = (float) (sr / st.size);
        const int k0 = std::max (2, (int) std::ceil (L.loHz / binHz));
        const int k1 = std::min (st.size / 2 - 2, (int) std::floor (L.hiHz / binHz));
        if (k1 <= k0 + 1) return;

        float e2 = 0.f, maxMag = 0.f;
        for (int k = k0; k <= k1; ++k)
        {
            const float m = st.mag[(size_t) k];
            e2 += m * m;
            maxMag = std::max (maxMag, m);
        }
        const float dbE = 20.f * std::log10 (std::sqrt (e2) + 1e-9f);
        const float hopSec = (float) st.hop / (float) sr;
        S.refE = std::max (dbE, S.refE - 3.f * hopSec);

        const float range    = juce::jmap (sens, 10.f, 34.f);   // dB below the lane's running max that still counts
        const float riseThr  = juce::jmap (sens, 7.f, 2.5f);    // dB jump that counts as a new hit
        const bool loud = dbE > S.refE - range && dbE > -62.f;
        const int lagN = st.order == 12 ? 3 : 5;      // slower (bigger) window needs a longer look-back
        float lagMin = 1e9f;
        for (int i = 0; i < lagN; ++i) lagMin = std::min (lagMin, S.eh[i]);
        const float rise = dbE - lagMin;
        const bool onset = loud && rise > riseThr && (stamp - S.lastOnset) > 0.07;
        if (onset) S.lastOnset = stamp;
        for (int i = 5; i > 0; --i) S.eh[i] = S.eh[i - 1];
        S.eh[0] = dbE;

        if (L.percussive)
        {
            if (onset)
            {
                float num = 0.f, den = 0.f;
                for (int k = k0; k <= k1; ++k) { num += (float) k * st.mag[(size_t) k]; den += st.mag[(size_t) k]; }
                const float cen = (den > 0.f ? num / den : (float) k0) * binHz;
                const float pos = juce::jlimit (0.f, 1.f, std::log (cen / L.loHz) / std::log (L.hiHz / L.loHz));
                const float midi = std::round (48.f + pos * 24.f);
                const int id = ++nextId;
                const int vel = velOf (dbE, S.refE);
                emit (0, li, id, stamp, midi, vel);
                emit (1, li, id, stamp + 0.06, midi, vel);
            }
            return;
        }

        // ---- pitched: pick spectral peaks ----
        const float pkDb = 20.f * std::log10 (maxMag + 1e-9f);
        S.refPk = std::max (pkDb, S.refPk - 3.f * hopSec);
        const float thr = std::max (S.refPk - range, -68.f);

        struct Cand { int k; float mag; bool used; };
        Cand cand[24];
        int nc = 0;
        for (int k = k0; k <= k1; ++k)
        {
            const float m = st.mag[(size_t) k];
            if (m > st.mag[(size_t) k - 1] && m >= st.mag[(size_t) k + 1] && 20.f * std::log10 (m + 1e-9f) > thr
                && isTonal (st, k, m))
            {
                if (nc < 24) cand[nc++] = { k, m, false };
                else
                {
                    int mi = 0;
                    for (int i = 1; i < 24; ++i) if (cand[i].mag < cand[mi].mag) mi = i;
                    if (m > cand[mi].mag) cand[mi] = { k, m, false };
                }
            }
        }

        struct Sel { float f, midi, db; };
        Sel sel[4];
        int ns = 0;
        while (ns < L.voices)
        {
            int best = -1;
            for (int i = 0; i < nc; ++i)
                if (! cand[i].used && (best < 0 || cand[i].mag > cand[best].mag)) best = i;
            if (best < 0) break;
            cand[best].used = true;

            const int k = cand[best].k;
            const float a = std::log (st.mag[(size_t) k - 1] + 1e-9f);
            const float b = std::log (st.mag[(size_t) k]     + 1e-9f);
            const float c = std::log (st.mag[(size_t) k + 1] + 1e-9f);
            const float den = a - 2.f * b + c;
            const float delta = std::abs (den) > 1e-9f ? juce::jlimit (-0.5f, 0.5f, 0.5f * (a - c) / den) : 0.f;
            const float f = ((float) k + delta) * binHz;
            const float midi = 69.f + 12.f * std::log2 (f / 440.f);

            bool ok = true;
            for (int j = 0; j < ns && ok; ++j)
            {
                for (int h = 2; h <= 4; ++h)
                    if (std::abs (f / (sel[j].f * (float) h) - 1.f) < 0.03f) ok = false;   // harmonic of a stronger peak
                if (std::abs (midi - sel[j].midi) < 0.8f) ok = false;
            }
            if (ok) sel[ns++] = { f, midi, 20.f * std::log10 (cand[best].mag + 1e-9f) };
        }

        // ---- track notes over time ----
        const int hop = st.hopIndex;
        for (int j = 0; j < ns; ++j)
        {
            int ai = -1;
            float bd = 0.7f;
            for (int i = 0; i < (int) S.active.size(); ++i)
            {
                const float d = std::abs (S.active[(size_t) i].midiF - sel[j].midi);
                if (d < bd && S.active[(size_t) i].lastHop != hop) { bd = d; ai = i; }
            }

            if (ai >= 0)
            {
                auto& a = S.active[(size_t) ai];
                a.lastHop = hop;
                a.lastT = stamp;
                a.midiF = 0.6f * a.midiF + 0.4f * sel[j].midi;
                if (onset && stamp - a.startT > 0.09)      // same pitch struck again
                {
                    emit (1, li, a.id, stamp - 0.002, std::round (a.midiF), 0);
                    a.id = ++nextId;
                    a.startT = stamp;
                    emit (0, li, a.id, stamp, std::round (a.midiF), velOf (sel[j].db, S.refPk));
                }
                continue;
            }

            int pi = -1;
            for (int i = 0; i < (int) S.pending.size(); ++i)
                if (std::abs (S.pending[(size_t) i].midiF - sel[j].midi) < 0.7f && S.pending[(size_t) i].lastHop != hop) { pi = i; break; }

            if (pi >= 0)
            {
                auto& q = S.pending[(size_t) pi];
                ++q.count; q.lastHop = hop; q.midiF = sel[j].midi; q.db = std::max (q.db, sel[j].db);
            }
            else if (S.pending.size() < 16)
            {
                S.pending.push_back ({ sel[j].midi, 1, stamp, hop, sel[j].db });
                pi = (int) S.pending.size() - 1;
            }
            if (pi < 0) continue;

            const Pending q = S.pending[(size_t) pi];
            if ((onset || q.count >= 2) && S.active.size() < 8)
            {
                Active a { ++nextId, q.midiF, hop, onset ? stamp : q.firstT, stamp };
                S.active.push_back (a);
                emit (0, li, a.id, a.startT, std::round (a.midiF), velOf (q.db, S.refPk));
                S.pending.erase (S.pending.begin() + pi);
            }
        }

        for (int i = (int) S.active.size() - 1; i >= 0; --i)
            if (hop - S.active[(size_t) i].lastHop >= 3)
            {
                emit (1, li, S.active[(size_t) i].id, S.active[(size_t) i].lastT, std::round (S.active[(size_t) i].midiF), 0);
                S.active.erase (S.active.begin() + i);
            }
        for (int i = (int) S.pending.size() - 1; i >= 0; --i)
            if (hop - S.pending[(size_t) i].lastHop >= 2)
                S.pending.erase (S.pending.begin() + i);
    }

    // a real note sticks out of its surroundings; noise (hats, breath, reverb wash) doesn't
    static bool isTonal (const Stage& st, int k, float m)
    {
        const int lo = std::max (1, k - 10), hi = std::min (st.size / 2 - 1, k + 10);
        float sum = 0.f; int cnt = 0;
        for (int i = lo; i <= hi; ++i)
            if (std::abs (i - k) > 2) { sum += st.mag[(size_t) i]; ++cnt; }
        return cnt > 0 && m > 4.f * (sum / (float) cnt);
    }

    // ---- key detection (Krumhansl-Schmuckler on peak chroma) ----
    void updateChroma (Stage& st)
    {
        const float binHz = (float) (sr / st.size);
        const int k0 = std::max (2, (int) (70.f / binHz)), k1 = std::min (st.size / 2 - 2, (int) (1500.f / binHz));
        const double decay = std::exp (-(double) st.hop / sr / 12.0);
        for (auto& c : chroma) c *= decay;
        for (int k = k0; k <= k1; ++k)
        {
            const float m = st.mag[(size_t) k];
            if (m > 1e-3f && m > st.mag[(size_t) k - 1] && m >= st.mag[(size_t) k + 1])
            {
                const int pc = ((int) std::lround (12.0 * std::log2 ((double) (k * binHz) / 440.0) + 69.0) % 12 + 12) % 12;
                chroma[(size_t) pc] += m;
            }
        }
        if (st.hopIndex % 64 == 0) detectKey();
    }

    void detectKey()
    {
        static const double maj[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
        static const double min[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
        double tot = 0; for (double c : chroma) tot += c;
        if (tot < 1e-3) return;

        auto corr = [&] (int idx)
        {
            const double* prof = idx < 12 ? maj : min;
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

    Stage stageA, stageB;
    juce::AbstractFifo fifo;
    std::vector<VizEvent> store;
    std::array<std::atomic<float>, kWaveN> waveRing;
    std::atomic<int64_t> curSlot { 0 };
    std::array<LaneState, 4> ls;
    std::array<bool, 4> laneOnB { false, false, false, false };
    std::array<double, 12> chroma {};
    const Preset* curPreset = nullptr;

    bool detect = true;
    double sr = 44100.0;
    double syncSec = 0.0;
    float sens = 0.5f, lp = 0.f, lpCoef = 0.02f, curPeak = 0.f;
    int64_t total = 0, curSlotLocal = 0;
    int nextId = 0;
};
