#include "Editor.h"

class NfEditor::Box : public juce::Component
{
public:
    Box(const juce::String& t, bool ask, const juce::String& standard, std::function<void(bool, juce::String)> then) : text(t), done(std::move(then)), asks(ask)
    {
        for (auto* b : { &yes, &no })
        {
            addAndMakeVisible(b); b->setColour(juce::TextButton::buttonColourId, juce::Colour(0xff272727)); b->setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff4a4a4a)); b->setColour(juce::TextButton::textColourOffId, juce::Colour(0xffededed));
        }
        yes.setButtonText(ask ? "Save" : "OK"); no.setVisible(ask);
        yes.onClick = [this] { finish(true); }; no.onClick = [this] { finish(false); };
        if (ask)
        {
            addAndMakeVisible(name); name.setText(standard); name.setSelectAllWhenFocused(true); name.setInputRestrictions(60); name.setIndents(8, 6);
            name.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff121212)); name.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xff4a4a4a)); name.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(0xffdbf1ff)); name.setColour(juce::TextEditor::textColourId, juce::Colour(0xffededed));
            name.onReturnKey = [this] { finish(true); }; name.onEscapeKey = [this] { finish(false); };
        }
    }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colour(0xa0000000)); const auto r = area(); g.setColour(juce::Colour(0xff1a1a1a)); g.fillRoundedRectangle(r.toFloat(), 10); g.setColour(juce::Colour(0xff4a4a4a)); g.drawRoundedRectangle(r.toFloat().reduced(0.5f), 10, 1);
        g.setColour(juce::Colour(0xffededed)); g.setFont(juce::FontOptions(15.0f)); g.drawFittedText(text, r.reduced(20, 16).removeFromTop(asks ? 24 : r.getHeight() - 70), juce::Justification::topLeft, 6);
    }
    void resized() override { auto r = area().reduced(20, 16); auto b = r.removeFromBottom(30); yes.setBounds(b.removeFromRight(90)); b.removeFromRight(8); no.setBounds(b.removeFromRight(90)); name.setBounds(r.withTrimmedTop(32).removeFromTop(30)); }
    juce::TextEditor name;
private:
    juce::Rectangle<int> area() const { return getLocalBounds().withSizeKeepingCentre(juce::jmin(440, getWidth() - 40), asks ? 150 : 140); }
    void finish(bool ok) { auto f = std::move(done); done = nullptr; const auto t = name.getText(); if (f) f(ok, t); }      // this may delete the box
    juce::String text; std::function<void(bool, juce::String)> done; bool asks; juce::TextButton yes, no { "Cancel" };
};

NfEditor::NfEditor(NfProcessor& q) : AudioProcessorEditor(q), juce::Thread("K_Noisefinder window"), p(q), updates("K_Noisefinder", NF_VERSION, NfHelper::folder())
{
    look.setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff161616)); look.setColour(juce::PopupMenu::textColourId, juce::Colour(0xffededed));
    look.setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xff3a3f45)); look.setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setLookAndFeel(&look); setOpaque(true); setWantsKeyboardFocus(false);
    setResizable(true, true); getConstrainer()->setFixedAspectRatio(1.5); setResizeLimits(720, 480, 1920, 1280); setSize(960, 640);
    juce::Component::SafePointer<NfEditor> me(this);
    p.helper.window = this;
    p.helper.say = [me](const juce::String& t) { if (me == nullptr) return; me->box = std::make_unique<Box>(t, false, "", [me](bool, juce::String) { juce::MessageManager::callAsync([me] { if (me != nullptr) me->box.reset(); }); }); me->addAndMakeVisible(*me->box); me->box->setBounds(me->getLocalBounds()); };
    p.helper.askName = [me](const juce::String& t, const juce::String& standard, std::function<void(juce::String)> then)
    {
        if (me == nullptr) return;
        me->box = std::make_unique<Box>(t, true, standard, [me, then](bool ok, juce::String n) { juce::MessageManager::callAsync([me, then, ok, n] { if (me != nullptr) me->box.reset(); if (ok) then(n); }); });      // closed first: saving may have something to say
        me->addAndMakeVisible(*me->box); me->box->setBounds(me->getLocalBounds()); me->box->name.grabKeyboardFocus();
    };
    p.menu = [this](const juce::String& t, int x, int y) { return menu(t, x, y); };
    p.windowOpen(true);
    updates.changed = [me] { juce::MessageManager::callAsync([me] { if (me != nullptr) me->repaint(); }); };
    updates.look();
    startThread();
}

