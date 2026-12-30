#pragma once
#include <QAbstractListModel>
#include <QPointer>
#include <QProcessEnvironment>
#include <QWindow>
#include <QQmlEngine>
#include <QSet>
#include <QStringList>
#include <QThread>
#include <memory>
#include <optional>

struct AppEntry {
    QString id;          // desktop file id without .desktop, e.g. "org.mozilla.firefox"
    QString name;
    QString genericName;
    QString comment;
    QString icon;        // icon name or absolute path
    QString exec;
    QStringList categories;
    QStringList keywords;
    bool terminal = false;
    bool system = false; // from /usr/share/applications
    QString wmClass;     // StartupWMClass
};

// Installed applications from XDG .desktop files (IDEA.md 5.4, 5.7). Shelf's own first-party apps are listed
// too, so Spotlight and the Dock can show them before they exist (launching them is a no-op with a log line).
class AppsModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role { IdRole = Qt::UserRole + 1, NameRole, IconRole, CommentRole, CategoriesRole };
    explicit AppsModel(QObject *parent = nullptr);
    ~AppsModel() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Ranked search: prefix of name > word prefix > substring > keyword/generic/comment. Max `limit` results.
    // `recent` (app ids, last used first) lifts the apps in use within a match band: never a word match over a prefix.
    Q_INVOKABLE QVariantList search(const QString &query, int limit = 8, const QStringList &recent = {}) const;
    static int usageBoost(qsizetype recentIndex);
    Q_INVOKABLE QVariantMap get(const QString &id) const;
    // Apps view (5.7): every app as {appId, name, icon, category}, sorted by name. Shelf placeholders that have no
    // binary yet are left out so the grid only shows things that launch.
    Q_INVOKABLE QVariantList all() const;
    // Golden Gate category for freedesktop Categories= (first match wins; "Other" otherwise).
    static QString categoryFor(const QStringList &categories);
    // Desktop entry for a Wayland app_id / X11 class: exact id, case-insensitive id, reverse-DNS suffix
    // (app_id "firefox" -> "org.mozilla.firefox"), StartupWMClass, then Exec basename. Empty map if none.
    Q_INVOKABLE QVariantMap forAppId(const QString &appId) const;
    // The same for showing a window's app (menu bar, Dock, Cmd+Tab): also knows NoDisplay entries, which Spotlight and
    // the Apps view leave out ("KFontView", not "Kfontview"). Those carry no "appId": they can't be pinned.
    Q_INVOKABLE QVariantMap windowApp(const QString &appId) const;
    // The icon for a notification or status item: the sending app's, found by the icon it names, its desktop id or its
    // name; the icon itself when the app is unknown.
    Q_INVOKABLE QString senderIcon(const QString &icon, const QString &name) const;
    // the .desktop file behind a window's app id ("" = none), NoDisplay entries included
    Q_INVOKABLE QString desktopFileForAppId(const QString &appId) const;
    static const AppEntry *matchAppId(const QList<AppEntry> &apps, const QString &appId);
    // One Music (musicservice.h). Spotify's own entry goes while Spotify is Music, and Music itself with "none"; both move to
    // `hidden`, which still names a window that is open. With YouTube Music the lists stay as they are.
    static void applyMusicService(QList<AppEntry> &apps, QList<AppEntry> &hidden, const QString &service);
    // Starts the app with an xdg-activation token (XDG_ACTIVATION_TOKEN) from the shell window the user just
    // clicked or typed in, so KWin lets the new window (or a running instance's) take focus over the app that was
    // active (focus stealing prevention). Returns false when the app can't start.
    // extraArgs go after the Exec= arguments (Apple menu > About This Computer: Settings --pane general/about)
    Q_INVOKABLE bool launch(const QString &id, const QStringList &extraArgs = {});
    // Files dropped on the app's Dock tile: Exec's %f %F %u %U filled in (one run per file for %f / %u)
    Q_INVOKABLE bool openFiles(const QString &id, const QStringList &urls);
    static QList<QStringList> execWithFiles(const QString &exec, const QStringList &urls);
    Q_INVOKABLE void reload();
    // Dock > Options > Open at Login: an XDG autostart entry (~/.config/autostart/<id>.desktop, a copy of the app's
    // desktop file marked X-Shelf-OpenAtLogin so turning it off only ever removes entries Shelf wrote).
    Q_INVOKABLE bool opensAtLogin(const QString &id) const;
    Q_INVOKABLE bool setOpenAtLogin(const QString &id, bool on);
    // the app's .desktop file (Dock > Options > Show in Finder selects it)
    Q_INVOKABLE QString desktopFilePath(const QString &id) const;
    static bool autostartEnabled(const QString &autostartDir, const QString &id);
    static bool writeAutostart(const QString &autostartDir, const QString &id, const QString &desktopFile, bool on);
    // the environment a launch hands the app: XDG_ACTIVATION_TOKEN set (empty token: none), the rest inherited
    static QProcessEnvironment launchEnvironment(const QProcessEnvironment &base, const QString &token);

    // this process is the login session's shell unit (not a test, --windowed or nested-harness shell)
    static bool runsAsShellService();

    // argv that runs a program in its own systemd scope, app-shelf-<program>-<unique>.scope
    static QStringList scopedCommand(const QString &program, const QStringList &args, const QString &unique);

    // Desktop ids of the programs that are only installed because Shelf's packages need them or its installer brought them
    // along (Konsole, Kvantum Manager, Qt's tools). pacman's own "explicitly installed" can't tell: install.sh names them, too.
    // So its log is asked who installed a package: a command that installed Shelf's packages, or that named many of the
    // packages Shelf's depend on, was Shelf's installer. One that ever named it in another command wants it: then it shows,
    // and so does everything when there is no log. `pacman -S konsole` brings Konsole back.
    static QSet<QString> cameWithShelf(const QString &log = QStringLiteral("/var/log/pacman.log"), const QString &db = QStringLiteral("/var/lib/pacman/local"));

    // Parsing helpers, public for unit tests.
    static std::optional<AppEntry> parseDesktopFile(const QString &path, const QString &id, bool hidden = false);   // hidden: only NoDisplay=true entries
    static QStringList execArgs(const QString &exec);  // field codes stripped, quoting honoured
    static int score(const AppEntry &e, const QString &q);
    // QStandardPaths::findExecutable stats every PATH entry; memoised per process (PATH doesn't change under us).
    static bool hasExecutable(const QString &program);

Q_SIGNALS:
    void countChanged();
    void launched(const QString &id);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    const AppEntry *find(const QList<AppEntry> &apps, const QString &appId) const;   // matchAppId; Music's windows are Music's, whoever draws them
    bool launchEntry(const AppEntry &e, QStringList args);
    void start(const QString &program, const QStringList &args, const QString &token);
    void readHelpers();
    bool isHelper(const AppEntry &e) const;   // not in the Apps view, Spotlight and Finder's Applications
    std::unique_ptr<QThread> m_reader;   // cameWithShelf() takes some 10 ms, on a busy disk much longer
    bool m_readAgain = false;
    QSet<QString> m_helpers;
    QList<AppEntry> m_apps, m_hiddenApps;   // hidden: NoDisplay=true, only for windowApp()
    QPointer<QWindow> m_inputWindow;   // the shell window that got the last press / key (token surface + serial)
};
