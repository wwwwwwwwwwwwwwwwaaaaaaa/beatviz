#pragma once
#include <cstdint>

// What the BeatViz MIDI plugin (inside FL Studio) sends to the BeatViz Viewer app, over UDP on this computer only.
namespace bvlink
{
    constexpr int kPort = 47890;
    constexpr uint32_t kMagic = 0x315A5642;           // "BVZ1"
    enum PacketType : uint8_t { Transport = 1, Events = 2, State = 3 };

   #pragma pack(push, 1)
    struct Header       { uint32_t magic; uint8_t type; uint8_t pad; uint16_t count; };
    struct TransportPkt { double ppq; double bpm; double loopAuto; int32_t beatsPerBar; int32_t playing; };
    struct EventPkt     { int32_t type, lane, id, vel; double beat; float midi; };
   #pragma pack(pop)
}
