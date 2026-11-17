# Login screen (ui/login)

Port of `login/LoginScreen`: title, subtitle, Server / Username / Password fields, an error line and the
Sign in button in a 360 px column with 12 px gaps, centred on black. Code: `app/src/apollo/ui/login/`.

## Filling the parent without Qt Quick markup anchors
Anchors are private API in C++, so `LoginScreen` connects to its parent's `widthChanged`/`heightChanged` and copies
the size (`followParent()`, redone in `itemChange(ItemParentHasChanged)`). `QMetaObject::Connection` handles are
kept so the old parent's connections can be dropped.

## Layout from implicit sizes
Every row reports its own height (`implicitHeight`); `layout()` sums them, centres the column and places each row.
It reruns on resize and whenever a row's `implicitHeightChanged` fires, so the screen follows the controls'
real sizes. A hidden error line is left out of the column, like the old UI toolkit's `if (error != null)`.

## State lives in the screen
Like the the old app `remember { mutableStateOf(...) }`, the screen keeps the three strings, updated from each
field's `edited` signal. `submit()` is the single guard (not busy, password not empty) used by the button's
`clicked`, and by every field's `submitted` (Enter). Server and user are `trimmed()`; the password is sent as typed.

## Disabled look
Material's disabled button colours: content at 12 % for the fill, 38 % for the label
(`PillButton::setColors`), plus `Pressable::setEnabled(false)` so it takes no hover or clicks.

## Keys
Enter comes from `TextField::submitted`. Tab and Shift+Tab are not taken by the text input, so they bubble up the
item tree to `LoginScreen::keyPressEvent`, which finds the focused field with `isAncestorOf(activeFocusItem())`
and moves on, wrapping round. When the screen enters a window it focuses the first empty field.

## Tests without touching private members
`login_test.cpp` finds the fields and button by object name (`findChild`, like the old app's `testTag`) and emits their
signals directly; Qt signals are public member functions, so `emit field->edited("pw")` is legal from outside.
The `submitted` signal is recorded with a lambda connection (Qt Test is not linked).
