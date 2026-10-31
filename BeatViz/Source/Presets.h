#pragma once
#include <juce_graphics/juce_graphics.h>
#include <array>

// One "track tab" in the visualiser. The plugin only hears the stereo mix, so each
// lane is a frequency band that gets its own note detection.
struct LaneDef
{
    const char* name;
    float loHz, hiHz;
    int voices;          // max simultaneous notes detected in this lane
    bool percussive;     // true = no pitch, just hits (hats etc.)
    juce::uint32 colour;
};

struct Preset
{
    const char* name;
    std::array<LaneDef, 4> lanes;
    juce::uint32 accent, bgTop, bgBottom;
    float glow;          // glow strength
    float shake;         // screen shake on low-end hits
    float vignette;      // 0..1
    float noteH;         // note height in px at 501px width
    float noteRadius;    // corner radius
    float defaultSens;   // detection sensitivity 0..1
    bool particles;      // floating dust
    std::array<int, 4> pitchLo;    // lowest MIDI note shown on each tab (fixed, never auto-moves)
    std::array<int, 4> pitchSpan;  // semitones shown on each tab
};

inline const std::array<Preset, 3>& getPresets()
{
    static const std::array<Preset, 3> p {{
        // ---- Ginseng: hot pink, close to the reference screenshot ----
        { "Ginseng",
          // Misogi / Ginseng style: dreamy digital melodies over distorted 808s and trap drums
          {{ { "pluck",  500.f, 3500.f, 2, false, 0xffff3fa4 },
             { "lead",  1200.f, 8000.f, 2, false, 0xffc77dff },
             { "bass",    30.f,  220.f, 1, false, 0xffff5c8a },
             { "chords", 180.f,  900.f, 3, false, 0xfff2f2f2 } }},
          0xffff3fa4, 0xff0b0a0d, 0xff050507,
          1.0f, 0.5f, 0.6f, 9.f, 2.5f, 0.55f, false,
          {{ 60, 60, 24, 48 }}, {{ 24, 24, 24, 24 }} },

        // ---- Ambient: cold ice colours, big soft notes, drifting dust ----
        { "Ambient",
          {{ { "pad",     160.f, 1200.f, 3, false, 0xff8fd8ff },
             { "texture", 1200.f, 4200.f, 2, false, 0xffb9a8ff },
             { "sub",      28.f,  160.f, 1, false, 0xff6fe3c1 },
             { "air",    4200.f, 12000.f, 2, false, 0xffffffff } }},
          0xff8fd8ff, 0xff070d12, 0xff03060a,
          1.3f, 0.f, 0.5f, 11.f, 5.5f, 0.35f, true,
          {{ 48, 60, 24, 72 }}, {{ 24, 24, 24, 24 }} },

        // ---- Opium / Darktrap: blood red, hard square notes, screen shake ----
        { "Opium / Darktrap",
          {{ { "808",     28.f,  200.f, 1, false, 0xffe0182d },
             { "stabs",  200.f, 1500.f, 3, false, 0xffff5a4d },
             { "lead",  1200.f, 5000.f, 2, false, 0xfff5f5f5 },
             { "hats",  6000.f, 16000.f, 1, true,  0xff9d9da8 } }},
          0xffe0182d, 0xff0d0506, 0xff050203,
          1.0f, 1.0f, 0.85f, 8.f, 0.8f, 0.55f, false,
          {{ 24, 48, 60, 48 }}, {{ 24, 24, 24, 24 }} },
    }};
    return p;
}
