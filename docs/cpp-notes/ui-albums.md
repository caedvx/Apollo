# C++ notes: Home and Album pages (app/src/apollo/ui/pages)

- Pages are plain `Page` subclasses built by the registry (`page_registry.cpp`, one `case` each). They take
  `PageEnv&` and reach the player, the library and navigation only through it, so tests hand them fakes.
- Pure helpers kept apart from items (`album_tracks.cpp`, `home_sort.cpp`): disc headings, totals, the facts line
  and the sort orders are free functions over `std::vector`, tested without a window.
- A small tagged struct (`album_tracks::Line`, an `enum class Kind` plus one `int`) describes the track list;
  the page walks it once to build `SongRow`s and "Disc N" headings in order. `operator== = default` lets the
  tests compare whole vectors.
- `switch` over an `enum class` without `default` (`home_sort::label`): adding a sort makes the compiler warn
  about every switch that forgot it, and `-Werror` turns that into a build failure.
- `std::ranges::stable_sort` with a lambda comparator (Artist A–Z): equal artists keep their year order.
- `std::shuffle` with `std::mt19937{std::random_device{}()}` for Shuffle: a fresh seed, a copy of the songs.
- Layout in `updatePolish()`: `polish()` asks Qt to call it once before the next frame, however many changes came
  in (chrome, size, data). Tests have no window, so each page also has `relayout()` that calls it at once.
- Reused grid tiles: the factory connects a tile's signals once, and each handler asks the tile which album it
  shows *when clicked* (`tile->album()`), because the binder gives the same tile other albums as you scroll.
- Ignoring stale answers: every Home load bumps `loadToken_`; the callback captures its token and drops the
  answer if a newer sort has been asked for since.
- State that outlives a page (Home's sort and scroll): pages are rebuilt on every visit, so `HomeMemory` is a
  `QObject` child of the `LibraryData` found by `objectName`. It lives exactly as long as the session's library.
  `dynamic_cast` finds it because it has no `Q_OBJECT` of its own (so `qobject_cast` can't).
- Scroll restore by album, not by pixels: Home remembers the album at the top-left and how far into its row the
  view was, then finds that album's row in the new grid, so a different window width still lands on it.
- Following the player cheaply: `stateChanged` fires on every position tick, so the Album page keeps the playing
  song's id and only repaints rows when it changes.
- Gotcha found in a GPU capture: a page being destroyed has already been taken out of the scene, so its items
  report themselves invisible (the grid's header measured 0 px). Home therefore notes its place on every
  `scrolled` signal instead of in its destructor.
