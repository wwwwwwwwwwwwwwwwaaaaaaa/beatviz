#pragma once
#include <juce_graphics/juce_graphics.h>
#include <array>

constexpr int kLanes = 8;     // how many tabs BeatViz can have (the first four are shown by default)

// One "track tab" in the visualiser: a name and a colour. Which notes go to a tab is decided
// by the note colour number (MIDI channel) chosen for it in the Tabs page.
struct LaneDef
{
    const char* name;
    float loHz, hiHz;      // (unused in the MIDI version, kept so older presets still read the same)
    int voices;
    bool percussive;
    juce::uint32 colour;
};

struct Preset
{
    const char* name;
    std::array<LaneDef, kLanes> lanes;
    juce::uint32 accent, bgTop, bgBottom;
    float glow;          // glow strength
    float shake;         // screen shake on low-end hits
    float vignette;      // 0..1
    float noteH;         // note height in px at 501px width
    float noteRadius;    // corner radius
    float defaultSens;
    bool particles;      // floating dust
    std::array<int, kLanes> pitchLo;    // lowest MIDI note shown on each tab (fixed, never auto-moves)
    std::array<int, kLanes> pitchSpan;  // semitones shown on each tab
};

inline const std::array<Preset, 3>& getPresets()
{
    static const std::array<Preset, 3> p {{
        // ---- Ginseng: hot pink, close to the reference screenshot ----
        { "Ginseng",
          {{ { "pluck",  500.f, 3500.f, 2, false, 0xffff3fa4 },
             { "lead",  1200.f, 8000.f, 2, false, 0xffc77dff },
             { "bass",    30.f,  220.f, 1, false, 0xffff5c8a },
             { "chords", 180.f,  900.f, 3, false, 0xfff2f2f2 },
             { "tab 5",  500.f, 3500.f, 2, false, 0xffffa3d1 },
             { "tab 6",  500.f, 3500.f, 2, false, 0xff8be9fd },
             { "tab 7",  500.f, 3500.f, 2, false, 0xffffd166 },
             { "tab 8",  500.f, 3500.f, 2, false, 0xff9bf6a1 } }},
          0xffff3fa4, 0xff0b0a0d, 0xff050507,
          1.0f, 0.5f, 0.6f, 9.f, 2.5f, 0.55f, false,
          {{ 60, 60, 24, 48, 60, 60, 48, 60 }}, {{ 24, 24, 24, 24, 24, 24, 24, 24 }} },

        // ---- Ambient: cold ice colours, big soft notes, drifting dust ----
        { "Ambient",
          {{ { "pad",     160.f, 1200.f, 3, false, 0xff8fd8ff },
             { "texture", 1200.f, 4200.f, 2, false, 0xffb9a8ff },
             { "sub",      28.f,  160.f, 1, false, 0xff6fe3c1 },
             { "air",    4200.f, 12000.f, 2, false, 0xffffffff },
             { "tab 5",  500.f, 3500.f, 2, false, 0xffa3e4ff },
             { "tab 6",  500.f, 3500.f, 2, false, 0xffffc2e2 },
             { "tab 7",  500.f, 3500.f, 2, false, 0xfffff0a8 },
             { "tab 8",  500.f, 3500.f, 2, false, 0xffb8f5c0 } }},
          0xff8fd8ff, 0xff070d12, 0xff03060a,
          1.3f, 0.f, 0.5f, 11.f, 5.5f, 0.35f, true,
          {{ 48, 60, 24, 72, 60, 60, 48, 60 }}, {{ 24, 24, 24, 24, 24, 24, 24, 24 }} },

        // ---- Opium / Darktrap: blood red, hard square notes, screen shake ----
        { "Opium / Darktrap",
          {{ { "808",     28.f,  200.f, 1, false, 0xffe0182d },
             { "stabs",  200.f, 1500.f, 3, false, 0xffff5a4d },
             { "lead",  1200.f, 5000.f, 2, false, 0xfff5f5f5 },
             { "hats",  6000.f, 16000.f, 1, true,  0xff9d9da8 },
             { "tab 5",  500.f, 3500.f, 2, false, 0xffff8a8a },
             { "tab 6",  500.f, 3500.f, 2, false, 0xffb0b0ff },
             { "tab 7",  500.f, 3500.f, 2, false, 0xffffd166 },
             { "tab 8",  500.f, 3500.f, 2, false, 0xff9bf6a1 } }},
          0xffe0182d, 0xff0d0506, 0xff050203,
          1.0f, 1.0f, 0.85f, 8.f, 0.8f, 0.55f, false,
          {{ 24, 48, 60, 48, 60, 60, 48, 60 }}, {{ 24, 24, 24, 24, 24, 24, 24, 24 }} },
    }};
    return p;
}
