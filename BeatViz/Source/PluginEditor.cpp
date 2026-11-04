#include "PluginEditor.h"

using namespace juce;

namespace
{
    constexpr float kRefW = 501.f, kRefH = 892.f;

    float textWidth (const Font& f, const String& s)
    {
        GlyphArrangement ga;
        ga.addLineOfText (f, s, 0.f, 0.f);
        return ga.getBoundingBox (0, -1, true).getWidth();
    }

    void glow (Graphics& g, Point<float> c, float r, Colour col, float a)
    {
        if (r <= 0.f || a <= 0.f) return;
        ColourGradient cg (col.withAlpha (jlimit (0.f, 1.f, a)), c.x, c.y, col.withAlpha (0.f), c.x + r, c.y, true);
        g.setGradientFill (cg);
        g.fillEllipse (c.x - r, c.y - r, r * 2.f, r * 2.f);
    }

    // cheap soft blur: shrink, then a few box-blur passes
    String noteNameOf (int midi)
    {
        static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return String (n[((midi % 12) + 12) % 12]) + String (midi / 12);       // FL Studio names MIDI note 60 'C5'
    }

    struct Picker : public ColourSelector, private ChangeListener
    {
        explicit Picker (Colour c) : ColourSelector (ColourSelector::showSliders | ColourSelector::showColourspace, 4, 4)
        {
            setCurrentColour (c, dontSendNotification);
            addChangeListener (this);
            setSize (260, 300);
        }
        ~Picker() override { removeChangeListener (this); }
        void changeListenerCallback (ChangeBroadcaster*) override { if (onPick) onPick (getCurrentColour()); }
        std::function<void (Colour)> onPick;
    };

    Image makeBlurred (const Image& src, int targetW, int radius)
    {
        const float ar = (float) src.getHeight() / (float) jmax (1, src.getWidth());
        Image img = src.rescaled (targetW, jmax (8, (int) (targetW * ar)), Graphics::highResamplingQuality)
                        .convertedToFormat (Image::ARGB);
        const int w = img.getWidth(), h = img.getHeight();
        std::vector<float> ch[3], tmp ((size_t) (w * h));
        for (auto& c : ch) c.resize ((size_t) (w * h));
        {
            Image::BitmapData bd (img, Image::BitmapData::readOnly);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    auto c = bd.getPixelColour (x, y);
                    ch[0][(size_t) (y * w + x)] = c.getFloatRed();
                    ch[1][(size_t) (y * w + x)] = c.getFloatGreen();
                    ch[2][(size_t) (y * w + x)] = c.getFloatBlue();
                }
        }
        auto boxPass = [&] (std::vector<float>& v, bool horiz)
        {
            const int len = horiz ? w : h, lines = horiz ? h : w;
            for (int l = 0; l < lines; ++l)
                for (int i = 0; i < len; ++i)
                {
                    float sum = 0.f; int cnt = 0;
                    for (int d = -radius; d <= radius; ++d)
                    {
                        const int j = i + d;
                        if (j < 0 || j >= len) continue;
                        sum += horiz ? v[(size_t) (l * w + j)] : v[(size_t) (j * w + l)];
                        ++cnt;
                    }
                    tmp[(size_t) (horiz ? l * w + i : i * w + l)] = sum / (float) cnt;
                }
            v = tmp;
        };
        for (auto& c : ch) for (int it = 0; it < 2; ++it) { boxPass (c, true); boxPass (c, false); }
        Image out (Image::ARGB, w, h, false);
        {
            Image::BitmapData bd (out, Image::BitmapData::writeOnly);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                    bd.setPixelColour (x, y, Colour::fromFloatRGBA (ch[0][(size_t) (y * w + x)], ch[1][(size_t) (y * w + x)], ch[2][(size_t) (y * w + x)], 1.f));
        }
        return out;
    }
}

