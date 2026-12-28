// Paints the list of things to draw that the engine's window code wrote down. Works on plain pixels, so it looks the same on every system.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "nf_base.h"

// the four pictures of the front, shared by all windows
struct NfPictures { NfPictures(); juce::Image pic[4]; };

class NfPainter
{
public:
    static void measure(const std::string&, int size, double& w, double& h);      // any thread
    // the picture to paint on gets the list's size; it is only painted when something changed (then true)
    bool paint(std::vector<NfDraw>& list, int w, int h);
    const juce::Image& result() const { return front; }

private:
    struct Target { juce::uint32* px = nullptr; int w = 0, h = 0, line = 0; };
    static Target of(juce::Image&);
    void one(const NfDraw&, Target&, juce::Image&);
    static void blit(const NfDraw&, Target&, Target& from);
    juce::Image front, small;                                                     // small: picture 8, the light under the curves
    std::vector<NfDraw> last;
    juce::SharedResourcePointer<NfPictures> art;
    JUCE_LEAK_DETECTOR(NfPainter)
};
