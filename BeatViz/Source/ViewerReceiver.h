#pragma once
#include "PluginProcessor.h"
#include "LinkProtocol.h"
#include <functional>

// Listens (UDP, this computer only) for what the BeatViz MIDI plugin in FL Studio sends,
// and feeds it into a BeatVizProcessor that the Viewer app displays.
class ViewerReceiver : public juce::Thread
{
public:
    using Post = std::function<void (std::function<void()>)>;

    explicit ViewerReceiver (BeatVizProcessor& p, Post postToMessageThread = {})
        : Thread ("BeatViz viewer receiver"), proc (p), post (std::move (postToMessageThread)), alive (std::make_shared<std::atomic<bool>> (true))
    {
        startThread();
    }

    ~ViewerReceiver() override
    {
        alive->store (false);
        stopThread (1500);
    }

    bool portIsFree() const { return bound.load(); }

    void run() override
    {
        juce::DatagramSocket socket (false);
        socket.setEnablePortReuse (false);
        bound.store (socket.bindToPort (bvlink::kPort, "127.0.0.1"));
        std::vector<char> buf (65536);

        while (! threadShouldExit())
        {
            if (! bound.load()) { wait (500); bound.store (socket.bindToPort (bvlink::kPort, "127.0.0.1")); continue; }
            if (socket.waitUntilReady (true, 100) != 1) continue;
            const int n = socket.read (buf.data(), (int) buf.size(), false);
            if (n < (int) sizeof (bvlink::Header)) continue;

            bvlink::Header h;
            std::memcpy (&h, buf.data(), sizeof (h));
            if (h.magic != bvlink::kMagic) continue;
            const char* payload = buf.data() + sizeof (h);
            const int payloadBytes = n - (int) sizeof (h);
            const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
            proc.linkLastRx.store (now);

            if (h.type == bvlink::Transport && payloadBytes >= (int) sizeof (bvlink::TransportPkt))
            {
                bvlink::TransportPkt t;
                std::memcpy (&t, payload, sizeof (t));
                proc.hostPpq.store (t.ppq);
                proc.hostWall.store (now);                         // our own clock: no need to agree with FL's
                proc.hostBpm.store (t.bpm);
                proc.hostPlaying.store (t.playing != 0);
                proc.beatsPerBar.store (juce::jmax (1, (int) t.beatsPerBar));
                proc.loopAuto.store (t.loopAuto);
            }
            else if (h.type == bvlink::Events)
            {
                for (int i = 0; i < (int) h.count && (i + 1) * (int) sizeof (bvlink::EventPkt) <= payloadBytes; ++i)
                {
                    bvlink::EventPkt e;
                    std::memcpy (&e, payload + (size_t) i * sizeof (e), sizeof (e));
                    if (e.lane < 0 || e.lane >= kLanes) continue;
                    if (e.type == 0) proc.analyzer.noteOn (e.lane, e.id, e.beat, now, (int) std::lround (e.midi), e.vel);
                    else             proc.analyzer.noteEnd (e.lane, e.id, e.beat, (int) std::lround (e.midi));
                }
            }
            else if (h.type == bvlink::State && payloadBytes > 0)
            {
                const juce::String xml = juce::String::fromUTF8 (payload, payloadBytes);
                if (xml != lastXml)
                {
                    lastXml = xml;
                    auto work = [this, xml, flag = alive]
                    {
                        if (! flag->load()) return;
                        if (auto x = juce::XmlDocument::parse (xml))
                            if (x->hasTagName (proc.apvts.state.getType()))
                                proc.apvts.replaceState (juce::ValueTree::fromXml (*x));
                    };
                    if (post) post (work); else juce::MessageManager::callAsync (work);
                }
            }
        }
    }

private:
    BeatVizProcessor& proc;
    Post post;
    std::shared_ptr<std::atomic<bool>> alive;
    std::atomic<bool> bound { false };
    juce::String lastXml;
};
