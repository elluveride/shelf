#include "iconchooser.h"
#include "icons.h"
#include "../../common/fileurls.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QTimer>

#include <cstring>
#include <memory>

#include <sys/resource.h>

using namespace Qt::StringLiterals;
using ShelfKit::Icons;

QString IconChooser::s_reader;
int IconChooser::s_patience = 15000;

IconChooser::IconChooser(QObject *parent) : QObject(parent)
{
    connect(ShelfKit::IconWatcher::instance(), &ShelfKit::IconWatcher::changed, this, [this] { ++m_revision; Q_EMIT revisionChanged(); });
}

IconChooser::~IconChooser() = default;

// main() comes here before anything else: `shelf-settings --read-picture <picture> <png>`; the exit code is an Icons::Picture
int IconChooser::readPicture(int argc, char *argv[])
{
    const auto limit = [](auto what, rlim_t most) {
        const rlimit l{most, most};
        setrlimit(what, &l);
    };
    limit(RLIMIT_AS, 3ull << 30);
    limit(RLIMIT_CPU, 10);
    limit(RLIMIT_CORE, 0);
    limit(RLIMIT_FSIZE, 64 << 20);
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qunsetenv("QT_QPA_GENERIC_PLUGINS");
    QGuiApplication app(argc, argv);   // an SVG may have letters
    const QStringList args = app.arguments();
    return args.size() == 4 ? int(Icons::readPicture(args.at(2), args.at(3))) : int(Icons::Picture::Missing);
}

void IconChooser::setProblem(const QString &text)
{
    if (m_problem == text)
        return;
    m_problem = text;
    Q_EMIT problemChanged();
}

void IconChooser::done(const QString &problem)
{
    m_busy = false;
    Q_EMIT busyChanged();
    setProblem(problem);
}

void IconChooser::findSets()
{
    QPointer<IconChooser> self(this);
    QThreadPool::globalInstance()->start([self] {
        QVariantList out{QVariantMap{{u"value"_s, QString()}, {u"text"_s, tr("Shelf (Default)")}}};
        for (const Icons::Set &s : Icons::sets())
            out << QVariantMap{{u"value"_s, s.id}, {u"text"_s, s.title}};
        QMetaObject::invokeMethod(qApp, [self, out] {
            if (self && self->m_sets != out) {
                self->m_sets = out;
                Q_EMIT self->setsChanged();
            }
        });
    });
}

void IconChooser::findNames(const QString &set)
{
    m_asked = set;
    m_names.clear();
    Q_EMIT namesChanged();
    QPointer<IconChooser> self(this);
    QThreadPool::globalInstance()->start([self, set] {
        const QStringList names = Icons::namesOf(set);
        QMetaObject::invokeMethod(qApp, [self, set, names] {
            if (self && self->m_asked == set) {
                self->m_names = names;
                Q_EMIT self->namesChanged();
            }
        });
    });
}

void IconChooser::choose(const QString &icon, const QUrl &picture)
{
    if (!picture.isLocalFile()) {
        setProblem(tr("Only a file on this computer can be used."));
        return;
    }
    read(icon, picture.toLocalFile());
}

void IconChooser::chooseDropped(const QString &icon, const QList<QUrl> &urls, const QString &own)
{
    choose(icon, QUrl(FileUrls::dropped(urls, own).value(0)));
}

void IconChooser::chooseFromSet(const QString &icon, const QString &set, const QString &name)
{
    read(icon, Icons::fileOf(set, name));
}

void IconChooser::read(const QString &icon, const QString &file)
{
    if (m_busy || icon.isEmpty())
        return;
    auto dir = std::make_shared<QTemporaryDir>();
    if (!dir->isValid()) {
        setProblem(tr("The picture couldn\u2019t be saved."));
        return;
    }
    m_busy = true;
    Q_EMIT busyChanged();
    setProblem({});
    const QString png = dir->filePath(u"icon.png"_s);
    auto *p = new QProcess(this);
    p->setStandardOutputFile(QProcess::nullDevice());
    p->setStandardErrorFile(QProcess::nullDevice());
    auto *late = new QTimer(p);
    late->setSingleShot(true);
    connect(late, &QTimer::timeout, p, &QProcess::kill);
    connect(p, &QProcess::errorOccurred, this, [this, p, dir](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;                                    // finished() follows
        p->deleteLater();
        done(tr("The picture couldn\u2019t be read."));
    });
    connect(p, &QProcess::finished, this, [this, p, dir, png, icon](int code, QProcess::ExitStatus status) {
        p->deleteLater();
        if (status != QProcess::NormalExit) {
            done(tr("The picture couldn\u2019t be read. It may be damaged."));
            return;
        }
        switch (Icons::Picture(code)) {
        case Icons::Picture::Fine:
            done(Icons::setOwn(icon, png, asIs(icon)) ? QString() : tr("The picture couldn\u2019t be saved."));
            return;
        case Icons::Picture::Missing: done(tr("The picture isn\u2019t there any more.")); return;
        case Icons::Picture::TooBig: done(tr("The picture is too big.")); return;
        case Icons::Picture::Other: done(tr("Only PNG and SVG pictures can be used.")); return;
        case Icons::Picture::Unsafe: done(tr("This SVG is damaged, too complex or uses other files.")); return;
        case Icons::Picture::Empty: done(tr("There is nothing to see in this picture.")); return;
        default: done(tr("The picture couldn\u2019t be read. It may be damaged.")); return;
        }
    });
    p->start(s_reader.isEmpty() ? QCoreApplication::applicationFilePath() : s_reader, {u"--read-picture"_s, file, png});
    late->start(s_patience);
}

void IconChooser::useOriginal(const QString &icon)
{
    Icons::forgetOwn(icon);
    setProblem({});
}

void IconChooser::setAsIs(const QString &icon, bool asIs) { Icons::setAsIs(icon, asIs); }
bool IconChooser::own(const QString &icon) const { return Icons::own(icon) != Icons::Own::No; }
bool IconChooser::asIs(const QString &icon) const { return Icons::own(icon) == Icons::Own::AsIs; }
