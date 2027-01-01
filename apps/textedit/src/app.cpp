#include "app.h"
#include "alert.h"
#include "document.h"
#include "editor.h"
#include "editorwindow.h"
#include "rtf.h"
#include "theme.h"

#include <KWindowSystem>

#include <QCheckBox>
#include <QDBusConnection>
#include <QDialog>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QWindow>

using namespace Qt::StringLiterals;
using namespace shelfui;

static App *s_app = nullptr;
App *App::instance() { return s_app; }

static QSettings settings()
{
    return QSettings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/shelf/textedit.conf"_s, QSettings::IniFormat);
}

App::App(QObject *parent) : QObject(parent)
{
    s_app = this;
    Document::setAutosaveInPlace(!settings().value(u"askToKeepChanges"_s, false).toBool());
    QDBusConnection::sessionBus().connect(u"org.kde.KWin"_s, u"/ShelfDecoration"_s, u"org.shelf.Decoration"_s, u"TitleClicked"_s, this, SLOT(titleClicked(QString,QString,double,bool)));
    QDBusConnection::sessionBus().connect(u"org.kde.KWin"_s, u"/ShelfDecoration"_s, u"org.shelf.Decoration"_s, u"TitleIcon"_s, this, SLOT(titleIcon(QString,QString,double,double,bool,bool)));
}

void App::titleClicked(const QString &windowClass, const QString &caption, double x, bool pathMenu)
{
    if (!windowClass.contains(QGuiApplication::desktopFileName())) return;
    for (EditorWindow *w : windows())
        if (w->isActiveWindow() && caption.startsWith(w->windowTitle())) {   // KWin counts windows with the same title: "a.txt <2>"
            w->titleClicked(int(x), pathMenu);
            return;
        }
}

void App::titleIcon(const QString &windowClass, const QString &caption, double x, double y, bool active, bool shown)
{
    if (!windowClass.contains(QGuiApplication::desktopFileName())) return;
    // The frame only knows its title. A window behind is meant if no other has the same: better no icon to drag than another file's
    QList<EditorWindow *> meant;
    for (EditorWindow *w : windows())
        if (caption.startsWith(w->windowTitle()) && (!active || w->isActiveWindow())) meant << w;
    for (EditorWindow *w : windows()) w->titleIcon(QPoint(qRound(x), qRound(y)), shown && meant.size() == 1 && meant.first() == w);
}

QStringList App::recent() const
{
    QStringList out;
    for (const QString &p : settings().value(u"recent"_s).toStringList())
        if (QFileInfo(p).isFile()) out.append(p);
    return out;
}

void App::noteRecent(const QString &path)
{
    if (path.isEmpty()) return;
    QSettings s = settings();
    QStringList l = s.value(u"recent"_s).toStringList();
    if (l.value(0) == path) return;
    l.removeAll(path);
    l.prepend(path);
    s.setValue(u"recent"_s, QStringList(l.mid(0, 10)));
    s.sync();
    Q_EMIT recentChanged();
}

void App::clearRecent()
{
    QSettings s = settings();
    s.remove(u"recent"_s);
    s.sync();
    Q_EMIT recentChanged();
}

bool App::newIsPlain() const { return settings().value(u"newDocumentsArePlain"_s, false).toBool(); }

bool App::rulerShown() const { return settings().value(u"ruler"_s, true).toBool(); }
void App::setRulerShown(bool on) { settings().setValue(u"ruler"_s, on); }

QList<EditorWindow *> App::windows() const
{
    QList<EditorWindow *> out;
    for (const auto &w : m_windows) if (w) out.append(w);
    return out;
}

void App::raise(EditorWindow *w)
{
    if (w->isMinimized()) w->showNormal();
    w->show();
    if (!m_token.isEmpty()) KWindowSystem::setCurrentXdgActivationToken(std::exchange(m_token, {}));
    w->raise();
    w->activateWindow();
    if (w->windowHandle()) KWindowSystem::activateWindow(w->windowHandle());
}

EditorWindow *App::show(Document *doc)
{
    auto *w = new EditorWindow(doc);
    m_windows.append(w);
    connect(w, &EditorWindow::gone, this, [this](EditorWindow *g) { m_windows.removeAll(g); });
    connect(w, &EditorWindow::newRequested, this, &App::newWindow);
    connect(w, &EditorWindow::openDocument, this, [this](Document *d) { show(d); });
    connect(w, &EditorWindow::newTabRequested, this, [this, w] { w->addTab(new Document(newIsPlain() ? Document::Kind::Plain : Document::Kind::Rich)); });
    connect(w, &EditorWindow::tabToNewWindow, this, [this](Document *d) { show(d); });
    connect(w, &EditorWindow::mergeRequested, this, [this, w] {
        for (EditorWindow *o : windows())
            if (o != w && !o->asking()) o->moveTabsTo(w);
    });
    connect(w, &EditorWindow::openPath, this, [this, w](const QString &p) { openPath(p, w); });
    connect(w, &EditorWindow::savedTo, this, &App::noteRecent);
    connect(w, &EditorWindow::settingsRequested, this, [this, w] { showSettings(w); });
    connect(w, &EditorWindow::openRequested, this, [this, w] {
        const QString dir = w->document()->path().isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) : QFileInfo(w->document()->path()).absolutePath();
        const QPointer<EditorWindow> from(w);
        const QStringList files = QFileDialog::getOpenFileNames(w, tr("Open"), dir);
        for (const QString &f : files) openPath(f, from);
    });
    raise(w);
    return w;
}

