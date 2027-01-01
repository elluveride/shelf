// View > Dock Icon: the Dock's tile shows the CPU, the network or the disk instead of the app's icon. The picture goes to the Dock
// with the signal apps use for badges there (com.canonical.Unity.LauncherEntry), as Shelf's own key "shelf-picture" (PNG).
#pragma once

#include <QImage>
#include <QObject>

class Sampler;

namespace am {

class DockIcon : public QObject
{
    Q_OBJECT
public:
    enum Mode { Application, CpuUsage, CpuHistory, Network, Disk };
    DockIcon(const Sampler *sampler, QObject *parent = nullptr);
    Mode mode() const { return m_mode; }
    void setMode(Mode mode);
    void refresh();                                      // after a sample
    static QImage draw(Mode mode, const Sampler &sampler, int px);

private:
    void send(const QByteArray &png);
    const Sampler *m_sampler;
    Mode m_mode = Application;
};

} // namespace am
