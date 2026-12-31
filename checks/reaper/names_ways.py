# puts every way of telling the host "the names are new" into JUCE's file; NF_TELL chooses one, NF_NAMELOG notes when the host asks
import sys, re
p = sys.argv[1]; s = open(p).read()
i = s.index("void nfNamesChanged()"); j = s.index("void audioProcessorChanged (AudioProcessor*", i)
s = s[:i] + '''void nfNamesChanged() { const char* w = std::getenv ("NF_TELL"); const int m = w ? std::atoi (w) : 1; ++nfTimes; nfSince = std::chrono::steady_clock::now(); nfNote ("--- told, way " + std::to_string (m));
        auto list = [&] (int32 n) { if (FUnknownPtr<Vst::IUnitHandler> h (componentHandler); h != nullptr) h->notifyProgramListChange ((Vst::ProgramListID) audioProcessor->getProgramParamID(), n); };
        auto again = [&] (int32 f) { if (componentHandler != nullptr) componentHandler->restartComponent (f); };
        if (m == 1 || m == 7) list (Vst::kAllProgramInvalid);
        if (m == 2) list (0);
        if (m == 3 || m == 7) again (Vst::kParamTitlesChanged);
        if (m == 4 || m == 7) again (Vst::kNoteExpressionChanged | Vst::kKeyswitchChanged);
        if (m == 5) again (Vst::kIoTitlesChanged);
        if (m == 8 || m == 9) list (Vst::kAllProgramInvalid);
        if (m == 9) again (Vst::kIoTitlesChanged | Vst::kParamTitlesChanged | Vst::kNoteExpressionChanged);
        if (m == 10) if (FUnknownPtr<Vst::IUnitHandler> h (componentHandler); h != nullptr) h->notifyUnitSelection (Vst::kRootUnitId);
        if (m == 6) again (Vst::kParamValuesChanged); }
    ''' + s[j:]
a = "namespace juce\n{"; assert a in s
s = s.replace(a, '''#include <fstream>
#include <string>
#include <chrono>
static int nfTimes = 0; static std::chrono::steady_clock::time_point nfSince;
static int nfWay() { const char* w = std::getenv ("NF_TELL"); return w ? std::atoi (w) : 1; }
static bool nfHush() { return nfWay() == 9 && std::chrono::steady_clock::now() - nfSince < std::chrono::seconds (3); }      // 9: for a moment there are no names at all
static void nfNote (const std::string& t) { if (const char* f = std::getenv ("NF_NAMELOG")) { static const auto t0 = std::chrono::steady_clock::now(); std::ofstream (f, std::ios::app) << std::chrono::duration_cast<std::chrono::seconds> (std::chrono::steady_clock::now() - t0).count() << " s " << t << "\\n"; } }
''' + a, 1)
a = "        if (auto name = audioProcessor->getNameForMidiNoteNumber (midiNote, 1))\n"; assert s.count(a) == 1
s = s.replace(a, '        nfNote ("N" + std::to_string (midiNote));\n' + a)
a = "        for (int i = 0; i <= 127; ++i)\n            if (audioProcessor->getNameForMidiNoteNumber (i, 1))"; assert s.count(a) == 1
s = s.replace(a, '        nfNote ("?"); if (nfHush()) return kResultFalse;\n' + a)
a = "tresult PLUGIN_API getProgramListInfo (Steinberg::int32 listIndex, Vst::ProgramListInfo& info) override\n    {\n"; assert s.count(a) >= 1
s = s.replace(a, a + '        nfNote ("L");\n')
a = "            info.programListId  = getProgramListCount() > 0\n                                ? static_cast<Vst::ProgramListID> (programParamID)"; assert s.count(a) == 1
s = s.replace(a, '            nfNote ("U");\n' + a + " + (nfWay() == 8 ? nfTimes : 0)")      # 8: another list each time; open(p, "w").write(s)
