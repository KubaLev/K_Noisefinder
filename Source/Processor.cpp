#include "Processor.h"
#include "Editor.h"
#include "BinaryData.h"

namespace
{
    // these four belong to the REAPER version's helper scripts and microphone
    bool forReaperOnly(int n) { return n == 38 || n == 39 || n == 40 || n == 61 || n == 62; }
    constexpr int stateMagic = 0x4b4e4631;      // "KNF1"
    double tidy(double v, double step) { return step > 0 ? std::round(v / step) * step : v; }
}

// A whole number that tells the host how many places it has. Not in an AU: there the host would read the names only once, when the plugin opens,
// and never see the recordings that are found later.
struct Places : juce::AudioParameterInt
{
    using AudioParameterInt::AudioParameterInt;
    bool isDiscrete() const override { return juce::PluginHostType::getPluginLoadedAs() != juce::AudioProcessor::wrapperType_AudioUnit; }
    int getNumSteps() const override { return isDiscrete() ? getRange().getLength() + 1 : juce::AudioProcessor::getDefaultNumParameterSteps(); }
};

NfProcessor::NfProcessor() : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)), nf(new NfEngine), startOwn(new NfEngine::Own())
{
    formats.registerBasicFormats();
    for (int i = 0; i < NfEngine::sliderCount; ++i)
    {
        const auto& s = NfEngine::sliders[i];
        if (forReaperOnly(s.number)) continue;
        const juce::ParameterID id(s.id, 1);
        const juce::String label(s.number == 4 ? "Tape (%)" : s.number == 48 ? "Tape or clip" : s.label);     // shown as Tape, not Dirt. The ids stay, so songs do too
        std::unique_ptr<juce::RangedAudioParameter> p;
        if (s.choices[0] != 0)
            p.reset(new juce::AudioParameterChoice(id, label, juce::StringArray::fromTokens(s.choices, ",", ""), (int) s.standard));
        else
        {
            juce::NormalisableRange<float> r((float) s.lowest, (float) s.highest, (float) s.step);
            if (s.lowest >= 0 && s.highest >= 1000) r.setSkewForCentre((float) (s.highest * 0.1));
            else if (s.highest == 16) r.setSkewForCentre(3.0f);
            p.reset(new juce::AudioParameterFloat(id, label, r, (float) s.standard));
        }
        auto* k = knobs.add(new Knob);
        k->number = s.number; k->param = p.get(); k->step = s.step; k->lo = s.lowest; k->hi = s.highest;
        k->seen = p->convertFrom0to1(p->getValue()); k->engine = s.standard;
        addParameter(p.release());
    }
    wishes.reserve(64);
    // The four outside the window. Together with the others there are never more than 64: Ableton Live shows no parameters by itself when there are more
    auto add = [this](juce::RangedAudioParameter* p) { addParameter(p); return p; };
    outSound = add(new Places(juce::ParameterID("x_sound", 2), "Sound", 0, places, 0, juce::AudioParameterIntAttributes()
        .withStringFromValueFunction([this](int v, int most) { return soundText(v).substring(0, most > 0 ? most : 1000); })
        .withValueFromStringFunction([this](const juce::String& t) { const auto s = t.trim(); if (s.isNotEmpty() && s.containsOnly("0123456789.")) return juce::jlimit(0, places, s.getIntValue()); for (int i = 1; i <= places && s.isNotEmpty(); ++i) if (soundText(i).containsIgnoreCase(s)) return i; return 0; })));
    juce::StringArray kinds; for (int i = 0; i < NfEngine::kindCount; ++i) kinds.add(NfEngine::kindNames[i]);
    outKind = add(new juce::AudioParameterChoice(juce::ParameterID("x_kind", 2), "Sound type", kinds, 0));
    outPress = add(new juce::AudioParameterChoice(juce::ParameterID("x_press", 2), "Surprise", { "Ready", "Surprise me", "Mega surprise me", "Back" }, 0));
    outAbout = add(new Places(juce::ParameterID("x_about", 2), "About", 0, 1, 0, juce::AudioParameterIntAttributes()
        .withStringFromValueFunction([](int, int most) { return juce::String("Choose Sound, then Sound type. Surprise makes a new version and reads Ready when it is done. Then play notes.").substring(0, most > 0 ? most : 1000); })));
    jassert(getParameters().size() <= 64);
   #if NF_TEST
    nf->seed(0x4141f00d);      // the check needs the same random numbers on both sides
   #endif
    startTimerHz(20);
}

