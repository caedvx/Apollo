# C++ notes: Focus lyrics and the Spread layout (app/src/apollo/ui/lyrics/*, player/now_playing.*)

- **Timing as plain functions.** `lyrics_timing.*` holds LyricsView's rules (`rowsOf`, `focusRow`, `sweep`,
  `seekTarget`, `fadeMask`, `pulse`, `flow`) as functions of `Lyrics` and a time, so `lyrics_view_test.cpp` checks
  "which word, how full" without a window. The items only call them.
- **A per-frame clock, not per-update.** `LyricsView` owns a `PlaybackClock` and a `FrameTicker` (see the player bar
  note): the player reports a few times a second, the clock moves every vsync, and each tick recomputes the focus
  row and the sung word's fill. The ticker runs only while lyrics are shown and something moves.
- **Blocking work on a worker, results by queued call.** `LyricsLoader` posts `LyricsSource::lyrics` and `upgrades`
  to the `LyricsFeed`'s `Executor` with a `std::stop_token`, then hands results back with
  `QMetaObject::invokeMethod(qApp, …, Qt::QueuedConnection)`. A `QPointer` says whether the loader still exists, and
  a generation counter drops answers for a song that is no longer current.
- **Member order is teardown order.** `LyricsFeed` declares its source before its `Executor`; members are destroyed
  in reverse, so the workers stop and join before the source they call goes away. `apollo_main.cpp` resets the feed
  right after the shell for the same reason.
- **Clip nodes for the sweep.** A swept word is drawn twice, bright and at `DIM`, each under a rectangular
  `QSGClipNode`; the cut between them is the word's fill. Per frame only the clip rectangles change
  (`markDirty(DirtyGeometry)`); the `QSGTextNode`s are rebuilt only when the words, font or blur level change.
- **A cheap blur.** Neighbour lines are blurred by drawing the text plus six faint copies on a small ring
  (`QSGTransformNode` + `QSGOpacityNode` each). Offsets and alphas change per frame without re-shaping text; a real
  Gaussian would need rendering each row to a texture.
- **Node pointers kept between frames.** `RowText` stores raw pointers into its own subtree. They are only touched in
  `updatePaintNode` (the UI thread waits), and a null `old` node means the tree was dropped, so everything is rebuilt.
- **Re-flow while animating.** A line growing 20 → 28 px is laid out again every frame at the in-between size, like
  the old UI toolkit; `LyricRow` reports height changes through a `std::function` and the list re-stacks its rows in one polish.
- **Re-aiming glide.** Following the song eases the focus row to a third of the way down with
  `error · (1 - e^(-dt/τ))` each frame, recomputing the error because rows resize while it moves.
- **Fade-through with a timer.** Expanding fades the case and the lyrics out (`FADE_OUT_FAST`), then a single-shot
  `QTimer` swaps the lyrics to wide while unseen and fades them back (`FADE_IN_AFTER` after `FADE_IN_DELAY`).
- **Sibling, not child, glass.** The card's controls and the panel's contents sit beside their `Glass`, not inside
  it, so Spread (no glass) and expanded lyrics (glass gone) hide the glass without hiding what was on it.
- **Visibility changes reach children.** `itemChange(ItemVisibleHasChanged)` fires on Now Playing when the shell hides
  its layer, so the lyrics stop loading and ticking while unseen.
- **The art slot.** `NowPlaying::artSlot()` is an empty item sized to the art area; the cover sits in it until the
  3D case and disc take its place.
