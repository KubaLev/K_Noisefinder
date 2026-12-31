// Drives the plugin's own code from a list of orders, one a line, and writes the sound as raw floats, left then right for each block:
//   rate n | load file | press kind n | press sur | knob id value | midi offset status d1 d2 | time playing bpm beat | run blocks size | reopen
#include "Editor.h"
#include <iostream>
#include <fstream>
#include <sstream>
struct Head : juce::AudioPlayHead
{
    bool on = false; double bpm = 120, beat = 0;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm(bpm); p.setPpqPosition(beat); p.setIsPlaying(on); p.setTimeSignature(TimeSignature { 4, 4 }); return p; }
};
static void wait(int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil(ms); }
static void point(NfEditor* e, float x, float y, int b, int what)
{
    const float k = (float) e->getWidth() / 960; const juce::Point<float> at(x * k, y * k); auto src = juce::Desktop::getInstance().getMainMouseSource();
    const juce::ModifierKeys m(((b & 1) ? juce::ModifierKeys::leftButtonModifier : 0) | ((b & 2) ? juce::ModifierKeys::rightButtonModifier : 0) | ((b & 4) ? juce::ModifierKeys::ctrlModifier : 0));
    const juce::MouseEvent v(src, at, m, 0, 0, 0, 0, 0, e, e, juce::Time(), at, juce::Time(), 1, false);
    if (what == 0) e->mouseDown(v); else if (what == 1) e->mouseUp(v); else if (what == 2) e->mouseDrag(v); else e->mouseMove(v);
}
int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::ifstream in(argv[1]); std::ofstream out(argv[2], std::ios::binary);
    auto p = std::make_unique<NfProcessor>(); Head head; double rate = 48000; juce::MidiBuffer midi; std::string line; juce::ignoreUnused(argc); std::unique_ptr<NfEditor> ed;
    while (std::getline(in, line))
    {
        std::istringstream s(line); std::string w; s >> w;
        if (w == "rate") { s >> rate; p->setPlayHead(&head); p->prepareToPlay(rate, 512); }
        else if (w == "load") { std::string f; std::getline(s, f); auto e = p->loadSound(juce::File::getCurrentWorkingDirectory().getChildFile(juce::String(f.substr(1)))); if (e.isNotEmpty()) std::cout << "load: " << e << "\n"; }
        else if (w == "press")
        {
            std::string k; int n = 1; s >> k >> n;
            p->press(k == "kind" ? &NfEngine::v_rq_kind : k == "sur" ? &NfEngine::v_rq_sur : k == "mega" ? &NfEngine::v_rq_mega : k == "back" ? &NfEngine::v_rq_back : k == "undo" ? &NfEngine::v_rq_undo : &NfEngine::v_rq_auto, k == "kind" ? n : 1);
        }
        else if (w == "knob") { std::string id; float v; s >> id >> v; for (auto* k : p->knobs) if (juce::String(NfEngine::sliders[0].id).isNotEmpty() && dynamic_cast<juce::AudioProcessorParameterWithID*>(k->param)->paramID == juce::String(id)) k->param->setValueNotifyingHost(k->param->convertTo0to1(v)); }
        else if (w == "midi") { int o, a, b, c; s >> o >> a >> b >> c; midi.addEvent(juce::MidiMessage(a, b, c), o); }
        else if (w == "time") s >> head.on >> head.bpm >> head.beat;
        else if (w == "run")
        {
            int n, size; s >> n >> size; juce::AudioBuffer<float> b(2, size);
            for (int i = 0; i < n; ++i)
            {
                p->processBlock(b, midi); midi.clear();
                for (int c = 0; c < 2; ++c) out.write((const char*) b.getReadPointer(c), size * 4);
                if (head.on) head.beat += size * head.bpm / 60 / rate;
            }
        }
        else if (w == "idle") { int ms = 0; s >> ms; juce::MessageManager::getInstance()->runDispatchLoopUntil(ms); auto& n = p->engine(); std::cout << "idle: sound " << (n.v_nsnd > 0) << " busy " << (n.v_working != 0 || n.v_stg_ready != 0) << " kind " << NfEngine::kindNames[(int) n.v_kind] << "\n"; }      // no audio from the host at all
        // the window: window <width> <height> | click x y [2 = right, 4 = finely] | twice x y | drag x y x2 y2 | wheel x y n | hover x y | answer n (to the next menu) | name ok text | picture file | close. Places as on the 960 x 640 front
        else if (w == "window") { int wide = 960, high = 640; s >> wide >> high; ed.reset(dynamic_cast<NfEditor*>(p->createEditor())); ed->setSize(wide, high); p->helperOn = true; wait(400); }
        else if (w == "close") ed.reset();
        // the four parameters outside the window: helper | outside x_sound 11 | asks x_sound a text | list | until <ms> (audio runs until Surprise reads Ready and all is still)
        else if (w == "helper") p->helperOn = true;
        else if (w == "reset") p->reset();
        else if (w == "pads") { std::cout << "pads:"; for (int i = 0; i < 128; ++i) if (auto x = p->getNameForMidiNoteNumber(i, 1)) std::cout << " " << i << "=" << *x << ";"; std::cout << "\n"; }
        else if (w == "loudest") { int ms; s >> ms; juce::AudioBuffer<float> b(2, 512); double top = 0, slow = 0; for (int i = 0; i < (int) (ms * rate / 512000); ++i) { const auto t = juce::Time::getMillisecondCounterHiRes(); p->processBlock(b, midi); midi.clear(); slow = juce::jmax(slow, juce::Time::getMillisecondCounterHiRes() - t); top = juce::jmax(top, (double) b.getMagnitude(0, 512)); } std::cout << "loudest " << top << " slowest block " << slow << " ms\n"; }
        else if (w == "outside" || w == "asks") { std::string id, v; s >> id; std::getline(s, v); for (auto* q : { p->outSound, p->outKind, p->outPress, p->outAbout }) if (q->paramID == juce::String(id)) q->setValueNotifyingHost(w == "asks" ? q->getValueForText(juce::String(v).trim()) : q->convertTo0to1(juce::String(v).getFloatValue())); }
        else if (w == "audio") { int ms; s >> ms; juce::AudioBuffer<float> b(2, 512); double top = 0; for (const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms; juce::Time::getMillisecondCounter() < end;) { for (int i = 0; i < 6; ++i) { p->processBlock(b, midi); midi.clear(); top = juce::jmax(top, (double) b.getMagnitude(0, 512)); } wait(10); } std::cout << "audio: loudest " << top << "\n"; }
        else if (w == "list") { std::cout << "list:"; for (auto* q : { p->outSound, p->outKind, p->outPress, p->outAbout }) std::cout << " | " << q->getName(64) << " = " << q->getText(q->getValue(), 0); std::cout << " | kind " << p->engine().v_kind << " sound " << p->engine().v_nsnd << " parameters " << p->getParameters().size() << "\n"; }
        else if (w == "texts") { for (int i = 0; i <= NfProcessor::places; ++i) std::cout << "text " << p->outSound->getText(p->outSound->convertTo0to1((float) i), 128) << "\n"; }
        else if (w == "click" || w == "twice") { float x, y; int b = 1; s >> x >> y >> b; for (int i = 0; i < (w == "twice" ? 2 : 1); ++i) { point(ed.get(), x, y, b, 0); wait(40); point(ed.get(), x, y, b, 1); wait(40); } wait(120); }
        else if (w == "drag") { float x, y, x2, y2; s >> x >> y >> x2 >> y2; point(ed.get(), x, y, 1, 0); wait(40); for (int i = 1; i <= 8; ++i) { point(ed.get(), x + (x2 - x) * (float) i / 8, y + (y2 - y) * (float) i / 8, 1, 2); wait(40); } point(ed.get(), x2, y2, 1, 1); wait(120); }
        else if (w == "hover") { float x, y; s >> x >> y; point(ed.get(), x, y, 0, 3); wait(100); }
        else if (w == "wheel") { float x, y, n; s >> x >> y >> n; const float k = (float) ed->getWidth() / 960; auto src = juce::Desktop::getInstance().getMainMouseSource(); const juce::Point<float> at(x * k, y * k); juce::MouseWheelDetails d; d.deltaX = 0; d.deltaY = n; d.isReversed = d.isSmooth = d.isInertial = false; ed->mouseWheelMove(juce::MouseEvent(src, at, {}, 0, 0, 0, 0, 0, ed.get(), ed.get(), juce::Time(), at, juce::Time(), 1, false), d); wait(120); }
        else if (w == "answer") { int n; s >> n; ed->answers.push_back(n); }
        else if (w == "menu") std::cout << "menu: " << ed->lastMenu << "\n";
        else if (w == "news") std::cout << "news: menu " << ed->lastMenu << ", opened " << ed->opened << "\n";
        else if (w == "drop") { std::string f; std::getline(s, f); ed->filesDropped(juce::StringArray(juce::File::getCurrentWorkingDirectory().getChildFile(juce::String(f.substr(1))).getFullPathName()), 1, 1); wait(200); }
        else if (w == "wait") { int ms; s >> ms; wait(ms); }
        else if (w == "say") { std::cout << "window: "; for (auto* c : ed->getChildren()) if (! dynamic_cast<juce::ResizableCornerComponent*>(c)) std::cout << "[box] "; std::cout << "note " << p->engine().v_note_n << ", slowest picture " << ed->slowest.load() << " ms, engine held " << p->frameSum / juce::jmax(1, p->frames) << " ms, at most " << p->frameMost << ", drawings " << p->frames << "\n"; ed->slowest = 0; p->frames = 0; p->frameSum = p->frameMost = 0; }
        else if (w == "name") { bool ok; std::string t; s >> ok; std::getline(s, t); auto open = [&] { for (auto* c : ed->getChildren()) for (auto* q : c->getChildren()) if (dynamic_cast<juce::TextEditor*>(q)) return true; return false; }; for (int i = 0; i < 100 && ! open(); ++i) wait(100);      // a slow Mac opens the box a little later
            for (auto* c : ed->getChildren()) for (auto* q : c->getChildren()) { if (auto* e = dynamic_cast<juce::TextEditor*>(q)) if (t.size() > 1) e->setText(juce::String(t.substr(1))); } juce::TextButton* hit = nullptr; for (auto* c : ed->getChildren()) for (auto* q : c->getChildren()) if (auto* b = dynamic_cast<juce::TextButton*>(q)) if (b->getButtonText() == (ok ? "Save" : "Cancel")) hit = b; std::cout << "name box: " << (hit != nullptr) << "\n"; if (hit) hit->triggerClick(); wait(300); }
        else if (w == "picture")
        {
            std::string f; float k = 1; s >> f >> k;
            for (int i = 0; i < 2; ++i) { ed->createComponentSnapshot(ed->getLocalBounds(), true, k); wait(300); }         // the second one is painted at that size
            auto pic = ed->createComponentSnapshot(ed->getLocalBounds(), true, k); juce::File o_(juce::File::getCurrentWorkingDirectory().getChildFile(juce::String(f))); o_.deleteFile(); juce::FileOutputStream o(o_); juce::PNGImageFormat().writeImageToStream(pic, o);
        }
        else if (w == "junk")        // a damaged song: every piece of a real one, cut short or scribbled on
        {
            juce::MemoryBlock m; p->getStateInformation(m); juce::Random r(7); int tries = 0; s >> tries;
            for (int i = 0; i < tries; ++i)
            {
                juce::MemoryBlock j(m); if (i % 3 == 0) j.setSize((size_t) r.nextInt((int) m.getSize()));
                for (int c = r.nextInt(60); --c >= 0 && j.getSize() > 0;) j[(size_t) r.nextInt(i % 2 ? juce::jmin(3000, (int) j.getSize()) : (int) j.getSize())] = (char) r.nextInt(256);
                p->setStateInformation(j.getData(), (int) j.getSize()); juce::AudioBuffer<float> b(2, 512); midi.addEvent(juce::MidiMessage::noteOn(1, 36 + i % 40, 0.8f), 0);
                for (int c = 0; c < 20; ++c) { p->processBlock(b, midi); midi.clear(); }
            }
            p->setStateInformation(m.getData(), (int) m.getSize()); std::cout << "junk " << tries << " survived\n";
        }
        else if (w == "save") { std::string f; s >> f; juce::MemoryBlock m; p->getStateInformation(m); auto o = juce::File::getCurrentWorkingDirectory().getChildFile(juce::String(f)); o.replaceWithData(m.getData(), m.getSize()); }
        else if (w == "offline") { int on = 1; s >> on; p->setNonRealtime(on != 0); }
        else if (w == "open") { std::string f; s >> f; juce::MemoryBlock m; juce::File::getCurrentWorkingDirectory().getChildFile(juce::String(f)).loadFileAsData(m); p->setStateInformation(m.getData(), (int) m.getSize()); }
        else if (w == "settle") { juce::AudioBuffer<float> b(2, 512); const auto a = juce::Time::getMillisecondCounter(); wait(150); while (! p->allDone() && juce::Time::getMillisecondCounter() - a < 90000) { for (int i = 0; i < 6; ++i) { p->processBlock(b, midi); midi.clear(); } wait(10); } wait(150); std::cout << "settled after " << (int) (juce::Time::getMillisecondCounter() - a) << " ms\n"; }
        else if (w == "seed") { unsigned z; s >> z; p->engine().seed(z); }
        else if (w == "turned") juce::MessageManager::getInstance()->runDispatchLoopUntil(120);      // the timer shows what the engine turned
        else if (w == "show") { std::string f; s >> f; std::ofstream o(f, std::ios::binary); o.write((const char*) p->engine().M, 8L * p->engine().memN); std::string v; while (s >> v) if (auto* q = p->engine().find(v.c_str())) std::cout << "show " << v << " " << juce::String(*q, 12) << "\n"; }
        else if (w == "reopen") { juce::MemoryBlock m; p->getStateInformation(m); ed.reset(); p = std::make_unique<NfProcessor>(); p->setPlayHead(&head); p->prepareToPlay(rate, 512); p->setStateInformation(m.getData(), (int) m.getSize()); std::cout << "state " << m.getSize() << "\n"; }
    }
    for (auto* k : p->knobs) std::cout << dynamic_cast<juce::AudioProcessorParameterWithID*>(k->param)->paramID << " " << k->param->convertFrom0to1(k->param->getValue()) << " " << k->engine.load() << "\n";
    ed.reset();
    return 0;
}
