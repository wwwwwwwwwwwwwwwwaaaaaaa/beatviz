#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ViewerReceiver.h"

// BeatViz Viewer: a normal window that shows the visualiser. Capture it with OBS (Window Capture),
// drag it anywhere, resize it, or press F11 / double-click for fullscreen.
// The BeatViz MIDI plugin inside FL Studio sends it everything (notes, song position, your settings).
namespace
{
    struct ViewerWindowBase : public juce::DocumentWindow
    {
        using juce::DocumentWindow::DocumentWindow;
        virtual void cycleRenderer() = 0;
    };

    class Holder : public juce::Component
    {
    public:
        explicit Holder (BeatVizProcessor& p)
        {
            editor.reset (p.createEditor());
            if (auto* e = dynamic_cast<BeatVizEditor*> (editor.get())) e->setViewerMode (true);
            addAndMakeVisible (*editor);
            setWantsKeyboardFocus (true);
        }

        void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }

        void resized() override
        {
            // keep the visualiser's 9:16 shape, centred (black bars if the window is another shape)
            const auto r = juce::RectanglePlacement (juce::RectanglePlacement::centred)
                               .appliedTo (juce::Rectangle<float> (0.f, 0.f, 501.f, 892.f), getLocalBounds().toFloat());
            editor->setBounds (r.toNearestInt());
        }

        bool keyPressed (const juce::KeyPress& k) override
        {
            if (k == juce::KeyPress::F11Key || (k == juce::KeyPress::escapeKey && fullscreen())) { toggleFullscreen(); return true; }
            if (k.getTextCharacter() == 'r' || k.getTextCharacter() == 'R')      // switch how the window is drawn (OBS capture troubleshooting)
            {
                if (auto* w = findParentComponentOfClass<ViewerWindowBase>()) w->cycleRenderer();
                return true;
            }
            return false;
        }

        void mouseDoubleClick (const juce::MouseEvent&) override { toggleFullscreen(); }

    private:
        bool fullscreen() { auto* w = findParentComponentOfClass<juce::DocumentWindow>(); return w != nullptr && w->isFullScreen(); }
        void toggleFullscreen() { if (auto* w = findParentComponentOfClass<juce::DocumentWindow>()) w->setFullScreen (! w->isFullScreen()); }

        std::unique_ptr<juce::AudioProcessorEditor> editor;
    };

    class ViewerWindow : public ViewerWindowBase
    {
    public:
        explicit ViewerWindow (BeatVizProcessor& p)
            : ViewerWindowBase ("BeatViz Viewer", juce::Colours::black, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new Holder (p), false);
            setResizable (true, true);
            setResizeLimits (200, 300, 4000, 4000);
            centreWithSize (540, 960);
            setVisible (true);
            applyRenderer (0);          // the plain software renderer: the most OBS-friendly (Direct2D windows often capture blank)
        }

        void cycleRenderer() override
        {
            if (auto* peer = getPeer())
                applyRenderer ((peer->getCurrentRenderingEngine() + 1) % juce::jmax (1, peer->getAvailableRenderingEngines().size()));
        }

        void applyRenderer (int index)
        {
            if (auto* peer = getPeer())
            {
                const auto engines = peer->getAvailableRenderingEngines();
                if (engines.isEmpty()) return;
                index = juce::jlimit (0, engines.size() - 1, index);
                peer->setCurrentRenderingEngine (index);
                setName ("BeatViz Viewer - " + engines[index] + "  (R = switch drawing mode, F11 = fullscreen)");
            }
        }

        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };
}

class ViewerApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "BeatViz Viewer"; }
    const juce::String getApplicationVersion() override { return "1.0.0"; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise (const juce::String&) override
    {
        proc = std::make_unique<BeatVizProcessor> (false);        // no link back: this side only listens
        receiver = std::make_unique<ViewerReceiver> (*proc);
        window = std::make_unique<ViewerWindow> (*proc);
    }

    void shutdown() override
    {
        window.reset();
        receiver.reset();
        proc.reset();
    }

    void systemRequestedQuit() override { quit(); }

private:
    std::unique_ptr<BeatVizProcessor> proc;
    std::unique_ptr<ViewerReceiver> receiver;
    std::unique_ptr<ViewerWindow> window;
};

START_JUCE_APPLICATION (ViewerApp)
