#include "animation.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QPainter>
#include <QSettings>
#include <QStandardPaths>
#include <QtEndian>

#include <algorithm>
#include <array>

using namespace Qt::StringLiterals;

static constexpr qint64 kMaxFile = 256 * 1024 * 1024, kMaxPixels = 64 * 1024 * 1024;   // the pixels are what Qt's own readers take (256 MB)

// ---------------------------------------------------------------- APNG
static quint32 number(const char *p) { return qFromBigEndian<quint32>(p); }

static void addChunk(QByteArray &out, const char *type, const QByteArray &data)
{
    static const auto table = [] {
        std::array<quint32, 256> t{};
        for (quint32 i = 0; i < 256; ++i) {
            quint32 c = i;
            for (int k = 0; k < 8; ++k) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    char n[4];
    qToBigEndian(quint32(data.size()), n);
    out.append(n, 4);
    const qsizetype from = out.size();
    out.append(type, 4).append(data);
    quint32 crc = 0xffffffffu;
    for (qsizetype i = from; i < out.size(); ++i) crc = table[(crc ^ uchar(out.at(i))) & 0xff] ^ (crc >> 8);
    qToBigEndian(crc ^ 0xffffffffu, n);
    out.append(n, 4);
}

static const QByteArray kSignature("\x89PNG\r\n\x1a\n", 8);

int Apng::pictures(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.read(8) != kSignature) return 0;
    // acTL stands before the first IDAT
    while (true) {
        const QByteArray head = f.read(8);
        if (head.size() < 8 || head.endsWith("IDAT") || head.endsWith("IEND")) return 1;
        const quint32 size = number(head.constData());
        if (head.endsWith("acTL")) {
            Apng a;
            return a.open(path) ? std::max(1, a.count()) : 1;
        }
        if (!f.seek(f.pos() + size + 4)) return 1;
    }
}

bool Apng::open(const QString &path)
{
    QFile f(path);
    return f.size() <= kMaxFile && f.open(QIODevice::ReadOnly) && read(f.readAll());
}

bool Apng::read(const QByteArray &bytes)
{
    *this = {};
    if (!bytes.startsWith(kSignature)) return false;
    bool animated = false, pictures = false;
    for (qsizetype at = 8; at + 12 <= bytes.size();) {
        const qsizetype size = number(bytes.constData() + at), data = at + 8;
        if (size > bytes.size() - data - 4) break;   // cut off: what came before still plays
        const QByteArrayView type(bytes.constData() + at + 4, 4);
        const char *d = bytes.constData() + data;
        if (type == "IHDR" && size == 13) {
            m_header = bytes.mid(data, size);
            m_size = QSize(int(std::min(number(d), 0x7fffffffu)), int(std::min(number(d + 4), 0x7fffffffu)));
        } else if (type == "acTL" && size >= 8) {
            animated = true;
            m_plays = int(std::min(number(d + 4), 0x7fffffffu));
        } else if (type == "fcTL" && size >= 26) {
            const quint32 w = number(d + 4), h = number(d + 8), x = number(d + 12), y = number(d + 16);
            // never outside the picture, which also keeps the sums below small
            if (!w || !h || w > quint32(m_size.width()) || h > quint32(m_size.height()) || x > quint32(m_size.width()) - w || y > quint32(m_size.height()) - h) break;
            const int part = qFromBigEndian<quint16>(d + 20), whole = qFromBigEndian<quint16>(d + 22);
            m_frames.append({QRect(int(x), int(y), int(w), int(h)), part * 1000 / (whole ? whole : 100), uchar(d[24]), uchar(d[25]), {}});
        } else if (type == "IDAT") {
            pictures = true;
            if (!m_frames.isEmpty()) m_frames.last().data.append({data, size});   // else the still picture isn't part of the animation
        } else if (type == "fdAT" && size > 4) {
            if (!m_frames.isEmpty()) m_frames.last().data.append({data + 4, size - 4});
        } else if (type == "IEND") {
            break;
        } else if (!pictures) {
            addChunk(m_extra, type.data(), bytes.mid(data, size));   // palette, transparency, colour space
        }
        at = data + size + 4;
    }
    m_frames.removeIf([](const Frame &f) { return f.data.isEmpty(); });
    if (!animated || m_header.isEmpty() || m_frames.isEmpty() || qint64(m_size.width()) * m_size.height() > kMaxPixels) {
        *this = {};
        return false;
    }
    m_bytes = bytes;
    return true;
}

void Apng::rewind()
{
    m_next = 0;
    m_canvas = {};
}

QImage Apng::next()
{
    if (m_next >= m_frames.size()) return {};
    const Frame &f = m_frames.at(m_next);
    QByteArray png = kSignature, header = m_header, data;
    qToBigEndian(quint32(f.rect.width()), header.data());
    qToBigEndian(quint32(f.rect.height()), header.data() + 4);
    addChunk(png, "IHDR", header);
    png += m_extra;
    for (const Part &p : f.data) data += QByteArrayView(m_bytes).sliced(p.at, p.size);
    addChunk(png, "IDAT", data);
    addChunk(png, "IEND", {});
    const QImage part = QImage::fromData(png, "PNG");
    if (part.isNull()) return {};
    if (m_canvas.isNull()) {
        m_canvas = QImage(m_size, QImage::Format_ARGB32_Premultiplied);
        if (m_canvas.isNull()) return {};
        m_canvas.fill(Qt::transparent);
    }
    const QImage before = f.dispose == 2 && m_next > 0 ? m_canvas.copy() : QImage();
    {
        QPainter p(&m_canvas);
        p.setCompositionMode(f.blend == 1 ? QPainter::CompositionMode_SourceOver : QPainter::CompositionMode_Source);
        p.drawImage(f.rect.topLeft(), part);
    }
    const QImage out = m_canvas.copy();
    if (!before.isNull()) {
        m_canvas = before;
    } else if (f.dispose) {                       // 1 = cleared; "previous" of the first picture counts as that too
        QPainter p(&m_canvas);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(f.rect, Qt::transparent);
    }
    m_delay = f.delay;
    ++m_next;
    return out;
}

// ---------------------------------------------------------------- playing
Animation::Animation(QObject *parent)
    : QObject(parent)
{
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &Animation::step);
}

