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
        return String (n[((midi % 12) + 12) % 12]) + String (midi / 12 - 1);
    }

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

    setResizable (true, true);
    setResizeLimits (240, 427, 900, 1603);
    getConstrainer()->setFixedAspectRatio ((double) kRefW / kRefH);
    setSize (405, 721);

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
    const char* pageNames[3] = { "Tabs", "Notes", "Look" };
    for (size_t i = 0; i < 3; ++i)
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
    label (hintTabs, "FL doesn't tell plugins your pattern names, so type your own below. "
                     "A tab shows the notes whose colour matches its MIDI channel (note colour 1 = channel 1, colour 2 = channel 2...). "
                     "Untick \"show\" to hide a tab.", true);
    label (lColName, "Name"); label (lColShow, "Show"); label (lColCh, "MIDI channel");
    StringArray chans { "Any" };
    for (int c = 1; c <= 16; ++c) chans.add (String (c));
    for (size_t i = 0; i < 4; ++i)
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
    pageComps[0] = { &hintTabs, &lColName, &lColShow, &lColCh };
    for (size_t i = 0; i < 4; ++i) { pageComps[0].push_back (&laneLbl[i]); pageComps[0].push_back (&laneEd[i]); pageComps[0].push_back (&showBtn[i]); pageComps[0].push_back (&chBox[i]); }

    // ---- page 1: Notes ----
    label (hintNotes, "Click a tab at the top of the visualiser to choose it, then place its notes here. "
                      "Notes never move by themselves: the lowest note sits at the bottom and the highest at the top.", true);
    label (lEditing, ""); label (lLo, "Lowest note"); label (lSpan, "Height (semitones)");
    label (lUp, "Move up / down"); label (lSpread, "Spread out");
    slider (loS); slider (spanS); slider (upS); slider (spreadS);
    upAtt     = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "noteY", upS);
    spreadAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "noteSpread", spreadS);
    upS.textFromValueFunction     = [] (double v) { return String (roundToInt (-v * 100.0)) + " %"; };
    spreadS.textFromValueFunction = [] (double v) { return String (v, 1) + "x"; };
    upS.updateText(); spreadS.updateText();
    pageComps[1] = { &hintNotes, &lEditing, &lLo, &loS, &lSpan, &spanS, &lUp, &upS, &lSpread, &spreadS };

    // ---- page 2: Look ----
    label (lTitle, "Title"); label (lPreset, "Style"); label (lGlow, "Glow"); label (lDir, "Notes scroll");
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
    label (hintLook, "Pictures are saved inside your FL project. Changing the style resets tab names and note positions to that style's defaults.", true);
    pageComps[2] = { &lTitle, &titleEd, &lPreset, &presetBox, &lGlow, &glowS, &lDir, &dirBox, &bgBtn, &cenBtn, &clrBtn, &hintLook };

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
        bgBlur = {}; centreImg = {};
    };

    if (File f (proc.apvts.state.getProperty ("bgPath").toString()); f.existsAsFile()) loadBackground (f);
    if (File f (proc.apvts.state.getProperty ("centrePath").toString()); f.existsAsFile()) loadCentre (f);

    attachNoteSliders();
    startTimerHz (60);
}

BeatVizEditor::~BeatVizEditor() { stopTimer(); }

