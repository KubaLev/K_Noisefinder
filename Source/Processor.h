// K_Noisefinder, the plugin around the engine: knobs, notes, the song's time, loading sounds and saving.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "nf_engine.h"

#ifndef NF_TEST
 #define NF_TEST 0
#endif

class NfProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    NfProcessor();
    ~NfProcessor() override;

    void prepareToPlay(double sampleRate, int blockSize) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "K_Noisefinder"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // for the window (message thread)
    juce::String loadSound(const juce::File&);                      // empty when it went well, else what's wrong
    void press(double NfEngine::* wish, double value = 1.0);        // a button: the engine does it in its next block
    struct Look { int kind = 0, note = 0, version = 0; bool sound = false, busy = false, pads = false; int pad[16] = {}; bool padReady[16] = {}; juce::String name; };
    Look look();
    std::vector<float> shape(int points);                           // the recording's outline, 0 to 1
    juce::File lastFolder;
    juce::MidiKeyboardState keys;
    juce::AudioFormatManager formats;

    struct Knob { int number; juce::RangedAudioParameter* param; double step, lo, hi; std::atomic<float> seen { 0.0f }; std::atomic<double> engine { 0.0 }; };
    juce::OwnedArray<Knob> knobs;
   #if NF_TEST
    NfEngine& engine() { return *nf; }
   #endif

private:
    void timerCallback() override;
    void knobsToEngine(bool all);
    void step(int n, float* l, float* r);                           // one block of the engine; the lock is held
    void finishWork(double mostMilliseconds);                       // the lock is held
    static constexpr double settleTime = 12;                        // seconds of engine time: the slowest sound type (drum pads) needs 8.5
    double owed = 0; bool fresh = false, wasRendering = false;
    std::atomic<juce::uint32> lastBlock { 0 };
    std::unique_ptr<NfEngine> nf;
    juce::CriticalSection lock;                                     // the engine belongs to one thread at a time
    struct Wish { double NfEngine::* what; double value; };
    std::vector<Wish> wishes;
    double rate = 0;
    double beat = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NfProcessor)
};
