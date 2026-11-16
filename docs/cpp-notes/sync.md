# C++ notes: MusicBrainz, ListenBrainz, artist aliases (services/src/apollo/services/{sync,artists})

- Blocking calls on a worker instead of the old app `suspend`: `MusicBrainz`, `ListenBrainz`, `BrainzSync::syncAll`
  and `ArtistIdentity::refresh` just block; the caller posts them to an `Executor`. Waits use
  `cancellableSleep`, so a stopped job wakes at once instead of finishing its 1.1 s pause.
- `std::mutex` + `std::scoped_lock` replace the old app's coroutine `Mutex`: `MusicBrainz::paced` holds `gate_`
  across the request so two threads can't both skip the spacing. `ArtistIdentity::aliases()` copies the value
  out under the lock, so the UI thread never sees a half-written grouping.
- A tiny RAII struct (`StampLast` in `paced`) sets `last_` in its destructor, which runs whether the request
  returns or throws: the C++ form of the old app's `try { } finally { }`.
- `std::chrono::ceil` rounds the remaining wait up to whole milliseconds; `duration_cast` truncates, which
  would sleep a hair too short.
- `std::optional` for "maybe": `validate()` returns the user name or `nullopt`; `digestResponse` takes
  `std::optional<std::string> qop` for the legacy no-qop form; `lookup` returns `nullopt` when it failed
  (so the name is retried) versus an empty vector when MusicBrainz knew nothing (cached as such).
- `std::function` hooks: `BrainzSync` takes three, and an empty one means "service off" (the old app's nullable
  lambdas). `makeBrainzSync` captures `std::shared_ptr`s to the clients in its lambdas so they live as long
  as the hooks.
- `std::regex` + `std::sregex_iterator` walk the digest challenge's `key=value` / `key="value"` pairs
  (brainz.cpp); a `static const` regex compiles once. Raw strings `R"(...)"` keep the XML and JSON readable.
- Qt only inside .cpp files: `QCryptographicHash` for MD5, `QRandomGenerator::system()` for the cnonce,
  `QUrl` for the base URL's path. Headers speak `std::string`.
- `nlohmann::ordered_json` (core artist_aliases_json.cpp) keeps artists.json in file order, and
  `dump(4, ' ', false)` matches the JSON library's pretty print byte for byte (4 spaces, raw UTF-8, `[]` for empty).
  `ArtistCache` is a vector of pairs for that reason; `candidatesByName` turns it into a map for lookups.
- Atomic save: write `artists.json.tmp`, then `std::filesystem::rename` over the old file.
- Tests: injectable base URLs aim every client at `FakeHttpServer`; `QTemporaryDir` holds the cache.
