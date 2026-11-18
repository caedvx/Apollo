# Third-party software

| Component | Licence | Status |
|---|---|---|
| Catch2 | BSL-1.0 | in use (tests) |
| nlohmann_json | MIT | in use |
| Qt 6 (Core, Gui, Network, D-Bus) | LGPL-3.0 | in use (services) |
| cpp-httplib 0.18.3 | MIT | in use (aligner HTTP server, fetched at configure time) |
| libmpv / FFmpeg (GPL build) | GPL | in use (player) |
| FFmpeg libavformat, libavcodec, libswresample, libavutil (system) | LGPL-2.1+ / GPL (Arch build) | in use (aligner audio decoding and resampling) |
| pocketfft (C++ header-only, 4d865cb) | BSD-3-Clause | in use (aligner STFT, fetched at configure time) |
| ONNX Runtime (system package onnxruntime-cuda) | MIT | in use (aligner model inference) |
| HTDemucs model weights (exported to ONNX, not in the repo) | MIT | in use (aligner vocal separation) |
| wav2vec2 base 960h weights (exported to ONNX, not in the repo) | MIT | in use (aligner, English) |
| wav2vec2-large-xlsr-53-russian weights (exported to ONNX, not in the repo) | Apache-2.0 | in use (aligner, Russian) |
| Geist fonts | OFL-1.1 | planned |
| Geist, Geist Mono (app/fonts) | OFL-1.1 (app/fonts/OFL.txt) | in use (UI) |
| Material Icons (app/icons) | Apache-2.0 | in use (UI) |
