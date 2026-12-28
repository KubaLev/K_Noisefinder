#include "Editor.h"

namespace
{
    const juce::Colour back(0xff101012), card(0xff1a1a1c), lit(0xff323236), light(0xffededed), mid(0xffc4c4c8), dim(0xff97979d);
    const char* const padNames[] = { "Kick", "Rim", "Snare", "Clap", "Snare 2", "Low tom", "Closed hat", "Mid tom", "Short hat", "High tom", "Open hat", "Knock", "Bell", "Crash", "Raw hit", "Ride",
        "Splash", "Dark splash", "Stack", "Mini china", "Thin crash", "Vintage crash", "Crash with holes", "Bell crash", "Bright crash", "Dark crash", "Sizzle crash", "China", "Rock crash", "Big dark crash", "Orchestral crash", "Crash ride" };
    struct Place { int page, number; const char* name; };
    const char* const pageNames[] = { "Sound", "Envelope", "Filter and pitch", "Movement", "Layers and timing" };
    const Place places[] = {
        { 0, 1, "Real to processed" }, { 0, 2, "Length" }, { 0, 3, "Tone" }, { 0, 4, "Tape" }, { 0, 5, "Smear" }, { 0, 47, "Ambience" }, { 0, 6, "Variation" },
        { 0, 9, "Volume" }, { 0, 10, "Tune" }, { 0, 49, "Octave" }, { 0, 7, "Glide" }, { 0, 43, "Velocity" }, { 0, 8, "One note at a time" },
        { 1, 11, "Attack" }, { 1, 12, "Decay" }, { 1, 13, "Hold" }, { 1, 14, "Release" }, { 1, 57, "Peak" }, { 1, 15, "Attack curve" }, { 1, 16, "Decay curve" }, { 1, 17, "Release curve" },
        { 2, 25, "Filter amount" }, { 2, 18, "Filter attack" }, { 2, 19, "Filter decay" }, { 2, 20, "Filter hold" }, { 2, 21, "Filter release" }, { 2, 58, "Filter peak" }, { 2, 22, "Filter attack curve" }, { 2, 23, "Filter decay curve" }, { 2, 24, "Filter release curve" },
        { 2, 26, "Pitch amount" }, { 2, 50, "Pitch attack" }, { 2, 51, "Pitch decay" }, { 2, 52, "Pitch hold" }, { 2, 53, "Pitch release" }, { 2, 59, "Pitch peak" }, { 2, 54, "Pitch attack curve" }, { 2, 55, "Pitch decay curve" }, { 2, 56, "Pitch release curve" },
        { 3, 33, "Vibrato" }, { 3, 36, "Vibrato speed" }, { 3, 32, "Tremolo" }, { 3, 35, "Tremolo speed" }, { 3, 31, "Blend" }, { 3, 34, "Blend speed" }, { 3, 60, "Riser length" },
        { 4, 27, "Layer 1" }, { 4, 28, "Layer 2" }, { 4, 29, "Layer 3" }, { 4, 30, "Layer 4" }, { 4, 44, "Detune layers" }, { 4, 45, "Intonation" }, { 4, 46, "Naturalise tuning" }, { 4, 37, "Quantise strength" }, { 4, 41, "Quantise to" } };

    juce::String noteText(int n)
    {
        switch (n)
        {
            case 1:  return "Load a sound first.";
            case 2:  return "That sound is silent, so nothing was loaded.";
            case 13: return "Nothing to go back to yet.";
            case 17: return "Nothing to undo.";
            case 18: return "Nothing to redo.";
            default: return {};
        }
    }
    juce::String unit(const juce::String& label)
    {
        return label.contains("(%)") ? "%" : label.contains("(ms)") ? " ms" : label.contains("(dB)") ? " dB" : label.contains("semitones") ? " st" : label.contains("cents") ? " ct" : label.contains("a second") ? " Hz" : "";
    }
}

