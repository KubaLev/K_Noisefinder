// What the REAPER version's helper script does: presets, the last sound, the microphone, and finding noises on this computer.
// Everything it writes lies in one folder of its own. Files it looks through are only read, and none of it leaves the computer.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include <map>

class NfProcessor;

class NfHelper : private juce::Thread, private juce::AudioIODeviceCallback
{
public:
    explicit NfHelper(NfProcessor&);
    ~NfHelper() override;

    static juce::File folder();                                     // where presets and lists are kept
    juce::StringArray names() const;                                // the recordings under Find noises
    bool load(int k);                                               // loads one of them, 1 is the first; false if its file has gone
    bool loading() const { return taking; }
    void forget() { ++turns; }                                      // another song state came: what is on its way doesn't go in any more
    void tick();                                                    // 20 times a second, on the message thread
    void open(const juce::File&);                                   // a file somebody chose or dropped: any kind, any length

    // set by the window while it is open; all are called on the message thread
    std::function<void(const juce::String& text)> say;
    std::function<void(const juce::String& text, const juce::String& standard, std::function<void(juce::String)>)> askName;
    juce::Component* window = nullptr;

private:
    struct Row { int k = 1; double t = 0, s = 0, a = 0, b = 0, far = 9; };                    // one sound in a recording: 1 a hit, 2 a noise, 3 a tone
    struct Found { juce::String path; double len = 0, v = 0; std::vector<Row> rows; };
    struct Known { juce::String id; double len = 0; std::vector<Row> rows; };
    struct Waiting { juce::String path, id, dir; juce::int64 changed = 0; bool downloads = false; int tier = 4, turn = 0; };
    struct Want { bool on = false, any = false; juce::String path; std::vector<Row> rows; double from = -1, wide = 20; int tries = 1, turn = 0; bool outside = false; };     // turn: see forget()

    void run() override;
    void ask(int what, int k);
    void tell(juce::String);
    void save();
    void lastSound();
    void learnt();
    void mic();
    void choose(const juce::String& title, bool folders, std::function<void(juce::File)>);
    void startSearch(const juce::File& root, bool thenRandom);
    bool randomClip(int tries);
    bool keptOut(const juce::String& path) const;                   // these two: the state is locked
    void publish();
    void show();
    void listFiles();
    void searchStep();
    void give(Want);
    void again(const Want&, const juce::String& why);
    static void collect(const juce::File& dir, const juce::StringArray& out, juce::Array<juce::File>& to, juce::Thread&);
    bool give(const Want&, const std::vector<double>&, const juce::File&, double len, const std::vector<std::pair<double, double>>&);
    std::unique_ptr<juce::AudioFormatReader> hear(const juce::File&, int rate, double longest);
    double study(juce::AudioFormatReader&, std::vector<Row>&);
    std::vector<std::pair<double, double>> partsOf(const Want&, double len, juce::AudioFormatReader&);
    void gm(std::initializer_list<std::pair<int, double>>);         // numbers for the window
    bool playing() const;

    void audioDeviceIOCallbackWithContext(const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart(juce::AudioIODevice*) override {}
    void audioDeviceStopped() override {}

    NfProcessor& p;
    juce::AudioFormatManager formats;
    double kept = 0, lastDone = 0, learntDone = 0; juce::uint32 learntAt = 0;

    std::atomic<int> turns { 1 };
    std::atomic<bool> taking { false };                             // from the wish until the sound is with the engine
    juce::CriticalSection state;                                    // everything down to `stop`
    std::vector<Found> finds;
    juce::StringArray outs;
    std::map<juce::String, Known> known;
    std::vector<std::pair<juce::String, int>> pool;                 // every file the last search listed, and how promising it is
    std::vector<Waiting> queue;
    std::map<juce::String, int> mine;
    juce::String place, lastPick; int at = 0, left = 0; juce::uint32 over = 0;
    enum { idle, listing, hearing } phase = idle;
    bool thenRandom = false; std::atomic<bool> stop { false };
    Want want;
    struct { bool on = false; std::vector<double> settings; std::vector<float> sound; double rate = 0, a = 0, b = 0, turn = 0; bool same = false; } last;
    juce::int64 lastWav = 0;                                        // the last sound's file as this instance wrote it; another instance may have written it since

    std::unique_ptr<juce::AudioDeviceManager> device;
    juce::CriticalSection micLock; std::vector<float> take, before; bool going = false; float level = 0; std::atomic<int> input { 0 }; size_t most = 0; std::vector<double> kept_; double keptRate = 0; int keptTurn = 0;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Random dice;
    JUCE_DECLARE_WEAK_REFERENCEABLE(NfHelper)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NfHelper)
};
