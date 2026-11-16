# C++ notes: config, import, keyring, taste persistence (services/.../config, services/.../taste)

- `nlohmann::ordered_json` (config_store.cpp): keeps keys in insertion order, so `dump(4)` writes config.json
  byte-for-byte like the old app (plain `json` sorts keys). One small overloaded `read` per field type checks the
  JSON type first; any mismatch throws, and `loadConfig` turns that into defaults, as the JSON library did.
- Function overloading (`read(root, key, bool&)`, `read(..., int&)`...): the compiler picks the version from the
  member's type, so `fromJson` is one uniform list of lines.
- `= default` `operator==` on `Config` (config.hpp): member-wise comparison for free, like a the old app data class.
- Atomic file write (atomic_file.cpp): write `<name>.tmp`, then `std::filesystem::rename`, which replaces the target
  in one step on the same filesystem. Readers see old or new content, never half.
- `std::filesystem` (importer.cpp): `recursive_directory_iterator`, `relative`, `copy_file` with
  `overwrite_existing`. Errors arrive as `filesystem_error`; the importer catches per item so one bad file doesn't
  stop the rest. The `std::error_code` overloads of `exists`/`is_directory` never throw.
- `inline constexpr std::string_view` (paths.hpp): file names defined once in a header, no copies, no ODR trouble.
- `QProcess` (keyring.cpp): blocking `waitForStarted`/`waitForFinished` work from any thread without an event loop.
  The program path is a constructor argument, so tests run a fake shell script instead of the real keyring.
- RAII test helper `EnvOverride` (paths_test.cpp): sets an environment variable and restores it in the destructor,
  even when a `REQUIRE` fails and throws.
- Member order matters (taste_service.hpp): members are built top to bottom and destroyed bottom to top. The cache
  comes before the TasteSync that holds a reference to it; the executor before the LearningTaste whose `post`
  lambda uses it.
- `std::jthread` + `condition_variable_any::wait_for(lock, stop_token, ...)` (taste_service.cpp): a timer thread that
  sleeps between flushes but wakes at once when `request_stop()` is called, so the destructor never waits 3 s.
- `std::atomic<bool>::exchange` (`postFlush`): sets the flag and returns the old value in one step, so only one
  flush is queued at a time even when the server is slow.
- Destructor ordering (`~TasteService`): stop the timer, post a final flush, `drain()`. The executor has one thread,
  so the flush runs after every record already queued, and nothing touches the LearningTaste after it.
- Test fake with a `std::mutex` (tests/taste/fake_subsonic_api.hpp): the service calls it from its worker thread
  while the test reads `calls()`, so every access is locked and getters return copies.
