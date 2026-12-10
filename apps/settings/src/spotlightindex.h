#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>

class CommandRunner;

// Settings > Spotlight: Baloo file indexing (KDE's search index, what Finder/Dolphin search use) through balooctl6,
// and the Spotlight shortcut from kglobalshortcutsrc [shelf-shell] spotlight (read-only).
// state: "checking" | "running" (indexing on) | "disabled" | "stopped" (on but the indexer isn't running) |
//        "unavailable" (no balooctl6) | "error"
class SpotlightIndex : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
    Q_PROPERTY(QString shortcut READ shortcut CONSTANT)

public:
    explicit SpotlightIndex(QObject *parent = nullptr);
    SpotlightIndex(CommandRunner *runner, QObject *parent);   // tests
    static SpotlightIndex *create(QQmlEngine *, QJSEngine *);

    // balooctl6 status -> {state, files, size, indexerState}
    static QVariantMap parseStatus(const QString &out);

    QString state() const { return m_state; }
    bool busy() const { return m_busy; }
    QString summary() const { return m_summary; }   // "10,661 files indexed · 100.03 MiB"
    QString shortcut() const;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setIndexingEnabled(bool on);

Q_SIGNALS:
    void changed();

private:
    CommandRunner *m_runner;
    QString m_state = QStringLiteral("checking");
    QString m_summary;
    bool m_busy = false;
};
