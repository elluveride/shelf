#include "desktopfiles.h"
#include "launch.h"
#include "alerts.h"

#include <QClipboard>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDir>
#include <QSet>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>

using namespace Qt::StringLiterals;

namespace
{
bool present(const QString &path)   // a dangling link is a file too
{
    const QFileInfo fi(path);
    return fi.exists() || fi.isSymLink();
}

// rename that can never replace anything; 0 or errno
int moveNoReplace(const QString &from, const QString &to)
{
    const QByteArray a = QFile::encodeName(from), b = QFile::encodeName(to);
    if (::renameat2(AT_FDCWD, a.constData(), AT_FDCWD, b.constData(), RENAME_NOREPLACE) == 0)
        return 0;
    if (errno != EINVAL && errno != ENOSYS)
        return errno;
    if (present(to))   // a filesystem without RENAME_NOREPLACE
        return EEXIST;
    return ::rename(a.constData(), b.constData()) == 0 ? 0 : errno;
}

QString why(int err) { return QString::fromLocal8Bit(std::strerror(err)) + u'.'; }

QString freeName(const QString &dir, const QString &name, const QString &suffix)   // suffix " copy" or ""
{
    qsizetype dot = QFileInfo(dir + u'/' + name).isDir() ? -1 : name.lastIndexOf(u'.');
    if (dot <= 0)
        dot = name.size();
    QString base = name.left(dot);
    const QString ext = name.mid(dot);
    static const QRegularExpression copyTail(u" copy( \\d+)?$"_s), numberTail(u" \\d+$"_s);
    if (const auto m = (suffix.isEmpty() ? numberTail : copyTail).match(base); m.hasMatch() && m.capturedStart() > 0)
        base.chop(m.capturedLength());
    base += suffix;
    for (int n = suffix.isEmpty() ? 2 : 1;; ++n) {
        const QString cand = base + (n == 1 ? QString() : u' ' + QString::number(n)) + ext;
        if (!present(dir + u'/' + cand))
            return cand;
    }
}

QString homeTrash()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/Trash"_s;
}

// a top-level item of the home Trash: its .trashinfo file, else ""
QString trashInfoOf(const QString &path)
{
    const QFileInfo fi(path);
    return QDir::cleanPath(fi.absolutePath()) == QDir::cleanPath(homeTrash() + u"/files"_s)
        ? homeTrash() + u"/info/"_s + fi.fileName() + u".trashinfo"_s : QString();
}

QString originalName(const QString &path)   // trashed as "a.2.txt" because of another "a.txt": its own name again
{
    const QString info = trashInfoOf(path);
    QFile f(info);
    if (!info.isEmpty() && f.open(QIODevice::ReadOnly)) {
        for (const QByteArray &line : f.readAll().split('\n'))
            if (line.startsWith("Path="))
                if (const QString n = QUrl::fromPercentEncoding(line.mid(5)).section(u'/', -1); !n.isEmpty() && n != u"." && n != u"..")
                    return n;
    }
    return QFileInfo(path).fileName();
}
}

struct DesktopFiles::Batch {
    QStringList files, done;
    QString dir, always;   // the "Apply to All" answer
    bool copy = false, ok = true;
    UndoOp moved, copied;
    QList<QPair<QString, QString>> failed;   // title, reason
};

