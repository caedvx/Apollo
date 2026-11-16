# C++ notes: MPRIS (services/src/apollo/services/mpris)

- `QDBusAbstractAdaptor` subclasses (mpris_adaptors.hpp): one per D-Bus interface, named by
  `Q_CLASSINFO("D-Bus Interface", ...)`. Public slots become methods, `Q_PROPERTY`s become
  properties; Qt answers `org.freedesktop.DBus.Properties` Get/GetAll/Set from them, so no
  hand-written Properties code. A `WRITE` accessor (`Volume`) is what makes a property settable.
- The adaptors are children of `Mpris` (`new MprisRootAdaptor(this)`): Qt's parent/child
  ownership deletes them with it, and `registerObject(..., ExportAdaptors)` exports them all.
- Qt types map to D-Bus signatures: `QString` s, `double` d, `qlonglong` x, `QStringList` as,
  `QVariantMap` a{sv}, `QDBusObjectPath` o. `mpris:length` is wrapped as `qlonglong` so it goes
  out as x, as MPRIS requires.
- A private connection (`QDBusConnection::connectToBus` with a unique name) gives each `Mpris`
  its own bus name and object path; the destructor unregisters and `disconnectFromBus`es (RAII).
- `PropertiesChanged` is not automatic for adaptors: `sendPropertiesChanged` builds the signal
  with `QDBusMessage::createSignal` and `<<`. `onStateChanged` keeps the last id/playing/duration
  and volume so it only fires when they move (the old app's `distinctUntilChanged`).
- `std::function` injection (`CoverUrl`, raise, quit): the caller decides what a cover URL is and
  what raising means; an empty function is testable with `static_cast<bool>`.
- Iterating a `QString` (trackPath) walks UTF-16 units, the same units the old app's regex sees, so an
  emoji (two units) gives `__`. An empty id becomes `.../track/_`: a D-Bus path may not end in `/`.
- One snapshot per call: `player().state()` copies the whole queue, so each entry point takes it
  once and passes `const PlayerState&` to `playbackStatus`/`metadata`.
- Spec edge cases: `setVolume` drops NaN/inf and `std::clamp`s to [0, 1]; `SetPosition` ignores
  a track id that isn't the current one and positions outside [0, length].
- Tests (tests/mpris): the service and client share the main thread, so calls use
  `QDBus::BlockWithGui`, which spins the event loop while waiting instead of deadlocking.
  Signals are caught by a small `Q_OBJECT` recorder; a `.cpp` with `Q_OBJECT` needs
  `#include "<file>.moc"` at the end for AUTOMOC.
