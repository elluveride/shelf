#include "speech.h"
#include "launch.h"

#include <QStandardPaths>
#include <QTimer>

using namespace Qt::StringLiterals;

static constexpr qsizetype kMost = 200'000;   // characters: hours of speech

Speech::Speech(std::function<QString()> selection, QObject *parent)
    : QObject(parent), m_selection(std::move(selection))
{
}

Speech::~Speech()
{
    for (const auto &p : {m_reader, m_voice})
        if (p) {
            p->disconnect(this);
            p->terminate();
            if (!p->waitForFinished(700)) p->kill();
        }
}

void Speech::setReader(bool on)
{
    if (on == m_wanted) return;
    m_wanted = on;
    if (on) return startReader();
    if (m_reader) {
        m_reader->setProperty("ending", true);
        m_reader->terminate();
    }
}

void Speech::startReader()
{
    if (!m_wanted || reading()) return;      // still ending: its `finished` comes back here
    const QString program = QStandardPaths::findExecutable(u"orca"_s);
    if (program.isEmpty()) {
        m_wanted = false;
        Q_EMIT missing(u"orca"_s);
        return;
    }
    auto *p = new QProcess(this);
    m_reader = p;
    p->setStandardOutputFile(QProcess::nullDevice());
    p->setStandardErrorFile(QProcess::nullDevice());
    connect(p, &QProcess::finished, this, [this, p] {
        p->deleteLater();
        if (m_reader == p) m_reader = nullptr;
        if (!m_wanted) return;
        // ended by itself, or switched off and on again meanwhile
        if (m_ran.elapsed() < 10'000 && !p->property("ending").toBool()) {
            m_wanted = false;
            Q_EMIT gaveUp();
        } else {
            QTimer::singleShot(1000, this, &Speech::startReader);
        }
    });
    m_ran.start();
    p->start(program, {u"--replace"_s});     // one that a shell before this one left behind
}

void Speech::speakSelection(int rate)
{
    const QString program = QStandardPaths::findExecutable(u"spd-say"_s);
    if (program.isEmpty()) return void(Q_EMIT missing(u"spd-say"_s));
    if (speaking()) {
        m_voice->disconnect(this);
        connect(m_voice, &QProcess::finished, m_voice, &QObject::deleteLater);
        m_voice->kill();
        m_voice = nullptr;
        Launch::detached(program, {u"--cancel"_s});   // what it has already handed over
        return;
    }
    const QString text = m_selection().trimmed().left(kMost);
    if (text.isEmpty()) return void(Q_EMIT nothingSelected());
    auto *p = new QProcess(this);
    m_voice = p;
    p->setStandardOutputFile(QProcess::nullDevice());
    p->setStandardErrorFile(QProcess::nullDevice());
    connect(p, &QProcess::finished, this, [this, p] {
        p->deleteLater();
        if (m_voice == p) m_voice = nullptr;
    });
    // through a pipe: everybody can read a program's arguments
    p->start(program, {u"--pipe-mode"_s, u"--wait"_s, u"--application-name"_s, u"shelf"_s, u"--rate"_s, QString::number(rate)});
    p->write(text.toUtf8() + '\n');
    p->closeWriteChannel();
}
