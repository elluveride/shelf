#pragma once
#include <QByteArray>
#include <QImage>
#include <QImageReader>
#include <QList>
#include <QObject>
#include <QTimer>

#include <memory>

class QFileSystemWatcher;

// Animated pictures for Quick Look and Preview: GIF and WebP through Qt's readers (WebP needs qt6-imageformats), PNG (APNG)
// through its own, because Qt reads only an APNG's first picture. One picture is kept at a time.

// An APNG's pictures, put together as the PNG specification says (third edition, "APNG"). Broken or truncated files just end.
class Apng
{
public:
    static int pictures(const QString &path);     // 1 = an ordinary PNG, 0 = none
    bool open(const QString &path);
    int count() const { return int(m_frames.size()); }
    int plays() const { return m_plays; }         // 0 = for ever
    int delay() const { return m_delay; }         // ms, of the picture next() gave
    QImage next();                                // null = the last one was given, or it is broken
    void rewind();

private:
    struct Part { qsizetype at, size; };
    struct Frame { QRect rect; int delay = 0; uchar dispose = 0, blend = 0; QList<Part> data; };
    bool read(const QByteArray &bytes);
    QByteArray m_bytes, m_header, m_extra;
    QList<Frame> m_frames;
    QSize m_size;
    QImage m_canvas;
    int m_plays = 0, m_next = 0, m_delay = 0;
};

class Animation : public QObject
{
    Q_OBJECT
public:
    explicit Animation(QObject *parent = nullptr);
    static int pictures(const QString &path);     // how many a file has that plays; 1 = nothing to play
    void play(const QString &path);               // from the start, as often as the file says
    void stop();
    bool playing() const { return m_timer.isActive(); }

Q_SIGNALS:
    void frame(const QImage &image);

private:
    void step();
    bool start();
    QString m_path;
    std::unique_ptr<QImageReader> m_reader;
    std::unique_ptr<Apng> m_apng;
    QTimer m_timer;
    int m_left = -1;                              // rounds still to go, -1 = for ever
    int m_shown = 0;                              // pictures in this round
};

// Settings > Accessibility > Motion, followed live: may pictures move by themselves? (shell.conf [Accessibility]
// autoPlayImages, on by default, and not reduceMotion)
class AnimationSetting : public QObject
{
    Q_OBJECT
public:
    explicit AnimationSetting(QObject *parent = nullptr);
    bool allowed() const { return m_allowed; }

Q_SIGNALS:
    void changed();

private:
    bool m_allowed;
    QTimer m_soon;
};