BeatVizEditor::BeatVizEditor (BeatVizProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    presetIdx = (int) proc.getParam ("preset");

    setResizable (true, false);                          // we add our own corner so it can fade out
    setResizeLimits (240, 427, 2160, 3840);              // up to 4K vertical
    getConstrainer()->setFixedAspectRatio ((double) kRefW / kRefH);
    setSize (405, 721);
    corner = std::make_unique<ResizableCornerComponent> (this, getConstrainer());
    addAndMakeVisible (*corner);

    for (int i = 0; i < 50; ++i)
        parts.push_back ({ rng.nextFloat(), rng.nextFloat(), (rng.nextFloat() - 0.5f) * 0.01f,
                           -0.004f - rng.nextFloat() * 0.01f, rng.nextFloat() * 6.28f, 0.6f + rng.nextFloat() * 1.6f });

    // ---- little helpers for styling ----
    auto label = [this] (Label& l, const String& t, bool hint = false)
    {
        l.setText (t, dontSendNotification);
        l.setColour (Label::textColourId, Colours::white.withAlpha (hint ? 0.55f : 0.85f));
        l.setFont (FontOptions (hint ? 11.5f : 13.f));
        l.setMinimumHorizontalScale (1.f);
        l.setJustificationType (hint ? Justification::topLeft : Justification::centredLeft);
        addChildComponent (l);
    };
    auto combo = [this] (ComboBox& c)
    {
        c.setColour (ComboBox::backgroundColourId, Colour (0xff1a1a1f));
        c.setColour (ComboBox::textColourId, Colours::white);
        c.setColour (ComboBox::outlineColourId, Colours::white.withAlpha (0.18f));
        c.setColour (ComboBox::arrowColourId, Colours::white.withAlpha (0.6f));
        addChildComponent (c);
    };
    auto slider = [this] (Slider& sl)
    {
        sl.setSliderStyle (Slider::LinearHorizontal);
        sl.setTextBoxStyle (Slider::TextBoxRight, false, 70, 20);
        sl.setColour (Slider::thumbColourId, Colour (getPresets()[(size_t) presetIdx].accent));
        sl.setColour (Slider::trackColourId, Colours::white.withAlpha (0.35f));
        sl.setColour (Slider::backgroundColourId, Colours::white.withAlpha (0.1f));
        sl.setColour (Slider::textBoxTextColourId, Colours::white);
        sl.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        addChildComponent (sl);
    };
    auto textBox = [this] (TextEditor& t)
    {
        t.setColour (TextEditor::backgroundColourId, Colour (0xff1a1a1f));
        t.setColour (TextEditor::textColourId, Colours::white);
        t.setColour (TextEditor::outlineColourId, Colours::white.withAlpha (0.18f));
        t.setIndents (6, 4);
        addChildComponent (t);
    };

    // ---- page buttons ----
    const char* pageNames[4] = { "Tabs", "Notes", "Look", "Backdrop" };
    for (size_t i = 0; i < 4; ++i)
    {
        pageBtn[i].setButtonText (pageNames[i]);
        pageBtn[i].setClickingTogglesState (true);
        pageBtn[i].setRadioGroupId (4711);
        pageBtn[i].setColour (TextButton::buttonColourId, Colour (0xff1a1a1f));
        pageBtn[i].setColour (TextButton::buttonOnColourId, Colour (getPresets()[(size_t) presetIdx].accent).withAlpha (0.55f));
        pageBtn[i].setColour (TextButton::textColourOffId, Colours::white.withAlpha (0.7f));
        pageBtn[i].setColour (TextButton::textColourOnId, Colours::white);
        pageBtn[i].onClick = [this, i] { setPage ((int) i); };
        addChildComponent (pageBtn[i]);
    }
    pageBtn[0].setToggleState (true, dontSendNotification);

    // ---- page 0: Tabs ----
    label (lSeen, "", true);
    autoBtn.setColour (TextButton::buttonColourId, Colour (0xff1a1a1f));
    autoBtn.setColour (TextButton::textColourOffId, Colours::white);
    autoBtn.onClick = [this] { autoAssign(); };
    addChildComponent (autoBtn);
    label (hintTabs, "FL doesn't tell plugins your pattern names, so type your own below. "
                     "A tab shows the notes with the matching note colour number (the 1-16 grid at the top-left of the piano roll). Select notes first, then pick a number. "
                     "Untick \"show\" to hide a tab.", true);
    label (lColName, "Name"); label (lColShow, "Show"); label (lColCh, "Note colour #");
    StringArray chans { "Any" };
    for (int c = 1; c <= 16; ++c) chans.add (String (c));
    for (size_t i = 0; i < kLanes; ++i)
    {
        label (laneLbl[i], "Tab " + String ((int) i + 1));
        laneEd[i].setText (laneName ((int) i), dontSendNotification);
        textBox (laneEd[i]);
        laneEd[i].onTextChange = [this, i] { proc.apvts.state.setProperty ("laneName" + String ((int) i), laneEd[i].getText(), nullptr); };
        showBtn[i].setButtonText ("");
        addChildComponent (showBtn[i]);
        chBox[i].addItemList (chans, 1);
        combo (chBox[i]);
        chAtt[i]   = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "ch" + String ((int) i), chBox[i]);
        showAtt[i] = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "show" + String ((int) i), showBtn[i]);
    }
    pageComps[0] = { &hintTabs, &lColName, &lColShow, &lColCh, &lSeen, &autoBtn };
    for (size_t i = 0; i < kLanes; ++i) { pageComps[0].push_back (&laneLbl[i]); pageComps[0].push_back (&laneEd[i]); pageComps[0].push_back (&showBtn[i]); pageComps[0].push_back (&chBox[i]); }

    // ---- page 1: Notes ----
    label (hintNotes, "Pick the tab to edit below (or click a tab at the top). \"Fit to my notes\" sets every tab's range to where its notes really are. "
                      "BeatViz remembers your pattern and shows the next notes ahead of time.", true);
    label (lLoop, "Loop length"); label (lLearned, "", true);
    fitBtn.setColour (TextButton::buttonColourId, Colour (0xff1a1a1f));
    fitBtn.setColour (TextButton::textColourOffId, Colours::white);
    fitBtn.onClick = [this] { fitToNotes(); };
    addChildComponent (fitBtn);
    {
        StringArray bars { "Auto", "1 bar", "2 bars", "4 bars", "8 bars", "16 bars" };
        loopBox.addItemList (bars, 1);
        loopBox.setColour (ComboBox::backgroundColourId, Colour (0xff1a1a1f));
        loopBox.setColour (ComboBox::textColourId, Colours::white);
        loopBox.setColour (ComboBox::outlineColourId, Colours::white.withAlpha (0.18f));
        loopBox.setColour (ComboBox::arrowColourId, Colours::white.withAlpha (0.6f));
        addChildComponent (loopBox);
        loopAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "loopBars", loopBox);
    }
    label (lEditing, "Editing tab"); label (lLo, "Lowest note"); label (lSpan, "Height (semitones)");
    label (lUp, "Move up / down"); label (lSpread, "Spread out");
    slider (loS); slider (spanS); slider (upS); slider (spreadS);
    label (lAhead, "Preview ahead"); label (lTrail, "Trail length");
    slider (aheadS); slider (trailS);
    aheadAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "ahead", aheadS);
    trailAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "trail", trailS);
    aheadS.textFromValueFunction = [] (double v) { return v < 0.25 ? String ("off") : String (v, 1) + " beats"; };
    trailS.textFromValueFunction = [] (double v) { return String (v, 1) + " beats"; };
    aheadS.updateText(); trailS.updateText();
    editBox.setColour (ComboBox::backgroundColourId, Colour (0xff1a1a1f));
    editBox.setColour (ComboBox::textColourId, Colours::white);
    editBox.setColour (ComboBox::outlineColourId, Colours::white.withAlpha (0.18f));
    editBox.setColour (ComboBox::arrowColourId, Colours::white.withAlpha (0.6f));
    editBox.onChange = [this] { const int id = editBox.getSelectedId(); if (id > 0) selLane = id - 1; };
    addChildComponent (editBox);
    upAtt     = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "noteY", upS);
    spreadAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "noteSpread", spreadS);
    upS.textFromValueFunction     = [] (double v) { return String (roundToInt (-v * 100.0)) + " %"; };
    spreadS.textFromValueFunction = [] (double v) { return String (v, 1) + "x"; };
    upS.updateText(); spreadS.updateText();
    pageComps[1] = { &hintNotes, &lEditing, &lLo, &loS, &lSpan, &spanS, &lUp, &upS, &lSpread, &spreadS, &lLoop, &loopBox, &lLearned, &fitBtn, &editBox, &lAhead, &aheadS, &lTrail, &trailS };

    // ---- page 2: Look ----
    label (lTitle, "Title"); label (lPreset, "Style"); label (lGlow, "Glow"); label (lDir, "Notes scroll"); label (lView, "Notes shown"); label (lSize, "Window size"); label (lKey, "Key");
    {
        static const char* nm[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        StringArray keys { "Auto" };
        for (int m = 0; m < 2; ++m) for (int i = 0; i < 12; ++i) keys.add (String (nm[i]) + (m == 0 ? " major" : " minor"));
        keyBox.addItemList (keys, 1);
        combo (keyBox);
        keyAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "key", keyBox);
    }
    sizeBox.addItemList (StringArray { "540 x 960", "720 x 1280", "1080 x 1920", "1440 x 2560" }, 1);
    combo (sizeBox);
    sizeBox.setTextWhenNothingSelected ("pick a size...");
    sizeBox.onChange = [this]
    {
        static const int w[] = { 540, 720, 1080, 1440 }, h[] = { 960, 1280, 1920, 2560 };
        const int id = sizeBox.getSelectedId();
        if (id >= 1 && id <= 4) setSize (w[id - 1], h[id - 1]);
    };
    viewBox.addItemList (StringArray { "All tabs together", "Selected tab only" }, 1);
    combo (viewBox);
    viewAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "view", viewBox);
    dirBox.addItemList (StringArray { "Left to right", "Right to left" }, 1);
    combo (dirBox);
    dirAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "dir", dirBox);
    titleEd.setText (proc.apvts.state.getProperty ("title", "untitled").toString(), dontSendNotification);
    textBox (titleEd);
    titleEd.onTextChange = [this] { proc.apvts.state.setProperty ("title", titleEd.getText(), nullptr); };
    for (auto& pr : getPresets()) presetBox.addItem (pr.name, presetBox.getNumItems() + 1);
    combo (presetBox);
    slider (glowS);
    presetAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "preset", presetBox);
    glowAtt   = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "glow", glowS);
    glowS.textFromValueFunction = [] (double v) { return String (v, 1) + "x"; };
    glowS.updateText();
    for (auto* b : { &bgBtn, &cenBtn, &clrBtn })
    {
        b->setColour (TextButton::buttonColourId, Colour (0xff1a1a1f));
        b->setColour (TextButton::textColourOffId, Colours::white);
        addChildComponent (*b);
    }
    label (hintLook, "All tabs together draws every visible tab at once, each in its own colour, on one shared pitch scale. Changing the style resets tab names and note positions to that style's defaults.", true);
    pageComps[2] = { &lTitle, &titleEd, &lPreset, &presetBox, &lGlow, &glowS, &lDir, &dirBox, &lView, &viewBox, &lSize, &sizeBox, &lKey, &keyBox, &hintLook };

    // ---- page 3: Backdrop ----
    label (lColour, "Colour"); label (lBlur, "Blur"); label (lDim, "Darkness"); label (lBars, "Cinema bars"); label (lWaveSrc, "Waveform");
    label (hintBg, "Pictures are saved inside your FL project. The waveform at the bottom follows your Master channel when BeatViz Tap is on it.", true);
    for (auto* b : { &bgColBtn, &bgColResetBtn })
    {
        b->setColour (TextButton::buttonColourId, Colour (0xff1a1a1f));
        b->setColour (TextButton::textColourOffId, Colours::white);
        addChildComponent (*b);
    }
    slider (blurS); slider (dimS);
    blurAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "blur", blurS);
    dimAtt  = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "bgDim", dimS);
    blurS.textFromValueFunction = [] (double v) { return v < 0.34 ? String ("soft") : v < 0.67 ? String ("medium") : String ("heavy"); };
    dimS.textFromValueFunction  = [] (double v) { return String (roundToInt (v * 100.0)) + " %"; };
    blurS.updateText(); dimS.updateText();
    addChildComponent (barsBtn);
    barsAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "bars", barsBtn);
    pageComps[3] = { &lColour, &bgColBtn, &bgColResetBtn, &lBlur, &blurS, &lDim, &dimS, &lBars, &barsBtn, &lWaveSrc, &bgBtn, &cenBtn, &clrBtn, &hintBg };

    bgColBtn.onClick = [this]
    {
        auto picker = std::make_unique<Picker> (baseColour());
        SafePointer<BeatVizEditor> safe (this);
        picker->onPick = [safe] (Colour c)
        {
            if (safe != nullptr) safe->proc.apvts.state.setProperty ("bgColour", c.toString(), nullptr);
        };
        CallOutBox::launchAsynchronously (std::move (picker), getLocalArea (&bgColBtn, bgColBtn.getLocalBounds()), this);
    };
    bgColResetBtn.onClick = [this] { proc.apvts.state.removeProperty ("bgColour", nullptr); };

    for (int i = 0; i < 14; ++i)
        orbs.push_back ({ rng.nextFloat(), rng.nextFloat(), (rng.nextFloat() - 0.5f) * 0.0006f, (rng.nextFloat() - 0.5f) * 0.0005f,
                          0.06f + rng.nextFloat() * 0.10f, rng.nextFloat() * 6.28f });

    auto pick = [this] (bool background)
    {
        chooser = std::make_unique<FileChooser> ("Pick a picture", File(), "*.png;*.jpg;*.jpeg");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                              [this, background] (const FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (f.existsAsFile()) { if (background) loadBackground (f); else loadCentre (f); }
                              });
    };
    bgBtn.onClick  = [pick] { pick (true); };
    cenBtn.onClick = [pick] { pick (false); };
    clrBtn.onClick = [this]
    {
        proc.apvts.state.removeProperty ("bgPath", nullptr);
        proc.apvts.state.removeProperty ("centrePath", nullptr);
        for (auto& im : blurImgs) im = {};
        centreImg = {};
    };

    if (File f (proc.apvts.state.getProperty ("bgPath").toString()); f.existsAsFile()) loadBackground (f);
    if (File f (proc.apvts.state.getProperty ("centrePath").toString()); f.existsAsFile()) loadCentre (f);

    attachNoteSliders();
    lastBgPath = proc.apvts.state.getProperty ("bgPath").toString();
    lastCentrePath = proc.apvts.state.getProperty ("centrePath").toString();
    startTimerHz (60);
}

