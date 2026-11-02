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
    void openSettings (int page);     // 0 = Tabs, 1 = Notes, 2 = Look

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
    double lastLoopLen = 0.0, lastPhase = 0.0, nowBeat = 0.0;
    int loopCounter = 0;
    std::vector<Particle> parts;
    juce::Random rng;
    int selLane = 0, presetIdx = 0, page = 0, attachedLane = -1;
    double nowIn = 0.0;
    float kick = 0.f, lowSmooth = 0.f, levelSmooth = 0.f;

    std::array<juce::Image, 3> blurImgs;     // soft / medium / heavy blur of the background picture
    juce::Image centreImg;
    std::vector<Orb> orbs;
    TapShared tap;
    bool tapActive = false;
    std::array<juce::Rectangle<float>, 4> tabRects;
    juce::Rectangle<float> gearRect, panelRect;
    bool panelOpen = false;

    // ---- settings panel: three pages ----
    std::array<juce::TextButton, 4> pageBtn;
    std::vector<juce::Component*> pageComps[4];

    // page 0: Tabs
    juce::Label hintTabs, lColName, lColShow, lColCh;
    std::array<juce::Label, 4> laneLbl;
    std::array<juce::TextEditor, 4> laneEd;
    std::array<juce::ToggleButton, 4> showBtn;
    std::array<juce::ComboBox, 4> chBox;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>, 4> chAtt;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, 4> showAtt;

    // page 1: Notes
    juce::Label hintNotes, lEditing, lLo, lSpan, lUp, lSpread, lLoop, lLearned;
    juce::ComboBox loopBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> loopAtt;
    juce::Slider loS, spanS, upS, spreadS;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> loAtt, spanAtt, upAtt, spreadAtt;

    // page 2: Look
    juce::Label hintLook, lTitle, lPreset, lGlow, lDir;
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
