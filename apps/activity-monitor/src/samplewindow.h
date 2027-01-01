// "Sample of …": the report of samplereport.h, taken in a thread of its own
#pragma once

#include <QWidget>

#include <atomic>
#include <memory>

class QPlainTextEdit;
class Sampler;

namespace am {

class PillButton;

class SampleWindow : public QWidget
{
    Q_OBJECT
public:
    SampleWindow(const QString &name, qint64 pid, quint64 startTicks, QWidget *parent = nullptr, int ms = 3000);
    ~SampleWindow() override;
    QString report() const;      // empty while it samples
    bool saveTo(const QString &path, QString *error);

private:
    void start();
    void save();
    void applyTheme();

    QString m_name;
    qint64 m_pid;
    quint64 m_startTicks;
    int m_ms;
    bool m_ready = false;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    QPlainTextEdit *m_text;
    PillButton *m_save, *m_again;
};

} // namespace am