NfLook::NfLook()
{
    setColour(juce::ComboBox::backgroundColourId, card); setColour(juce::ComboBox::outlineColourId, lit); setColour(juce::ComboBox::textColourId, light); setColour(juce::ComboBox::arrowColourId, dim);
    setColour(juce::PopupMenu::backgroundColourId, card); setColour(juce::PopupMenu::textColourId, light); setColour(juce::PopupMenu::highlightedBackgroundColourId, lit); setColour(juce::PopupMenu::headerTextColourId, dim);
    setColour(juce::TextButton::textColourOffId, light); setColour(juce::TextButton::textColourOnId, light);
    setColour(juce::Slider::textBoxTextColourId, light); setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::TextEditor::backgroundColourId, card); setColour(juce::TextEditor::textColourId, light);
    setColour(juce::TooltipWindow::backgroundColourId, lit); setColour(juce::TooltipWindow::textColourId, light); setColour(juce::TooltipWindow::outlineColourId, lit);
}

void NfLook::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float at, float from, float to, juce::Slider& s)
{
    const float r = (float) juce::jmin(w, h) * 0.5f - 4.0f, cx = (float) x + (float) w * 0.5f, cy = (float) y + (float) h * 0.5f, a = from + at * (to - from);
    const bool two = s.getMinimum() < 0 && s.getMaximum() > 0;
    const float zero = two ? from + (float) s.valueToProportionOfLength(0) * (to - from) : from;
    juce::Path ring, value;
    ring.addCentredArc(cx, cy, r, r, 0, from, to, true); value.addCentredArc(cx, cy, r, r, 0, juce::jmin(a, zero), juce::jmax(a, zero), true);
    g.setColour(juce::Colour(0xff08080a)); g.fillEllipse(cx - r + 4, cy - r + 4, 2 * r - 8, 2 * r - 8);
    g.setColour(lit); g.strokePath(ring, juce::PathStrokeType(2.0f));
    g.setColour(s.isMouseOverOrDragging() ? light : mid); g.strokePath(value, juce::PathStrokeType(2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.drawLine(juce::Line<float>(cx + std::sin(a) * r * 0.45f, cy - std::cos(a) * r * 0.45f, cx + std::sin(a) * r * 0.75f, cy - std::cos(a) * r * 0.75f), 2.0f);
}

void NfLook::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    g.setColour(down || b.getToggleState() ? lit : over ? juce::Colour(0xff28282b) : card);
    g.fillRoundedRectangle(b.getLocalBounds().toFloat().reduced(0.5f), 6.0f);
}

NfEditor::Cell::Cell(NfProcessor::Knob& k, const juce::String& name)
{
    const auto whole = k.param->getName(100);
    label.setText(name, juce::dontSendNotification); label.setJustificationType(juce::Justification::centred);
    label.setFont(juce::FontOptions(12.5f)); label.setColour(juce::Label::textColourId, dim); label.setMinimumHorizontalScale(0.75f); label.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(label);
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*>(k.param))
    {
        menu.addItemList(c->choices, 1); menu.setTitle(whole); menu.setTooltip(whole);
        chosen.reset(new juce::ComboBoxParameterAttachment(*k.param, menu));
        addAndMakeVisible(menu);
        return;
    }
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 84, 18);
    slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack); slider.setColour(juce::Slider::textBoxTextColourId, mid);
    slider.setTitle(whole); slider.setTooltip(whole);
    joined.reset(new juce::SliderParameterAttachment(*k.param, slider));
    const auto u = unit(whole); const int places_ = k.step >= 1 ? 0 : k.step < 0.05 ? 2 : k.hi >= 1000 ? 0 : 1;
    slider.textFromValueFunction = [u, places_](double v) { if (std::abs(v) < 0.5 * std::pow(10.0, -places_)) v = 0; return (places_ ? juce::String(v, places_) : juce::String(juce::roundToInt(v))) + u; };
    slider.updateText();
    slider.setDoubleClickReturnValue(true, k.param->convertFrom0to1(k.param->getDefaultValue()));
    addAndMakeVisible(slider);
}