BeatVizEditor::~BeatVizEditor() { stopTimer(); }

void BeatVizEditor::loadBackground (const File& f)
{
    auto img = ImageFileFormat::loadFrom (f);
    if (img.isNull()) return;
    const int radii[3] = { 2, 5, 9 };
    for (size_t i = 0; i < 3; ++i) blurImgs[i] = makeBlurred (img, 128, radii[i]);
    proc.apvts.state.setProperty ("bgPath", f.getFullPathName(), nullptr);
}

void BeatVizEditor::loadCentre (const File& f)
{
    auto img = ImageFileFormat::loadFrom (f);
    if (img.isNull()) return;
    const int m = jmax (img.getWidth(), img.getHeight());
    centreImg = m > 384 ? img.rescaled (img.getWidth() * 384 / m, img.getHeight() * 384 / m, Graphics::highResamplingQuality) : img;
    proc.apvts.state.setProperty ("centrePath", f.getFullPathName(), nullptr);
}

void BeatVizEditor::applyPresetDefaults()
{
    const auto& P = getPresets()[(size_t) presetIdx];
    for (int i = 0; i < kLanes; ++i)
    {
        if (auto* lo = proc.apvts.getParameter ("lo" + String (i)))
            lo->setValueNotifyingHost (lo->convertTo0to1 ((float) P.pitchLo[(size_t) i]));
        if (auto* sp = proc.apvts.getParameter ("span" + String (i)))
            sp->setValueNotifyingHost (sp->convertTo0to1 ((float) P.pitchSpan[(size_t) i]));
    }
    for (auto* sl : { &loS, &spanS, &upS, &spreadS, &glowS })
        sl->setColour (Slider::thumbColourId, Colour (P.accent));
    for (auto& b : pageBtn)
        b.setColour (TextButton::buttonOnColourId, Colour (P.accent).withAlpha (0.55f));
}

void BeatVizEditor::attachNoteSliders()
{
    loAtt.reset(); spanAtt.reset();
    loAtt   = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "lo" + String (selLane), loS);
    spanAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "span" + String (selLane), spanS);
    loS.textFromValueFunction   = [] (double v) { return noteNameOf ((int) v); };
    spanS.textFromValueFunction = [] (double v) { return String ((int) v) + " (" + String (v / 12.0, 1) + " oct)"; };
    loS.updateText(); spanS.updateText();
    attachedLane = selLane;
}

void BeatVizEditor::setPage (int p)
{
    page = jlimit (0, 3, p);
    for (int i = 0; i < 4; ++i)
        for (auto* c : pageComps[i])
            c->setVisible (panelOpen && i == page);
    for (size_t i = 0; i < 4; ++i)
    {
        pageBtn[i].setVisible (panelOpen);
        pageBtn[i].setToggleState ((int) i == page, dontSendNotification);
    }
    repaint();
}

void BeatVizEditor::showPanel (bool shouldShow)
{
    panelOpen = shouldShow;
    setPage (page);
}

void BeatVizEditor::openSettings (int p)
{
    page = p;
    showPanel (true);
}

void BeatVizEditor::resized()
{
    const float W = (float) getWidth(), H = (float) getHeight(), s = W / kRefW;
    panelRect = { 0.04f * W, 0.215f * H, 0.92f * W, 0.73f * H };
    gearRect = { W - 40.f * s, H - 44.f * s, 28.f * s, 28.f * s };
    if (corner != nullptr) corner->setBounds (getWidth() - 18, getHeight() - 18, 18, 18);

    auto r = panelRect.reduced (12.f * s).toNearestInt();
    const int rh = r.getHeight() / 14, lw = (int) (r.getWidth() * 0.28f);

    // page buttons
    {
        auto a = r.removeFromTop (rh);
        const int bw = a.getWidth() / 4;
        for (size_t i = 0; i < 4; ++i) pageBtn[i].setBounds (a.removeFromLeft (bw).reduced (2, 2));
        r.removeFromTop (rh / 3);
    }

    auto labelRow = [&] (Label& l, Component& c)
    {
        auto a = r.removeFromTop (rh).reduced (0, 3);
        l.setBounds (a.removeFromLeft (lw));
        c.setBounds (a);
    };

    // page 0: tabs
    {
        auto copy = r;
        hintTabs.setBounds (copy.removeFromTop (rh * 2));
        {
            auto x = copy.removeFromTop (rh).reduced (0, 2);
            autoBtn.setBounds (x.removeFromRight ((int) (x.getWidth() * 0.34f)));
            lSeen.setBounds (x);
        }
        auto split = [&] (Rectangle<int> row, Rectangle<int>& name, Rectangle<int>& show, Rectangle<int>& ch)
        {
            row.removeFromLeft (lw);
            ch = row.removeFromRight ((int) (row.getWidth() * 0.30f));
            show = row.removeFromRight ((int) (row.getWidth() * 0.22f));
            name = row.reduced (0, 0);
        };
        Rectangle<int> n, sh, c;
        auto hdr = copy.removeFromTop (rh * 3 / 5);
        split (hdr, n, sh, c);
        lColName.setBounds (n); lColShow.setBounds (sh.withTrimmedLeft (6)); lColCh.setBounds (c);
        for (size_t i = 0; i < kLanes; ++i)
        {
            auto row = copy.removeFromTop ((int) (rh * 0.8f)).reduced (0, 2);
            laneLbl[i].setBounds (row.removeFromLeft (lw));
            split (row.withX (row.getX() - lw).withWidth (row.getWidth() + lw), n, sh, c);
            laneEd[i].setBounds (n);
            showBtn[i].setBounds (sh.withSizeKeepingCentre (22, 22));
            chBox[i].setBounds (c);
        }
    }

    // page 1: notes
    {
        auto copy = r;
        hintNotes.setBounds (copy.removeFromTop (rh * 2));
        {
            auto x = copy.removeFromTop (rh).reduced (0, 3);
            lEditing.setBounds (x.removeFromLeft (lw));
            fitBtn.setBounds (x.removeFromRight ((int) (x.getWidth() * 0.44f)).withTrimmedLeft (4));
            editBox.setBounds (x);
        }
        auto row = [&] (Label& l, Component& c)
        {
            auto a = copy.removeFromTop (rh).reduced (0, 3);
            l.setBounds (a.removeFromLeft (lw));
            c.setBounds (a);
        };
        row (lLo, loS); row (lSpan, spanS); row (lUp, upS); row (lSpread, spreadS);
        row (lAhead, aheadS); row (lTrail, trailS); row (lLoop, loopBox);
        lLearned.setBounds (copy.removeFromTop (rh + rh / 2));
    }

    // page 2: look
    {
        auto copy = r;
        auto row = [&] (Label& l, Component& c)
        {
            auto x = copy.removeFromTop (rh).reduced (0, 3);
            l.setBounds (x.removeFromLeft (lw));
            c.setBounds (x);
        };
        row (lTitle, titleEd); row (lPreset, presetBox); row (lGlow, glowS); row (lDir, dirBox); row (lView, viewBox); row (lSize, sizeBox); row (lKey, keyBox);
        copy.removeFromTop (rh / 2);
        hintLook.setBounds (copy.removeFromTop (rh * 2));
    }

    // page 3: backdrop
    {
        auto copy = r;
        {
            auto x = copy.removeFromTop (rh).reduced (0, 3);
            lColour.setBounds (x.removeFromLeft (lw));
            bgColBtn.setBounds (x.removeFromLeft (x.getWidth() / 2).reduced (0, 0).withTrimmedRight (3));
            bgColResetBtn.setBounds (x.withTrimmedLeft (3));
        }
        auto row = [&] (Label& l, Component& c)
        {
            auto x = copy.removeFromTop (rh).reduced (0, 3);
            l.setBounds (x.removeFromLeft (lw));
            c.setBounds (x);
        };
        row (lBlur, blurS); row (lDim, dimS);
        {
            auto x = copy.removeFromTop (rh).reduced (0, 3);
            lBars.setBounds (x.removeFromLeft (lw));
            barsBtn.setBounds (x.removeFromLeft (30));
        }
        lWaveSrc.setBounds (copy.removeFromTop (rh).reduced (0, 3));
        copy.removeFromTop (rh / 3);
        auto a = copy.removeFromTop (rh).reduced (0, 2);
        const int bw = a.getWidth() / 3;
        bgBtn.setBounds (a.removeFromLeft (bw).reduced (2, 0));
        cenBtn.setBounds (a.removeFromLeft (bw).reduced (2, 0));
        clrBtn.setBounds (a.reduced (2, 0));
        hintBg.setBounds (copy.removeFromTop (rh * 2));
    }
}

