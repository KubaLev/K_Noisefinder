// K_Noisefinder, the simple window: the recording, the sound types, the surprises, the knobs in five pages, the drum pads or a keyboard. The black glass one comes later.
#pragma once
#include "Processor.h"

struct NfLook : juce::LookAndFeel_V4
{
    NfLook();
    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float at, float from, float to, juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont(juce::TextButton&, int) override { return juce::Font(juce::FontOptions(13.0f)); }
};

class NfEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit NfEditor(NfProcessor&);
    ~NfEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag(const juce::StringArray&) override { return true; }
    void fileDragEnter(const juce::StringArray&, int, int) override { over = true; repaint(); }
    void fileDragExit(const juce::StringArray&) override { over = false; repaint(); }
    void filesDropped(const juce::StringArray&, int, int) override;
    void showPage(int);

private:
    void timerCallback() override;
    void load(const juce::File&);
    void pick();
    void say(const juce::String&);
    struct Wave : juce::Component          // the recording, and the place to click when there's none
    {
        explicit Wave(NfEditor& e) : ed(e) { setMouseCursor(juce::MouseCursor::PointingHandCursor); setTitle("The recording: click to load another"); }
        void paint(juce::Graphics&) override;
        void mouseUp(const juce::MouseEvent& m) override { if (contains(m.getPosition())) ed.pick(); }
        NfEditor& ed;
    };
    struct Pads : juce::Component          // sixteen pads, the lowest left one is note 36
    {
        explicit Pads(NfEditor& e) : ed(e) { setTitle("Drum pads"); }
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override { let(); }
        void let();
        juce::Rectangle<int> place(int) const;
        NfEditor& ed; int held = -1;
    };
    struct Cell : juce::Component
    {
        Cell(NfProcessor::Knob&, const juce::String& name);
        void resized() override;
        juce::Label label;
        juce::Slider slider;
        juce::ComboBox menu;
        std::unique_ptr<juce::SliderParameterAttachment> joined;
        std::unique_ptr<juce::ComboBoxParameterAttachment> chosen;
    };
    NfLook skin;
    NfProcessor& nf;
    juce::TextButton open { "Load a sound" };
    juce::ComboBox kinds;
    juce::OwnedArray<juce::TextButton> buttons, tabs;
    juce::Label note;
    Wave wave; Pads pads;
    juce::OwnedArray<Cell> cells; juce::Array<int> cellPage;
    juce::MidiKeyboardComponent keyboard;
    std::unique_ptr<juce::FileChooser> chooser;
    NfProcessor::Look now;
    std::vector<float> shape;
    int page = 0, shapeOf = -1;
    bool over = false;
    juce::uint32 saidAt = 0;
    juce::TooltipWindow tips { this, 600 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NfEditor)
};
