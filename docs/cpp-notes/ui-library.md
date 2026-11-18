# C++ notes: library building blocks (app/src/apollo/ui/scene, app/src/apollo/ui/library)

- Virtual lists (`VirtualView` in `scene/virtual_view.cpp`): only the rows on screen exist. `relayout()` works out
  the visible index range with plain arithmetic (`virtual_layout::rows`, `grid`, tested without items), keeps the
  delegates still in range, parks the others in a `spare_` vector and reuses them for new indexes. A list of
  20000 songs never holds more than about 26 rows.
- Template Method: `VirtualView` does the recycling and asks its subclass three questions through pure virtual
  functions (`itemsHeight`, `itemsIn`, `itemRect`); `VirtualList` and `VirtualGrid` each answer in a few lines.
- `std::function` as a delegate factory and binder: the view never needs to know the row's type; the page's
  lambdas `static_cast` the `QQuickItem*` back to its `SongRow` or `AlbumTile`.
- `std::exchange(flag, false)`: reads a flag and clears it in one step (`rebindAll_`).
- Smooth wheel (`ScrollView`): every notch moves a `Spring`'s target; the spring keeps its velocity when
  retargeted, so quick notches add up into one glide (Scrolling). The content moves by whole pixels.
- `friend class ScrollBar`: the scrollbar lives in the .cpp only, but may call the view's private `setOffset`.
- Type erasure with `std::any` (`LibraryData`): one cache and one waiting list hold every kind of result;
  `request<T>` is a member template that puts a `T` in and `std::any_cast<const T&>` takes it out again
  without copying. The template is defined in the header because every caller instantiates it.
- Thread hand-off without dangling: a worker job captures a `QPointer<LibraryData>` (a weak pointer that
  becomes null when the object is deleted) and posts the answer to `QCoreApplication::instance()`, which outlives
  everything; the check `if (self)` runs back on the UI thread. Each waiter keeps a `QPointer` to its page too,
  so a page closed mid-load is simply skipped.
- Lambda init-captures (`[&api = api_, delay = retryDelay_, names = aliases_.names()]`): the job takes copies of
  what it needs instead of `this`, so nothing it reads can change under it on the worker.
- A generic retry helper (`retrying(delay, load)`): a function template taking any callable, returning what it
  returns (`auto`), rethrowing on the last try.
- Custom shader material (`scene/rounded_image.cpp`, `shaders/cover.frag`): the rounded-box distance of
  `rounded.frag` plus a texture sampled from a cropped rectangle; `updateSampledImage` hands Qt the texture.
  The node owns its `QSGTexture` through `std::unique_ptr` and swaps the material for the plain fill without art.
- Overlay popups (`ContextMenu`): an item covering the window catches the click outside the panel, takes
  keyboard focus for Escape, fades out and `deleteLater()`s itself.
- `PageEnv` is an aggregate of references built once in `apollo_main.cpp` with designated initialisers; the
  registry's factory captures it by reference, so a page constructor takes just `(PageEnv&, QQuickItem*)`.
- One loader for two sources (`LibraryData::genreSongs`): `songs()` is `genreSongs("")`, and the job picks
  `searchSongs` or `getSongsByGenre` per page. The cache key carries the genre (`"songs:Rock"`), so
  `invalidate("songs")` drops them all. `songsProgress(loaded, genre)` gained its argument at the end: Qt lets a
  slot take fewer arguments than the signal sends, so older `(int)` lambdas still connect.