NfEditor::~NfEditor()
{
    juce::PopupMenu::dismissAllActiveMenus();       // Esc closes the whole window in REAPER on a Mac: a menu that was open would stay on the screen for ever
    signalThreadShouldExit(); notify(); answered.signal(); stopThread(10000);
    p.menu = nullptr; p.windowOpen(false); p.helper.say = nullptr; p.helper.askName = nullptr; p.helper.window = nullptr;
    box.reset(); setLookAndFeel(nullptr);
}

void NfEditor::resized() { wide = getWidth(); high = getHeight(); if (box != nullptr) box->setBounds(getLocalBounds()); }

void NfEditor::paint(juce::Graphics& g)
{
    scale = juce::jlimit(0.5f, 4.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor());
    juce::Image im; { const juce::ScopedLock sl(small); im = shown; }
    if (! im.isValid()) { g.fillAll(juce::Colour(0xff121212)); return; }
    g.drawImage(im, getLocalBounds().toFloat());
    if (updates.news()) { const auto k = (float) getWidth() / 960; g.setColour(juce::Colour(0xff9ba3ab)); g.setFont(juce::FontOptions(12.0f * k)); g.drawText("New version available", place(true).withTrimmedLeft(4 * k), juce::Justification::centredLeft, false); }
}

// a short menu of our own, beside the engine's
void NfEditor::choose(const juce::StringArray& lines, bool ticked, juce::Point<float> at, std::function<void(int)> then)
{
   #if NF_TEST
    lastMenu = (ticked ? "!" : "") + lines.joinIntoString("|"); if (! answers.empty()) { const int a = answers.front(); answers.pop_front(); then(a); return; }
   #endif
    juce::PopupMenu m; for (int i = 0; i < lines.size(); ++i) m.addItem(i + 1, lines[i], true, ticked);
    m.setLookAndFeel(&look); const auto s = localPointToGlobal(at.roundToInt()); juce::Component::SafePointer<NfEditor> me(this);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ s.x, s.y, 1, 1 }).withDeletionCheck(*this), [me, then](int r) { if (me != nullptr) then(r); });
}

bool NfEditor::corner(const juce::MouseEvent& e)
{
    if (updates.news() && place(true).contains(e.position))
        choose({ "Open the download page", "Don't look for new versions" }, false, place(true).getBottomLeft(), [this](int r)
        {
            if (r == 2) { updates.setOn(false); repaint(); }
            if (r != 1) return;
           #if NF_TEST
            opened = NfUpdates::page;
           #else
            juce::URL(NfUpdates::page).launchInDefaultBrowser();
           #endif
        });
    else if (place(false).contains(e.position))
        choose({ "Look for new versions" }, updates.on(), place(false).getBottomLeft(), [this](int r) { if (r == 1) { updates.setOn(! updates.on()); repaint(); } });
    else return false;
    return cornerHeld = true;
}

void NfEditor::mouseMove(const juce::MouseEvent& e)
{
    setMouseCursor(place(false).contains(e.position) || (updates.news() && place(true).contains(e.position)) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); mouse(e, false);
}

void NfEditor::send(NfProcessor::Mouse m)
{
    const juce::ScopedLock sl(small);
    if (! moves.empty() && moves.back().buttons == m.buttons && moves.size() > 1) { m.wheel += moves.back().wheel; moves.back() = m; }      // only the last place counts, but no click gets lost
    else moves.push_back(m);
}

void NfEditor::mouse(const juce::MouseEvent& e, bool down)
{
    const auto& k = e.mods; NfProcessor::Mouse m; m.x = e.position.x; m.y = e.position.y;
    m.buttons = (down ? (k.isPopupMenu() ? 2 : 1) : 0) | (k.isCommandDown() || k.isCtrlDown() ? 4 : 0) | (k.isShiftDown() ? 8 : 0) | (k.isAltDown() ? 16 : 0);
    send(m);
}
void NfEditor::mouseExit(const juce::MouseEvent&) { NfProcessor::Mouse m; m.x = m.y = -100; send(m); }
void NfEditor::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) { NfProcessor::Mouse m; m.x = e.position.x; m.y = e.position.y; m.wheel = (w.isReversed ? -w.deltaY : w.deltaY) * 480; m.buttons = e.mods.isShiftDown() ? 8 : 0; send(m); }

