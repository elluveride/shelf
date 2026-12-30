// The font Shelf writes in: Settings > Appearance > Font and Fixed-width font (shell.conf [Appearance] font, fontFixed; empty =
// Apple's, as in design/tokens.json). Everybody reads it here and follows it live: QML through Tokens.qml (uifontqml.h), the Qt
// Widgets apps, and the window titles in KWin. It knows neither Quick nor Widgets, because those don't link both.
// docs/fonts.md has the whole way, other programs included.
#pragma once

#include "shelfkit_export.h"

#include <QFont>
#include <QObject>
#include <QStringList>
#include <QTimer>

class QFileSystemWatcher;

namespace ShelfKit
{

class SHELFKIT_EXPORT UiFont : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString family READ family NOTIFY changed)
    Q_PROPERTY(QString fixed READ fixed NOTIFY changed)

public:
    static UiFont *instance();

    // The chosen family; empty while it is Apple's, and while the chosen one isn't installed
    QString family() const { return m_family; }
    QString fixed() const { return m_fixed; }

    // For QFont::setFamilies(): the chosen one, then `apple`, which has the letters and symbols the chosen one lacks, then `last`
    static QStringList text(const QString &apple, const QString &last = QStringLiteral("Inter"));   // the free ones stand in where Apple's aren't installed
    static QStringList code(const QString &apple, const QString &last = QStringLiteral("JetBrains Mono"));
    // Letter spacing measured for SF Pro means nothing for another font
    static qreal tracking(qreal measured) { return instance()->m_family.isEmpty() ? measured : 0; }

    void reload();

Q_SIGNALS:
    void changed();

private:
    UiFont();
    void follow();
    static QString installed(const QString &name);
    QFileSystemWatcher *m_watch;
    QTimer m_soon;
    QString m_wantFamily, m_wantFixed;
    QString m_family, m_fixed;
};

} // namespace ShelfKit
