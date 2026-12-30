#!/bin/bash
# K_Make plugin v1.03 - a newer NoiseFinder goes in, a checked plugin comes out (Linux; the Mac and Windows build is .github/workflows/build.yml, with the same source).
#   bash "K_Make plugin v1.03.sh" <K_NoiseFinder vX.jsfx> [folder with recordings (.wav)]
# Needs clang, g++, nasm, cmake, python3 with numpy, and for the window libs: libxrandr-dev libxinerama-dev libxcursor-dev libxext-dev libxi-dev libasound2-dev libgl-dev
set -e
here="$(cd "$(dirname "$0")" && pwd)"; export NF="$(realpath "$1")"; export NF_WAVS="${2:-}"; export NF_BUILD="${NF_BUILD:-$here/build}"; J="${JOBS:-4}"; mkdir -p "$NF_BUILD"; cd "$NF_BUILD"
[ -d WDL ] || git clone -q --depth 1 https://github.com/justinfrankel/WDL.git
[ -d JUCE ] || git clone -q --depth 1 -b 9.0.7 https://github.com/juce-framework/JUCE.git
echo "1. translate"; python3 "$here/tools/K_Plugin words v1.00.py" "$NF" words.jsfx; python3 "$here/tools/K_JSFX to C v1.02.py" words.jsfx "$here/Engine" "$here/tools/K_JSFX runner v1.4.py"
echo "2. the original in REAPER's published compiler, and the translation"; E=WDL/WDL/eel2; F="-O2 -w -fPIC -DWDL_FFT_REALSIZE=8 -DNDEBUG"
if [ ! -f fft.o ]; then nasm -D AMD64ABI -f elf64 $E/asm-nseel-x64-sse.asm -o asm.o; for f in caltab compiler eval lextab ram yylex cfunc; do [ -f $E/nseel-$f.c ] && gcc $F -c $E/nseel-$f.c; done; gcc $F -c WDL/WDL/fft.c; fi
g++ $F -IWDL -c "$here/checks/original.cpp"; g++ -shared -Wl,-Bsymbolic -o libref.so asm.o nseel-*.o fft.o original.o 2>/dev/null
for f in nf_base nf_engine; do clang++ -std=c++17 -O2 -fPIC -w -ffp-contract=off -c "$here/Engine/$f.cpp" & done; wait
clang $F -c "$here/Engine/fft.c" -o fft_new.o; clang++ -std=c++17 -O2 -fPIC -w -I"$here/Engine" -shared -Wl,-Bsymbolic -o libnew.so "$here/checks/engine.cpp" nf_base.o nf_engine.o fft_new.o
echo "3. the plugin"; cmake -S "$here" -B plugin -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DJUCE_PATH="$NF_BUILD/JUCE" -DNF_CHECK=ON > cmake.log; cmake --build plugin -j$J > build.log 2>&1 || { tail -20 build.log; exit 1; }
echo "4. compare: every sound type, buttons, random settings, the plugin itself"; export JOBS=$J; cd "$here/checks"
python3 compare_sounds.py 0 0 ${N1:-38} | grep -v "^same"; python3 compare_buttons.py 0 ${N2:-40}; python3 compare_sounds.py 1 0 ${N3:-60}; python3 compare_pads.py 0 ${N5:-18}; python3 compare_plugin.py 0 ${N4:-12}; xvfb-run -a python3 window_use.py "$(find "$NF_BUILD/plugin" -name nf_check -type f | head -1)" "$(ls "$NF_BUILD"/*.wav | head -1)" "$NF_BUILD/used" | tail -1
xvfb-run -a python3 outside.py "$(find "$NF_BUILD/plugin" -name nf_check -type f | head -1)" "$NF_BUILD/outside" | tail -1
echo "5. plugin checker"; cd "$NF_BUILD"; [ -x pluginval ] || { curl -sSL -o pv.zip https://github.com/Tracktion/pluginval/releases/latest/download/pluginval_Linux.zip; python3 -m zipfile -e pv.zip . ; chmod +x pluginval; }
xvfb-run -a ./pluginval --validate-in-process --strictness-level 10 --timeout-ms 120000 plugin/K_Noisefinder_artefacts/Release/VST3/K_Noisefinder.vst3 > pluginval.log 2>&1 || true; tail -1 pluginval.log
