#pragma once
#include <QString>
#include <QStringList>

#include <memory>

// Interface sounds from inside the shell. Starting pw-play for each put them 55 ms behind their picture (tools/dev/sound-timing.py);
// macOS plays them in the same frame. Here the sounds are decoded beforehand and one stream per output stands connected but
// inactive, which costs nothing until it plays. Without a sound server play() says no and the caller starts pw-play as before.
class SoundPlayer
{
public:
    static SoundPlayer &instance();
    // connects and decodes, in a thread of its own; the sounds that are likely to be needed
    void prepare(const QStringList &files, const QString &device);
    // false: not from here (no sound server, a file that is too long or can't be read, not ready yet)
    bool play(const QString &file, double volume, const QString &device);
    ~SoundPlayer();

private:
    SoundPlayer();
    struct Private;
    std::unique_ptr<Private> d;
};
