#include "extrapackages.h"

#include <QFileInfo>
#include <QStandardPaths>

#include <algorithm>

using namespace Qt::StringLiterals;

static const QString kJob = u"extra"_s;

ExtraPackages::ExtraPackages(QObject *parent)
    : QObject(parent)
{
    using B = appstore::PackageBackend;
    connect(&m_backend, &B::progress, this, [this](const QString &, double fraction) {
        m_progress = std::max(0.0, fraction);
        Q_EMIT changed();
    });
    connect(&m_backend, &B::question, this, [this](const QString &, const QVariantMap &sheet) {
        m_question = sheet;
        Q_EMIT changed();
    });
    connect(&m_backend, &B::finished, this, [this](const QString &, bool ok, const QString &error) {
        m_busy = false;
        m_question = {};
        m_error = ok ? QString() : error;
        Q_EMIT changed();
    });
}

QString ExtraPackages::command() const
{
    QString out = u"sudo pacman -Syu"_s;
    for (const QString &p : m_packages)
        out += u' ' + p.section(u'/', -1);
    return out;
}

bool ExtraPackages::installed() const
{
    return std::all_of(m_files.cbegin(), m_files.cend(), [](const QString &f) {
        return f.startsWith(u'/') ? QFileInfo::exists(f) : !QStandardPaths::findExecutable(f).isEmpty();
    });
}

void ExtraPackages::install()
{
    if (m_busy || !possible()) return;
    m_busy = true;
    m_progress = 0;
    m_error.clear();
    m_backend.installPackages(kJob, m_packages);
    Q_EMIT changed();
}

void ExtraPackages::answer(bool yes)
{
    m_question = {};
    m_backend.answer(kJob, yes);
    Q_EMIT changed();
}

void ExtraPackages::cancel() { m_backend.cancel(kJob); }
