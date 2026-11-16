# C++ notes: taste sync and mix engine

- **Interfaces plus references instead of DI frameworks.** `Taste`, `MixHooks`, `TasteCache` are abstract
  classes; `MixEngine` and `TasteSync` take them by reference and never own them
  (`mix_engine.hpp`, `MixEngine` members `api_`, `hooks_`, `taste_`). The caller keeps the objects alive.
- **Default collaborators as function-local statics.** `noHooks()` and `noTaste()` return a reference to a
  `static` instance, created on first call and thread-safe since C++11 (`mix_engine.cpp`, `noHooks`).
- **`std::function` instead of Flow/suspend.** `instantMix` takes an `onBatch` callback and also returns the
  concatenation (`mix_engine.hpp`); `LearningTaste` takes a `post` callback to run work elsewhere
  (`taste.hpp`, `LearningTaste::Post`). Tests pass an inline lambda.
- **`std::mutex` with `std::scoped_lock`.** The lock is released when the scope ends, even on an exception
  (`taste_sync.cpp`, `TasteSync::state`). `TasteSync` holds it across API calls on purpose so a pull and a
  record never interleave; `LearningTaste::picks_` has its own mutex (`taste.cpp`, `picked`).
- **`<random>` engines and seeding.** `std::mt19937_64` seeded from a `uint64_t`; production passes
  `std::random_device{}()`, tests pass fixed seeds (`mix_engine.cpp`, `shuffled`). A distribution object is
  separate from the engine: `std::uniform_real_distribution<double>` turns raw bits into [0, 1).
- **Exceptions as the error path.** API calls throw `ApiError`; `catch (const ApiError&)` takes the fallback
  route (`mix_engine.cpp`, `instantMix`). Only `ApiError` is caught, so a bug elsewhere is not hidden.
- **Projections in `std::ranges`.** `std::ranges::find(lists, BURIED_PLAYLIST, &Playlist::name)` compares a
  member instead of the whole object (`taste_sync.cpp`, `pull`).