EditorWindow *App::newWindow() { return show(new Document(newIsPlain() ? Document::Kind::Plain : Document::Kind::Rich)); }

bool App::openPath(const QString &path, QWidget *from)
{
    const QString real = SafeSave::resolve(path);
    for (EditorWindow *w : windows()) {
        const QList<Document *> docs = w->documents();
        for (int i = 0; i < docs.size(); ++i)
            if (!docs.at(i)->path().isEmpty() && SafeSave::resolve(docs.at(i)->path()) == real) {
                w->setCurrentTab(i);
                raise(w);
                return true;
            }
    }
    // rich text by what is inside; an empty .rtf is a new one
    QFile f(path);
    const bool regular = QFileInfo(path).isFile();   // opening a FIFO to look would hang
    const QByteArray head = regular && f.open(QIODevice::ReadOnly) ? f.read(5) : QByteArray();
    const bool rich = Rtf::isRtf(head) || (regular && QFileInfo(path).size() == 0 && path.endsWith(u".rtf"_s, Qt::CaseInsensitive));
    f.close();
    auto doc = std::make_unique<Document>(rich ? Document::Kind::Rich : Document::Kind::Plain);
    QString error;
    if (!doc->open(path, &error)) {
        QWidget *over = from ? from : windows().value(0);
        if (!rich || (doc = std::make_unique<Document>(Document::Kind::Plain), !doc->open(path, &error))) {   // damaged rich text: its source
            Alert::show(over, tr("The document \u201c%1\u201d could not be opened.").arg(QFileInfo(path).fileName()), error);
            return false;
        }
    }
    noteRecent(doc->path());
    for (EditorWindow *w : windows())
        if (w->isUntouched() && !w->asking()) {
            w->setDocument(doc.release());
            raise(w);
            return true;
        }
    auto *in = qobject_cast<EditorWindow *>(from);
    if (!in) in = windows().value(windows().size() - 1);
    if (in && settings().value(u"openInTabs"_s, false).toBool()) {
        in->addTab(doc.release());
        raise(in);
    } else {
        show(doc.release());
    }
    return true;
}

void App::Open(const QStringList &paths, const QString &token)
{
    m_token = token;
    if (paths.isEmpty()) {
        const auto all = windows();
        all.isEmpty() ? void(newWindow()) : raise(all.last());
        return;
    }
    for (const QString &p : paths) openPath(p);
}

void App::restore()
{
    for (const QString &id : Document::recoverable())
        if (Document *d = Document::recover(id)) show(d);
}

void App::showSettings(QWidget *from)
{
    if (m_settings) { m_settings->raise(); m_settings->activateWindow(); return; }
    auto *d = new QDialog(from);
    m_settings = d;
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setWindowTitle(tr("TextEdit Settings"));
    d->setModal(false);
    auto *l = new QVBoxLayout(d);
    l->setContentsMargins(20, 18, 20, 20);
    l->setSpacing(10);
    QPalette p = d->palette();
    p.setColor(QPalette::Window, qc(theme().dark ? t::window_background_dark : t::window_background_light));
    p.setColor(QPalette::WindowText, theme().label);
    p.setColor(QPalette::Accent, theme().accent);
    p.setColor(QPalette::Highlight, theme().accent);
    d->setPalette(p);
    const auto box = [&](const QString &text, const QString &key, bool fallback, auto change) {
        auto *b = new QCheckBox(text);
        b->setFont(uiFont(13, QFont::Normal));
        b->setChecked(settings().value(key, fallback).toBool());
        connect(b, &QCheckBox::toggled, this, [key, change](bool on) { settings().setValue(key, on); change(on); });
        l->addWidget(b);
    };
    box(tr("New documents are plain text"), u"newDocumentsArePlain"_s, false, [](bool) {});
    box(tr("Open documents in tabs"), u"openInTabs"_s, false, [](bool) {});
    box(tr("Ask to keep changes when closing documents"), u"askToKeepChanges"_s, false, [](bool on) { Document::setAutosaveInPlace(!on); });
    d->setFixedSize(std::max(int(t::textedit_settingsWidth), d->sizeHint().width()), d->sizeHint().height());
    d->show();
}
