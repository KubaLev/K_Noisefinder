#include "Processor.h"
#include "Helper.h"
#if ! JUCE_WINDOWS
 #include <sys/stat.h>
#endif
#if JUCE_WINDOWS
 #include "WindowsSound.h"
#endif
#include <set>
#if JUCE_MAC
 #include <CoreFoundation/CoreFoundation.h>
#endif

namespace
{
    constexpr double maxSeconds = 20; constexpr int fullRate = 48000, pass = 40;
    const char* const sorts[] = { "", "hit", "noise", "tone" };
    const char* const soundFiles = "*.wav;*.aif;*.aiff;*.mp3;*.m4a;*.flac;*.caf;*.opus;*.ogg;*.aac;*.amr;*.3gp;*.mp4;*.mov;*.m4v";
    juce::File home() { return juce::File::getSpecialLocation(juce::File::userHomeDirectory); }
    // written beside it first, so a full disk can't leave half a file
    bool put(const juce::File& f, const juce::String& text) { f.getParentDirectory().createDirectory(); return f.replaceWithText(text, false, false, "\n"); }
    juce::String numbers(const std::vector<double>& v) { juce::MemoryOutputStream o; o << (int) v.size() << "\n"; for (double x : v) o << juce::String(x, 9) << "\n"; return o.toUTF8(); }
    bool putWav(const juce::File& f, const std::vector<float>& s, double rate)
    {
        f.getParentDirectory().createDirectory(); juce::TemporaryFile t(f);
        {
            std::unique_ptr<juce::OutputStream> o(t.getFile().createOutputStream()); if (o == nullptr) return false;
            auto w = juce::WavAudioFormat().createWriterFor(o, juce::AudioFormatWriterOptions().withSampleRate(rate).withNumChannels(1).withBitsPerSample(32).withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
            const float* c[] = { s.data() }; if (w == nullptr || ! w->writeFromFloatArrays(c, 1, (int) s.size())) return false;
        }
        return t.overwriteTargetFileWithTemporary();
    }
    // a text as numbers, for the menus: how many letters, then the letters
    juce::String letters(juce::String s, int most)
    {
        s = s.replaceCharacters("|#!<>\t\r\n", "        "); while ((int) s.getNumBytesAsUTF8() > most) s = s.dropLastCharacters(1);
        juce::String o((int) s.getNumBytesAsUTF8()); o << "\n"; for (auto* c = s.toRawUTF8(); *c != 0; ++c) o << (int) (unsigned char) *c << "\n"; return o;
    }
    juce::int64 stamp(const juce::File& f) { return f.getLastModificationTime().toMilliseconds() * 31 + f.getSize() + 1; }
    double oct(double x) { return std::log2(juce::jmax(x, 1e-6)); }
    bool video(const juce::String& path) { return path.endsWithIgnoreCase(".mov") || path.endsWithIgnoreCase(".mp4") || path.endsWithIgnoreCase(".m4v") || path.endsWithIgnoreCase(".3gp"); }
    const double worth[] = { 1, 1, 1, 0.75, 0.6, 0.25 };
    // what counts most: 0 a folder called something with NoiseFinder, 1 WhatsApp videos, 2 other videos from a phone or camera, 3 voice notes, 4 the rest, 5 what was made rather than recorded
    int tierOf(juce::String path)
    {
        const auto h = home().getFullPathName(); if (path.startsWith(h)) path = path.substring(h.length());      // the user's own name doesn't count
        const auto l = path.replaceCharacter('\\', '/').toLowerCase(), file = l.fromLastOccurrenceOf("/", false, false), nm = file.upToLastOccurrenceOf(".", false, false), ext = file.fromLastOccurrenceOf(".", false, false), dirs = l.upToLastOccurrenceOf("/", true, false);
        if (dirs.contains("noisefinder")) return 0;
        for (const char* w : { "/k_", "/_k_", "split_by", "splice", "stems", "/samples", "sample pack", "metronome", "test tone" }) if (l.contains(w)) return 5;
        if (video(l))
        {
            if (nm.contains("whatsapp") || nm.startsWith("vid-")) return 1;
            for (const char* w : { "img_", "mvi_", "pxl_", "dji_", "vid_" }) if (nm.startsWith(w)) return 2;
            return ext == "mov" || ext == "3gp" ? 2 : 4;
        }
        const bool voice = nm.contains("whatsapp") || nm.contains("voice");
        if (l.contains("/music/") && ! voice) return 4;
        if (voice || nm.contains("recording") || nm.contains("memo") || nm.startsWith("ptt-") || nm.startsWith("aud-")) return 3;
        return ext == "m4a" || ext == "opus" || ext == "amr" || ext == "caf" ? 3 : 4;
    }
}

juce::File NfHelper::folder()
{
    if (const auto t = juce::SystemStats::getEnvironmentVariable("K_NOISEFINDER_FOLDER", {}); t.isNotEmpty()) return juce::File(t);       // for the checks
   #if JUCE_MAC
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Application Support/K_Noisefinder");
   #else
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("K_Noisefinder");
   #endif
}

static juce::String rowsText(const std::vector<int>& k, const std::vector<double>& t, const std::vector<double>& s)
{
    juce::String o; for (size_t i = 0; i < k.size(); ++i) o << k[i] << "," << juce::String(t[i], 3) << "," << juce::String(s[i], 4) << ";"; return o;
}

NfHelper::NfHelper(NfProcessor& q) : juce::Thread("K_Noisefinder helper"), p(q)
{
    formats.registerBasicFormats();
    auto rowsOf = [](const juce::String& l) { std::vector<Row> r; for (auto& x : juce::StringArray::fromTokens(l, ";", "")) { auto y = juce::StringArray::fromTokens(x, ",", ""); if (y.size() == 3 && y[0].getIntValue() >= 1 && y[0].getIntValue() <= 3) { Row o; o.k = y[0].getIntValue(); o.t = y[1].getDoubleValue(); o.s = y[2].getDoubleValue(); r.push_back(o); } } return r; };
    const auto dir = folder().getChildFile("finder"); juce::StringArray l;
    dir.getChildFile("recordings.txt").readLines(l);
    for (auto& x : l) { auto y = juce::StringArray::fromTokens(x, "\t", ""); if (y.size() == 3) { Found f; f.len = y[0].getDoubleValue(); f.rows = rowsOf(y[1]); f.path = y[2]; finds.push_back(f); } }
    l.clear(); dir.getChildFile("heard before.txt").readLines(l);
    for (auto& x : l) { auto y = juce::StringArray::fromTokens(x, "\t", ""); if (y.size() == 4) known[y[3]] = { y[0], y[1].getDoubleValue(), rowsOf(y[2]) }; }
    l.clear(); dir.getChildFile("keep out.txt").readLines(l); for (auto& x : l) if (x.isNotEmpty()) outs.add(x);
}

NfHelper::~NfHelper()
{
    if (device != nullptr) { device->removeAudioCallback(this); device.reset(); }
    signalThreadShouldExit(); notify(); stopThread(20000);
}

void NfHelper::gm(std::initializer_list<std::pair<int, double>> v) { const juce::ScopedLock sl(p.lock); for (auto& x : v) p.nf->G[x.first] = x.second; }
bool NfHelper::playing() const { const juce::ScopedLock sl(p.lock); return p.nf->v_play_state != 0 && juce::Time::getMillisecondCounter() - p.lastBlock.load() < 1000; }

void NfHelper::tell(juce::String t)
{
    juce::WeakReference<NfHelper> me(this);
    juce::MessageManager::callAsync([me, t] { if (me != nullptr && me->say) me->say(t); });
}

void NfHelper::tick()
{
    int what = -1, k = 0; bool keep = false, lastOne = false;
    juce::StringArray l; if (learntDone == 0) folder().getChildFile("learnt.txt").readLines(l);      // the first time: what Mega surprise me learnt so far
    {
        const juce::ScopedLock sl(p.lock); auto* g = p.nf->G;
        g[2] += 1; g[3] = 32;                                                   // "I'm here"
        if (learntDone == 0)
        {
            if (l.size() > 915) { for (int i = 0; i < 579; ++i) g[1397 + i] = l[i + 1].getDoubleValue(); for (int i = 0; i < 336; ++i) g[990000 + i] = l[580 + i].getDoubleValue(); }
            learntDone = 1; g[1399] = 1;
        }
        if (p.nf->v_p_want != 0) { p.nf->v_p_want = 0; what = (int) g[31]; k = (int) g[32]; g[31] = 0; }
        keep = g[20] != kept; lastOne = g[23] != g[24];
        if (g[26] != 0 && p.nf->v_lt_st == 0) g[26] = 0;                        // a hand-over that stopped halfway
    }
    if (what >= 0) ask(what, k);
    if (keep) save();
    if (lastOne) lastSound();
    learnt(); mic();
    const juce::ScopedLock sl(state);
    if (phase == idle && over != 0 && juce::Time::getMillisecondCounter() - over > 20000) { over = 0; gm({ { 33, 0 } }); }
}

// ---------- what the window asks for ----------
void NfHelper::choose(const juce::String& title, bool folders, std::function<void(juce::File)> then)
{
    chooser = std::make_unique<juce::FileChooser>(title, home().getChildFile("Downloads"), folders ? juce::String() : juce::String(soundFiles), true, false, window);
    juce::WeakReference<NfHelper> me(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode | (folders ? juce::FileBrowserComponent::canSelectDirectories : juce::FileBrowserComponent::canSelectFiles),
                         [me, then](const juce::FileChooser& c) { const auto f = c.getResult(); if (me != nullptr && f != juce::File()) then(f); });
}

void NfHelper::ask(int what, int k)
{
    if (what == 0) { choose("Choose a sound", false, [this](juce::File f) { open(f); }); return; }
    if (what == 3) { choose("Look through which folder?", true, [this](juce::File f) { startSearch(f, false); }); return; }
    if (what == 6)
    {
        choose("Keep out of which folder?", true, [this](juce::File f)
        {
            const juce::ScopedLock sl(state); const auto d = f.getFullPathName(); if (outs.contains(d)) return;
            outs.add(d);
            finds.erase(std::remove_if(finds.begin(), finds.end(), [this](const Found& x) { return keptOut(x.path); }), finds.end());
            if (phase == hearing) { queue.erase(std::remove_if(queue.begin() + juce::jmin(at, (int) queue.size()), queue.end(), [this](const Waiting& x) { return keptOut(x.path); }), queue.end()); gm({ { 35, (double) queue.size() } }); }
            publish();
        });
        return;
    }
    if (what == 2) { startSearch(home().getChildFile("Downloads"), false); return; }
    if (what == 4) { startSearch(home(), false); return; }
    juce::String gone;
    {
        const juce::ScopedLock sl(state);
        if (what == 1 && k >= 1 && k <= (int) finds.size())
        {
            const auto& x = finds[(size_t) k - 1];
            if (juce::File(x.path).existsAsFile()) { want = Want(); want.on = true; want.turn = turns; want.path = x.path; want.rows = x.rows; } else gone = "That file isn't there any more:\n" + x.path;
        }
        else if (what == 5) { stop = phase != idle; }
        else if (what == 7 && k >= 1 && k <= outs.size()) { outs.remove(k - 1); publish(); }
        else if (what == 8 && phase == idle && place.isNotEmpty()) { startSearch(juce::File(place), false); }
        else if (what == 9) { if (! randomClip(1) && phase == idle) startSearch(home().getChildFile("Downloads"), true); }
        else if (what == 12)
        {
            juce::String path; double wide, from;
            { const juce::ScopedLock l2(p.lock); auto* g = p.nf->G; std::string s; for (int i = 0; i < juce::jlimit(0, 340, (int) g[600]); ++i) s += (char) (int) g[601 + i]; path = juce::String::fromUTF8(s.data(), (int) s.size()); wide = g[941]; from = g[942]; }
            if (juce::File::isAbsolutePath(path) && juce::File(path).existsAsFile()) { want = Want(); want.on = true; want.turn = turns; want.path = path; want.from = juce::jmax(0.0, from); want.wide = juce::jlimit(0.05, maxSeconds, wide); }
            else { gone = "The recording isn't where it was, so only the loaded part can be used:\n" + path; const juce::ScopedLock l2(p.lock); p.nf->G[943] += 1; }
        }
    }
    if (gone.isNotEmpty()) tell(gone);
    startThread(juce::Thread::Priority::low); notify();
}

juce::StringArray NfHelper::names() const
{
    juce::StringArray o; const juce::ScopedLock sl(state);
    for (auto& x : finds) o.add(juce::File(x.path).getFileNameWithoutExtension() + ", " + juce::String((int) x.len / 60) + ":" + juce::String((int) x.len % 60).paddedLeft('0', 2));
    return o;
}

bool NfHelper::load(int k)
{
    {
        const juce::ScopedLock sl(state); if (k < 1 || k > (int) finds.size() || ! juce::File(finds[(size_t) k - 1].path).existsAsFile()) return false;
        want = Want(); want.on = true; want.turn = turns; want.outside = true; want.path = finds[(size_t) k - 1].path; want.rows = finds[(size_t) k - 1].rows; taking = true;
    }
    startThread(juce::Thread::Priority::low); notify(); return true;
}

void NfHelper::open(const juce::File& f)
{
    const auto wrong = p.loadSound(f);
    if (wrong.isEmpty()) return;
    if (wrong != NfProcessor::cantRead) { tell(wrong); return; }                // a video, or another kind this computer can turn into sound
    { const juce::ScopedLock sl(state); want = Want(); want.on = true; want.turn = turns; want.path = f.getFullPathName(); want.from = 0; }
    startThread(juce::Thread::Priority::low); notify();
}

// ---------- presets ----------
void NfHelper::save()
{
    struct Job { std::vector<double> settings; std::vector<float> sound; double rate = 0; }; auto j = std::make_shared<Job>(); juce::String name;
    {
        const juce::ScopedLock sl(p.lock); auto* g = p.nf->G; kept = g[20];
        const int n = juce::jlimit(0, (int) p.nf->v_smax, (int) g[21]); j->rate = std::floor(g[22] + 0.5); if (n < 1 || j->rate < 1000) return;
        j->settings.assign(g + 1000, g + 1300); if (g[200] > 0) j->settings.insert(j->settings.end(), g + 200, g + 568);
        j->sound.reserve((size_t) n); for (int i = 0; i < n; ++i) j->sound.push_back((float) g[2000 + i]);
        std::string s; for (int i = 0; i < 60 && g[100 + i] > 0; ++i) s += (char) (int) g[100 + i];
        name = juce::String::fromUTF8(s.data(), (int) s.size()); if (name.isNotEmpty()) name << " ";
        name << juce::String(NfEngine::kindNames[juce::jlimit(0, NfEngine::kindCount - 1, (int) g[1040])]).toLowerCase();
    }
    if (! askName) return;
    juce::WeakReference<NfHelper> me(this);
    askName("Name for this preset", name, [me, j, name](juce::String chosen)
    {
        if (me == nullptr) return;
        chosen = chosen.replaceCharacters("|#!<>\t\r\n", "        ").trim(); if (chosen.isEmpty()) chosen = name;
        const auto dir = folder(); int id = (int) (juce::Time::currentTimeMillis() / 1000 % 1000000000);
        while (dir.getChildFile(juce::String(id) + ".wav").exists() || dir.getChildFile(juce::String(id) + ".txt").exists()) ++id;
        juce::StringArray old; dir.getChildFile("index.txt").readLines(old); old.removeEmptyStrings(); const int count = old.size() > 0 ? old[0].getIntValue() : 0; if (old.size() > 0) old.remove(0);
        const bool ok = putWav(dir.getChildFile(juce::String(id) + ".wav"), j->sound, j->rate) && put(dir.getChildFile(juce::String(id) + ".txt"), numbers(j->settings))
                     && put(dir.getChildFile("index.txt"), juce::String(count + 1) + "\n" + juce::String(id) + "\n" + letters(chosen, 60) + old.joinIntoString("\n") + "\n");      // newest first, one number a line
        if (! ok) me->tell("The preset couldn't be saved in\n" + dir.getFullPathName());
    });
}

// a new instrument opens with the sound that was worked with last
void NfHelper::lastSound()
{
    const auto there = stamp(folder().getChildFile("last.wav"));
    {
        const juce::ScopedLock sl(state); if (last.on) return;
        const juce::ScopedLock l2(p.lock); auto* g = p.nf->G; const int n = juce::jlimit(0, (int) p.nf->v_smax, (int) g[21]); last.turn = g[23]; last.same = g[1199] == 0;
        if (last.same && (lastWav == 0 || there != lastWav)) { g[28] = -1; g[24] = g[23]; p.nf->u_lt_touch(); return; }      // another instrument wrote its own sound there: the engine hands over the whole of it again
         last.rate = std::floor(g[22] + 0.5); last.a = g[29]; last.b = g[30];
        if (n < 1 || last.rate < 1000) { g[24] = g[23]; return; }
        last.settings.assign(g + 1000, g + 1300);
        if (g[200] > 0) last.settings.insert(last.settings.end(), g + 200, g + 568);
        last.sound.clear(); last.sound.reserve((size_t) n); if (! last.same) for (int i = 0; i < n; ++i) last.sound.push_back((float) g[2000 + i]);
        last.on = true;
    }
    startThread(juce::Thread::Priority::low); notify();
}

void NfHelper::learnt()
{
    std::vector<double> v;
    {
        const juce::ScopedLock sl(p.lock); auto* g = p.nf->G; const auto now = juce::Time::getMillisecondCounter();
        if (g[1399] == learntDone) { learntAt = now; return; }
        if (now - learntAt < 3000) return;
        learntDone = g[1399]; v.assign(g + 1397, g + 1976); v.insert(v.end(), g + 990000, g + 990336);
    }
    put(folder().getChildFile("learnt.txt"), numbers(v));
}

// ---------- the microphone ----------
void NfHelper::mic()
{
    if (! kept_.empty()) { const juce::ScopedLock sl(p.lock); if (keptTurn != turns || p.stage(kept_, keptRate, {}, {}, 0, {}, false)) kept_.clear(); }      // a recording that was ready while the engine was still busy
    bool on; { const juce::ScopedLock sl(p.lock); on = p.nf->v_p_mic > 0.5; input = (int) p.nf->G[42]; }
    if (on && device == nullptr)
    {
        juce::String wrong;
       #if JUCE_MAC
        if (CFBundleGetValueForInfoDictionaryKey(CFBundleGetMainBundle(), CFSTR("NSMicrophoneUsageDescription")) == nullptr) wrong = "This program doesn't let plugins use the microphone. Record in the program and drop the file here.";      // macOS would close the program
       #endif
        if (wrong.isEmpty())
        {
            { const juce::ScopedLock sl(micLock); take.clear(); before.clear(); going = false; level = 0; most = 0; }
            device = std::make_unique<juce::AudioDeviceManager>(); wrong = device->initialise(32, 0, nullptr, true);
            if (wrong.isEmpty() && device->getCurrentAudioDevice() == nullptr) wrong = "No microphone was found.";
        }
        const juce::ScopedLock sl(p.lock);
        if (wrong.isNotEmpty()) { device.reset(); p.nf->v_p_mic = 0; tell(wrong); return; }
        { const juce::ScopedLock l2(micLock); most = (size_t) (device->getCurrentAudioDevice()->getCurrentSampleRate() * maxSeconds); take.reserve(most); before.reserve(9700); }      // the audio thread asks for no memory
        p.nf->v_mic_mine = 1; p.nf->v_rec_go = 0; p.nf->v_rec_lv = 0; device->addAudioCallback(this);
        return;
    }
    if (device == nullptr) return;
    bool full;
    { const juce::ScopedLock l2(micLock); full = going && most > 0 && take.size() >= most; const juce::ScopedLock sl(p.lock); p.nf->v_mic_mine = 1; p.nf->v_rec_go = going; p.nf->v_rec_lv = juce::jmax((double) level, p.nf->v_rec_lv * 0.8); level = 0; if (full) p.nf->v_p_mic = 0; }
    if (on && ! full) return;
    const double rate = device->getCurrentAudioDevice() != nullptr ? device->getCurrentAudioDevice()->getCurrentSampleRate() : 48000;
    device->removeAudioCallback(this); device.reset();
    std::vector<double> s; if (going) s.assign(take.begin(), take.end());
    { const juce::ScopedLock sl(p.lock); p.nf->v_mic_mine = 0; p.nf->v_rec_go = 0; if ((double) s.size() <= rate * 0.05) { p.nf->v_note_n = 3; p.nf->v_note_t = 0; return; } }
    const int dv = rate > 50000 ? (int) std::floor(rate / 44000) : 1; const double low = rate / dv;      // as with a file: a few samples joined into one
    if (dv > 1) { const size_t n = s.size() / (size_t) dv; for (size_t i = 0; i < n; ++i) { double x = 0; for (int k = 0; k < dv; ++k) x += s[i * (size_t) dv + (size_t) k]; s[i] = x / dv; } s.resize(n); }
    if (! p.stage(s, low, {}, {}, 0, {}, false)) { kept_ = s; keptRate = low; keptTurn = turns; }
}

void NfHelper::audioDeviceIOCallbackWithContext(const float* const* in, int channels, float* const* out, int outs_, int n, const juce::AudioIODeviceCallbackContext&)
{
    for (int c = 0; c < outs_; ++c) if (out[c] != nullptr) juce::FloatVectorOperations::clear(out[c], n);
    const float* x = channels > 0 ? in[juce::jlimit(0, channels - 1, input.load())] : nullptr; if (x == nullptr) return;
    const juce::ScopedLock sl(micLock);
    for (int i = 0; i < n; ++i)
    {
        level = juce::jmax(level, std::abs(x[i]));
        if (! going) { before.push_back(x[i]); if (std::abs(x[i]) > 0.01f) { going = true; take.assign(before.size() > 960 ? before.end() - 960 : before.begin(), before.end()); before.clear(); } else if (before.size() > 9600) before.erase(before.begin(), before.end() - 960); }
        else if (take.size() < most) take.push_back(x[i]);
    }
}

// ---------- finding noises ----------
bool NfHelper::keptOut(const juce::String& path) const { for (auto& o : outs) if (path.startsWith(o + juce::File::getSeparatorString())) return true; return false; }

void NfHelper::publish()                                            // the lists for the window's menu, one number a line, and the same for next time
{
    juce::MemoryOutputStream o, t; o << (int) finds.size() << "\n";
    for (auto& x : finds)
    {
        const juce::File f(x.path); auto nm = f.getFileNameWithoutExtension();
        for (const char* w : { "WhatsApp Video ", "WhatsApp Audio ", "WhatsApp Ptt " }) if (nm.startsWith(w)) nm = "WhatsApp " + nm.substring((int) strlen(w));
        while (nm.getNumBytesAsUTF8() > 36) nm = nm.dropLastCharacters(1);
        int c[4] = {}; for (auto& y : x.rows) ++c[y.k]; juce::StringArray w; for (int k = 1; k < 4; ++k) if (c[k] > 0) w.add(juce::String(c[k]) + " " + sorts[k] + (c[k] > 1 ? "s" : ""));
        o << "1\n" << letters(nm + ", " + juce::String((int) x.len / 60) + ":" + juce::String((int) x.len % 60).paddedLeft('0', 2) + ": " + w.joinIntoString(", ") + "  (" + f.getParentDirectory().getFileName() + ")", 90);
        std::vector<int> k; std::vector<double> a, b; for (auto& y : x.rows) { k.push_back(y.k); a.push_back(y.t); b.push_back(y.s); }
        t << juce::String(x.len, 2) << "\t" << rowsText(k, a, b) << "\t" << x.path << "\n";
    }
    o << outs.size() << "\n"; for (auto& x : outs) o << letters("Let back in: " + juce::File(x).getFileName(), 90);
    const auto dir = folder(); put(dir.getChildFile("finder/recordings.txt"), t.toUTF8()); put(dir.getChildFile("finder/keep out.txt"), outs.joinIntoString("\n") + "\n");
    if (! put(dir.getChildFile("finds.txt"), o.toUTF8())) tell("The list of finds couldn't be saved in\n" + dir.getFullPathName());
    gm({ { 36, (double) finds.size() } });
}

// The most varied first; two thirds videos if that many have a few different sounds; the same film saved twice counts once
void NfHelper::show()
{
    std::vector<Found> all;                                          // only this thread changes `mine` and `known`, so they are read here without keeping the window waiting
    juce::StringArray out; { const juce::ScopedLock sl(state); out = outs; }
    for (auto& m : mine) { auto k = known.find(m.first); if (k == known.end() || k->second.rows.empty() || std::any_of(out.begin(), out.end(), [&](const juce::String& x) { return m.first.startsWith(x + juce::File::getSeparatorString()); })) continue; Found f; f.path = m.first; f.len = k->second.len; f.rows = k->second.rows; for (auto& y : f.rows) f.v += juce::jmin(1.0, 0.4 + y.s); f.v *= worth[m.second]; all.push_back(f); }
    std::sort(all.begin(), all.end(), [](const Found& a, const Found& b) { return a.v != b.v ? a.v > b.v : a.path < b.path; });
    std::vector<Found> o, rest; std::set<juce::String> seen; int other = 0;
    for (auto& x : all)
    {
        const auto same = juce::String(x.len, 1) + " " + juce::String((int) x.rows.size()) + " " + juce::String(x.rows[0].t, 1); if (! seen.insert(same).second) continue;
        const bool v = video(x.path); if (o.size() < 24 && ((v && x.rows.size() > 3) || (! v && other < 8))) { o.push_back(x); other += ! v; } else rest.push_back(x);
    }
    for (auto& x : rest) if (o.size() < 24) o.push_back(x);
    { const juce::ScopedLock sl(state); o.erase(std::remove_if(o.begin(), o.end(), [this](const Found& x) { return keptOut(x.path); }), o.end()); finds = o; publish(); }
    juce::MemoryOutputStream t;
    for (auto& x : known) { std::vector<int> k; std::vector<double> a, b; for (auto& y : x.second.rows) { k.push_back(y.k); a.push_back(y.t); b.push_back(y.s); } t << x.second.id << "\t" << juce::String(x.second.len, 2) << "\t" << rowsText(k, a, b) << "\t" << x.first << "\n"; }
    put(folder().getChildFile("finder/heard before.txt"), t.toUTF8());
}

void NfHelper::startSearch(const juce::File& root, bool random)
{
    {
        const juce::ScopedLock sl(state);
        if (phase != idle) { tell("It's still looking. Stop that search first."); return; }
        place = root.getFullPathName(); phase = listing; thenRandom = random; stop = false; at = 0; over = 0;
        gm({ { 38, 0 }, { 33, 1 }, { 34, 0 }, { 35, 0 }, { 37, 0 } });
    }
    startThread(juce::Thread::Priority::low); notify();
}

bool NfHelper::randomClip(int tries)                                // any clip: a video or a voice note if there are any
{
    int best = 9; for (auto& q : pool) if (q.second < best && ! keptOut(q.first)) best = q.second;
    std::vector<juce::String> c; for (auto& q : pool) if (q.second <= juce::jmax(best, 3) && (q.first != lastPick || pool.size() == 1) && ! keptOut(q.first) && juce::File(q.first).existsAsFile()) c.push_back(q.first);
    if (c.empty()) return false;
    lastPick = c[(size_t) dice.nextInt((int) c.size())];
    if (! want.on) { want = Want(); want.on = want.any = true; want.turn = turns; want.path = lastPick; want.tries = tries; if (auto k = known.find(lastPick); k != known.end()) want.rows = k->second.rows; }
    return true;
}

// what is private, hidden or a package is not entered; the chosen folder itself always counts
void NfHelper::collect(const juce::File& dir, const juce::StringArray& out, juce::Array<juce::File>& to, juce::Thread& t)
{
    const auto library = home().getChildFile("Library").getFullPathName();
    for (const auto& e : juce::RangedDirectoryIterator(dir, false, "*", juce::File::findFilesAndDirectories))
    {
        if (t.threadShouldExit() || to.size() > 200000) return;
        const auto f = e.getFile(); const auto n = f.getFileName();
        if (n.startsWithChar('.') || f.isSymbolicLink() || n.containsIgnoreCase("private")) continue;
        if (e.isDirectory())
        {
            bool skip = f.getFullPathName() == library || out.contains(f.getFullPathName()) || f == folder(); for (const char* x : { ".photoslibrary", ".app", ".bundle", ".imovielibrary", ".fcpbundle", ".logicx", ".band" }) skip = skip || n.endsWithIgnoreCase(x);
           #if JUCE_WINDOWS
            skip = skip || n.equalsIgnoreCase("AppData") || e.isHidden();
           #endif
            if (! skip) collect(f, out, to, t);
        }
        else if (e.getFileSize() > 8192 && juce::StringArray::fromTokens(soundFiles, ";", "").contains("*" + f.getFileExtension(), true)) to.add(f);
    }
}

void NfHelper::listFiles()
{
    juce::File root; juce::StringArray out; { const juce::ScopedLock sl(state); root = juce::File(place); out = outs; }
    juce::Array<juce::File> all; collect(root, out, all, *this);
    const auto down = home().getChildFile("Downloads").getFullPathName() + juce::File::getSeparatorString();
    std::vector<Waiting> queue_; std::map<juce::String, int> mine_; std::vector<std::pair<juce::String, int>> pool_; std::set<juce::String> seen; bool any = false;      // all this takes a while with a hundred thousand files, so the window isn't kept waiting for it
    for (auto& f : all)
    {
       #if JUCE_WINDOWS
        if (nfOnlyInTheCloud(f)) continue;
       #else
        struct stat st; if (stat(f.getFullPathName().toRawUTF8(), &st) != 0 || st.st_blocks == 0) continue;       // only in the cloud: reading it would download it
       #endif
        if (threadShouldExit() || stop) break;
        const auto path = f.getFullPathName(), same = juce::String(f.getSize()) + "/" + f.getFileName(); if (! seen.insert(same).second) continue;      // the same file in two places counts once
        if (std::any_of(out.begin(), out.end(), [&](const juce::String& o) { return path.startsWith(o + juce::File::getSeparatorString()); })) continue;
        any = true;
        Waiting q; q.path = path; q.changed = f.getLastModificationTime().toMilliseconds() / 1000; q.id = juce::String(f.getSize()) + " " + juce::String(q.changed); q.dir = f.getParentDirectory().getFullPathName(); q.downloads = path.startsWith(down); q.tier = tierOf(path);
        mine_[path] = q.tier; pool_.push_back({ path, q.tier }); auto k = known.find(path); if (k == known.end() || k->second.id != q.id) queue_.push_back(q);          // heard before: it isn't opened again
    }
    // The newest first, but four from one folder before the next folder gets its turn; three videos, then a voice note, and so on; then only the first 40. Look further takes the next ones
    auto newer = [](const Waiting& a, const Waiting& b) { return a.changed != b.changed ? a.changed > b.changed : a.path < b.path; };
    std::sort(queue_.begin(), queue_.end(), newer); std::map<juce::String, int> c; for (auto& q : queue_) { const int n = c[q.dir]++; q.turn = q.tier == 0 ? 0 : n / 4; }
    std::sort(queue_.begin(), queue_.end(), [&](const Waiting& a, const Waiting& b) { const int x = a.tier == 2 ? 1 : a.tier, y = b.tier == 2 ? 1 : b.tier; if (x != y) return x < y; if (a.turn != b.turn) return a.turn < b.turn; if (a.tier != b.tier) return a.tier < b.tier; if (a.downloads != b.downloads) return a.downloads; return newer(a, b); });
    std::vector<Waiting> v, n, o; for (auto& q : queue_) (q.tier == 1 || q.tier == 2 ? v : q.tier == 3 ? n : o).push_back(q);
    std::vector<Waiting> all2; size_t i = 0, j = 0, z = 0; while (z < o.size() && o[z].tier == 0) all2.push_back(o[z++]);
    while (i < v.size() || j < n.size()) { for (int m = 0; m < 3; ++m) if (i < v.size()) all2.push_back(v[i++]); if (j < n.size()) all2.push_back(n[j++]); }
    while (z < o.size()) all2.push_back(o[z++]);
    const int more = juce::jmax(0, (int) all2.size() - pass); if ((int) all2.size() > pass) all2.resize((size_t) pass);
    const juce::ScopedLock sl(state); if (threadShouldExit() || stop) { phase = idle; stop = false; gm({ { 33, 0 } }); return; }
    queue.clear(); for (auto& q : all2) if (! keptOut(q.path)) queue.push_back(q);
    mine.swap(mine_); pool.swap(pool_); at = 0; left = more; phase = hearing; gm({ { 35, (double) queue.size() }, { 34, 0 }, { 33, 2 } });
    if (! any) { phase = idle; over = juce::jmax(1u, juce::Time::getMillisecondCounter()); gm({ { 33, 6 } }); }
    else if (thenRandom) randomClip(1);
    thenRandom = false;
}

void NfHelper::searchStep()
{
    Waiting q; bool done;
    {
        const juce::ScopedLock sl(state); done = stop || at >= (int) queue.size();
        if (done) { gm({ { 34, (double) at }, { 37, (double) (left + (int) queue.size() - at) }, { 33, 3 } }); phase = idle; stop = false; over = juce::jmax(1u, juce::Time::getMillisecondCounter()); }
        else { q = queue[(size_t) at++]; gm({ { 33, 2 }, { 34, (double) at } }); }
    }
    if (done) { show(); return; }
    Known k; k.id = q.id; if (auto in = hear(juce::File(q.path), 22050, 1800)) k.len = study(*in, k.rows);
    if (threadShouldExit()) return;
    bool now; { const juce::ScopedLock sl(state); known[q.path] = k; now = at % 5 == 0; }
    if (now) show();
}

// a plain copy with one channel at the rate that's asked for; it goes again when it has been used
std::unique_ptr<juce::AudioFormatReader> NfHelper::hear(const juce::File& f, int rate, double longest)
{
    struct Gone : juce::InputStream                                              // closed first, then deleted: Windows keeps an open file
    {
        explicit Gone(const juce::File& x) : file(x), in(x.createInputStream()) {}
        ~Gone() override { in.reset(); file.deleteFile(); }
        juce::int64 getTotalLength() override { return in->getTotalLength(); }  bool isExhausted() override { return in->isExhausted(); }
        int read(void* d, int n) override { return in->read(d, n); }  juce::int64 getPosition() override { return in->getPosition(); }  bool setPosition(juce::int64 x) override { return in->setPosition(x); }
        juce::File file; std::unique_ptr<juce::FileInputStream> in;
    };
    const auto copy = juce::File::createTempFile("wav"); bool ok = false; juce::ignoreUnused(longest);
   #if JUCE_MAC
    juce::ChildProcess c;
    if (c.start(juce::StringArray { "/usr/bin/afinfo", f.getFullPathName() }, juce::ChildProcess::wantStdOut))
    {
        for (int i = 0; c.isRunning() && i < 400 && ! threadShouldExit(); ++i) c.waitForProcessToFinish(50);      // a drive that doesn't answer: not for ever
        if (c.isRunning()) { c.kill(); return {}; }
        const auto t = c.readAllProcessOutput(); const auto secs = t.fromFirstOccurrenceOf("estimated duration:", false, false).getDoubleValue();
        if (secs <= 0 || secs > longest) return {};
        juce::ChildProcess d;
        ok = d.start(juce::StringArray { "/usr/bin/afconvert", "-f", "WAVE", "-d", "LEF32@" + juce::String(rate), "-c", "1", "--mix", f.getFullPathName(), copy.getFullPathName() }, 0);
        for (int i = 0; ok && d.isRunning() && i < 2400 && ! threadShouldExit(); ++i) d.waitForProcessToFinish(50);
        if (d.isRunning()) { d.kill(); ok = false; }
        ok = ok && copy.getSize() > 44;
    }
   #else
    std::unique_ptr<juce::AudioFormatReader> in { formats.createReaderFor(f) };
   #if JUCE_WINDOWS
    const auto middle = juce::File::createTempFile("wav"); const juce::ScopeGuard tidyUp { [&] { in.reset(); middle.deleteFile(); } };
    if (in == nullptr && nfWindowsSound(f, middle, longest, [this] { return threadShouldExit(); })) in.reset(formats.createReaderFor(middle));      // videos and phone recordings
   #endif
    if (in != nullptr && in->sampleRate > 0 && in->sampleRate <= 768000 && in->numChannels > 0 && in->numChannels <= 64 && in->lengthInSamples > 0 && (double) in->lengthInSamples / in->sampleRate <= longest)
    {
        struct Mono : juce::AudioSource                                          // all channels into one
        {
            explicit Mono(juce::AudioFormatReader& x) : r(x), b((int) x.numChannels, 8192) {}
            void prepareToPlay(int, double) override {}  void releaseResources() override {}
            void getNextAudioBlock(const juce::AudioSourceChannelInfo& i) override
            {
                for (int d = 0; d < i.numSamples;)
                {
                    const int n = juce::jmin(8192, i.numSamples - d); b.clear(); r.read(b.getArrayOfWritePointers(), b.getNumChannels(), at, n); at += n;
                    i.buffer->clear(0, i.startSample + d, n); for (int c = 0; c < b.getNumChannels(); ++c) i.buffer->addFrom(0, i.startSample + d, b, c, 0, n, 1.0f / (float) b.getNumChannels()); d += n;
                }
            }
            juce::AudioFormatReader& r; juce::AudioBuffer<float> b; juce::int64 at = 0;
        } mono(*in);
        juce::ResamplingAudioSource turn(&mono, false, 1); turn.setResamplingRatio(in->sampleRate / rate); turn.prepareToPlay(4096, rate);
        std::unique_ptr<juce::OutputStream> o(copy.createOutputStream());
        if (o != nullptr)
            if (auto w = juce::WavAudioFormat().createWriterFor(o, juce::AudioFormatWriterOptions().withSampleRate(rate).withNumChannels(1).withBitsPerSample(32).withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint)))
            {
                juce::AudioBuffer<float> b(1, 4096); ok = true;
                for (juce::int64 n = (juce::int64) ((double) in->lengthInSamples * rate / in->sampleRate); n > 0 && ok && ! threadShouldExit(); n -= 4096) { const int k = (int) juce::jmin((juce::int64) 4096, n); turn.getNextAudioBlock({ &b, 0, k }); ok = w->writeFromAudioSampleBuffer(b, 0, k); }
            }
    }
   #endif
    if (ok) if (auto s = std::make_unique<Gone>(copy); s->in != nullptr) if (auto* r = juce::WavAudioFormat().createReaderFor(s.release(), true)) return std::unique_ptr<juce::AudioFormatReader>(r);
    copy.deleteFile(); return {};
}

