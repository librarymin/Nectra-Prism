# Changelog

## 1.0.0-RC1 — 2026-12-17
- Added a temporary bounded noise floor for Adaptive background suppression without a learned profile. Six stable intervals, minimum 24 frames each, silence, high level and predominantly tonal intervals excluded. Soft maximum automatic attenuation; stronger explicit learn remains available.
- Temporary profile isolated from the saved calibration and reset on DSP reset/Adaptive switch/explicit learn.
- Added a native status indication for automatic estimation or waiting for quiet; existing visual style and controls retained.
- Preserved DSP latency, class ID, 32 parameters, binary project/preset formats and desk AI 0.21 model.
- Added automatic learning regression, paired DAW fixture comparison, raw state transfer, software endurance and embedded WASM parity tests. Updated Windows checker/PC Test Kit comparison to 0.21.0.
- Release documentation and build/runtime notices collected. No new broad feature modules or retraining. Windows execution and microphone validation pending.
