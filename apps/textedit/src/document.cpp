#include "document.h"
#include "rtf.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPlainTextDocumentLayout>
#include <QSaveFile>
#include <QScreen>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextOption>
#include <QUuid>

#include <algorithm>

using namespace Qt::StringLiterals;

static bool s_inPlace = true;
void Document::setAutosaveInPlace(bool on) { s_inPlace = on; }
bool Document::autosaveInPlace() { return s_inPlace; }

static QString privateDir(const QString &name)
{
    const QString dir = Document::stateDir() + u'/' + name;
    QDir().mkpath(dir);
    QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return dir;
}

static bool writePrivate(const QString &path, const QByteArray &data, QString *reason = nullptr)
{
    QSaveFile f(path);
    const bool ok = f.open(QIODevice::WriteOnly) && f.setPermissions(QFile::ReadOwner | QFile::WriteOwner) && f.write(data) == data.size() && f.commit();
    if (!ok && reason) *reason = f.errorString();
    return ok;
}

QString Document::stateDir()
{
    QString base = qEnvironmentVariable("XDG_STATE_HOME");
    if (base.isEmpty()) base = QDir::homePath() + u"/.local/state"_s;
    return base + u"/shelf/textedit"_s;
}

qreal Document::pointScale()
{
    const QScreen *s = QGuiApplication::primaryScreen();
    return 72.0 / (s ? s->logicalDotsPerInchY() : 96.0);
}

Document::Document(Kind kind, QObject *parent)
    : QObject(parent), m_kind(kind), m_text(new QTextDocument(this)), m_watcher(new QFileSystemWatcher(this))
{
    if (kind == Kind::Plain) m_text->setDocumentLayout(new QPlainTextDocumentLayout(m_text));
    // Here and not when a window shows it: Qt counts the margin as an edit, and a document that was only looked at
    // must never be saved over its file
    m_text->setUndoRedoEnabled(false);
    m_text->setDocumentMargin(kMargin);
    m_text->setIndentWidth(Rtf::kIndent);
    if (kind == Kind::Rich) {
        QTextOption o = m_text->defaultTextOption();
        o.setTabStopDistance(36);      // half an inch, as in every rich text file that names no other
        m_text->setDefaultTextOption(o);
    }
    m_text->setUndoRedoEnabled(true);
    m_text->setModified(false);
    m_pause.setSingleShot(true);
    m_pause.setInterval(2000);
    m_limit.setSingleShot(true);
    m_limit.setInterval(20000);
    m_disk.setSingleShot(true);
    m_disk.setInterval(250);
    connect(&m_pause, &QTimer::timeout, this, &Document::autosave);
    connect(&m_limit, &QTimer::timeout, this, &Document::autosave);
    connect(&m_disk, &QTimer::timeout, this, &Document::checkDisk);
    connect(m_watcher, &QFileSystemWatcher::fileChanged, &m_disk, qOverload<>(&QTimer::start));
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, &m_disk, qOverload<>(&QTimer::start));
    connect(m_text, &QTextDocument::contentsChanged, this, &Document::onEdited);
    connect(m_text, &QTextDocument::modificationChanged, this, &Document::stateChanged);
}

Document::~Document() = default;

QString Document::name() const
{
    if (!m_path.isEmpty()) return QFileInfo(m_path).fileName();
    return m_suggested.isEmpty() ? tr("Untitled") : m_suggested;
}

bool Document::edited() const { return m_text->isModified(); }
bool Document::isEmpty() const { return m_text->isEmpty(); }
bool Document::fileMissing() const { return !m_path.isEmpty() && !SafeSave::stamp(m_path).exists; }

void Document::onEdited()
{
    if (m_loading || !m_text->isModified()) return;
    m_pause.setInterval(m_text->characterCount() > kLargeFile ? 20000 : 2000);
    m_pause.start();
    if (!m_limit.isActive()) m_limit.start();
}

