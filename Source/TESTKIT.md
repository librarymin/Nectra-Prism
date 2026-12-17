# Prism 1.0.0 RC1 PC Test Kit
Run PrismTest.exe from the extracted package. No installation, administrator rights, network or audio device needed. The source build checks hashes of the current module and the frozen 0.21.0 module in Diagnostics/Prism0210.dll. The Windows test includes isolated worker processes and hidden window tests; the Linux harness skips the two Windows UI jobs. Timing is not ASIO latency. Automatic floor may engage without a learned profile and change both 48k and 96k output hashes.

Build the VST3 and copy the complete current bundle first; then `python BuildPrismTest.py`.

For Linux, build old and new modules from their source independently, copy them to `Diagnostics/0210.so` and `Diagnostics/rc1.so`, compile `g++ -std=c++17 -O3 -ISource/vendor Source/PrismTest.cpp -o test -ldl` from package root. Run `./test`. Compare system/timing logs, not just hashes; do not infer hardware dropout counts. The tool writes locally and never transmits files.
