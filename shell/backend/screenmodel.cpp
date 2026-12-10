#include "screenmodel.h"

#include <QGuiApplication>
#include <QPointer>
#include <QScreen>
#include <QTimer>

ScreenModel::ScreenModel(QObject *parent)
    : QAbstractListModel(parent)
{
    for (QScreen *s : QGuiApplication::screens())
        m_names << s->name();
    // Deferred: QML's Qt.application.screens learns about the new screen from this same signal, and a delegate created
    // before that resolves its screen to null, falls back to the main display and gets pinned there.
    connect(qGuiApp, &QGuiApplication::screenAdded, this, [this](QScreen *added) {
        QTimer::singleShot(0, this, [this, s = QPointer<QScreen>(added)] {
            if (!s || m_names.contains(s->name()))
                return;   // already gone again (monitor flapping) or known
            beginInsertRows({}, m_names.size(), m_names.size());
            m_names << s->name();
            endInsertRows();
        });
    });
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this](QScreen *s) {
        const int row = m_names.indexOf(s->name());
        if (row < 0)
            return;
        beginRemoveRows({}, row, row);
        m_names.removeAt(row);
        endRemoveRows();
    });
}

int ScreenModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_names.size();
}

QVariant ScreenModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_names.size() || role != ScreenNameRole)
        return {};
    return m_names.at(index.row());
}

QHash<int, QByteArray> ScreenModel::roleNames() const
{
    return {{ScreenNameRole, "screenName"}};
}
