#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

class BeatVizEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit BeatVizEditor (BeatVizProcessor&);
    ~BeatVizEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    void updateNow();     // called by the timer (public so tests can drive it)

private:
    struct GNote { int id, lane; double t0, t1; bool open; float midi; int vel; };
    struct Particle { float x, y, vx, vy, ph, sz; };

    void timerCallback() override { updateNow(); }
    void loadBackground (const juce::File&);
    void loadCentre (const juce::File&);
    void applyPresetDefaults();
    void showPanel (bool);
    float mapY (float midi, float yTop, float yBot) const;
    double nowInput() const;
    juce::String keyText() const;
    juce::String laneName (int i) const;
    bool laneVisible (int i) const;

    BeatVizProcessor& proc;

    std::vector<GNote> notes;
    std::vector<Particle> parts;
    juce::Random rng;
    int selLane = 0, presetIdx = 0;
    double nowIn = 0.0;
    float kick = 0.f, lowSmooth = 0.f, yLo = 48.f, yHi = 72.f, lastVel = 0.f;
    float levelSmooth = 0.f;

    juce::Image bgBlur, centreImg;
    std::array<juce::Rectangle<float>, 4> tabRects;
    juce::Rectangle<float> gearRect, panelRect;
    bool panelOpen = false;

    // settings panel
    juce::Label lTitle, lPreset, lLook, lSens, lGlow, lSync, lMode;
    std::array<juce::Label, 4> laneLbl;
    std::array<juce::TextEditor, 4> laneEd;
    std::array<juce::ToggleButton, 4> showBtn;
    std::array<juce::ComboBox, 4> chBox;
    juce::ComboBox modeBox;
    std::vector<juce::Component*> panelComps;
    juce::TextEditor titleEd;
    juce::ComboBox presetBox, lookBox;
    juce::Slider sensS, glowS, syncS;
    juce::TextButton bgBtn { "Background image" }, cenBtn { "Centre image" }, clrBtn { "Clear images" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> presetAtt, lookAtt, modeAtt;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>, 4> chAtt;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, 4> showAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sensAtt, glowAtt, syncAtt;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatVizEditor)
};
