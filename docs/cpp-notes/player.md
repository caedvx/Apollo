# C++ notes: libmpv player

- **RAII over a C handle.** `Mpv` owns one `mpv_handle*`: the constructor calls `mpv_create`, applies options and
  `mpv_initialize` (destroying the handle again if any step throws), the destructor calls `mpv_terminate_destroy`
  (`mpv.cpp`). Copying is deleted so two objects can never free the same handle.
- **A C callback into a QObject, safely.** libmpv's wakeup callback fires on its own threads and only gets a
  `void*`. It points at a small `Waker` struct (mutex + `Mpv*`), not at the object: the destructor nulls the
  pointer under the mutex before tearing mpv down, so a late wakeup finds nothing to post to (`Mpv::wakeup`).
- **Hopping threads with `QMetaObject::invokeMethod(obj, lambda, Qt::QueuedConnection)`.** The call is queued on
  `obj`'s thread and dropped if `obj` is deleted first. Used for mpv's wakeups, `submit`, worker results and
  probe results (`player_controller.cpp`).
- **`std::atomic<bool>::exchange` to coalesce.** Many wakeups post one drain; the drain empties the queue with
  `mpv_wait_event(handle, 0)` until `MPV_EVENT_NONE` (`Mpv::drain`).
- **C data to value types.** `mpv_node` trees become `QVariant` (map/list/string/int/double/bool) and each event a
  plain `MpvEvent` struct, so nothing past `mpv.cpp` touches libmpv memory; `mpv_free_node_contents` runs at once.
- **`QPointer` as a weak reference.** The drain loop checks `QPointer<Mpv>` after each emitted event, in case a
  slot deleted the player.
- **`std::promise` / `std::future` with a polling wait.** `QueueControl` is called on a worker but the queue lives
  on the UI thread. `onUiThread<T>` posts the work and waits with `future.wait_for(20ms)` in a loop, checking
  `throwIfStopped()` each time; it never uses `Qt::BlockingQueuedConnection`, which would deadlock while the UI
  thread joins that worker in the destructor. The promise is in a `shared_ptr` so a late run has somewhere to write.
- **`std::stop_source` for "replace the old job".** A new mix or queue calls `request_stop()` on the current source
  and starts a fresh one (`cancelMixAndTopUp`); jobs carry the token and `cancellableSleep`/HTTP give up. A
  `mixId_` counter also drops results a replaced mix had already posted.
- **Member order decides destruction order.** The executors are declared last so they are destroyed first; the
  destructor also stops them explicitly before `mpv_` and the device hold go.
- **`std::shared_ptr<void>` as a type-erased RAII handle.** `OutputHold` can own any object (a D-Bus device
  reservation, a test counter); dropping the pointer runs that object's destructor.
- **An options struct with defaults.** `PlayerOptions` replaces the old app's named default arguments; tests set only
  the fields they need.
- **Macro clash.** Qt `#define`s `signals`, which breaks `apollo::signals::...`; `player_controller.cpp` includes
  `apollo/taste/signals.hpp` and binds the two functions before any Qt header.
- **`QVariant` type checks.** `v.metaType().id() == QMetaType::Double` tells a real number from mpv's
  "unavailable" (an invalid QVariant), like the old app's `doubleOrNull`.
- **Tests on the main thread.** `waitFor` pumps `QCoreApplication::processEvents` until a condition holds or a
  deadline passes (`tests/player/player_test_support.hpp`); tones come from `ffmpeg` into a `QTemporaryDir`.
- **Locale checked, not set:** `setlocale` is process-wide, so `main()` sets `LC_NUMERIC=C`; `Mpv` throws if not.
- **Commit, then rethrow:** `loadAll`/`insertAt` keep the queue and `entries_` equal length if a `loadfile` throws.
- **Stale events:** `awaitingStart_` and `failedEntry_` drop events of a replaced or failed song (`onEvent`).
- **Follow-up (UI phase):** `reserveOutput` runs on the UI thread (blocking D-Bus call + 300 ms settle).
