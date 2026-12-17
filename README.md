# Nectra Prism

**An open-source toolkit for real-time noise reduction and offline audio restoration.**

![Version](https://img.shields.io/badge/version-1.0.0--RC1-7357c8)
![Platform](https://img.shields.io/badge/platform-Windows%20x64-0078D4)
![Format](https://img.shields.io/badge/plugin-VST3-187c79)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)

[Download](https://github.com/librarymin/Nectra-Prism/releases) · [한국어 사용 가이드](한글가이드.txt) · [Build instructions](Source/BUILD.md) · [Changelog](CHANGELOG.md)

Nectra Prism is an independent audio restoration project designed to make noisy recordings and live microphone signals easier to clean up. Its primary real-time use case is reducing keyboard clicks, mouse clicks and background noise during voice chat and streaming, while its offline editors provide more detailed tools for recorded audio.

Prism combines low-latency digital signal processing (DSP), compact learned noise estimators, adaptive noise profiling and spectral editing in a locally running toolkit. It does not require a cloud service, subscription or external model download.

> **Release status:** 1.0.0 RC1 (December 17, 2026). The release candidate has passed automated DSP and standalone Windows host tests. Live microphone quality, device-level stability and RC1 integration with Fender Studio Pro still require real-world validation.

## Overview

| Component | Purpose |
| --- | --- |
| **Prism VST3** | An integrated real-time effect for DAW tracks and live microphone processing. |
| **Prism Audio Editor** | A portable Windows application for offline WAV restoration and precision editing. |
| **Prism Web Editor** | A self-contained HTML/WebAssembly editor that runs locally in a browser, with batch and reference-based tools. |
| **Prism Check** | A standalone VST3 loading and diagnostic utility. |
| **Prism Test Kit** | A reproducible comparison and regression-testing utility for RC1 and the previous 0.21 release. |

### Key features

| Module | Capabilities |
| --- | --- |
| Noise reduction | Spectral denoising, manual noise learning, adaptive tracking, conservative automatic background estimation |
| Desk noise | Keyboard and mouse transient suppression, adjustable sensitivity and speech protection, learned desk-noise estimators |
| Waveform repair | De-click, de-crackle and de-clip |
| Hum and rumble | Automatic 50/60 Hz hum and harmonic suppression, 28 Hz low-cut filter |
| Voice cleanup | Speech focus, de-ess, de-plosive, breath control and mouth de-click |
| Room restoration | Adjustable de-reverb and room decay, optional learned voice/room estimator |
| Instrument cleanup | String squeak and pick attack reduction |
| Reference-based cleanup | Reference-assisted de-bleed, delay and channel gain adjustment |
| Precision editing | Time/frequency selection, spectral repair, brush editing and preview in offline editors |
| Workflow tools | Restoration suggestions, processed/removed-signal monitoring, presets and offline WAV export |

These are implemented restoration tools, not guarantees of complete source separation or perfect reconstruction. Features and controls differ across the VST3, desktop and web editions.

## Download and installation

Get the Windows x64 release from the [Releases page](https://github.com/librarymin/Nectra-Prism/releases). Look for the RC1 full Windows bundle, if attached:

```text
Nectra-Prism-1.0.0-RC1-Full-Win64-KO-MIT.zip
```

GitHub's automatically generated **Source code (zip)** archive is intended for developers; it is not the ready-to-use Windows package. If the binary release is unavailable, follow the source-build instructions below.

### Requirements

- 64-bit Windows on an x86-64 CPU for the VST3 and Windows executables.
- A compatible 64-bit VST3 host for real-time processing.
- A modern WebAssembly-capable browser for the optional offline HTML editor.
- No microphone or audio interface is required to run the standalone DSP test kit.

### Install the VST3

1. Extract the complete release ZIP.
2. Close your DAW. Back up any existing Prism installation and important DAW projects before upgrading.
3. Copy the entire `NectraPrism.vst3` bundle into a VST3 location scanned by your host. Typical Windows paths include:

   ```text
   C:\Program Files\Common Files\VST3
   %LOCALAPPDATA%\Programs\Common\VST3
   ```

4. Restart your DAW and rescan plug-ins if necessary.
5. Insert **Nectra Prism** on the desired audio track and audition the result in a test project.

Keep the bundle structure intact. Do not install `Diagnostics/Prism0210.dll`; it is a comparison fixture, not a second plug-in. Do not install both Prism versions simultaneously, as they share a VST3 class ID.

The RC1 executables are unsigned. Review the source, provenance and any security warnings before running them; do not bypass suspicious security warnings.

### Offline editors and diagnostics

The full release includes portable tools that do not require a VST3 host:

| File | Usage |
| --- | --- |
| `PrismEditor.exe` | Open WAV audio, preview and apply restoration, edit selected spectral regions, save projects and export audio. |
| `Nectra-Prism-Editor-1.0.0-RC1-KO.html` | Open in a compatible browser; audio processing runs locally. |
| `PrismCheck.exe` | Check the adjacent current VST3 bundle without opening an audio device. |
| `PrismTest.exe` | Compare RC1 with 0.21 and produce a local test-results archive. Keep the Diagnostics folder intact. |

To uninstall, close the DAW and remove only the installed Prism VST3 bundle. Restore your previous version from its backup if necessary.

## Quick start: Discord and live voice

Prism is an audio effect, not a virtual microphone driver. Route your DAW's processed output to Discord using an audio interface loopback channel or another suitable virtual audio routing solution.

```mermaid
flowchart LR
    A[Microphone] --> B[DAW mic track]
    B --> C[Nectra Prism]
    C --> D[EQ / compressor]
    D --> E[Processed loopback]
    E --> F[Discord / streaming]
```

For Fender Studio Pro or another VST3 host, start with a 48 kHz sample rate, a 64-sample device buffer, and the following settings:

| Control | Recommended starting value |
| --- | --- |
| Preset | Discord |
| Processing route | Integrated |
| Quality | Monitor |
| Background reduction | 60% |
| Keyboard reduction | 80% |
| Mouse reduction | 80% |
| Voice protection | 90% |
| Desk sensitivity | 50% |
| Adaptive | On |
| Output monitoring | Processed |

Allow approximately 1–3 seconds of normal background sound before speaking. In Monitor mode, automatic estimation can begin after around 0.6 seconds of qualifying stable noise; it may take longer or remain in the waiting state. For a more controlled result, stop speaking and typing, then use the two-second manual noise-learning function.

If consonants or quiet speech sound unnatural, reduce the keyboard and mouse strengths to around 55–65% and adjust background reduction. Use the removed-signal monitor only to inspect what Prism suppresses, and switch back to the processed signal before a call.

- Put Prism before compression and reverb when cleaning a live microphone.
- Keep guitar or music tracks separate unless restoration is intentionally required.
- Avoid sending system audio or remote callers back into the microphone loopback.
- Disable additional noise suppression temporarily when comparing results.
- If the buffer is unstable, try 128 samples.
- Stop playback before changing quality modes or module routing.

See the [Korean user guide](한글가이드.txt) for installation, routing and troubleshooting details.

## Offline restoration workflow

Use the Windows editor for detailed edits where low latency is not required:

1. Open a WAV file or a bundled example.
2. Listen to the original and inspect its waveform and spectrogram.
3. Choose a restoration preset or adjust the relevant modules.
4. Preview processing and compare the original, restored and removed signals.
5. For localized interference, select a time/frequency region or use the spectral brush.
6. Apply the edit, inspect the result, and use undo or redo as needed.
7. Save a self-contained `.prism` project or export the restored WAV.

The HTML editor uses an embedded WebAssembly engine and includes batch WAV processing and reference-based noise tools. It handles `.qtp` preset exchange and does not share the desktop application's `.prism` project format. Browser and desktop feature sets are not identical.

## Architecture

Prism uses a shared C++17 processing core across its native and WebAssembly targets.

```mermaid
flowchart TD
    A[Shared C++ DSP and learned estimators] --> B[Windows VST3]
    A --> C[Windows desktop editor]
    A --> D[WebAssembly engine]
    D --> E[Offline HTML editor]
    B --> F[DAW / software test host]
    C --> G[WAV / Prism projects]
    E --> H[WAV / presets / batch export]
```

The VST3 exposes 32 parameters and supports an integrated processing path or a configurable serial chain with five module groups:

- Wave repair
- Keyboard / mouse
- Noise / hum / cut
- Voice / room
- Detail / guitar

The processing engine combines spectral analysis, adaptive noise estimation, transient suppression and compact learned estimators trained using synthetic speech and simulated noise/room conditions. The included implementation does not depend on an external RNNoise binary or proprietary restoration SDK.

The automatic noise estimator introduced in RC1 operates conservatively when no manually learned profile is available. It rejects silence, high-level signals and predominantly tonal windows; it waits for sufficiently stationary low-level background noise. Its temporary profile is not written into project state. Manual learning still provides a persistent calibration profile, and disabling Adaptive without such a profile disables spectral background suppression. Desk-noise suppression remains independent.

## Quality modes and latency

Choose a mode based on the available latency budget and the type of work.

| Mode | Reported algorithmic delay | At 48 kHz | Intended use |
| --- | ---: | ---: | --- |
| **Monitor** | 127 samples | 2.65 ms | Live voice and monitoring |
| Balanced | 702 samples | 14.63 ms | General processing |
| HQ | 1,278 samples | 26.63 ms | Recorded voice and detailed restoration |
| Ultra | 4,350 samples | 90.63 ms | Offline or latency-compensated work |

Figures apply to the integrated VST3 route at 48 kHz. Serial chains can have different latency. These values exclude the DAW buffer, interface, driver, network and Discord processing delays. Higher quality modes provide a different processing configuration; they are not guaranteed to sound better on every input.

## Listen and test without a microphone

The repository includes synthetic test files and presets. Use them to audition processing and reproduce controlled comparisons.

- [RC1 A/B/C/D comparison](Samples/Prism-RC1-ABCD-KO.wav) — four 13-second sections:
  - **0–13 s:** unprocessed input
  - **13–26 s:** 0.21 with no learned profile
  - **26–39 s:** RC1 automatic noise estimation
  - **39–52 s:** RC1 manual noise learning
- [60-second DAW test signal](Samples/Prism-DAW-60s.wav) — import at its original sample rate for a controlled rendering test.
- [Desk noise fixture](Samples/Desk.wav) and [clean reference](Samples/Desk-Clean.wav) — paired synthetic examples.
- [Example presets and other fixtures](Samples/)

For a DAW test, import the 60-second fixture onto a mono track at 48 kHz, disable unrelated effects and time-stretching, apply the Discord preset with Monitor and Integrated selected, and render the full file. An offline render is not evidence of real-time device stability.

All comparison audio described here uses fixed synthetic test signals. It is not a real microphone recording or a direct comparison against a commercial product.

## Validation and performance

### Windows standalone host comparison

The RC1 comparison kit was run on a Windows x64 PC with an AMD Ryzen 7 9800X3D and 32 GB RAM. All 14 jobs completed successfully. The following results compare the same synthetic test inputs under the standalone software host.

| Metric | 0.21 | 1.0 RC1 |
| --- | ---: | ---: |
| 48 kHz / 64 samples, mono, median DSP time | 6.20 µs | 6.70 µs |
| 48 kHz / 64 samples, mono, p99 DSP time | 12.40 µs | 13.55 µs |
| 96 kHz / 64 samples, stereo, median DSP time | 6.30 µs | 6.70 µs |
| 96 kHz / 64 samples, stereo, p99 DSP time | 13.95 µs | 13.45 µs |
| Background-only reduction without a learned profile (0.6–2.0 s) | 0.008 dB | 4.144 dB |
| Error-power reduction relative to clean reference (2.3–8.4 s) | 7.466 dB | 7.621 dB |

RC1 improves the unlearned background result without adding algorithmic delay, at a modest median processing cost in these tests. Across 400,500 RC1 DSP callbacks, one exceeded its budget at an 8-sample buffer. No DSP budget overruns occurred at 64 or 128 samples in the matrix and paced tests. Three paced 64-sample software scheduling deadlines were missed; these are not measured hardware dropouts.

The error-power metric includes differences from clean synthetic speech and is not a direct measure of keyboard attenuation, intelligibility or subjective quality.

### Additional checks

| Test | Result |
| --- | --- |
| Sample rates and quality modes | 44.1 / 48 / 96 kHz × 4 modes passed automatic-profile checks |
| VST3 state compatibility | 0.21 to RC1 state transfer passed; Adaptive-off output matched |
| Host audio buffers | 32-bit and 64-bit float buffer processing, block size and boundary checks passed |
| Delay consistency | 48 reported-versus-measured impulse tests passed in the Windows harness |
| UI lifecycle | 40 editor instantiation/destruction iterations completed in the Windows harness |
| Endurance | 1.35 million blocks, representing 30 minutes of audio, processed in an accelerated test |
| Memory safety | AddressSanitizer and UndefinedBehaviorSanitizer checks passed; leak detection was disabled |
| Desktop core | Precision editing, project restoration, corruption rejection and recovery tests passed |
| Native / WASM parity | Maximum absolute output difference of 4.47 × 10⁻⁸ on the fixed comparison |

The previous 0.21 release was exercised in Fender Studio Pro. The RC1 VST3 was tested in an isolated Windows software host, rather than an RC1 Fender Studio Pro or ASIO session. Browser audio playback and real Windows standalone editor interaction also require separate validation.

See [Windows validation summary](Tests/RC1/Windows-user-test-summary.md), [test reports (Korean)](Tests/RESULTS_KO.txt), and [RC1 logs](Tests/RC1/). These results are specific to the tested configuration and do not constitute performance guarantees or commercial restoration equivalence.

## Build from source

Clone the repository and install Python and the pinned Zig toolchain. The build scripts target Windows x64 and WebAssembly; Linux native builds are used for development and validation.

```powershell
git clone https://github.com/librarymin/Nectra-Prism.git
cd Nectra-Prism/Source

python -m pip install ziglang==0.14.1

# Windows x64 VST3 and checker
python Build.py
Copy-Item -Recurse -Force out/NectraPrism.vst3 ..

# Portable Windows editor
python BuildDesktop.py

# Self-contained offline HTML / WASM editor
python StudioBuild.py
```

The resulting VST3 bundle, `PrismCheck.exe`, `PrismEditor.exe` and HTML editor can be found in the repository root after the copy/build steps.

To build the comparative test kit, place the original 0.21 comparison DLL from the release package in `Diagnostics/Prism0210.dll` relative to the repository root, then run this from `Source` after copying the new VST3 bundle:

```powershell
python BuildPrismTest.py
```

Some regression scripts require an older build as a separate baseline, along with optional NumPy, SciPy, Pedalboard or other test dependencies. Run the tests in a disposable working copy because they can overwrite generated sample files.

- [Build and native regression instructions](Source/BUILD.md)
- [Desktop architecture and test instructions](Source/DESKTOP.md)
- [PC test kit instructions](Source/TESTKIT.md)

## Repository structure

```text
Nectra-Prism/
├── Source/                 C++ sources, model weights, VST3 adapter,
│                           desktop UI, HTML template and build scripts
├── Samples/                Synthetic test audio, projects and presets
├── Tests/
│   ├── RC1/                Current comparison and regression logs
│   └── RESULTS_KO.txt      Korean validation report
├── Licenses/               Third-party runtime notices
├── 00-START-KO.txt          Korean quick-start notes
├── 한글가이드.txt            Korean user guide
├── CHANGELOG.md
├── THIRD-PARTY-NOTICES.md
├── Steinberg-MIT.txt
├── LICENSE
└── README.md
```

## Release roadmap

The 1.0 release candidate focuses on completing and validating the existing restoration workflow rather than continually adding modules.

- [x] Integrated VST3, Windows editor and offline WebAssembly editor
- [x] Dedicated keyboard/mouse suppressors and speech protection
- [x] Automatic and manual background noise estimation
- [x] Precision offline spectral editing and native project recovery
- [x] Automated native, WASM and Windows host regression tests
- [x] Public source publication under MIT
- [ ] RC1 installation, playback, state recall and automation checks in real DAW sessions
- [ ] Actual microphone and keyboard/mouse recording evaluation
- [ ] Real-time audio device and loopback stability testing
- [ ] Windows editor and browser playback usability checks
- [ ] Resolve any release-blocking issues and complete third-party provenance review before stable 1.0 distribution

### Current limitations

Prism is an independent restoration implementation, not a replacement guaranteed to match iZotope RX or other commercial restoration tools. Noise overlapping speech or music can remain audible, and excessive suppression may damage desired audio. Learned estimators have not been validated across a broad range of real microphone recordings. Spectral repair and de-clip cannot recover information that was never captured.

Windows x64 is the current distributed native target. macOS, Linux production plug-in distribution, AU and AAX are not supported release targets. The VST3 is not a standalone real-time virtual microphone, and the offline editors are not live ASIO input processors.

## Contributing

Issues and pull requests are welcome. Please include as much reproducible information as possible:

- Prism version, OS, CPU, DAW and audio driver (if applicable).
- Sample rate, buffer size, processing route, quality mode and relevant settings.
- Steps to reproduce, expected behavior and actual behavior.
- A short, shareable test file or anonymized diagnostic report if useful.

Do not attach private recordings, personal paths or confidential data. The diagnostic kit writes its results locally and does not transmit them automatically.

For bug reports, use [GitHub Issues](https://github.com/librarymin/Nectra-Prism/issues).

## License and acknowledgments

The original Nectra Prism software and associated documentation are released under the [MIT License](LICENSE).

Copyright © 2026 librarymin.

Third-party components retain their respective licenses:

- Steinberg VST3 pluginterfaces — [license notice](Steinberg-MIT.txt).
- Zig and compiler runtime components — [license directory](Licenses/).
- Synthetic speech fixtures and learned coefficients — see [third-party notes and provenance review](THIRD-PARTY-NOTICES.md).

A comprehensive third-party redistribution and model/fixture provenance audit has not yet been completed. The project's MIT license does not grant rights to third-party materials.

Prism is independently developed and is not affiliated with or endorsed by Steinberg, Fender, Discord or iZotope. Product names are used solely to identify relevant formats, hosts and workflows.

---

**Nectra Prism** · An open-source audio restoration project by [librarymin](https://github.com/librarymin)
