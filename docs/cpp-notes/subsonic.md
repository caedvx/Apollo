# C++ notes: subsonic (services/src/apollo/services/subsonic)

- Implementing a core interface (subsonic_client.hpp): `SubsonicClient : public SubsonicApi` with
  `override` on every method, so a typo or a changed signature in core is a compile error instead of
  a silent new overload. The UI and mix code only see `SubsonicApi&`; tests swap in fakes.
- Error subclass with data (`SubsonicError : ApiError`): carries the Subsonic code (40 = wrong
  password, 70 = not found) or the HTTP status. Callers that only care "it failed" catch `ApiError`;
  the test catches `SubsonicError` to check `code`. `what()` is the server's message, as in the old app.
- One exception type out (subsonic_client.cpp, `parsed`): nlohmann throws `json::exception` on a
  missing key or wrong type. A small function template runs the parse lambda and rethrows those as
  `ApiError`, so the core contract ("only ApiError escapes") holds. The template parameter is just
  "any callable"; the return type is deduced from the lambda.
- `Json::parse(body, nullptr, false)` (`decode`): no throw on bad text, returns a discarded value
  that fails `is_object()`. The envelope is checked before anything reads it.
- Range-checked numbers (`wholeNumber`, `toInt`): `get<int>()` on a double that doesn't fit is
  undefined behaviour. The helper accepts integers in range and floats with no fraction (`180.0`),
  and throws `json::out_of_range` otherwise, which `parsed` turns into `ApiError`.
- DTOs folded into functions (subsonic_dto.cpp): the old app needs `@Serializable` classes then
  `toModel()`; here each `song(json)` builds the core struct directly with designated
  initialisers (`.id = ..., .title = ...`), which must follow declaration order and make every
  field's source visible. the old app defaults (`name = ""`, `songCount = 0`) become `value_or`.
- Presence vs value (`starred`, `field`): Subsonic marks a favourite with a timestamp, so a key
  that exists and isn't `null` means true. `field()` returns a pointer (nullptr = absent or null),
  the C++ stand-in for the old app's `String?`.
- Injected randomness (`SaltSource`, a `std::function<std::string()>`): production uses
  `QRandomGenerator::system()`; a test passes a counter lambda to check which salt goes where
  (image salt fixed per instance, a fresh one per request and stream URL). Requests run on several
  workers, so the source must be thread-safe; the test counter is a `std::atomic<int>`.
- Qt stays in the .cpp: `QCryptographicHash` for MD5, `QRandomGenerator` for salts. The header
  speaks `std::string` and core structs; `nlohmann/json_fwd.hpp` declares `json` without the
  full parser for the private `call()` return type.
- `std::ranges::stable_sort(genres, std::greater{}, &Genre::songCount)`: descending by a member
  projection; stable keeps the server's order among ties, like the old app's `sortedByDescending`.
- `std::ranges::find_if` twice (`getLyrics`): "first synced with lines, else first with lines"
  reads the same as the old app's `firstOrNull { } ?: firstOrNull { }`.
- Tests (services/tests/subsonic): fixtures copied from the the old app test resources into `data/`
  and served by `FakeHttpServer`; requests are inspected after the call instead of through a mock
  engine. `QUrlQuery` parses the URLs `streamUrl`/`coverArtUrl` return.
