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
- Rows of their own heights (`songs_runs.cpp`, `RunList`): a `VirtualView` subclass keeps a running total of tops,
  so `itemsIn` is two binary searches: `std::ranges::partition_point` over `std::views::iota(0, n)` finds the first
  card reaching below the view's top, `std::lower_bound` on the tops the first starting past its bottom.
- An album card's height is known before it exists (`AlbumRunCard::heightFor`): the taller of the case column
  (case, title and detail, each text wrapped by `album_tracks::wrap` at the column's fixed 184 px, at least one line
  as an empty the old UI toolkit Text) and its tracks. The column never changes width, so resizing never re-measures.
- A recycled card keeps the track rows it made and hides the spares; each row keeps its place in `ordered` in a
  dynamic property, read at click time.
- Classes local to a .cpp without `Q_OBJECT` (`SearchBar`, `SearchStrip` in search_page.cpp): they add no
  signals, so they need no moc; they can still connect to the signals they inherit.
- Search reuses the other pages' tiles (`ArtistCard`, `AlbumCaseTile`, `SongTile`) instead of drawing its own, so
  whatever those learn (hover, transitions) Search gets for free. Each gets an `objectName` for tests and the driver.
- A sideways line (`SearchStrip`, the old app's `LazyRow`): `wheelEvent` takes only sideways motion (a touchpad's
  `pixelDelta().x()`, or Shift turning a notch sideways) and calls `ignore()` on the rest, so a plain wheel goes on
  to the page's `ScrollView`. It clips like the old UI toolkit: only left and right, by reaching 30 px above and below.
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
- The song grid (`placeSongs`) is laid out whole, not virtualised: search3 returns at most 40 songs, as the old app's
  comment says. `virtual_layout::grid` does the column maths.
- Genre chips (`songs_genres.cpp`, `GenreChips`): a clipped item (`setClip(true)`) holding a wider row that is moved
  left by the scroll offset, the C++ form of a `LazyRow`. `std::clamp(offset, 0, max(0, rowWidth - width))` keeps
  it in range, also when the width grows. `wheelEvent` turns the wheel into sideways movement and calls `ignore()`
  when the row fits, so the event goes on to whatever is behind.
- A stale answer guard by capture: `load()` captures the genre it asked for (`[this, genre = genre_]`) and drops
  the answer if another genre was chosen meanwhile, which is what the old app's `remember(genre)` gives for free.
- A recycled row must lay itself out when its data changes (`RunTrack::setSong` calls `layout()`): a reused item
  keeps its size, so `geometryChange` never fires and the title kept the old title's width.
