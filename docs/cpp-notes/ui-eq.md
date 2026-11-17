# C++ notes: Equalizer screen (app/src/apollo/ui/eq)

- Pure maths first (`eq_math.cpp`): `freqToX`/`gainToY` and friends are free functions in a namespace, so
  tests check the axes, the the old app rounding (`std::floor(x * 10 + 0.5)` is `roundToInt`) and the clamps
  without building a single item.
- Custom scene-graph geometry (`eq_graph.cpp`, `Curves`): one `QSGGeometryNode` with
  `QSGVertexColorMaterial` and `DrawTriangles`. Qt Quick has no thick lines, so each curve is
  triangulated by hand: per point, the averaged normal of the two segments (a miter, capped), and four
  offsets along it (clear, solid, solid, clear). The clear edge is one device pixel wide, which
  antialiases without multisampling. Vertex colours are premultiplied, as the material expects.
- Nested classes with private access (`EqGraph::Curves`, `EqGraph::Handle`): declared in the header,
  defined in the .cpp; a nested class may read the enclosing class's private members (`curve_`).
- Pixels vs logical pixels: the old UI toolkit `Stroke(2.5f)` is in pixels, so the widths are divided by
  `effectiveDevicePixelRatio()`, like the hairline grid.
- Dragging (`Handle`): `mousePressEvent` accepts the press, so the item gets the moves (an implicit
  grab); positions use `scenePosition()` so moving the handle under the pointer can't feed back.
- Reuse instead of rebuild (`syncFilterRows`, `renderProfiles`): rows are created or deleted only when
  the count changes and rebound by index otherwise, so a `NumberBox` being typed in keeps its focus
  while every keystroke saves through the controller and comes back as `profilesChanged`.
- A throttle with `QTimer` (`dragSave_`): a drag shows every move at once (`preview_`, a
  `std::optional<EqProfile>`) but saves at most every 100 ms, then once more on release.
- `std::exchange(flag, false)` reads and clears in one go (`dragPending_`, `preview_`).
- Overlays (`EqDialog`): a full-window item with `z = 1000`, a scrim and a panel; presses outside the
  panel close it, `ItemIsFocusScope` + `forceActiveFocus` route keys (Escape, Ctrl+V via
  `QKeyEvent::matches(QKeySequence::Paste)`) to it. Template-method style: subclasses fill `content()`.
- D-Bus by hand (`file_portal.cpp`): `QDBusMessage::createMethodCall` + `asyncCall` +
  `QDBusPendingCallWatcher` keep the UI thread free while the portal opens its own window. The answer is a
  `Response` signal on a request object; its path is computed from the bus name and a token and
  subscribed to *before* calling, so a fast answer can't be missed.
- Marshalling a struct (`a(sa(us))` file filters): `operator<<`/`>>` on `QDBusArgument` with
  `beginStructure`, `Q_DECLARE_METATYPE`, then `qDBusRegisterMetaType` for the struct and its `QList`.
- The file is read on a `services::Executor` worker and posted back to `qApp` with a `QPointer` guard.
- `QPointer<EqPage>` in menu and dialog lambdas: they may run after the page is gone (closed tab).