void BeatVizEditor::mouseDown (const MouseEvent& e)
{
    if (viewerMode) return;
    const auto pt = e.position;
    if (uiAlpha > 0.3f && gearRect.expanded (6.f).contains (pt)) { showPanel (! panelOpen); return; }
    if (panelOpen && panelRect.contains (pt)) return;
    for (size_t i = 0; i < kLanes; ++i)
        if (! tabRects[i].isEmpty() && tabRects[i].expanded (3.f).contains (pt)) { selLane = (int) i; return; }
}

void BeatVizEditor::refoldMemory (double newLen)
{
    // loop length changed: keep what we learned, just recompute where each note sits in the new loop
    for (auto& m : mem)
        m.phase = std::fmod (std::fmod (m.absStart, newLen) + newLen, newLen);
    lastLoopLen = newLen;
}

void BeatVizEditor::detectPeriod()
{
    // song mode: the song position keeps counting, so find the loop by noticing the notes repeat.
    // A loop length only counts if EVERY tab's notes repeat in it, and it can't be shorter than the longest note.
    if (hist.size() < 12) return;
    const double maxB = hist.back().beat, minB = hist.front().beat;
    double longest = 0.0;
    for (auto& m : mem) longest = jmax (longest, m.dur);
    static const double cands[] = { 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64 };
    double found = 0.0;
    for (double P : cands)
    {
        if (P < longest - 0.01) continue;
        if (maxB - minB < 2.0 * P - 0.5) continue;
        int allTotal = 0;
        bool ok = true;
        for (int lane = 0; lane < kLanes && ok; ++lane)
        {
            int total = 0, matched = 0;
            for (int i = (int) hist.size() - 1; i >= 0 && hist[(size_t) i].beat > maxB - P; --i)
            {
                if (hist[(size_t) i].lane != lane) continue;
                ++total;
                for (auto& o : hist)
                    if (o.lane == lane && o.midi == hist[(size_t) i].midi && std::abs (o.beat - (hist[(size_t) i].beat - P)) < 0.15)
                    { ++matched; break; }
            }
            allTotal += total;
            if (total > 0 && matched < (int) std::ceil (0.85 * total)) ok = false;
        }
        if (ok && allTotal >= 4) { found = P; break; }
    }
    if (found > 0.0 && std::abs (found - periodFound) < 1e-6) ++periodVotes; else { periodFound = found; periodVotes = found > 0.0 ? 1 : 0; }
    if (periodVotes >= 3 && std::abs (periodFound - periodAdopted) > 1e-6) periodAdopted = periodFound;
}

void BeatVizEditor::autoAssign()
{
    // give the tabs, in order, the note colours that have actually sent notes
    std::vector<int> colours;
    for (int c = 0; c < 16; ++c) if (proc.seenCount[(size_t) c].load() > 0) colours.push_back (c + 1);
    if (colours.empty()) return;
    for (int i = 0; i < kLanes; ++i)
    {
        const bool used = i < (int) colours.size();
        if (auto* ps = proc.apvts.getParameter ("show" + String (i))) ps->setValueNotifyingHost (used ? 1.f : 0.f);
        if (used)
            if (auto* pc = proc.apvts.getParameter ("ch" + String (i))) pc->setValueNotifyingHost (pc->convertTo0to1 ((float) colours[(size_t) i]));
    }
    selLane = 0;
}

void BeatVizEditor::fitToNotes()
{
    for (int i = 0; i < kLanes; ++i)
    {
        float lo = 1000.f, hi = -1000.f;
        for (auto& m : mem) if (m.lane == i) { lo = jmin (lo, m.midi); hi = jmax (hi, m.midi); }
        if (hi < lo) continue;
        lo = jmax (0.f, std::floor (lo) - 1.f);
        hi = std::ceil (hi) + 1.f;
        const float span = jlimit (6.f, 60.f, jmax (12.f, hi - lo));
        if (auto* pl = proc.apvts.getParameter ("lo" + String (i)))   pl->setValueNotifyingHost (pl->convertTo0to1 (lo));
        if (auto* ps = proc.apvts.getParameter ("span" + String (i))) ps->setValueNotifyingHost (ps->convertTo0to1 (span));
    }
}

double BeatVizEditor::loopLenBeats() const
{
    const int choice = (int) proc.getParam ("loopBars");
    const double bar = (double) proc.beatsPerBar.load();
    static const int bars[] = { 0, 1, 2, 4, 8, 16 };
    if (choice > 0) return bars[choice] * bar;
    if (periodAdopted > 0.0) return periodAdopted;               // found by noticing the notes repeat
    const double a = proc.loopAuto.load();
    return a > 0.0 ? a : 4.0 * bar;
}

double BeatVizEditor::nowBeats() const
{
    const double wall = Time::getMillisecondCounterHiRes() * 0.001;
    double bpm = proc.hostBpm.load();
    if (bpm <= 0.0) bpm = 120.0;
    const double dt = wall - proc.hostWall.load();
    const bool run = proc.hostPlaying.load() && dt >= 0.0 && dt < 1.0;     // freeze if FL stops calling us
    return proc.hostPpq.load() + (run ? dt * bpm / 60.0 : 0.0);
}

double BeatVizEditor::nowInput() const
{
    return Time::getMillisecondCounterHiRes() * 0.001;      // wall clock; the processor stamps notes the same way
}

bool BeatVizEditor::hasCustomColour() const
{
    return proc.apvts.state.getProperty ("bgColour").toString().isNotEmpty();
}

