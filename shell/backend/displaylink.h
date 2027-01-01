#pragma once
#include <QObject>

#include <memory>

// KWin's side of displaywake.h: are the displays off (org_kde_kwin_dpms, through libkscreen), and is somebody using the computer
// (ext-idle-notify)
class DisplayLink : public QObject
{
    Q_OBJECT
public:
    explicit DisplayLink(QObject *parent = nullptr);
    ~DisplayLink() override;
    void light();                           // and watch for a hand from now on
    void dark();

Q_SIGNALS:
    void asleepChanged(bool asleep);
    void used();

private:
    struct Private;
    std::unique_ptr<Private> d;
};
