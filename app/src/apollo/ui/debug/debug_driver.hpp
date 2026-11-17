// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QObject>
#include <QString>

class QQuickWindow;

namespace apollo::ui {

/// Development aid, started only when APOLLO_DEBUG_DIR is set: a script writes commands into <dir>/cmd, one per
/// line, and the driver runs them against the real window, then creates <dir>/done. Commands (as the the old app
/// DebugDriver): `snap NAME` (GPU grab to <dir>/NAME.png), `burst NAME COUNT MS`, `click X Y`, `move X Y`,
/// `wheel X Y DY`, `key NAME [ctrl] [shift]`, `type TEXT`, `sleep MS`.
class DebugDriver : public QObject {
    Q_OBJECT
public:
    DebugDriver(QQuickWindow& window, const QString& dir, QObject* parent = nullptr);
    /// Starts a driver when APOLLO_DEBUG_DIR is set; null otherwise.
    static DebugDriver* fromEnvironment(QQuickWindow& window, QObject* parent);
};

}  // namespace apollo::ui
