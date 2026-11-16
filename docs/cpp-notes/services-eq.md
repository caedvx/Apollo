# C++ notes: EQ services (services/src/apollo/services/eq, core/src/apollo/eq/eq_json.cpp)

- Hand-written JSON output (`profileToJson`, eq_json.cpp): nlohmann prints doubles as `1e-05`,
  the old app as `1.0E-5`, so the the JSON library prettyPrint layout is built with plain string appends and
  `std::to_chars` (shortest round-trip digits, the same as the old runtime 19+). nlohmann still parses, and
  still escapes strings, so there is one JSON stack.
- `std::filesystem` (eq_store.cpp): `directory_iterator`, `extension()`, `create_directories`,
  and `rename` over the old file for an atomic save (`<id>.json.tmp`, then rename). The
  `std::error_code` overloads are used where a failure just means "skip", the throwing ones where
  the caller must know.
- `std::ranges::stable_sort` with a lambda comparator; the key is `QString::toLower`, so names sort
  like the old app's Unicode `lowercase()` (UTF-16 order), not byte order.
- `std::ranges::find(profiles_, id, &EqProfile::id)` (eq_controller.cpp): a projection compares
  one member without writing a lambda.
- `std::erase_if` on a `std::map` (`EqController::remove`) drops every binding to a deleted profile.
- References as members (`EqStore&`, `EqSink&`): the controller doesn't own them, the caller
  keeps them alive longer. `std::function` callbacks read and save `Config`, so the controller
  needs no config store.
- QObject + `Q_OBJECT` + `signals:` (EqController, OutputWatcher): plain getters for state, a
  signal per change. Lambdas connected with a context object (`this`) are cut when it dies.
- QProcess (output_watcher.cpp): `pactl subscribe` runs asynchronously; `readyReadStandardOutput`
  plus `canReadLine` handles lines as they come, `finished` schedules a restart with
  `QTimer::singleShot`. A sequence number (`latestQuery_`) drops answers from stale queries.
- Pure functions in a namespace (`output_watcher::isOutputEvent`, `parseDefaultSink`,
  `outputIdFor`) keep the parsing testable without pactl; tests swap the commands via `Options`.
- `directory_iterator::increment(ec)` (eq_store.cpp): the range-for form throws if the next entry
  can't be read; a manual loop with an `error_code` just stops. Ids are checked against
  `[A-Za-z0-9-]+` with `std::ranges::all_of` before they become file names.
- `try`/`catch (const std::exception&)` in one helper (`EqController::attempt`): a failed write
  becomes a `notice` signal; an exception must never unwind through Qt's event loop.
- Signal types: `QString` for `notice`; `std::optional<std::string>` for `outputChanged` is made
  known to Qt with `Q_DECLARE_METATYPE` + `qRegisterMetaType` so queued connections can copy it.
- Reentrancy: a slot on `outputChanged` may call `close()` while one of the subscriber's own
  signals is running, so `close()` uses `deleteLater()` and each handler keeps its own pointer.
