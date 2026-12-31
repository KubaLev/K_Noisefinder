# K_Noisefinder, the VST3 and AU

The sound and the window are never typed by hand here: `tools/K_JSFX to C v1.02.py` turns the REAPER plugin's own code, its @gfx window too, into `Engine/nf_engine.*`; before that `tools/K_Plugin words v1.00.py` changes the few sentences that talk about REAPER. Change the .jsfx, never those two files.

**A newer NoiseFinder:** `bash "K_Make plugin v1.03.sh" "<K_NoiseFinder vX.jsfx>" "<folder with .wav recordings>"` (Linux). It translates, builds the VST3, compares it with the original in REAPER's own published compiler (WDL eel2), and runs pluginval. Every "wrong" must be 0 and the last line SUCCESS.

**Nobody's own sounds go into a public build**: no presets, samples, recordings or learned likes. Everybody makes their own.

**Mac (VST3 and AU, Intel and Apple silicon) and Windows (VST3):** `.github/workflows/build.yml`, run by GitHub at every push. It builds, installs the zips by following the notes in `notes/`, runs Apple's auval and pluginval on the installed plugin, plays every sound type and compares it with Linux, and tries damaged songs and other sample rates. The Mac zip holds one normal installer (`tools/K_Make Mac installer v1.00.sh`), not signed with an Apple account. `reaper.yml` uses the finished zip in REAPER, `installer.yml` opens the installer like a download, `everywhere.yml` installs the zips on every Mac and Windows GitHub has and uses the plugin in other programs (`checks/hosts/`); all three by hand. Windows needs clang (`-T ClangCL`).

- `Engine/nf_base.*`: memory, random numbers, fft and REAPER's small print. `Engine/fft.*`, `eel_fft.h`: from Cockos' WDL (free licence, keep the notice).
- `Source/`: `Processor` the plugin around the engine; `Editor` the window and its menus, on a thread of its own; `Painter` paints the list of drawings the engine's window code writes down; `Helper` what the REAPER version's Lua script does: presets, the last sound, the microphone, finding noises. `Art/`: the front's pictures and twelve CC0 birds.
- What people make goes in `~/Library/Application Support/K_Noisefinder` (Windows: `%APPDATA%\K_Noisefinder`), in the same small text files as the REAPER version.
- **Four parameters outside the window** (30 December 2026): Sound (0 what is loaded, 1 to 12 the birds, then the recordings under Find noises), Sound type, Surprise (goes back to Ready when it's done) and About. They stand only in the host's own list, so that anything that can turn a plugin's parameters, an AI tool too, can choose a sound in any DAW. `NfProcessor::outside()` does one thing after the other. They act only when turned, never when a song opens; none reaches the search or the microphone, and there's no AI and no connection in the plugin. A new, empty instance opens with another sound made from the recording of the instance before it, or from the robin the first time, also with its window closed; Back is the sound of the instance before. Keep the parameters to 64 at most: above that Ableton Live shows none by itself. `checks/outside.py` tests it, and `reaper.yml` turns them in REAPER.
- **One change in JUCE's VST3 part**, made by `CMakeLists.txt` when it's fetched: while a song plays, JUCE lets a turned parameter arrive only with the next block of sound. REAPER closes its sound device after a render when it isn't in front, so nothing arrived any more. With no block for half a second it now goes in directly. If a newer JUCE looks different there, the build stops and says so.
- `checks/`: the comparisons. `compare_pads.py`: pad envelopes, pad lengths, kits from before v1.41 and the mod wheel. `compare_plugin.py` drives the plugin's own code: loading, knobs, notes, the song's time, saving, reopening. `window_use.py` presses the window's buttons and looks at what happens.

REAPER's small print that mattered (each one was a real difference until it was copied):
1. Order: `%` before `/` before `*`; `-` before `+`; `&&` and `||` count the same, left to right.
2. `=` stores 0 for infinite, undefined or vanishingly small results (a division by zero gives 0).
3. A function's own numbers keep their last value, one set for each section (@block, @sample and so on).
4. `rand(x)` works in whole numbers: rand(0.5) and rand(1.2) both give 0 to 1. The test simulator doesn't do this.
5. `pow(2, x)` has to be hidden from clang, or it rounds differently.

If the shape of the window's code changes, look at: `load_file` (copied by hand in `Processor.cpp`), `kindname` (the names of the sound types), the `rq_...` wishes, and the numbers in shared memory (`gmem`) that `Helper.cpp` answers to.

The random numbers start from the clock in the finished plugin, so two copies don't make the same surprises.

**Open:** pluginval crashed once on Linux (seed 0x263769d, after its last test) and not in over 200 runs since. Cause unknown.
