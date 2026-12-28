#include "Editor.h"

namespace
{
    const juce::Colour back(0xff141416), light(0xffededed), dim(0xff9a9a9e);
    juce::String noteText(int n)
    {
        switch (n)
        {
            case 1:  return "Load a sound first.";
            case 2:  return "That sound is silent, so nothing was loaded.";
            case 13: return "There's nothing to go back to yet.";
            case 17: return "There's nothing to undo yet.";
            case 18: return "There's nothing to redo.";
            default: return {};
        }
    }
}

NfEditor::Cell::Cell(NfProcessor&, NfProcessor::Knob& k)
{
    label.setText(k.param->getName(100), juce::dontSendNotification);
    label.setJustificationType(juce::Justification::centred);
    label.setFont(juce::FontOptions(12.0f));
    label.setColour(juce::Label::textColourId, dim);
    label.setMinimumHorizontalScale(0.7f);
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 90, 18);
    slider.setTitle(k.param->getName(100));
    joined.reset(new juce::SliderParameterAttachment(*k.param, slider));
    slider.setDoubleClickReturnValue(true, k.param->convertFrom0to1(k.param->getDefaultValue()));
    addAndMakeVisible(label); addAndMakeVisible(slider);
}

void NfEditor::Cell::resized()
{
    auto r = getLocalBounds().reduced(3);
    label.setBounds(r.removeFromTop(30));
    slider.setBounds(r);
}

NfEditor::NfEditor(NfProcessor& p) : AudioProcessorEditor(p), nf(p), keyboard(p.keys, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    addAndMakeVisible(open); addAndMakeVisible(kinds); addAndMakeVisible(name); addAndMakeVisible(note); addAndMakeVisible(view); addAndMakeVisible(keyboard);
    open.onClick = [this]
    {
        chooser.reset(new juce::FileChooser("Pick a recording", {}, nf.formats.getWildcardForAllFormats()));
        juce::Component::SafePointer<NfEditor> me(this);
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [me](const juce::FileChooser& c)
            { if (me != nullptr && c.getResult() != juce::File()) me->load(c.getResult()); });
    };
    for (int k = 0; k < NfEngine::kindCount; ++k) kinds.addItem(NfEngine::kindNames[k], k + 1);
    kinds.onChange = [this] { if (nf.look().sound) nf.press(&NfEngine::v_rq_kind, kinds.getSelectedId()); else say(noteText(1)); };
    struct B { const char* text; double NfEngine::* wish; };
    const B bs[] = { { "Auto", &NfEngine::v_rq_auto }, { "Surprise me", &NfEngine::v_rq_sur }, { "Mega surprise me", &NfEngine::v_rq_mega }, { "Back", &NfEngine::v_rq_back },
                     { "Undo", &NfEngine::v_rq_undo }, { "Redo", &NfEngine::v_rq_redo } };
    for (auto& b : bs)
    {
        auto* t = buttons.add(new juce::TextButton(b.text));
        const auto wish = b.wish;
        t->onClick = [this, wish] { if (nf.look().sound) nf.press(wish); else say(noteText(1)); };
        addAndMakeVisible(t);
    }
    name.setColour(juce::Label::textColourId, light); note.setColour(juce::Label::textColourId, dim);
    for (auto* k : nf.knobs) board.addAndMakeVisible(cells.add(new Cell(nf, *k)));
    view.setViewedComponent(&board, false);
    view.setScrollBarsShown(true, false);
    keyboard.setAvailableRange(24, 108);
    setResizable(true, true);
    setResizeLimits(760, 480, 1600, 1200);
    setSize(980, 680);
    startTimerHz(10);
    timerCallback();
}

NfEditor::~NfEditor() { stopTimer(); }

void NfEditor::paint(juce::Graphics& g)
{
    g.fillAll(back);
    g.setColour(light); g.setFont(juce::FontOptions(18.0f, juce::Font::bold));
    g.drawText("K_Noisefinder", 16, 8, 240, 28, juce::Justification::centredLeft);
}

void NfEditor::resized()
{
    auto r = getLocalBounds().reduced(16, 8);
    auto top = r.removeFromTop(28);
    top.removeFromLeft(230);
    name.setBounds(top);
    r.removeFromTop(6);
    auto row = r.removeFromTop(30);
    open.setBounds(row.removeFromLeft(110)); row.removeFromLeft(8);
    kinds.setBounds(row.removeFromLeft(150));
    const int wide[] = { 60, 110, 140, 60, 60, 60 };
    for (int i = 0; i < buttons.size(); ++i) { row.removeFromLeft(8); buttons[i]->setBounds(row.removeFromLeft(wide[i])); }
    note.setBounds(r.removeFromTop(26));
    keyboard.setBounds(r.removeFromBottom(72));
    r.removeFromBottom(8);
    view.setBounds(r);
    const int w = juce::jmax(100, r.getWidth() - view.getScrollBarThickness()), per = juce::jmax(4, w / 118), cw = w / per, ch = 122;
    board.setSize(w, ((cells.size() + per - 1) / per) * ch);
    for (int i = 0; i < cells.size(); ++i) cells[i]->setBounds((i % per) * cw, (i / per) * ch, cw, ch);
}

void NfEditor::load(const juce::File& f) { say(nf.loadSound(f)); }
void NfEditor::filesDropped(const juce::StringArray& f, int, int) { if (! f.isEmpty()) load(juce::File(f[0])); }
void NfEditor::say(const juce::String& s) { note.setText(s, juce::dontSendNotification); saidAt = juce::Time::getMillisecondCounter(); }

void NfEditor::timerCallback()
{
    const auto k = nf.look();
    name.setText(k.sound ? k.name : juce::String("Drop a recording here, or press Load a sound"), juce::dontSendNotification);
    if (! kinds.isPopupActive()) kinds.setSelectedId(k.kind + 1, juce::dontSendNotification);
    if (k.note != lastNote) { lastNote = k.note; if (noteText(k.note).isNotEmpty()) say(noteText(k.note)); }
    if (k.busy) note.setText("Working on the sound...", juce::dontSendNotification);
    else if (note.getText() == "Working on the sound..." || juce::Time::getMillisecondCounter() - saidAt > 9000) note.setText({}, juce::dontSendNotification);
}
