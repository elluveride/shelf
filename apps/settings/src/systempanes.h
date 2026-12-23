#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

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
public:
    explicit LoginItems(QObject *parent = nullptr);
    LoginItems(const QString &autostartDir, const QStringList &appDirs, QObject *parent);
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
    QVariantList m_items;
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
    Q_INVOKABLE bool install() const;   // Terminal: sudo pacman -Syu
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
