# C++ notes: EQ (core/src/apollo/eq)

- `std::optional` return for "might not exist": `biquad::coeffs` (biquad.hpp) returns
  `nullopt` for disabled or above-Nyquist filters; `EqProfile::parse` returns `nullopt` for bad
  text. The caller must check before use, unlike a null pointer that silently crashes.
- `std::span<const double>`: `responseDb` takes a view of any contiguous doubles (a vector,
  an array) without copying; `const` means it only reads.
- `std::regex` (eq_profile.cpp, `parse`): the three AutoEq patterns are `static const` so they
  compile once. `regex_search` finds a match anywhere (like the old app `find`); `^`/`$` anchor it.
  `icase` makes it case-insensitive. Raw strings `R"(...)"` avoid doubling backslashes.
- `constexpr` constants (`NYQUIST_GUARD`, `EqProfile::MAX_FILTERS`...): values fixed at compile
  time, no runtime cost and usable in other constant expressions.
- `double` rather than `float`: the biquad maths subtracts near-equal numbers (cancellation),
  and 32-bit floats lose too much precision at low frequencies; `double` is the safe default.
- `std::ranges` (`all_of`, `max_element`, `find`) read better than raw iterator pairs.
- `switch` over an `enum class` without a default lets the compiler warn when a case is missing
  (`coeffs` in biquad.cpp, `code` in eq_profile.cpp).
- `thread_local std::mt19937_64` seeded from `std::random_device` (`newId`): one generator per
  thread, so no locking; bit masks set the UUID v4 version and variant nibbles.