DesktopFiles::DesktopFiles(QObject *parent)
    : DesktopFiles(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation), parent)
{
    setSpotsFile(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/shelf/desktop-icons.json"_s);
}

DesktopFiles::DesktopFiles(const QString &dir, QObject *parent)
    : QObject(parent), m_dir(QDir::cleanPath(dir))
{
}

DesktopFiles *DesktopFiles::create(QQmlEngine *, QJSEngine *)
{
    static auto *instance = [] {
        auto *d = new DesktopFiles(nullptr);
        d->setAsker([](const QVariantMap &prompt, Reply reply) { Alerts::instance()->ask(prompt, std::move(reply)); });
        return d;
    }();
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

void DesktopFiles::message(const QString &title, const QString &info)
{
    qWarning("desktop: %s %s", qPrintable(title), qPrintable(info));
    if (m_ask)
        m_ask({{u"title"_s, title}, {u"info"_s, info}, {u"icon"_s, u"finder"_s},
               {u"buttons"_s, QVariantList{QVariantMap{{u"id"_s, u"ok"_s}, {u"text"_s, tr("OK")}, {u"default"_s, true}, {u"cancel"_s, true}}}}},
              [](const QString &, bool) {});
}

QString DesktopFiles::newFolder()
{
    if (!QDir().mkpath(m_dir)) {
        message(tr("The folder couldn\u2019t be created."), tr("The Desktop folder can\u2019t be written to."));
        return {};
    }
    for (int n = 1; n < 1000; ++n) {
        const QString path = m_dir + u'/' + (n == 1 ? tr("untitled folder") : tr("untitled folder %1").arg(n));
        if (present(path))
            continue;
        if (QDir().mkdir(path)) {
            push({tr("Undo New Folder"), true, {{QString(), path}}});
            return path;
        }
        message(tr("The folder couldn\u2019t be created."), tr("The Desktop folder can\u2019t be written to."));
        break;
    }
    return {};
}

QString DesktopFiles::rename(const QString &path, const QString &typed)
{
    const QFileInfo from(path);
    const QString name = typed.trimmed(), dir = from.absolutePath();
    if (name.isEmpty() || typed == from.fileName() || name == from.fileName())
        return path;   // Finder keeps the old name
    if (!present(path)) {
        message(tr("The item \u201c%1\u201d can\u2019t be found.").arg(from.fileName()));
        return {};
    }
    if (name.contains(u'/') || name == u"." || name == u"..") {
        message(tr("The name \u201c%1\u201d can\u2019t be used.").arg(name), tr("Try a name without slashes."));
        return {};
    }
    if (name.startsWith(u'.') && !from.fileName().startsWith(u'.')) {   // it would vanish from the desktop
        message(tr("You can\u2019t use a name that begins with a dot \u201c.\u201d."), tr("Files with such names are hidden."));
        return {};
    }
    const QString to = dir + u'/' + name;
    if (const int err = moveNoReplace(path, to)) {
        if (err == EEXIST)
            message(tr("The name \u201c%1\u201d is already taken.").arg(name), tr("Please choose a different name."));
        else if (err == ENAMETOOLONG)
            message(tr("The name is too long."), tr("Try a shorter name."));
        else
            message(tr("\u201c%1\u201d couldn\u2019t be renamed.").arg(from.fileName()), why(err));
        return {};
    }
    if (m_spots.contains(from.fileName()))   // it stays where it is
        setSpots({{name, m_spots.value(from.fileName())}});
    push({tr("Undo Rename"), false, {{path, to}}});
    return to;
}

// ---- drops
bool DesktopFiles::canBring(const QStringList &urls) const
{
    for (const QString &u : urls)
        if (QUrl(u).isLocalFile())
            return true;
    return false;
}

bool DesktopFiles::allHere(const QStringList &urls) const
{
    for (const QString &u : urls)
        if (QDir::cleanPath(QFileInfo(QUrl(u).toLocalFile()).absolutePath()) != m_dir)
            return false;
    return !urls.isEmpty();
}

void DesktopFiles::bring(const QStringList &urls, bool copy, const QString &into)
{
    auto b = std::make_shared<Batch>();
    b->dir = into.isEmpty() ? m_dir : QDir::cleanPath(into);
    b->copy = copy;
    const QString dest = QFileInfo(b->dir).canonicalFilePath().isEmpty() ? b->dir : QFileInfo(b->dir).canonicalFilePath();
    QSet<QString> seen;
    for (const QString &u : urls) {
        const QString f = QUrl(u).toLocalFile();
        if (f.isEmpty())
            continue;
        const QString path = QDir::cleanPath(f), parent = QFileInfo(path).absolutePath();
        if (!copy && (parent == b->dir || QFileInfo(parent).canonicalFilePath() == dest))
            continue;   // already here
        const QFileInfo fi(path);
        if (fi.isDir() && !fi.isSymLink() && QString(dest + u'/').startsWith(fi.canonicalFilePath() + u'/')) {
            if (path != b->dir)
                message(tr("The item \u201c%1\u201d can\u2019t be put inside itself.").arg(fi.fileName()));
            continue;
        }
        if (!seen.contains(path)) {
            seen.insert(path);
            b->files << path;
        }
    }
    if (b->files.isEmpty())
        return;
    if (!QDir().mkpath(b->dir)) {
        message(tr("The items can\u2019t be put in \u201c%1\u201d.").arg(QFileInfo(b->dir).fileName()));
        return;
    }
    b->moved.label = tr("Undo Move");
    b->copied.label = tr("Undo Copy");
    b->copied.created = true;
    step(b);
}

// One item per turn of the event loop: called from each other, step() and place() used up the stack after a few
// thousand files, and the desktop stood still meanwhile.
void DesktopFiles::step(const std::shared_ptr<Batch> &b)
{
    QMetaObject::invokeMethod(this, [this, b] { next(b); }, Qt::QueuedConnection);
}

void DesktopFiles::next(const std::shared_ptr<Batch> &b)
{
    if (b->files.isEmpty())
        return finish(b);
    const QString from = b->files.takeFirst();
    const QFileInfo src(from);
    if (!present(from)) {
        b->ok = false;
        b->failed.append({tr("The item \u201c%1\u201d can\u2019t be found.").arg(src.fileName()), QString()});
        return step(b);
    }
    if (QDir::cleanPath(src.absolutePath()) == b->dir)   // Option-drag in place: a duplicate
        return place(b, from, b->dir + u'/' + freeName(b->dir, src.fileName(), u" copy"_s));
    const QString name = originalName(from), to = b->dir + u'/' + name;
    if (!present(to))
        return place(b, from, to);

    // the item in the way holds the one being dropped: replacing it would throw both away
    const bool holdsSource = src.canonicalFilePath().startsWith(QFileInfo(to).canonicalFilePath() + u'/')
        || (!QFileInfo(to).isSymLink() && src.canonicalFilePath() == QFileInfo(to).canonicalFilePath());   // or is that very item, by way of a link
    auto decide = [this, b, from, to, name, holdsSource](const QString &choice) {
        if (choice == u"keepBoth")
            place(b, from, b->dir + u'/' + freeName(b->dir, name, QString()));
        else if (choice == u"replace" && !holdsSource) {
            QString inTrash;
            if (!QFile::moveToTrash(to, &inTrash)) {
                b->ok = false;
                message(tr("\u201c%1\u201d couldn\u2019t be replaced.").arg(name), tr("The existing item can\u2019t be moved to the Trash."));
                return finish(b);
            }
            Q_EMIT trashed();
            place(b, from, to, inTrash);
        } else if (choice == u"skip")
            step(b);
        else {   // Stop
            b->ok = false;
            finish(b);
        }
    };
    if (!b->always.isEmpty() && !(b->always == u"replace" && holdsSource))
        return decide(b->always);
    if (!m_ask) {   // nobody to ask: leave both alone
        b->ok = false;
        return step(b);
    }
    QVariantList buttons;
    if (!holdsSource)
        buttons << QVariantMap{{u"id"_s, u"replace"_s}, {u"text"_s, tr("Replace")}};
    buttons << QVariantMap{{u"id"_s, u"keepBoth"_s}, {u"text"_s, tr("Keep Both")}, {u"default"_s, true}};
    if (!b->files.isEmpty())
        buttons << QVariantMap{{u"id"_s, u"skip"_s}, {u"text"_s, tr("Skip")}};
    buttons << QVariantMap{{u"id"_s, u"stop"_s}, {u"text"_s, tr("Stop")}, {u"cancel"_s, true}};
    m_ask({{u"title"_s, tr("An item named \u201c%1\u201d already exists in this location.").arg(name)},
           {u"info"_s, holdsSource ? tr("Do you want to keep both items?")
                : b->copy ? tr("Do you want to replace it with the one you\u2019re copying? The older one goes to the Trash.")
                          : tr("Do you want to replace it with the one you\u2019re moving? The older one goes to the Trash.")},
           {u"icon"_s, u"finder"_s}, {u"buttons"_s, buttons}, {u"applyToAll"_s, !b->files.isEmpty()}},
          [b, decide](const QString &choice, bool all) {
              if (all)
                  b->always = choice;   // before the next item asks
              decide(choice);
          });
}

// `replaced`: where the item that was at `to` is in the Trash. It goes back when the new one can't take its place.
void DesktopFiles::place(const std::shared_ptr<Batch> &b, const QString &from, const QString &to, const QString &replaced)
{
    auto putBack = [replaced, to] {
        if (replaced.isEmpty())
            return;
        const QString info = trashInfoOf(replaced);
        if (!moveNoReplace(replaced, to) && !info.isEmpty())
            QFile::remove(info);
    };
    const QString name = QFileInfo(from).fileName();
    if (!b->copy) {
        const QString info = trashInfoOf(from);
        const int err = moveNoReplace(from, to);
        if (!err) {
            if (!replaced.isEmpty())
                b->moved.pairs.append({to, replaced});
            if (!info.isEmpty())
                QFile::remove(info);   // it left the Trash
            else
                b->moved.pairs.append({from, to});
            b->done << to;
            return step(b);
        }
        if (err != EXDEV) {
            b->ok = false;
            putBack();
            b->failed.append({tr("\u201c%1\u201d couldn\u2019t be moved.").arg(name), why(err)});
            return step(b);
        }
    }
    // Copy (another volume, or Option): under a hidden name first, so a half-written file never looks finished
    const QString part = QFileInfo(to).absolutePath() + u"/.shelf-copy-"_s + QUuid::createUuid().toString(QUuid::Id128);
    auto *p = new QProcess(this);
    p->setStandardInputFile(QProcess::nullDevice());
    auto end = [this, b, p, part, to, name, replaced, putBack](bool ok) {
        p->deleteLater();
        QString error = QString::fromLocal8Bit(p->readAllStandardError()).trimmed().section(u'\n', -1);
        int err = 0;
        if (ok && (err = moveNoReplace(part, to))) {
            ok = false;
            error = why(err);
        }
        if (ok) {
            if (!replaced.isEmpty())
                b->moved.pairs.append({to, replaced});
            b->copied.pairs.append({QString(), to});
            b->done << to;
        } else {
            b->ok = false;
            const QFileInfo fi(part);   // our own unfinished copy
            fi.isDir() && !fi.isSymLink() ? QDir(part).removeRecursively() : QFile::remove(part);
            putBack();
            b->failed.append({tr("\u201c%1\u201d couldn\u2019t be copied.").arg(name), error.section(u": "_s, -1)});
        }
        step(b);
    };
    connect(p, &QProcess::finished, this, [end](int code, QProcess::ExitStatus s) { end(code == 0 && s == QProcess::NormalExit); });
    connect(p, &QProcess::errorOccurred, this, [end](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) end(false); });
    p->start(u"cp"_s, {u"-a"_s, u"-T"_s, u"--reflink=auto"_s, u"--"_s, from, part});
}

void DesktopFiles::finish(const std::shared_ptr<Batch> &b)
{
    push(b->moved);
    push(b->copied);   // undone first: a copy that replaced something makes room for it again
    if (b->failed.size() == 1)
        message(b->failed.first().first, b->failed.first().second);
    else if (!b->failed.isEmpty())   // one alert, however many there are
        message(tr("%1 items couldn\u2019t be moved or copied.").arg(b->failed.size()), b->failed.first().first + u' ' + b->failed.first().second);
    Q_EMIT brought(b->done, b->ok);
}

void DesktopFiles::copy(const QStringList &urls) const
{
    if (urls.isEmpty())
        return;
    auto *m = new QMimeData;
    m->setUrls(QUrl::fromStringList(urls));
    QGuiApplication::clipboard()->setMimeData(m);
}

void DesktopFiles::paste()
{
    if (const QMimeData *m = QGuiApplication::clipboard()->mimeData(); m && m->hasUrls())
        bring(QUrl::toStringList(m->urls()), true);
}

// ---- Trash and undo
void DesktopFiles::trash(const QStringList &urls)
{
    UndoOp op{tr("Undo Move to Trash"), false, {}};
    QStringList failed;
    for (const QString &u : urls) {
        const QString file = QUrl(u).toLocalFile();
        QString to;
        if (file.isEmpty() || !trashInfoOf(file).isEmpty())
            continue;   // in the Trash already
        if (QFile::moveToTrash(file, &to))
            op.pairs.append({file, to});
        else if (present(file))
            failed << QFileInfo(file).fileName();
    }
    if (!op.pairs.isEmpty())
        Q_EMIT trashed();
    push(op);
    if (!failed.isEmpty())
        message(failed.size() == 1 ? tr("\u201c%1\u201d couldn\u2019t be moved to the Trash.").arg(failed.first())
                                   : tr("%1 items couldn\u2019t be moved to the Trash.").arg(failed.size()),
                tr("Nothing was deleted."));
}

void DesktopFiles::push(const UndoOp &op)
{
    if (op.pairs.isEmpty())
        return;
    m_undo.append(op);
    while (m_undo.size() > 50)
        m_undo.removeFirst();
    Q_EMIT undoChanged();
}

void DesktopFiles::undo()
{
    if (m_undo.isEmpty())
        return;
    const UndoOp op = m_undo.takeLast();
    Q_EMIT undoChanged();
    QStringList failed;
    for (auto it = op.pairs.crbegin(); it != op.pairs.crend(); ++it) {
        const auto &[from, to] = *it;
        if (op.created) {   // copies and new folders go to the Trash, like in Finder
            if (present(to) && !QFile::moveToTrash(to))
                failed << QFileInfo(to).fileName();
            continue;
        }
        const QString info = trashInfoOf(to);
        if (moveNoReplace(to, from))
            failed << QFileInfo(from).fileName();
        else if (!info.isEmpty())
            QFile::remove(info);
    }
    if (!failed.isEmpty())
        message(tr("\u201c%1\u201d couldn\u2019t be put back.").arg(failed.first()), tr("The item was moved, or another one has its name now."));
}

// ---- icon positions
void DesktopFiles::setSpotsFile(const QString &path)
{
    m_spotsFile = path;
    QFile f(path);
    if (f.open(QIODevice::ReadOnly))
        m_spots = QJsonDocument::fromJson(f.readAll()).object().value(u"spots"_s).toObject().toVariantMap();
    Q_EMIT spotsChanged();
}

void DesktopFiles::setSpots(const QVariantMap &changes)
{
    QVariantMap next = m_spots;
    for (auto it = changes.cbegin(); it != changes.cend(); ++it)
        next.insert(it.key(), it.value());
    if (next.size() > 1000)   // names of files long gone
        next.removeIf([this](const std::pair<const QString &, QVariant &> &e) { return !present(m_dir + u'/' + e.first); });
    if (next == m_spots)
        return;
    m_spots = next;
    if (!m_spotsFile.isEmpty() && QDir().mkpath(QFileInfo(m_spotsFile).absolutePath())) {
        QSaveFile f(m_spotsFile);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(QJsonDocument(QJsonObject{{u"version"_s, 1}, {u"spots"_s, QJsonObject::fromVariantMap(m_spots)}}).toJson());
            f.commit();
        }
    }
    Q_EMIT spotsChanged();
}

// ---- other apps
void DesktopFiles::quickLook(const QStringList &urls, int index) const
{
    auto m = QDBusMessage::createMethodCall(u"org.shelf.QuickLook1"_s, u"/QuickLook"_s, u"org.shelf.QuickLook1"_s, u"Show"_s);
    m << urls << index;
    QDBusConnection::sessionBus().asyncCall(m);
}

void DesktopFiles::getInfo(const QStringList &urls) const
{
    // a running Finder takes it over D-Bus; otherwise this one shows only the info windows
    Launch::detached(u"shelf-finder"_s, QStringList{u"--info"_s} + urls);
}

QVariantMap DesktopFiles::dragData(const QStringList &urls) const
{
    QVariantMap data{{QStringLiteral("text/uri-list"), QString(urls.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n"))}};
    if (!(QGuiApplication::keyboardModifiers() & (Qt::AltModifier | Qt::ControlModifier)))
        data.insert(QStringLiteral("application/x-shelf-move"), QStringLiteral("1"));
    return data;
}

bool DesktopFiles::dropCopies(int proposedAction, const QStringList &formats) const
{
    return m_dragging ? proposedAction == Qt::CopyAction : !formats.contains(QStringLiteral("application/x-shelf-move"));
}
