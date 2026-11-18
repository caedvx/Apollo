# C++ notes: queue and Now Playing (app/src/apollo/ui/player/queue_panel.*, now_playing*.*)

- **Pure rules apart from items, again.** `queue::remaining`, `subtitle`, `firstUpcoming` and `upcomingCount` take
  a `PlayerState` and return plain values, so the test checks the old app's rounding (`(secs + 59) / 60`, never below 0)
  without a window. Integer division in C++ truncates towards zero, as the old app's `Int` division does, so the port
  needs no special case.
- **Index maths in one place.** The list shows songs after the current one; row `i` is queue position
  `firstUpcoming(state) + i`. Each `QueueRow` remembers its queue position, so a click calls `jumpTo` with the right
  number however the row was recycled.
- **Recycled rows and captured pointers.** The delegate factory connects each row's `clicked` once, capturing the
  row pointer; the row's data changes on every bind, the connection never does. Recycling (`VirtualList`) keeps the
  number of rows bounded however long the queue.
- **Copy before you defer.** The context menu's "Instant mix" lambda captures a copy of the `Song`, not the row:
  by the time the menu entry runs, the row may already show another song.
- **`isVisible()` is the effective visibility.** It is false for every child while an ancestor is hidden (the queue
  drawer is hidden until opened), so layout code asks the state ("is there a current song?") instead.
- **Two contexts, one struct.** Now Playing renders its own ambient art into a second `Backdrop` and builds a
  `UiContext` copy whose `chrome`/`ambient` point at it (`std::make_unique<UiContext>(UiContext{…})`), so every
  control it creates (play orb, sliders, menus) bends Now Playing's art, not the library behind.
- **Testing protected members.** `updatePolish()` is protected; the test derives `struct TestPanel : QueuePanel`
  with `using QueuePanel::updatePolish;`, which re-declares it public in the subclass, so a test can lay out at once
  without an event loop.
- **A class without `Q_OBJECT`.** `NowPlayingTab` lives in the .cpp, adds no signals and needs no `qobject_cast`, so
  it skips the macro (and moc); it still inherits `Pressable::clicked`.
- **Interpolating a rectangle.** The tab pill's position and width are `a + (b - a) * t`, driven by one `Tween`
  from 0 to 1; every frame just calls `polish()`.
- **Two layouts, one item.** Card puts the title and controls on a glass card and Up next on a floating glass panel;
  Spread puts them straight on the art and turns the queue into tiles (`QueuePanel::setTiles`, the old app's
  `tiles = !card`). Settings changes the layout live through `setLayout`; nothing is rebuilt, only re-laid out.
- **The art slot is the CD world.** `player::CaseAndDisc` puts a `cd::JewelCase` (turned 14°) over a `cd::Disc` slid
  55 % out to its right; the sizes come from `caseAndDiscLayout`, a pure function the test checks against the old app's
  numbers. The disc owns a `cd::DiscSpin` built with the current `playing`, so a disc shown mid-song is already at speed.
- **Keyed swaps (AnimatedContent by hand).** `caseKey` is the album id (or song id). Same key: the case just takes the
  new song. New key: the old item becomes `leaving_` with its own two `Tween`s (fade over QUICK, slide over MOVE) and
  `deleteLater()`s itself at the end; the new one fades and slides in. `QPointer` makes "already gone" a null check.
- **Fading a group as one.** Qt Quick multiplies opacity into every node, so a half-faded `CaseAndDisc` showed its
  disc through its case. `setFade`/`setOneLayer` draw the pair through an `ItemLayer` (a sibling: a layer can't sit
  inside what it draws) while it fades: the album swap, Now Playing coming or going, the column fading for lyrics.
- **Gaps in a virtual list.** Tiles are 8 px apart: `QueueList` overrides the three `VirtualView` hooks with a stride
  of row height + gap, and no gap after the last row. Each row creates its `Glass` only the first time it's a tile.
