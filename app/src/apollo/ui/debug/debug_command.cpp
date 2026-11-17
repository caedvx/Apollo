// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/debug/debug_command.hpp"

#include <QRegularExpression>
#include <QStringList>

namespace apollo::ui::debug {

namespace {

std::optional<int> toInt(const QString& s) {
    bool ok = false;
    const int v = s.toInt(&ok);
    return ok ? std::optional(v) : std::nullopt;
}

std::optional<int> toCount(const QString& s) {
    auto v = toInt(s);
    return v && *v >= 0 ? v : std::nullopt;
}

}  // namespace

std::optional<Key> keyFromName(QStringView name) {
    const QString n = name.toString().toLower();
    struct Named {
        const char* name;
        int key;
        const char* text;
    };
    static constexpr Named named[] = {
        {"space", Qt::Key_Space, " "},  {"escape", Qt::Key_Escape, "\x1b"}, {"enter", Qt::Key_Return, "\r"},
        {"tab", Qt::Key_Tab, "\t"},     {"left", Qt::Key_Left, ""},         {"right", Qt::Key_Right, ""},
        {"up", Qt::Key_Up, ""},         {"down", Qt::Key_Down, ""},         {"slash", Qt::Key_Slash, "/"},
    };
    for (const Named& k : named) {
        if (n == QLatin1StringView(k.name)) return Key{k.key, QString::fromLatin1(k.text)};
    }
    if (n.size() == 1) {
        const char16_t c = n[0].unicode();
        // Qt's key codes for A-Z and 0-9 are their upper-case ASCII values.
        if (c >= u'a' && c <= u'z') return Key{c - u'a' + Qt::Key_A, n};
        if (c >= u'0' && c <= u'9') return Key{c - u'0' + Qt::Key_0, n};
    }
    return std::nullopt;
}

std::optional<Command> parseCommand(QStringView line) {
    static const QRegularExpression space(QStringLiteral("\\s+"));
    const QString trimmed = line.trimmed().toString();
    const QStringList a = trimmed.split(space, Qt::SkipEmptyParts);
    if (a.isEmpty()) return std::nullopt;
    const QString& verb = a[0];

    if (verb == u"snap" && a.size() == 2) return Snap{a[1]};
    if (verb == u"burst" && a.size() == 4) {
        auto count = toCount(a[2]);
        auto ms = toCount(a[3]);
        if (count && ms) return Burst{a[1], *count, *ms};
    }
    if ((verb == u"click" || verb == u"move") && a.size() == 3) {
        auto x = toInt(a[1]);
        auto y = toInt(a[2]);
        if (x && y) return verb == u"click" ? Command(Click{*x, *y}) : Command(Move{*x, *y});
    }
    if (verb == u"wheel" && a.size() == 4) {
        auto x = toInt(a[1]);
        auto y = toInt(a[2]);
        auto dy = toInt(a[3]);
        if (x && y && dy) return Wheel{*x, *y, *dy};
    }
    if (verb == u"key" && a.size() >= 2 && a.size() <= 4) {
        auto key = keyFromName(a[1]);
        if (!key) return std::nullopt;
        for (qsizetype i = 2; i < a.size(); ++i) {
            if (a[i] == u"ctrl") key->ctrl = true;
            else if (a[i] == u"shift") key->shift = true;
            else return std::nullopt;
        }
        if (key->shift) key->text = key->text.toUpper();
        if (key->ctrl) key->text.clear();
        return *key;
    }
    // Everything after "type " is typed as is, inner spaces included.
    if (verb == u"type" && a.size() >= 2) return Type{trimmed.sliced(4).trimmed()};
    if (verb == u"sleep" && a.size() == 2) {
        if (auto ms = toCount(a[1])) return Sleep{*ms};
    }
    return std::nullopt;
}

Batch parseBatch(const QString& text) {
    Batch batch;
    for (const QString& line : text.split(u'\n')) {
        if (line.trimmed().isEmpty()) continue;
        if (auto c = parseCommand(line)) batch.commands.push_back(std::move(*c));
        else batch.errors.push_back(line.trimmed());
    }
    return batch;
}

}  // namespace apollo::ui::debug
