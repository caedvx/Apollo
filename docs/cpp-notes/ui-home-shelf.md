# C++ notes: the Home shelf (app/src/apollo/ui/pages/home_shelf.cpp)

- One number drives the shelf: `position`, in albums (fractional while gliding). A `Spring` moves it to `target`;
  each frame rebuilds the 17 `StageCase`s around it (`drawOrder`) and hands them to the `cd::CaseStage`. Steps,
  clicks and keys only change `target`, so a new step mid-glide keeps the speed (critically damped spring).
- the old app's `roundToInt` rounds halves up even below zero (`-1.5 → -1`); `std::lround` rounds them away from zero.
  `roundHalfUp` is `std::floor(v + 0.5)`, so steps and the facing case match the the old app shelf exactly.
- `std::ranges::stable_sort` for the drawing order: cases at the same distance keep their list order, as the old app's
  `sortedByDescending` does, so nothing flickers when two cases swap depth.
- Click or drag from one press: the press is a click until it moves sideways past the touch slop (18 px), then
  `setKeepMouseGrab(true)` keeps the drag ours. `mouseUngrabEvent` is the cancel path (the shelf settles).
- Fling speed by least squares: a line fitted through the last 100 ms of `(time, x)` samples; its slope is the
  speed. A pointer that stood still for 40 ms before release has no speed. The fling lands 0.16 s of it further.
- Wheel units: the old UI toolkit counts notches towards the user as positive; Qt's `angleDelta` is the other way and 120
  per notch, so `delta = -angleDelta / 120`. Whole notches step; touchpad fractions follow the fingers and a
  single-shot `QTimer` (120 ms) settles on the nearest case once they stop.
- Edge fades without an offscreen layer (the old app draws the stage into a layer and multiplies it by a gradient):
  every paint node of a shelf case knows its face→item homography, so `cd_case.frag` turns its own point back
  into item x (x row · (p,1) / w row · (p,1)) and multiplies by `edgeFade`. A uniform `stageFade.y == 0` turns
  it off for lone cases. The spine print is a text node the shader never sees; a `QSGOpacityNode` fades it by the
  spine's middle, which is narrow enough to look the same.
- Uniform block layout (std140): a `vec2` aligns to 8 bytes, so `stageFade` fits the padding that was already
  at offset 88 before `params`; the new `fadeX` row goes at the end (176). Both shader stages declare the block.
- Place kept across pages: `HomeMemory` (a `QObject` child of the session's `LibraryData`) holds the sort and the
  facing album's id and index; a new page resumes there (`home_sort::resumeIndex`), a reload keeps its spot.
- One place makes a shelf case from its album (`HomeShelf::stageCase`): cover, spine print, pose, and whether
  the case is hidden because it is flying home (`CaseFlight::hidesOnShelf`, re-checked on `changed`).
