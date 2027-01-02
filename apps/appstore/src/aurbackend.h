// Packages from the AUR (IDEA2.0 6.7; docs/aur.md): build files written by strangers. The order is the safety here:
//   look up -> fetch the build files (git, as text) -> what else is needed -> the user reads them and agrees -> missing packages from
//   Arch -> build, as the user, in a sandbox without the home folder -> install the finished packages through PackageKit.
// Nothing of a package runs before the user agreed; versions and dependencies come from .SRCINFO. What was shown is what is built:
// the files are read from one commit and written out from the same bytes.
#pragma once

#include "aurclient.h"
#include "backend.h"
#include "packagekitbackend.h"
#include "packages.h"

#include <QAbstractListModel>
#include <QFile>
#include <QMap>
#include <QPointer>
#include <QProcess>

namespace appstore
{

// The log of the last build, a line per row
class LogModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QString file READ file NOTIFY countChanged)
public:
    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_lines.size()); }
    QVariant data(const QModelIndex &i, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole, "line"}}; }
    int count() const { return int(m_lines.size()); }
    QString file() const { return m_file.fileName(); }
    const QStringList &lines() const { return m_lines; }
    void open(const QString &path);
    void append(const QStringList &lines);

Q_SIGNALS:
    void countChanged();

private:
    QStringList m_lines;
    QFile m_file;        // all of it, the model keeps the last ones
};

class AurBackend : public PackageBackend
{
    Q_OBJECT
public:
    explicit AurBackend(QObject *parent = nullptr);
    ~AurBackend() override;

    QString name() const override { return QStringLiteral("AUR"); }
    bool available() const override { return m_pk->available(); }
    QString unavailableReason() const override;
    void listInstalled() override { }                        // PackageKitBackend lists them ("foreign")
    void start(Operation op, const QString &id, const QString &package, const QString &) override;
    void cancel(const QString &id) override;
    void answer(const QString &id, bool yes) override;
    bool launch(const QString &desktopId) override { return m_pk->launch(desktopId); }

    // The review: {id, package, update, repo: [names], choices: [{dep, options, chosen}],
    //   bases: [{base, names, version, maintainer, dependency, warnings, known, files: [{name, state, note, lines, diff}]}]}
    // A line is one character that says what it is (' ', '+', '-', '@') and its text.
    void consent(const QString &id, bool yes);
    void choose(const QString &id, const QString &dep, const QString &package);

    AurClient *client() { return &m_client; }
    LogModel *log() { return &m_log; }
    QString logId() const { return m_logId; }                // whose log it is
    QString builtMaintainer(const QString &base) const;      // when it was last installed from here

    static QStringList sandbox(const QString &work, const QStringList &command, bool network = true);
    static QString explain(const QStringList &log);          // why a build failed, for people

Q_SIGNALS:
    void review(const QString &id, const QVariantMap &sheet);   // empty: closed

private:
    struct File {
        QByteArray data;
        QString sha;
        bool exec = false;
    };
    struct Node {
        AurPackage meta;
        QString commit;
        pkg::Srcinfo info;
        QMap<QString, File> files;
        QMap<QString, QStringList> diffs;                    // of the files that changed since the last installation
        QStringList removed;
        bool known = false;                                  // installed from here before, so there is something to compare
        QStringList want;                                    // packages of it to install
        QStringList build, after;                            // bases to be installed / built before it
    };
    struct Need {
        QString dep, base;
        bool build = false;
    };
    struct Job {
        Operation op;
        QString id, package;
    };
    enum class Ask { None, Tools, Review, Keys, Conflicts, PackageKit };
    using Done = std::function<void(int code, const QByteArray &out, const QByteArray &err)>;

    void next();
    void begin();
    void resolve();
    void askRepositories(const Need &n);
    void askAur(const Need &n);
    void fetch(const AurPackage &meta, const Need &n);
    void readTree(Node node, const Need &n);
    void compare(Node node, const Need &n);
    void diffNext(std::shared_ptr<Node> node, QStringList paths, QMap<QString, QString> old, const Need &n);
    void added(const Node &node, const Need &n);
    bool take(Node &node, const Need &n);                    // the package of this base that answers the need
    void want(Node &node, const QString &name);
    void showReview();
    void keys();
    void fetchKeys(QStringList missing);
    void repositories();
    void build(int index);
    void makepkg(int index);
    void collect(int index, QStringList files);
    void install();
    void conflicts();
    void installFiles(bool replace = false);                 // replace: the packages that are in its way were agreed to
    void installed();
    void withPackages(const QStringList &repoPackages, std::function<void()> then);
    void end(bool ok, const QString &error = QString());
    void ask(Ask what, const QVariantMap &sheet);
    void status(const QString &text);
    void run(const QString &program, const QStringList &args, Done done, const QByteArray &input = {}, bool logged = false);
    void git(const QString &base, const QStringList &args, Done done, const QByteArray &input = {});
    void logOutput(bool all);
    QString folder(const QString &base) const { return m_cache + u'/' + base; }
    QStringList missingKeys() const;
    QString listsHint() const;                               // when the package lists are old enough to matter

    PackageKitBackend *m_pk;                                 // this one's own: its answers belong to steps, not to the store
    AurClient m_client;
    LogModel m_log;
    QString m_logId;
    QString m_cache, m_data, m_pacman, m_pkexec, m_db;

    QList<Job> m_queue;
    bool m_busy = false;
    quint64 m_turn = 0;
    Ask m_ask = Ask::None;
    QPointer<QProcess> m_process;
    QPointer<QProcess> m_root;                               // pacman as root: it is never cut off
    bool m_rootStop = false;
    QByteArray m_rest;
    std::function<void()> m_then;                            // after the running PackageKit step

    QHash<QString, pkg::Package> m_installed;
    QMap<QString, Node> m_nodes;
    QList<Need> m_open;
    QStringList m_order, m_repo;
    QMap<QString, QStringList> m_options;                    // dependency -> the AUR packages that provide it
    QMap<QString, QString> m_chosen;
    int m_at = 0;
    QStringList m_files, m_builtNames;
    QList<pkg::Package> m_built;
};

} // namespace appstore
