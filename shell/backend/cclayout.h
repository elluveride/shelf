#pragma once
#include <QObject>
#include <QPoint>
#include <QQmlEngine>
#include <QString>
#include <QVariantList>
#include <QVector>

// Control Center layout (IDEA.md 5.3, SPEC-cc-menus-switcher.md 1 "Edit mode"): which controls sit where on the
// 4-column grid. Each control has a fixed size in cells (catalog()); tiles never overlap. Edit mode removes, adds
// (from the controls gallery) and rearranges them with grid snapping. The layout is saved as JSON to
// ~/.config/shelf/controlcenter.json after every change and read back at startup; a missing or broken file
// falls back to the Golden Gate default layout.
class CCLayout : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // [{id, col, row, cols, rows}, ...] in reading order (row, then column)
    Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged)
    // number of grid rows in use (1 + the last occupied row)
    Q_PROPERTY(int usedRows READ usedRows NOTIFY itemsChanged)
    Q_PROPERTY(int columns READ columns WRITE setColumns NOTIFY itemsChanged)
    // controls whose hardware isn't there: the default layout closes up without them. A layout somebody made is left alone
    Q_PROPERTY(QStringList absent READ absent WRITE setAbsent NOTIFY itemsChanged)
    // controls that need hardware few computers have, and it is there ("keylight"): only then they are shown, offered and part
    // of the default layout
    Q_PROPERTY(QStringList extras READ extras WRITE setExtras NOTIFY itemsChanged)
    Q_PROPERTY(bool editing READ editing WRITE setEditing NOTIFY editingChanged)

public:
    struct Item {
        QString id;
        int col = 0;
        int row = 0;
        bool operator==(const Item &o) const { return id == o.id && col == o.col && row == o.row; }
    };
    static constexpr int MaxRows = 12;

    explicit CCLayout(QObject *parent);
    CCLayout(const QString &file, QObject *parent);   // tests point it at a temp file
    static CCLayout *create(QQmlEngine *, QJSEngine *);

    // Every control Shelf can show: [{id, title, label, symbol, category, kind, cols, rows}, ...]
    Q_INVOKABLE static QVariantList catalog();
    // Gallery sidebar: [{name, symbol, color}, ...] ("All Controls" first)
    Q_INVOKABLE static QVariantList categories();
    Q_INVOKABLE static QVariantMap info(const QString &id);
    // Gallery "Suggestions" (the ref's set) and the controls of one category, in catalog order
    Q_INVOKABLE static QStringList suggestions();
    Q_INVOKABLE static QStringList inCategory(const QString &category);
    // Gallery sections lay controls out first-fit on their own grid: [{id, col, row, cols, rows}, ...]
    Q_INVOKABLE static QVariantList pack(const QStringList &ids, int columns);
    static QVector<Item> defaultLayout();
    QVector<Item> defaultLayout(const QStringList &without) const;
    QStringList absent() const { return m_absent; }
    void setAbsent(const QStringList &ids);
    QStringList extras() const { return m_extras; }
    void setExtras(const QStringList &ids);
    Q_INVOKABLE bool possible(const QString &id) const;

    QVariantList items() const;
    QVector<Item> layout() const { return m_items; }
    int usedRows() const;
    int columns() const { return m_columns; }
    void setColumns(int c);
    bool editing() const { return m_editing; }
    void setEditing(bool on);

    Q_INVOKABLE bool contains(const QString &id) const;
    // free cells (1x1) as [{col, row}] in rows 0 .. rows-1
    Q_INVOKABLE QVariantList freeCells(int rows) const;
    // can control `id` (placed or not) occupy col,row without overlapping anything but itself?
    Q_INVOKABLE bool canPlace(const QString &id, int col, int row) const;
    // grid snapping: the free position for `id` nearest to (col, row) (clamped into the grid); {col:-1,row:-1} = none
    Q_INVOKABLE QPoint nearestFree(const QString &id, int col, int row) const;
    // Move a placed control. Snaps to the nearest free spot; dropping a tile onto one of the same size swaps them.
    Q_INVOKABLE bool move(const QString &id, int col, int row);
    // Add from the gallery: at the nearest free spot to col,row, or (col < 0) at the first free spot in reading order.
    Q_INVOKABLE bool add(const QString &id, int col = -1, int row = -1);
    Q_INVOKABLE bool remove(const QString &id);
    Q_INVOKABLE void reset();
    QString file() const { return m_file; }

Q_SIGNALS:
    void itemsChanged();
    void editingChanged();

private:
    static QSize sizeOf(const QString &id);
    bool fits(const QString &id, int col, int row, const QString &ignore, const QString &ignore2 = {}) const;
    void sortItems();
    void commit();
    void applyDefault();
    bool load();
    void save() const;

    QString m_file;
    QVector<Item> m_items;
    QStringList m_absent, m_extras;
    bool m_untouched = false;   // the default layout, never changed
    int m_columns = 4;
    bool m_editing = false;
};
