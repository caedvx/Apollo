# C++ notes: artist grouping and album order

- **Projections with `std::ranges`.** `std::ranges::stable_sort(strong, std::greater<>{}, &Candidate::score)` sorts
  by a member without writing a lambda (`artist_grouping.cpp`, `group`; `album_order.cpp`, `topRatedChronological`).
- **Stable sort for the old app parity.** the old app's `sortedBy`/`sortedWith` are stable; `std::sort` is not, so equal
  elements could swap. Every sort here is `std::ranges::stable_sort`.
- **Custom comparators with a "missing last" rule.** `std::optional<int>` compares nullopt as smallest, which is
  the wrong way round here. `yearBefore` handles the four present/absent cases explicitly (`album_order.cpp`).
  Multi-key sorts return early on the first key that differs, then fall through to the tie-breaker.
- **groupBy keeps first-seen order.** `unordered_map` has no order, so a `std::vector` holds the groups and an
  `unordered_map<key, index>` finds them; `try_emplace` reports whether the key was new
  (`album_order.cpp`, `chronologicalByArtist`; `artist_grouping.cpp`, `keys`).
- **Structured bindings.** `auto [slot, inserted] = map.try_emplace(...)` and `for (const auto& [id, p] : map)`.
- **Parsing without exceptions.** `nlohmann::json::parse(body, nullptr, false)` returns a discarded value on
  bad input instead of throwing; type checks (`is_object`, `is_string`) replace the old app's `!!`
  (`artist_grouping.cpp`, `parseMusicBrainzSearch`).
- **Approximation.** `sortName` lowercases ASCII only; the old app's `lowercase()` is Unicode-aware.