void BeatVizEditor::loadBackground (const File& f)
{
    auto img = ImageFileFormat::loadFrom (f);
    if (img.isNull()) return;
    bgBlur = makeBlurred (img, 160, 5);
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
    for (int i = 0; i < 4; ++i)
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
    page = jlimit (0, 2, p);
    for (int i = 0; i < 3; ++i)
        for (auto* c : pageComps[i])
            c->setVisible (panelOpen && i == page);
    for (size_t i = 0; i < 3; ++i)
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
    panelRect = { 0.05f * W, 0.20f * H, 0.90f * W, 0.70f * H };
    gearRect = { W - 40.f * s, H - 44.f * s, 28.f * s, 28.f * s };

    auto r = panelRect.reduced (12.f * s).toNearestInt();
    const int rh = r.getHeight() / 11, lw = (int) (r.getWidth() * 0.30f);

    // page buttons
    {
        auto a = r.removeFromTop (rh);
        const int bw = a.getWidth() / 3;
        for (size_t i = 0; i < 3; ++i) pageBtn[i].setBounds (a.removeFromLeft (bw).reduced (2, 2));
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
        hintTabs.setBounds (copy.removeFromTop (rh * 3));
        auto split = [&] (Rectangle<int> row, Rectangle<int>& name, Rectangle<int>& show, Rectangle<int>& ch)
        {
            row.removeFromLeft (lw);
            ch = row.removeFromRight ((int) (row.getWidth() * 0.30f));
            show = row.removeFromRight ((int) (row.getWidth() * 0.22f));
            name = row.reduced (0, 0);
        };
        Rectangle<int> n, sh, c;
        auto hdr = copy.removeFromTop (rh * 2 / 3);
        split (hdr, n, sh, c);
        lColName.setBounds (n); lColShow.setBounds (sh.withTrimmedLeft (6)); lColCh.setBounds (c);
        for (size_t i = 0; i < 4; ++i)
        {
            auto row = copy.removeFromTop (rh).reduced (0, 3);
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
        hintNotes.setBounds (copy.removeFromTop (rh * 3));
        lEditing.setBounds (copy.removeFromTop (rh));
        auto row = [&] (Label& l, Component& c)
        {
            auto a = copy.removeFromTop (rh).reduced (0, 3);
            l.setBounds (a.removeFromLeft (lw));
            c.setBounds (a);
        };
        row (lLo, loS); row (lSpan, spanS); row (lUp, upS); row (lSpread, spreadS);
    }

    // page 2: look
    labelRow (lTitle, titleEd);
    labelRow (lPreset, presetBox);
    labelRow (lGlow, glowS);
    labelRow (lDir, dirBox);
    {
        r.removeFromTop (rh / 2);
        auto a = r.removeFromTop (rh).reduced (0, 2);
        const int bw = a.getWidth() / 3;
        bgBtn.setBounds (a.removeFromLeft (bw).reduced (2, 0));
        cenBtn.setBounds (a.removeFromLeft (bw).reduced (2, 0));
        clrBtn.setBounds (a.reduced (2, 0));
        hintLook.setBounds (r.removeFromTop (rh * 3));
    }
}

void BeatVizEditor::mouseDown (const MouseEvent& e)
{
    const auto pt = e.position;
    if (gearRect.expanded (6.f).contains (pt)) { showPanel (! panelOpen); return; }
    if (panelOpen && panelRect.contains (pt)) return;
    for (size_t i = 0; i < 4; ++i)
        if (! tabRects[i].isEmpty() && tabRects[i].expanded (3.f).contains (pt)) { selLane = (int) i; return; }
}

double BeatVizEditor::nowInput() const
{
    return Time::getMillisecondCounterHiRes() * 0.001;      // wall clock; the processor stamps notes the same way
}

String BeatVizEditor::laneName (int i) const
{
    const String v = proc.apvts.state.getProperty ("laneName" + String (i)).toString();
    return v.isNotEmpty() ? v : String (getPresets()[(size_t) presetIdx].lanes[(size_t) i].name);
}

bool BeatVizEditor::laneVisible (int i) const
{
    static const char* ids[4] = { "show0", "show1", "show2", "show3" };
    return proc.getParam (ids[jlimit (0, 3, i)]) > 0.5f;
}

String BeatVizEditor::keyText() const
{
    const int k = proc.analyzer.keyIndex.load();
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
        notes.clear();
        selLane = 0;
        for (size_t i = 0; i < 4; ++i)
        {
            proc.apvts.state.removeProperty ("laneName" + String ((int) i), nullptr);
            laneEd[i].setText (laneName ((int) i), dontSendNotification);
        }
        applyPresetDefaults();
    }

    VizEvent ev[128];
    int n;
    while ((n = proc.analyzer.popEvents (ev, 128)) > 0)
        for (int i = 0; i < n; ++i)
        {
            const auto& e = ev[i];
            if (e.type == 0)
                notes.push_back ({ e.id, e.lane, e.t, e.t, true, e.midi, e.vel });
            else
                for (int j = (int) notes.size() - 1; j >= 0; --j)
                    if (notes[(size_t) j].id == e.id && notes[(size_t) j].open)
                    {
                        notes[(size_t) j].t1 = jmax (e.t, notes[(size_t) j].t0);
                        notes[(size_t) j].open = false;
                        break;
                    }
        }

    if (! laneVisible (selLane))
        for (int i = 0; i < 4; ++i) if (laneVisible (i)) { selLane = i; break; }

    nowIn = nowInput();
    notes.erase (std::remove_if (notes.begin(), notes.end(),
                                 [this] (const GNote& g) { return ! g.open && g.t1 < nowIn - 14.0; }),
                 notes.end());
    if (notes.size() > 1500) notes.erase (notes.begin(), notes.begin() + 500);

    // low-end pulse (drives shake / centre pulse)
    const float k = proc.analyzer.kickTrigger.exchange (0.f);
    if (k > 0.f) kick = jmax (kick, k);
    kick *= 0.88f;
    levelSmooth += (kick * 0.3f - levelSmooth) * 0.2f;

    // keep the Notes page pointed at the selected tab
    if (selLane != attachedLane) attachNoteSliders();
    lEditing.setText ("Editing tab " + String (selLane + 1) + ":  " + laneName (selLane), dontSendNotification);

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
    const float lo = proc.getParam ("lo" + String (selLane));
    const float span = jmax (1.f, proc.getParam ("span" + String (selLane)));
    const float t = jlimit (0.f, 1.f, (midi - lo) / span);
    return yBot - t * (yBot - yTop);
}

