#include "Processor.h"
#include "Editor.h"

namespace
{
    // these four belong to the REAPER version's helper scripts and microphone
    bool forReaperOnly(int n) { return n == 38 || n == 39 || n == 40 || n == 61; }
    constexpr int stateMagic = 0x4b4e4631;      // "KNF1"
    double tidy(double v, double step) { return step > 0 ? std::round(v / step) * step : v; }
}

NfProcessor::NfProcessor() : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)), nf(new NfEngine)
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

void NfProcessor::prepareToPlay(double sampleRate, int blockSize)
{
    const juce::ScopedLock sl(lock);
    keys.reset();
    if (sampleRate == rate) return;            // the engine only starts again for another sample rate, as in REAPER
    rate = sampleRate;
    nf->v_srate = rate; nf->v_samplesblock = blockSize;
    nf->v_tempo = 120; nf->v_ts_num = 4; nf->v_ts_denom = 4;
    nf->midiIn.reserve(4096);
    nf->init();
    knobsToEngine(true);
}

// A knob the host or the window moved goes to the engine. One the engine moved itself (a new sound type, Mega surprise) is left alone here and comes
// back to the window in timerCallback.
void NfProcessor::knobsToEngine(bool all)
{
    bool any = all;
    for (auto* k : knobs)
    {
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
    keys.processNextMidiBuffer(midi, 0, n, true);
    out.clear();
    if (n <= 0 || rate <= 0 || out.getNumChannels() < 1) return;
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
    if (nf->v_want_undo != 0.0 && nf->v_an == 0.0) { nf->v_want_undo = 0; nf->v_rq_snap = 1; }   // the REAPER version's window does this: a step for Undo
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
        }
    }
    for (auto* k : knobs)
    {
        const float now = k->param->convertFrom0to1(k->param->getValue());
        const double e = k->engine.load();
        if (now != k->seen.load() || std::fabs(e - (double) now) <= 0.51 * k->step + 1e-6) continue;
        k->param->beginChangeGesture();
        k->param->setValueNotifyingHost(k->param->convertTo0to1((float) e));
        k->param->endChangeGesture();
        float was = now;                        // shown and known: if somebody turns it straight back, that counts as a change
        k->seen.compare_exchange_strong(was, k->param->convertFrom0to1(k->param->getValue()));
    }
}

void NfProcessor::press(double NfEngine::* wish, double value)
{
    const juce::ScopedLock sl(lock);
    if (wishes.size() < 64) wishes.push_back({ wish, value });
}

NfProcessor::Look NfProcessor::look()
{
    const juce::ScopedLock sl(lock);
    Look k;
    k.kind = (int) nf->v_kind; k.sound = nf->v_nsnd > 0; k.note = (int) nf->v_note_n; nf->v_note_n = 0;
    k.busy = nf->v_working != 0 || nf->v_stg_ready != 0;
    k.pads = k.sound && (k.kind == 7 || k.kind == 8 || k.kind == 11);
    if (k.pads) for (int i = 0; i < 16; ++i) { k.pad[i] = (int) nf->M[(long) nf->v_pdt + i * 8 + 6]; k.padReady[i] = nf->v_kit_ok != 0 || i < (int) nf->v_kp; }
    std::string s;
    for (int i = 0; i < 100; ++i) { const int c = (int) nf->M[(long) nf->v_nam + i]; if (c <= 0) break; s += (char) c; }
    while (! s.empty() && ! juce::CharPointer_UTF8::isValidString(s.data(), (int) s.size())) s.pop_back();
    k.name = juce::String::fromUTF8(s.data(), (int) s.size());
    k.version = (k.name + juce::String(nf->v_nsnd) + "/" + juce::String(nf->M[(long) nf->v_snd + (long) (nf->v_nsnd / 3)], 9)).hashCode() & 0x7fffffff;
    return k;
}