Colour BeatVizEditor::baseColour() const
{
    if (hasCustomColour()) return Colour::fromString (proc.apvts.state.getProperty ("bgColour").toString());
    return Colour (getPresets()[(size_t) presetIdx].accent);
}

String BeatVizEditor::laneName (int i) const
{
    const String v = proc.apvts.state.getProperty ("laneName" + String (i)).toString();
    return v.isNotEmpty() ? v : String (getPresets()[(size_t) presetIdx].lanes[(size_t) i].name);
}

bool BeatVizEditor::laneVisible (int i) const
{
    static const char* ids[kLanes] = { "show0", "show1", "show2", "show3", "show4", "show5", "show6", "show7" };
    return proc.getParam (ids[jlimit (0, kLanes - 1, i)]) > 0.5f;
}

String BeatVizEditor::keyText() const
{
    const int forced = (int) proc.getParam ("key");               // 0 = Auto
    const int k = forced > 0 ? forced - 1 : proc.analyzer.keyIndex.load();
    if (k < 0) return {};
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return String (names[k % 12]) + (k >= 12 ? " MIN" : " MAJ");
}

void BeatVizEditor::updateNow()
{
    // preset switched?
    const int pi = (int) proc.getParam ("preset");
    if (pi != presetIdx)
    {
        presetIdx = pi;
        mem.clear();
        selLane = 0;
        if (! viewerMode)
        {
        for (size_t i = 0; i < kLanes; ++i)
        {
            proc.apvts.state.removeProperty ("laneName" + String ((int) i), nullptr);
            laneEd[i].setText (laneName ((int) i), dontSendNotification);
        }
        applyPresetDefaults();
        }
    }

    // follow the tab selection and the pictures chosen in the plugin (the Viewer app mirrors the plugin's settings)
    if (viewerMode) selLane = jlimit (0, kLanes - 1, (int) proc.apvts.state.getProperty ("selLane", 0));
    else if ((int) proc.apvts.state.getProperty ("selLane", 0) != selLane) proc.apvts.state.setProperty ("selLane", selLane, nullptr);
    {
        const String bp = proc.apvts.state.getProperty ("bgPath").toString(), cp = proc.apvts.state.getProperty ("centrePath").toString();
        if (bp != lastBgPath)
        {
            lastBgPath = bp;
            if (File f (bp); f.existsAsFile()) loadBackground (f); else for (auto& im : blurImgs) im = {};
        }
        if (cp != lastCentrePath)
        {
            lastCentrePath = cp;
            if (File f (cp); f.existsAsFile()) loadCentre (f); else centreImg = {};
        }
    }

    // where are we in the loop?
    const double L = loopLenBeats();
    if (std::abs (L - lastLoopLen) > 1e-6) refoldMemory (L);
    nowIn = nowInput();
    {
        // FL hands us the song position in bursts; follow it smoothly instead of jumping with every block
        const double target = nowBeats();
        double bpm = proc.hostBpm.load(); if (bpm <= 0.0) bpm = 120.0;
        const double dtF = lastFrameWall > 0.0 ? jlimit (0.0, 0.2, nowIn - lastFrameWall) : 0.0;
        lastFrameWall = nowIn;
        if (! smoothInit || ! proc.hostPlaying.load() || std::abs (target - smoothBeat) > 2.0) { smoothBeat = target; smoothInit = true; }
        else { smoothBeat += dtF * bpm / 60.0; smoothBeat += (target - smoothBeat) * 0.12; }
        nowBeat = smoothBeat;
    }
    const double phaseNow = std::fmod (std::fmod (nowBeat, L) + L, L);
    if (phaseNow < lastPhase - L * 0.5) ++loopCounter;                  // wrapped around: a new pass
    lastPhase = phaseNow;

    auto phaseOf = [L] (double beat) { return std::fmod (std::fmod (beat, L) + L, L); };

    VizEvent ev[128];
    int n;
    while ((n = proc.analyzer.popEvents (ev, 128)) > 0)
        for (int i = 0; i < n; ++i)
        {
            const auto& e = ev[i];
            if (e.type == 0)
            {
                hist.push_back ({ e.lane, (int) std::lround (e.midi), e.t });
                const double ph = phaseOf (e.t);
                const int midi = (int) std::lround (e.midi);
                MemNote* hit = nullptr;
                double best = 0.18;                                     // same note, within ~75 ms: it's the same one
                for (auto& m : mem)
                {
                    double d = std::abs (m.phase - ph);
                    d = jmin (d, L - d);
                    if (m.lane == e.lane && (int) std::lround (m.midi) == midi && d < best) { best = d; hit = &m; }
                }
                if (hit == nullptr) mem.push_back ({ e.id, e.lane, e.midi, ph, 0.25, e.t, e.vel, true, loopCounter });
                else { hit->id = e.id; hit->phase = ph; hit->absStart = e.t; hit->vel = e.vel; hit->open = true; hit->lastLoop = loopCounter; }   // keeps its remembered length
            }
            else
                for (auto& m : mem)
                    if (m.id == e.id && m.open)
                    {
                        double d = e.t - m.absStart;
                        if (d < 0.0) d += L;                            // the note crossed the loop point (end is 'earlier' than start)
                        m.dur = jlimit (0.05, L, d);
                        m.open = false;
                        break;
                    }
        }
    while (! hist.empty() && hist.front().beat < (hist.empty() ? 0.0 : hist.back().beat) - 140.0) hist.erase (hist.begin());
    if (hist.size() > 2500) hist.erase (hist.begin(), hist.begin() + 500);
    if (++frameCount % 30 == 0 && (int) proc.getParam ("loopBars") == 0) detectPeriod();

    // never leave a note hanging open (lost note-off, transport stopped)
    for (auto& m : mem)
        if (m.open && (nowBeat - m.absStart > jmax (L, 8.0) || ! proc.hostPlaying.load()))
        { m.dur = jlimit (0.05, L, jmax (0.05, nowBeat - m.absStart)); m.open = false; }

    // forget notes that were deleted from the pattern (not heard for three passes)
    mem.erase (std::remove_if (mem.begin(), mem.end(), [this] (const MemNote& m) { return ! m.open && loopCounter - m.lastLoop >= 3; }),
               mem.end());
    if (mem.size() > 3000) mem.clear();

    if (! laneVisible (selLane))
        for (int i = 0; i < kLanes; ++i) if (laneVisible (i)) { selLane = i; break; }

    // the "editing tab" list on the Notes page
    {
        String sig;
        for (int i = 0; i < kLanes; ++i) if (laneVisible (i)) sig << i << laneName (i) << "|";
        if (sig != editSig)
        {
            editSig = sig;
            editBox.clear (dontSendNotification);
            for (int i = 0; i < kLanes; ++i) if (laneVisible (i)) editBox.addItem ("Tab " + String (i + 1) + ": " + laneName (i), i + 1);
        }
        if (editBox.getSelectedId() != selLane + 1) editBox.setSelectedId (selLane + 1, dontSendNotification);
    }

    {
        int cnt = 0;
        for (auto& m : mem) if (m.lane == selLane) ++cnt;
        const bool manual = (int) proc.getParam ("loopBars") > 0;
        lLearned.setText ((cnt == 0 ? String ("Nothing learned yet on this tab") : "Remembered " + String (cnt) + " notes on this tab")
                              + "\nFL says: position " + String (proc.hostPpq.load(), 1) + " beats, " + String (roundToInt (proc.hostBpm.load()))
                              + " BPM, " + (proc.hostPlaying.load() ? "playing" : "stopped") + ". Loop " + String (L, 1) + " beats"
                              + (manual ? " (manual)" : periodAdopted > 0.0 ? " (found by repetition)" : proc.loopAuto.load() > 0.0 ? " (from FL)" : " (guessing)"),
                          dontSendNotification);

        String seen;
        for (int c = 0; c < 16; ++c)
        {
            const int k = proc.seenCount[(size_t) c].load();
            if (k > 0) seen << (seen.isEmpty() ? "" : ", ") << (c + 1) << " (" << k << ")";
        }
        lSeen.setText (seen.isEmpty() ? String ("No notes heard yet - press play") : "Note colours heard: " + seen, dontSendNotification);
    }

    // low-end pulse (drives shake / centre pulse)
    const float k = proc.analyzer.kickTrigger.exchange (0.f);
    if (k > 0.f) kick = jmax (kick, k);
    kick *= 0.88f;
    levelSmooth += (kick * 0.3f - levelSmooth) * 0.2f;

    // keep the Notes page pointed at the selected tab
    if (selLane != attachedLane) attachNoteSliders();

    for (auto& o : orbs)
    {
        o.x += o.vx; o.y += o.vy; o.ph += 0.012f;
        if (o.x < -0.1f) o.x = 1.1f; if (o.x > 1.1f) o.x = -0.1f;
        if (o.y < -0.1f) o.y = 1.1f; if (o.y > 1.1f) o.y = -0.1f;
    }
    {
        const bool hover = ! viewerMode && (panelOpen || isMouseOver (true));
        uiAlpha += ((hover ? 1.f : 0.f) - uiAlpha) * 0.2f;
        if (corner != nullptr) corner->setVisible (uiAlpha > 0.15f);
    }
    tapActive = tap.active();
    lWaveSrc.setText (tapActive ? "Waveform: following your Master (BeatViz Tap found)"
                                : "Waveform: BeatViz Tap not found - using MIDI hits",
                      dontSendNotification);

    for (auto& p : parts)
    {
        p.x += p.vx * (1.f + levelSmooth * 6.f); p.y += p.vy * (1.f + levelSmooth * 6.f); p.ph += 0.03f;
        if (p.y < -0.05f) { p.y = 1.05f; p.x = rng.nextFloat(); }
        if (p.x < -0.05f) p.x = 1.05f;
        if (p.x > 1.05f) p.x = -0.05f;
    }
    repaint();
}

