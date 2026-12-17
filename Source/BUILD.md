# Nectra Prism 1.0.0 RC1 — build notes and historical tests

Run these commands in Source. Use a working copy because the checks can overwrite example exports. No Python, browser runtime, or model downloads are required by the VST3. The editor is a self-contained HTML file. The C++ DSP sources are shared between the two builds.

## Windows x64 cross-build and Korean audio editor

    python3 -m pip install ziglang==0.14.1
    python3 Build.py
    python3 StudioBuild.py

Build.py writes out/NectraPrism.vst3 and ../PrismCheck.exe. Copy the complete bundle into the same folder as PrismCheck.exe before opening the checker. It loads that adjacent bundle with an absolute path. A command-line argument suppresses the final Enter prompt. The checker does not install any components and does not open an audio device. The Windows checker attaches the editor to a hidden parent, resizes it, sends paint messages and detaches it. StudioBuild.py compiles Bridge.cpp for WebAssembly and embeds the resulting engine and four example recordings into ../Nectra-Prism-Editor-0.20.1-KO.html.

## Native tests on x86-64 Linux

    mkdir -p NectraPrism.vst3/Contents/x86_64-linux
    mod=NectraPrism.vst3/Contents/x86_64-linux/NectraPrism.so
    g++ -std=c++17 -O3 -Ivendor -fPIC -shared -fvisibility=hidden Plugin.cpp -o "$mod"
    g++ -std=c++17 -O2 -Ivendor Verify.cpp -ldl -o verify
    ./verify "$mod"
    g++ -std=c++17 -O3 -Ivendor Checks.cpp -o checks
    ./checks ../Samples/Demo-Restore.qtp ../Samples/Discord-Prism.qtp
    python3 -m pip install numpy scipy pedalboard==0.9.26
    python3 Host.py NectraPrism.vst3

The binary integration test uses the VST3 factory interface. The internal checks also exercise the fake host handler, sample-rate handling, sidechain, profile state, and discrete mode switching. Mode is a non-automatable parameter. The native editor requests kLatencyChanged on the UI thread. A mode change resets DSP history. Test transitions with playback stopped. UI and host parameters are applied at block boundaries. The last automation point wins within a block. The plugin uses internal float32 arithmetic.

## Speech regression test

    python3 -m pip install espeakng-loader==0.2.4
    g++ -std=c++17 -O3 Baseline010/Render.cpp -o prism010
    g++ -std=c++17 -O3 Render.cpp -o render
    OPENBLAS_NUM_THREADS=1 python3 VoiceTest.py ./prism010 ./render --test
    OPENBLAS_NUM_THREADS=1 python3 Bench.py ./prism010 ./render --test
    g++ -O3 -std=c++17 Timing.cpp -o timing
    ./timing

Run in a working copy. VoiceTest.py --test writes the Room fixtures and Voice-HQ.qtp into ../Samples. It requires FFmpeg with Flite. The Korean speech generator may vary slightly across runs. Both builds see the exact same generated audio within each run. The CLI reads the original 27 control floats per input and defaults to the Neural model for regression tests. For pre-calibrated desk fixtures append warm 0 for Classic or warm 1 for Neural. The actual Discord preset uses Classic. Upgrade.py accepts an old and new compiled Linux bundle and tests 0.10 host state transfer.

## Model

The two output heads predict separate additive noise and late reflection power fractions in 20 bands. All 120 features use the current frame or earlier averages. The 41 ms history uses past samples and introduces no additional lookahead. The model was trained on synthetic Korean and English speech and simulated rooms at 48 kHz. To train again in a scratch copy, install scikit-learn 1.8.0 and threadpoolctl alongside the test dependencies. Run OPENBLAS_NUM_THREADS=1 python3 TrainVoice.py to replace VoiceWeights.h. The shipped run reached the 100-epoch budget before automatic convergence. The existing Desk and Classic weights are frozen. No training or network calls occur at runtime.

## Design

