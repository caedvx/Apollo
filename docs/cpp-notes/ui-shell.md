# C++ notes: shell (app/src/apollo/ui/shell, app/tools/apollo_main.cpp)

- Pure logic split from items (`page_stack`, `shortcuts`, `shell_layout`): the navigation stack, the key
  table and every chrome rectangle are plain functions and value types, so `shell_test.cpp` checks them
  without a window. `AppShell` only applies them.
- `enum class` + `switch` without `default` (`Shortcut`, `NavMove`): the compiler warns (an error under
  `-Werror`) when a new value isn't handled.
- Designated initialisers (`ChromeInsets{.start = …}`, `Song{.id = …}` in tests): fields by name, in
  declaration order, the rest default.
- `std::ranges::find` with a projection (`railIndex`: `find(items, kind, &RailItem::kind)`): searches by
  one member without writing a lambda.
- Layers as plain `QQuickItem` containers (`AppShell` ctor): the order children are created is the order
  they draw. `scene_` is what the chrome's glass bends (`Backdrop`), `ambientLayer_` what glass on pages
  bends; the chrome sits outside both so no glass samples itself.
- Layout in `updatePolish()`: animations and size changes only call `polish()`; Qt runs `updatePolish()`
  once before the next frame, so many changes cost one layout pass.
- `std::unique_ptr` for members holding references (`ui_`, the two `Backdrop`s): `UiContext` holds
  references, so it can only be built after the backdrops exist; a pointer lets the constructor body
  create them in order.
- Self-deleting transient items (`PageSlot`): the leaving page fades out and calls `deleteLater()` from
  its own tween callback; deleting directly would free the tween while it is still running.
- Child mouse filtering (`childMouseEventFilter`): sees presses meant for any child first, the way the old UI toolkit's
  `PointerEventPass.Initial` does, so the mouse Back button works over buttons too.
- Focus recovery (`itemChange(ItemSceneChange)`): watches the window's active focus item; when a focused
  control disappears the shell takes focus back, otherwise shortcuts would stop.
- Owning a non-QObject-parented item (`claimHeader`): `setParentItem` only sets the visual parent; the shell
  also calls `setParent` so the header is deleted with the glass that holds it.
- Scroll-edge shades use `VerticalGradient` (ambient/), shared with the ambient cover's fade to the ground.
- Forwarding (`SessionCoverLoader`): screens hold one `CoverLoader&` from the start; the real
  `ServerCoverLoader` is built in `attach()` once a session exists and dropped in `detach()`, its `loaded`
  signal forwarded with signal-to-signal `connect`.
- Destruction order in `main`: locals are destroyed in reverse; the cover loader is declared after
  `AppServices`, and the shell is reset and the loader detached explicitly, so nothing outlives the session it
  points into.
