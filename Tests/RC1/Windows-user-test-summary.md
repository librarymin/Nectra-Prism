# RC1 standalone Windows host validation (2026-12-17)

Windows x64, Ryzen 7 9800X3D, 32 GB RAM. Owner-provided report analyzed separately; no raw user report or identifiers included. All 14 automation jobs exited successfully. 400,500 RC1 DSP callbacks; one over-budget callback at 8 samples, zero at 64 and 128 in the matrix and paced DSP tests. Three paced 64 software scheduling deadline misses (not device dropouts).

| Metric | 0.21 | RC1 |
|---|---:|---:|
| 48 kHz / 64 mono p50 (µs) | 6.20 | 6.70 |
| p99 (µs) | 12.40 | 13.55 |
| 96 kHz / 64 stereo p50 (µs) | 6.30 | 6.70 |
| p99 (µs) | 13.95 | 13.45 |
| No-profile background reduction (0.6–2.0 s, dB) | 0.008 | 4.144 |
| Error-power reduction vs clean (2.3–8.4 s, dB) | 7.466 | 7.621 |

Synthetic speech/noise fixture, software test host. No live microphone, ASIO, or RC1 Fender Studio Pro session tested. State roundtrip, block invariance, wet+removed identity, 48 reported/measured impulse delay tests all passed. UI instantiated/destroyed 40 times. Not an RX comparison.
