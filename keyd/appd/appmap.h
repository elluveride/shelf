#pragma once
#include <QString>
#include <QStringList>

// Per-app Cmd-key overrides for keyd (IDEA.md 5.10): keyd/apps.conf in keyd-application-mapper's format.
//   [glob|glob]            sections name app ids; both sides are compared lower case with every other character
//   layer.key = binding    turned into "-" ("org.kde.konsole" -> "org-kde-konsole"), as keyd's own mapper does
// Every section that matches applies, in file order.
class AppMap
{
public:
    static AppMap parse(const QString &text);
    QStringList bindingsFor(const QString &appId) const;   // "cmd.c = M-c", ready for `keyd bind reset ...`
    QStringList allBindings() const;
    static QString normalised(const QString &id, bool glob = false);

private:
    struct Section {
        QStringList globs;
        QStringList bindings;
    };
    QList<Section> m_sections;
};
