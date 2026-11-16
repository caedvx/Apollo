# Apollo C++ Plan 2: Qt Services

> Runs as a clanker army: one agent per area, each in its own git worktree, all at once. Contracts below are fixed; an agent that needs one changed reports it instead of editing it.

**Goal:** `services/`, the Qt layer between core and the future UI: Subsonic client, config + import + keyring, taste persistence and flushing, lyrics (files, LRCLIB transport, word lyrics), hi-res art, MusicBrainz/ListenBrainz, artist aliases, EQ store/controller/output watcher, output probing and device reservation, the libmpv player, MPRIS. Each area ported from the the old app desktop app with its tests.

**Spec:** `docs/superpowers/specs/2026-11-16-apollo-design.md`. **Inputs settled here:** `docs/superpowers/plans/plan2-inputs.md`.

**Reference code (port from, read freely):** `/home/caedvx/Projects/Coding/CAEDVX/the old app` at e9ac4fcf. `D/` = `desktop/src/main/legacy/com/caedvx/apollo/desktop/`, `DT/` = `desktop/src/test/legacy/com/caedvx/apollo/desktop/`, `S/` = `shared/src/{commonMain,jvmMain}/legacy/com/caedvx/apollo/shared/`, `ST/` = `shared/src/{commonTest,jvmTest}/legacy/com/caedvx/apollo/shared/`.

## Global constraints (every task)

- **Clean room:** never open `the old app/app/`, `CAEDVX/Apollo/`, `CAEDVX/upstream/` or any an earlier app/an earlier app code.
- **Licence:** every new source file starts with `// SPDX-License-Identifier: AGPL-3.0-or-later` (`#` for CMake/shell).
- **No AI attribution** anywhere: commits, comments, docs. No `Co-Authored-By` trailer.
- **Readable C++23 for a learner:** RAII, value types, `std::optional`, standard containers, `std::ranges` where clearer. No template metaprogramming, no macros beyond Qt's (`Q_OBJECT`, `signals`) and Catch2's, no inheritance deeper than interface -> implementation.
- **Style:** namespace `apollo::services`; `PascalCase` types, `camelCase` functions/variables, `name_` private members, `snake_case.hpp/.cpp` files, `#pragma once`. Comments sparse, matching the the old app doc comments.
- **Behaviour = the old app:** constants, thresholds, JSON keys, file names, user-facing strings copied exactly. When a ported test disagrees with the the old app test, the the old app test wins.
- **JSON:** nlohmann::json (already a core dependency) everywhere, so there is one JSON stack. Qt types (QString, QUrl...) stay inside .cpp files where possible; public headers speak `std::string`, `std::filesystem::path`, core structs.
- **Threads:** core's blocking calls and every HttpClient call run on an `Executor` worker, never on the UI thread. QObjects that the UI sees live on the UI thread and expose plain getters + Qt signals.
- **Errors:** implementations of core interfaces (`SubsonicApi`, `LyricsHttp`, `LyricsStore`, `TasteCache`, `MixHooks`) let only `apollo::ApiError` escape. File writes are atomic: write `<name>.tmp`, then rename.
- **No real side effects in tests:** no real Navidrome, MusicBrainz, iTunes, LRCLIB, audio device or the running the old app app's D-Bus names. Use `FakeHttpServer`, temp dirs (`QTemporaryDir`), `--ao=null`, unique bus names.
- **C++ notes:** each area adds `docs/cpp-notes/<area>.md` (<= 40 lines): techniques used, why, where. Report the index line for `docs/cpp-notes/README.md`; don't edit the README.

## Decisions (settling plan2-inputs.md)

