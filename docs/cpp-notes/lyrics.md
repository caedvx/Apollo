# C++ notes: lyrics (core/src/apollo/lyrics)

- `std::string_view` (lrc.cpp, `parse`, `splitLines`, `trim`): a non-owning pointer + length into
  someone else's text. Slicing (`substr`, `remove_prefix`) copies nothing. The catch is lifetime:
  the viewed string must outlive the view, so anything stored long-term (`Word::text`) is
  copied into a `std::string`.
- Bytes, not characters: lyrics are UTF-8, but every delimiter (`[ ] < > : . whitespace`) is ASCII
  and never appears inside a multi-byte sequence, so byte-wise splitting is safe (lrc.cpp `matchTag`).
- `std::from_chars` (lrc.cpp, `digits`): number parsing that never throws and never allocates.
  The digit count is capped by the grammar first, so overflow cannot happen.
- Hand-written matcher instead of `std::regex` (lrc.cpp, `matchTag`): the the old app patterns are
  simple and deterministic, and a loop is faster and easier to step through in a debugger.
- `std::ranges::stable_sort` with a projection (lrc.cpp, end of `parse`): `&LyricLine::startMs`
  sorts by that member. Stable keeps equal stamps in file order, like the old app's `sortedBy`;
  plain `sort` makes no such promise.
- nlohmann ADL hooks (lyrics.cpp bottom): `to_json`/`from_json` free functions in the same
  namespace as the type are found by argument-dependent lookup, so `json j = lyrics;` and
  `j.get<Lyrics>()` just work. `json_fwd.hpp` in the header keeps the full json include out.
- `std::optional` for "missing" (`LyricLine::startMs`, `words`): `from_json` treats an absent key
  and `null` the same, and `to_json` omits `words` but writes `"startMs": null`, matching the old app.
- `std::variant` (lyrics_finder.hpp, `LyricsStore::Entry`): a closed "one of these types" that
  replaces the old app's sealed interface. Read it with `std::get_if<Found>(&entry)`, which gives a
  pointer or nullptr (lyrics_finder.cpp, `cached`); `std::visit` is the alternative when every
  case needs handling. Needs no inheritance and no heap.
- Injecting time (lyrics_finder.hpp, `sleep` constructor argument): the finder calls a
  `std::function` instead of `std::this_thread::sleep_for`, so tests pass a lambda that records
  the delays and the retry tests finish instantly. Same idea for `LyricsHttp` and `LyricsStore`.
- UTF-8 vs code points (lyrics_finder.cpp, `decodeUtf8`/`key`): a `char` is a byte, but "é" is two
  bytes and "夜" three. To drop punctuation and lowercase per character, decode to `char32_t`
  code points, decide, then re-encode. Bad bytes are skipped instead of throwing.
- `std::regex` with `std::regex::icase` (lyrics_finder.cpp, `cleanTitle`): fine for short titles;
  built once as `static const` because compiling a regex is the expensive part.
- Parsing untrusted JSON (lyrics_finder.cpp, `lrclib`): `Json::parse(body, nullptr, false)`
  returns a "discarded" value instead of throwing, then `is_object()`/`is_string()` checks.
- `key()` limits: only Latin-1 and Latin Extended-A are case-folded (Greek and Cyrillic keep their case);
  combining marks are kept as letters.
- ASCII helpers (text.cpp, `apollo::ascii`): `trim`, `isSpace`, `lowerAscii`, `upperAscii`. `<cctype>`
  follows the C locale, which Qt changes with `setlocale`, so core never calls it.
