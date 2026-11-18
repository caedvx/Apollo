# UI controls (`app/src/apollo/ui/controls/`)

Port of `Controls`: ThinSlider, PillButton, IconButton, PlayButton, Hairline, Switch, NumberBox, Segmented, plus TextField and `HoverBackground` (the `hoverBackground` modifier).

## Composition instead of drawing
Each control is a `QQuickItem` (or `Pressable`) that owns child items: `RoundedRect` for fills and outlines, `Text`, `Icon`, `Glass`. Children are created with `this` as parent, so Qt deletes them with the control; the raw pointers kept as members never own anything. Only `Hairline` draws itself, with a `QSGRectangleNode` from `window()->createRectangleNode()` in `updatePaintNode`.

## Layout in `geometryChange`
the old UI toolkit measures and places for us; here each control overrides `geometryChange` and positions its children whenever its size changes. Controls report their natural size with `setImplicitSize`; a parent that never calls `setWidth` gets that size automatically. Trap: `setImplicitSize`/`setSize` call `geometryChange` immediately, so constructors create every child before sizing themselves (doing it the other way round dereferenced null pointers in the first test run).

## Animated values
the old UI toolkit's `animateDpAsState`/`animateColorAsState` become a `Tween` holding one number (thickness, knob x, a 0..1 colour mix) with a lambda that re-applies it: `Tween(start, [this](double v) { ...; }, this)`. Colours are blended by a small `mix(from, to, t)` helper. `Switch` jumps instead of sliding for changes made while the screen is built: a `QTimer::singleShot(0, ...)` flips `live_` once the event loop runs.

## Nested private class
`Segmented` declares `class Segment;` privately in the header and defines `class Segmented::Segment : public Pressable` in the .cpp, so the header stays small and nobody else can use it. It has no `Q_OBJECT` because it adds no signals.

## Private API: `QQuickTextInput`
Qt Quick has no public C++ text-entry item; Qt Quick's `TextInput` is `QQuickTextInput` in `<QtQuick/private/qquicktextinput_p.h>` (linked via `Qt6::QuickPrivate`). `text_fields.cpp` is the only controls file including it; `controls.hpp` only forward-declares the class. It brings cursor, selection, IME, undo and clipboard. Its signals `textEdited` (user edits only) and `accepted` (Enter) map to `edited`/`submitted`.

## `std::optional` for "maybe a number"
`control_math.hpp` holds the pure parts so tests need no window: `sliderValueAt`, `formatNumber`, `parseNumber`. `parseNumber` returns `std::optional<double>`: empty for text that isn't a finite number. `QLocale::c().toDouble` parses with '.' regardless of the user's language.

## Testing items without a window
`QCoreApplication::sendEvent(item, &event)` delivers a `QMouseEvent`/`QHoverEvent` straight to an item's handlers, which is how the tests drag the slider and click the switch, and how the demo shows hovered and pressed states.
- A style switch on an existing control (`TextField::setBare`): hide the box, drop the padding, change the fonts and the implicit height, then redo the layout through the same `polishGeometry()` that `geometryChange` uses, so both paths stay in step. Search uses it for the old app's bare `BasicTextField` in the title font.
