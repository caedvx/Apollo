# C++ notes: player bar

- **Pure rules apart from items.** `player_text.*` (times, rates, the Bit-perfect badge, volume icon, mute, seek
  maths) and `PlaybackClock` take plain values and return plain values, so `player_bar_test.cpp` checks them without
  a window. The items only call them.
- **`std::optional` as "maybe there".** `audioPathLabel` returns `std::optional<QString>`: no value means no badge.
  `PlayerBar::dragging_` is an optional fraction: set while the seek thumb is held, `reset()` on release, and
  `dragging_.value_or(...)` picks thumb or clock in one expression.
- **A frame clock from `QAbstractAnimation`.** `FrameTicker` returns `duration() == -1` (runs until stopped) and
  turns `updateCurrentTime(ms)` into a per-frame `dt`. Qt drives it from the window's vsync, like `Spring`. It runs
  only while something moves: the clock while playing, the disc until its spin has eased to 0.
- **Matching the old app's rounding.** `roundToLong` is `floor(x + 0.5)`; `std::llround` rounds halves away from zero, so
  -1.5 would give -2 instead of -1. The clock writes the floor form out (`playback_clock.cpp`).
- **Layout by hand in `updatePolish`.** Geometry or state changes call `polish()`; Qt calls `updatePolish()` once
  before the next frame, which places every child like the the old UI toolkit Row it ports (weights 1 : 1 : 1.3, middle capped
  at 560 px, tools packed to the right). Many changes in one frame cost one layout.
- **Painting once, moving many times.** The case and the three disc layers are drawn with `QPainter` into
  premultiplied `QImage`s (at least 2× for crisp edges) only when the cover changes; spinning just sets
  `setRotation` on the label layer, so the GPU turns a texture and the sheen layers above stay put under the light.
- **the old UI toolkit's sweep gradient in Qt.** `QConicalGradient` runs counter-clockwise, the old UI toolkit's `sweepGradient`
  clockwise, both from 3 o'clock, so stops go at `1 - t` (`sweep()` in `bar_art.cpp`).
- **`CompositionMode_Clear` punches holes.** The spindle hole is cleared through each disc layer after painting.
- **Forward declarations keep the contract header light.** `player_bar.hpp` names `IconButton`, `ThinSlider`,
  `player::BarArt`… without including them; children are raw pointers owned by Qt's parent/child tree.
- **Per-song overrides in `std::unordered_map`.** Heart and stars clicked here are kept by song id and shown at once,
  while the parent saves them through `starToggled`/`rated`.
- **Qt signals are public in Qt 6,** so the test can `emit seek->moved(0.5)` on a child slider to drive the wiring.
