# C++ notes: debug driver (app/src/apollo/ui/debug)

- `std::variant` for commands (debug_command.hpp, `Command`): one plain struct per command, no base class or
  virtuals. `std::visit` with an `Overloaded` lambda set (debug_driver.cpp, `startBatch`) handles each kind;
  forgetting one is a compile error, not a silent fall-through.
- Parsing kept apart from Qt windows (debug_command.cpp): `parseCommand` returns `std::optional<Command>`, so a
  bad line is just `nullopt` and the tests check parsing without a window.
- Small state machine instead of sleeping (debug_driver.cpp, `steps_`, `runNext`): each command becomes one or
  more `std::function<int()>` steps in a `std::deque`; a step returns how long to wait, and
  `QTimer::singleShot` runs the next one. `sleep`, the 40 ms between press and release and burst spacing never
  block the event loop, so animations keep running while a batch waits.
- Polling with a `QTimer` (50 ms, as the old app): read `<dir>/cmd`, delete it, run the batch, write `<dir>/done`.
  A stale `done` is removed when a batch starts, so a script can simply wait for it. Write `cmd.tmp` and
  rename it to `cmd` so the driver never reads half a file.
- Synthetic input with public API only: `QMouseEvent`/`QWheelEvent`/`QKeyEvent` handed to the `QQuickWindow`
  with `QCoreApplication::sendEvent`; the window's delivery agent routes them to items (hover comes from a
  button-less `MouseMove`). Wheel `DY` counts notches towards the user as positive, like AWT; Qt's
  `angleDelta` is the other way round, so it is `-DY * 120`.
- Headless gotchas (found in GPU captures, now covered by tests):
  - The capture window is never the focus window, so it has no `activeFocusItem()` and drops keys. The driver
    then follows `scopedFocusItem()` from the content item and sends the key to that item and up its parents
    until one accepts it, which is what the window does when focused.
  - `grabWindow()` re-checks hover against the real cursor (far outside the window) and clears it. After every
    grab the driver re-sends its own pointer position.
- `QQuickWindow::grabWindow()` renders and reads back a real frame (GPU on Wayland, software offscreen).
  `burst` keeps raw `QImage`s and encodes PNGs at the end so encoding doesn't stretch the frame spacing.
- Not covered: `QShortcut` and other application-level shortcuts are matched before events reach a window,
  so sent key events don't trigger them; handle shortcuts in `keyPressEvent` if the driver must reach them.
