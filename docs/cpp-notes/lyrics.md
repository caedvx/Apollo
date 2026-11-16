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
