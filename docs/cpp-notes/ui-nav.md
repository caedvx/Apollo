# C++ notes: navigation (top nav, rail, liquid selector)

- **Pure functions next to the item.** `dropSpan` and `dropShape` (`shell/liquid_selector.hpp`) hold all the
  selector maths with no Qt item in sight, so `nav_test.cpp` checks them with plain numbers. The item only feeds
  them spring values and places rectangles.
- **Two springs, swapped roles.** The drop's edges are two `Spring`s (`LiquidSelector::start_`, `end_`). On each
  move the one on the side it travels toward gets `springs::lead`, the other `springs::trail` (`move`), via
  `setSpec` before `to`, so a spring already in flight keeps its velocity. Frosted gives both the same spec, so
  the pill glides whole.
- **`polish()` / `updatePolish()` to coalesce work.** Both springs tick every frame; each tick only calls
  `polish()`, and Qt runs `updatePolish` once before the next frame to lay out the drop.
- **`std::optional<QRectF>` for "maybe none".** A destination that isn't in the nav (Album, Artist) hides the
  drop without losing where it was, so the next pick still moves from there (`setTarget`).
- **Clip windows for a gradient.** `RoundedRect` fills are flat; Liquid's glossy drop is twelve
  `setClip(true)` bands, each showing a full-size drop at its own alpha (fill 1 → 0.78, rim 0.55 → 0 by half
  way). A clip on an unrotated item is a GPU scissor, so it costs nothing.
- **Layout in plain C++.** `TopNav::layout` and `Rail::layout` walk the children with a running `x` / `y`,
  using the the old UI toolkit numbers from `navMetrics`, then size the item itself (`setSize` + `setImplicitSize`).
- **Q_OBJECT on small subclasses.** `NavTab` and `RailButton` add no signals, but `findChildren<NavTab*>` (tests)
  is a `qobject_cast`, which needs each class's own meta-object.
- **An SVG inside the binary.** The Apollo mark is the the old app vector's path in a string literal, rendered once
  with `QSvgRenderer(QByteArray)` (`ApolloMark`); adjacent string literals are joined by the compiler.
- **Flags before `QGuiApplication`.** Qt removes `-style`/`--style` from `argv` for itself, so `demo_nav.cpp`
  reads its own flags from raw `argv` first.