void NfEditor::filesDropped(const juce::StringArray& f, int, int) { if (f.size() > 0) p.helper.open(juce::File(f[0])); }

void NfEditor::run()
{
    { double a, b; NfPainter::measure("K", 13, a, b); }              // finding the font takes a moment the first time: not while the engine is held
    NfPainter painter; std::vector<NfDraw> list; NfProcessor::Mouse m; int lastButtons = 0;
    while (! threadShouldExit())
    {
        const auto began = juce::Time::getMillisecondCounterHiRes();
        const float s = scale.load(); const int lw = juce::jmax(1, wide.load()), lh = juce::jmax(1, high.load()); const float k = s > 0 ? s : 1.0f; const int w = juce::roundToInt((float) lw * k), h = juce::roundToInt((float) lh * k);
        {
            const juce::ScopedLock sl(small); m = now; m.wheel = 0;
            while (! moves.empty()) { const bool turn = (moves.front().buttons & 3) != (lastButtons & 3); const double wheel = m.wheel; m = moves.front(); m.wheel += wheel; moves.pop_front(); if (turn) break; }      // one press or release for each picture
            now = m; lastButtons = m.buttons;
        }
        const bool more = [&] { const juce::ScopedLock sl(small); return ! moves.empty(); }();
        m.x *= k; m.y *= k; p.frame(m, w, h, list);
       #if NF_TEST
        slowest = juce::jmax(slowest.load(), juce::Time::getMillisecondCounterHiRes() - began);
       #endif
        if (threadShouldExit()) break;
        if (painter.paint(list, w, h))
        {
            { const juce::ScopedLock sl(small); shown = painter.result(); }
            juce::Component::SafePointer<NfEditor> me(this); juce::MessageManager::callAsync([me] { if (me != nullptr) me->repaint(); });
        }
        const int spent = (int) (juce::Time::getMillisecondCounterHiRes() - began); wait(more ? 2 : juce::jmax(4, 33 - spent));
    }
}

// the REAPER way of writing a menu: | between the lines, > opens a sub menu, < is the last one in it, # can't be chosen. Lines that open a sub menu and empty ones don't count
int NfEditor::menu(const juce::String& text, int x, int y)
{
   #if NF_TEST
    lastMenu = text; if (! answers.empty()) { const int a = answers.front(); answers.pop_front(); return a; }
   #endif
    answer = 0; answered.reset(); const float k = juce::jmax(0.5f, scale.load());
    juce::Component::SafePointer<NfEditor> me(this);
    juce::MessageManager::callAsync([me, text, x, y, k]
    {
        if (me == nullptr) return;
        struct Level { juce::PopupMenu m; juce::String name; }; std::vector<Level> levels(1); int n = 0;
        auto lines = juce::StringArray::fromTokens(text, "|", ""); while (lines.size() > 0 && lines[lines.size() - 1].isEmpty()) lines.remove(lines.size() - 1);
        for (auto l : lines)
        {
            if (l.isEmpty()) { levels.back().m.addSeparator(); continue; }
            bool sub = false, last = false, grey = false; while (l.isNotEmpty() && juce::String("><#!").containsChar(l[0])) { sub = sub || l[0] == '>'; last = last || l[0] == '<'; grey = grey || l[0] == '#'; l = l.substring(1); }
            if (sub) { levels.push_back({ {}, l }); continue; }
            levels.back().m.addItem(++n, l, ! grey);
            if (last && levels.size() > 1) { auto z = levels.back(); levels.pop_back(); levels.back().m.addSubMenu(z.name, z.m); }
        }
        while (levels.size() > 1) { auto z = levels.back(); levels.pop_back(); levels.back().m.addSubMenu(z.name, z.m); }
        levels[0].m.setLookAndFeel(&me->look);
        const auto at = me->localPointToGlobal(juce::Point<int>(juce::roundToInt((float) x / k), juce::roundToInt((float) y / k)));
        levels[0].m.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ at.x, at.y, 1, 1 }).withDeletionCheck(*me), [me](int r) { if (me != nullptr) { me->answer = r; me->answered.signal(); } });
    });
    while (! threadShouldExit() && ! answered.wait(200)) {}
    const juce::ScopedLock sl(small); moves.clear(); now.buttons = 0; return threadShouldExit() ? 0 : answer.load();
}
