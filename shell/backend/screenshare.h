#pragma once
#include <QHash>
#include <QObject>

#include <memory>

// Settings > Notifications > "when mirroring or sharing the display". Shared: KWin streams a screen to somebody (a call in a
// browser, a recording), which is a PipeWire node of its own. Mirrored: two displays show the same place. PipeWire is only
// connected while somebody asks (setWatching), so it costs nothing as long as notifications stay on.
class ScreenShare : public QObject
{
    Q_OBJECT
public:
    explicit ScreenShare(QObject *parent = nullptr);
    ~ScreenShare() override;
    void setWatching(bool on);
    bool active() const { return m_active; }
    static bool isScreencast(const QString &nodeName, const QString &mediaClass);
    static bool mirrored(const QList<QRect> &screens);

Q_SIGNALS:
    void activeChanged(bool active);

private:
    struct Link;
    void look();
    void node(uint id, const QString &name);   // an empty name: it is gone
    void connectSoon(int ms);
    std::unique_ptr<Link> m_link;
    QHash<uint, QString> m_casts;
    bool m_watching = false, m_active = false;
};