// ---------------------------------------------------------------- reading
bool Document::readFile(const QString &path, QByteArray *bytes, SafeSave::Stamp *stamp, QString *error) const
{
    const QFileInfo fi(path);
    if (!fi.exists()) { *error = tr("It doesn\u2019t exist."); return false; }
    if (fi.isDir()) { *error = tr("It\u2019s a folder."); return false; }
    if (!fi.isFile()) { *error = tr("It isn\u2019t a regular file."); return false; }   // a FIFO would block forever
    if (fi.size() > kMaxFile) { *error = tr("It\u2019s too large for TextEdit (over %1 MB).").arg(kMaxFile >> 20); return false; }
    // a file being written right now: until two looks at it agree
    for (int i = 0; i < 5; ++i) {
        *stamp = SafeSave::stamp(path);
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            *error = f.error() == QFileDevice::PermissionsError || !fi.isReadable() ? tr("You don\u2019t have permission to open it.") : f.errorString();
            return false;
        }
        *bytes = f.readAll();
        if (f.error() != QFileDevice::NoError) { *error = f.errorString(); return false; }
        if (SafeSave::stamp(path) == *stamp && bytes->size() == stamp->size) break;
    }
    return true;
}

void Document::loadedAll(const QByteArray &bytes, const TextCodec::Decoded &d)
{
    if (d.binary) {
        m_lockReason = tr("It isn\u2019t a text file, so changing it here could damage it.");
        return;
    }
    // The proof that saving gives every byte back
    bool lossless = false;
    const bool same = TextCodec::encode(m_text, m_format, &lossless) == bytes;
    if (!same || !lossless) m_lockReason = tr("It holds characters TextEdit can\u2019t write back unchanged.");
}

void Document::nextSlice()
{
    if (!m_rest) return;
    QElapsedTimer t;
    t.start();
    m_loading = true;
    QTextCursor c(m_text);
    c.movePosition(QTextCursor::End);
    while (m_rest->at < m_rest->text.text.size() && t.elapsed() < 25) {
        const QString part = m_rest->text.text.mid(m_rest->at, 64 << 10);
        c.insertText(part);
        m_rest->at += part.size();
    }
    const bool done = m_rest->at >= m_rest->text.text.size();
    if (done) {
        const std::unique_ptr<Rest> all = std::move(m_rest);
        TextCodec::markLineEndings(m_text, all->text);
        m_text->setUndoRedoEnabled(true);
        loadedAll(all->bytes, all->text);
        checkPermission();
        m_text->setModified(false);
    }
    m_loading = false;
    if (done) {
        Q_EMIT loaded();
        Q_EMIT stateChanged();
        m_disk.start();
    } else {
        QTimer::singleShot(0, this, &Document::nextSlice);
    }
}

void Document::checkPermission()
{
    if (m_lockReason.isEmpty() && !SafeSave::writable(m_path)) m_lockReason = tr("You don\u2019t have permission to change it.");
}

bool Document::take(const QByteArray &bytes, bool fresh, bool sliced)
{
    m_rest.reset();
    m_loading = true;
    m_lost.clear();
    m_lockReason.clear();
    if (m_kind == Kind::Rich) {
        QFont f;
        f.setFamilies({u"Helvetica"_s});
        f.setPointSizeF(12 * pointScale());
        m_text->setDefaultFont(f);
        const Rtf::Read r = bytes.isEmpty() ? Rtf::Read{true, {}} : Rtf::read(bytes, m_text, pointScale());
        if (bytes.isEmpty()) m_text->clear();
        if (!r.ok) {   // the caller falls back to showing the source
            m_loading = false;
            return false;
        }
        m_lost = r.lost;
    } else {
        const TextCodec::Decoded d = TextCodec::decode(bytes);
        m_format = d.format;
        m_text->setUndoRedoEnabled(false);
        if (sliced && d.text.size() > kSliced) {
            m_text->clear();
            m_rest = std::make_unique<Rest>(Rest{bytes, d, 0});
            QTimer::singleShot(0, this, &Document::nextSlice);
        } else {
            TextCodec::load(m_text, d);
            m_text->setUndoRedoEnabled(true);
            loadedAll(bytes, d);
        }
    }
    m_text->setModified(false);
    m_loading = false;
    if (fresh) m_asked = m_blocked = false;
    return true;
}

bool Document::open(const QString &path, QString *error)
{
    const QString file = QFileInfo(path).absoluteFilePath();
    QByteArray bytes;
    SafeSave::Stamp st;
    if (!readFile(file, &bytes, &st, error)) return false;
    Q_EMIT aboutToReload();
    if (!take(bytes, true, true)) {
        *error = tr("The rich text in it is damaged.");
        return false;
    }
    m_path = file;
    m_stamp = st;
    m_firstVersion.clear();
    if (!loading()) checkPermission();
    watch();
    Q_EMIT stateChanged();
    return true;
}