namespace
{
    constexpr int H = 220;
    double periodic(const std::vector<float>& x, size_t a, int& lag)      // 0 noise, 1 a clear tone
    {
        const int n = 300, m = 200; auto g = [&](size_t i) { return i < x.size() ? (double) x[i] : 0.0; }; double e = 0, best = 0; lag = 0;
        for (int i = 0; i <= n + m; ++i) { const double v = g(a + 2 * (size_t) i); e += v * v; }
        if (e <= 0) return 0;
        e = e / (n + m + 1) * n; bool low = false;
        for (int l = 6; l <= m; ++l) { double s = 0; for (int i = 0; i < n; ++i) s += g(a + 2 * (size_t) i) * g(a + 2 * (size_t) (i + l)); s /= e; if (s < 0.3) low = true; if (low && s > best) { best = s; lag = l; } }
        return juce::jmin(best, 1.0);
    }
}

// one file: 10 ms at a time how loud it is, how bright, how often it crosses zero. Files over four minutes are heard in 60 pieces of 4 seconds
double NfHelper::study(juce::AudioFormatReader& in, std::vector<Row>& out)
{
    const double rate = in.sampleRate; const juce::int64 n = in.lengthInSamples, piece = (juce::int64) (4 * rate); std::vector<std::pair<juce::int64, juce::int64>> parts;
    if (n <= (juce::int64) (240 * rate)) for (juce::int64 a = 0; a < n; a += (juce::int64) (10 * rate)) parts.push_back({ a, juce::jmin((juce::int64) (10 * rate), n - a) });
    else for (int i = 0; i < 60; ++i) parts.push_back({ (n - piece) * i / 59, piece });
    std::vector<Row> rows[4]; const double floor_ = 0.02;
    auto row = [&](int k, double t, double s, double a, double b) { if (s > 0.05) { Row r; r.k = k; r.t = t; r.s = s; r.a = a; r.b = b; rows[k].push_back(r); } };
    for (auto& q : parts)
    {
        if (threadShouldExit()) return 0;
        const int hops = (int) (q.second / H); std::vector<float> x((size_t) (hops * H)); if (hops < 1) continue;
        float* c[] = { x.data() }; if (! in.read(c, 1, q.first, hops * H)) break;
        std::vector<double> E((size_t) hops + 2), D(E), Z(E), P(E); double before_ = 0;              // counted from 1, as in the script this comes from
        for (int h = 1; h <= hops; ++h)
        {
            double e = 0, d = 0, m = 0; int z = 0;
            for (int i = 0; i < H; ++i) { const double s = x[(size_t) ((h - 1) * H + i)], w = s - before_; e += s * s; d += w * w; z += (s >= 0) != (before_ >= 0); m = juce::jmax(m, std::abs(s)); before_ = s; }
            E[(size_t) h] = std::sqrt(e / H); D[(size_t) h] = std::sqrt(d / H); Z[(size_t) h] = z; P[(size_t) h] = m;
        }
        auto ring = [&](int h) { const double top = juce::jmax(E[(size_t) h], E[(size_t) h + 1]); int i = h + 1; while (i < hops && i < h + 40 && E[(size_t) i] > top * 0.25) ++i; return (double) (i - h); };      // how long it rings
        for (int h = 3; h + 7 <= hops; ++h)                          // hits: a jump in the highs out of something quiet, gone again soon
        {
            const auto H_ = (size_t) h; if (! (P[H_] > floor_ * 1.5 && D[H_] > 0.004 && D[H_] >= D[H_ + 1] && D[H_] > D[H_ - 1])) continue;
            double b = 0, a = 0; for (int i = juce::jmax(1, h - 8); i <= h - 2; ++i) b = juce::jmax(b, D[(size_t) i]); for (int i = h + 7; i <= juce::jmin(hops, h + 14); ++i) a = juce::jmax(a, D[(size_t) i]);
            row(1, (double) (q.first + (h - 1) * H) / rate, (1 - juce::jmin(1.0, b / D[H_])) * (1 - 0.7 * juce::jmin(1.0, a / D[H_])) * juce::jmin(1.0, std::sqrt(P[H_] * 2)) * juce::jmin(1.0, 0.4 + D[H_] / juce::jmax(E[H_], 1e-9)), oct(D[H_] / juce::jmax(E[H_], 1e-9)), oct(ring(h)) * 0.5);
        }
        const int W = 25;                                            // noises and tones: a quarter of a second that holds still
        for (int h = 1; h <= hops - W; h += 12)
        {
            if (threadShouldExit()) return 0;
            double e = 0, d = 0, z = 0, z2 = 0, lo = 1e9, hi = 0; for (int i = h; i < h + W; ++i) { const auto k = (size_t) i; e += E[k]; d += D[k]; z += Z[k]; z2 += Z[k] * Z[k]; lo = juce::jmin(lo, E[k]); hi = juce::jmax(hi, E[k]); }
            e /= W; d /= W; z /= W; z2 /= W; if (e <= floor_ * 0.5) continue;
            const double still = lo / hi, sway = std::sqrt(juce::jmax(0.0, z2 - z * z)) / juce::jmax(z, 1.0), bright = d / e, loud = juce::jmin(1.0, std::sqrt(e * 5)), a = still * juce::jmin(1.0, bright) * loud, b = still * (1 - juce::jmin(1.0, sway * 3)) * loud;
            if (a <= 0.12 && b <= 0.3) continue;
            int l1 = 0, l2 = 0; const double v = periodic(x, (size_t) ((h + 8) * H), l1) * 0.5 + periodic(x, (size_t) ((h + 16) * H), l2) * 0.5; const double t = (double) (q.first + h * H) / rate;
            if (a > 0.12 && v < 0.5) row(2, t, a * (1 - v), oct(d / e), oct(z) * 0.5);
            if (b > 0.3 && v > 0.8) row(3, t, b * v * v, oct(l1) * 2, oct(d / e) * 0.5);
        }
    }
    std::vector<Row> c;                                              // from the best 60 of each sort: time after time the one that's good and unlike all those taken
    for (int k = 1; k < 4; ++k) { std::sort(rows[k].begin(), rows[k].end(), [](const Row& a, const Row& b) { return a.s != b.s ? a.s > b.s : a.t < b.t; }); for (size_t i = 0; i < juce::jmin((size_t) 60, rows[k].size()); ++i) c.push_back(rows[k][i]); }
    int num[4] = {};
    while (out.size() < 14)
    {
        int best = -1; double v = 0; for (size_t i = 0; i < c.size(); ++i) { const double w = (0.3 + c[i].s) * juce::jmin(1.0, c[i].far) / (1 + 0.25 * num[c[i].k]); if (c[i].far >= 0.5 && w > v) { best = (int) i; v = w; } }
        if (best < 0) break;
        const Row b = c[(size_t) best]; ++num[b.k]; out.push_back(b);
        for (auto& x : c) { double d = x.k != b.k ? 1.0 : 0.6 * (std::abs(x.a - b.a) + std::abs(x.b - b.b)); if (std::abs(x.t - b.t) < 0.4) d = 0; x.far = juce::jmin(x.far, d); }
    }
    return (double) n / rate;
}

