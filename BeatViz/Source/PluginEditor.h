#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "TapShared.h"

class BeatVizEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit BeatVizEditor (BeatVizProcessor&);
    ~BeatVizEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    void updateNow();                 // called by the timer (public so tests can drive it)
    void openSettings (int page);     // 0 = Tabs, 1 = Notes, 2 = Look, 3 = Backdrop
    void pressAutoAssign() { autoAssign(); }   // (used by the tests)
    void closeSettings() { showPanel (false); }
    void setViewerMode (bool on) { viewerMode = on; uiAlpha = 0.f; if (corner != nullptr) corner->setVisible (false); }   // BeatViz Viewer app: display only
    void debugDump() const { for (auto& m : mem) if (m.lane == 1 || m.lane == 2) std::printf ("lane %d midi %.0f phase %.2f dur %.2f open %d lastLoop %d (loop %d, L %.2f)\n", m.lane, m.midi, m.phase, m.dur, (int) m.open, m.lastLoop, loopCounter, lastLoopLen); }
    void fitToNotes();
    void drawBackdrop (juce::Graphics&, float W, float H, juce::Colour base, float glowK, const Preset& P);
    juce::Image bgCache, vigCache;      // the soft backdrop is drawn small and stretched: same look, far cheaper at big sizes
    juce::String bgSig;
    int bgFrame = -100;
    float vigStrength = -1.f;
    void autoAssign();
    void refoldMemory (double newLen);
    void detectPeriod();
    struct Hist { int lane, midi; double beat; };
    std::vector<Hist> hist;
    double periodFound = 0.0, periodAdopted = 0.0;
    int periodVotes = 0, frameCount = 0;                // set every tab's note range to where its notes really are

private:
    // a note the plugin remembers: where in the loop it starts (phase), how long, which tab
    struct MemNote { int id, lane; float midi; double phase, dur, absStart; int vel; bool open; int lastLoop; };
    struct Particle { float x, y, vx, vy, ph, sz; };
    struct Orb { float x, y, vx, vy, r, ph; };

    void timerCallback() override { updateNow(); }
    void loadBackground (const juce::File&);
    void loadCentre (const juce::File&);
    void applyPresetDefaults();
    void showPanel (bool);
    void setPage (int);
    void attachNoteSliders();
    float mapY (float midi, float yTop, float yBot) const;
    float winLo = 48.f, winSpan = 24.f;       // pitch window used for drawing this frame
    double nowInput() const;
    juce::String keyText() const;
    juce::Colour baseColour() const;
    bool hasCustomColour() const;
    juce::String laneName (int i) const;
    bool laneVisible (int i) const;

    BeatVizProcessor& proc;

    std::vector<MemNote> mem;
    double loopLenBeats() const;
    double nowBeats() const;
    double lastLoopLen = 0.0, lastPhase = 0.0, nowBeat = 0.0, smoothBeat = 0.0, lastFrameWall = 0.0;
    bool smoothInit = false;
    int loopCounter = 0;
    std::vector<Particle> parts;
    juce::Random rng;
    int selLane = 0, presetIdx = 0, page = 0, attachedLane = -1;
    bool viewerMode = false;
    juce::String lastBgPath, lastCentrePath;
    double nowIn = 0.0;
    float kick = 0.f, lowSmooth = 0.f, levelSmooth = 0.f;

    std::array<juce::Image, 3> blurImgs;     // soft / medium / heavy blur of the background picture
    juce::Image centreImg;
    std::vector<Orb> orbs;
    TapShared tap;
    bool tapActive = false;
    std::array<juce::Rectangle<float>, kLanes> tabRects;
    juce::Rectangle<float> gearRect, panelRect;
    bool panelOpen = false;

    // ---- settings panel: three pages ----
    std::array<juce::TextButton, 4> pageBtn;
    std::vector<juce::Component*> pageComps[4];

    // page 0: Tabs
    juce::Label hintTabs, lColName, lColShow, lColCh, lSeen;
    juce::TextButton autoBtn { "Auto-assign tabs" };
    std::array<juce::Label, kLanes> laneLbl;
    std::array<juce::TextEditor, kLanes> laneEd;
    std::array<juce::ToggleButton, kLanes> showBtn;
    std::array<juce::ComboBox, kLanes> chBox;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>, kLanes> chAtt;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, kLanes> showAtt;

    // page 1: Notes
    juce::Label hintNotes, lEditing, lLo, lSpan, lUp, lSpread, lLoop, lLearned, lAhead, lTrail;
    juce::ComboBox editBox;
    juce::Slider aheadS, trailS;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> aheadAtt, trailAtt;
    juce::String editSig;
    juce::ComboBox loopBox;
    juce::TextButton fitBtn { "Fit to my notes" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> loopAtt;
    juce::Slider loS, spanS, upS, spreadS;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> loAtt, spanAtt, upAtt, spreadAtt;

    // page 2: Look
    juce::Label hintLook, lTitle, lPreset, lGlow, lDir, lView, lSize, lKey;
    juce::ComboBox keyBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAtt;
    juce::ComboBox sizeBox;
    std::unique_ptr<juce::ResizableCornerComponent> corner;
    float uiAlpha = 1.f;       // menu button / resize corner fade out when the mouse is away (clean recordings)
    juce::ComboBox viewBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> viewAtt;
    juce::ComboBox dirBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> dirAtt;
    juce::TextEditor titleEd;
    juce::ComboBox presetBox;
    juce::Slider glowS;
    // page 3: Backdrop
    juce::Label hintBg, lColour, lBlur, lDim, lBars, lWaveSrc;
    juce::TextButton bgColBtn { "Pick colour" }, bgColResetBtn { "Style colour" };
    juce::Slider blurS, dimS;
    juce::ToggleButton barsBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> blurAtt, dimAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> barsAtt;
    juce::TextButton bgBtn { "Background picture" }, cenBtn { "Centre picture" }, clrBtn { "Remove pictures" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> presetAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> glowAtt;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatVizEditor)
};
