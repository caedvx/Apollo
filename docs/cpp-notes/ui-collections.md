# C++ notes: Playlists, Playlist and Favourites pages (app/src/apollo/ui/pages)

- One class per page, built by the registry with `(PageEnv&, QQuickItem*)`; the page keeps `PageEnv&` as a
  reference member (`env_`), so it can never be null and never be reseated.
- Asking for data with the page as context: `env_.library.playlists(this, done, failed)`. The answer comes back
  on the UI thread; if the page was closed in the meantime LibraryData drops it, so the lambdas may capture
  `this` safely. `LibraryData::changed` is connected to `load()`, so an invalidated cache reloads the page.
- `std::optional<PlaylistWithSongs>` for "not loaded yet": `if (playlist_)` reads as a question, and
  `playlist_->songs` reaches inside. No separate `bool loaded_`.
- `QPointer<CollectionHeader>`: the shell owns the header once it is claimed (`AppShell::claimHeader`) and may
  delete it when another page claims its own; a `QPointer` turns null then instead of dangling.
- `placeHeader` hides the difference between "a shell exists" (header on the shell's glass) and tests or demos
  without one (header at the top of the page); the page only asks `ownHeaderHeight()` for the extra room.
- `struct Trailing { QQuickItem* item; double gapAfter = 0; }` plus brace lists:
  `setTrailing({{tabs_, 12}, {playAll_, 10}, {shuffle_, 0}})` builds the vector in place, and the default
  member initialiser lets `{tabs_}` leave the gap out.
- Delegate rows remember their index with `QObject::setProperty("index", i)`: a dynamic property, set in the
  binder each time the row is reused, read back in the click handler. The same song can sit in a playlist twice,
  so the index (not the id) says where to start playing.
- Shuffle: `std::ranges::shuffle(songs, std::mt19937{std::random_device{}()})`. `random_device` gives a seed,
  `mt19937` the fast random sequence; a copy is shuffled so the page's own order stays.
- `std::accumulate(begin, end, 0, lambda)` sums the song lengths; `value_or(0)` treats a missing length as 0.
- Fade in on first load (Pages `Loaded.show`): `fadeIn(item, tween)` takes `Tween*&`, a reference to the
  page's pointer, so the helper can create the tween once and the page keeps it.
- A playing-song mark without a model: the page remembers the playing id; on `PlayerActions::stateChanged` it
  compares and calls `VirtualView::refresh()`, which rebinds only the rows on screen.
- `qobject_cast` in tests (`qobject_cast<PlaylistPage*>(page)`) checks the registry built the right class through
  Qt's meta-object data, no RTTI needed; `emit card->clicked()` drives a signal directly, as signals are public.
- Ternary chains for three cases (`tab == Songs ? … : tab == Albums ? … : …`) stay readable when each branch
  is one short value; anything longer becomes a `switch` (`FavouritesPage::current`).
- the old app keeps "Auto DJ: buried" in the list on purpose (the Auto DJ design makes it the place to see and undo
  buried songs), so the page shows every playlist the server returns.
- The CD world (the old app `Playlist.asCase()`): `playlistCase` turns a playlist into an `Album` (owner as artist) so a
  `cd::JewelCase` can draw it; cards and the Playlist page show the case facing you, spines hidden. Its height is
  always `width · CASE_H / CASE_W`; on a short window the page's case shrinks at that ratio instead of the text moving.
- `SongTile` (collection_song_tile.cpp) is the old app's SongTile, not the Album page's `TrackTile`: cover, three lines and
  a heart, no stars. Each tile is its own `Glass` (GlassKind::Card); `VirtualGrid` only builds the visible ones.
  `followMarks`/`showMarks` are overloads for tiles, next to context_menu.hpp's for `SongRow`.
- Favourites reuses the Artist page's pieces through their headers: `AlbumCaseTile` (Library AlbumTile) and
  `ArtistCard` (DiscCard), so the flat `FavouriteArtistCard` is gone.
