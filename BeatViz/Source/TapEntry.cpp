#include "TapProcessor.h"
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BeatVizTapProcessor(); }
