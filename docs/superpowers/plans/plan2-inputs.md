# Inputs for Plan 2 (services)

Carried over from Plan 1's reviews. Plan 2 must settle each one.

## Decisions to make
- **Taste flush trigger.** `LearningTaste::rank` calls `TasteSync::record` internally, so a "flush 3 s after the last record()" debounce can't see every change. Either add `std::function<void()> onRecorded` to `TasteSync` (called after the lock is released), or flush on a periodic timer (`dirty_` makes idle flushes free).
- **Cancellation.** Core has no stop token. A lyrics lookup can spend up to ~9 s in retry sleeps; mixes block on the network. Decide how shutdown and song changes cancel work (e.g. an injected `sleep` that checks a stop token, plus request timeouts in the Qt HTTP layer).
- **EQ profile and `artists.json` JSON.** the old app serialises `EqProfile` with enum names (`PEAK`, `LOW_SHELF`, `HIGH_SHELF`), not AutoEq codes. Put the JSON for these in core next to the taste JSON so there is one JSON stack.

## Contracts to respect
- Every interface implementation (`SubsonicApi`, `LyricsHttp`, `LyricsStore`, `TasteCache`, `MixHooks`) translates every failure into `apollo::ApiError`; nothing else may escape into core.
- Never call core's blocking methods on the UI thread: `TasteSync::state()` holds its lock across network I/O; `LyricsFinder::lyrics()` and `MixEngine` block on the network.
- Drain the executor passed to `LearningTaste` before destroying it or its `TasteSync`.
- The file `LyricsStore` must unwrap `{"lyrics": {...}}` in `~/.cache/apollo/lyrics/*` and turn a throwing `from_json` (bad file) into a cache miss.
- `MixEngine` may be shared between threads only if the `SubsonicApi`, `MixHooks` and `Taste` it holds are thread-safe (its own RNG is locked; its header overstates this); `ContinuousPlay::topUp` returns 0 immediately when another top-up is running.
- Qt calls `setlocale(LC_ALL, "")`; core uses `apollo/text.hpp` (`apollo::ascii`) for whitespace and case, so it is unaffected. Keep it that way.
- Before the mobile build, re-check `std::regex` deep-recursion limits under libc++ (EQ parse, `cleanTitle`).

## Execution
- Owner, 2026-11-16: run Plan 2 with the clanker army (max parallel, upfront contracts, disjoint file sets).
