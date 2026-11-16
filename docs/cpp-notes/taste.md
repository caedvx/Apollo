# C++ notes: taste (core/src/apollo/taste)

- Immutable value type: `TasteState` (taste_state.hpp) has no setters. `skipped`, `played`, `banned`,
  `reset` are `const` methods that copy the map, change the copy and return a new `TasteState`
  (`update` in taste_state.cpp). Copies are cheap enough here and remove shared-state bugs.
- `std::stable_sort` / `std::ranges::stable_sort` (`rank`): sorting by a bool key keeps the original
  order inside each group, which is the the old app `sortedBy` behaviour. Plain `sort` may reorder equals.
- A projection as the third argument (`ranges::stable_sort(kept, {}, isPenalised)`) sorts by a key
  function without writing a comparator.
- `std::int64_t` for epoch milliseconds: they reach ~1.8e12, which overflows 32-bit `int`. Also
  `positionMs * 5` in signals.hpp needs the 64-bit width.
- `constexpr` functions (signals.hpp): `isEarlySkip` can run at compile time and live in a header.
- `std::optional<std::string>` for nullable fields (`TasteEntry::artistId`), `value_or` for a default.
- JSON default omission (taste_json.cpp, `entryToJson`): fields equal to their default are not
  written, matching the old app `encodeDefaults = false`. `nlohmann::ordered_json` keeps keys in the order
  they were inserted, so each entry matches the the old app field order (the order of song ids is unspecified).
- Decoding does not throw on bad JSON: `Json::parse(..., nullptr, false)` returns a "discarded" value on bad input
  instead of throwing, and every field is checked with `find` + `is_*` before use. Failure is
  `std::nullopt` or an empty state.
- `std::set<std::string>` for members: sorted, so the JSON array comes out in a stable order.
- Encoding: `dumpJson` passes `error_handler_t::replace`, so invalid UTF-8 in an id becomes U+FFFD
  instead of a `type_error.316` (taste_json.cpp).