float BeatVizEditor::mapY (float midi, float yTop, float yBot) const
{
    // fixed window: lowest note at the bottom, lowest + range at the top. Never changes by itself.
    const float t = jlimit (0.f, 1.f, (midi - winLo) / jmax (1.f, winSpan));
    return yBot - t * (yBot - yTop);
}

void BeatVizEditor::drawBackdrop (Graphics& g, float W, float H, Colour base, float glowK, const Preset& P)
{
    {
        const Colour top = hasCustomColour() ? Colour (base.getHue(), base.getSaturation() * 0.9f, 0.20f, 1.f) : Colour (P.bgTop);
        const Colour bot = hasCustomColour() ? Colour (base.getHue(), base.getSaturation(), 0.06f, 1.f) : Colour (P.bgBottom);
        g.setGradientFill (ColourGradient (top, 0.f, 0.f, bot, 0.f, H, false));
        g.fillAll();
    }
    const int blurIdx = jlimit (0, 2, roundToInt (proc.getParam ("blur") * 2.f));
    const auto& bg = blurImgs[(size_t) blurIdx];
    if (! bg.isNull())
    {
        // slow drift + zoom, like a camera moving very slowly
        const double t = nowIn;
        const float zoom = 1.14f + 0.03f * (float) std::sin (t * 0.07);
        const float ia = (float) bg.getWidth() / (float) bg.getHeight(), ba = W / H;
        const float dw = (ia > ba ? H * ia : W) * zoom, dh = (ia > ba ? H : W / ia) * zoom;
        const float dx = (float) std::sin (t * 0.05) * 0.025f * W, dy = (float) std::cos (t * 0.04) * 0.018f * H;
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.setOpacity (1.f);
        g.drawImage (bg, (int) ((W - dw) * 0.5f + dx), (int) ((H - dh) * 0.5f + dy), (int) dw, (int) dh,
                     0, 0, bg.getWidth(), bg.getHeight());
        g.setColour (base.withAlpha (0.14f));                                   // colour grade
        g.fillAll();
        g.setColour (Colours::black.withAlpha (jlimit (0.f, 1.f, proc.getParam ("bgDim") - 0.07f * kick)));
        g.fillAll();
    }
    // soft out-of-focus light orbs
    for (auto& o : orbs)
        glow (g, { o.x * W, o.y * H }, o.r * W * (1.f + 0.15f * kick),
              base, (0.10f + 0.05f * std::sin (o.ph)) * (1.f + 0.8f * kick) * jmin (1.5f, glowK));
    glow (g, { W * 0.5f, H * 0.58f }, W * 0.8f, base, 0.05f + 0.07f * kick * glowK);
}

