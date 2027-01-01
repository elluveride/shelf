#pragma once
#include <QAbstractListModel>
#include <QQmlEngine>
#include <QVariantMap>

// The Spaces (KWin's virtual desktops), one row each, and which one every display shows: for a wallpaper per Space. Shell and
// System Settings. Nothing is asked of KWin until `watching`.
class Spaces : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool watching READ watching WRITE setWatching NOTIFY watchingChanged)
    Q_PROPERTY(QStringList ids READ ids NOTIFY idsChanged)
    // display -> id. `shown[name] || current`: without shelf-glass there is only the one in use. (Not as a function: the QML compiler
    // leaves out a property that is read only to depend on it, as in "(Spaces.shown, Spaces.on(name))")
    Q_PROPERTY(QVariantMap shown READ shown NOTIFY shownChanged)
    Q_PROPERTY(QVariantMap names READ names NOTIFY namesChanged)   // id -> name
    Q_PROPERTY(QString current READ current NOTIFY shownChanged)

public:
    enum Roles { SpaceIdRole = Qt::UserRole + 1, NameRole };
    explicit Spaces(QObject *parent = nullptr) : QAbstractListModel(parent) {}
    bool watching() const { return m_watching; }
    void setWatching(bool on);
    QStringList ids() const;
    QVariantMap shown() const { return m_shown; }
    QString current() const { return m_current; }
    QVariantMap names() const;

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_list.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{SpaceIdRole, "spaceId"}, {NameRole, "name"}}; }

    struct Space { QString id, name; bool operator==(const Space &) const = default; };
    void setList(const QList<Space> &list);       // only what changed changes, so the other Spaces' pictures stay (tests too)

Q_SIGNALS:
    void watchingChanged();
    void idsChanged();
    void namesChanged();
    void shownChanged();

private Q_SLOTS:
    void refresh();
    void onCurrent(const QString &id);
    void onShown(const QStringList &list);

private:
    QList<Space> m_list;
    QVariantMap m_shown;
    QString m_current;
    bool m_watching = false;
};
