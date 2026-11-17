// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QIcon>
#include <QString>

namespace apollo::ui {

/// The desktop entry the app belongs to (packaging's apollo.desktop). On Wayland the compositor and the bar find
/// the window's icon and name through it, since a Wayland window can't carry its own icon.
inline const QString DESKTOP_FILE = QStringLiteral("apollo");

/// The Apollo mark (app/icons/apollo.svg, the old app's packaging icon) rendered at the usual icon sizes.
QIcon appIcon();

/// Gives every window the app icon and ties the app to its desktop entry. Closing the last window quits, as in the
/// the old app app (onCloseRequest = exitApplication): there is no tray to keep it alive.
void applyAppIdentity();

}  // namespace apollo::ui
