// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QString>
#include <QStringList>
#include <QStringView>
#include <optional>
#include <variant>
#include <vector>

namespace apollo::ui::debug {

struct Snap {
    QString name;
};
struct Burst {
    QString name;
    int count = 0;
    int ms = 0;
};
struct Click {
    int x = 0;
    int y = 0;
};
struct Move {
    int x = 0;
    int y = 0;
};
/// dy is in wheel notches, positive = down (towards the user), as AWT's wheelRotation in the the old app driver.
struct Wheel {
    int x = 0;
    int y = 0;
    int dy = 0;
};
struct Key {
    int key = 0;  // Qt::Key
    QString text;
    bool ctrl = false;
    bool shift = false;
};
struct Type {
    QString text;
};
struct Sleep {
    int ms = 0;
};

using Command = std::variant<Snap, Burst, Click, Move, Wheel, Key, Type, Sleep>;

/// Qt key code and the text it types for a key name (case-insensitive): Space, Escape, Enter, Tab, Left, Right,
/// Up, Down, Slash, a letter or a digit. nullopt for anything else.
std::optional<Key> keyFromName(QStringView name);

/// One line of `<dir>/cmd`. nullopt for blank lines, unknown commands and bad arguments.
std::optional<Command> parseCommand(QStringView line);

struct Batch {
    std::vector<Command> commands;
    QStringList errors;  // lines that did not parse, for the log
};
Batch parseBatch(const QString& text);

}  // namespace apollo::ui::debug
