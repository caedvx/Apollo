# C++ notes: output (services/src/apollo/services/output)

- Namespaces instead of the old app `object`s: `alsa_devices::parse`, `pipewire_check::warnings`,
  `hw_params::probe` are free functions grouped by namespace; there is no state to put in a class.
- Pure parsers plus thin runners: `parse*`/`warnings`/`sinkCard` take strings and are tested on
  fixed text; `list`, `current`, `read`, `probe` only fetch that text from a command or /proc.
- `QProcess` (run_command.cpp): `MergedChannels` joins stderr into stdout like the old app's
  `redirectErrorStream`; a `QElapsedTimer` gives start + finish one 5 s budget, then `kill()`
  and a bounded wait.
- `std::regex` with raw strings `R"(...)"`; `static const` compiles each pattern once.
  `sregex_iterator` walks every match (`parseVolume` keeps the lowest), `sregex_token_iterator`
  with `-1` splits on the pattern (`parseAllowedRates`). the old app's MULTILINE `^` becomes a
  line-by-line search (`findOnLine` in hw_params.cpp).
- `std::from_chars` (`toInt`): parses an int with no exceptions and no locale, and reports
  leftovers, the same as the old app `toIntOrNull`.
- nlohmann `json::parse(text, nullptr, false)` returns a discarded value instead of throwing on
  bad input, so `sinkCard` checks `is_array()` rather than catching.
- `std::expected<void, std::string>` (C++23) for `acquire()`: success or the reason, without
  exceptions. `[[nodiscard]]` on `expected` makes ignoring a result a compile error, hence the
  explicit `(void)` on the best-effort `ReleaseName`.
- QtDBus export (reservation_holder.hpp): `Q_CLASSINFO("D-Bus Interface", ...)` names the
  interface, public slots become methods (`RequestRelease`), `Q_PROPERTY`s become D-Bus
  properties (`Priority`, `ApplicationName`), so no XML or adaptor class is needed.
- Bus calls are built by hand with `QDBusMessage::createMethodCall` so the `RequestName` flags
  go out as `u` (unsigned) exactly as the protocol wants.
- RAII: `DeviceReservation`'s destructor releases the name and closes its private connection
  (`connectToBus` with a unique name, then `disconnectFromBus`). It is non-copyable, and a
  forward-declared `ReservationHolder` in a `unique_ptr` keeps Qt out of its header.
- Threads in the test: QtDBus delivers a call on the receiving object's thread. The fake owner is
  moved to its own `QThread` so it can answer while the test thread blocks in `acquire()`.
- Every bus call passes a 2 s timeout to `QDBusConnection::call` instead of the 25 s default.
  `RequestRelease` catches anything `onRelease` throws (`catch (...)`), since an exception must
  not unwind into QtDBus, and on agreeing releases our own name as ReserveDevice1 expects.
