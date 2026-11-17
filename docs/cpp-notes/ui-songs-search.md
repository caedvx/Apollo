# C++ notes: Songs and Search pages (app/src/apollo/ui/pages)

- Sorting positions instead of objects (`songs_order.cpp`, `arrangeSongs`): the lower-cased keys are worked out
  once per song into a `SortKey` vector, then a vector of indexes is sorted. Moving an `int` is cheaper than
  moving a `Song`, and no comparison lower-cases a string again.
- `std::tie(a, b, c) < std::tie(x, y, z)` compares a tuple of references field by field, the C++ spelling of
  the old app's `compareBy { }.thenBy { }`. Newest-year-first swaps the two years between the sides.
- `std::stable_sort` keeps equal elements in their old order, as the old app's `sortedWith` does; plain `std::sort`
  doesn't promise that.
- Grouping in first-seen order: `unordered_map::try_emplace` returns the slot and whether it was new, so one call
  both looks the album up and starts its group.
- One delegate, two looks (`songs_page.cpp`, `LineItem`): `VirtualList` rows are all one type, so the row holds both
  an album heading and a `SongRow` and the binder shows whichever its line is. The item remembers its `line`
  because the list recycles it for other indexes; click handlers read it at click time.
- Classes local to a .cpp without `Q_OBJECT` (`RunHeading`, `ArtistCard`, `SearchBar`): they add no signals, so they
  need no moc; they can still connect to the signals they inherit.
- A dangling pointer caught in the demo: `env.player.state().current()` returns a pointer into a temporary
  `PlayerState` that dies at the end of the statement. Keep the state in a local first, then ask it.
- `QPointer` for things another object may delete: the shell owns a claimed header and deletes it when released,
  so the page holds a `QPointer` that turns null instead of dangling.
- Debounce (`SearchPage`): a single-shot `QTimer` restarted on every edit; only a pause lets it fire. Each search
  takes a serial number and its answer is dropped if a newer search or a clear happened since, which is how a
  cancelled the old app coroutine behaves.
- Key propagation: keys the focused text input doesn't use travel up its parent items. `SearchBar::keyPressEvent`
  takes Escape when there is text to clear and leaves `accepted` false otherwise, so the shell still gets it.
- `std::unique_ptr` to a type declared only in the header (`SearchPage::Cards`): the destructor is defined in the
  .cpp after the full type, which is where `unique_ptr` needs it complete.
- Function template over a tile type (`placeTiles<Tile>`): artist cards, album tiles and song rows share one
  grid-placing loop. It uses `virtual_layout::grid` for the column maths.