std::vector<float> NfProcessor::shape(int points)
{
    std::vector<float> v((size_t) points, 0.0f);
    const juce::ScopedLock sl(lock);
    const long n = (long) nf->v_nsnd, at = (long) nf->v_snd; if (n < 1) return v;
    const long hop = juce::jmax(1L, n / points / 64); float top = 1.0e-6f;
    for (int i = 0; i < points; ++i)
    {
        const long to = (long) ((juce::int64) (i + 1) * n / points);
        for (long k = (long) ((juce::int64) i * n / points); k < to; k += hop) v[(size_t) i] = juce::jmax(v[(size_t) i], (float) std::fabs(nf->M[at + k]));
        top = juce::jmax(top, v[(size_t) i]);
    }
    for (auto& x : v) x = std::sqrt(x / top);
    return v;
}

// the same steps as load_file in the REAPER version: one channel, every few samples joined above 50 kHz, 20 seconds at most
juce::String NfProcessor::loadSound(const juce::File& f)
{
    std::unique_ptr<juce::AudioFormatReader> in(formats.createReaderFor(f));
    if (in == nullptr) return "I can't read that kind of file here.";
    const double sr = in->sampleRate; const int nc = (int) in->numChannels;
    if (nc < 1 || sr < 4000) return "I can't read that kind of file here.";
    const int dv = sr > 50000 ? (int) std::floor(sr / 44000) : 1;
    const long most = (long) nf->v_smax;
    const long whole = (long) (in->lengthInSamples / dv);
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
    auto nameText = f.getFileName();
    while (nameText.getNumBytesAsUTF8() > 60) nameText = nameText.dropLastCharacters(1);      // never half a letter
    const auto* letters = nameText.toRawUTF8();

    const juce::ScopedLock sl(lock);
    if (nf->v_stg_ready != 0 || nf->v_an != 0) return "Still listening to the last one. Try again in a moment.";
    std::memcpy(nf->M + (long) nf->v_stg, snd.data(), snd.size() * sizeof(double));
    nf->v_stg_n = (double) n; nf->v_stg_sr = sr / dv;
    nf->u_nam_keep();
    double* name = nf->M + (long) nf->v_nam;
    std::fill(name, name + 100, 0.0);
    for (int i = 0; i < 60 && letters[i] != 0; ++i) name[i] = (double) (unsigned char) letters[i];
    nf->v_stg_kept = 0;
    nf->M[(long) nf->v_srcs] = 0; nf->M[(long) nf->v_srcs + 26] = 0;
    nf->v_stg_ready = 1;
    return whole > n ? "Only the first 20 seconds were loaded." : juce::String();
}

void NfProcessor::getStateInformation(juce::MemoryBlock& to)
{
    std::vector<float> st; st.reserve(1100000);
    std::vector<std::pair<int, double>> sl;
    {
        const juce::ScopedLock guard(lock);
        if (rate > 0) knobsToEngine(false);
        nf->state = &st; nf->stateReading = false; nf->serialize(); nf->state = nullptr;
        for (int i = 0; i < NfEngine::sliderCount; ++i) sl.push_back({ NfEngine::sliders[i].number, *nf->SL[NfEngine::sliders[i].number] });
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
    {
        const juce::ScopedLock guard(lock);
        if (rate <= 0) { rate = 44100; nf->v_srate = rate; nf->v_samplesblock = 512; nf->v_tempo = 120; nf->v_ts_num = nf->v_ts_denom = 4; nf->midiIn.reserve(4096); nf->init(); }
        for (auto& s : sl)
            for (auto* k : knobs)
                if (k->number == s.first && std::isfinite(s.second)) *nf->SL[s.first] = juce::jlimit(k->lo, k->hi, s.second);
        nf->state = &st; nf->statePos = 0; nf->stateReading = true; nf->serialize(); nf->state = nullptr;
        nf->slider(); owed = settleTime; fresh = true;
        for (auto* k : knobs) k->engine = *nf->SL[k->number];
    }
    for (auto* k : knobs)
    {
        k->param->setValueNotifyingHost(k->param->convertTo0to1((float) k->engine.load()));
        k->seen = k->param->convertFrom0to1(k->param->getValue());
    }
}

juce::AudioProcessorEditor* NfProcessor::createEditor() { return new NfEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NfProcessor(); }