Restore.h holds four specializations, each with its own analysis window and noise profile. Monitor reuses the 128-point spectrum for desk detection. Balanced, HQ and Ultra apply a short pass after waveform repair, then perform longer spectral processing. The extra delay is fixed within those modes even when the mask is neutral. This keeps phase alignment independent of the desk faders. The dry input is tapped before reference subtraction and delayed by the entire chain for bypass and difference listening.

Preset variant 13 stores 28 normalized double values as before plus a uint32 route and a zero uint32. The high flag (bit 20) selects serial operation. Five nibbles encode one module each, first slot in the low nibble. The low three bits select module 1 through 5, bit 3 bypasses that slot. Absent entries are zero at the end. Duplicates and unknown values are rejected. The project state's formerly reserved uint32 stores the route shifted left by one, with bit zero retaining the voice selection. Earlier settings fall back to the shared path. Chain.h is included in both builds. Native chain edits are saved in project state and are not separate automation lanes.

## Additional tests

    g++ -std=c++17 -O3 -Ivendor CompareChain.cpp -o compare
    mkdir -p snapshots
    python3 -m pip install playwright
    python3 BrowserTest.py /path/to/chromium snapshots ./compare
    python3 PhaseTest.py /path/to/chromium

BrowserTest.py writes the two generated examples in Samples. Run in a working copy. Upgrade011.py expects independently compiled Linux 0.13 and 0.14 bundles and compares the imported neural state across all four modes. Browser code uses the same compiled C++ chain with latency compensation. Spectral selection, preview, and interpolation are offline JavaScript tools in Studio.template.html. 

## Repair Assistant

The native input tap scans 5 seconds before processing. The UI reads a completed snapshot, constructs a proposal and waits for explicit approval. The WebAssembly bridge uses the same Analyzer and Proposal on the entire timeline or the chosen interval. Neither path records raw input in the analyzer. The proposal is rule-based. The prior voice and desk weights are unchanged. The 0.13 preset and processor state formats remain in use.

Run from Source in a working copy with the test dependencies above.

    g++ -std=c++17 -O3 -Ivendor AssistantChecks.cpp -o assist
    python3 -c "from scipy.io import wavfile as w; import sys; sys.stdout.buffer.write((w.read('../Samples/Desk.wav')[1][:240000].astype('<f4')/32768).tobytes())" | ./assist
    python3 AssistantBrowser.py /path/to/chromium snapshots

The browser test exports Assist-Discord.qtp, Assist-Archive.qtp and the 0.21 listening comparison. Repeat the native preset checks after generating them.

## 0.18 overlap mask

Desk.h retains the existing 96-input short-window classifier. The auxiliary 160 → 72 → 48 → 32 MLP uses those features, the first classifier's estimates, a delayed short average and per-band background distribution. A confidence rule limits extra attenuation where the models disagree. Keyboard and mouse estimates remain individually controllable. At 44.1 and 48 kHz, integrated Monitor reuses its existing spectrum and other paths use the short pass. Both channels share attenuation. The second model is inactive for other rates and when the desk controls are zero. Voice.h, the voice weights and the existing classifier weights are unchanged. No additional lookahead, network access or model installation is required to use the binaries.

Run the following from Source on Linux. OLD must point to the Source folder of release 0.17 with the 0.14 plugin code. OLD_BUNDLE and NEW_BUNDLE refer to separate Linux VST3 builds. Keep a working copy for rendering test fixtures. Run AssistantBrowser.py before the 0.18 desktop parity check if regenerating the fixtures. Upgrade011.py is historical and checks earlier DSP revisions. State018.py accounts for the intentional signal change.

    python3 -m pip install numpy==2.3.5 scipy==1.17.0 scikit-learn==1.8.0 espeakng-loader==0.2.4 threadpoolctl pedalboard==0.9.26
    g++ -O3 -std=c++17 -I"$OLD" -I"$OLD/vendor" OverlapHost.cpp -o oldhost
    g++ -O3 -std=c++17 -I. -Ivendor OverlapHost.cpp -o newhost
    OPENBLAS_NUM_THREADS=1 python3 OverlapBench.py ./oldhost ./newhost
    OPENBLAS_NUM_THREADS=1 python3 OverlapHoldout.py "$OLD_BUNDLE" "$NEW_BUNDLE"
    python3 State018.py "$OLD_BUNDLE" "$NEW_BUNDLE"
    g++ -O3 -std=c++17 -I. -Ivendor CallTime.cpp -o calltime
    python3 -c "from scipy.io import wavfile; import sys; sys.stdout.buffer.write((wavfile.read('../Samples/Desk.wav')[1][:384000].astype('<f4')/32768).tobytes())" | ./calltime

