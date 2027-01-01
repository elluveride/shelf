#include "screen.h"
#include "protocol.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusUnixFileDescriptor>
#include <QFileInfo>
#include <QJsonDocument>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QtEndian>

#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

static constexpr int kMostFrame = 2097152 + 64, kQueue = 8, kLongestSide = 1600;

PhoneScreen::PhoneScreen(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents);
    setFlag(ItemAcceptsInputMethod);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    m_swipe.setSingleShot(true);
    m_swipe.setInterval(120);
    connect(&m_swipe, &QTimer::timeout, this, &PhoneScreen::endSwipe);
}

PhoneScreen::~PhoneScreen()
{
    closeDecoder();
}

// ---------------------------------------------------------------- the service
void PhoneScreen::start()
{
    if (m_socket)
        return;
    m_why.clear();
    auto m = QDBusMessage::createMethodCall(u"org.shelf.Phone1"_s, u"/Phone"_s, u"org.shelf.Phone1"_s, u"StartVideo"_s);
    m.setAutoStartService(false);
    m << m_what << (m_what == u"camera" ? (m_side == u"front" ? u"front"_s : u"back"_s) : QString()) << kLongestSide;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 10000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<QDBusUnixFileDescriptor> r = *w;
        if (r.isError() || !r.value().isValid())
            return end(r.error().name() == u"org.shelf.Phone1.Error" ? r.error().message() : u"gone"_s);
        const int fd = fcntl(r.value().fileDescriptor(), F_DUPFD_CLOEXEC, 3);
        m_socket = new QLocalSocket(this);
        if (!m_socket->setSocketDescriptor(fd)) {
            ::close(fd);
            return end(u"failed"_s);
        }
        connect(m_socket, &QLocalSocket::readyRead, this, &PhoneScreen::read);
        connect(m_socket, &QLocalSocket::disconnected, this, [this] { read(); end(m_why.isEmpty() ? u"gone"_s : m_why); });
        Q_EMIT stateChanged();
        read();
    });
}

void PhoneScreen::stop()
{
    end(u"stopped"_s);
}

void PhoneScreen::end(const QString &why)
{
    if (QLocalSocket *s = m_socket) {
        m_socket = nullptr;
        s->disconnect(this);
        s->abort();
        s->deleteLater();
    }
    closeDecoder();
    m_camera.close();
    if (std::exchange(m_used, false))
        Q_EMIT usedChanged();
    m_heard.clear();
    m_queue.clear();
    m_picture = QImage();
    m_down = false;
    m_swipe.stop();
    m_why = why;
    update();
    Q_EMIT stateChanged();
}

void PhoneScreen::say(QJsonObject o)
{
    if (m_socket)
        m_socket->write(phone::frame(QJsonDocument(o).toJson(QJsonDocument::Compact)));
}

void PhoneScreen::read()
{
    if (!m_socket)
        return;
    m_heard += m_socket->readAll();
    while (m_socket) {
        const phone::Taken t = phone::takeFrame(m_heard, kMostFrame);
        if (t.what == phone::Taken::Nothing)
            return;
        if (t.what == phone::Taken::Broken)
            return end(u"failed"_s);
        if (t.kind == phone::VideoFrame && t.payload.size() > 5) {
            const Picture p{qFromBigEndian<quint32>(t.payload.constData()), quint8(t.payload[4]), t.payload.sliced(5)};
            if (m_waitKey && !(p.flags & 3))
                continue;
            if (p.flags & 1)
                m_waitKey = false;
            if (m_queue.size() >= kQueue) {   // the decoder is behind: from the next whole picture on
                m_queue.clear();
                m_waitKey = true;
                say({{u"t"_s, u"video.key"_s}});
                continue;
            }
            m_queue.enqueue(p);
            feed();
            continue;
        }
        const QJsonObject o = QJsonDocument::fromJson(t.payload).object();
        if (o[u"t"] == u"end"_s)
            return end(o[u"why"].toString(u"gone"_s));
        if (o[u"t"] == u"on"_s) {
            const QSize size(o[u"width"].toInt(), o[u"height"].toInt());
            if (size.width() < 16 || size.height() < 16 || size.width() > 4096 || size.height() > 4096)
                return end(u"failed"_s);
            closeDecoder();   // it has memory of the old size
            m_size = size;
            m_turn = o[u"turn"].toInt() & 3;
            openDecoder();
            if (m_what == u"camera" && m_socket && !m_camera.open(m_cameraName, pictureSize()))
                return end(u"pipewire"_s);
            Q_EMIT sizeChanged();
        }
    }
}

