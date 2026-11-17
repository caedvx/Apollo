// SPDX-License-Identifier: AGPL-3.0-or-later
// Stub: Plan 3 Task G replaces this file.
#include "apollo/ui/debug/debug_driver.hpp"

namespace apollo::ui {

DebugDriver::DebugDriver(QQuickWindow&, const QString&, QObject* parent) : QObject(parent) {}
DebugDriver* DebugDriver::fromEnvironment(QQuickWindow&, QObject*) { return nullptr; }

}  // namespace apollo::ui
