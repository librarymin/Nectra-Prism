# Nectra Prism Audio Editor 0.21.0 Beta

Run from this directory in a working copy. The Windows x64 build embeds the two reference inputs from Samples and the supplied icon. Python, a browser and an external VST host are not runtime requirements.

    python3 -m pip install ziglang==0.14.1
    python3 BuildDesktop.py
    python3 CheckDesktopPE.py

The resulting ../PrismEditor.exe supports the optional argument --self-test and one WAV path. The test uses a dialog to report success. The same check is available in the top bar.

## Portable tests on Linux

    g++ -O3 -std=c++17 DesktopTest.cpp -o test
    ./test ../Samples/Desktop-Discord.wav
    g++ -O1 -std=c++17 -fsanitize=address,undefined -fno-omit-frame-pointer DesktopTest.cpp -o checked
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 ./checked
    g++ -O3 -std=c++17 ListenTest.cpp -o listen
    ./listen
    g++ -O2 -std=c++17 DesktopLayoutTest.cpp -o layout
    ./layout ../Samples/Desk.wav >screen.txt
    python3 LayoutPreview.py desk.png
    ./layout ../Samples/Interference.wav 2 >screen.txt
    python3 LayoutPreview.py band.png

The preview script requires Pillow and the Noto CJK font collection at the paths in the script. DesktopView.h generates the drawing commands. Desktop.cpp implements Win32 GDI, file dialogs, waveOut, command routing and job lifecycle. DesktopCore.h handles WAV parsing, document history, latency compensation, shared DSP, monitor conversion and band attenuation. DesktopPreset.h follows the on-disk format in Plugin.cpp. BUILD.md is for the 0.21 VST3 and HTML components. Keep their version numbers when building this release.

## Precision editor checks

    g++ -O3 -std=c++17 PrecisionTest.cpp -o precision
    ./precision export
    g++ -O1 -std=c++17 -fsanitize=address,undefined -fno-omit-frame-pointer PrecisionTest.cpp -o san
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 ./san
    ./layout ../Samples/Interference.wav 2 brush >screen.txt
    python3 LayoutPreview.py brush.png
    g++ -O3 -std=c++17 Listen016.cpp -o listen016
    ./listen016

Precision.h implements the 2,048-sample Hann overlap-add edits with a 512-sample hop. The history in DesktopCore.h stores one reversible sample patch per edit. Older patches are evicted after 40 edits or 256 MiB of sample data. Preview renders a temporary result with the same path as Apply. It never commits a patch. The example exports in Samples are regenerated in place by the tests above. The 0.21 plugin and web editor use the same updated desk model.

## Project files and recovery

Build from Source. The export option regenerates the demo file under Samples.

    g++ -std=c++17 -pthread -O3 ProjectTest.cpp -o project
    ./project export
    g++ -std=c++17 -pthread -O1 -fsanitize=address,undefined -fno-omit-frame-pointer ProjectTest.cpp -o project-san
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 ./project-san
    ./layout ../Samples/Prism-0.18-Demo.prism >screen.txt
    python3 LayoutPreview.py project.png

Project.h implements the PRISMPRJ v1 binary archive on little-endian x86-64. The header holds an eight-byte magic, uint32 version and uint64 recovery generation (zero for manual projects). The payload has bounded Unicode scalar strings, planar float32 audio, a reversible edit log, current controls, measurement data and brush strokes. The final uint32 is a CRC-32 of all previous bytes. No external audio file is referenced. The checksum detects accidental corruption and provides no authentication or encryption.

The writer flushes an exclusive temporary file in the destination directory and replaces the destination after a successful close. Recovery.h schedules two rotating checkpoints and protects in-progress snapshots with independent history and copy-on-write audio. Session.h handles the Windows dialog, folder, lock and retention policy. Windows device and file-dialog tests remain outstanding.

## 0.19 desktop preview

TryAuto uses the same worker and process routine as Render. It hands the temporary result to the playback path for up to ten seconds. No history entry is committed. Use the Help menu for the self-check and Examples for the speech and interference fixtures. Verify these native menu actions, actual playback and DPI scaling on Windows.