// ---------------------------------------------------------------- the decoder
void PhoneScreen::openDecoder()
{
    closeDecoder();
    m_queue.clear();
    m_waitKey = true;
    const qsizetype bytes = qsizetype(m_size.width()) * m_size.height() * 4;
    m_fd = memfd_create("shelf-phone-picture", MFD_CLOEXEC | MFD_ALLOW_SEALING);
    // sealed: a decoder that was taken over can't make it shorter under our feet
    if (m_fd < 0 || ftruncate(m_fd, bytes) != 0 || fcntl(m_fd, F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL) != 0)
        return end(u"failed"_s);
    m_memory = mmap(nullptr, size_t(bytes), PROT_READ, MAP_SHARED, m_fd, 0);
    if (m_memory == MAP_FAILED) {
        m_memory = nullptr;
        return end(u"failed"_s);
    }
    const QString here = QCoreApplication::applicationDirPath();
    QString program;
    for (const QString &p : {here + u"/../lib/shelf-phone-decode"_s, here + u"/shelf-phone-decode"_s})
        if (program.isEmpty() && QFileInfo(p).isExecutable())
            program = QFileInfo(p).canonicalFilePath();
    m_decoder = new QProcess(this);
    m_decoder->setProgram(program);
    m_decoder->setArguments({QString::number(m_size.width()), QString::number(m_size.height())});
    m_decoder->setProcessEnvironment(QProcessEnvironment());   // nothing of ours
    m_decoder->setStandardErrorFile(QProcess::nullDevice());
    m_decoder->setChildProcessModifier([fd = m_fd] {
        if (fd != 3)
            dup2(fd, 3);   // without close-on-exec
        else
            fcntl(3, F_SETFD, 0);
    });
    connect(m_decoder, &QProcess::readyReadStandardOutput, this, &PhoneScreen::decoded);
    connect(m_decoder, &QProcess::finished, this, [this, d = m_decoder.data()] {
        if (d != m_decoder)
            return;
        // the stream broke it: once more from a new whole picture, but not for ever
        if (!m_crashed.isValid() || m_crashed.elapsed() > 30000)
            m_crashes = 0;
        m_crashed.start();
        if (++m_crashes > 4)
            return end(u"failed"_s);
        openDecoder();
        say({{u"t"_s, u"video.key"_s}});
    });
    connect(m_decoder, &QProcess::errorOccurred, this, [this, d = m_decoder.data()](QProcess::ProcessError e) {
        if (d == m_decoder && e == QProcess::FailedToStart)
            end(u"failed"_s);
    });
    m_decoding = false;
    m_decoder->start(QIODevice::ReadWrite | QIODevice::Unbuffered);
}

void PhoneScreen::closeDecoder()
{
    if (QProcess *d = m_decoder) {
        m_decoder = nullptr;
        d->disconnect(this);
        d->kill();
        connect(d, &QProcess::finished, d, &QObject::deleteLater);
        if (d->state() == QProcess::NotRunning)
            d->deleteLater();
        else if (QCoreApplication::closingDown() || !QCoreApplication::instance())
            d->waitForFinished(500);
    }
    if (m_memory)
        munmap(m_memory, size_t(m_size.width()) * size_t(m_size.height()) * 4);
    m_memory = nullptr;
    if (m_fd >= 0)
        ::close(m_fd);
    m_fd = -1;
    m_decoding = false;
}

void PhoneScreen::feed()
{
    if (m_decoding || m_queue.isEmpty() || !m_decoder)
        return;
    const Picture p = m_queue.dequeue();
    char head[4];
    qToBigEndian(quint32(p.data.size()), head);
    m_number = p.number;
    m_decoding = true;
    m_decoder->write(QByteArray(head, 4) + p.data);
}

void PhoneScreen::decoded()
{
    if (!m_decoder)
        return;
    const QByteArray answer = m_decoder->readAllStandardOutput();
    if (!m_decoding || answer.size() != 1)
        return end(u"failed"_s);   // one picture, one byte
    m_decoding = false;
    if (answer[0] == 1) {
        const bool first = m_picture.isNull();
        // a copy: the memory belongs to the decoder, which may be anybody by now
        m_picture = QImage(static_cast<const uchar *>(m_memory), m_size.width(), m_size.height(), m_size.width() * 4, QImage::Format_RGB32).copy();
        if (m_turn)
            m_picture = m_picture.transformed(QTransform().rotate(90 * m_turn));
        m_fresh = true;
        update();
        m_camera.push(m_picture);
        if (m_camera.used() != m_used) {
            m_used = !m_used;
            Q_EMIT usedChanged();
        }
        if (first)
            Q_EMIT stateChanged();
    }
    say({{u"t"_s, u"video.shown"_s}, {u"picture"_s, qint64(m_number)}});
    feed();
}

