#include "signature.h"
#include "alert.h"
#include "framelessshadow.h"
#include "safesave.h"
#include "symbols.h"
#include "theme.h"

#include <QDir>
#include <QFile>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QStandardPaths>
#include <QShortcut>
#include <QUuid>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

using namespace Qt::StringLiterals;
using namespace shelfui;

static constexpr int kMostSignatures = 50, kMostPoints = 20000;
static constexpr qint64 kMostBytes = 4 << 20;

static QRectF boundsOf(const QList<QPolygonF> &strokes)
{
    QRectF r;
    bool first = true;
    for (const QPolygonF &s : strokes)
        for (const QPointF &p : s) {
            if (first) r = QRectF(p, QSizeF(0, 0));
            r.setLeft(std::min(r.left(), p.x()));
            r.setRight(std::max(r.right(), p.x()));
            r.setTop(std::min(r.top(), p.y()));
            r.setBottom(std::max(r.bottom(), p.y()));
            first = false;
        }
    return r;
}

qreal Signature::aspect() const { return std::clamp(boundsOf(strokes).right(), 0.05, 40.0); }

bool Signature::fromDrawing(const QList<QPolygonF> &drawn, Signature *out)
{
    const QRectF r = boundsOf(drawn);
    if (std::max(r.width(), r.height()) < 8) return false;   // a click, not a signature
    // a flat line still needs a box one can take hold of
    const qreal h = std::max(r.height(), r.width() / 12), top = r.center().y() - h / 2;
    out->strokes.clear();
    for (const QPolygonF &s : drawn) {
        QPolygonF q;
        for (const QPointF &p : s) q.append({(p.x() - r.left()) / h, (p.y() - top) / h});
        if (!q.isEmpty()) out->strokes.append(q);
    }
    return true;
}

void paintInk(QPainter &p, const QList<QPolygonF> &strokes, const QColor &color, qreal width)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    for (const QPolygonF &s : strokes) {
        if (s.isEmpty()) continue;
        if (s.size() == 1) { p.drawPoint(s.first()); continue; }
        QPainterPath path(s.first());
        for (int i = 1; i + 1 < s.size(); ++i) path.quadTo(s.at(i), (s.at(i) + s.at(i + 1)) / 2);
        path.lineTo(s.last());
        p.drawPath(path);
    }
    p.restore();
}

// ---------------------------------------------------------------- the file
QString SignatureStore::path()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/shelf/preview/signatures.json"_s;
}

QList<Signature> SignatureStore::load(bool *readable)
{
    QList<Signature> out;
    QFile f(path());
    if (readable) *readable = !QFileInfo::exists(f.fileName());
    if (f.size() > kMostBytes || !f.open(QIODevice::ReadOnly)) return out;
    const QJsonValue list = QJsonDocument::fromJson(f.readAll()).object().value(u"signatures"_s);
    if (readable) *readable = list.isArray();
    const QJsonArray all = list.toArray();
    for (const QJsonValue &v : all) {
        Signature s;
        s.id = v.toObject().value(u"id"_s).toString();
        int points = 0;
        bool good = !s.id.isEmpty();
        for (const QJsonValue &line : v.toObject().value(u"strokes"_s).toArray()) {
            QPolygonF q;
            const QJsonArray xy = line.toArray();
            for (int i = 0; i + 1 < xy.size() && good; i += 2) {
                const QPointF p(xy.at(i).toDouble(NAN), xy.at(i + 1).toDouble(NAN));
                good = std::abs(p.x()) < 100 && std::abs(p.y()) < 100 && ++points <= kMostPoints;   // false for NaN too
                q.append(p);
            }
            if (!q.isEmpty()) s.strokes.append(q);
        }
        if (good && !s.strokes.isEmpty() && out.size() < kMostSignatures) out.append(s);
    }
    return out;
}

bool SignatureStore::write(const QList<Signature> &all, QString *error)
{
    QJsonArray list;
    for (const Signature &s : all) {
        QJsonArray strokes;
        for (const QPolygonF &q : s.strokes) {
            QJsonArray xy;
            for (const QPointF &p : q) { xy.append(std::round(p.x() * 1e4) / 1e4); xy.append(std::round(p.y() * 1e4) / 1e4); }
            strokes.append(xy);
        }
        list.append(QJsonObject{{u"id"_s, s.id}, {u"strokes"_s, strokes}});
    }
    const auto encoded = [&list] { return QJsonDocument(QJsonObject{{u"version"_s, 1}, {u"signatures"_s, list}}).toJson(QJsonDocument::Compact); };
    QByteArray data = encoded();
    while (data.size() > kMostBytes && list.size() > 1) { list.removeFirst(); data = encoded(); }   // load() wouldn't take it back
    const QString to = path(), dir = QFileInfo(to).path();
    const auto failed = [&](int e) { if (error) *error = SafeSave::reasonFor(e, to); return false; };
    if (!QDir().mkpath(dir)) return failed(errno ? errno : EACCES);
    ::chmod(QFile::encodeName(dir).constData(), 0700);
    // private from its first byte, and complete before it takes the old one's place
    const QByteArray tmp = QFile::encodeName(to) + ".XXXXXX";
    QByteArray name = tmp;
    const int fd = ::mkostemp(name.data(), O_CLOEXEC);       // 0600
    if (fd < 0) return failed(errno);
    int e = 0;
    for (qsizetype done = 0; done < data.size() && !e;) {
        const ssize_t n = ::write(fd, data.constData() + done, size_t(data.size() - done));
        if (n > 0) done += n;
        else if (errno != EINTR) e = errno ? errno : EIO;
    }
    if (!e && ::fchmod(fd, 0600) != 0) e = errno;
    if (!e && ::fsync(fd) != 0) e = errno;
    if (::close(fd) != 0 && !e) e = errno;
    if (!e && ::rename(name.constData(), QFile::encodeName(to).constData()) != 0) e = errno;
    if (e) { ::unlink(name.constData()); return failed(e); }
    return true;
}

