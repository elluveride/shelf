#pragma once
#include <QAbstractListModel>
#include <QPoint>
#include <QPointF>
#include <QQmlEngine>
#include <QRect>
#include <QTimer>
#include <QVector>

#include <array>

// Desktop + Notification Center widgets (macOS 26/27 widget editing, SPEC-widgets.md). Each instance has a kind
// (calendar, weather, clock, system), a size (small 1x1, medium 2x1, large 2x2, extra large 4x2 grid cells) and a
// placement: the desktop grid (col, row; no overlaps) or Notification Center (order). Persisted as JSON in
// ~/.config/shelf/widgets.json on every change; a missing file means the default layout (calendar + weather,
// small, on both). The cell size and grid origin are tokens (metrics.widgets); this model only knows cells.
class WidgetsModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // Widget editing: the gallery is open; every widget shows its remove badge. editPlace = where clicked gallery
    // items go ("desktop" | "nc").
    Q_PROPERTY(bool editing READ editing WRITE setEditing NOTIFY editingChanged)
    Q_PROPERTY(QString editPlace READ editPlace NOTIFY editingChanged)
    // the gallery's sidebar selection: "" = All Widgets, else a kind
    Q_PROPERTY(QString galleryCategory MEMBER m_galleryCategory NOTIFY galleryCategoryChanged)
    // Desktop grid size in cells (the primary Desktop sets it from its screen size)
    Q_PROPERTY(int gridColumns READ gridColumns WRITE setGridColumns NOTIFY gridChanged)
    Q_PROPERTY(int gridRows READ gridRows WRITE setGridRows NOTIFY gridChanged)
    Q_PROPERTY(int count READ count NOTIFY changed)
    // Edit "<kind>" sheet: the widget being configured (-1 = none) and where it sits (screen coordinates of the
    // widget's top-left on the screen it lives on; the sheet opens beside it)
    Q_PROPERTY(int configuring READ configuring NOTIFY configuringChanged)
    Q_PROPERTY(QPointF configureAt READ configureAt NOTIFY configuringChanged)
    // bumps on every change (QML lists such as Notification Center's re-read ncWidgets() on it)
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
    enum Role { UidRole = Qt::UserRole + 1, KindRole, SizeRole, PlaceRole, ColRole, RowRole, OrderRole, ColsRole, RowsRole, ConfigRole };
    Q_ENUM(Role)

    struct Widget {
        int uid = 0;
        QString kind;
        QString size;
        QString place;   // "desktop" | "nc"
        int col = 0, row = 0;   // desktop
        int order = 0;          // nc
        QVariantMap config;     // per-widget settings (Notes text, ...), saved as "config"
    };

    explicit WidgetsModel(QObject *parent);
    // tests point it at a temp file
    WidgetsModel(const QString &file, QObject *parent);
    static WidgetsModel *create(QQmlEngine *, QJSEngine *);

    // size name -> cells (w, h); unknown = invalid QSize
    static QSize cells(const QString &size);
    // [{kind, name, description, sizes: [..]}] in gallery order
    static QVariantList catalog();
    Q_INVOKABLE QVariantList kinds() const { return catalog(); }
    Q_INVOKABLE QStringList sizesFor(const QString &kind) const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return int(m_items.size()); }
    int revision() const { return m_revision; }

    bool editing() const { return m_editing; }
    void setEditing(bool on);
    QString editPlace() const { return m_editPlace; }
    // opens the gallery for "desktop" (desktop menu) or "nc" (Notification Center's Edit Widgets)
    Q_INVOKABLE void openEditor(const QString &place);
    int gridColumns() const { return m_cols; }
    int gridRows() const { return m_rows; }
    void setGridColumns(int c);
    void setGridRows(int r);

    // Adds a widget; desktop col/row = preferred cell (snapped to the nearest free spot), -1 = first free spot in
    // reading order. Returns the new uid, or -1 (unknown kind, unsupported size, desktop full).
    Q_INVOKABLE int add(const QString &kind, const QString &size, const QString &place, int col = -1, int row = -1);
    Q_INVOKABLE bool remove(int uid);
    // Remove Widget from a menu: the view showing it plays its removal (removeRequested) and then calls remove();
    // if nothing does, it goes a second later anyway.
    Q_INVOKABLE void requestRemove(int uid);
    // New size; on the desktop it keeps its cell if the bigger rect fits, else moves to the nearest free spot.
    Q_INVOKABLE bool resize(int uid, const QString &size);
    // Desktop: move to the nearest free spot to (col, row).
    Q_INVOKABLE bool move(int uid, int col, int row);
    // Notification Center: move to position toIndex in the NC list.
    Q_INVOKABLE bool reorder(int uid, int toIndex);
    // Nearest free top-left cell for a w x h widget (col/row < 0: first free in reading order); (-1, -1) = none.
    Q_INVOKABLE QPoint freeSpot(int w, int h, int col = -1, int row = -1, int ignoreUid = -1) const;
    Q_INVOKABLE QVariantMap get(int uid) const;
    // Notification Center widgets in display order: [{uid, kind, size, cols, rows}]
    Q_INVOKABLE QVariantList ncWidgets() const;
    Q_INVOKABLE void resetToDefaults();
    // per-widget settings; an empty string / null removes the key
    Q_INVOKABLE bool setConfig(int uid, const QString &key, const QVariant &value);
    Q_INVOKABLE QVariant config(int uid, const QString &key) const;
    Q_INVOKABLE bool editable(const QString &kind) const;
    // opens / closes the Edit "<kind>" sheet for uid (x, y = the widget's top-left in screen coordinates)
    Q_INVOKABLE void configure(int uid, qreal x, qreal y);
    Q_INVOKABLE void endConfigure();
    int configuring() const { return m_configuring; }
    QPointF configureAt() const { return m_configureAt; }

    QString fileName() const { return m_file; }
    const QVector<Widget> &items() const { return m_items; }

