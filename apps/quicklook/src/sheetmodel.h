#pragma once
#include <QAbstractTableModel>
#include <QJsonObject>
#include <QtQml/qqmlregistration.h>

// One sheet of a workbook for the TableView: always a little more than its cells, like an open spreadsheet
class SheetModel : public QAbstractTableModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("QuickLook makes them")
public:
    explicit SheetModel(const QJsonObject &sheet, QObject *parent = nullptr);
    int rowCount(const QModelIndex & = {}) const override { return m_rows; }
    int columnCount(const QModelIndex & = {}) const override { return m_columns; }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{Qt::DisplayRole, "display"}, {Qt::UserRole, "number"}}; }
    Q_INVOKABLE int characters(int column) const { return m_widest.value(column); }   // of its longest cell
    Q_INVOKABLE static QString columnName(int column);                                 // 0 = "A", 26 = "AA"
private:
    QList<QStringList> m_text;
    QList<QList<bool>> m_number;
    QList<int> m_widest;
    int m_rows, m_columns;
};