// which pieces of the recording make up the 20 seconds, from and to in seconds
std::vector<std::pair<double, double>> NfHelper::partsOf(const Want& w, double len, juce::AudioFormatReader& in)
{
    using Parts = std::vector<std::pair<double, double>>;
    if (len <= maxSeconds) return { { 0.0, len } };
    std::vector<double> t; for (auto& y : w.rows) t.push_back(y.t);
    if (t.empty())                                                   // not heard yet: five places that aren't the quiet ones
        for (int i = 0; i < 5; ++i)
        {
            double top = 0; std::vector<std::pair<double, double>> c; std::vector<float> b(2400);
            for (int j = 0; j < 16; ++j) { const auto a = (juce::int64) (dice.nextDouble() * (double) juce::jmax((juce::int64) 0, in.lengthInSamples - 2400)); float* q[] = { b.data() }; in.read(q, 1, a, 2400); double e = 0; for (float x : b) if (std::isfinite(x)) e += (double) x * x; c.push_back({ (double) a / in.sampleRate, e }); top = juce::jmax(top, e); }
            double at_ = 0; for (auto& x : c) if (x.second >= top * 0.25) { at_ = x.first; break; }
            t.push_back(at_ + 1);
        }
    std::sort(t.begin(), t.end()); Parts o; double wide = juce::jmax(1.3, maxSeconds / (double) t.size());
    for (int i = 0; i < 12; ++i)                                     // pieces that touch become one, which leaves room to make them all longer
    {
        Parts q; double sum = 0;
        for (double x : t) { const double a = juce::jmax(0.0, x - juce::jmin(0.5, wide * 0.15)), e = juce::jmin(len, x + wide * 0.85); if (! q.empty() && a <= q.back().second + 0.1) q.back().second = juce::jmax(q.back().second, e); else q.push_back({ a, e }); }
        for (auto& x : q) sum += x.second - x.first;
        if (sum > maxSeconds && ! o.empty()) break;
        o = q; if (sum > maxSeconds) break;
        wide *= 1.25;
    }
    double room = maxSeconds; for (size_t i = 0; i < o.size(); ++i) { o[i].second = juce::jmin(o[i].second, o[i].first + room); room -= o[i].second - o[i].first; if (room <= 0.05) { o.resize(i + 1); break; } }
    return o;
}