NfProcessor::~NfProcessor() { stopTimer(); }

bool NfProcessor::isBusesLayoutSupported(const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void NfProcessor::begin()
{
    if (rate > 0) return;
    rate = 44100; nf->v_srate = rate; nf->v_samplesblock = 512; nf->v_tempo = 120; nf->v_ts_num = nf->v_ts_denom = 4; nf->midiIn.reserve(4096); nf->init();
}

void NfProcessor::prepareToPlay(double sampleRate, int blockSize)
{
    const juce::ScopedLock sl(lock);
    if (sampleRate == rate) { reset(); return; }            // the engine only starts again for another sample rate, as in REAPER
    rate = sampleRate;
    nf->v_srate = rate; nf->v_samplesblock = blockSize;
    nf->v_tempo = 120; nf->v_ts_num = 4; nf->v_ts_denom = 4;
    nf->midiIn.reserve(4096);
    nf->init();
    knobsToEngine(true);
    tablesNow();
}

void NfProcessor::tablesNow()
{
    if (nf->v_nsnd <= 0 || (nf->v_sync == 0 && nf->v_am_now == 0)) return;
    juce::ScopedNoDenormals quietNumbers; nf->midiIn.clear(); nf->midiPos = 0; nf->v_play_state = 0; step(16, nullptr, nullptr);
}

void NfProcessor::reset()
{
    const juce::ScopedLock sl(lock); if (rate <= 0) return;
    auto& n = *nf; std::fill_n(n.M + (long) n.v_voi, (long) (n.v_nv * n.v_vs), 0.0); std::fill_n(n.M + (long) n.v_held, 256, 0.0);
    n.v_pedal = 0; n.v_evn = n.v_evi = 0; for (int i = 0; i < (int) n.v_pnd_n; ++i) n.M[(long) n.v_pnd + i * 5] = 0;
    n.v_pnd_n = 0; n.v_seg_i = n.v_seg_n = 0; n.v_og_on = n.v_og_g = 0; n.midiIn.clear(); n.midiPos = 0;
    if (n.v_nsnd > 0 && n.v_sync == 0 && n.v_am_now == 0) { juce::ScopedNoDenormals quietNumbers; n.v_play_state = 0; for (int left = (int) (rate * 0.03); left > 0; left -= 64) step(64, nullptr, nullptr); }      // the filters run empty
    if (n.v_am_on != 0) n.u_am_new();                               // the room around it: empty again
}

// A knob the host or the window moved goes to the engine. One the engine moved itself (a new sound type, Mega surprise) is left alone here and comes
// back to the window in timerCallback.
void NfProcessor::knobsToEngine(bool all)
{
    bool any = all;
    for (auto* k : knobs)
    {
        if (k->telling && ! all) continue;                           // the engine's own value is on its way to the host: it may have moved on since
        const float v = k->param->convertFrom0to1(k->param->getValue());
        if (v != k->seen.load() || all)
        {
            const double t = juce::jlimit(k->lo, k->hi, tidy((double) v, k->step));
            if (std::fabs(t - *nf->SL[k->number]) > 0.51 * k->step) { *nf->SL[k->number] = t; any = true; }
            k->engine = *nf->SL[k->number];
            k->seen = v;
        }
    }
    if (any) { nf->slider(); owed = settleTime; }
}

// After a new sound or a turned knob the engine makes its tables bit by bit, while audio runs. This does the rest of that work in one go, silently.
void NfProcessor::finishWork(double mostMilliseconds)
{
    nf->midiIn.clear(); nf->midiPos = 0; nf->v_play_state = 0;
    const auto until = juce::Time::getMillisecondCounterHiRes() + mostMilliseconds;
    while ((owed > 0 || nf->v_stg_ready != 0 || nf->v_working != 0) && juce::Time::getMillisecondCounterHiRes() < until) step(512, nullptr, nullptr);
}

void NfProcessor::processBlock(juce::AudioBuffer<float>& out, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals quietNumbers;
    const int n = out.getNumSamples();
    out.clear();
    if (n <= 0 || rate <= 0 || out.getNumChannels() < 1) return;
    if (opening && ! isNonRealtime()) { lastBlock = juce::Time::getMillisecondCounter(); return; }
    const juce::ScopedLock sl(lock);

    // a render must not start with half made tables: there every note counts from the first one on
    const bool rendering = isNonRealtime();
    if (rendering && (fresh || ! wasRendering)) { knobsToEngine(false); finishWork(10000); }
    wasRendering = rendering; fresh = false;

    nf->v_play_state = 0;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
        {
            if (auto b = pos->getBpm()) nf->v_tempo = *b;
            if (auto t = pos->getTimeSignature()) { nf->v_ts_num = t->numerator; nf->v_ts_denom = t->denominator; }
            if (auto q = pos->getPpqPosition()) beat = *q;
            nf->v_play_state = pos->getIsPlaying() ? 1 : 0;
        }
    nf->midiIn.clear(); nf->midiPos = 0;
    for (const auto m : midi)
        if (m.numBytes >= 2 && m.numBytes <= 3 && nf->midiIn.size() < nf->midiIn.capacity())
            nf->midiIn.push_back({ (double) juce::jlimit(0, n - 1, m.samplePosition), m.data[0], m.data[1], m.numBytes > 2 ? m.data[2] : 0 });

    step(n, out.getWritePointer(0), out.getNumChannels() > 1 ? out.getWritePointer(1) : nullptr);
    midi.clear();
    lastBlock = juce::Time::getMillisecondCounter();
}

void NfProcessor::step(int n, float* l, float* r)
{
    knobsToEngine(false);
    if (! wishes.empty()) owed = settleTime;
    for (auto& w : wishes) (*nf).*(w.what) = w.value;
    wishes.clear();
    if (nf->v_stg_ready != 0) owed = settleTime;
    owed -= n / rate;
    if (! window && nf->v_want_undo != 0.0 && nf->v_an == 0.0) { nf->v_want_undo = 0; nf->v_rq_snap = 1; }   // the window does this when it's open: a step for Undo
    nf->v_beat_position = beat;
    nf->v_samplesblock = n;
    nf->hostTime = NF_TEST ? 0.0 : juce::Time::getMillisecondCounterHiRes() * 0.001;
    nf->block();
    for (int i = 0; i < n; ++i)
    {
        nf->spl0 = nf->spl1 = 0;
        nf->sample();
        if (l != nullptr) l[i] = (float) nf->spl0;
        if (r != nullptr) r[i] = (float) nf->spl1;
    }
    for (auto* k : knobs) k->engine = *nf->SL[k->number];
}

// Some hosts send no audio to an instrument while nothing plays. A sound that was just loaded would then wait for ever, so the work is done here, silently.
// Then: knobs the engine turned are shown, and the host is told.
void NfProcessor::timerCallback()
{
    if (juce::Time::getMillisecondCounter() - lastBlock.load() > 500)
    {
        const juce::ScopedTryLock tl(lock);
        if (tl.isLocked() && rate > 0)
        {
            juce::ScopedNoDenormals quietNumbers;
            knobsToEngine(false);
            if (! wishes.empty()) owed = settleTime;
            finishWork(25);
            // with its window open the instrument goes on living: lights fade, the microphone listens
            const auto now = juce::Time::getMillisecondCounter(); const int gone = juce::jlimit(0, 100, (int) (now - lastIdle.load()));
            if (window || nf->v_p_mic != 0) { nf->midiIn.clear(); nf->midiPos = 0; nf->v_play_state = 0; for (int left = (int) (rate * gone * 0.001); left >= 512; left -= 512) step(512, nullptr, nullptr); }
        }
    }
    lastIdle = juce::Time::getMillisecondCounter();
    if (helperOn) { helper.tick(); outside(); }
    for (auto* k : knobs)
    {
        const float now = k->param->convertFrom0to1(k->param->getValue());
        const double e = k->engine.load();
        if (now != k->seen.load() || std::fabs(e - (double) now) <= 0.51 * k->step + 1e-6) continue;
        k->telling = true; k->param->beginChangeGesture();
        k->param->setValueNotifyingHost(k->param->convertTo0to1((float) e));
        k->param->endChangeGesture();
        float was = now;                        // shown and known: if somebody turns it straight back, that counts as a change
        k->seen.compare_exchange_strong(was, k->param->convertFrom0to1(k->param->getValue())); k->telling = false;
    }
}

// ---------- the four parameters outside the window ----------
juce::String NfProcessor::birdName(int k)
{
    static const char* const n[] = { "Barn owl", "Blackbird", "Canary", "Chaffinch", "Crane", "Crow", "Cuckoo", "Great tit", "Kookaburra", "Nightjar", "Robin", "Woodpecker" };
    return n[juce::jlimit(0, birds - 1, k)];
}

// every line starts with its number, so that the number and the name both find it
juce::String NfProcessor::soundText(int v) const
{
    const juce::ScopedLock sl(namesLock);
    if (v <= 0) return nowLoaded.isEmpty() ? "0. Nothing loaded" : "0. As loaded: " + nowLoaded;
    if (v <= birds) return juce::String(v) + ". Bird: " + birdName(v - 1);
    const int k = v - birds - 1; return juce::String(v) + ". " + (k < foundNames.size() ? foundNames[k] : juce::String("(empty)"));
}

static int whole(const juce::RangedAudioParameter* p) { return juce::roundToInt(p->convertFrom0to1(p->getValue())); }

void NfProcessor::showOutside(juce::RangedAudioParameter* p, int v, bool gesture)
{
    if (whole(p) == v) return;
    if (gesture) p->beginChangeGesture();
    p->setValueNotifyingHost(p->convertTo0to1((float) v));
    if (gesture) p->endChangeGesture();
}

std::optional<juce::String> NfProcessor::getNameForMidiNoteNumber(int note, int)
{
    const juce::ScopedLock sl(namesLock);
    if (note < 36 || note > 51 || note - 36 >= padNames.size()) return {};
    return padNames[note - 36];
}

juce::String NfProcessor::loadedName() const
{
    if (nf->v_nsnd <= 0) return {};
    std::string s; const double* m = nf->M + (long) nf->v_nam; for (int i = 0; i < 60 && m[i] > 0; ++i) s += (char) (int) m[i];
    return s.empty() ? juce::String("a recording") : juce::String::fromUTF8(s.data(), (int) s.size());
}

bool NfProcessor::quiet() const
{
    auto& n = *nf; const bool kit = n.u_is_kit() != 0;
    return wishes.empty() && n.v_stg_ready == 0 && n.v_an == 0 && n.v_after_an == 0
        && (kit ? n.v_kit_ok != 0 || n.v_nsnd <= 0 : n.v_bst <= 0 && n.v_lv_new == 0 && n.v_lv_st <= 0)       // drum pads have no loudness of their own to work out
        && n.v_rq_kind == 0 && n.v_rq_sur == 0 && n.v_rq_mega == 0 && n.v_rq_back == 0;
}

void NfProcessor::openBird(int k)
{
    std::vector<float> s; int ch = 0; double r = 0;
    if (! openSound(("K_Bird " + birdName(k) + " v1.00.wav").toStdString(), s, ch, r) || ch < 1) return;
    std::vector<double> m(s.size() / (size_t) ch, 0.0); for (size_t i = 0; i < m.size(); ++i) { for (int c = 0; c < ch; ++c) m[i] += (double) s[i * (size_t) ch + (size_t) c]; m[i] /= ch; }
    stage(m, r, birdName(k), {}, (double) m.size() / r, {}, false);
}

// One thing after the other, each once the one before has settled: the sound, its type, a surprise. The host's list then shows how it stands.
void NfProcessor::outside()
{
    if (const int s = whole(outSound); s != soundSeen) { soundSeen = s; soundTodo = s; }
    if (const int k = whole(outKind); k != kindSeen) { kindSeen = k; kindTodo = k; }
    if (const int q = whole(outPress); q != pressSeen) { pressSeen = q; if (q > 0) pressTodo = q; }
    showOutside(outAbout, 0);
    auto found = helper.names();
    int file = 0, showSound = -1, showKind = -1; bool ready = false, otherPads = false;
    {
        const juce::ScopedTryLock tl(lock);
        if (tl.isLocked() && ! started) nf->v_lt_tried = 1;          // the window doesn't load the last sound by itself: that's done here, once
        if (! tl.isLocked() || rate <= 0) return;                    // the host hasn't started it: a plugin that is only being looked at loads nothing
        auto& n = *nf;
        if (! started && ++since > 10)                               // new and empty: the last sound, or else a bird, with the window closed too
        {
            started = true;
            if (n.v_booted == 0 && n.v_nsnd <= 0 && n.v_stg_ready == 0 && n.v_rec_on == 0 && n.v_p_mic == 0 && soundTodo <= 0 && ! helper.loading())
            {
                startLoads = true; n.host = this;
                void* was = n.here(); n.back(startOwn.get()); n.u_last_load(); n.back(was);
                if (n.v_stg_ready != 0) n.M[(long) n.v_kval + 8] = 0; // at its normal volume: turned right down in the last song, it would open all but silent here
                if (n.v_stg_ready == 0) openBird(10);
            }
        }
        const bool now = quiet() && ! helper.loading(); still = now ? still + 1 : 0;
        if (now) startLoads = false;
        if (now && still > 4)
        {
            if (loadingOne) { loadingOne = false; const auto l = loadedName(); if (l.isEmpty() || (chosen.isNotEmpty() && ! chosen.startsWith(l))) showSound = 0; else chosen = l; }
            else if (pressing > 0) { if (pressing < 3) n.v_le_p = n.v_le_s = n.v_le_c = 0; pressing = 0; ready = pressTodo == 0; }      // not heard by anybody yet: no verdict to learn from
            kindWaits = false;
            if (soundTodo > 0)
            {
                const int s = soundTodo.exchange(0);
                if (s <= birds) { openBird(s - 1); chosen = birdName(s - 1); loadingOne = true; }
                else { file = s - birds; chosen = file <= found.size() ? found[file - 1] : juce::String(); loadingOne = true; }
                still = 0;
            }
            else if (n.v_nsnd > 0 && kindTodo >= 0)
            {
                const int k = kindTodo.exchange(-1);
                if (k != juce::roundToInt(n.v_kind)) { wishes.push_back({ &NfEngine::v_rq_kind, (double) k + 1 }); kindWaits = true; still = 0; }
            }
            else if (n.v_nsnd > 0 && pressTodo > 0)
            {
                pressing = pressTodo.exchange(0); n.v_le_p = n.v_le_s = n.v_le_c = 0; n.v_lt_c = n.v_srate * 1.5;
                wishes.push_back({ pressing == 1 ? &NfEngine::v_rq_sur : pressing == 2 ? &NfEngine::v_rq_mega : &NfEngine::v_rq_back, 1.0 }); still = 0;
            }
            else
            {
                if (soundSeen > 0 && ! loadingOne && loadedName() != chosen) showSound = 0;       // something else was loaded in the window
                if (juce::roundToInt(n.v_kind) != kindSeen) showKind = juce::roundToInt(n.v_kind);
            }
        }
        const auto l = loadedName(); const juce::ScopedLock sn(namesLock); nowLoaded = l; foundNames.swapWith(found);
        if (n.v_nsnd <= 0 || n.u_is_kit() == 0) { otherPads = ! padNames.isEmpty(); padNames.clear(); }
        else if (n.v_kit_ok != 0)
        {
            juce::StringArray pads; for (int i = 0; i < 16; ++i) pads.add(juce::String::fromUTF8(n.text(n.u_padname(n.M[(long) n.v_pdt + i * 8 + 6])).c_str()));
            if (pads != padNames) { padNames.swapWith(pads); otherPads = true; }
        }
    }
    if (otherPads && wrapperType != wrapperType_AudioUnit) updateHostDisplay(ChangeDetails().withProgramChanged(true));
    if (file > 0 && ! helper.load(file)) { loadingOne = false; showSound = 0; }                  // its lock comes before the engine's, so not in there
    // only if nobody has turned it again meanwhile
    if (showSound >= 0 && soundTodo == 0 && whole(outSound) == soundSeen) { showOutside(outSound, showSound); soundSeen = showSound; }
    if (showKind >= 0 && kindTodo < 0 && whole(outKind) == kindSeen) { showOutside(outKind, showKind); kindSeen = showKind; }
    if (ready && whole(outPress) == pressSeen) { showOutside(outPress, 0); pressSeen = 0; }
}

void NfProcessor::press(double NfEngine::* wish, double value)
{
    const juce::ScopedLock sl(lock);
    if (wishes.size() < 64) wishes.push_back({ wish, value });
}

const char* const NfProcessor::cantRead = "I can't read that kind of file here.";

// the same steps as load_file in the REAPER version: one channel, every few samples joined above 50 kHz, 20 seconds at most
juce::String NfProcessor::loadSound(const juce::File& f)
{
    std::unique_ptr<juce::AudioFormatReader> in(formats.createReaderFor(f));
    if (in == nullptr) return cantRead;
    const double sr = in->sampleRate; const int nc = (int) in->numChannels;
    if (nc < 1 || nc > 64 || ! (sr >= 4000 && sr <= 768000)) return cantRead;      // more than that is a damaged file
    const int dv = sr > 50000 ? (int) std::floor(sr / 44000) : 1;
    const long most = (long) nf->v_smax;
    const long whole = (long) juce::jmin((juce::int64) 2000000000, in->lengthInSamples / dv);
    const long n = juce::jmin(whole, most, (long) std::floor(20 * sr / dv));
    if (n < 1) return "That file is empty.";
    juce::AudioBuffer<float> part(nc, 8192 * dv);
    std::vector<double> snd((size_t) n, 0.0);
    for (long i = 0; i < n;)
    {
        const int k = (int) juce::jmin((long) 8192, n - i);
        if (! in->read(part.getArrayOfWritePointers(), nc, (juce::int64) i * dv, k * dv)) return "I couldn't read that file to the end.";
        for (int c = 0; c < k; ++c)
        {
            double x = 0;
            for (int m = 0; m < dv; ++m) for (int ch = 0; ch < nc; ++ch) x += (double) part.getSample(ch, c * dv + m);
            snd[(size_t) (i + c)] = x / (nc * dv);
        }
        i += k;
    }
    const bool cut = whole > most || (double) whole / (sr / dv) > 20.5;
    if (! stage(snd, sr / dv, f.getFileName(), cut ? f : juce::File(), (double) in->lengthInSamples / sr, { { 0.0, (double) n / (sr / dv) } }, false)) return "Still busy with the last sound. Try again in a moment.";
    return {};
}

bool NfProcessor::stage(const std::vector<double>& snd, double soundRate, juce::String name, const juce::File& from, double all, const std::vector<std::pair<double, double>>& pieces, bool moved)
{
    while (name.getNumBytesAsUTF8() > 60) name = name.dropLastCharacters(1);      // never half a letter
    const juce::ScopedLock sl(lock);
    begin();
    if (nf->v_stg_ready != 0 || nf->v_an != 0) return false;
    const size_t n = juce::jmin(snd.size(), (size_t) nf->v_smax);
    std::memcpy(nf->M + (long) nf->v_stg, snd.data(), n * sizeof(double));
    nf->v_stg_n = (double) n; nf->v_stg_sr = soundRate;
    nf->u_nam_keep();
    double* to = nf->M + (long) nf->v_nam; std::fill(to, to + 100, 0.0);
    const auto* c = name.toRawUTF8(); for (int i = 0; i < 60 && c[i] != 0; ++i) to[i] = (double) (unsigned char) c[i];
    nf->v_stg_kept = 0;
    // where it comes from, for the bar over a recording that is longer than what was loaded
    double* src = nf->M + (long) nf->v_srcs; std::fill(src, src + 368, 0.0); src[26] = moved ? 1 : 0;
    double sum = 0; for (auto& x : pieces) sum += x.second - x.first;
    const auto path = from.getFullPathName(); const auto bytes = path.getNumBytesAsUTF8();
    if (from != juce::File() && bytes <= 340 && all < 7200 && sum > 0 && all > sum + 0.5)
    {
        const int k = juce::jmin(12, (int) pieces.size()); src[0] = all; src[1] = k; src[27] = (double) bytes;
        for (int i = 0; i < k; ++i) { src[2 + i * 2] = pieces[(size_t) i].first; src[3 + i * 2] = pieces[(size_t) i].second; }
        for (size_t i = 0; i < bytes; ++i) src[28 + i] = (double) (unsigned char) path.toRawUTF8()[i];
    }
    nf->v_stg_ready = 1;
    return true;
}

// ---------- the window ----------
void NfProcessor::windowOpen(bool on)
{
    const juce::ScopedLock sl(lock);
    window = on; if (! on) return;
    begin();
    nf->pictures = { { 0, { 1920, 1280 } }, { 1, { 1920, 1280 } }, { 2, { 1920, 1280 } }, { 3, { 1920, 2672 } } };
    nf->v_fl_n = 0; nf->v_grab = 0; nf->v_dn_was = 0;               // the light under the curves is painted afresh; nothing is being held
}

void NfProcessor::frame(const Mouse& m, int w, int h, std::vector<NfDraw>& out)
{
    const juce::ScopedLock sl(lock); juce::ScopedNoDenormals quietNumbers;
    begin(); nf->host = this;
    nf->v_mouse_x = m.x; nf->v_mouse_y = m.y; nf->v_mouse_cap = m.buttons; nf->v_mouse_wheel = m.wheel;
    nf->v_gfx_w = w; nf->v_gfx_h = h; nf->v_gfx_ext_retina = 1; nf->v_gfx_mode = 0; nf->v_gfx_a = 1; nf->v_gfx_dest = -1; nf->v_gfx_x = nf->v_gfx_y = 0;
    nf->hostTime = juce::Time::getMillisecondCounterHiRes() * 0.001;
    knobsToEngine(false);
   #if NF_TEST
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
   #endif
    nf->list.clear(); nf->gfx(); out.swap(nf->list);
   #if NF_TEST
    const auto t1 = juce::Time::getMillisecondCounterHiRes() - t0; if (frames < 100000) { ++frames; frameSum += t1; frameMost = juce::jmax(frameMost, t1); }
   #endif
    if (m.buttons != 0 || m.wheel != 0 || nf->v_dn_was != 0) owed = settleTime;           // whatever was turned or pressed: its tables are finished before a render
    for (auto* k : knobs) k->engine = *nf->SL[k->number];
}

void NfProcessor::measure(const std::string& s, int size, double& w, double& h) { NfPainter::measure(s, size, w, h); }

int NfProcessor::choose(const std::string& items, double x, double y)
{
    if (! menu) return 0;
    lock.exit(); const int r = menu(juce::String::fromUTF8(items.data(), (int) items.size()), (int) x, (int) y); lock.enter();
    nf->host = this; return r;
}

struct Free { juce::CriticalSection& l; explicit Free(juce::CriticalSection& x) : l(x) { l.exit(); } ~Free() { l.enter(); } };      // the sound goes on while a file is read
bool NfProcessor::openText(const std::string& name, std::vector<double>& to)
{
    const Free letGo(lock); juce::StringArray l; const auto f = NfHelper::folder().getChildFile(juce::String(name).fromLastOccurrenceOf("/", false, false)); if (! f.existsAsFile()) return false;
    f.readLines(l); for (auto& x : l) if (x.isNotEmpty()) to.push_back(x.getDoubleValue());
    return true;
}

// the birds that come with it, a preset, or the last sound
bool NfProcessor::openSound(const std::string& name, std::vector<float>& to, int& channels, double& soundRate)
{
    const int before = states;
    {
    const Free letGo(lock);
    const juce::String n(name); std::unique_ptr<juce::AudioFormatReader> in;
    if (n.startsWith("K_Bird "))
    {
        const auto file = n.replaceCharacter(' ', '_').upToFirstOccurrenceOf("_v1", false, false) + ".ogg";
        for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
            if (file == BinaryData::originalFilenames[i]) { int size = 0; const char* d = BinaryData::getNamedResource(BinaryData::namedResourceList[i], size); in.reset(formats.createReaderFor(std::make_unique<juce::MemoryInputStream>(d, (size_t) size, false))); }
    }
    else in.reset(formats.createReaderFor(NfHelper::folder().getChildFile(n.fromLastOccurrenceOf("/", false, false))));
    if (in == nullptr || in->lengthInSamples < 1 || in->lengthInSamples > 6000000 || in->numChannels < 1 || in->numChannels > 64 || in->lengthInSamples * in->numChannels > 60000000 || ! (in->sampleRate <= 768000)) return false;
    channels = (int) in->numChannels; soundRate = in->sampleRate; const int k = (int) in->lengthInSamples;
    juce::AudioBuffer<float> b(channels, k); if (! in->read(b.getArrayOfWritePointers(), channels, 0, k)) return false;
    to.resize((size_t) (k * channels)); for (int c = 0; c < channels; ++c) for (int i = 0; i < k; ++i) to[(size_t) (i * channels + c)] = b.getSample(c, i);
    }
    return before == states;                                        // a song state came meanwhile: that one counts
}

void NfProcessor::getStateInformation(juce::MemoryBlock& to)
{
    std::vector<float> st; st.reserve(1100000);
    std::vector<std::pair<int, double>> sl;
    {
        const juce::ScopedLock guard(lock);
        if (rate <= 0) for (auto* k : knobs) sl.push_back({ k->number, juce::jlimit(k->lo, k->hi, tidy((double) k->param->convertFrom0to1(k->param->getValue()), k->step)) });      // the host never started it: only the knobs, and no sound
        else
        {
        knobsToEngine(false);
        for (int i = 0; i < 64 && nf->v_stg_ready != 0; ++i) { nf->midiIn.clear(); nf->midiPos = 0; step(64, nullptr, nullptr); }      // a sound that was handed over a moment ago goes in first, or its name would be saved with the old sound
        nf->state = &st; nf->stateReading = false; nf->serialize(); nf->state = nullptr;
        for (int i = 0; i < NfEngine::sliderCount; ++i) sl.push_back({ NfEngine::sliders[i].number, *nf->SL[NfEngine::sliders[i].number] });
        }
    }
    juce::MemoryOutputStream o(to, false);
    o.writeInt(stateMagic); o.writeInt(1);
    o.writeInt((int) sl.size());
    for (auto& s : sl) { o.writeInt(s.first); o.writeDouble(s.second); }
    o.writeInt((int) st.size());
    for (float f : st) o.writeFloat(f);
}

void NfProcessor::setStateInformation(const void* data, int size)
{
    juce::MemoryInputStream in(data, (size_t) juce::jmax(0, size), false);
    if (size < 16 || in.readInt() != stateMagic || in.readInt() != 1) return;
    const int ns = in.readInt(); if (ns < 0 || ns > 64) return;
    std::vector<std::pair<int, double>> sl;
    for (int i = 0; i < ns; ++i) { const int n = in.readInt(); const double v = in.readDouble(); sl.push_back({ n, v }); }
    const int nf32 = in.readInt(); if (nf32 < 0 || (juce::int64) nf32 * 4 > in.getNumBytesRemaining()) return;
    std::vector<float> st((size_t) nf32);
    for (auto& f : st) f = in.readFloat();
    opening = juce::Time::getMillisecondCounter() - lastBlock.load() < 500;      // only while the host is playing it
    {
        const juce::ScopedLock guard(lock);
        begin(); ++states; if (nf32 > 0) started = true; helper.forget();      // the song's own sound, whatever was on its way
        if (startLoads.exchange(false) || loadingOne) nf->v_stg_ready = 0;
        soundTodo = 0; kindTodo = -1; pressTodo = 0; pressing = 0; loadingOne = false; still = 0;
        for (auto& s : sl)
            for (auto* k : knobs)
                if (k->number == s.first && std::isfinite(s.second)) *nf->SL[s.first] = juce::jlimit(k->lo, k->hi, s.second);
        if (nf32 > 0) { nf->state = &st; nf->statePos = 0; nf->stateReading = true; nf->serialize(); nf->state = nullptr; }
        nf->slider(); owed = settleTime; fresh = true;
        if (opening) tablesNow();
        for (auto* k : knobs) k->engine = *nf->SL[k->number];
    }
    for (auto* k : knobs)
    {
        k->param->setValueNotifyingHost(k->param->convertTo0to1((float) k->engine.load()));
        k->seen = k->param->convertFrom0to1(k->param->getValue());
    }
    opening = false;
    int kind; { const juce::ScopedLock guard(lock); kind = juce::jlimit(0, NfEngine::kindCount - 1, juce::roundToInt(nf->v_kind)); }
    showOutside(outSound, 0, false); soundSeen = 0; showOutside(outKind, kind, false); kindSeen = kind; showOutside(outPress, 0, false); pressSeen = 0; showOutside(outAbout, 0, false);
}

juce::AudioProcessorEditor* NfProcessor::createEditor() { return new NfEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NfProcessor(); }