void NfEditor::Cell::resized()
{
    auto r = getLocalBounds().reduced(3);
    label.setBounds(r.removeFromTop(18));
    slider.setBounds(r);
    menu.setBounds(r.withSizeKeepingCentre(juce::jmin(112, r.getWidth()), 26));
}

void NfEditor::Wave::paint(juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour(ed.over ? lit : card); g.fillRoundedRectangle(r, 8.0f);
    if (! ed.now.sound)
    {
        g.setColour(light); g.setFont(juce::FontOptions(17.0f)); g.drawText(ed.over ? "Let go to load it" : "Drop a recording here, or click to pick one", r.withTrimmedBottom(r.getHeight() * 0.42f), juce::Justification::centredBottom);
        g.setColour(dim); g.setFont(juce::FontOptions(13.0f)); g.drawText("Any noise works: a voice note, a door, a video's sound saved as WAV or MP3. It uses the first 20 seconds.", r.withTrimmedTop(r.getHeight() * 0.62f), juce::Justification::centredTop);
        return;
    }
    const int n = (int) ed.shape.size(); const float m = r.getCentreY() + 8.0f, tall = r.getHeight() * 0.5f - 18.0f;
    g.setColour(ed.over ? light : juce::Colour(0xff8c8c92));
    for (int x = 0; n > 0 && x < getWidth() - 24; ++x) { const float v = juce::jmax(0.5f, ed.shape[(size_t) juce::jlimit(0, n - 1, x * n / juce::jmax(1, getWidth() - 24))] * tall); g.fillRect((float) x + 12.0f, m - v, 1.0f, 2 * v); }
    g.setColour(light); g.setFont(juce::FontOptions(13.0f)); g.drawText(ed.over ? "Let go to load this one instead" : ed.now.name, getLocalBounds().reduced(12, 6).removeFromTop(18), juce::Justification::centredLeft);
}

juce::Rectangle<int> NfEditor::Pads::place(int i) const
{
    const int w = getWidth() / 8, h = getHeight() / 2;
    return juce::Rectangle<int>((i % 8) * w, (1 - i / 8) * h, w, h).reduced(3);
}

void NfEditor::Pads::paint(juce::Graphics& g)
{
    for (int i = 0; i < 16; ++i)
    {
        const auto r = place(i); const bool ready = ed.now.padReady[i], on = ed.nf.keys.isNoteOnForChannels(0xffff, 36 + i);
        g.setColour(on ? mid : card); g.fillRoundedRectangle(r.toFloat(), 7.0f);
        g.setColour(on ? back : dim); g.setFont(juce::FontOptions(11.0f)); g.drawText(juce::String(36 + i), r.reduced(8, 5), juce::Justification::topLeft);
        g.setColour(on ? back : ready ? light : dim); g.setFont(juce::FontOptions(13.0f));
        g.drawFittedText(ready ? padNames[juce::jlimit(0, 31, ed.now.pad[i])] : "...", r.reduced(8, 5), juce::Justification::bottomLeft, 1, 0.75f);
    }
}

void NfEditor::Pads::mouseDown(const juce::MouseEvent& m)
{
    let();
    for (int i = 0; i < 16; ++i) if (place(i).contains(m.getPosition())) { held = 36 + i; ed.nf.keys.noteOn(1, held, 0.8f); }
    repaint();
}
void NfEditor::Pads::let() { if (held >= 0) ed.nf.keys.noteOff(1, held, 0.0f); held = -1; repaint(); }

