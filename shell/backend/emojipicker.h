#pragma once
#include "emojistore.h"

#include <QAbstractListModel>
#include <QMimeData>
#include <QPointer>
#include <QQmlEngine>
#include <QRectF>
#include <QTimer>

#include <atomic>
#include <functional>
#include <memory>

// The rows of the grid: a title, or up to `columns` cells ({text, name, tones}); cells are counted through all rows.
class EmojiRows : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Role { TitleRole = Qt::UserRole + 1, CellsRole, FirstRole };
    struct Row { QString title; int first = 0, count = 0; };
    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex & = {}) const override { return int(m_rows.size()); }
    QVariant data(const QModelIndex &i, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{TitleRole, "title"}, {CellsRole, "cells"}, {FirstRole, "first"}}; }
    void set(const QList<Row> &rows, std::function<QVariantMap(int)> cell);
    void cellsChanged() { if (!m_rows.isEmpty()) Q_EMIT dataChanged(index(0), index(int(m_rows.size()) - 1), {CellsRole}); }
    int rowOf(int cell) const;
    int step(int cell, int dx, int dy) const;          // the cell an arrow leads to
    int count() const { return m_rows.isEmpty() ? 0 : m_rows.last().first + m_rows.last().count; }
    const QList<Row> &rows() const { return m_rows; }

private:
    QList<Row> m_rows;
    std::function<QVariantMap(int)> m_cell;
};

// Emoji & Symbols (IDEA2.0.md 12.3, Ctrl+Cmd+Space; docs/emoji.md): what is shown, and getting the chosen one into the text
// that had the keyboard:
//   a field of the shell itself (Spotlight)   directly
//   a field of another Shelf app              directly: its typing layer is asked over D-Bus (shelfkit/typing/textbridge.h)
//   any other app                             pasted like Edit > Paste does it, and the clipboard is put back
//   nothing known, or a password field        copied, and a banner says so
class EmojiPicker : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.Emoji")
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool open READ isOpen NOTIFY openChanged)
    Q_PROPERTY(QString screenName READ screenName NOTIFY openChanged)
    Q_PROPERTY(QRectF anchor READ anchor NOTIFY openChanged)      // the text cursor or pointer, on that screen; empty: centred
    Q_PROPERTY(QString hint READ hint NOTIFY openChanged)         // why it will only be copied
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(EmojiRows *rows READ rows CONSTANT)
    Q_PROPERTY(int current READ current WRITE setCurrent NOTIFY currentChanged)
    Q_PROPERTY(QString currentName READ currentName NOTIFY currentChanged)
    Q_PROPERTY(QVariantList categories READ categories NOTIFY openChanged)   // {title, symbol, row}
    Q_PROPERTY(QString emojiFont READ emojiFont CONSTANT)

public:
    explicit EmojiPicker(QObject *parent = nullptr);

    bool isOpen() const { return m_open; }
    QString screenName() const { return m_screen; }
    QRectF anchor() const { return m_anchor; }
    QString hint() const { return m_hint; }
    QString query() const { return m_query; }
    void setQuery(const QString &q);
    EmojiRows *rows() { return &m_rows; }
    int current() const { return m_current; }
    void setCurrent(int i);
    QString currentName() const { return cell(m_current).value(QStringLiteral("name")).toString(); }
    QVariantList categories() const { return m_categories; }
    static QString emojiFont();

    Q_INVOKABLE void toggle();                                    // the shortcut
    Q_INVOKABLE void close();
    Q_INVOKABLE void closed();                                    // it is off the screen: forget the names
    Q_INVOKABLE void step(int dx, int dy) { setCurrent(m_rows.step(m_current, dx, dy)); }
    Q_INVOKABLE int rowOf(int cell) const { return m_rows.rowOf(cell); }
    Q_INVOKABLE void pick(int cell, const QString &tone = {});    // tone: one of its skin tones, kept for next time

    // tests
    void setFile(const QString &file) { m_file = file; }
    void prepare();
    Q_INVOKABLE QString remember(int cell, const QString &tone);   // among the recent ones; what will be inserted

public Q_SLOTS:
    Q_SCRIPTABLE void Show();                                     // Edit > Emoji & Symbols of an app
    Q_SCRIPTABLE void Inserted(uint id, int result);              // a Shelf app's answer (TextBridge::Result)

Q_SIGNALS:
    void openChanged();
    void queryChanged();
    void currentChanged();
    void keysWanted(const QString &chord);                        // ShellState.sendKeys
    // to the Shelf app `pid`: put this into the field you had the keyboard in; stamp: monotonic ms, old ones don't count
    Q_SCRIPTABLE void Insert(uint pid, uint id, qlonglong stamp, const QString &text);

private:
    enum Kind { Nobody, Own, ShelfApp, Other, Secret };
    void ask();                                                   // where the keyboard is
    void present();
    void rebuild();
    QVariantMap cell(int i) const;
    void insert(const QString &text);
    void paste(const QString &text);
    void typeWhenActive();
    void copy(const QString &text, const QString &why);
    void restore();
    static void say(const QString &text);

    bool m_open = false, m_asking = false;
    QString m_file, m_screen, m_hint, m_query;
    QRectF m_anchor;
    EmojiStore m_store;
    EmojiRows m_rows;
    QList<QPair<int, QString>> m_cells;                           // entry, and the text if it isn't the entry's own
    QVariantList m_categories;
    int m_current = 0;
    QStringList m_recent;
    QHash<QString, QString> m_tones;                              // emoji -> the skin tone chosen last

    Kind m_kind = Nobody;
    QPointer<QObject> m_field;
    QString m_window, m_app, m_text;
    uint m_pid = 0, m_id = 0;
    QTimer m_noAnswer, m_active, m_restore;
    int m_tries = 0;
    std::shared_ptr<std::atomic_bool> m_there;                    // the emoji is still on the clipboard
    std::unique_ptr<QMimeData> m_before;                          // the clipboard, while the emoji is on it
};
