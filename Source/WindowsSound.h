// Windows only: the sound out of videos, voice notes and whatever else this Windows can play, as a WAV file. Uses Windows' own Media Foundation,
// asked for by name, so that the plugin still opens where it is missing (the N editions).
#pragma once
#include <functional>

bool nfWindowsSound(const juce::File& from, const juce::File& to, double longestSeconds, const std::function<bool()>& stop);
bool nfOnlyInTheCloud(const juce::File&);                           // reading it would download it
