#include "files.h"
#include "link.h"
#include "notes.h"
#include "protocol.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QStandardPaths>
#include <QUrl>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/xattr.h>
#include <unistd.h>

#include <algorithm>

using namespace Qt::StringLiterals;
using phone::limits;

static constexpr qint64 kSpare = 256LL * 1024 * 1024;   // a full disk hurts more than a missing picture
static const QString kPart = u".shelf-phone-"_s;

static bool writeAll(int fd, QByteArrayView data)
{
    while (!data.isEmpty()) {
        const ssize_t n = ::write(fd, data.data(), size_t(data.size()));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false;
        data = data.sliced(n);
    }
    return true;
}

static qint64 stampOf(const struct stat &s)
{
    return qint64(s.st_mtim.tv_sec) * 1000000000 + s.st_mtim.tv_nsec;
}

Files::Files(PhoneLink *link, Notes *notes, const QString &folder, QObject *parent)
    : QObject(parent), m_link(link), m_notes(notes), m_folder(folder)
{
    m_time.start();
    m_clock.setInterval(1000);
    connect(&m_clock, &QTimer::timeout, this, &Files::look);
    m_news.setSingleShot(true);
    m_news.setInterval(200);
    connect(&m_news, &QTimer::timeout, this, &Files::changed);
    connect(link, &PhoneLink::drained, this, &Files::pump);
    connect(notes, &Notes::chosen, this, [this](const QString &tag, const QString &action) {
        if (tag.startsWith(u"file-") && (action == u"accept" || action == u"decline"))
            answer(tag.sliced(5).toUInt(), action == u"accept");
    });
    // unfinished ones of a service that was killed
    QDirIterator old(this->folder(), {kPart + u"*.part"_s}, QDir::Files | QDir::Hidden | QDir::NoSymLinks);
    while (old.hasNext())
        QFile::remove(old.next());
}

Files::~Files()
{
    for (Moving &m : m_moving)
        release(m);
}

QString Files::folder() const
{
    return m_folder.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) : m_folder;
}

QString Files::size(qint64 bytes)
{
    return QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeSIFormat);
}

void Files::touched()
{
    if (!m_news.isActive())
        m_news.start();
    if (!m_moving.isEmpty() && !m_clock.isActive())
        m_clock.start();
}

QJsonArray Files::list() const
{
    QJsonArray out;
    for (auto it = m_moving.cbegin(); it != m_moving.cend(); ++it) {
        QJsonArray names;
        for (const Item &i : it->items.first(std::min<qsizetype>(3, it->items.size())))
            names.append(i.name);
        out.append(QJsonObject{{u"id"_s, qint64(it.key())}, {u"out"_s, it->out}, {u"names"_s, names}, {u"count"_s, qint64(it->items.size())},
                               {u"done"_s, it->before + (it->out ? it->told : it->at)}, {u"total"_s, it->total},
                               {u"state"_s, it->paused ? u"paused"_s : it->agreed ? u"moving"_s : it->out ? u"waiting"_s : u"asking"_s}});
    }
    return out;
}

void Files::release(Moving &m)
{
    for (Item &i : m.items)
        if (i.fd >= 0)
            ::close(std::exchange(i.fd, -1));
    if (m.fd >= 0)
        ::close(std::exchange(m.fd, -1));
    if (!m.part.isEmpty())
        ::unlink(m.part.constData());
    m.part.clear();
    delete std::exchange(m.hash, nullptr);
}

