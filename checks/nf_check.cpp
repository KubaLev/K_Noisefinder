// Drives the plugin's own code from a list of orders, one a line, and writes the sound as raw floats, left then right for each block:
//   rate n | load file | press kind n | press sur | knob id value | midi offset status d1 d2 | time playing bpm beat | run blocks size | reopen
#include "Processor.h"
#include <iostream>
#include <fstream>
#include <sstream>
struct Head : juce::AudioPlayHead
{
    bool on = false; double bpm = 120, beat = 0;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm(bpm); p.setPpqPosition(beat); p.setIsPlaying(on); p.setTimeSignature(TimeSignature { 4, 4 }); return p; }
};
int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::ifstream in(argv[1]); std::ofstream out(argv[2], std::ios::binary);
    auto p = std::make_unique<NfProcessor>(); Head head; double rate = 48000; juce::MidiBuffer midi; std::string line; juce::ignoreUnused(argc);
    while (std::getline(in, line))
    {
        std::istringstream s(line); std::string w; s >> w;
        if (w == "rate") { s >> rate; p->setPlayHead(&head); p->prepareToPlay(rate, 512); }
        else if (w == "load") { std::string f; std::getline(s, f); auto e = p->loadSound(juce::File(f.substr(1))); if (e.isNotEmpty()) std::cout << "load: " << e << "\n"; }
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
        else if (w == "turned") juce::MessageManager::getInstance()->runDispatchLoopUntil(120);      // the timer shows what the engine turned
        else if (w == "show") { std::string f; s >> f; std::ofstream o(f, std::ios::binary); o.write((const char*) p->engine().M, 8L * p->engine().memN); std::string v; while (s >> v) if (auto* q = p->engine().find(v.c_str())) std::cout << "show " << v << " " << juce::String(*q, 12) << "\n"; }
        else if (w == "reopen") { juce::MemoryBlock m; p->getStateInformation(m); p = std::make_unique<NfProcessor>(); p->setPlayHead(&head); p->prepareToPlay(rate, 512); p->setStateInformation(m.getData(), (int) m.getSize()); std::cout << "state " << m.getSize() << "\n"; }
    }
    for (auto* k : p->knobs) std::cout << dynamic_cast<juce::AudioProcessorParameterWithID*>(k->param)->paramID << " " << k->param->convertFrom0to1(k->param->getValue()) << " " << k->engine.load() << "\n";
    return 0;
}