bool Document::reload(QString *error, bool keepEdits)
{
    QByteArray bytes;
    SafeSave::Stamp st;
    if (!readFile(m_path, &bytes, &st, error)) return false;
    if (keepEdits) {
        Saved problem = Saved::Ok;
        const QByteArray mine = contents(&problem);
        if (problem != Saved::Ok || keepAside(mine).isEmpty()) {
            *error = tr("Your changes couldn\u2019t be kept aside first.");
            return false;
        }
    }
    Q_EMIT aboutToReload();
    if (!take(bytes, true, true)) {
        *error = tr("The rich text in it is damaged.");
        return false;
    }
    m_stamp = st;
    if (!loading()) checkPermission();
    m_pause.stop();
    m_limit.stop();
    discardRecovery();
    watch();
    Q_EMIT reloaded();
    Q_EMIT stateChanged();
    return true;
}

// ---------------------------------------------------------------- the file changing under us
void Document::watch()
{
    if (!m_watcher->files().isEmpty()) m_watcher->removePaths(m_watcher->files());
    if (!m_watcher->directories().isEmpty()) m_watcher->removePaths(m_watcher->directories());
    if (m_path.isEmpty()) return;
    const QString real = SafeSave::resolve(m_path);
    m_watcher->addPath(QFileInfo(real).absolutePath());   // programs that save by renaming
    if (QFileInfo::exists(real)) m_watcher->addPath(real);
}

void Document::checkDisk()
{
    if (m_path.isEmpty() || loading()) return;   // looked at again when it is all here
    const SafeSave::Stamp now = SafeSave::stamp(m_path);
    if (now == m_stamp) return;
    watch();
    if (!now.exists) return;       // deleted or renamed: the next save asks
    if (!edited()) {
        // nothing of the user's is at stake: show what's there now, like TextEdit
        QString error;
        reload(&error, false);
        return;
    }
    if (!m_blocked) {
        m_blocked = true;
        writeRecovery();
        m_asked = true;
        Q_EMIT needsAttention(Saved::Conflict);
    }
}

// ---------------------------------------------------------------- writing
QByteArray Document::contents(Saved *problem)
{
    *problem = Saved::Ok;
    if (m_kind == Kind::Plain) {
        bool lossless = true;
        const QByteArray bytes = TextCodec::encode(m_text, m_format, &lossless);
        if (!lossless) *problem = Saved::Encoding;
        return bytes;
    }
    const QByteArray bytes = Rtf::write(m_text, pointScale());
    // read it back before it replaces anything
    QTextDocument check;
    const Rtf::Read r = Rtf::read(bytes, &check, pointScale());
    if (!r.ok || !r.lost.isEmpty() || Rtf::outline(&check) != Rtf::outline(m_text) || Rtf::pictures(&check) != Rtf::pictures(m_text)) {
        m_reason = tr("The text couldn\u2019t be turned into a rich text file without changing it.");
        *problem = Saved::Failed;
    }
    return bytes;
}

