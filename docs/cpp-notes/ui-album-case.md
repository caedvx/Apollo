# C++ notes: the Album page as an opened case (app/src/apollo/ui/pages/album_*)

- The booklet spread is plain arithmetic in `updatePolish()`: the left 46 % holds the case (2.12 : 1), the title, the
  facts and the buttons; the right 54 % is a `ScrollView` of tiles. the old UI toolkit's `weight` and padding numbers from
  Pages become `constexpr`s at the top of `album_page.cpp`, each with the the old app value.
- The track grid reuses `virtual_layout::grid` (the old UI toolkit's `GridCells.Adaptive(220)`) without a `VirtualGrid`: an
  album has a few dozen tracks, so every tile simply exists. A heading or the closing facts line first finishes the
  half-full row it follows, then takes a row of its own (the old UI toolkit's `GridItemSpan(maxLineSpan)`).
- `ClampedText` stands in for the old UI toolkit's `maxLines` + `TextOverflow.Ellipsis`: `album_tracks::wrap` breaks the text
  with a `QTextLayout` (one `QTextLine` per `createLine()`, `setLineWidth` decides where it breaks) and the last
  allowed line takes everything left over, cut short by `QFontMetricsF::elidedText`. One `Text` item per line.
- `TrackTile` is a `ContextPressable` like `SongRow`, so the menus, `clicked()` and hover work the same; its marks
  are hooked up by a local `followMarks` that mirrors context_menu.cpp's, because that one takes a `SongRow*`.
- The flight hand-off (Pages `caseBounds` / `hideCase`): every layout reports `case_->sceneBox()` with
  `CaseFlight::setTarget` while the flight is opening this album; `attachPage` gives the flight the page's case and
  `DiscSpin` once the case exists. `followFlight()` runs on `CaseFlight::changed`: hidden while `hidesOnPage()`,
  then `lidTo(1)`, which picks the lid up wherever the landing flight left it. The case is also tagged "case-<id>"
  for tiles elsewhere (ui-shared.md); Home tags nothing, so the shelf's CaseFlight and the shared flight never meet.
- One `DiscSpin` drives the tray disc; it plays only while *this* album's song is playing (Pages `spinning`).
  `showPlaying()` sets it before its "same song as before?" early return, so pause/play still reaches it.
- The lift after a play is one `Tween` from 0 to 1 (MOVE): while 0 < t < 1 the tray shows no disc and a separate
  `cd::Disc` rises from the tray's centre, moving `0.6·d` right and `0.25·d` up, fading out and growing 8 %
  (`QQuickItem::setScale` scales about the item's centre). Now Playing opens at once, as the old app's `onPlayed`.
- Kept from the earlier C++ page though the old app lacks them (owner's call): Shuffle, the artist as a link at the
  start of the facts line, the album's stars, and the lit playing tile. The facts follow the old app: no genre.
