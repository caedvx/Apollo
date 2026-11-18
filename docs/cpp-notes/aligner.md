<!-- SPDX-License-Identifier: AGPL-3.0-or-later -->
# C++ notes: aligner (aligner/)

The word-timing service. It walks the Navidrome library, finds lyrics, times every word against the song's audio
and keeps one JSON record per song in `~/.local/share/apollo/word-lyrics/`. The phone and desktop clients read
the records over HTTP. Everything runs in this one process: FFmpeg decodes, ONNX Runtime runs the models (on the
GPU with CUDA when there is one), and plain C++ does the signal processing and the alignment.

## The pipeline (onnx_aligner.cpp, `align`)
1. Decode the song to 44.1 kHz stereo float (audio.cpp, FFmpeg's libavformat/libavcodec/libswresample).
2. Separate the vocals (demucs.cpp): normalise by the mono mix's mean and standard deviation, cut into 7.8 s
   segments overlapping by a quarter, run HTDemucs on each, cross-fade the segments with triangular weights,
   undo the normalisation and average the two channels.
3. Resample the vocals to 16 kHz (audio.cpp, `resample`).
4. Emission (emission.cpp): wav2vec2 in 30 s chunks with 1 s of context on each side, one frame per 320 samples
   (20 ms), keeping only each chunk's own frames; `logSoftmax` turns logits into log-probabilities. The Russian
   model wants each chunk at zero mean and unit variance; the English one takes the samples as they are.
5. Words (word_timing.cpp, `timeWords`):
   - Tokens: lyrics split on Unicode whitespace; each word lowercased, "ё" folded to "е" when the model lacks
     it, curly single quotes folded to "'", NFC-normalised, and characters the model can't spell dropped.
   - Whole-song pass: every non-blank line as one CTC (connectionist temporal classification) segment over the
     whole song.
   - Windowed pass (synced lyrics): each line from 300 ms before its LRC start to 300 ms after the next line's.
   - Hybrid: a line keeps its whole-song words unless its first word starts more than 1.5 s before the line's
     LRC start or its last word ends more than 1.5 s after the next line's; then it takes its windowed words.
     Afterwards no word may start before the previous one ends.
   - Voice-based ends: 20 ms RMS frames of the 16 kHz vocals in dB, relative to the 95th percentile; a frame is
     voiced above -30 dB. A word whose next word (same line) follows within 120 ms ends where that one starts;
     otherwise its end moves forward over voiced frames, never past the next word and at most 3 s after its
     start (3 s after its end for a line's last word).
   - Order: both passes get voice-based ends before the hybrid (so it judges lines by their voiced extent), and
     the merged result gets them once more. That second round only moves a line's last word, whose limit is its
     own end + 3 s, so a held final note can run up to 6 s past its aligned end.
6. Score and gate (align_job.cpp): each word's score is its tokens' mean probability (weighted by frames,
   rounded to three decimals); the song is READY when the mean is at least 0.30 and at least 40% of the words
   score 0.3 or more, else REJECTED.

Unsynced lyrics get the whole-song pass only, and each line starts at its first word.

## Models (`~/.local/share/apollo/aligner/models`, or `"models"` in aligner.json, or `--models`)
- `htdemucs.onnx` (174 MB): HTDemucs without its STFT and iSTFT. Inputs `mix` [1, 2, 343980] and `spec`
  [1, 4, 2048, 336] (per channel real then imaginary, bins, frames); outputs the vocals' `spec_out` in the same
  layout and `time_out` [1, 2, 343980]. `htdemucs.json` holds the sample rate, segment, FFT size and hop.
- `wav2vec2-en.onnx` (378 MB) and `wav2vec2-ru.onnx` (1.26 GB): input `audio` [1, samples], output `logits`
  [1, frames, classes], any length. `wav2vec2-<lang>.json`: `blank` (class id), `normalizeInput`, and `vocab`
  (character to class id).
The files are one-time exports of the published checkpoints (htdemucs; wav2vec2 base 960h for English,
jonatasgrosman/wav2vec2-large-xlsr-53-russian). Each is loaded on first use and kept for the life of the process.

## Layout
- `align_record` the record, `matchKey`, `sourceHash`, `CURRENT_ALIGN_VERSION` and `outdated`.
- `record_json` writes records in the two JSON modes; `record_store` keeps them on disk.
- `align_job` one song end to end (lyrics, language, audio, gate); `language` picks "en"/"ru".
- `onnx_aligner` the models and the pipeline above; `audio`, `stft`, `demucs`, `emission`, `ctc`,
  `word_timing` its steps, each testable without the models.
- `work_queue` what runs next; `gpu_guard` asks nvidia-smi; `auth` checks Subsonic tokens with Navidrome.
- `server` the two routes on cpp-httplib; `tools/aligner_main.cpp` wires it all together.

## Techniques
- CTC forced alignment as Viterbi (ctc.cpp, `forcedAlign`): states alternate blank, letter, blank, ...; at each
  frame a state is reached by staying, from the state before, or (between two different letters) by skipping the
  blank. Only two rows of scores are kept (this frame, the previous one: `t % 2`), plus one `int8_t` back-step per
  frame and state, which is all the backtrack needs. `start`/`end` narrow the loop to states that can still
  finish in time and are already reachable.
- `std::mdspan` (ctc.hpp, `Emission::View`): a 2-D view over the flat `std::vector<float>`, indexed
  `emission[t, c]` (C++23's multi-argument `operator[]`). A window of frames is another mdspan starting further
  into the same data, so nothing is copied (word_timing.cpp, `alignWindow`).
- Merging a path into spans (ctc.cpp, `mergeTokens`): a run of equal labels is one token; blanks only separate.
  CTC needs a blank between two equal letters, so "ll" in "hello" stays two spans.
- STFT by hand (stft.cpp): reflect-pad by nfft/2, multiply each frame by a periodic Hann window, real FFT, scale by
  1/sqrt(nfft). The inverse overlap-adds `window * irfft(frame)` and divides by the summed squared window. Matching
  the separator's training transform exactly matters more than speed; it matches to about 4e-6.
- pocketfft's halfcomplex order (stft.cpp): `pocketfft_r::exec` transforms in place into r0, r1, i1, r2, i2, ...,
  r(n/2); the loops unpack it into `std::complex<float>` and back. One plan per FFT size is reused for every frame.
- Segment overlap-add (demucs.cpp, `separateVocals`): each segment's output is multiplied by a triangle (1..peak..1)
  and summed, and the sum of the weights divides it at the end, so overlaps cross-fade and any position is a
  weighted average. The short last segment is centred in a full one, with real audio on both sides where there is
  any, and trimmed back.
- RAII for C libraries (audio.cpp): `std::unique_ptr<AVFormatContext, FormatClose>` and friends call FFmpeg's own
  free functions (which want a pointer to the pointer) from a small deleter struct. Every early `throw` frees what
  was opened. `extern "C"` around the FFmpeg includes stops C++ name mangling of their declarations.
- Keeping a library out of headers, twice: `struct Models;` in onnx_aligner.hpp (the pimpl idiom) means only
  onnx_aligner.cpp includes ONNX Runtime; `struct Plan;` in stft.hpp does the same for pocketfft. The destructors
  are defined in the .cpp files, where the types are complete.
- Networks as `std::function` (demucs.hpp `DemucsNetwork`, emission.hpp `AcousticNetwork`): the signal code calls
  a function that maps tensors to tensors. The program passes an ONNX Runtime session wrapped in a lambda; tests
  pass fakes (an "echo" separator, a network that reports sample positions), so chunking and overlap-add are
  checked exactly without any model.
- Lazy loading (onnx_aligner.cpp, `Models`): `std::unique_ptr<Network>` slots that stay empty until the first song
  needs them; a Russian model is never loaded if no Russian lyrics come along.
- ONNX Runtime with a fallback (onnx_aligner.cpp, `Network`): CUDA is appended to the session options only when
  `Ort::GetAvailableProviders()` lists it, and a failure there falls back to a CPU session. The CUDA provider is a
  plugin ONNX Runtime opens at run time; Arch's build calls cuDNN without naming it as a dependency, so
  `dlopen("libcudnn.so.9", RTLD_NOW | RTLD_GLOBAL)` loads cuDNN first and makes its symbols visible to libraries
  opened later. `cudnn_conv1d_pad_to_nc1d` lays 1-D convolutions out as [N, C, 1, D]; the default layout made
  wav2vec2's 128-wide positional convolution ask for a 10 GB workspace on some input lengths. The run option
  `memory.enable_memory_arena_shrinkage` hands the GPU memory a run needed back after it, so between songs only
  the weights stay on the GPU. `arena_extend_strategy = 1` grows the arena by what is asked for, which is what makes
  shrinking possible. Heuristic cuDNN algorithm search avoids a slow benchmark for every new input length.
- `const_cast` at a C boundary (onnx_aligner.cpp, `run`): `Ort::Value::CreateTensor` takes `float*` even for
  inputs it only reads; the cast is confined to that one call.
- Two JSON modes for one type (record_json.cpp, `Defaults`): files leave out fields still at their default
  (`"alignVersion":0`, nulls), HTTP answers include them. One small hand-written `Writer` with a flag gives both, in
  declaration order. nlohmann's default object sorts keys, so it is used only to escape strings and to read.
- Shortest float text (record_json.cpp, `recordFloat`): `std::to_chars(buf, end, f, chars_format::scientific)` gives
  the fewest digits that read back as the same `float`; the function then places the point itself (`0.525`,
  `1.0E-4`). Keeping `meanScore` a `float` (not `double`) matters: 0.23438352f as a double prints
  0.2343835234642029.
- Designated initialisers (align_job.cpp, `record`): `AlignRecord{.songId = ..., .status = ...}` names each field,
  so a nine-field struct can't be filled in the wrong order; fields left out get their defaults.
- RAII cleanup in a function (align_job.cpp, `DeleteFile`): a local struct whose destructor removes the downloaded
  audio. It runs on return and when `align()` throws.
- Interfaces as test seams (align_job.hpp `Aligner`, `AlignRunner`; gpu_guard.hpp `GpuGuard`; auth.hpp
  `AuthVerifier`): small abstract classes with one pure virtual function. Tests pass fakes; the program passes the
  real ones.
- A decision function instead of a loop body (work_queue.cpp, `step`): one pass of the worker loop is `step()`,
  which returns how long to wait. The worker thread calls it and sleeps on a `std::condition_variable_any`
  (`wait_for(lock, stop, timeout, pred)` wakes on the timeout, a notify, or a stop request). Tests call `step()`
  directly with a fake clock: no threads, no sleeps.
- A "woken" flag next to the condition variable (work_queue.cpp, `wake`): a notify that arrives while the worker is
  busy would be lost; the flag remembers it.
- Injected spawning (work_queue.hpp, `Spawn`): library walks run on a second `Executor` so asked-for songs never
  wait for Navidrome. Tests inject a spawn that runs the walk inline, or holds it to test a slow walk.
- Cancellation: `services::throwIfStopped` runs before every separator segment and every acoustic chunk, so a stopped
  queue ends a song within about a second. `HttpClient` and `cancellableSleep` listen to the same token.
- `std::views::split` (gpu_guard.cpp): iterates the lines of nvidia-smi's output as `string_view`s without copying.
  `std::from_chars` parses numbers without locale or exceptions and reports where it stopped, so "12x" is rejected.
- Walking `/proc` (gpu_guard.cpp, `ownProcessTree`): each `/proc/<pid>/stat` names its parent; a `std::multimap`
  parent -> children and a work list collect this process and every descendant. This process holds the models'
  GPU memory, which must not count as "another process on the GPU".
- `std::chrono::clock_cast` (aging_lyrics_store.cpp): file times use `file_clock`, whose epoch differs from
  `system_clock`'s; `clock_cast` converts, so a file's age can be compared with the injected millisecond clock.
- Keeping httplib out of headers (server.hpp): `namespace httplib { class Server; }` declares the class without its
  definition, enough for a `std::unique_ptr<httplib::Server>` member.
- Signals the simple way (aligner_main.cpp): SIGTERM and SIGINT are blocked with `pthread_sigmask` before any thread
  starts, so every thread inherits the mask; the main thread then waits for them with `sigwait` and shuts down in
  order (server, then queue). No signal handler, no async-signal-safety rules.
- Header-only dependencies (CMakeLists.txt): `FetchContent` downloads cpp-httplib and pocketfft by URL and SHA-256,
  with `SOURCE_SUBDIR` pointing at a folder that doesn't exist so their own build files never run. `INTERFACE`
  libraries add the include paths as `SYSTEM`, so `-Werror` doesn't apply to their warnings. FFmpeg comes from
  pkg-config (`IMPORTED_TARGET`), ONNX Runtime from `find_path`/`find_library` on the system package.

## Language
"ru" when at least 60% of the letters are Cyrillic. "en" when at most 2% of the letters are outside a-z and at least
15% of the words are common English function words ("the", "you", "it's"; short words other languages share, like
"a", "i", "no", "me", are left out). Everything else is UNSUPPORTED_LANGUAGE: Swedish, French or Spanish lyrics
aligned with the English model jump around, and no timings beat wrong ones.

## Compatibility notes
- File names: song ids are sanitised per code point, `[^A-Za-z0-9._-]` -> `_`, so one `_` per UTF-8 sequence.
- HEAD requests get 404 (httplib would otherwise answer them with the GET handler).
- Logs carry no exception text except `AlignFailed`, since HTTP errors can contain the Subsonic token.
- `CURRENT_ALIGN_VERSION` is 1: records aligned before the in-process pipeline are redone by the backfill.

## Running it
- Tests: `aligner/scripts/test.sh` (holds the machine-wide build lock, `-j3`). Hidden tests: `[.live]` round-trips
  every file of a store copy (`APOLLO_ALIGNER_STORE=<copy>`); `[.parity]` runs the real models on songs and
  compares with reference timings (`APOLLO_ALIGNER_MODELS=<models dir> APOLLO_ALIGNER_PARITY=<dir>`, see
  tests/parity_test.cpp for the files it wants).
- Install: `aligner/packaging/install.sh` builds Release, installs `~/.local/share/apollo/aligner/apollo-aligner` and
  the `apollo-aligner` user unit, and restarts it.
- Options: `--config`, `--records`, `--lyrics-cache`, `--models`, `--port`, `--no-backfill`. A trial run beside the
  live service: another `--port`, `--no-backfill` and a scratch `--records` directory.
