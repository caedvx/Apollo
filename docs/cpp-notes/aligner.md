<!-- SPDX-License-Identifier: AGPL-3.0-or-later -->
# C++ notes: aligner (aligner/)

The word-timing service, ported from the the old app `:aligner`. It walks the Navidrome library, finds lyrics, runs
`tools/word-align` (the external tool, unchanged) on the audio and keeps one JSON record per song in
`~/.local/share/apollo/word-lyrics/`. The HTTP API and the record files are byte-compatible with the the old app
service, so the phone and desktop clients need no change.

## Layout
- `align_record` the record, `matchKey`, `sourceHash`, `CURRENT_ALIGN_VERSION` and `outdated`.
- `record_json` writes records exactly as the JSON library did; `record_store` keeps them on disk.
- `align_job` one song end to end; `tool_aligner` runs the tool; `language` picks "en"/"ru".
- `work_queue` what runs next; `gpu_guard` asks nvidia-smi; `auth` checks Subsonic tokens with Navidrome.
- `server` the two routes on cpp-httplib; `tools/aligner_main.cpp` wires it all together.

## Techniques
- Two JSON modes for one type (record_json.cpp, `Defaults`): the old app wrote files with `encodeDefaults = false`
  (fields still at their default are left out: `"alignVersion":0`, nulls) but the old HTTP server's HTTP answers used
  `encodeDefaults = true`. One small hand-written `Writer` with a flag gives both, in declaration order. nlohmann's
  default object sorts keys, so it is used only to escape strings and to read.
- Shortest float text (record_json.cpp, `javaFloat`): `std::to_chars(buf, end, f, chars_format::scientific)`
  gives the fewest digits that read back as the same `float`, like the old runtime. the old runtime then places the point itself
  (`0.525`, `1.0E-4`), which the function copies. Keeping `meanScore` a `float` (not `double`) matters: 0.23438352f
  as a double prints 0.2343835234642029.
- Designated initialisers (align_job.cpp, `record`): `AlignRecord{.songId = ..., .status = ...}` names each field,
  so a nine-field struct can't be filled in the wrong order; fields left out get their defaults.
- RAII cleanup in a function (align_job.cpp, `DeleteFile`): a local struct whose destructor removes the downloaded
  audio. It runs on return and when `align()` throws, which is what the old app's `try/finally` did.
- Interfaces as test seams (align_job.hpp `Aligner`, `AlignRunner`; gpu_guard.hpp `GpuGuard`; auth.hpp
  `AuthVerifier`): small abstract classes with one pure virtual function. Tests pass fakes; the program passes
  the real ones. Lambdas (`std::function`) are used instead where only one call is needed (`FindLyrics`,
  `FetchAudio`, `Clock`).
- A decision function instead of a coroutine (work_queue.cpp, `step`): the the old app queue was a coroutine loop
  tested with virtual time. Here one pass of that loop is `step()`, which returns how long to wait. The worker
  thread calls it and sleeps on a `std::condition_variable_any` (`wait_for(lock, stop, timeout, pred)` wakes on
  the timeout, a notify, or a stop request). Tests call `step()` directly with a fake clock: no threads, no sleeps.
- A "woken" flag next to the condition variable (work_queue.cpp, `wake`): a notify that arrives while the worker
  is busy would be lost; the flag remembers it, like the old app's conflated channel.
- Injected spawning (work_queue.hpp, `Spawn`): library walks run on a second `Executor` so asked-for songs never
  wait for Navidrome. Tests inject a spawn that runs the walk inline, or holds it to test a slow walk.
- Cancellation (tool_aligner.cpp): `QProcess::waitForFinished(200)` in a loop, checking
  `services::currentStop()` between slices, kills the tool soon after the queue is stopped. `HttpClient` and
  `cancellableSleep` already listen to the same token.
- `std::views::split` (gpu_guard.cpp): iterates the lines of nvidia-smi's output as `string_view`s without
  copying. `std::from_chars` parses numbers without locale or exceptions and reports where it stopped, so "12x"
  can be rejected.
- Walking `/proc` (gpu_guard.cpp, `ownProcessTree`): each `/proc/<pid>/stat` names its parent; a
  `std::multimap` parent -> children and a work list collect this process and every descendant (the the external tool
  aligner), which must not count as "another process on the GPU".
- `std::chrono::clock_cast` (aging_lyrics_store.cpp): file times use `file_clock`, whose epoch differs from
  `system_clock`'s; `clock_cast` converts, so a file's age can be compared with the injected millisecond clock.
- Keeping a library out of headers (server.hpp): `namespace httplib { class Server; }` declares the class without
  its definition, enough for a `std::unique_ptr<httplib::Server>` member. Only server.cpp includes the 10 000-line
  header, and the destructor is defined there, where the type is complete.
- Signals the simple way (aligner_main.cpp): SIGTERM and SIGINT are blocked with `pthread_sigmask` before any
  thread starts, so every thread inherits the mask; the main thread then waits for them with `sigwait` and shuts
  down in order (server, then queue). No signal handler, no async-signal-safety rules.
- Header-only dependency (CMakeLists.txt): `FetchContent` downloads cpp-httplib by URL and SHA-256, with
  `SOURCE_SUBDIR` pointing at a folder that doesn't exist so its own CMake (OpenSSL, zlib probing) never runs.
  An `INTERFACE` library adds the include path as `SYSTEM`, so `-Werror` doesn't apply to its warnings.

## Compatibility notes
- File names: song ids are sanitised like the old app's regex `[^A-Za-z0-9._-]` -> `_`, which works per code point, so
  one `_` per UTF-8 sequence.
- httplib answers HEAD with the GET handler; a pre-routing handler returns 404 as the old HTTP server did.
- the old service logged exception class names; this one logs no exception text except `AlignFailed`, since
  HTTP errors can contain the Subsonic token.

## Running it
- Tests: `aligner/scripts/test.sh` (holds the machine-wide build lock, `-j3`). The hidden `[.live]` test
  round-trips every file of a store copy: `APOLLO_ALIGNER_STORE=<copy> build/area-aligner/aligner/apollo_aligner_tests "[.live]"`.
- Side by side: `aligner/packaging/install-test.sh` installs a Release build and the `apollo-aligner-cpp` unit on
  127.0.0.1:4535 with a copy of the store and no backfill. `aligner/scripts/compare-live.sh <store copy>` then GETs
  every song from both services and compares the bytes.
- Options: `--config`, `--records`, `--lyrics-cache`, `--port`, `--no-backfill`; the defaults are the the old app
  service's paths and `~/.config/apollo/aligner.json`.

## Switch-over (later, owner's call)
1. `systemctl --user disable --now apollo-aligner-cpp` (the test unit).
2. `systemctl --user disable --now apollo-aligner` (the the old app unit).
3. `install -Dm644 aligner/packaging/apollo-aligner.service ~/.config/systemd/user/apollo-aligner.service`
   (same name and port 4534, so `tailscale serve` on :8443 keeps working).
4. `systemctl --user daemon-reload && systemctl --user enable --now apollo-aligner`.
5. Check `journalctl --user -u apollo-aligner` for "aligner listening on 127.0.0.1:4534".
Rollback: put the the old app unit file back (`aligner/packaging/apollo-aligner.service` in the old app) and repeat 3-4.