// Earlier contents of the file, for File > Revert To and for what "Save Anyway" writes over
QString Document::keepAside(const QByteArray &bytes)
{
    const QString key = QString::fromLatin1(QCryptographicHash::hash(m_path.toUtf8(), QCryptographicHash::Sha1).toHex().first(16));
    const QString dir = privateDir(u"versions/"_s + key);
    QFile::setPermissions(stateDir() + u"/versions"_s, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    QString name = QFileInfo(m_path).fileName();   // with the time in front it must still be a name the disk takes
    while (QFile::encodeName(name).size() > 200) name.remove(0, name.at(0).isHighSurrogate() ? 2 : 1);
    QString file;
    for (qint64 t = QDateTime::currentMSecsSinceEpoch();; ++t) {
        file = dir + u'/' + QString::number(t) + u'-' + name;
        if (!QFileInfo::exists(file)) break;
    }
    if (!writePrivate(file, bytes)) return {};
    // the last ten of each file, for a month
    const QFileInfoList all = QDir(dir).entryInfoList(QDir::Files, QDir::Name | QDir::Reversed);
    for (qsizetype i = 0; i < all.size(); ++i)
        if (const QString p = all.at(i).absoluteFilePath(); p != file && p != m_firstVersion
            && (i >= 10 || all.at(i).lastModified().daysTo(QDateTime::currentDateTime()) > 30))
            QFile::remove(p);
    return file;
}

bool Document::keepVersion(const QByteArray &bytes)
{
    if (!m_firstVersion.isEmpty()) return true;
    m_firstVersion = keepAside(bytes);
    return !m_firstVersion.isEmpty();
}

Document::Saved Document::finish(const SafeSave::Outcome &o, const QString &path)
{
    if (o.result == SafeSave::Result::Conflict) return Saved::Conflict;
    if (o.result == SafeSave::Result::Failed) {
        m_reason = o.reason;
        return Saved::Failed;
    }
    m_path = path;
    m_stamp = o.stamp;
    m_suggested.clear();
    m_lockReason.clear();
    m_asked = m_blocked = false;
    m_pause.stop();
    m_limit.stop();
    m_text->setModified(false);
    discardRecovery();
    watch();
    Q_EMIT stateChanged();
    return Saved::Ok;
}

Document::Saved Document::save(bool force)
{
    if (m_path.isEmpty()) return Saved::NeedsPath;
    if (locked() || loading()) return Saved::Locked;
    if (!m_lost.isEmpty() && !force) return Saved::WouldLose;
    Saved problem;
    const QByteArray bytes = contents(&problem);
    if (problem != Saved::Ok) return problem;
    SafeSave::Stamp expected = m_stamp;
    const SafeSave::Stamp now = SafeSave::stamp(m_path);
    if (now != m_stamp || (now.exists && m_firstVersion.isEmpty()) || (force && now.exists)) {
        QByteArray there;
        QString error;
        SafeSave::Stamp st;
        if (now.exists && !readFile(m_path, &there, &st, &error)) { m_reason = error; return Saved::Failed; }
        if (now.exists && now != m_stamp && there == bytes) return finish({SafeSave::Result::Ok, 0, {}, st, {}}, m_path);   // the same text already
        if (now != m_stamp) {
            if (!force) return Saved::Conflict;
            if (now.exists && keepAside(there).isEmpty()) {
                m_reason = tr("The other version couldn\u2019t be kept aside first.");
                return Saved::Failed;
            }
            expected = now.exists ? st : now;
        } else {
            keepVersion(there);
        }
    }
    return finish(SafeSave::write(m_path, bytes, expected, privateDir(u"backup"_s)), m_path);
}

Document::Saved Document::saveAs(const QString &path, const SafeSave::Stamp &expected)
{
    if (loading()) return Saved::Locked;
    Saved problem;
    const QByteArray bytes = contents(&problem);
    if (problem != Saved::Ok) return problem;
    const QString file = QFileInfo(path).absoluteFilePath();
    const Saved s = finish(SafeSave::write(file, bytes, expected, privateDir(u"backup"_s)), file);
    if (s == Saved::Ok) {
        m_lost.clear();        // this file never had it
        m_firstVersion.clear();
    }
    return s;
}

Document::Saved Document::moveTo(const QString &path)
{
    if (m_path.isEmpty()) return Saved::NeedsPath;
    if (loading()) return Saved::Locked;
    const QString file = QFileInfo(path).absoluteFilePath();
    const bool known = SafeSave::stamp(m_path) == m_stamp;   // else another program's version is there, and that stays to be asked about
    const SafeSave::Outcome o = SafeSave::move(m_path, file);
    if (o.result == SafeSave::Result::Conflict) return Saved::Conflict;
    if (!o) {
        m_reason = o.reason;
        return Saved::Failed;
    }
    if (known) m_stamp = o.stamp;
    movedTo(file);
    return Saved::Ok;
}

void Document::movedTo(const QString &path)
{
    m_path = path;
    if (!m_recovery.isEmpty()) writeRecovery();              // it names the file
    watch();
    m_disk.start();
    Q_EMIT stateChanged();
}

bool Document::savesInPlace() const
{
    return s_inPlace && !m_path.isEmpty() && !locked() && m_lost.isEmpty() && !m_blocked && m_text->characterCount() <= kLargeFile;
}

void Document::autosave()
{
    m_pause.stop();
    m_limit.stop();
    if (!edited()) return;
    if (savesInPlace()) {
        const Saved s = save();
        if (s == Saved::Ok) return;
        writeRecovery();
        if (!m_asked) {   // once; File > Save and closing ask again
            m_asked = true;
            m_blocked = s == Saved::Conflict;
            Q_EMIT needsAttention(s);
        }
        return;
    }
    writeRecovery();
}

bool Document::revertToOpened()
{
    QFile f(m_firstVersion);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray bytes = f.readAll();
    QTextCursor c(m_text);
    if (m_kind == Kind::Plain) {
        const TextCodec::Decoded d = TextCodec::decode(bytes);
        c.beginEditBlock();
        c.select(QTextCursor::Document);
        c.insertText(d.text);
        c.endEditBlock();
        for (const auto &[line, eol] : d.otherEols) m_text->findBlockByNumber(line).setUserState(eol);
        return true;
    }
    QTextDocument old;
    if (!Rtf::read(bytes, &old, pointScale()).ok) return false;
    QTextCursor all(&old);
    all.select(QTextCursor::Document);
    c.beginEditBlock();
    c.select(QTextCursor::Document);
    c.insertFragment(all.selection());
    c.endEditBlock();
    return true;
}

// ---------------------------------------------------------------- recovery
void Document::writeRecovery()
{
    if (isEmpty() && m_path.isEmpty()) { discardRecovery(); return; }
    if (m_recovery.isEmpty()) m_recovery = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString base = privateDir(u"recovery"_s) + u'/' + m_recovery;
    // always UTF-8 or RTF: a character the file's encoding lacks must survive too
    TextCodec::Format f = m_format;
    f.encoding = TextCodec::Encoding::Utf8;
    bool lossless = true;
    QByteArray bytes = m_kind == Kind::Rich ? Rtf::write(m_text, pointScale()) : TextCodec::encode(m_text, f, &lossless);
    if (!lossless) bytes = m_text->toRawText().replace(QChar(0x2029), u'\n').toUtf8();
    const QJsonObject meta{{u"path"_s, m_path}, {u"name"_s, m_suggested}, {u"rich"_s, m_kind == Kind::Rich}, {u"encoding"_s, int(m_format.encoding)},
        {u"bom"_s, m_format.bom}, {u"eol"_s, int(m_format.eol)}, {u"exists"_s, m_stamp.exists}, {u"device"_s, QString::number(m_stamp.device)},
        {u"inode"_s, QString::number(m_stamp.inode)}, {u"size"_s, QString::number(m_stamp.size)}, {u"mtime"_s, QString::number(m_stamp.mtimeNs)},
        {u"lost"_s, m_lost.join(u'\n')}};
    QString reason;
    if (!writePrivate(base + u".data"_s, bytes, &reason) || !writePrivate(base + u".json"_s, QJsonDocument(meta).toJson(), &reason))
        Q_EMIT recoveryFailed(reason);
}

void Document::discardRecovery()
{
    if (m_recovery.isEmpty()) return;
    const QString base = stateDir() + u"/recovery/"_s + m_recovery;
    QFile::remove(base + u".json"_s);
    QFile::remove(base + u".data"_s);
    m_recovery.clear();
}

QStringList Document::recoverable()
{
    QStringList ids;
    for (const QFileInfo &fi : QDir(stateDir() + u"/recovery"_s).entryInfoList({u"*.json"_s}, QDir::Files, QDir::Time | QDir::Reversed))
        if (QFileInfo::exists(fi.path() + u'/' + fi.completeBaseName() + u".data"_s)) ids.append(fi.completeBaseName());
    return ids;
}

Document *Document::recover(const QString &id, QObject *parent)
{
    const QString base = stateDir() + u"/recovery/"_s + id;
    QFile json(base + u".json"_s), data(base + u".data"_s);
    if (!json.open(QIODevice::ReadOnly) || !data.open(QIODevice::ReadOnly)) return nullptr;
    const QJsonObject m = QJsonDocument::fromJson(json.readAll()).object();
    auto *d = new Document(m.value(u"rich"_s).toBool() ? Kind::Rich : Kind::Plain, parent);
    if (!d->take(data.readAll(), true)) {
        delete d;
        return nullptr;
    }
    d->m_recovery = id;
    d->m_suggested = m.value(u"name"_s).toString();
    d->m_path = m.value(u"path"_s).toString();
    d->m_lost = m.value(u"lost"_s).toString().split(u'\n', Qt::SkipEmptyParts);
    d->m_format.encoding = TextCodec::Encoding(m.value(u"encoding"_s).toInt());
    d->m_format.bom = m.value(u"bom"_s).toBool();
    d->m_format.eol = TextCodec::Eol(m.value(u"eol"_s).toInt());
    d->m_lockReason.clear();
    const auto number = [&m](const QString &k) { return m.value(k).toString().toULongLong(); };
    d->m_stamp = {m.value(u"exists"_s).toBool(), number(u"device"_s), number(u"inode"_s), m.value(u"size"_s).toString().toLongLong(),
                  m.value(u"mtime"_s).toString().toLongLong()};
    d->m_text->setModified(true);
    if (!d->m_path.isEmpty()) {
        d->watch();
        d->m_disk.start();
    }
    return d;
}
