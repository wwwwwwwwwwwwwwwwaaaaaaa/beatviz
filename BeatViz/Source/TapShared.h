#pragma once
#include <juce_core/juce_core.h>
#include <algorithm>
#include <vector>

// A tiny file in the temp folder that both plugins map into memory. The Tap (on the Master)
// writes the loudness of every 10 ms into it, BeatViz MIDI reads it to draw the waveform.
// Time is stamped as seconds since 1970, so both plugins agree on "when".
class TapShared
{
public:
    static constexpr int N = 4096;
    struct Slot { int64_t id; float val; float pad; };

    TapShared() { open(); }

    bool ok() const { return map != nullptr && map->getData() != nullptr; }

    void write (int64_t slot, float v)
    {
        if (! ok()) return;
        auto& e = at (slot);
        if (e.id != slot) { e.id = slot; e.val = 0.f; }
        e.val = std::max (e.val, v);
    }

    void setNewest (int64_t slot) { if (ok()) slots()[0].id = slot; }
    int64_t newest() const { return ok() ? slots()[0].id : -1; }

    float read (int64_t slot) const
    {
        if (! ok() || slot < 0) return 0.f;
        const auto& e = at (slot);
        return e.id == slot ? e.val : 0.f;
    }

    // true if the Tap has written something in the last half second
    bool active() const
    {
        const int64_t nowSlot = (int64_t) (juce::Time::currentTimeMillis() / 10);
        return ok() && newest() > 0 && nowSlot - newest() < 50;
    }

private:
    Slot* slots() const { return static_cast<Slot*> (map->getData()); }
    Slot& at (int64_t slot) const { return slots()[1 + (size_t) (slot % (N - 1))]; }

    void open()
    {
        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("beatviz_tap_v1.bin");
        const juce::int64 size = (juce::int64) (sizeof (Slot) * (size_t) N);
        if (! f.existsAsFile() || f.getSize() != size)
        {
            juce::FileOutputStream o (f);
            if (o.openedOk())
            {
                o.setPosition (0);
                o.truncate();
                std::vector<char> zeros ((size_t) size, 0);
                o.write (zeros.data(), zeros.size());
            }
        }
        map = std::make_unique<juce::MemoryMappedFile> (f, juce::MemoryMappedFile::readWrite, false);
    }

    std::unique_ptr<juce::MemoryMappedFile> map;
};