int Animation::pictures(const QString &path)
{
    if (const int n = Apng::pictures(path)) return n;
    QImageReader r(path);
    r.setDecideFormatFromContent(true);
    return r.canRead() && r.supportsAnimation() ? std::max(1, r.imageCount()) : 1;
}

bool Animation::start()
{
    m_shown = 0;
    if (m_apng) {
        m_apng->rewind();
        return true;
    }
    m_reader = std::make_unique<QImageReader>(m_path);
    m_reader->setDecideFormatFromContent(true);
    return m_reader->canRead();
}

void Animation::play(const QString &path)
{
    stop();
    if (pictures(path) < 2) return;
    m_path = path;
    if (Apng::pictures(path) > 1) {
        m_apng = std::make_unique<Apng>();
        if (!m_apng->open(path)) return stop();
        m_left = m_apng->plays() == 0 ? -1 : m_apng->plays() - 1;
    }
    if (!start()) return stop();
    if (m_reader) m_left = m_reader->loopCount();   // times after the first, -1 = for ever
    step();
}

void Animation::stop()
{
    m_timer.stop();
    m_reader.reset();
    m_apng.reset();
}

void Animation::step()
{
    QImage im = m_apng ? m_apng->next() : m_reader->read();
    if (im.isNull()) {
        // the end, or a broken picture: the last one stays when it has played as often as the file says
        if (m_shown < 2 || m_left == 0) return stop();
        if (m_left > 0) --m_left;
        if (!start()) return stop();
        im = m_apng ? m_apng->next() : m_reader->read();
        if (im.isNull()) return stop();
    }
    ++m_shown;
    const int delay = m_apng ? m_apng->delay() : m_reader->nextImageDelay();
    m_timer.start(delay <= 10 ? 100 : delay);     // "as fast as you can" means this in every browser
    Q_EMIT frame(im);                             // last: whoever gets it may stop
}

// ---------------------------------------------------------------- the setting
static QString confFile() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/shelf/shell.conf"_s; }

static bool readAllowed()
{
    const QSettings s(confFile(), QSettings::IniFormat);
    return s.value(u"Accessibility/autoPlayImages"_s, true).toBool() && !s.value(u"Accessibility/reduceMotion"_s, false).toBool();
}

AnimationSetting::AnimationSetting(QObject *parent)
    : QObject(parent), m_allowed(readAllowed())
{
    m_soon.setSingleShot(true);
    m_soon.setInterval(80);
    const QString dir = QFileInfo(confFile()).path();
    QDir().mkpath(dir);
    auto *watch = new QFileSystemWatcher({dir}, this);   // the file is replaced, so its folder is watched
    connect(watch, &QFileSystemWatcher::directoryChanged, &m_soon, qOverload<>(&QTimer::start));
    connect(&m_soon, &QTimer::timeout, this, [this] {
        if (readAllowed() == m_allowed) return;
        m_allowed = !m_allowed;
        Q_EMIT changed();
    });
}
