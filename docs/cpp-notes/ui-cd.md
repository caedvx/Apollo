# C++ notes: the CD world (app/src/apollo/ui/cd)

- A pinhole camera in plain maths (`case_geometry.cpp`): model points in millimetres are turned about the vertical
  axis, pushed back by `tz`, then divided by depth (`focal / (focal + z)`). No items or nodes, so every number is
  tested without a window.
- A planar face seen in perspective is a *homography*: a 3×3 matrix that maps x, y and a third coordinate `w`,
  dividing by `w` at the end. `rectToQuad` builds it from the four projected corners; `QTransform` holds a full 3×3
  (`m13`, `m23` are the `w` row), and `QMatrix4x4(QTransform)` carries it into a `QSGTransformNode`.
- So each face is drawn flat, in its own w×h space, and the GPU puts it in perspective: the renderer passes the
  per-vertex `w` on, and the rasteriser interpolates the face coordinate perspective-correctly. The test checks the
  rectangle's middle lands on the projected 3D middle, not on the average of the corners.
- Procedural faces (`shaders/cd_case.frag`): one shader, a `kind` uniform picks the part. Layers are stacked with
  premultiplied "over" (`src + dst·(1 − src.a)`), the same as drawing them one after another on a canvas.
- Anti-aliasing without MSAA: `fwidth(p)` says how big one screen pixel is in face units (per axis, so a squeezed
  spine is handled); each rectangle's coverage is the share of that pixel's footprint inside it (a box filter).
  The quads reach 2 px past their face so the outer edge can fade too.
- Derivatives (`fwidth`, implicit texture LOD) are only defined in uniform control flow: `px` is computed once at
  the top of `main()`, and every branch is on a uniform.
- Gradients are interpolated unpremultiplied, as Skia does, so "transparent" (transparent *black*) to white goes
  through grey: `stop()` mixes straight colours and `paint()` premultiplies afterwards. No arrays in the shader:
  on OpenGL, Qt may pick the GLSL 1.20 variant `qsb` generates, which has no constant arrays and no `round()`.
- Text in perspective: a `QSGTextNode` under the face's transform node, itself under a rotation (`QMatrix4x4::rotate`
  about z) for the spine; distance-field glyphs scale with the matrix.
- Node ownership by hand: face nodes are kept between frames and re-linked only when the visible set changes. Nodes
  that are re-linked have `OwnedByParent` cleared and live in `std::unique_ptr`s, so unlinking never deletes them
  and the owner's destructor does. Textures are declared before the nodes so they are destroyed after them.
- Painter's order instead of a depth buffer: back faces are culled (normal · view direction), the open case draws
  its tray before its lid, and a shelf draws farthest case first (`CaseStage`), after all reflections and shadows.
- `Spring` signals that it settled by stopping: `QAbstractAnimation::stateChanged` fires on `stop()`, while
  `finished()` does not. `CaseFlight` waits for both its progress spring and its lid before landing.
- `DiscSpin` keeps its own frame clock (a `QAbstractAnimation` with `duration() == -1`): an endless rotation has
  no target to tween to; only its speed eases, through a `Tween`. The angle wraps with `std::fmod` at 100 turns.
- Overlay hand-off (`CaseFlight`): the page's case is held by `QPointer`, so a page closed mid-flight is simply null.
