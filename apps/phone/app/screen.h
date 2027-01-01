#pragma once
#include <QElapsedTimer>
#include <QImage>
#include <QJsonArray>
#include <QLocalSocket>
#include <QPointer>
#include <QProcess>
#include <QQuickItem>
#include <QQueue>
#include <QTimer>

#include "cameranode.h"

// The phone's screen (docs/phone.md): asks shelf-phone-link for it, gives the pictures to shelf-phone-decode and shows what comes back.
// This process never looks into a picture that isn't decoded yet. Fingers and keys go back the same way, if the phone allows it.
class PhoneScreen : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QSize size READ pictureSize NOTIFY sizeChanged)   // as the phone named it; empty before
    Q_PROPERTY(bool showing READ showing NOTIFY stateChanged)    // there is a picture
    Q_PROPERTY(bool waiting READ waiting NOTIFY stateChanged)    // asked, somebody has to allow it on the phone
    Q_PROPERTY(QString why READ why NOTIFY stateChanged)         // why it ended: stopped, refused, locked, failed, gone, off
    Q_PROPERTY(bool control MEMBER m_control NOTIFY controlChanged)
    Q_PROPERTY(QString what MEMBER m_what NOTIFY sideChanged)              // "screen", or "camera": then other programs can take it as a camera
    Q_PROPERTY(QString side MEMBER m_side NOTIFY sideChanged)    // the camera's: "back" or "front", for the next start()
    Q_PROPERTY(QString cameraName MEMBER m_cameraName NOTIFY sideChanged)
    Q_PROPERTY(bool used READ used NOTIFY usedChanged)           // some program takes the camera's pictures
public:
    explicit PhoneScreen(QQuickItem *parent = nullptr);
    ~PhoneScreen() override;

    QSize pictureSize() const { return m_turn % 2 ? m_size.transposed() : m_size; }
    bool showing() const { return !m_picture.isNull(); }
    bool waiting() const { return m_socket && m_picture.isNull(); }
    QString why() const { return m_why; }
    bool used() const { return m_used; }

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void press(const QString &key);   // back, home, recents, notifications
    Q_INVOKABLE void type(const QString &text);

Q_SIGNALS:
    void sizeChanged();
    void stateChanged();
    void controlChanged();
    void sideChanged();
    void usedChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseUngrabEvent() override;
    void wheelEvent(QWheelEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void inputMethodEvent(QInputMethodEvent *e) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery q) const override;

private:
    void read();
    void end(const QString &why);
    void say(QJsonObject o);
    void openDecoder();
    void closeDecoder();
    void feed();
    void decoded();
    void point(const QPointF &p, bool last);
    void endSwipe();

    QPointer<QLocalSocket> m_socket;
    QByteArray m_heard;
    QPointer<QProcess> m_decoder;
    void *m_memory = nullptr;
    int m_fd = -1;
    struct Picture { quint32 number; quint8 flags; QByteArray data; };
    QQueue<Picture> m_queue;
    bool m_decoding = false, m_control = false, m_waitKey = true;
    quint32 m_number = 0;
    QSize m_size;       // as it comes
    int m_turn = 0;     // quarter turns clockwise that put it upright
    QImage m_picture;
    bool m_fresh = false;
    QString m_why;
    QElapsedTimer m_since, m_crashed;
    int m_crashes = 0, m_stroke = 0;
    bool m_down = false;
    QTimer m_swipe;          // a wheel as a finger: lifted when it rests
    QPointF m_finger;
    QString m_what = QStringLiteral("screen"), m_side, m_cameraName;
    CameraNode m_camera;
    bool m_used = false;
};
