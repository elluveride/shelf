#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <functional>

// Apps view > Move to Trash (IDEA.md 5.7): finds out what an app is (a Flatpak, a pacman package, only a launcher file),
// what else would go with it, asks, and hands the removal to a helper.
// The last step isn't connected on a real system: removing a package needs root, and the way to get it (PackageKit, or a
// polkit helper of our own) is the owner's decision. Until then the alert says so. SHELF_UNINSTALL_HELPER names a program
// that does it, called as `helper flatpak-user|flatpak-system|pacman <name>...`; tests and the harness use a fake one.
class AppRemover : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    struct Plan {
        enum Kind { Unknown, Protected, Flatpak, FlatpakSystem, Pacman, Needed, Launcher };
        Kind kind = Unknown;
        QString name, icon, file;   // the app's display name, icon and .desktop file
        QStringList targets;        // the package or ref first, then what goes with it
        QString neededBy;
    };
    using Asker = std::function<void(const QVariantMap &prompt, std::function<void(const QString &, bool)> reply)>;

    explicit AppRemover(QObject *parent = nullptr);
    void setAsker(Asker a) { m_ask = std::move(a); }
    void setTools(const QString &dir) { m_tools = dir; }   // tests: a dir with a fake pacman
    void setHelper(const QString &program) { m_helper = program; }

    // running: the app has windows open (macOS refuses to delete an open app)
    Q_INVOKABLE void ask(const QString &appId, const QString &name, const QString &icon, const QString &desktopFile, bool running);
    void inspect(const QString &appId, const QString &desktopFile, std::function<void(Plan)> done);
    static QVariantMap promptFor(const Plan &p);

Q_SIGNALS:
    void removed(const QString &appId);

private:
    using Done = std::function<void(int code, const QString &out, const QString &err)>;
    void run(const QString &program, const QStringList &args, int timeoutMs, Done done);
    void remove(const QString &appId, const Plan &p);
    void say(const QString &title, const QString &info, const QString &icon);
    Asker m_ask;
    QString m_tools, m_helper;
};