void NfHelper::again(const Want& w, const juce::String& why)         // a random clip that can't be used: another one, without a word, four times at most
{
    if (w.from >= 0) { const juce::ScopedLock sl(p.lock); p.nf->G[943] += 1; }
    if (w.turn != turns) return;
    { const juce::ScopedLock sl(state); if (w.any && w.tries <= 3 && randomClip(w.tries + 1)) return; }
    tell(why + "\n" + w.path);
}

void NfHelper::give(Want w)                                          // the whole recording if it's short; otherwise its different sounds, in order, from all over it
{
    const juce::File f(w.path); auto in = hear(f, fullRate, 7200); if (in == nullptr) { if (! threadShouldExit()) again(w, "That file couldn't be opened:"); return; }
    const double len = (double) in->lengthInSamples / in->sampleRate; std::vector<std::pair<double, double>> ps;
    if (w.from >= 0) { const double a = juce::jlimit(0.0, juce::jmax(0.0, len - w.wide), w.from); ps = { { a, juce::jmin(len, a + w.wide) } }; } else ps = partsOf(w, len, *in);
    std::vector<double> o; double peak = 0;
    for (auto& q : ps)                                               // 30 ms from one piece into the next
    {
        const auto a = (juce::int64) (q.first * fullRate); const int m = (int) juce::jmax((juce::int64) 0, juce::jmin(in->lengthInSamples, (juce::int64) (q.second * fullRate)) - a); if (m < 1) continue;
        std::vector<float> b((size_t) m); float* c[] = { b.data() }; in->read(c, 1, a, m);
        const size_t x = o.empty() ? 0 : juce::jmin((size_t) 1440, b.size(), o.size()), base = o.size() - x; o.resize(base + b.size());
        for (size_t i = 0; i < b.size(); ++i) { double v = std::isfinite(b[i]) ? (double) b[i] : 0.0; if (i < x) { const double k = (double) (i + 1) / (double) (x + 1) * juce::MathConstants<double>::halfPi; v = o[base + i] * std::cos(k) + v * std::sin(k); } o[base + i] = v; }
    }
    for (double v : o) peak = juce::jmax(peak, std::abs(v));
    if (o.size() < 480 || peak < 0.0001) { again(w, w.from >= 0 ? "That part of the recording is silent:" : "There's no sound there any more:"); return; }
    if (peak < 0.5) for (auto& v : o) v *= 0.5 / peak;               // quiet recordings come up
    for (int i = 0; i < 200 && ! threadShouldExit(); ++i) { if (give(w, o, f, len, ps)) return; wait(50); }
}

