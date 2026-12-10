#include "commandrunner.h"

#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QTimer>

#include <memory>

bool shelfHasSystemProgram(const QString &name)
{
    static QHash<QString, bool> memo;
    if (auto it = memo.constFind(name); it != memo.constEnd())
        return *it;
    bool found = false;
    for (const char *dir : {"/usr/local/bin", "/usr/bin", "/bin", "/usr/local/sbin", "/usr/sbin"}) {
        const QFileInfo fi(QLatin1String(dir) + u'/' + name);
        if (fi.isFile() && fi.isExecutable()) {
            found = true;
            break;
        }
    }
    memo.insert(name, found);
    return found;
}

namespace
{

// SHELF_SETTINGS_TOOL_DIR: the settings-qml-smoke test (and screenshot fixtures) point the backends at fake pactl /
// powerprofilesctl scripts there, so a test run never reaches the real PipeWire or power daemon
QString toolDir()
{
    static const QString dir = qEnvironmentVariable("SHELF_SETTINGS_TOOL_DIR");
    return dir;
}

class ProcessRunner : public CommandRunner
{
public:
    bool hasProgram(const QString &name) const override
    {
        if (!toolDir().isEmpty()) {
            const QFileInfo fi(toolDir() + u'/' + name);
            return fi.isFile() && fi.isExecutable();
        }
        return shelfHasSystemProgram(name);
    }

    void run(const QString &programName, const QStringList &args, int timeoutMs, QObject *context, Done done) override
    {
        const QString program = toolDir().isEmpty() ? programName : toolDir() + u'/' + programName;
        auto *p = new QProcess;
        p->setProcessChannelMode(QProcess::SeparateChannels);
        p->setStandardInputFile(QProcess::nullDevice());
        auto *timer = new QTimer(p);
        timer->setSingleShot(true);
        QPointer<QObject> ctx(context);
        auto finished = std::make_shared<bool>(false);
        auto finish = [p, ctx, done, finished](int code, const QString &out) {
            if (*finished)
                return;
            *finished = true;
            if (ctx && done)
                done(code, out);
            p->deleteLater();
        };
        QObject::connect(timer, &QTimer::timeout, p, [p, finish] {
            p->kill();
            finish(-1, QString());
        });
        QObject::connect(p, &QProcess::finished, p, [p, finish](int code, QProcess::ExitStatus st) {
            finish(st == QProcess::NormalExit ? code : -1, QString::fromUtf8(p->readAllStandardOutput()));
        });
        QObject::connect(p, &QProcess::errorOccurred, p, [finish](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart)
                finish(-1, QString());
        });
        timer->start(timeoutMs);
        p->start(program, args);
    }
};

} // namespace

CommandRunner *CommandRunner::system()
{
    static ProcessRunner runner;
    return &runner;
}