1. **Taste flush:** periodic. `TasteService` flushes every 3 s on its own executor; `TasteSync::flush` is free when nothing changed. No core change.
2. **Cancellation:** `std::stop_token`, carried implicitly. `Executor` runs each job inside a `StopScope`; `HttpClient` aborts and `cancellableSleep` wakes with `ApiError("Cancelled")` once the job's token stops. A new mix or queue replaces the old job by stopping its `std::stop_source`; shutdown stops every executor. `LyricsFinder` gets `cancellableSleep` as its `sleep`.
3. **EQ profile and artists.json JSON** live in core (`core/src/apollo/eq/eq_json.*`, `core/src/apollo/artists/artist_aliases_json.*`), next to the taste JSON.
4. **Library SQLite store** moves to Plan 3 (library pages), where its queries are known.
5. **Data dirs:** `~/.config/apollo`, `~/.cache/apollo` during parity (spec), honouring `XDG_CONFIG_HOME`/`XDG_CACHE_HOME`; import from the `apollo` dirs.

## Build layout (fixed)

- `services/CMakeLists.txt` makes one static library per area, `apollo_services_<area>`, from every `.cpp/.hpp` in `services/src/apollo/services/<area>/` (globbed: adding files needs no CMake edit). Area dependencies are declared there; ask if you need another.
- `services/tests/CMakeLists.txt` makes `apollo_<area>_tests` from every `.cpp` in `services/tests/<area>/`, linked with the area library and `apollo_services_test_support` (Catch2 + a `main` that creates `QCoreApplication`). Test data goes in `services/tests/<area>/data/`, reachable as `APOLLO_TEST_DATA_DIR`.
- Build + run one area: `scripts/area-test.sh <area> [catch args]`. It takes a machine-wide lock so parallel builds don't exhaust memory; never call `cmake --build` without it, never use more than `-j3`. Core: `scripts/area-test.sh core`.

## Contracts (main thread wrote them; read-only for agents)

| File | What |
|---|---|
| `services/.../exec/executor.hpp`, `exec/cancel.hpp` | Executor, StopScope, `currentStop`, `throwIfStopped`, `cancellableSleep` |
| `services/.../net/http.hpp` | `HttpClient` (blocking, `get`, `postForm`, `send`), `HttpRequest`, `HttpReply`, `Pairs` |
| `services/tests/support/fake_http_server.hpp` | `apollo::test::FakeHttpServer`, `FakeRequest`, `FakeResponse` |
| `services/.../api/player_state.hpp`, `api/player_actions.hpp` | `PlayerState`, `AudioPath`, abstract `PlayerActions` QObject |
| `services/.../config/config.hpp` | `Config`, `OutputMode` |
| `services/.../eq/eq_sink.hpp`, `eq/eq_lavfi.hpp` (+ .cpp, tested) | `EqSink`; `eq_lavfi::build/commands/isActive/formatDouble` |
| `services/.../output/output_args.hpp` (+ .cpp, tested) | `DeviceRate`, `outputArgs`, `formatKhz`, `exclusiveRateError` |
| `core/src/apollo/eq/eq_json.hpp` | `profileToJson`, `profileFromJson` (Task F implements) |

Shared files only the main thread edits: root/core/services/tests `CMakeLists.txt`, `scripts/`, `docs/cpp-notes/README.md`, `THIRD_PARTY.md`. Core CMake already lists `eq_json.cpp`, `artist_aliases_json.cpp` and their tests (stub files exist; fill them in).

---

## Task A: Subsonic client (`subsonic`)

Writes: `services/src/apollo/services/subsonic/*`, `services/tests/subsonic/*`, `docs/cpp-notes/subsonic.md`.
Port: `S/api/KtorSubsonicApi`, `SubsonicDtos`, `Md5`; tests `ST/api/KtorSubsonicApiTest`.

`class SubsonicClient : public apollo::SubsonicApi` over `HttpClient`, constructed with `(serverUrl, user, password)` (+ an injectable salt source for tests). Implements every method of core's `SubsonicApi`, including the library-management ones and `getLyrics` (OpenSubsonic `getLyricsBySongId`, same "synced first" choice as the old app). Same request shape as the old app (token auth `t=md5(password+salt)`, `s`, `u`, `v`, `c`, `f=json`, POST form), same DTO -> model mapping incl. `starred` presence, blank `musicBrainzId` -> nullopt. Subsonic `status: failed` and HTTP/JSON failures -> `ApiError` with the server's message. `streamUrl`/`coverArtUrl` give GET URLs with auth params, as the old app.

