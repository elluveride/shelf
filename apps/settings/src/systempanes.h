#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>
#include <QMap>

#include "../../../shell/backend/backgrounditems.h"

class CommandRunner;

// General > Login Items & Extensions: the XDG autostart entries in ~/.config/autostart. Entries Shelf wrote (Dock >
// Options > Open at Login) and other apps' own are both listed; removing one moves its file to the Trash.
class LoginItems : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)   // [{ id, name, icon, enabled }]
    Q_PROPERTY(QVariantList apps READ apps NOTIFY changed)     // what + offers: [{ id, name }]
    // "Allow in the Background": [{ id, name, app, enabled }], app: an entry a package put into /etc/xdg/autostart, else a systemd
    // user unit. Shelf's own and the desktop's parts aren't offered: without them the session breaks.
    Q_PROPERTY(QVariantList background READ background NOTIFY changed)
public:
    explicit LoginItems(QObject *parent = nullptr);
    LoginItems(const QString &autostartDir, const QStringList &appDirs, QObject *parent);
    LoginItems(const BackgroundItems::Dirs &dirs, const QStringList &appDirs, CommandRunner *runner, QObject *parent);
    QVariantList background() const { return m_background; }
    Q_INVOKABLE bool setBackground(const QString &id, bool app, bool on);
    QVariantList items() const { return m_items; }
    QVariantList apps() const;
    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool add(const QString &id);
    Q_INVOKABLE bool remove(const QString &id);
    Q_INVOKABLE bool setEnabled(const QString &id, bool on);   // Hidden= in the entry, which stays

Q_SIGNALS:
    void changed();

private:
    QString path(const QString &id) const { return m_dir + u'/' + id + QStringLiteral(".desktop"); }
    QString m_dir;
    QStringList m_appDirs;
    QVariantList m_items, m_background;
    BackgroundItems::Dirs m_dirs;
    CommandRunner *m_runner = nullptr;
    QMap<QString, QString> m_off;   // units switched off here: they stay in the list while Settings is open
};

// General > Software Update: what pacman and Flatpak have newer. Read-only: `checkupdates` (pacman-contrib) looks at a
// copy of the databases; without it, `pacman -Qu` only knows what the last sync brought. Installing happens in Terminal.
class SoftwareUpdate : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool checking READ checking NOTIFY changed)
    Q_PROPERTY(bool checked READ checked NOTIFY changed)
    Q_PROPERTY(bool fresh READ fresh CONSTANT)                 // checkupdates is there
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    Q_PROPERTY(QVariantList packages READ packages NOTIFY changed)   // [{ name, from, to }]
    Q_PROPERTY(QVariantList flatpaks READ flatpaks NOTIFY changed)   // [{ name, to }]
    Q_PROPERTY(QString rebuildFor READ rebuildFor NOTIFY changed)
public:
    explicit SoftwareUpdate(QObject *parent = nullptr);
    SoftwareUpdate(CommandRunner *runner, QObject *parent);
    bool checking() const { return m_pending > 0; }
    bool checked() const { return m_checked; }
    bool fresh() const;
    QString problem() const { return m_problem; }
    QVariantList packages() const { return m_packages; }
    QVariantList flatpaks() const { return m_flatpaks; }
    Q_INVOKABLE void check();
    // The version KWin or Qt goes to with these updates ("KWin 6.8.5"), "" = neither. Shelf's glass, title bars and
    // Mission Control are built for one KWin and one Qt.
    QString rebuildFor() const { return rebuildFor(m_packages); }
    static QString rebuildFor(const QVariantList &packages);
    // Terminal: shelf-update (updates, then rebuilds Shelf if it has to) or a plain sudo pacman -Syu
    Q_INVOKABLE bool install(bool rebuild) const;
    static QStringList installCommand(bool rebuild);
    static QVariantList parsePackages(const QString &out);

Q_SIGNALS:
    void changed();

private:
    void done();
    CommandRunner *m_runner;
    int m_pending = 0;
    bool m_checked = false;
    QString m_problem;
    QVariantList m_packages, m_flatpaks;
};

