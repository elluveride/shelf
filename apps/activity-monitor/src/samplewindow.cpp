#include "samplewindow.h"

#include "chrome.h"
#include "dialogs.h"
#include "overlayscroll.h"
#include "safesave.h"
#include "samplereport.h"
#include "theme.h"

#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QPlainTextEdit>
#include <QPointer>
#include <QShortcut>
#include <QStandardPaths>
#include <QThread>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace am {

SampleWindow::SampleWindow(const QString &name, qint64 pid, quint64 startTicks, QWidget *parent, int ms)
    : QWidget(parent, Qt::Window)
    , m_name(name)
    , m_pid(pid)
    , m_startTicks(startTicks)
    , m_ms(ms)
    , m_text(new QPlainTextEdit(this))
    , m_save(new PillButton(u"Save\u2026"_s, false, this))
    , m_again(new PillButton(u"Sample Again"_s, false, this))
{
    setAttribute(Qt::WA_DeleteOnClose);
    setAutoFillBackground(true);
    setWindowTitle(u"Sample of %1"_s.arg(name));
    const int pad = qRound(m::panelInset * 1.5);
    auto *col = new QVBoxLayout(this);
    col->setContentsMargins(pad, pad, pad, pad);
    col->setSpacing(pad * 2 / 3);
    m_text->setReadOnly(true);
    m_text->setFrameShape(QFrame::NoFrame);
    m_text->setAccessibleName(u"Sample"_s);
    shelfui::installScroll(m_text);
    col->addWidget(m_text, 1);
    auto *row = new QHBoxLayout;
    row->addWidget(m_again);
    row->addStretch(1);
    row->addWidget(m_save);
    col->addLayout(row);
    m_save->setObjectName(u"saveSample"_s);
    m_again->setObjectName(u"sampleAgain"_s);
    connect(m_save, &QAbstractButton::clicked, this, &SampleWindow::save);
    connect(m_again, &QAbstractButton::clicked, this, &SampleWindow::start);
    for (const auto &keys : {QKeySequence(Qt::CTRL | Qt::Key_W), QKeySequence(Qt::META | Qt::Key_W)})
        connect(new QShortcut(keys, this), &QShortcut::activated, this, &QWidget::close);
    for (const auto &keys : {QKeySequence(Qt::CTRL | Qt::Key_S), QKeySequence(Qt::META | Qt::Key_S)})
        connect(new QShortcut(keys, this), &QShortcut::activated, m_save, &QAbstractButton::click);
    connect(Theme::instance(), &Theme::changed, this, &SampleWindow::applyTheme);
    applyTheme();
    resize(qRound(m::panelWidth), qRound(m::panelHeight * 4.2));
    start();
}

SampleWindow::~SampleWindow() { *m_cancel = true; }   // the thread ends by itself and finds nobody to tell

void SampleWindow::start()
{
    m_ready = false;
    m_save->setEnabled(false);
    m_again->setEnabled(false);
    m_text->setPlainText(u"Looking at what %1 does for %2 seconds\u2026"_s.arg(m_name).arg(m_ms / 1000.0));
    m_cancel = std::make_shared<std::atomic<bool>>(false);
    auto *thread = QThread::create([self = QPointer<SampleWindow>(this), app = QCoreApplication::instance(), cancel = m_cancel, name = m_name, pid = m_pid, ticks = m_startTicks, ms = m_ms] {
        const ProcessSample s = sampleProcess(pid, ticks, ms, 10, *cancel);
        if (*cancel) return;
        const CallStacks stacks = s.end == ProcessSample::End::Complete ? callStacks(pid, ticks) : CallStacks{{}, u"The process has quit."_s};
        const QString text = sampleReport(name, pid, s, stacks);
        QMetaObject::invokeMethod(app, [self, cancel, text] {
            if (!self || *cancel) return;
            self->m_ready = true;
            self->m_text->setPlainText(text);
            self->m_save->setEnabled(true);
            self->m_again->setEnabled(true);
        });
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start(QThread::LowPriority);
}

QString SampleWindow::report() const { return m_ready ? m_text->toPlainText() : QString(); }

bool SampleWindow::saveTo(const QString &path, QString *error)
{
    const QString aside = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/shelf/activity-monitor"_s;
    QDir().mkpath(aside);
    const auto done = SafeSave::write(path, report().toUtf8(), SafeSave::stamp(path), aside);
    if (!done && error) *error = done.reason;
    return bool(done);
}

void SampleWindow::save()
{
    QString file = u"Sample of %1.txt"_s.arg(m_name);
    file.replace(u'/', u':');
    const QString path = QFileDialog::getSaveFileName(this, u"Save"_s, QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + u'/' + file, u"Text (*.txt)"_s);
    QString error;
    if (!path.isEmpty() && !saveTo(path, &error)) {
        MessageAlert alert(u"The sample could not be saved."_s, error, this);
        alert.exec();
    }
}

void SampleWindow::applyTheme()
{
    setPalette(Theme::instance()->palette());
    setFont(Theme::instance()->font(m::textSize));
    m_text->setFont(font());
}

} // namespace am