QSGNode *PhoneScreen::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGSimpleTextureNode *>(old);
    if (m_picture.isNull() || width() <= 0 || height() <= 0) {
        delete node;
        return nullptr;
    }
    if (!node) {
        node = new QSGSimpleTextureNode;
        node->setOwnsTexture(true);
        m_fresh = true;
    }
    if (m_fresh) {
        node->setTexture(window()->createTextureFromImage(m_picture, QQuickWindow::TextureIsOpaque));
        m_fresh = false;
    }
    node->setFiltering(QSGTexture::Linear);
    node->setRect(boundingRect());
    return node;
}

// ---------------------------------------------------------------- fingers and keys
void PhoneScreen::point(const QPointF &p, bool last)
{
    if (!m_down) {
        m_down = true;
        m_stroke = m_stroke % 2147483647 + 1;
        m_since.start();
    }
    const auto place = [](double v, double all) { return qBound(0, int(v / std::max(1.0, all) * 65535 + 0.5), 65535); };
    say({{u"t"_s, u"input.stroke"_s}, {u"stroke"_s, m_stroke}, {u"last"_s, last},
         {u"points"_s, QJsonArray{QJsonObject{{u"x"_s, place(p.x(), width())}, {u"y"_s, place(p.y(), height())}, {u"at"_s, std::min<qint64>(60000, m_since.elapsed())}}}}});
    m_finger = p;
    if (last)
        m_down = false;
}

void PhoneScreen::mousePressEvent(QMouseEvent *e)
{
    forceActiveFocus(Qt::MouseFocusReason);
    if (!m_control || !showing())
        return;
    endSwipe();
    if (e->button() == Qt::RightButton)
        press(u"back"_s);
    else
        point(e->position(), false);
}

void PhoneScreen::mouseMoveEvent(QMouseEvent *e)
{
    if (m_down)
        point(e->position(), false);
}

void PhoneScreen::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_down && e->button() == Qt::LeftButton)
        point(e->position(), true);
}

void PhoneScreen::mouseUngrabEvent()
{
    if (m_down && !m_swipe.isActive())
        point(m_finger, true);
}

// Two fingers on a touchpad, or the wheel, as a finger that drags what is under the pointer
void PhoneScreen::wheelEvent(QWheelEvent *e)
{
    e->accept();
    if (!m_control || !showing() || (m_down && !m_swipe.isActive()))
        return;
    const QPointF by = e->pixelDelta().isNull() ? QPointF(e->angleDelta()) / 2 : QPointF(e->pixelDelta());
    if (by.isNull())
        return;
    if (!m_down)
        point(e->position(), false);
    QPointF to = m_finger + by;
    if (!boundingRect().contains(to)) {   // at the edge: lift the finger and start again where the pointer is
        point(QPointF(qBound(0.0, to.x(), width()), qBound(0.0, to.y(), height())), true);
        point(e->position(), false);
        to = e->position() + by;
    }
    point(QPointF(qBound(0.0, to.x(), width()), qBound(0.0, to.y(), height())), false);
    m_swipe.start();
}

void PhoneScreen::endSwipe()
{
    m_swipe.stop();
    if (m_down)
        point(m_finger, true);
}

void PhoneScreen::press(const QString &key)
{
    if (m_control && showing())
        say({{u"t"_s, u"input.key"_s}, {u"what"_s, key}});
}

void PhoneScreen::type(const QString &text)
{
    if (m_control && showing() && !text.isEmpty())
        say({{u"t"_s, u"input.text"_s}, {u"text"_s, text.left(1000)}});
}

void PhoneScreen::keyPressEvent(QKeyEvent *e)
{
    e->ignore();
    if (!m_control || e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier | Qt::AltModifier))
        return;
    const QString t = e->text();
    if (e->key() == Qt::Key_Escape)
        press(u"back"_s);
    else if (e->key() == Qt::Key_Backspace)
        type(u"\b"_s);
    else if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
        type(u"\n"_s);
    else if (!t.isEmpty() && t.at(0).isPrint())
        type(t);
    else
        return;
    e->accept();
}

void PhoneScreen::inputMethodEvent(QInputMethodEvent *e)
{
    type(e->commitString());
    e->accept();
}

QVariant PhoneScreen::inputMethodQuery(Qt::InputMethodQuery q) const
{
    return q == Qt::ImEnabled ? QVariant(m_control) : QQuickItem::inputMethodQuery(q);
}
