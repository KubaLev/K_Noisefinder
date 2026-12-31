// K_Noisefinder, the plugin around the engine: knobs, notes, the song's time, loading sounds and saving.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "nf_engine.h"
#include "Helper.h"

#ifndef NF_TEST
 #define NF_TEST 0
#endif

class NfProcessor : public juce::AudioProcessor, private juce::Timer, private NfHost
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
    const juce::String getProgramName(int) override { return "Default"; }            // Steinberg's checker wants a name
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
    void reset() override;                                          // the host stops: silence at once, nothing rings on into the next render

    // for the window (message thread)
    static const char* const cantRead;
    juce::String loadSound(const juce::File&);                      // empty when it went well, else what's wrong
    // hands a sound to the engine; false while it is still busy with the last one. Pieces: where in the file the sound comes from, in seconds
    bool stage(const std::vector<double>& sound, double soundRate, juce::String name, const juce::File& from, double wholeLength, const std::vector<std::pair<double, double>>& pieces, bool moved);
    void press(double NfEngine::* wish, double value = 1.0);        // a button: the engine does it in its next block
    // one picture of the window, as a list of what to draw (the window's own thread)
    struct Mouse { double x = 0, y = 0, wheel = 0; int buttons = 0; };
    void frame(const Mouse&, int width, int height, std::vector<NfDraw>&);
    std::function<int(const juce::String& items, int x, int y)> menu;      // set by the window: shows a menu and waits for the answer. Called without the lock
    void windowOpen(bool);
    juce::AudioFormatManager formats;

    struct Knob { int number; juce::RangedAudioParameter* param; double step, lo, hi; std::atomic<float> seen { 0.0f }; std::atomic<double> engine { 0.0 }; std::atomic<bool> telling { false }; };
    juce::OwnedArray<Knob> knobs;

    // Four parameters that are not in the window, only in the host's own list: whatever turns the host's parameters can choose a sound with them.
    // They do something only when they are turned, never when a song opens, and none of them reaches the search or the microphone.
    static constexpr int birds = 12, places = 36;                   // Sound: 0 what is loaded, 1 to 12 the birds, then the recordings under Find noises
    static juce::String birdName(int);
    juce::RangedAudioParameter *outSound = nullptr, *outKind = nullptr, *outPress = nullptr, *outAbout = nullptr;
    juce::String soundText(int) const;
    std::optional<juce::String> getNameForMidiNoteNumber(int note, int channel) override;      // the drum pads by name on the piano roll, in programs that ask for it
   #if NF_TEST
    NfEngine& engine() { return *nf; }
    int frames = 0; double frameSum = 0, frameMost = 0;               // how long the engine is held up by its window, in ms
   #endif

private:
    friend class NfHelper;
    void timerCallback() override;
    void begin();                                                   // the engine's first start, if the host hasn't given a sample rate yet
    void measure(const std::string&, int size, double& w, double& h) override;
    int choose(const std::string&, double x, double y) override;
    bool openText(const std::string&, std::vector<double>&) override;
    bool openSound(const std::string&, std::vector<float>&, int& channels, double& soundRate) override;
    void knobsToEngine(bool all);
    void step(int n, float* l, float* r);                           // one block of the engine; the lock is held
    void finishWork(double mostMilliseconds);                       // the lock is held
    void outside();                                                 // 20 times a second: what was turned from outside, one after the other
    bool rollsOrLoads() const { return soundTodo > 0 || kindTodo >= 0 || pressTodo > 0 || pressing > 0 || loadingOne || kindWaits; }
    bool quiet() const;                                             // the lock is held: nothing is being loaded or worked out
    juce::String loadedName() const;                                // the lock is held
    void openBird(int);                                             // the lock is held
    void showOutside(juce::RangedAudioParameter*, int, bool gesture = true);             // sets one of the four without anything happening
    std::atomic<int> soundSeen { 0 }, kindSeen { 0 }, pressSeen { 0 };                   // as last shown or acted on
    std::atomic<int> soundTodo { 0 }, kindTodo { -1 }, pressTodo { 0 }, pressing { 0 }, still { 0 }, since { 0 };
    std::atomic<bool> kindWaits { false }, loadingOne { false }, started { false }, startLoads { false }; juce::String chosen;
    juce::CriticalSection namesLock; juce::String nowLoaded; juce::StringArray foundNames, padNames;
    static constexpr double settleTime = 12;                        // seconds of engine time: the slowest sound type (drum pads) needs 8.5
    double owed = 0; bool fresh = false, wasRendering = false;
    std::atomic<juce::uint32> lastBlock { 0 }, lastIdle { 0 }; std::atomic<bool> window { false };
public:
    bool allDone() { const juce::ScopedLock sl(lock); return started && ! rollsOrLoads() && still > 6; }      // for the checks: nothing that was asked for from outside is still on its way
    bool helperOn = ! NF_TEST;                                      // the checks switch it on where they want it
private:
    std::unique_ptr<NfEngine> nf;
    void tablesNow();                                               // the lock is held: what a song just opened needs before its first note, in one go
    std::atomic<bool> opening { false };                            // a song state is going in while the sound runs: silence instead of holding up the host
    std::unique_ptr<NfEngine::Own> startOwn;                        // for what outside() calls: the window can be in the same part of the engine while a file is read
    std::atomic<int> states { 0 };                                  // how many song states have come
    juce::CriticalSection lock;                                     // the engine belongs to one thread at a time
    struct Wish { double NfEngine::* what; double value; };
    std::vector<Wish> wishes;
    double rate = 0;
    double beat = 0;
public:
    NfHelper helper { *this };                                      // last, so it goes first
private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NfProcessor)
};