// Appearance > Other Apps: Shelf's colours in GTK, libadwaita and Kvantum apps. tools/shelf-app-theme does the work and
// keeps the backup; this only asks it. Off until the user turns it on.
class AppTheme : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool kvantum READ kvantum NOTIFY changed)
    Q_PROPERTY(bool flatpak READ flatpak NOTIFY changed)
    Q_PROPERTY(QString backup READ backup NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
public:
    explicit AppTheme(QObject *parent = nullptr);
    AppTheme(CommandRunner *runner, QObject *parent);
    bool available() const;
    bool enabled() const { return m_status.value(QStringLiteral("enabled")).toBool(); }
    bool kvantum() const { return m_status.value(QStringLiteral("kvantum")).toBool(); }
    bool flatpak() const { return m_status.value(QStringLiteral("flatpak")).toBool(); }
    QString backup() const { return m_status.value(QStringLiteral("backup")).toString(); }
    bool busy() const { return m_busy; }
    QString problem() const { return m_problem; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setEnabled(bool on);

Q_SIGNALS:
    void changed();

private:
    CommandRunner *m_runner;
    QVariantMap m_status;
    bool m_busy = false;
    QString m_problem;
};

// General > About: how many days in a row Shelf ran without a crash. tools/shelf-record reads the journal when the pane is
// opened; nothing of it runs or is kept in memory otherwise.
class UsageRecord : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QVariantMap summary READ summary NOTIFY changed)   // shelf-record --json, empty until it has answered
    Q_PROPERTY(bool failed READ failed NOTIFY changed)
public:
    explicit UsageRecord(QObject *parent = nullptr);
    UsageRecord(CommandRunner *runner, QObject *parent);
    bool available() const;
    QVariantMap summary() const { return m_summary; }
    bool failed() const { return m_failed; }
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void changed();

private:
    CommandRunner *m_runner;
    QVariantMap m_summary;
    bool m_failed = false;
};

// General > About: how the last sleep went (tools/shelf-sleep-check, which only reads the journal and /sys).
class SleepRecord : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QString result READ result NOTIFY changed)   // "" until it has answered
    Q_PROPERTY(QString detail READ detail NOTIFY changed)
    Q_PROPERTY(QString advice READ advice NOTIFY changed)   // a refused sleep may hang this computer; "" = no
public:
    explicit SleepRecord(QObject *parent = nullptr);
    SleepRecord(CommandRunner *runner, QObject *parent);
    bool available() const;
    QString result() const { return m_result; }
    QString detail() const { return m_detail; }
    QString advice() const { return m_advice; }
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void changed();

private:
    CommandRunner *m_runner;
    QString m_result, m_detail, m_advice;
};

// Printers & Scanners: CUPS queues through lpstat; the default printer is the user's own choice (lpoptions).
class Printers : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QVariantList printers READ printers NOTIFY changed)   // [{ name, title, state, isDefault }]
    Q_PROPERTY(QString defaultPrinter READ defaultPrinter NOTIFY changed)
public:
    explicit Printers(QObject *parent = nullptr);
    Printers(CommandRunner *runner, QObject *parent);
    bool available() const;
    QVariantList printers() const { return m_printers; }
    QString defaultPrinter() const { return m_default; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setDefault(const QString &name);
    static QVariantList parse(const QString &lpstat, QString *defaultPrinter);

Q_SIGNALS:
    void changed();

private:
    CommandRunner *m_runner;
    QVariantList m_printers;
    QString m_default;
};

// General > Sharing (services) and Startup Disk (UEFI boot entries, read-only)
class Sharing : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList services READ services NOTIFY changed)   // [{ id, unit, installed, on }]
    Q_PROPERTY(QVariantList bootEntries READ bootEntries NOTIFY changed)   // [{ name, current }]
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString hostName READ hostName CONSTANT)
public:
    explicit Sharing(QObject *parent = nullptr);
    Sharing(CommandRunner *runner, QObject *parent);
    QVariantList services() const { return m_services; }
    QVariantList bootEntries() const { return m_boot; }
    bool busy() const { return m_busy; }
    QString hostName() const;
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void readBootEntries();
    Q_INVOKABLE void setService(const QString &unit, bool on);   // systemctl asks for the password through polkit
    static QVariantList parseBoot(const QString &efibootmgr);

Q_SIGNALS:
    void changed();

private:
    CommandRunner *m_runner;
    QVariantList m_services, m_boot;
    bool m_busy = false;
};
