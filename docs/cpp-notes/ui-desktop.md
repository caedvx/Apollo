# C++ notes: desktop integration (app/src/apollo/ui/desktop)

Only the window level, and nothing more: there is no tray icon and no mini player, and closing the window quits.
The window opens at 1280×820 every time; no size or position is saved.

- `applyAppIdentity()`: `QGuiApplication::setWindowIcon` with `appIcon()`, `setDesktopFileName("apollo")` and
  `setQuitOnLastWindowClosed(true)`. Static `QGuiApplication` setters affect every window made afterwards.
- Why the desktop file name matters: a Wayland window can't carry its own icon. Qt sends the desktop file name as
  the window's app id, and Hyprland and Waybar look up `apollo.desktop` (`Icon=apollo`) through it. On X11 the
  window icon is used directly.
- `appIcon()` renders the SVG with `QSvgRenderer` + `QPainter` into one `QImage` per size (16…512) and adds each to
  a `QIcon`, so each size is drawn crisply instead of scaled from one bitmap. `QIcon` is in Qt GUI, so no Widgets
  are needed. The SVG is `app/icons/apollo.svg`, picked up by the icons resource glob.
- `fillsScreen(states, window, screen)`: a pure function. Maximized or fullscreen fills; otherwise
  the window must be ≥ 90 % of the screen's width and ≥ 85 % of its height, because Hyprland tiles windows without
  telling the app it is "maximized". Uses `Qt::WindowStates` flags tested with `&`.
- `sidePanelWidth(filled, width)`: 420 when floating, else `std::clamp(width * 0.3, 520, 600)`.
- `WindowFill`: a `QObject` that recomputes on `windowStateChanged`, `widthChanged`, `heightChanged` and
  `screenChanged`, and emits `filledChanged` only on a real change. It stores the screen's `geometryChanged`
  connection as a `QMetaObject::Connection` so it can `disconnect` it when the window moves to another screen.
  `QPointer<QWindow>` becomes null if the window dies first.
- `JankLog` (APOLLO_JANK): `QQuickWindow::afterAnimating` fires on the UI thread once per frame. Calling
  `update()` each time keeps frames coming without pause, so a gap over 40 ms
  means the app was busy, not idle. The clock is a `std::shared_ptr<QElapsedTimer>` captured by the lambda.
  `frame(ms)` is public so the threshold is tested without a window.
- Parented to the window (`QObject(&window)`): `fromEnvironment` uses `new` with no owner variable, and the window
  deletes it.
