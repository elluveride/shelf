#pragma once
#include <QDBusAbstractAdaptor>
#include <QDBusObjectPath>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

// What plays on the phone as a media player of this PC (MPRIS), so that Control Center, the media keys and the lock screen show it like any
// other. One player for the phone: the one that plays, or played last.
class PhonePlayer : public QObject
{
    Q_OBJECT
public:
    explicit PhonePlayer(const QString &folder, QObject *parent = nullptr);
    void setPhone(const QString &name) { m_phone = name; }
    void media(const QJsonObject &fields);
    void art(const QString &id, const QString &png64);
    void gone(const QString &id);
    void clear();

    struct Track { QJsonObject f; QElapsedTimer since; QString art; quint64 nr = 0; };
    const Track *now() const;
    bool can(QLatin1StringView what) const;
    QString status() const;
    QVariantMap metadata() const;
    qlonglong position() const;
    QString phone() const { return m_phone; }
    void ask(const QString &what, qint64 at = -1);

Q_SIGNALS:
    void wanted(const QJsonObject &fields);   // media.do

private:
    void tell();
    QString m_folder, m_phone, m_current, m_said;
    QHash<QString, Track> m_tracks;
    quint64 m_count = 0;
    bool m_named = false;
};

class MprisRoot : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ no)
    Q_PROPERTY(bool CanRaise READ no)
    Q_PROPERTY(bool HasTrackList READ no)
    Q_PROPERTY(QString Identity READ identity)
    Q_PROPERTY(QString DesktopEntry READ entry)
    Q_PROPERTY(QStringList SupportedUriSchemes READ none)
    Q_PROPERTY(QStringList SupportedMimeTypes READ none)
public:
    explicit MprisRoot(PhonePlayer *p) : QDBusAbstractAdaptor(p), m_p(p) {}
    bool no() const { return false; }
    QString identity() const { return m_p->phone(); }
    QString entry() const { return QStringLiteral("org.shelf.phone"); }
    QStringList none() const { return {}; }
public Q_SLOTS:
    void Raise() {}
    void Quit() {}
private:
    PhonePlayer *m_p;
};

class MprisPlayer : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ status)
    Q_PROPERTY(double Rate READ one)
    Q_PROPERTY(double MinimumRate READ one)
    Q_PROPERTY(double MaximumRate READ one)
    Q_PROPERTY(double Volume READ one)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(bool CanGoNext READ canNext)
    Q_PROPERTY(bool CanGoPrevious READ canPrevious)
    Q_PROPERTY(bool CanPlay READ canPlay)
    Q_PROPERTY(bool CanPause READ canPause)
    Q_PROPERTY(bool CanSeek READ canSeek)
    Q_PROPERTY(bool CanControl READ yes)
public:
    explicit MprisPlayer(PhonePlayer *p) : QDBusAbstractAdaptor(p), m_p(p) {}
    QString status() const { return m_p->status(); }
    double one() const { return 1; }
    bool yes() const { return true; }
    QVariantMap metadata() const { return m_p->metadata(); }
    qlonglong position() const { return m_p->position(); }
    bool canNext() const { return m_p->can(QLatin1StringView("next")); }
    bool canPrevious() const { return m_p->can(QLatin1StringView("previous")); }
    bool canPlay() const { return m_p->can(QLatin1StringView("play")); }
    bool canPause() const { return m_p->can(QLatin1StringView("pause")); }
    bool canSeek() const { return m_p->can(QLatin1StringView("seek")); }
public Q_SLOTS:
    void Next() { m_p->ask(QStringLiteral("next")); }
    void Previous() { m_p->ask(QStringLiteral("previous")); }
    void Play() { m_p->ask(QStringLiteral("play")); }
    void Pause() { m_p->ask(QStringLiteral("pause")); }
    void Stop() { m_p->ask(QStringLiteral("pause")); }
    void PlayPause() { m_p->ask(m_p->status() == QLatin1StringView("Playing") ? QStringLiteral("pause") : QStringLiteral("play")); }
    void Seek(qlonglong offset) { m_p->ask(QStringLiteral("seek"), qMax(0LL, m_p->position() + offset) / 1000); }
    void SetPosition(const QDBusObjectPath &, qlonglong position) { m_p->ask(QStringLiteral("seek"), qMax(0LL, position) / 1000); }
    void OpenUri(const QString &) {}
Q_SIGNALS:
    void Seeked(qlonglong Position);
private:
    PhonePlayer *m_p;
};
