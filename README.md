# Nectra Prism 1.0.0-RC1

Windows x64 VST3 audio restoration effect and independent audio editor. Low-latency Discord microphone cleanup is the primary real-time workflow; offline editors provide more detailed restoration and spectral editing. Original implementation and interface, not an RX clone.

## Quick start
Read `00-START-KO.txt`. The separate RC1 full release bundle contains the Windows VST3, standalone executable, offline HTML editor, PC checker/test kit, sample audio, source and test results. Keep the entire VST3 folder intact. Do not install the comparison DLL in Diagnostics. The RC binaries are unsigned. Close your DAW and back up the previous plugin and project before upgrading. `PrismEditor.exe` is a portable offline editor, not a live microphone device.

## 1.0 RC1 changes
- Conservative temporary background-noise estimation in the absence of a saved/manual profile; requires consecutive quiet stationary windows. Adaptive off or explicit calibration retains the former path. No new parameter or state format, no additional lookahead. Quiet voice can still be confused with noise; use manual learning when possible.
- 32 parameters, VST3 class ID and existing calibration/preset/project formats retained. Monitor latency: 127 samples, 2.65 ms at 48 kHz. Automatic profile is not persisted.
- Fresh Windows x64 and WebAssembly builds; independent host, native and sanitizer tests. See `Tests/RESULTS_KO.txt`.

## Build from source
From `Source`, install Python and `ziglang==0.14.1`, then run `python Build.py`, copy `out/NectraPrism.vst3` to the package root, run `python BuildDesktop.py`, `python StudioBuild.py`, and, after restoring the comparison DLL from the RC1 release bundle into `Diagnostics/Prism0210.dll`, `python BuildPrismTest.py`. See `Source/BUILD.md`. For third-party notices and publication review see `THIRD-PARTY-NOTICES.md`.

## Validation status
The RC1 Windows test host completed all 14 jobs on Ryzen 7 9800X3D. See [Windows test summary](Tests/RC1/Windows-user-test-summary.md). The older release ran in Fender Studio Pro, but this RC1 DAW integration and actual microphone quality/device dropout tests remain unverified. This is a release candidate, not a claim of commercial restoration parity.

## License and distribution
The original Nectra Prism software and associated documentation are licensed under the [MIT License](LICENSE). Third-party components retain their own licenses; see [third-party notices](THIRD-PARTY-NOTICES.md). Rights review for the bundled synthetic audio fixtures and model provenance remains advisable before public distribution. No public repository has been created yet.
