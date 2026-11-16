# C++ notes: services lyrics (services/src/apollo/services/lyrics)

- Implementing a core interface (file_lyrics_store.hpp, qt_lyrics_http.hpp): `class FileLyricsStore : public
  LyricsStore` with `override` on each method. `override` makes the compiler check the signature really matches
  the base's virtual one, so a typo is an error instead of a silent new function.
- Exceptions as the error boundary (file_lyrics_store.cpp, `decode`): nlohmann's `get<Lyrics>()` throws
  `json::exception` on a wrong shape. It is caught right there and becomes "a miss", so only `ApiError` ever
  leaves the store. `json::parse(text, nullptr, false)` returns a discarded value instead of throwing.
- `std::variant` + `std::get_if` (file_lyrics_store.cpp, `put`): `Entry` is `Found` or `NotFound`; `get_if`
  returns a pointer to the `Found` or nullptr. No inheritance, no heap.
- Atomic file replace (config/atomic_file.cpp, `writeFileAtomically`): write `<name>.tmp`, close, check the stream,
  then `std::filesystem::rename`, which replaces the target in one step on the same file system. A crash leaves
  the old file or the new one, never half of each.
- `std::error_code` overloads (config/atomic_file.cpp, word_lyrics_service.cpp `deleteCopy`): most `std::filesystem`
  calls throw `filesystem_error` unless given an `error_code&` to fill in. Use the non-throwing form where a
  failure is expected or ignorable.
- `dump(-1, ' ', false, error_handler_t::replace)` (both writers): nlohmann throws on invalid UTF-8 by default;
  `replace` writes U+FFFD instead. `ensure_ascii = false` keeps "é" as raw UTF-8, like the old app. Keys come out
  sorted (`std::map`), unlike the old app's field order; both readers ignore key order.
- Cancellation without a stop parameter (word_lyrics_client.cpp, `get`): a stopped job makes `HttpClient` throw
  the same `ApiError` as a network failure. The catch block calls `throwIfStopped()` first, so cancellation
  escapes (like the old app rethrowing `CancellationException`) and every other failure becomes nullopt.
- Flow -> blocking call with a callback (word_lyrics_service.hpp, `upgrades`): the old app's `Flow<Lyrics>` becomes a
  function that calls `onUpgrade` for each value and returns when the flow would complete. The waits go through
  an injected `Sleep` (default `cancellableSleep`), so tests pass a recorder and run instantly, and a stopped
  job wakes the real sleep with `ApiError("Cancelled")`.
- `std::function` as a dependency (word_lyrics_client.hpp, `Auth`): the Subsonic auth params are asked for on
  every request, so a fresh salt can be used each time without the client knowing about Subsonic.
- `constexpr std::array<std::string_view, N>` + `std::ranges::find` (word_lyrics_service.cpp, `TERMINAL`): a
  fixed lookup table built at compile time; for three entries a linear search beats a `std::set`.
- UTF-8 vs UTF-16 (word_lyrics_service.cpp, `safe`): the old app's regex replaces per UTF-16 unit. Counting lead bytes
  (one `_` per sequence, two for 4-byte ones, which are surrogate pairs in UTF-16) gives the same file names.
- Member order is construction order (lyrics_service.hpp): `finder_` holds references to `store_` and `http_`,
  so those are declared first; copying is deleted because the references would point into the old object.
- Thread-local state (exec/cancel.hpp, used here): `currentStop()` reads a `thread_local` token set by the
  Executor's `StopScope`, which is how core's sleep/HTTP calls learn about cancellation without new parameters.