NfEditor::NfEditor(NfProcessor& p) : AudioProcessorEditor(p), nf(p), wave(*this), pads(*this), keyboard(p.keys, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel(&skin);
    for (auto* c : std::initializer_list<juce::Component*> { &wave, &open, &kinds, &note, &keyboard }) addAndMakeVisible(c);
    addChildComponent(pads);
    open.onClick = [this] { pick(); };
    kinds.setTitle("Sound type"); kinds.setTooltip("What the recording is turned into");
    auto kit = [](int k) { return k == 7 || k == 8 || k == 11; };
    kinds.addSectionHeading("Sounds"); for (int k = 0; k < NfEngine::kindCount; ++k) if (! kit(k)) kinds.addItem(NfEngine::kindNames[k], k + 1);
    kinds.addSectionHeading("Drum pads"); for (int k = 0; k < NfEngine::kindCount; ++k) if (kit(k)) kinds.addItem(NfEngine::kindNames[k], k + 1);
    kinds.onChange = [this] { if (kinds.getSelectedId() < 1) return; if (nf.look().sound) nf.press(&NfEngine::v_rq_kind, kinds.getSelectedId()); else say(noteText(1)); };
    struct B { const char* text; double NfEngine::* wish; const char* tip; };
    const B bs[] = { { "Mega surprise me", &NfEngine::v_rq_mega, "Changes everything: a new sound from the same recording" }, { "Surprise me", &NfEngine::v_rq_sur, "Picks other moments of the recording" }, { "Back", &NfEngine::v_rq_back, "The sound before the last surprise" },
                     { "Auto", &NfEngine::v_rq_auto, "Finds the best moments for this sound type" }, { "Undo", &NfEngine::v_rq_undo, "" }, { "Redo", &NfEngine::v_rq_redo, "" } };
    for (auto& b : bs)
    {
        auto* t = buttons.add(new juce::TextButton(b.text)); t->setTooltip(b.tip);
        const auto wish = b.wish;
        t->onClick = [this, wish] { if (nf.look().sound) nf.press(wish); else say(noteText(1)); };
        addAndMakeVisible(t);
    }
    for (int i = 0; i < 5; ++i)
    {
        auto* t = tabs.add(new juce::TextButton(pageNames[i])); t->onClick = [this, i] { showPage(i); }; addAndMakeVisible(t);
    }
    note.setColour(juce::Label::textColourId, mid); note.setFont(juce::FontOptions(13.0f)); note.setMinimumHorizontalScale(0.8f);
    juce::Array<int> placed;
    auto put = [&](NfProcessor::Knob* k, int pg, const juce::String& t) { cellPage.add(pg); addChildComponent(cells.add(new Cell(*k, t))); placed.add(k->number); };
    for (auto& q : places) for (auto* k : nf.knobs) if (k->number == q.number) put(k, q.page, q.name);
    for (auto* k : nf.knobs) if (! placed.contains(k->number) && k->number != 48) put(k, 4, k->param->getName(40));       // a knob a newer NoiseFinder brings is never lost. 48: the kind of tape is always Tape in new sounds
    keyboard.setAvailableRange(36, 96); keyboard.setOctaveForMiddleC(4);
    keyboard.setColour(juce::MidiKeyboardComponent::keyDownOverlayColourId, juce::Colour(0xff8c8c92)); keyboard.setColour(juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, juce::Colour(0x408c8c92));
    kinds.setTextWhenNothingSelected("Sound type");
    setResizable(true, true);
    setResizeLimits(860, 620, 1600, 1200);
    setSize(980, 700);
    showPage(0);
    startTimerHz(12);
    timerCallback();
}

NfEditor::~NfEditor() { stopTimer(); pads.let(); setLookAndFeel(nullptr); }

void NfEditor::showPage(int p)
{
    page = p;
    for (int i = 0; i < tabs.size(); ++i) tabs[i]->setToggleState(i == p, juce::dontSendNotification);
    for (int i = 0; i < cells.size(); ++i) cells[i]->setVisible(cellPage[i] == p);
    resized();
}

void NfEditor::paint(juce::Graphics& g)
{
    g.fillAll(back);
    g.setColour(light); g.setFont(juce::FontOptions(18.0f, juce::Font::bold));
    g.drawText("K_Noisefinder", 18, 8, 160, 28, juce::Justification::centredLeft);
}

