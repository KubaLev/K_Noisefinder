// K_Noisefinder, a plain window: every knob, the sound types and the buttons. The black glass one comes later.
#pragma once
#include "Processor.h"

class NfEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit NfEditor(NfProcessor&);
    ~NfEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag(const juce::StringArray&) override { return true; }
    void filesDropped(const juce::StringArray&, int, int) override;

private:
    void timerCallback() override;
    void load(const juce::File&);
    void say(const juce::String&);
    struct Cell : juce::Component
    {
        Cell(NfProcessor&, NfProcessor::Knob&);
        void resized() override;
        juce::Label label;
        juce::Slider slider;
        std::unique_ptr<juce::SliderParameterAttachment> joined;
    };
    NfProcessor& nf;
    juce::TextButton open { "Load a sound" };
    juce::ComboBox kinds;
    juce::OwnedArray<juce::TextButton> buttons;
    juce::Label name, note;
    juce::Component board;
    juce::OwnedArray<Cell> cells;
    juce::Viewport view;
    juce::MidiKeyboardComponent keyboard;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::uint32 saidAt = 0; int lastNote = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NfEditor)
};
