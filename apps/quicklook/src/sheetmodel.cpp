#include "sheetmodel.h"

#include <QJsonArray>

#include <algorithm>

SheetModel::SheetModel(const QJsonObject &sheet, QObject *parent) : QAbstractTableModel(parent)
{
    const QJsonArray rows = sheet.value(u"rows").toArray(), numbers = sheet.value(u"numbers").toArray();
    const int used = sheet.value(u"columns").toInt();
    m_widest.resize(used);
    for (int r = 0; r < rows.size(); ++r) {
        QStringList line;
        for (const QJsonValue &v : rows.at(r).toArray()) line.append(v.toString().simplified());
        QList<bool> right(line.size());
        for (const QJsonValue &c : numbers.at(r).toArray())
            if (c.toInt(-1) >= 0 && c.toInt() < right.size()) right[c.toInt()] = true;
        for (int c = 0; c < std::min<int>(line.size(), used); ++c) m_widest[c] = std::max<int>(m_widest.at(c), line.at(c).size());
        m_text.append(line);
        m_number.append(right);
    }
    const bool cut = sheet.value(u"truncated").toBool();   // what follows isn't empty, so don't show it as empty
    m_rows = cut ? m_text.size() : std::max<int>(m_text.size() + 5, 30);
    m_columns = std::max(used + 2, 10);
}

QVariant SheetModel::data(const QModelIndex &i, int role) const
{
    if (role == Qt::DisplayRole) return m_text.value(i.row()).value(i.column());
    if (role == Qt::UserRole) return m_number.value(i.row()).value(i.column());
    return {};
}

QString SheetModel::columnName(int column)
{
    QString out;
    for (++column; column > 0; column = (column - 1) / 26) out.prepend(QChar(u'A' + (column - 1) % 26));
    return out;
}
