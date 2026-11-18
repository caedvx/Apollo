# C++ notes: shared elements (app/src/apollo/ui/shell/shared_elements.*)

Port of Shared `Modifier.shared` inside AppShell's `SharedTransitionLayout`: an artist's disc flies into their
page ("disc-<id>"), an album tile's case into the album page ("case-<id>"), the player bar's case and disc into Now
Playing ("np-case", "np-disc"), and back.

- Tags as dynamic properties: `shared::tag(item, key)` is `QObject::setProperty("apolloSharedKey", key)`. No
  registry to keep in sync and nothing to unregister: a recycled grid card re-tags itself on every bind, a deleted
  item takes its tag with it. `shared::find(root)` walks `childItems()` depth-first, skipping hidden subtrees, so the
  shell only says *which screens* are changing (`carry(from, to)`), never which items.
- The card classes tag themselves (`ArtistCard::setArtist`, `AlbumCaseTile::setAlbum`), so every page that shows
  them (Artists, Favourites, Search) gets the flight without code of its own.
- Waiting for the twin: the arriving page may lay out a frame later or load its data first. The leaving elements
  wait (with the box they had) for as long as the screen fade lasts (`FADE_IN_DELAY + FADE_IN_AFTER`, through
  `motion::ms` so APOLLO_SLOWMO stretches it); an element with no size yet isn't a place to land.
- One frame hook: `QQuickWindow::afterAnimating` runs on the GUI thread after animations and layout, before the
  frame is drawn, so the flying box is read from the boxes that frame shows. Each `Spring` tick also steps, which is
  what drives the tests (no window there). A re-entrancy guard (`QScopedValueRollback`) covers a spring that reports
  its first value from inside `start()`.
- Virtual calls in constructors: `QQuickItem(parent)` sets the window while the base class is being built, when
  `itemChange` still dispatches to `QQuickItem`'s version. The overlay follows `windowChanged` and also looks at
  `window()` once at the end of its own constructor (the real app builds the shell inside a shown window).
- Drawing what arrives (the old UI toolkit's `sharedElement` shows only the target): `ItemLayer` (glass/backdrop) renders the
  arriving item's subtree into a texture, live, and the overlay draws it at the moving box; `hideSource` keeps the
  original hidden but laid out. A second, undrawn `ItemLayer` only hides the leaving item. Neither touches the
  items' own `opacity`, which their pages animate for other reasons.
- Remeasure by scaling: the old UI toolkit lays the target out again at each animated size. Cases and discs keep their shape
  inside any box, so `ItemLayer::place` scales the picture to fit inside the box, centred (the open case's wide box
  in a tile's box shows a small shut case in its right half, as the old app's would). The texture is rendered at the
  largest size of the flight (`setLargest`), so the GPU-drawn case and disc stay sharp when a small one is drawn big;
  `setBleed` (30 %) leaves room for a lid standing up toward the camera mid-swing.
- The player bar's art is now a real `cd::JewelCase` + `cd::Disc` (Player uses the same composables), not
  painted images, so it scales up sharply as it flies into Now Playing.
- Turning round: the spring runs from end `a` (0) to end `b` (1). Going back mid-flight swaps which end is the
  arriving one and sends the same spring the other way, so it keeps its speed. The arriving end is followed every
  frame (the bar slides back in as Now Playing closes); the leaving end stays where it was left.
- `std::erase_if` (C++20) for both lists; a flight is deleted while its spring is inside `stop()`, so `~Flight`
  disconnects it and calls `deleteLater()`.
- Rail switches cancel (`AppShell::root`), and reduce motion flies nothing: screens just crossfade.