bool SignatureStore::add(Signature signature, QString *error)
{
    // a file this can't read is moved aside, never written over
    bool readable = false;
    QList<Signature> all = load(&readable);
    if (!readable) {
        const QByteArray now = QFile::encodeName(path()), aside = now + ".damaged-" + QUuid::createUuid().toByteArray(QUuid::WithoutBraces).left(8);
        if (::rename(now.constData(), aside.constData()) != 0) { if (error) *error = SafeSave::reasonFor(errno, path()); return false; }
    }
    if (signature.id.isEmpty()) signature.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    all.append(signature);
    while (all.size() > kMostSignatures) all.removeFirst();
    return write(all, error);
}

bool SignatureStore::remove(const QString &id, QString *error)
{
    QList<Signature> all = load();
    if (!all.removeIf([&](const Signature &s) { return s.id == id; })) return true;
    return write(all, error);
}

// ---------------------------------------------------------------- drawing one
SignaturePad::SignaturePad(QWidget *parent) : QWidget(parent)
{
    setObjectName(u"signaturePad"_s);
    setCursor(Qt::CrossCursor);
    setAttribute(Qt::WA_AcceptTouchEvents, false);   // touch and pen arrive as mouse events
}

QSize SignaturePad::sizeHint() const { return {int(t::preview_signaturePadWidth), int(t::preview_signaturePadHeight)}; }

void SignaturePad::clear()
{
    m_strokes.clear();
    m_down = false;
    update();
    Q_EMIT changed();
}

void SignaturePad::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton) return;
    if (m_strokes.size() >= 1000) return;
    m_down = true;
    m_strokes.append(QPolygonF{e->position()});
    update();
}

void SignaturePad::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_down) return;
    const QPointF p(std::clamp(e->position().x(), 0.0, double(width())), std::clamp(e->position().y(), 0.0, double(height())));
    QPolygonF &s = m_strokes.last();
    // closer points only record the hand's (or the sensor's) tremble
    qsizetype points = 0;
    for (const QPolygonF &q : std::as_const(m_strokes)) points += q.size();
    if (QLineF(s.last(), p).length() < 1.5 || points >= kMostPoints - 1000) return;   // (load() takes no more)
    s.append(p);
    update();
}

void SignaturePad::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || !m_down) return;
    m_down = false;
    Q_EMIT changed();
}

void SignaturePad::paintEvent(QPaintEvent *)
{
    const Theme &th = theme();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(th.searchStroke, 1));
    p.setBrush(th.searchField);
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), t::controlRadius, t::controlRadius);
    const qreal line = height() * t::preview_signatureBaseline, inset = t::portalDialog_padding;
    p.setPen(QPen(th.separator, 1));
    p.drawLine(QPointF(inset, line), QPointF(width() - inset, line));
    p.setFont(uiFont(t::preview_alertTextSize, QFont::Normal));
    p.setPen(th.tertiaryLabel);
    p.drawText(QPointF(inset, line - 4), u"✕"_s);
    if (m_strokes.isEmpty())
        p.drawText(QRectF(0, line, width(), height() - line), Qt::AlignCenter, tr("Hold the button down and sign your name"));
    paintInk(p, m_strokes, th.label, t::preview_signaturePen);
}

