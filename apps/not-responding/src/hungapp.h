#pragma once
#include <QObject>
#include <QString>

// The app KWin asks about. Holds a pidfd from the start, so Force Quit can only ever hit that very process, not a new
// one that got its number.
class HungApp : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString name MEMBER name CONSTANT)
    Q_PROPERTY(QString icon MEMBER icon CONSTANT)

public:
    HungApp(qint64 pid, const QString &appId, QObject *parent = nullptr);
    ~HungApp() override;
    // false: gone already, or not ours to end (another user's, e.g. an app running as root: KDE's helper can ask polkit)
    bool canQuit() const { return m_fd >= 0 && m_mine; }
    bool isGone() const { return m_gone; }
    Q_INVOKABLE void forceQuit();
    bool quitChosen() const { return m_quitChosen; }
    Q_INVOKABLE void wait() { Q_EMIT done(); }

    QString name, icon;

Q_SIGNALS:
    void done();   // answered, or the app ended by itself

private:
    int m_fd = -1;
    bool m_mine = false;
    bool m_quitChosen = false;
    bool m_gone = false;   // there is no such process
};