void BeatVizEditor::paint (Graphics& g)
{
    const auto& P = getPresets()[(size_t) presetIdx];
    const float W = (float) getWidth(), H = (float) getHeight(), s = W / kRefW;
    const float glowK = proc.getParam ("glow") * P.glow;
    const Colour accent (P.accent);

    // ---------- background (drawn at low resolution, refreshed ~20x/second) ----------
    const Colour base = baseColour();
    {
        const float sc = jmin (1.f, 420.f / W);
        const int cw = jmax (32, roundToInt (W * sc)), ch = jmax (32, roundToInt (H * sc));
        const String sig = base.toString() + "|" + String ((int) hasCustomColour()) + "|" + String (presetIdx) + "|"
                         + String (roundToInt (proc.getParam ("blur") * 2.f)) + "|" + String (proc.getParam ("bgDim"), 2) + "|"
                         + String (glowK, 2) + "|" + String ((int) ! blurImgs[0].isNull()) + "|" + String (cw) + "x" + String (ch);
        if (bgCache.isNull() || sig != bgSig || frameCount - bgFrame >= 3 || frameCount < bgFrame)
        {
            bgSig = sig;
            bgFrame = frameCount;
            bgCache = Image (Image::RGB, cw, ch, false);
            Graphics gc (bgCache);
            gc.addTransform (AffineTransform::scale ((float) cw / W, (float) ch / H));
            drawBackdrop (gc, W, H, base, glowK, P);
        }
        g.setImageResamplingQuality (Graphics::mediumResamplingQuality);
        g.setOpacity (1.f);
        g.drawImage (bgCache, 0, 0, getWidth(), getHeight(), 0, 0, bgCache.getWidth(), bgCache.getHeight());
    }

    // ---------- content (with shake) ----------
    g.saveState();
    if (P.shake > 0.f && kick > 0.05f)
        g.addTransform (AffineTransform::translation ((rng.nextFloat() - 0.5f) * kick * P.shake * 7.f * s,
                                                      (rng.nextFloat() - 0.5f) * kick * P.shake * 7.f * s));

    const float playX = 0.4132f * W, futureW = 0.40f * W, pastW = 0.515f * W;   // time flows left -> right
    const double heard = nowIn;                                       // wall seconds (used by the waveform strip)
    const float dir = proc.getParam ("dir") > 0.5f ? -1.f : 1.f;     // +1: notes travel left -> right
    double bpm = proc.hostBpm.load(); if (bpm <= 0.0) bpm = 120.0;
    const float ppb = 0.0675f * W;                                    // pixels per beat
    const float pps = ppb * (float) bpm / 60.f;                       // pixels per second
    const double futureBeats = (double) (futureW / ppb), pastBeats = (double) (pastW / ppb);
    const double viewFuture = futureW / pps;

    // dust
    if (P.particles)
        for (auto& p : parts)
        {
            const float a = (0.25f + 0.25f * std::sin (p.ph)) * (0.4f + levelSmooth * 3.f);
            glow (g, { p.x * W, p.y * H }, p.sz * 4.f * s, accent, jlimit (0.f, 0.5f, a));
        }

    // faint grid
    g.setColour (Colours::white.withAlpha (0.05f));
    const float gy[3] = { 0.333f, 0.609f, 0.745f }, gx0[3] = { 0.08f, 0.14f, 0.09f }, gx1[3] = { 0.93f, 0.925f, 0.93f };
    for (int i = 0; i < 3; ++i) g.drawLine (gx0[i] * W, gy[i] * H, gx1[i] * W, gy[i] * H, 1.f);

    // diamond + centre piece
    {
        const Point<float> c (0.5f * W, 0.578f * H);
        const float r = 0.156f * W * (1.f + 0.05f * kick);
        Path d;
        d.startNewSubPath (c.x, c.y - r); d.lineTo (c.x + r, c.y); d.lineTo (c.x, c.y + r); d.lineTo (c.x - r, c.y); d.closeSubPath();
        g.setColour (Colours::white.withAlpha (0.10f + 0.12f * kick));
        g.strokePath (d, PathStrokeType (1.f));
        g.setColour (accent.withAlpha (0.06f + 0.15f * kick));
        g.strokePath (d, PathStrokeType (1.f), AffineTransform::scale (0.6f, 0.6f, c.x, c.y));

        glow (g, c, 34.f * s * (1.f + kick * 0.6f), accent, (0.35f + 0.5f * kick) * glowK);
        if (! centreImg.isNull())
        {
            Path clip;
            const float cr = r * 0.62f;
            clip.startNewSubPath (c.x, c.y - cr); clip.lineTo (c.x + cr, c.y); clip.lineTo (c.x, c.y + cr); clip.lineTo (c.x - cr, c.y); clip.closeSubPath();
            g.saveState();
            g.reduceClipRegion (clip);
            g.setOpacity (0.92f);
            g.drawImage (centreImg, Rectangle<float> (c.x - cr, c.y - cr, cr * 2.f, cr * 2.f), RectanglePlacement::centred | RectanglePlacement::fillDestination);
            g.restoreState();
        }
        else
        {
            g.setColour (accent.brighter (0.4f));
            g.fillEllipse (c.x - 5.f * s, c.y - 5.f * s, 10.f * s, 10.f * s);
            g.setColour (accent.withAlpha (0.55f));
            g.drawEllipse (c.x - 11.f * s * (1.f + 0.3f * kick), c.y - 11.f * s * (1.f + 0.3f * kick),
                           22.f * s * (1.f + 0.3f * kick), 22.f * s * (1.f + 0.3f * kick), 1.f);
        }
    }

    // title + sub line
    {
        g.setColour (Colours::white.withAlpha (0.95f));
        g.setFont (Font (FontOptions (21.f * s, Font::bold)));
        g.drawText (proc.apvts.state.getProperty ("title", "untitled").toString(),
                    Rectangle<float> (0.f, 0.148f * H - 17.f * s, W, 34.f * s), Justification::centred, true);

        const double bpm = proc.hostBpm.load();
        String sub = bpm > 0.0 ? String (roundToInt (bpm)) + " BPM" : String ("-- BPM");
        const auto key = keyText();
        if (key.isNotEmpty()) sub << String::fromUTF8 ("  \xC2\xB7  ") << key;
        g.setColour (Colours::white.withAlpha (0.45f));
        g.setFont (Font (FontOptions (8.5f * s, Font::plain)).withExtraKerningFactor (0.2f));
        g.drawText (sub, Rectangle<float> (0.f, 0.169f * H - 8.f * s, W, 16.f * s), Justification::centred, false);
    }

    // tabs (they shrink to fit when there are many)
    {
        float fs = 8.5f * s, total = 0.f;
        float widths[kLanes] = {};
        for (int pass = 0; pass < 2; ++pass)
        {
            const Font tf = Font (FontOptions (fs, Font::bold));
            const float gap = fs * 0.45f;
            int nVis = 0;
            total = 0.f;
            for (size_t i = 0; i < kLanes; ++i)
            {
                tabRects[i] = {};
                if (! laneVisible ((int) i)) continue;
                widths[i] = textWidth (tf, laneName ((int) i)) + fs * 3.2f;
                total += widths[i];
                ++nVis;
            }
            total += gap * (float) jmax (0, nVis - 1);
            if (pass == 0 && total > 0.92f * W) fs *= 0.92f * W / total * 0.97f; else break;
        }
        const Font tf = Font (FontOptions (fs, Font::bold));
        const float gap = fs * 0.45f;
        float x = 0.5f * W - total * 0.5f;
        const float th = fs * 2.0f, ty = 0.194f * H - th * 0.5f;
        for (size_t i = 0; i < kLanes; ++i)
        {
            if (! laneVisible ((int) i)) continue;
            const bool sel = (int) i == selLane;
            const Colour lc (P.lanes[i].colour);
            Rectangle<float> r (x, ty, widths[i], th);
            tabRects[i] = r;
            g.setColour (sel ? lc.withAlpha (0.20f) : Colours::white.withAlpha (0.04f));
            g.fillRoundedRectangle (r, th * 0.5f);
            g.setColour (sel ? lc.withAlpha (0.9f) : Colours::white.withAlpha (0.2f));
            g.drawRoundedRectangle (r.reduced (0.5f), th * 0.5f, 1.f);
            g.setColour (lc.withAlpha (sel ? 1.f : 0.6f));
            g.fillEllipse (r.getX() + fs * 1.05f, r.getCentreY() - fs * 0.24f, fs * 0.48f, fs * 0.48f);
            g.setColour (Colours::white.withAlpha (sel ? 0.95f : 0.55f));
            g.setFont (tf);
            g.drawText (laneName ((int) i), r.withTrimmedLeft (fs * 1.4f), Justification::centred, false);
            x += widths[i] + gap;
        }
    }

    // playhead (upper + lower)
    {
        auto line = [&] (float y0, float y1, float a)
        {
            ColourGradient cg (Colours::white.withAlpha (0.f), playX, y0, Colours::white.withAlpha (0.f), playX, y1, false);
            cg.addColour (0.12, Colours::white.withAlpha (a));
            cg.addColour (0.88, Colours::white.withAlpha (a));
            g.setGradientFill (cg);
            g.fillRect (playX - 0.5f, y0, 1.f, y1 - y0);
        };
        line (0.202f * H, 0.775f * H, 0.6f);
        line (0.800f * H, 0.930f * H, 0.5f);
    }

    // ---------- notes ----------
    const float futX = playX - dir * futureW, pastX = playX + dir * pastW;      // far edges of the view
    const float viewL = jmin (futX, pastX), viewR = jmax (futX, pastX);
    const double pastSecs = (double) (pastW / pps);
    {
        const float cy = (0.39f + proc.getParam ("noteY")) * H, half = 0.09f * H * proc.getParam ("noteSpread") * (proc.getParam ("view") < 0.5f ? 1.5f : 1.f);
        const float yTop = cy - half, yBot = cy + half, nh = P.noteH * s, rad = P.noteRadius * s;
        const bool viewAll = proc.getParam ("view") < 0.5f;
        {   // pitch window for this frame: one tab's own window, or the union of all visible tabs
            float lo = 1000.f, hi = -1000.f;
            for (int i = 0; i < kLanes; ++i)
            {
                if (viewAll ? ! laneVisible (i) : i != selLane) continue;
                const float l0 = proc.getParam ("lo" + String (i)), sp = proc.getParam ("span" + String (i));
                lo = jmin (lo, l0); hi = jmax (hi, l0 + sp);
            }
            if (hi < lo) { lo = proc.getParam ("lo" + String (selLane)); hi = lo + proc.getParam ("span" + String (selLane)); }
            winLo = lo; winSpan = hi - lo;
        }
        const double L = loopLenBeats();
        const double curPh = std::fmod (std::fmod (nowBeat, L) + L, L);
        struct Latest { bool set = false; double rel = -1e9; float midi = 0.f; int vel = 0; } latest[kLanes];

        g.saveState();
        g.reduceClipRegion (Rectangle<float> (viewL - 4.f * s, 0.f, viewR - viewL + 8.f * s, H).toNearestInt());

        const double ahead = (double) proc.getParam ("ahead"), trail = (double) proc.getParam ("trail");
        for (auto& m : mem)
        {
            if (viewAll ? ! laneVisible (m.lane) : m.lane != selLane) continue;
            const Colour laneCol (P.lanes[(size_t) m.lane].colour);

            // length: while a note is held, use the length we remembered from last time (so the whole bar is already
            // there) and only let it grow if it turns out to be longer
            double elapsed = nowBeat - m.absStart;
            if (elapsed < -L * 0.5) elapsed += L;
            const double dur = m.open ? jlimit (0.05, L, jmax (m.dur, elapsed)) : m.dur;
            double rel0 = std::fmod (m.phase - curPh, L);
            if (rel0 < 0.0) rel0 += L;                         // 0 .. L : beats until the next time it starts
            const double relBase = m.open ? -jmax (0.0, elapsed) : rel0;
            const float y = mapY (m.midi, yTop, yBot);

            for (int k = -3; k <= 2; ++k)                      // the same note repeats every loop
            {
                const double rel = relBase + (double) k * L;   // beats from now until this copy starts
                if (rel > ahead + 0.01 || rel + dur < -trail - 0.01) continue;

                const float xs = playX - dir * (float) rel * ppb;
                const float xe = playX - dir * (float) (rel + dur) * ppb;
                const float w = jmax (std::abs (xs - xe), 11.f * s);
                const float x0 = jmin (xs, xe), x1 = x0 + w;
                Rectangle<float> r (x0, y - nh * 0.5f, w, nh);

                // a held note is always "lit"; otherwise lit while the line is on it (with a little margin so it can't flicker)
                const bool active = (m.open && k == 0) || (rel <= 0.04 && rel + dur >= -0.04);
                const bool future = ! active && rel > 0.0, past = ! active && ! future;
                float a;
                Colour c = laneCol;
                if (future)      a = 0.28f + 0.17f * jlimit (0.f, 1.f, 1.f - (float) (rel / jmax (0.5, ahead)));   // waiting: dim but visible
                else if (active) { a = 1.f; if (rel > latest[m.lane].rel) latest[m.lane] = { true, rel, m.midi, m.vel }; }  // being played: lit
                else
                {
                    a = std::pow (jlimit (0.f, 1.f, 1.f - (float) (-(rel + dur) / jmax (1.0, trail))), 1.3f) * 0.42f;
                    c = c.withMultipliedBrightness (0.7f);
                }
                if (a <= 0.01f || x1 < viewL - 30.f || x0 > viewR + 30.f) continue;

                if (! past && glowK > 0.f && (active || a > 0.2f))
                {
                    const float ga = active ? 1.f : 0.35f;
                    g.setColour (c.withAlpha (a * 0.10f * glowK * ga));
                    g.fillRoundedRectangle (r.expanded (4.f * s), rad + 4.f * s);
                    g.setColour (c.withAlpha (a * 0.16f * glowK * ga));
                    g.fillRoundedRectangle (r.expanded (2.f * s), rad + 2.f * s);
                }
                g.setColour (c.withAlpha (a));
                g.fillRoundedRectangle (r, rad);

                if (active)   // note name while the white line is on the note
                {
                    g.setColour (Colours::white.withAlpha (0.95f));
                    g.setFont (Font (FontOptions (8.5f * s, Font::bold)));
                    g.drawText (noteNameOf ((int) std::lround (m.midi)),
                                Rectangle<float> (jlimit (r.getX(), r.getRight(), playX) - 22.f * s, r.getY() - 14.f * s, 44.f * s, 12.f * s),
                                Justification::centred, false);
                }
            }
        }
        g.restoreState();

        for (int li = 0; li < kLanes; ++li)
            if (latest[li].set)
            {
                const Colour lc (P.lanes[(size_t) li].colour);
                const float y = mapY (latest[li].midi, yTop, yBot);
                glow (g, { playX, y }, 14.f * s * glowK, lc, 0.8f);
                g.setColour (Colours::white);
                g.fillEllipse (playX - 3.f * s, y - 3.f * s, 6.f * s, 6.f * s);
                g.setColour (lc.brighter (0.2f));
                g.setFont (Font (FontOptions (7.5f * s, Font::bold)));
                g.drawText (String (latest[li].vel), Rectangle<float> (playX + 7.f * s, y - 7.f * s, 24.f * s, 14.f * s), Justification::centredLeft, false);
            }
    }

    // ---------- pulse strip at the bottom ----------
    {
        // the Tap stamps time as seconds since 1970; ours is the machine's high-res clock
        const int64_t epochOffsetSlots = (int64_t) std::llround ((Time::currentTimeMillis() * 0.001 - Time::getMillisecondCounterHiRes() * 0.001) * 100.0);
        const float wy = 0.865f * H, maxH = 0.032f * H, pitch = 3.f * s;
        for (float x = viewL; x <= viewR; x += pitch)
        {
            const double t1 = heard - (double) dir * (double) (x - playX) / pps;
            const double t2 = heard - (double) dir * (double) (x + pitch - playX) / pps;
            const int64_t s0 = (int64_t) std::floor (jmin (t1, t2) * 100.0), s1 = jmin (s0 + 24, (int64_t) std::floor (jmax (t1, t2) * 100.0));
            float pk = 0.f;
            if (tapActive)
                for (int64_t sl = s0 + epochOffsetSlots; sl <= s1 + epochOffsetSlots; ++sl) pk = jmax (pk, tap.read (sl));
            else
                for (int64_t sl = s0; sl <= s1; ++sl) pk = jmax (pk, proc.analyzer.getWave (sl));
            const float h = std::pow (jmin (1.f, pk * 1.6f), 0.55f) * maxH + 0.8f * s;
            const bool upcoming = t1 > heard;
            const float al = upcoming ? 0.9f * (1.f - 0.65f * jlimit (0.f, 1.f, (float) ((t1 - heard) / viewFuture)))
                                      : 0.34f * (1.f - 0.5f * jlimit (0.f, 1.f, (float) ((heard - t1) / pastSecs)));
            g.setColour (Colours::white.withAlpha (al));
            g.fillRect (x, wy - h, 1.6f * s, h * 2.f);
        }
    }
    g.restoreState();

    // vignette (cached)
    if (P.vignette > 0.f)
    {
        const float sc = jmin (1.f, 300.f / W);
        const int cw = jmax (32, roundToInt (W * sc)), ch = jmax (32, roundToInt (H * sc));
        if (vigCache.isNull() || vigCache.getWidth() != cw || vigCache.getHeight() != ch || std::abs (vigStrength - P.vignette) > 1e-4f)
        {
            vigStrength = P.vignette;
            vigCache = Image (Image::ARGB, cw, ch, true);
            Graphics gc (vigCache);
            gc.addTransform (AffineTransform::scale ((float) cw / W, (float) ch / H));
            ColourGradient vg (Colours::transparentBlack, W * 0.5f, H * 0.5f, Colours::black.withAlpha (P.vignette), 0.f, 0.f, true);
            vg.addColour (0.55, Colours::transparentBlack);
            gc.setGradientFill (vg);
            gc.fillAll();
        }
        g.setImageResamplingQuality (Graphics::mediumResamplingQuality);
        g.drawImage (vigCache, 0, 0, getWidth(), getHeight(), 0, 0, cw, ch);
    }

    // cinema bars
    if (proc.getParam ("bars") > 0.5f)
    {
        const float bh = 0.065f * H;
        g.setColour (Colours::black);
        g.fillRect (0.f, 0.f, W, bh);
        g.fillRect (0.f, H - bh, W, bh);
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.55f), 0.f, bh, Colours::transparentBlack, 0.f, bh + 22.f * s, false));
        g.fillRect (0.f, bh, W, 22.f * s);
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.55f), 0.f, H - bh, Colours::transparentBlack, 0.f, H - bh - 22.f * s, false));
        g.fillRect (0.f, H - bh - 22.f * s, W, 22.f * s);
    }

    if (viewerMode && nowIn - proc.linkLastRx.load() > 2.0)
    {
        g.setColour (Colours::white.withAlpha (0.55f));
        g.setFont (Font (FontOptions (11.f * s)));
        g.drawText ("Waiting for BeatViz MIDI in FL Studio...", Rectangle<float> (0.f, 0.93f * H, W, 20.f * s), Justification::centred, false);
    }

    // settings button
    g.setColour (Colours::white.withAlpha ((panelOpen ? 0.2f : 0.08f) * uiAlpha));
    g.fillEllipse (gearRect);
    g.setColour (Colours::white.withAlpha (0.6f * uiAlpha));
    for (int i = 0; i < 3; ++i)
    {
        const float yy = gearRect.getY() + gearRect.getHeight() * (0.3f + 0.2f * (float) i);
        g.drawLine (gearRect.getX() + gearRect.getWidth() * 0.28f, yy, gearRect.getRight() - gearRect.getWidth() * 0.28f, yy, 1.2f * s);
    }

    if (panelOpen)
    {
        g.setColour (Colour (0xf0101014));
        g.fillRoundedRectangle (panelRect, 12.f * s);
        g.setColour (Colours::white.withAlpha (0.12f));
        g.drawRoundedRectangle (panelRect, 12.f * s, 1.f);
    }
}
