// The window. The engine's own window code says what to draw, on a thread of its own, about 30 times a second; here it is painted and shown, and the mouse goes back.
#pragma once
#include "Processor.h"
#include "Painter.h"
#include "Updates.h"
#include <deque>

class NfEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Thread
{
public:
    explicit NfEditor(NfProcessor&);
    ~NfEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override { if (! corner(e)) mouse(e, true); }
    void mouseUp(const juce::MouseEvent& e) override { if (! cornerHeld) mouse(e, false); cornerHeld = false; }
    void mouseDrag(const juce::MouseEvent& e) override { if (! cornerHeld) mouse(e, true); }
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool isInterestedInFileDrag(const juce::StringArray&) override { return true; }
    void filesDropped(const juce::StringArray&, int, int) override;
   #if NF_TEST
    std::deque<int> answers; juce::String lastMenu, opened; std::atomic<double> slowest { 0 };
   #endif

private:
    class Box;                                                      // a question or a message, over the window
    void run() override;
    void mouse(const juce::MouseEvent&, bool down);
    void send(NfProcessor::Mouse);
    int menu(const juce::String&, int x, int y);                    // on the window's thread: waits for the answer
    bool corner(const juce::MouseEvent&);                           // the plugin's name and the note under it
    void choose(const juce::StringArray&, bool ticked, juce::Point<float>, std::function<void(int)>);
    juce::Rectangle<float> place(bool note) const { const auto k = (float) getWidth() / 960; return note ? juce::Rectangle<float>(20 * k, 46 * k, 146 * k, 17 * k) : juce::Rectangle<float>(20 * k, 18 * k, 102 * k, 27 * k); }
    NfProcessor& p;
    NfUpdates updates; bool cornerHeld = false;
    juce::LookAndFeel_V4 look;
    juce::CriticalSection small;                                    // for the picture and the mouse only, held for an instant
    juce::Image shown; std::deque<NfProcessor::Mouse> moves; NfProcessor::Mouse now;
    std::atomic<float> scale { 0 }; std::atomic<int> wide { 960 }, high { 640 };
    juce::WaitableEvent answered; std::atomic<int> answer { 0 };
    std::unique_ptr<Box> box;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NfEditor)
};