SignatureDialog::SignatureDialog(QWidget *parent) : QDialog(parent), m_pad(new SignaturePad)
{
    setObjectName(u"signatureDialog"_s);
    setWindowTitle(tr("Create Signature"));
    setWindowFlag(Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    const int pad = int(t::portalDialog_padding);
    auto *col = new QVBoxLayout(this);
    col->setContentsMargins(pad, pad, pad, pad);
    col->setSpacing(int(t::portalDialog_titleGap));
    auto label = [col](const QString &text, int weight, const QColor &color) {
        auto *l = new QLabel(text);
        l->setTextFormat(Qt::PlainText);
        l->setWordWrap(true);
        l->setFont(uiFont(t::preview_alertTextSize, weight));
        QPalette pal = l->palette();
        pal.setColor(QPalette::WindowText, color);
        l->setPalette(pal);
        col->addWidget(l);
    };
    label(tr("Create a Signature"), QFont::Bold, theme().label);
    col->addWidget(m_pad);
    label(tr("Signatures stay on this computer. Only your user account can read them."), QFont::Normal, theme().secondaryLabel);
    auto *row = new QHBoxLayout;
    row->setSpacing(int(t::portalDialog_buttonGap));
    auto button = [&](const QString &text, bool primary, const char *name) {
        auto *b = new CapsuleButton(text, primary);
        b->setObjectName(QString::fromLatin1(name));
        b->setFixedHeight(int(t::portalDialog_buttonHeight));
        return b;
    };
    auto *clear = button(tr("Clear"), false, "signatureClear"), *cancel = button(tr("Cancel"), false, "signatureCancel"),
         *done = button(tr("Done"), true, "signatureDone");
    row->addWidget(clear);
    row->addStretch(1);
    row->addWidget(cancel);
    row->addWidget(done);
    col->addLayout(row);
    clear->setEnabled(false);
    done->setEnabled(false);
    connect(m_pad, &SignaturePad::changed, this, [this, clear, done] {
        Signature s;
        clear->setEnabled(!m_pad->strokes().isEmpty());
        done->setEnabled(Signature::fromDrawing(m_pad->strokes(), &s));
    });
    connect(clear, &QAbstractButton::clicked, m_pad, &SignaturePad::clear);
    connect(cancel, &QAbstractButton::clicked, this, &QDialog::reject);
    connect(done, &QAbstractButton::clicked, this, [this] { if (Signature::fromDrawing(m_pad->strokes(), &m_result)) accept(); });
    // Return means Done while one signs: the keyboard stays with the pad, not with the first button that can take it
    m_pad->setFocusPolicy(Qt::StrongFocus);
    m_pad->setFocus();
    for (const auto key : {Qt::Key_Return, Qt::Key_Enter})
        connect(new QShortcut(key, m_pad, nullptr, nullptr, Qt::WidgetShortcut), &QShortcut::activated, done, [done] { done->click(); });
    m_pad->setFixedSize(m_pad->sizeHint());
    setFixedSize(sizeHint());
}

void SignatureDialog::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = theme().dark;
    p.setPen(QPen(qc(dark ? t::portalDialog_stroke_dark : t::portalDialog_stroke_light), 1));
    p.setBrush(qc(dark ? t::portalDialog_background_dark : t::portalDialog_background_light));
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), t::portalDialog_radius, t::portalDialog_radius);
}

void SignatureDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    if (windowHandle() && !windowHandle()->property("shelfShadow").toBool()) {
        windowHandle()->setProperty("shelfShadow", true);
        attachWindowShadow(windowHandle());
    }
}

// ---------------------------------------------------------------- the menu's rows
SignatureRow::SignatureRow(const Signature &signature, QWidget *parent) : QWidget(parent), m_signature(signature)
{
    setObjectName(u"signatureRow"_s);
    setMouseTracking(true);
}

QSize SignatureRow::sizeHint() const { return {int(t::preview_signatureRowWidth), int(t::preview_signatureRowHeight)}; }

QRectF SignatureRow::cross() const
{
    const qreal side = t::preview_signatureDelete;
    return {width() - side - t::portalDialog_buttonGap, (height() - side) / 2, side, side};
}

void SignatureRow::paintEvent(QPaintEvent *)
{
    const Theme &th = theme();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool over = underMouse();
    if (over) {
        p.setPen(Qt::NoPen);
        p.setBrush(th.accent);
        p.drawRoundedRect(QRectF(rect()).adjusted(5, 0, -5, 0), t::controlRadius, t::controlRadius);
    }
    const QRectF room = QRectF(rect()).adjusted(t::portalDialog_padding, 6, -t::preview_signatureDelete - t::portalDialog_padding, -6);
    const qreal scale = std::min(room.height(), room.width() / m_signature.aspect());
    QList<QPolygonF> lines = m_signature.strokes;
    for (QPolygonF &q : lines)
        for (QPointF &pt : q) pt = room.topLeft() + QPointF(0, (room.height() - scale) / 2) + pt * scale;
    paintInk(p, lines, over ? QColor(Qt::white) : th.label, std::max(1.0, scale * t::preview_signatureInk));
    if (over) {
        const QRectF c = cross();
        const bool on = c.adjusted(-4, -4, 4, 4).contains(mapFromGlobal(QCursor::pos()));
        QColor ink(Qt::white);
        ink.setAlphaF(on ? 1 : 0.7);
        p.drawPixmap(c.topLeft(), symbolPixmap(u"xmark.circle.fill"_s, ink, int(c.width()), devicePixelRatioF()));
    }
}

void SignatureRow::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || !rect().contains(e->position().toPoint())) return;
    if (cross().adjusted(-4, -4, 4, 4).contains(e->position())) Q_EMIT deleteRequested();
    else Q_EMIT chosen();
}