FFmpeg with the Flite source is needed for synthetic English speech. eSpeak NG supplies Korean speech. OverlapBench.py uses the same audio for each pair, but regeneration can vary slightly between runs. The 12-scene set informed a second training run with separate filtering of typing and room noise. The eight independent examples in OverlapHoldout.py use different utterances and a different impact generator. No real microphone recordings are part of these scores. The comparison WAV in Samples is the native host result from the fixed Desk.wav input.

For optional retraining, keep the original OverlapWeights.h and run in a scratch copy. Training rewrites that header, so rebuild all three targets afterwards.

    OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 python3 TrainOverlap.py

TrainOverlap.py uses a fixed NumPy seed and the pre-existing DeskWeights.h. The shipped run reached the configured 62-epoch cap. Floating-point and speech-synthesis implementations can affect reproducibility.

## Layout and display checks

Run on Linux with the previous 0.18 Source path in OLD. Use distinct Linux VST3 bundle paths for OLD_BUNDLE and NEW_BUNDLE. These tests use synthetic speech and non-musical test signals.

    g++ -std=c++17 -O2 -Ivendor PanelTest.cpp -o panel
    ./panel ../Samples/Desk.wav 3 >screen.txt
    python3 LayoutPreview.py panel.png 920 694
    python3 PreviewBrowser.py "$CHROMIUM" browser.png
    sed -n '/^struct Spectrum {/,/^};/p' "$OLD/Editor.h" >Spectrum018.h
    g++ -std=c++17 -O3 -Ivendor DisplayTime.cpp -o display
    ./display ../Samples/Desk.wav
    python3 -c "import wave,numpy as np;f=wave.open('../Samples/Desk.wav','rb');(np.frombuffer(f.readframes(384000),'<i2').astype('f')/32768).tofile('speech.raw')"
    g++ -std=c++17 -O3 -I"$OLD" -I"$OLD/vendor" CallTime.cpp -o before
    g++ -std=c++17 -O3 -I. -Ivendor CallTime.cpp -o after
    for v in before after after before before after after before; do taskset -c 2 ./$v <speech.raw; done

Choose a permitted CPU for taskset. The panel accepts page indices 0 through 6 with an optional final en argument. Test the Windows adapter separately on Windows. Keep the host idle during quality and routing changes.

## 0.20 callback and state checks

Run in Source on x86-64 Linux. Set OLD19 to the prior release Source path, CPU to an allowed logical CPU and B19 and B20 to independently compiled Linux module bundle paths. The portable variant is built with -DPRISM_PORTABLE. WebAssembly always uses the portable path.

    g++ -O3 -std=c++17 -pthread -Ivendor Stability.cpp -o stability
    ./stability
    g++ -O1 -std=c++17 -pthread -Ivendor -fno-pie -no-pie -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover -DWITHOUT_ALLOC_HOOKS Stability.cpp -o stability-san
    ASAN_OPTIONS=detect_leaks=0 ./stability-san
    g++ -O3 -std=c++17 -Ivendor Endurance.cpp -o endurance
    ./endurance ../Samples/Desk.wav
    python3 UIParity.py "$B20" "$B201"
    python3 State020.py "$B19" "$B20"
    python3 Bench020.py "$OLD19" "$CPU" >../Tests/Timing020.csv
    python3 TimingReport.py

The sandbox cannot run LeakSanitizer under ptrace. Enable leak detection in an untraced process for an independent check. Ordinary C++ new and delete instrumentation does not cover all OS resources. Bench020 runs an instrumented inner callback with CPU and wall clocks and compares hashes. Clock reads add overhead. The CPU time probes surround the wall probes. In a shared virtual environment, both can include timing anomalies. Do not interpret the difference as a precise measure of scheduler delay.