// ---------------------------------------------------------------- coming in
void Files::offered(const QJsonObject &f)
{
    const quint32 id = quint32(f[u"id"].toInt());
    Moving m;
    m.scan = f[u"for"] == u"scan"_s && m_scanAsked.isValid() && m_scanAsked.elapsed() < 600000;
    bool sane = true;
    for (const QJsonValue v : f[u"files"].toArray()) {
        Item i{phone::safeName(v[u"name"].toString()), {}, qint64(v[u"size"].toDouble())};
        m.total += i.size;
        sane = sane && m.total <= (1LL << 50);
        m.items << i;
    }
    const auto waiting = std::count_if(m_moving.cbegin(), m_moving.cend(), [](const Moving &o) { return !o.out; });
    if (!sane || waiting >= limits().fileOffers) {
        m_link->say(u"file.stop"_s, {{u"id"_s, qint64(id)}, {u"why"_s, u"declined"_s}});
        return;
    }
    m.until = m_time.elapsed() + limits().fileAskSeconds * 1000;
    const qsizetype count = m.items.size();
    const QString first = m.items.constFirst().name, all = size(m.total);
    const bool scan = m.scan;
    m_moving.insert(id, m);
    touched();
    if (scan) {
        m_scanAsked.invalidate();
        answer(id, true);
        return;
    }
    m_notes->tell(u"file-%1"_s.arg(id), count == 1 ? tr("“%1” would like to share a file").arg(m_phone) : tr("“%1” would like to share %2 files").arg(m_phone).arg(count),
                  count == 1 ? tr("%1, %2").arg(first, all) : tr("%1 and %2 more, %3").arg(first).arg(count - 1).arg(all),
                  {u"accept"_s, tr("Accept"), u"decline"_s, tr("Decline")}, u"phone"_s, true);
}

bool Files::answer(quint32 id, bool yes)
{
    const auto it = m_moving.find(id);
    if (it == m_moving.end() || it->out || it->agreed)
        return false;
    m_notes->withdraw(u"file-%1"_s.arg(id));
    if (!yes) {
        over(id, u"declined"_s, true);
        return true;
    }
    struct statvfs disk{};
    QDir().mkpath(folder());
    if (::statvfs(QFile::encodeName(folder()).constData(), &disk) != 0 || qint64(disk.f_bavail) * qint64(disk.f_frsize) < it->total + kSpare || !open(*it)) {
        m_notes->tell(u"files"_s, tr("The files couldn't be received"), tr("There isn't enough room in Downloads for %1, or the folder can't be written.").arg(size(it->total)), {}, u"phone"_s);
        over(id, u"space"_s, true);
        return false;
    }
    it->agreed = true;
    it->until = 0;
    touched();
    return m_link->say(u"file.answer"_s, {{u"id"_s, qint64(id)}, {u"file"_s, 0}, {u"at"_s, 0}});
}