## Task B: Config, import, keyring, taste persistence (`config`, `taste`)

Writes: `services/src/apollo/services/config/*` (except `config.hpp`), `services/src/apollo/services/taste/*`, `services/tests/config/*`, `services/tests/taste/*`, `docs/cpp-notes/config.md`.
Port: `D/config/DesktopConfig` (store part), `S/config/Keyring`, `D/taste/FileTasteCache`; tests `DT/config/DesktopConfigTest`.

- `config_store.hpp`: `loadConfig(dir)`, `saveConfig(dir, config)`; config.json byte-compatible with the old app (pretty, all keys written, enum names `SHARED`/`EXCLUSIVE`, unknown keys ignored, unreadable file -> defaults, atomic write).
- `paths.hpp`: `configDir()`, `cacheDir()` for `apollo`; `legacyConfigDir()`, `legacyCacheDir()` for `apollo`; XDG env honoured. Cache layout as the old app: `taste.json`, `artists.json`, `covers/`, `lyrics/`, `word-lyrics/`; config: `config.json`, `eq/`.
- `importer.hpp`: `importLegacy(from config/cache dirs, to dirs)` copies all of the above, overwriting; returns a short summary. Used on first launch and by `apollo --import`.
- `keyring.hpp`: `Keyring::get/set/clear` via `secret-tool` (QProcess), same attributes and labels as the old app, `musicBrainzKey(user)`, `LISTENBRAINZ_KEY`. Tests must not touch the real keyring: make the program path injectable and test against a fake script, or test only argument building.
- `taste/file_taste_cache.hpp`: `FileTasteCache : TasteCache` using core `snapshotToJson/FromJson`, atomic write, bad file -> nullopt.
- `taste/taste_service.hpp`: owns a `TasteSync`, a `LearningTaste`, and an `Executor`; `Taste& taste()`; flushes every 3 s on the executor (decision 1); destructor stops the timer, drains the executor (contract: drain before destroying `LearningTaste`/`TasteSync`), then flushes once. Tested with a fake `SubsonicApi` (copy the shape of `core/tests/fake_subsonic_api.hpp`; don't edit core tests).

## Task C: Lyrics (`lyrics`)

Writes: `services/src/apollo/services/lyrics/*`, `services/tests/lyrics/*`, `docs/cpp-notes/services-lyrics.md`.
Port: `S/lyrics/FileLyricsStore` (jvmMain), `S/lyrics/WordLyricsClient`, `D/lyrics/LyricsService`, `D/lyrics/WordLyricsService`; tests `ST/lyrics/WordLyricsClientTest`, `DT/lyrics/WordLyricsServiceTest`.

- `FileLyricsStore : LyricsStore` reading/writing `<dir>/<songId>.json` in the the old app format; must unwrap `{"lyrics": {...}}` and treat a throwing `from_json` as a miss (plan2-inputs contract).
- `QtLyricsHttp : LyricsHttp` over `HttpClient`; `ApiError` from the transport -> nullopt is fine either way, nothing else escapes.
- `WordLyricsClient` + `deriveWordLyricsUrl`; `WordLyricsService` with the offline copy in `word-lyrics/`, `TERMINAL` statuses and polling as the old app. the old app's `Flow<Lyrics>` becomes a blocking call with a callback (`upgrades(song, onUpgrade)`), run on a worker, sleeping with `cancellableSleep` so a song change stops it.
- `LyricsService`: `LyricsFinder` with `FileLyricsStore`, `QtLyricsHttp`, `cancellableSleep`; `lyrics(song)`, `cached(id)`, `upgrades(...)`.

## Task D: Hi-res art (`art`)

Writes: `services/src/apollo/services/art/*`, `services/tests/art/*`, `docs/cpp-notes/art.md`.
Port: `D/art/ArtMatch`, `D/art/HiResArt`; tests `DT/art/ArtMatchTest`, `DT/art/HiResArtTest`.

Same cache layout (`covers/` + `index.json`, statuses incl. `NONE = "none:2"`, `MIN_PX = 1000`), same iTunes/MusicBrainz queries and ranking, same spacing between requests (use `cancellableSleep`). Base URLs injectable so tests hit `FakeHttpServer`. Image width via `QImageReader` (Qt Gui is linked to this area).

## Task E: MusicBrainz, ListenBrainz, artist aliases (`sync`, `artists`)

Writes: `services/src/apollo/services/sync/*`, `services/src/apollo/services/artists/*`, `services/tests/sync/*`, `services/tests/artists/*`, `core/src/apollo/artists/artist_aliases_json.{hpp,cpp}`, `core/tests/artist_aliases_json_test.cpp`, `docs/cpp-notes/sync.md`.
Port: `D/sync/Brainz`, `D/sync/BrainzSync`, `D/artists/ArtistIdentity`; tests `DT/sync/BrainzTest`, `DT/sync/BrainzSyncTest`, `DT/artists/ArtistIdentityTest`.

- `MusicBrainz` (rating XML, Digest auth with `digestResponse` exactly as the old app, MD5 via `QCryptographicHash`, cnonce from `QRandomGenerator::system()`, 1.1 s spacing via `cancellableSleep`), `ListenBrainz` (validate, love), `BrainzSync` (`syncAll` with the same progress and summary strings). Base URLs injectable for tests.
- `ArtistIdentity`: `artists.json` cache (format in core `artist_aliases_json`), MusicBrainz alias lookup, `refresh()` blocking on a worker; aliases readable from the UI thread (mutex-guarded getter plus an `onChanged` callback or Qt signal).

## Task F: EQ store, controller, output watcher (`eq`)

Writes: `services/src/apollo/services/eq/*` except `eq_lavfi.*` and `eq_sink.hpp`, `services/tests/eq/*` except `eq_lavfi_test.cpp`, `core/src/apollo/eq/eq_json.cpp`, `core/tests/eq_json_test.cpp`, `docs/cpp-notes/services-eq.md`.
Port: `S/eq/EqProfile` (its @Serializable shape), `D/eq/EqStore`, `D/eq/EqController`, `D/eq/OutputWatcher`; tests `DT/eq/EqStoreTest`, `DT/eq/OutputWatcherTest`.

- Core `eq_json.cpp`: the the old app JSON shape exactly (enum names `PEAK`, `LOW_SHELF`, `HIGH_SHELF`; nullable `right`; field names as the old app). Test with a JSON string in the old app's exact output (write one by hand from the @Serializable shape) round-tripping byte-for-byte.
- `EqStore(dir)`: list/get/save/delete/rename/duplicate as the old app, atomic writes, bad files skipped.
- `OutputWatcher` (QObject, UI thread): default sink via `pactl get-default-sink`, follows `pactl subscribe` with QProcess; `outputId()` getter + `outputChanged` signal; parsing split out and unit-tested without pactl.
- `EqController` (QObject, UI thread): resolves the active profile from bindings/default exactly as the old app, pushes to an `EqSink&`, persists via callbacks taking/returning `Config` (no direct config store dependency).

## Task G: Output probing and device reservation (`output`)

Writes: `services/src/apollo/services/output/*` except `output_args.*`, `services/tests/output/*` except `output_args_test.cpp`, `docs/cpp-notes/output.md`.
Port: rest of `D/output/OutputArgs` (`AlsaDevices`, `PipeWireCheck`, `HwParams`), `D/output/DeviceReservation`; tests `DT/output/OutputTest`, `DT/output/DeviceReservationTest`.

Parsers pure and tested; command runners via QProcess with the old app's 5 s limit. `DeviceReservation` speaks `org.freedesktop.ReserveDevice1` on the session bus with QtDBus, priority 100, same flags; `acquire()` returns success or a user-facing error, RAII release. Tests use made-up device names only (never `Audio0`/real cards).

## Task H: libmpv player (`player`)

Writes: `services/src/apollo/services/player/*`, `services/tests/player/*`, `docs/cpp-notes/player.md`.
Port: `D/player/Mpv` (behaviour, not the IPC transport), `D/player/PlayerController`; tests `DT/player/PlayerControllerTest`.

- `Mpv`: RAII over the libmpv client API (`mpv_create`, options, `mpv_initialize`, `mpv_terminate_destroy`). Takes the same `--name=value` / `--no-name` argument list the old app passed to the mpv binary and applies each with `mpv_set_option_string`. `command(args) -> mpv_node result` (as QVariant or a small struct; `loadfile` returns `playlist_entry_id`), `setProperty`, `getProperty`, `observe`. Events: the wakeup callback queues a drain onto the Mpv object's thread, which turns each event into a plain struct and emits it. Failures throw a `MpvError`. libmpv needs `LC_NUMERIC=C` (the test main sets it).
- `PlayerController : PlayerActions, EqSink`, UI thread, same behaviour as the old app: queue/entry-id bookkeeping, `leaving()` taste rules, mixes (`MIX_FROM_CURRENT = 20`, `MIX_FROM_PICK = 30`), Continuous Play top-ups via `QueueControl` with the generation check, scrobble rules (`SCROBBLE_CAP_MS`, now-playing once audio advances), EQ install + live `af-command` diffs, exclusive output reservation/release on idle, `restartOutput`, device probe after `PROBE_DELAY_MS`, exclusive rate error. Constructor mirrors the old app's parameters (API, `MixEngine&`, `ContinuousPlay&`, config getter, output args function, extra mpv args, reserve function returning an RAII handle or throwing with a user-facing message, device label, optional probe, saveVolume, `Taste&`).
- Threads: mpv calls on the UI thread; mixes, top-ups, scrobbles, probes on Executors; results come back with `QMetaObject::invokeMethod(this, ..., Qt::QueuedConnection)`. A new mix/queue stops the previous mix job's `std::stop_source`. `QueueControl` is called on a worker and must reach the UI thread without deadlocking shutdown: never `Qt::BlockingQueuedConnection` while the UI thread may be joining that worker; wait on a future while checking `currentStop()`.
- Tests: port PlayerControllerTest with `--ao=null`; generate tone files with `ffmpeg` into a temp dir as the old app does; the fake API's `streamUrl` returns those file paths.

## Task I: MPRIS (`mpris`)

Writes: `services/src/apollo/services/mpris/*`, `services/tests/mpris/*`, `docs/cpp-notes/mpris.md`.
Port: `D/mpris/Mpris`; tests `DT/mpris/MprisTest`.

QtDBus adaptors for `org.mpris.MediaPlayer2` and `.Player` on `/org/mpris/MediaPlayer2`, driven by a `PlayerActions&` (UI thread), metadata as the old app (cover URL via an injected function), `PropertiesChanged` on `stateChanged`, Raise/Quit via injected callbacks. Bus-name suffix is a constructor parameter; the test uses a unique one (the old app owns `org.mpris.MediaPlayer2.apollo` on this machine). If no session bus is available the test is skipped with a message.

---

## Integration (main thread)

Merge each area branch into `plan2`, add cpp-notes index lines, `AppServices` composition root + `apollo-services` smoke binary (`--import`, `--ping`), full ASan build (`scripts/test.sh`), then merge `plan2` into `c++`.

## Outcome (2026-11-16)

All nine areas landed, reviewed and fixed; `AppServices` + `apollo-services --import|--ping` added. Full ASan/UBSan build: 347/347 tests, three runs in a row. `--ping` logs in to the real Navidrome with the keyring password.

Follow-ups for later plans:
- `reserveOutput` runs on the UI thread (blocking D-Bus + 300 ms settle) on first exclusive play; move it off the UI thread with the UI work.
- `OutputWatcher` blocks up to 3 s at construction (the old app parity, so the EQ starts on the right profile); revisit when the window exists.
- Exclusive mode going idle destroys mpv to free the device, losing mpv's playlist while the queue is still shown (the old app parity).
- `apollo::signals` clashes with Qt's `signals` macro; player includes it first. Consider `QT_NO_KEYWORDS` project-wide.
- Some areas still keep a private atomic writer (eq, artists); fold into `config/atomic_file`.
- The importer skips `aligner.json` and `aligner-lyrics/`; add them with the aligner port (phase 8).
- Library SQLite store: Plan 3.
