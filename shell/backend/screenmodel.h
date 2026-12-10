#pragma once

#include <QAbstractListModel>
#include <QStringList>

// One row per screen, by name, with rows inserted/removed individually as screens come and go. Instantiating the
// per-screen surfaces from Qt.application.screens (a plain list) re-created every desktop, menu bar and Dock on
// every display whenever any monitor appeared or vanished; this model only touches the affected screen.
class ScreenModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Roles { ScreenNameRole = Qt::UserRole + 1 };
    explicit ScreenModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    QStringList m_names;
};