void NfEditor::resized()
{
    auto r = getLocalBounds().reduced(16, 8);
    auto top = r.removeFromTop(28); top.removeFromLeft(170); note.setBounds(top);
    r.removeFromTop(6);
    wave.setBounds(r.removeFromTop(juce::jmax(110, getHeight() / 6)));
    r.removeFromTop(8);
    auto row = r.removeFromTop(32);
    open.setBounds(row.removeFromLeft(110)); row.removeFromLeft(8);
    kinds.setBounds(row.removeFromLeft(170));
    const int wide[] = { 142, 104, 58, 58, 58, 58 };
    for (int i = 0; i < buttons.size(); ++i) { row.removeFromLeft(i == 0 ? 16 : 6); buttons[i]->setBounds(row.removeFromLeft(wide[i])); }
    r.removeFromTop(12);
    auto bar = r.removeFromTop(28);
    for (auto* t : tabs) { t->setBounds(bar.removeFromLeft(juce::jmin(136, r.getWidth() / 5 - 6))); bar.removeFromLeft(6); }
    const auto low = r.removeFromBottom(juce::jmax(104, getHeight() / 7)); keyboard.setBounds(low); pads.setBounds(low); keyboard.setKeyWidth((float) low.getWidth() / 36.0f);
    r.removeFromBottom(10); r.removeFromTop(6);
    int n = 0; for (int i = 0; i < cells.size(); ++i) n += cellPage[i] == page;
    const int per = n > 14 ? 9 : 7, rows = juce::jmax(2, (n + per - 1) / per), cw = r.getWidth() / per, ch = juce::jmin(150, r.getHeight() / rows);
    for (int i = 0, k = 0; i < cells.size(); ++i) if (cellPage[i] == page) { cells[i]->setBounds(r.getX() + (k % per) * cw, r.getY() + (k / per) * ch, cw, ch); ++k; }
}

void NfEditor::pick()
{
    chooser.reset(new juce::FileChooser("Pick a recording", nf.lastFolder, nf.formats.getWildcardForAllFormats()));
    juce::Component::SafePointer<NfEditor> me(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [me](const juce::FileChooser& c)
        { if (me != nullptr && c.getResult() != juce::File()) me->load(c.getResult()); });
}

void NfEditor::load(const juce::File& f) { nf.lastFolder = f.getParentDirectory(); const auto s = nf.loadSound(f); say(s); }
void NfEditor::filesDropped(const juce::StringArray& f, int, int) { over = false; repaint(); if (! f.isEmpty()) load(juce::File(f[0])); }
void NfEditor::say(const juce::String& s) { note.setText(s, juce::dontSendNotification); saidAt = juce::Time::getMillisecondCounter(); }

void NfEditor::timerCallback()
{
    const auto k = nf.look();
    const bool redraw = k.sound != now.sound || k.name != now.name || k.version != shapeOf;
    now = k;
    if (k.version != shapeOf) { shapeOf = k.version; shape = nf.shape(900); }
    if (redraw) wave.repaint();
    if (! kinds.isPopupActive()) kinds.setSelectedId(k.sound ? k.kind + 1 : 0, juce::dontSendNotification);
    if (pads.isVisible() != k.pads) { if (! k.pads) pads.let(); pads.setVisible(k.pads); keyboard.setVisible(! k.pads); }
    if (k.pads) pads.repaint();
    if (noteText(k.note).isNotEmpty()) say(noteText(k.note));
    const juce::String work("Working on the sound..."), making("Making the pads...");
    const bool old = note.getText() == work || note.getText() == making;
    if (k.busy && (old || note.getText().isEmpty())) note.setText(k.pads ? making : work, juce::dontSendNotification);
    else if (! k.busy && (old || juce::Time::getMillisecondCounter() - saidAt > 9000)) note.setText({}, juce::dontSendNotification);
}