Q_SIGNALS:
    void editingChanged();
    void removeRequested(int uid);
    void configuringChanged();
    void galleryCategoryChanged();
    void gridChanged();
    void changed();

private:
    void load();
    void save() const;
    void setDefaults();
    void touched();   // save + changed()
    int indexOf(int uid) const;
    bool collides(const QRect &r, int ignoreUid) const;
    QRect rectOf(const Widget &w) const;
    void renumberNc();
    QString m_file;
    QVector<Widget> m_items;
    int m_nextUid = 1;
    int m_revision = 0;
    int m_cols = 7, m_rows = 4;
    bool m_editing = false;
    QString m_editPlace = QStringLiteral("desktop");
    QString m_galleryCategory;
    int m_configuring = -1;
    QPointF m_configureAt;
};

// CPU / memory for the System widget, read from /proc while at least one widget holds it (acquire/release).
class SystemStats : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(qreal cpu READ cpu NOTIFY changed)            // 0..1 busy since the previous sample
    Q_PROPERTY(qreal memory READ memory NOTIFY changed)      // 0..1 used (MemTotal - MemAvailable)
    Q_PROPERTY(qreal memUsedGB READ memUsedGB NOTIFY changed)
    Q_PROPERTY(qreal memTotalGB READ memTotalGB NOTIFY changed)
    Q_PROPERTY(qreal load1 READ load1 NOTIFY changed)
    Q_PROPERTY(qint64 uptime READ uptime NOTIFY changed)     // seconds
    Q_PROPERTY(bool valid READ valid NOTIFY changed)

public:
    explicit SystemStats(QObject *parent = nullptr);
    struct CpuTimes { quint64 total = 0, idle = 0; bool ok = false; };
    struct MemInfo { quint64 totalKb = 0, availableKb = 0; bool ok = false; };
    static CpuTimes parseCpu(const QByteArray &procStat);
    static MemInfo parseMem(const QByteArray &procMeminfo);
    static qreal busy(const CpuTimes &a, const CpuTimes &b);

    qreal cpu() const { return m_cpu; }
    qreal memory() const { return m_mem.ok && m_mem.totalKb ? 1.0 - qreal(m_mem.availableKb) / m_mem.totalKb : 0; }
    qreal memUsedGB() const { return m_mem.ok ? (m_mem.totalKb - m_mem.availableKb) / 1048576.0 : 0; }
    qreal memTotalGB() const { return m_mem.totalKb / 1048576.0; }
    qreal load1() const { return m_load; }
    qint64 uptime() const { return m_uptime; }
    bool valid() const { return m_mem.ok; }
    Q_INVOKABLE void acquire();
    Q_INVOKABLE void release();
    Q_INVOKABLE void sample();

Q_SIGNALS:
    void changed();

private:
    QTimer m_timer;
    int m_users = 0;
    CpuTimes m_last;
    MemInfo m_mem;
    qreal m_cpu = 0, m_load = 0;
    qint64 m_uptime = 0;
    std::array<qint64, 5> m_shown{};
};
