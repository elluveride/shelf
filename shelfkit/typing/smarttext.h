#pragma once
// Smart quotes, smart dashes and capitals: what to put in place of what was just typed. Pure functions on one paragraph.
#include <QList>
#include <QString>

#include <optional>

namespace SmartText {
struct Change {
    qsizetype from, length;
    QString with;
};
// `text` up to the caret; its last character is the one just typed
std::optional<Change> punctuation(QStringView text);
// The word that ends at the end of `text` (what came after it has just been typed)
std::optional<Change> capital(QStringView text);
// The word at the end of `text` is somebody's own abbreviation (System Settings > Keyboard > Text Replacements)
std::optional<Change> replacement(QStringView text, const QList<std::pair<QString, QString>> &list);
}
