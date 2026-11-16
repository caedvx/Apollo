# C++ notes: art (services/src/apollo/services/art)

- Free functions in a namespace (art_match.hpp, `art_match::`): the the old app `object ArtMatch` holds no
  state, so it becomes plain functions. Nothing to construct, trivially testable.
- Dangling pointer to a temporary (art_match.cpp, `itunes`): `for (const Json& r : arrayIn(...))` keeps
  the returned array alive only for the loop. Remembering `&r` past the loop pointed into freed memory
  and crashed; the array is now a named local so the best match outlives the loop.
- `std::regex` as `static const` (art_match.cpp, `norm`, `titles`, `isSingle`): compiled once. The
  patterns run on UTF-8 bytes; every literal in them is ASCII, so multi-byte letters just fall into
  the `[^a-z0-9]+` run like the old app's non-ASCII chars do.
- Multi-delimiter split by hand (art_match.cpp, `artists`): at each byte the first delimiter that fits
  wins, which is how the old app's `split("•", ";", ...)` behaves; "•" is just a 3-byte string here.
- `std::ranges::stable_sort` with `std::ranges::greater{}` and a projection (`releaseGroups`):
  best score first, ties kept in server order like `sortedByDescending`.
- Owning a worker (hi_res_art.hpp, `worker_`): one `Executor` thread replaces the the old app channel +
  coroutine, so lookups run one at a time. It is the last member, so it is destroyed (stopped and
  joined) first; the destructor also stops it explicitly before anything else goes.
- Cancellation (hi_res_art.cpp, `bytes`, `text`, `spaced`): HttpClient throws `ApiError` both for a
  dead network and for a stopped job. `throwIfStopped()` in the catch tells them apart, so shutdown
  aborts the lookup instead of being recorded as a miss. Spacing and retries use `cancellableSleep`.
- Shared state across threads (`mutex_`, `std::atomic<int> version_`): `model`/`status` run on the UI
  thread, `decide` on the worker. The index is copied under the lock and written outside it; only the
  worker writes, so snapshots never go backwards.
- Signal from a worker thread (`versionChanged`): emitting is thread-safe; with the default
  AutoConnection a receiver living on the UI thread gets it queued onto its event loop.
- Atomic file writes: config's `writeFileAtomically` (temp file, `fsync`, rename), so a crash never
  leaves a half-written index.json or cover.
- Untrusted names (`isSafeName`): the server's cover id becomes a file name, so only `[A-Za-z0-9_.-]`
  without ".." is accepted; anything else could reach outside the covers dir and is never looked up.
- Regex input cap (art_match.cpp, `capped`): libstdc++'s `std::regex` recurses per character, so
  server strings are cut to 512 bytes first; `isSingle` keeps the tail, where its suffix is.
- Image size without decoding (`width`): `QImageReader::size()` reads the header only; `read()` is the
  fallback. `QByteArray::fromRawData` wraps the std::string bytes without copying.
- Injectable endpoints and timing (`HiResArtEndpoints`, `HiResArtTiming`): tests point every host at
  one FakeHttpServer and set spacing/retry delays to zero.
