# K_Noisefinder, the VST3 and AU

The sound part is never typed by hand here: `tools/K_JSFX to C v1.01.py` turns the REAPER plugin's own code into `Engine/nf_engine.*`. Change the .jsfx, never those two files.

**A newer NoiseFinder:** `bash "K_Make plugin v1.01.sh" "<K_NoiseFinder vX.jsfx>" "<folder with .wav recordings>"` (Linux). It translates, builds the VST3, compares it with the original in REAPER's own published compiler (WDL eel2), and runs pluginval. Every "wrong" must be 0 and the last line SUCCESS.

**Nobody's own sounds go into a public build**: no presets, samples, recordings or learned likes. Everybody makes their own.

**Mac (VST3 and AU, Intel and Apple silicon) and Windows (VST3):** `.github/workflows/build.yml`, run by GitHub at every push. It builds, installs the zips by following the notes in `notes/`, runs Apple's auval and pluginval on the installed plugin, plays every sound type and compares it with Linux, and tries damaged songs and other sample rates. Start it by hand with "draft" on to get the zips in a draft release. Windows needs clang (`-T ClangCL`).

- `Engine/nf_base.*`: memory, random numbers, fft and REAPER's small print. `Engine/fft.*`, `eel_fft.h`: from Cockos' WDL (free licence, keep the notice).
- `Source/`: the plugin around it and a simple window. The black glass window, presets and Find noises come later.
- `checks/`: the comparisons. `compare_pads.py`: pad envelopes, pad lengths, kits from before v1.41 and the mod wheel. `compare_plugin.py` drives the plugin's own code: loading, knobs, notes, the song's time, saving, reopening.

REAPER's small print that mattered (each one was a real difference until it was copied):
1. Order: `%` before `/` before `*`; `-` before `+`; `&&` and `||` count the same, left to right.
2. `=` stores 0 for infinite, undefined or vanishingly small results (a division by zero gives 0).
3. A function's own numbers keep their last value, one set for each section (@block, @sample and so on).
4. `rand(x)` works in whole numbers: rand(0.5) and rand(1.2) both give 0 to 1. The test simulator doesn't do this.
5. `pow(2, x)` has to be hidden from clang, or it rounds differently.

If the shape of the window's code changes, look at: `load_file` (copied by hand in `Processor.cpp`), `kindname` (the names of the sound types), the `rq_...` wishes, and `want_undo`, which the window turns into `rq_snap`.

The random numbers start from the clock in the finished plugin, so two copies don't make the same surprises.

**Open:** pluginval crashed once on Linux (seed 0x263769d, after its last test) and not in over 200 runs since. Cause unknown.
