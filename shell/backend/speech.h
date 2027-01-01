#pragma once
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusVariant>
#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QProcess>

#include <functional>

// Apps publish what they show (AT-SPI) only when asked: for Orca and for Hover Text
namespace Accessibles
{
inline void publish(const QString &status, bool on)
{
    auto m = QDBusMessage::createMethodCall(QStringLiteral("org.a11y.Bus"), QStringLiteral("/org/a11y/bus"), QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Set"));
    m << QStringLiteral("org.a11y.Status") << status << QVariant::fromValue(QDBusVariant(on));
    QDBusConnection::sessionBus().asyncCall(m, 3000);
}
}

// Settings > Accessibility > VoiceOver and Read & Speak. VoiceOver is Orca, a program of its own, which runs while it is on;
// selected text is read by speech-dispatcher (spd-say). Neither comes with Shelf: Settings offers to install them.
class Speech : public QObject
{
    Q_OBJECT
public:
    // selection: what is marked in the app in front
    explicit Speech(std::function<QString()> selection, QObject *parent = nullptr);
    ~Speech() override;
    void setReader(bool on);
    bool reading() const { return m_reader && m_reader->state() != QProcess::NotRunning; }
    void speakSelection(int rate);     // again while it speaks: stops
    bool speaking() const { return m_voice && m_voice->state() != QProcess::NotRunning; }

Q_SIGNALS:
    void missing(const QString &what);  // "orca" or "spd-say" isn't installed
    void gaveUp();                      // Orca ends as soon as it is started
    void nothingSelected();

private:
    void startReader();
    std::function<QString()> m_selection;
    QPointer<QProcess> m_reader, m_voice;
    QElapsedTimer m_ran;
    bool m_wanted = false;
};
