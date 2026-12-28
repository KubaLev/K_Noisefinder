#include "Processor.h"
#include "Editor.h"
#include "BinaryData.h"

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

void NfProcessor::begin()
{
    if (rate > 0) return;
    rate = 44100; nf->v_srate = rate; nf->v_samplesblock = 512; nf->v_tempo = 120; nf->v_ts_num = nf->v_ts_denom = 4; nf->midiIn.reserve(4096); nf->init();
}

void NfProcessor::prepareToPlay(double sampleRate, int blockSize)
{
    const juce::ScopedLock sl(lock);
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
    if (helperOn) helper.tick();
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

const char* const NfProcessor::cantRead = "I can't read that kind of file here.";

// the same steps as load_file in the REAPER version: one channel, every few samples joined above 50 kHz, 20 seconds at most
juce::String NfProcessor::loadSound(const juce::File& f)
{
    std::unique_ptr<juce::AudioFormatReader> in(formats.createReaderFor(f));
    if (in == nullptr) return cantRead;
    const double sr = in->sampleRate; const int nc = (int) in->numChannels;
    if (nc < 1 || sr < 4000) return cantRead;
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

bool NfProcessor::openText(const std::string& name, std::vector<double>& to)
{
    juce::StringArray l; const auto f = NfHelper::folder().getChildFile(juce::String(name).fromLastOccurrenceOf("/", false, false)); if (! f.existsAsFile()) return false;
    f.readLines(l); for (auto& x : l) if (x.isNotEmpty()) to.push_back(x.getDoubleValue());
    return true;
}

// the birds that come with it, a preset, or the last sound
bool NfProcessor::openSound(const std::string& name, std::vector<float>& to, int& channels, double& soundRate)
{
    struct Free { juce::CriticalSection& l; explicit Free(juce::CriticalSection& x) : l(x) { l.exit(); } ~Free() { l.enter(); } } letGo(lock);      // the sound goes on while the file is read
    const juce::String n(name); std::unique_ptr<juce::AudioFormatReader> in;
    if (n.startsWith("K_Bird "))
    {
        const auto file = n.replaceCharacter(' ', '_').upToFirstOccurrenceOf("_v1", false, false) + ".ogg";
        for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
            if (file == BinaryData::originalFilenames[i]) { int size = 0; const char* d = BinaryData::getNamedResource(BinaryData::namedResourceList[i], size); in.reset(formats.createReaderFor(std::make_unique<juce::MemoryInputStream>(d, (size_t) size, false))); }
    }
    else in.reset(formats.createReaderFor(NfHelper::folder().getChildFile(n.fromLastOccurrenceOf("/", false, false))));
    if (in == nullptr || in->lengthInSamples < 1 || in->lengthInSamples > 6000000) return false;
    channels = (int) in->numChannels; soundRate = in->sampleRate; const int k = (int) in->lengthInSamples;
    juce::AudioBuffer<float> b(channels, k); if (! in->read(b.getArrayOfWritePointers(), channels, 0, k)) return false;
    to.resize((size_t) (k * channels)); for (int c = 0; c < channels; ++c) for (int i = 0; i < k; ++i) to[(size_t) (i * channels + c)] = b.getSample(c, i);
    return true;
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
        begin();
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