The Windows bundle requires only x86-64. DeskVector.h checks CPUID and XCR0 in prepare before dispatching selected dense layers to AVX. Do not compile the entire module with -mavx or fast-math. Quality and route changes can reset history. Test with playback stopped.

## 0.20.1 streaming FFT and display

Use separate Linux VST3 bundles from 0.20 and 0.20.1 as B20 and B201. Rebuild the Windows module and copy it into the package before rebuilding PrismTest. BuildPrismTest.py records both binary digests in KitHashes.h. See TESTKIT.md.

    g++ -O3 -std=c++17 FFTCheck.cpp -o fft && ./fft
    g++ -O3 -std=c++17 -DPRISM_PORTABLE FFTCheck.cpp -o scalar && ./scalar
    python3 UIParity.py "$B20" "$B201"
    python3 State0201.py "$B20" "$B201"

FFTCheck compares the new kernels with the previous per-stage loop. Tests of the Linux panel exercise hit regions, partial painting and resize settling. The HWND presentation adapter needs separate Windows checks.

## 0.21.0 confidence calibration and reproducible validation

Use the distributed DeskCalibration.h for all production builds. For an optional refit, use a disposable copy, GCC, Python 3.12, NumPy, SciPy, scikit-learn 1.8, threadpoolctl and FFmpeg with the Flite filter. The small head uses the two frozen desk estimators. Portability differences in FFT, library and compiler versions can change trained coefficients.

    g++ -O3 -std=c++17 FitFeatures.cpp -o fit
    OPENBLAS_NUM_THREADS=1 python3 TrainDesk21.py ./fit

To compare releases on Linux set OLD to the absolute path to 0.20.1 Source. For State021.py use the full paths of two separate Linux bundles. Rebuild the current Windows test host after copying the current VST3 to the package root. See TESTKIT.md.

    g++ -O3 -std=c++17 -I"$OLD" -I"$OLD/vendor" OverlapHost.cpp -o before
    g++ -O3 -std=c++17 -I. -Ivendor OverlapHost.cpp -o after
    OPENBLAS_NUM_THREADS=1 python3 Benchmark21.py ./before ./after
    OPENBLAS_NUM_THREADS=1 python3 -c "from Benchmark21 import bench;bench(['./before','./after'],32,932014)"
    python3 State021.py "$B201" "$B210"

The first set informed threshold selection. The second uses fresh noise draws, reuses speech clips and is not a real-microphone evaluation. Columns after case number, rate and noise are old then new, three dB metrics each. Higher is better. Historical comparison scripts target the versions in their names.

## 1.0.0 RC1 additions
Historical sections above document older versions; the current HTML output is `../Nectra-Prism-Editor-1.0.0-RC1-KO.html`. Copy the freshly built VST3 bundle before regenerating PrismTest. The RC uses the 0.21 comparison DLL. All tests require a working copy of the package; run from Source.

    g++ -std=c++17 -O2 -Ivendor AutoNoiseTest.cpp -o auto_noise && ./auto_noise
    g++ -std=c++17 -O3 -I. -Ivendor OverlapHost.cpp -o hostrc
    python DAWCompareRC.py /path/to/0.21/nativehost ./hostrc
    node WasmTestRC.mjs ./hostrc
    g++ -std=c++17 -O3 -Ivendor EnduranceRC.cpp -o endurance_rc
    ./endurance_rc ../Samples/Prism-DAW-60s.wav
    python StateRC.py /path/to/0.21/linux/NectraPrism.vst3 /path/to/RC/linux/NectraPrism.vst3

Build the old host from the 0.21 Source using its headers, identical optimization settings. DAWCompareRC requires NumPy and SciPy; StateRC also requires Pedalboard. WASM test compares the embedded rebuilt engine with the RC native host; it does not test browser playback or DOM. Endurance is accelerated DSP processing, not device playback. AutoNoiseTest tests 12 combinations of rate/quality, bypassed adaptive path, tone/silence rejection, state isolation and manual learning. Temporary profile never becomes persistent even through project save.