void BeatVizEditor::paint (Graphics& g)
{
    const auto& P = getPresets()[(size_t) presetIdx];
    const float W = (float) getWidth(), H = (float) getHeight(), s = W / kRefW;
    const float glowK = proc.getParam ("glow") * P.glow;
    const Colour accent (P.accent);

    // ---------- background ----------
    g.setGradientFill (ColourGradient (Colour (P.bgTop), 0.f, 0.f, Colour (P.bgBottom), 0.f, H, false));
    g.fillAll();
    if (! bgBlur.isNull())
    {
        const float ia = (float) bgBlur.getWidth() / (float) bgBlur.getHeight(), ba = W / H;
        const float dw = ia > ba ? H * ia : W, dh = ia > ba ? H : W / ia;
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.setOpacity (1.f);
        g.drawImage (bgBlur, (int) ((W - dw) * 0.5f), (int) ((H - dh) * 0.5f), (int) dw, (int) dh,
                     0, 0, bgBlur.getWidth(), bgBlur.getHeight());
        g.setColour (Colour (P.bgBottom).withAlpha (0.80f));
        g.fillAll();
    }
    glow (g, { W * 0.5f, H * 0.58f }, W * 0.8f, accent, 0.05f + 0.07f * kick * glowK);

    // ---------- content (with shake) ----------
    g.saveState();
    if (P.shake > 0.f && kick > 0.05f)
        g.addTransform (AffineTransform::translation ((rng.nextFloat() - 0.5f) * kick * P.shake * 7.f * s,
                                                      (rng.nextFloat() - 0.5f) * kick * P.shake * 7.f * s));

    const float playX = 0.4132f * W, futureW = 0.118f * W, pastW = 0.515f * W;   // time flows left -> right
    const double heard = nowIn, viewFuture = 0.5;
    const float dir = proc.getParam ("dir") > 0.5f ? -1.f : 1.f;     // +1: notes travel left -> right
    const float pps = futureW / (float) viewFuture;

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

    // tabs
    {
        const Font tf = Font (FontOptions (8.5f * s, Font::bold));
        float widths[4] = {}, total = 0.f;
        const float gap = 4.f * s;
        int nVis = 0;
        for (size_t i = 0; i < 4; ++i)
        {
            tabRects[i] = {};
            if (! laneVisible ((int) i)) continue;
            widths[i] = textWidth (tf, laneName ((int) i)) + 28.f * s;
            total += widths[i];
            ++nVis;
        }
        total += gap * (float) jmax (0, nVis - 1);
        float x = 0.5f * W - total * 0.5f;
        const float th = 17.f * s, ty = 0.194f * H - th * 0.5f;
        for (size_t i = 0; i < 4; ++i)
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
            g.fillEllipse (r.getX() + 9.f * s, r.getCentreY() - 2.f * s, 4.f * s, 4.f * s);
            g.setColour (Colours::white.withAlpha (sel ? 0.95f : 0.55f));
            g.setFont (tf);
            g.drawText (laneName ((int) i), r.withTrimmedLeft (12.f * s), Justification::centred, false);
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
        const float cy = (0.39f + proc.getParam ("noteY")) * H, half = 0.09f * H * proc.getParam ("noteSpread");
        const float yTop = cy - half, yBot = cy + half, nh = P.noteH * s, rad = P.noteRadius * s;
        const Colour laneCol (P.lanes[(size_t) selLane].colour);
        const GNote* latest = nullptr;
        auto X = [&] (double t) { return playX + dir * (float) (heard - t) * pps; };

        g.saveState();
        g.reduceClipRegion (Rectangle<float> (viewL - 4.f * s, 0.f, viewR - viewL + 8.f * s, H).toNearestInt());

        for (auto& n : notes)
        {
            if (n.lane != selLane) continue;
            const double end = n.open ? nowIn : n.t1;
            const float xs = X (n.t0), xe = X (end);
            const float w = jmax (std::abs (xs - xe), 11.f * s);
            const float x0 = jmin (xs, xe), x1 = x0 + w;
            if (x1 < viewL - 30.f || x0 > viewR + 30.f) continue;

            const float y = mapY (n.midi, yTop, yBot);
            Rectangle<float> r (x0, y - nh * 0.5f, w, nh);

            const bool future = n.t0 > heard, past = end < heard, active = ! future && ! past;
            float a;
            Colour c = laneCol;
            if (future)
                a = 0.55f + 0.4f * jlimit (0.f, 1.f, 1.f - (float) ((n.t0 - heard) / viewFuture));
            else if (active)
            {
                a = 1.f;
                if (latest == nullptr || n.t0 > latest->t0) latest = &n;
            }
            else
            {
                a = std::pow (jlimit (0.f, 1.f, 1.f - (float) ((heard - end) / pastSecs)), 1.3f) * 0.42f;
                c = c.withMultipliedBrightness (0.7f);
            }

            if (a <= 0.01f) continue;
            if (! past && glowK > 0.f)
            {
                g.setColour (c.withAlpha (a * 0.10f * glowK));
                g.fillRoundedRectangle (r.expanded (4.f * s), rad + 4.f * s);
                g.setColour (c.withAlpha (a * 0.16f * glowK));
                g.fillRoundedRectangle (r.expanded (2.f * s), rad + 2.f * s);
            }
            g.setColour (c.withAlpha (a));
            g.fillRoundedRectangle (r, rad);

            if (active)   // note name while the white line is on the note
            {
                g.setColour (Colours::white.withAlpha (0.95f));
                g.setFont (Font (FontOptions (8.5f * s, Font::bold)));
                g.drawText (noteNameOf ((int) std::lround (n.midi)),
                            Rectangle<float> (r.getCentreX() - 22.f * s, r.getY() - 14.f * s, 44.f * s, 12.f * s),
                            Justification::centred, false);
            }

            const double dt = future ? n.t0 - heard : active ? 0.0 : heard - end;
            if (dt < 0.5 && ! active)
            {
                const float ma = 0.45f * (1.f - (float) (dt / 0.5));
                glow (g, { playX, y }, 7.f * s, Colours::white, ma * 0.5f);
                g.setColour (Colours::white.withAlpha (ma));
                g.fillEllipse (playX - 2.f * s, y - 2.f * s, 4.f * s, 4.f * s);
            }
        }
        g.restoreState();

        if (latest != nullptr)
        {
            const float y = mapY (latest->midi, yTop, yBot);
            glow (g, { playX, y }, 14.f * s * glowK, laneCol, 0.8f);
            g.setColour (Colours::white);
            g.fillEllipse (playX - 3.f * s, y - 3.f * s, 6.f * s, 6.f * s);
            g.setColour (laneCol.brighter (0.2f));
            g.setFont (Font (FontOptions (7.5f * s, Font::bold)));
            g.drawText (String (latest->vel), Rectangle<float> (playX + 7.f * s, y - 7.f * s, 24.f * s, 14.f * s), Justification::centredLeft, false);
        }
    }

    // ---------- pulse strip at the bottom ----------
    {
        const float wy = 0.865f * H, maxH = 0.032f * H, pitch = 3.f * s;
        for (float x = viewL; x <= viewR; x += pitch)
        {
            const double t1 = heard - (double) dir * (double) (x - playX) / pps;
            const double t2 = heard - (double) dir * (double) (x + pitch - playX) / pps;
            const int64_t s0 = (int64_t) std::floor (jmin (t1, t2) * 100.0), s1 = jmin (s0 + 24, (int64_t) std::floor (jmax (t1, t2) * 100.0));
            float pk = 0.f;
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

    // vignette
    if (P.vignette > 0.f)
    {
        ColourGradient vg (Colours::transparentBlack, W * 0.5f, H * 0.5f, Colours::black.withAlpha (P.vignette), 0.f, 0.f, true);
        vg.addColour (0.55, Colours::transparentBlack);
        g.setGradientFill (vg);
        g.fillAll();
    }

    // settings button
    g.setColour (Colours::white.withAlpha (panelOpen ? 0.2f : 0.08f));
    g.fillEllipse (gearRect);
    g.setColour (Colours::white.withAlpha (0.6f));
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
