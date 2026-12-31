#include <juce_audio_utils/juce_audio_utils.h>
#if JUCE_WINDOWS
#include "WindowsSound.h"
#undef NOMINMAX
#define NOMINMAX 1
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <propvarutil.h>
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "ole32.lib")

namespace
{
    template <class T> struct Held { T* p = nullptr; ~Held() { if (p != nullptr) p->Release(); } T* operator->() const { return p; } T** at() { return &p; } };
    struct Com { HRESULT r = CoInitializeEx(nullptr, COINIT_MULTITHREADED); ~Com() { if (SUCCEEDED(r)) CoUninitialize(); } };
    struct Foundation
    {
        HMODULE plat = LoadLibraryW(L"mfplat.dll"), rw = LoadLibraryW(L"mfreadwrite.dll"); bool on = false;
        decltype(&MFShutdown) down = nullptr; decltype(&MFCreateMediaType) type = nullptr; decltype(&MFCreateSourceReaderFromURL) reader = nullptr;
        Foundation()
        {
            if (plat == nullptr || rw == nullptr) return;
            auto get = [](HMODULE m, const char* n) { return (void*) GetProcAddress(m, n); };
            auto up = (decltype(&MFStartup)) get(plat, "MFStartup"); down = (decltype(&MFShutdown)) get(plat, "MFShutdown"); type = (decltype(&MFCreateMediaType)) get(plat, "MFCreateMediaType"); reader = (decltype(&MFCreateSourceReaderFromURL)) get(rw, "MFCreateSourceReaderFromURL");
            on = up != nullptr && down != nullptr && type != nullptr && reader != nullptr && SUCCEEDED(up(MF_VERSION, MFSTARTUP_LITE));
        }
        ~Foundation() { if (on) down(); if (rw != nullptr) FreeLibrary(rw); if (plat != nullptr) FreeLibrary(plat); }
    };
}

bool nfOnlyInTheCloud(const juce::File& f)
{
    const DWORD a = GetFileAttributesW(f.getFullPathName().toWideCharPointer());
    return a != INVALID_FILE_ATTRIBUTES && (a & (FILE_ATTRIBUTE_OFFLINE | 0x00400000 /* recall on data access */ | 0x00040000 /* recall on open */)) != 0;
}

bool nfWindowsSound(const juce::File& from, const juce::File& to, double longest, const std::function<bool()>& stop)
{
    Com com; Foundation mf; if (! mf.on) return false;
    Held<IMFSourceReader> r; if (FAILED(mf.reader(from.getFullPathName().toWideCharPointer(), nullptr, r.at()))) return false;
    const DWORD sound = (DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM;
    PROPVARIANT v; PropVariantInit(&v);
    if (SUCCEEDED(r->GetPresentationAttribute((DWORD) MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &v))) { const double s = (double) v.uhVal.QuadPart * 1e-7; PropVariantClear(&v); if (s > longest) return false; }
    r->SetStreamSelection((DWORD) MF_SOURCE_READER_ALL_STREAMS, FALSE); if (FAILED(r->SetStreamSelection(sound, TRUE))) return false;
    Held<IMFMediaType> want; if (FAILED(mf.type(want.at()))) return false;
    want->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio); want->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float);
    if (FAILED(r->SetCurrentMediaType(sound, nullptr, want.p))) return false;
    std::unique_ptr<juce::AudioFormatWriter> w; UINT32 channels = 0, rate = 0; std::vector<float> mono; bool any = false; double most = 0;
    while (! stop())
    {
        DWORD flags = 0; Held<IMFSample> s; if (FAILED(r->ReadSample(sound, 0, nullptr, &flags, nullptr, s.at()))) break;
        if (channels == 0 || (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) != 0)
        {
            Held<IMFMediaType> is; UINT32 c = 0, h = 0; if (FAILED(r->GetCurrentMediaType(sound, is.at()))) break;
            is->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &c); is->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &h);
            if (c < 1 || c > 64 || h < 4000 || h > 768000 || (rate != 0 && h != rate)) break;
            channels = c; rate = h; most = longest * h;
        }
        if (w == nullptr)
        {
            std::unique_ptr<juce::OutputStream> o(to.createOutputStream()); if (o == nullptr) return false;
            w = juce::WavAudioFormat().createWriterFor(o, juce::AudioFormatWriterOptions().withSampleRate(rate).withNumChannels(1).withBitsPerSample(32).withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
            if (w == nullptr) return false;
        }
        if (s.p != nullptr)
        {
            Held<IMFMediaBuffer> b; BYTE* d = nullptr; DWORD n = 0; if (FAILED(s->ConvertToContiguousBuffer(b.at())) || FAILED(b->Lock(&d, nullptr, &n))) break;
            const size_t k = n / sizeof(float) / channels; const auto* x = (const float*) d; mono.assign(k, 0.0f);
            for (size_t i = 0; i < k; ++i) { for (UINT32 c = 0; c < channels; ++c) mono[i] += x[i * channels + c]; mono[i] /= (float) channels; }
            b->Unlock(); const float* q[] = { mono.data() }; if (k > 0) { if (! w->writeFromFloatArrays(q, 1, (int) k)) return false; any = true; most -= (double) k; }
        }
        if ((flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR)) != 0 || most < 0) break;
    }
    w.reset(); return any && ! stop();
}
#endif