bool NfHelper::give(const Want& w, const std::vector<double>& o, const juce::File& f, double len, const std::vector<std::pair<double, double>>& ps)      // true when it is done with
{
    const juce::ScopedLock sl(p.lock);                               // forget() is called with this lock too, so nothing comes in between
    if (w.turn != turns) { if (w.from >= 0) p.nf->G[943] += 1; return true; }
    return p.stage(o, fullRate, f.getFileNameWithoutExtension(), f, len, ps, w.from >= 0);
}

void NfHelper::run()
{
    while (! threadShouldExit())
    {
        Want w; decltype(last) l; int now;
        { const juce::ScopedLock sl(state); if (want.on) { w = want; want = Want(); } else if (last.on) { l = last; } now = phase; }
        if (w.on) { give(w); const juce::ScopedLock sl(state); taking = want.on && want.outside; continue; }
        if (l.on)
        {
            static juce::CriticalSection writing; const juce::ScopedLock one(writing);      // sound and settings of one instrument stay together
            const auto dir = folder(); const auto wav = dir.getChildFile("last.wav"); const bool ok = (l.same || putWav(wav, l.sound, l.rate)) && put(dir.getChildFile("last.txt"), numbers(l.settings));
            if (ok) gm({ { 27, l.a }, { 28, l.b } });
            gm({ { 24, l.turn } }); const juce::ScopedLock sl(state); if (ok && ! l.same) lastWav = stamp(wav); last.on = false; continue;
        }
        if (now != idle && playing()) { gm({ { 33, 4 } }); wait(500); const juce::ScopedLock sl(state); if (stop) { if (phase == listing) { phase = idle; stop = false; gm({ { 33, 0 } }); } } else continue; }      // never while the song plays
        if (now == listing) { gm({ { 33, 1 } }); listFiles(); }
        else if (now == hearing) searchStep();
        else wait(-1);
    }
}