bool Files::open(Moving &m)
{
    m.part = QFile::encodeName(folder() + u'/' + kPart + QString::fromLatin1(phone::random(8).toHex()) + u".part"_s);
    m.fd = ::open(m.part.constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (m.fd < 0)
        m.part.clear();
    delete m.hash;
    m.hash = new QCryptographicHash(QCryptographicHash::Sha256);
    m.at = m.told = 0;
    return m.fd >= 0;
}

bool Files::keep(Moving &m)
{
    const QString name = m.items[m.file].name;
    const QByteArray from = "phone:" + QUrl::toPercentEncoding(m_phone);
    ::fsetxattr(m.fd, "user.xdg.origin.url", from.constData(), size_t(from.size()), 0);   // as a browser marks a download
    const mode_t mask = ::umask(0);
    ::umask(mask);
    if (::fchmod(m.fd, 0666 & ~mask) != 0 || ::fsync(m.fd) != 0)   // never executable, whatever it is
        return false;
    ::close(std::exchange(m.fd, -1));
    const qsizetype dot = name.lastIndexOf(u'.');
    const QString stem = dot > 0 ? name.first(dot) : name, end = dot > 0 ? name.sliced(dot) : QString();
    for (int n = 1; n < 10000; ++n) {
        const QString as = n == 1 ? name : u"%1 %2%3"_s.arg(stem).arg(n).arg(end);
        const QByteArray path = QFile::encodeName(folder() + u'/' + as);
        // in one step, and never over anything: link() where the file system doesn't know the flag
        if (::renameat2(AT_FDCWD, m.part.constData(), AT_FDCWD, path.constData(), RENAME_NOREPLACE) == 0
            || ((errno == EINVAL || errno == ENOSYS) && ::link(m.part.constData(), path.constData()) == 0 && ::unlink(m.part.constData()) == 0)) {
            m.part.clear();
            m.kept << as;
            return true;
        }
        if (errno != EEXIST)
            return false;
    }
    return false;
}

bool Files::data(const QByteArray &payload)
{
    QByteArrayView bytes;
    const auto h = phone::takeFileHead(payload, bytes);
    if (!h)
        return false;
    const auto it = m_moving.find(h->offer);
    if (h->offer % 2 != 0)
        return false;   // one of ours: the phone sends nothing for those
    if (it == m_moving.end()) {   // still on its way when it was stopped
        m_stray += bytes.size();
        return m_stray <= limits().fileWindow;
    }
    Moving &m = *it;
    if (!m.agreed || m.paused || m.fd < 0 || h->file != m.file || qint64(h->at) != m.at || m.at + bytes.size() > m.items[m.file].size)
        return false;
    if (!writeAll(m.fd, bytes)) {
        m_notes->tell(u"files"_s, tr("The files couldn't be received"), tr("Writing to Downloads failed. Is the disk full?"), {}, u"phone"_s);
        over(h->offer, u"space"_s, true);
        return true;
    }
    m.hash->addData(bytes);
    m.at += bytes.size();
    if (m.at - m.told >= limits().fileWindow / 4 && m.at < m.items[m.file].size) {
        m.told = m.at;
        m_link->say(u"file.got"_s, {{u"id"_s, qint64(h->offer)}, {u"file"_s, m.file}, {u"at"_s, m.at}});
    }
    touched();
    return true;
}

// ---------------------------------------------------------------- going out
QString Files::send(const QStringList &paths)
{
    if (!m_link->connected())
        return u"gone"_s;
    if (paths.isEmpty())
        return u"none"_s;
    if (paths.size() > 100)
        return u"many"_s;
    if (std::count_if(m_moving.cbegin(), m_moving.cend(), [](const Moving &o) { return o.out; }) >= limits().fileOffers)
        return u"busy"_s;
    Moving m;
    m.out = true;
    QString why;
    QJsonArray files;
    for (const QString &path : paths) {
        struct stat s{};
        Item i;
        i.fd = QDir::isAbsolutePath(path) ? ::open(QFile::encodeName(path).constData(), O_RDONLY | O_NONBLOCK | O_NOCTTY | O_CLOEXEC) : -1;   // a pipe must not hold us up
        if (i.fd < 0 || ::fstat(i.fd, &s) != 0)
            why = u"unreadable"_s;
        else if (S_ISDIR(s.st_mode))
            why = u"folder"_s;
        else if (!S_ISREG(s.st_mode))
            why = u"unreadable"_s;
        i.name = QFileInfo(path).fileName().left(255);
        i.size = s.st_size;
        i.stamp = stampOf(s);
        m.total += i.size;
        m.items << i;
        if (!why.isEmpty()) {
            release(m);
            return why;
        }
        files.append(QJsonObject{{u"name"_s, i.name}, {u"size"_s, i.size}});
    }
    quint32 id;
    do {
        id = (qFromUnaligned<quint32>(phone::random(4).constData()) & 0x7fffffff) | 1;   // ours are odd
    } while (m_moving.contains(id));
    m.until = m_time.elapsed() + (limits().fileAskSeconds + 10) * 1000;
    if (!m_link->say(u"file.offer"_s, {{u"id"_s, qint64(id)}, {u"for"_s, u"files"_s}, {u"files"_s, files}})) {
        release(m);
        return u"busy"_s;
    }
    m_moving.insert(id, m);
    touched();
    return {};
}

void Files::pump()
{
    QList<quint32> changed;
    bool more = true;
    while (more && m_link->roomForData()) {   // a piece of each in turn
        more = false;
        for (auto it = m_moving.begin(); it != m_moving.end() && m_link->roomForData(); ++it) {
            Moving &m = *it;
            if (!m.out || !m.agreed || m.paused || m.ended || changed.contains(it.key()))
                continue;
            Item &i = m.items[m.file];
            if (m.at < i.size) {
                const qint64 want = std::min<qint64>({limits().fileChunk, i.size - m.at, limits().fileWindow - (m.at - m.told)});
                if (want <= 0)
                    continue;
                QByteArray piece(want, Qt::Uninitialized);
                const ssize_t got = ::pread(i.fd, piece.data(), size_t(want), m.at);
                if (got <= 0) {
                    changed << it.key();
                    continue;
                }
                piece.truncate(got);
                if (!m.hash)
                    m.hash = new QCryptographicHash(QCryptographicHash::Sha256);
                if (m.at + got > m.hashed) {   // after a break the phone may begin a little earlier
                    m.hash->addData(QByteArrayView(piece).sliced(m.hashed - m.at));
                    m.hashed = m.at + got;
                }
                m_link->sendData(phone::fileFrame({it.key(), quint16(m.file), quint64(m.at)}, piece));
                m.at += got;
                more = true;
            }
            if (m.at == i.size) {
                struct stat s{};
                if (::fstat(i.fd, &s) != 0 || s.st_size != i.size || stampOf(s) != i.stamp) {
                    changed << it.key();
                    continue;
                }
                if (!m.hash)
                    m.hash = new QCryptographicHash(QCryptographicHash::Sha256);
                if (!m_link->say(u"file.end"_s, {{u"id"_s, qint64(it.key())}, {u"file"_s, m.file}, {u"hash"_s, phone::text64(m.hash->result())}}))
                    continue;
                m.ended = true;   // the next one begins when the phone has this one
            }
        }
    }
    for (quint32 id : std::as_const(changed)) {
        m_notes->tell(u"files"_s, tr("The files weren't sent"), tr("A file changed while it was being sent."), {}, u"phone"_s);
        over(id, u"changed"_s, true);
    }
}

// ---------------------------------------------------------------- both
bool Files::hear(const QString &name, const QJsonObject &f)
{
    const quint32 id = quint32(f[u"id"].toInt());
    const int file = f[u"file"].toInt();
    const qint64 at = qint64(f[u"at"].toDouble());
    const auto it = m_moving.find(id);
    const bool known = it != m_moving.end(), ours = id % 2 == 1;
    if (name == u"file.offer") {
        if (ours || known || f[u"files"].toArray().isEmpty())
            return false;
        offered(f);
        return true;
    }
    if (name == u"file.stop") {
        if (known) {
            const bool talk = it->out || it->agreed;
            const QString why = f[u"why"].toString();
            m_notes->withdraw(u"file-%1"_s.arg(id));
            if (talk)
                m_notes->tell(u"files"_s, it->out ? tr("The files weren't sent") : tr("The files didn't arrive"),
                              why == u"declined" ? tr("“%1” declined.").arg(m_phone) : why == u"space" ? tr("There isn't enough room on the phone.")
                              : why == u"timeout" ? tr("Nobody answered on the phone.") : tr("The phone stopped it."), {}, u"phone"_s);
            over(id, {}, false);
        }
        return true;
    }
    if (ours) {   // file.answer, file.got
        if (!known)
            return true;
        Moving &m = *it;
        if (name == u"file.answer") {
            // the beginning, or after a break the place up to where it has everything. Never beyond what was sent
            if (m.agreed && !m.paused)
                return false;
            if (file != m.file || at > m.hashed) {
                // it has the whole file, but we never heard: the next one
                if (!(m.agreed && m.ended && file == m.file + 1 && at == 0 && file < m.items.size()))
                    return false;
                m.before += m.items[m.file].size;
                m.file = file;
                m.hashed = 0;
                delete std::exchange(m.hash, nullptr);
            }
            m.agreed = true;
            m.paused = m.ended = false;
            m.at = m.told = at;
            m.until = 0;
            touched();
            pump();
        } else if (name == u"file.got") {
            if (m.paused && !(m.ended && file == m.file && at == m.items[file].size))
                return true;   // it goes on with file.answer; only "I have it all" ends it here
            m.paused = false;
            if (!m.agreed || file != m.file || at < m.told || at > m.at || (at == m.items[file].size && !m.ended))
                return false;
            m.told = at;
            if (m.ended && at == m.items[file].size) {
                m.before += at;
                m.at = m.told = m.hashed = 0;
                m.ended = false;
                delete std::exchange(m.hash, nullptr);
                ::close(std::exchange(m.items[m.file].fd, -1));
                if (++m.file == m.items.size()) {
                    m_notes->tell(u"files"_s, m.items.size() == 1 ? tr("“%1” was sent").arg(m.items[0].name) : tr("%1 files were sent").arg(m.items.size()), tr("To “%1”").arg(m_phone), {}, u"phone"_s);
                    over(id, {}, false);
                    return true;
                }
            }
            touched();
            pump();
        }
        return true;
    }
    if (name == u"file.end") {
        if (!known)
            return true;
        Moving &m = *it;
        if (!m.agreed || m.paused || file != m.file || m.at != m.items[file].size)
            return false;
        const auto hash = phone::data64(f[u"hash"].toString(), 32);
        if (!hash || *hash != m.hash->result()) {
            m_notes->tell(u"files"_s, tr("The files didn't arrive"), tr("“%1” was damaged on the way.").arg(m.items[file].name), {}, u"phone"_s);
            over(id, u"broken"_s, true);
            return true;
        }
        if (!keep(m)) {
            m_notes->tell(u"files"_s, tr("The files couldn't be received"), tr("Writing to Downloads failed. Is the disk full?"), {}, u"phone"_s);
            over(id, u"space"_s, true);
            return true;
        }
        m.before += m.at;
        const qint64 whole = m.at;
        if (++m.file == m.items.size()) {
            m_finished.insert(id, {file, whole});
            while (m_finished.size() > 16)
                m_finished.erase(m_finished.begin());
            m_notes->tell(u"files"_s, m.kept.size() == 1 ? tr("“%1” is in Downloads").arg(m.kept[0]) : tr("%1 files are in Downloads").arg(m.kept.size()), tr("From “%1”").arg(m_phone),
                          {u"default"_s, tr("Show in Finder")}, u"downloads"_s);
            over(id, {}, false);
        } else if (!open(m)) {
            over(id, u"space"_s, true);
            return true;
        }
        m_link->say(u"file.got"_s, {{u"id"_s, qint64(id)}, {u"file"_s, file}, {u"at"_s, whole}});
        touched();
        return true;
    }
    if (name == u"file.resume") {
        if (const auto done = m_finished.constFind(id); done != m_finished.cend()) {
            m_link->say(u"file.got"_s, {{u"id"_s, qint64(id)}, {u"file"_s, done->first}, {u"at"_s, done->second}});
        } else if (!known || !it->agreed) {
            over(id, u"unknown"_s, true);
        } else {
            it->paused = false;
            it->until = 0;
            it->told = it->at;
            m_link->say(u"file.answer"_s, {{u"id"_s, qint64(id)}, {u"file"_s, it->file}, {u"at"_s, it->at}});
            touched();
        }
    }
    return true;
}

void Files::stop(quint32 id)
{
    if (m_moving.contains(id))
        over(id, u"stopped"_s, true);
}

void Files::over(quint32 id, const QString &why, bool tell)
{
    m_notes->withdraw(u"file-%1"_s.arg(id));
    if (tell)
        m_link->say(u"file.stop"_s, {{u"id"_s, qint64(id)}, {u"why"_s, why}});
    if (const auto it = m_moving.find(id); it != m_moving.end()) {
        release(*it);
        m_moving.erase(it);
        m_stray = 0;
    }
    if (m_moving.isEmpty())
        m_clock.stop();
    touched();
}

void Files::look()
{
    const qint64 now = m_time.elapsed();
    for (const QList<quint32> ids = m_moving.keys(); quint32 id : ids) {
        const auto it = m_moving.constFind(id);
        if (it == m_moving.cend() || it->until == 0 || it->until > now)
            continue;
        if (it->paused)
            m_notes->tell(u"files"_s, it->out ? tr("The files weren't sent") : tr("The files didn't arrive"), tr("The phone was away for too long."), {}, u"phone"_s);
        over(id, u"timeout"_s, m_link->connected());
    }
}

void Files::left()
{
    for (const QList<quint32> ids = m_moving.keys(); quint32 id : ids) {
        Moving &m = m_moving[id];
        if (!m.agreed) {   // nobody said yes yet: the question is void
            over(id, {}, false);
            continue;
        }
        m.paused = true;
        m.until = m_time.elapsed() + limits().fileKeepSeconds * 1000;
    }
    m_stray = 0;
    touched();
}

void Files::arrived()
{
    for (auto it = m_moving.begin(); it != m_moving.end(); ++it)
        if (it->out && it->paused)
            m_link->say(u"file.resume"_s, {{u"id"_s, qint64(it.key())}});
}

void Files::clear()
{
    for (const QList<quint32> ids = m_moving.keys(); quint32 id : ids)
        over(id, u"stopped"_s, m_link->connected());
    m_finished.clear();
    m_scanAsked.invalidate();   // asked of this phone, not of the next one
}
