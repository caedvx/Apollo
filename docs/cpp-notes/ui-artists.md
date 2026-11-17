# C++ notes: Artists and Artist pages (app/src/apollo/ui/pages/artists_page.cpp, artist_page.cpp)

- A page is a `Page` (a `QQuickItem`) built by the registry from `(PageEnv&, QQuickItem*)`; it asks
  `LibraryData` for what it shows and passes `this` as the context, so an answer arriving after the page has
  closed is simply dropped. `LibraryData::changed` (new aliases) makes it ask again.
- Three states without an enum: `loading_` until the first answer, then either the data or `error_`. Loading
  shows nothing; the first answer fades in with a `Tween` on the content's opacity; a failure is a centred
  "Couldn't load this: …" (Pages `Loaded.show`). A failed reload keeps what is already on screen.
- Lent ownership: the Artists page builds its header and hands it to `AppShell::claimHeader`, which reparents
  and may delete it before the page dies (when the next page claims the header). The page keeps a
  `QPointer<ArtistsHeader>`, which turns null when the object is deleted, and checks it before use. Without a
  shell (tests) the same header becomes the grid's scrolling header instead.
- Recycled delegates: the grid rebinds cards as it scrolls, so the click handler reads `card->artist()` at click
  time rather than capturing an artist when the card is made.
- `std::map<QChar, int>::emplace` keeps the first value for a key, which is exactly "where does this letter
  start"; letters with no entry are faint and disabled.
- Gathering async answers in order (`playArtistAlbums`): each album may answer at once from memory or later from
  a worker, in any order. A `std::shared_ptr<Gathering>` holds one slot per album and a countdown; every
  callback captures a copy of the pointer, so the state lives exactly as long as some answer is still due. The
  last one to land concatenates the slots in album order and starts the queue.
- `QStringView` + `mid(4)` drops "The " without copying; `QChar::toUpper()` then a range check files accented
  and numeric names under '#', as the old app's `letter()` does.
- Layout without anchors: `place()` runs on resize and on `chromeChanged` and positions everything with
  arithmetic. The Artist page lets the grid start under the left column's end padding so one symmetric
  `ScrollView` gutter gives the old app's 8 px / 28 px; the column sits above it (`setZ(1)`) and takes no wheel
  events, so scrolling over it still moves the grid.
- The picture shrinks (never below 120 px) so the name and buttons stay above the player bar on short windows.
