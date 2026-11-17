# C++ notes: playlist editing, ratings, dialogs (app/src/apollo/ui/library, pages/playlist*)

- One write queue: `LibraryData::write(failure, job, then)` posts every server write to a one-thread `Executor`, so
  writes land in the order made (index-based playlist removals hit the right rows, as the old app's `Channel` does). The
  job runs on that thread; the answer is posted back to `QCoreApplication::instance()` and dropped if the
  `QPointer<LibraryData>` has gone null. Failures become `notice("Couldn't add to Road trip: reason")`.
- Optimistic edits: the page changes its own copy first (`std::vector::erase` / `insert` for remove and move), then
  queues the write; when the write is done `invalidate("playlist")` drops every cached playlist and `changed()` makes
  open pages reload from the server, which by then agrees.
- What was set this session wins: `starred_` and `ratings_` are `unordered_map`s consulted before the value a list
  was loaded with (`isStarred(id, loaded)`, `ratingOf(id, loaded)`), so a recycled row never flips back.
  `marksChanged(id)` tells every row, the album header and the player bar showing that id to read again; each row
  connects with itself as the context object, so the connection dies with the row.
- Mirroring to MusicBrainz/ListenBrainz: `setExternalSync` takes a function returning a `shared_ptr<BrainzSync>`;
  it is asked at write time (the settings can swap the sync) and the job keeps the `shared_ptr` alive while it runs.
- A generic lambda as a `std::function` argument: `[id](auto use) { use({id}); }` converts to
  `std::function<void(std::function<void(std::vector<std::string>)>)>`; the braced `{id}` builds the vector.
- `Dialog` is a window-wide item like `ContextMenu`: it eats every click and key so nothing behind reacts, closes on
  a click outside its panel or Escape, fades out and `deleteLater()`s itself. Content goes in `body()`; buttons are
  laid out right-aligned in the order added (Material's dismiss-then-confirm).
- A callback that may outlive its page captures `QPointer<PlaylistPage>` and checks it (rename from a dialog the
  page didn't own); `deletePlaylist(playlist, context, then)` skips `then` if `context` has gone.
- Default member arguments keep old callers compiling: `menus::forSong(env, song, anchor = nullptr)` opens the dialog
  over the shell when no anchor is given.
- Virtual hooks with an empty default (`CoverLoader::describe`, `Page::focusPrimary`): only the classes that care
  override them, and callers never need a cast. Unnamed parameters (`const QString& /*album*/`) avoid
  unused-parameter warnings under `-Werror`.
- Hi-res covers are looked up only for covers drawn at 500 device px or more (Cover), so a grid of small tiles
  doesn't send hundreds of lookups; `ServerCoverLoader` also remembers what it was told in a `QSet`.
- Password dots: `QQuickTextInput::setPasswordCharacter(QChar(0x2022))`, the old UI toolkit's bullet; Qt's default is U+25CF.
- the old app deletes a playlist at once; here Delete asks first in a dialog ("Delete Road trip?"), the one deliberate
  difference. Playlist and favourite rows keep a heart but no stars, as the old app's song tiles.
