#include "archivewindow.h"
#include "alert.h"
#include "symbols.h"
#include "theme.h"

#include <QCloseEvent>
#include <QFileInfo>
#include <QIcon>
#include <QKeyEvent>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QStandardPaths>
#include <QThread>

using namespace Qt::StringLiterals;
using namespace shelfui;
using Archive::Result;

ArchiveWindow::ArchiveWindow(QWidget *parent) : QWidget(parent)
{
    setWindowTitle(tr("Archive Utility"));
    const int lines = int(t::archive_titleSize * 1.3 + t::archive_barHeight + t::archive_detailSize * 1.4 + 2 * t::archive_lineGap);
    setFixedSize(int(t::archive_width), lines + 2 * int(t::archive_inset));
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    m_showAfter.setSingleShot(true);
    m_showAfter.setInterval(int(t::archive_showAfterMs));
    connect(&m_showAfter, &QTimer::timeout, this, &QWidget::show);
    m_tick.setInterval(100);
    connect(&m_tick, &QTimer::timeout, this, qOverload<>(&QWidget::update));
}

ArchiveWindow::~ArchiveWindow()
{
    m_stop = true;
    if (m_thread) m_thread->wait();
}

void ArchiveWindow::expand(const QStringList &archives)
{
    for (const QString &a : archives) m_queue.append({{a}, {}, false});
    if (!m_thread) next();
}

void ArchiveWindow::compress(const QStringList &paths, const QString &dir)
{
    m_queue.append({paths, dir, true});
    if (!m_thread) next();
}

void ArchiveWindow::cancel() { m_stop = true; }

void ArchiveWindow::next()
{
    if (m_queue.isEmpty()) {
        m_showAfter.stop();
        m_tick.stop();
        hide();
        Q_EMIT finished();
        return;
    }
    run(m_queue.takeFirst());
}

void ArchiveWindow::run(const Job &job, const QString &password)
{
    m_job = job;
    m_stop = false;
    m_done = m_total = 0;
    m_since.start();
    m_tick.start();
    if (!isVisible()) m_showAfter.start();
    QByteArray key = password.toUtf8();
    auto result = std::make_shared<Result>();
    m_thread = QThread::create([this, job, key, result]() mutable {
        const Archive::Report report = [this](const Archive::Progress &p) {
            m_done = p.done;
            m_total = p.total;
            return !m_stop;
        };
        *result = job.compress ? Archive::compress(job.paths, job.dir, report) : Archive::expand(job.paths.first(), key, report);
        key.fill('\0');
    });
    key.fill('\0');
    connect(m_thread, &QThread::finished, this, [this, job, result] {
        m_thread->deleteLater();
        m_thread = nullptr;
        m_tick.stop();
        done(job, *result);
    });
    m_thread->start();
}

QString ArchiveWindow::name(const Job &job) const
{
    return job.paths.size() == 1 ? tr("\u201c%1\u201d").arg(QFileInfo(job.paths.first()).fileName()) : tr("%n items", nullptr, int(job.paths.size()));
}

void ArchiveWindow::done(const Job &job, const Result &r)
{
    m_showAfter.stop();
    switch (r.status) {
    case Result::Ok:
        Q_EMIT made(r.path);
        next();
        return;
    case Result::Cancelled:
        m_failed = true;
        next();
        return;
    case Result::NeedsPassword: ask(job, false); return;
    case Result::WrongPassword: ask(job, true); return;
    case Result::Failed:
        problem(job.compress ? tr("Unable to compress %1.").arg(name(job)) : tr("Unable to expand %1.").arg(name(job)), r.reason);
        return;
    }
}

void ArchiveWindow::ask(const Job &job, bool wrong)
{
    Alert::ask(isVisible() ? this : nullptr,
               {tr("Enter the password for %1.").arg(name(job)), tr("The archive is protected with a password."),
                {{u"cancel"_s, tr("Cancel"), AlertButton::Cancel}, {u"open"_s, tr("Expand"), AlertButton::Default}}, true, wrong ? tr("The password is incorrect.") : QString()},
               [this, job](const QString &id, const QString &password) {
                   if (id == u"open") {
                       run(job, password);
                   } else {
                       m_failed = true;
                       next();
                   }
               });
}

void ArchiveWindow::problem(const QString &title, const QString &reason)
{
    m_failed = true;
    Alert::ask(isVisible() ? this : nullptr, {title, reason, {}, false, {}}, [this](const QString &, const QString &) { next(); });
}

// ---------------------------------------------------------------- the window
QString ArchiveWindow::detail() const
{
    if (m_stop) return tr("Stopping\u2026");
    const qint64 done = m_done, total = m_total;
    if (total <= 0) return tr("Preparing\u2026");
    const QLocale l;
    const auto size = [&](qint64 n) { return l.formattedDataSize(n, 1, QLocale::DataSizeSIFormat); };
    QString s = tr("%1 of %2").arg(size(done), size(total));
    const qint64 ms = m_since.elapsed();
    if (ms > 2000 && done > 0 && done < total) {
        const int left = int((total - done) * (ms / 1000.0) / done) + 1;
        s += u" \u2014 "_s + (left < 60 ? tr("About %n seconds", nullptr, left).replace(u"%n"_s, QString::number(left)) : tr("About %1 minutes").arg((left + 59) / 60));
    }
    return s;
}

QRectF ArchiveWindow::cancelRect() const
{
    const qreal s = t::archive_cancelSize, y = t::archive_inset + t::archive_titleSize * 1.3 + t::archive_lineGap + t::archive_barHeight / 2;
    return {width() - t::archive_inset - s, y - s / 2, s, s};
}

void ArchiveWindow::paintEvent(QPaintEvent *)
{
    const Theme &th = theme();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), qc(th.dark ? t::window_background_dark : t::window_background_light));
    const qreal inset = t::archive_inset, icon = t::archive_iconSize;
    static const QString art = [] {
        const QString shipped = QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"shelf/icons/256/archive-utility.png"_s);
        return shipped.isEmpty() ? QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"shelf/apple-assets/raw/icons/archive-utility.png"_s) : shipped;
    }();
    const QIcon picture = art.isEmpty() ? QIcon::fromTheme(u"shelf-archive-utility"_s, QIcon::fromTheme(u"application-x-archive"_s)) : QIcon(art);
    picture.paint(&p, QRectF(inset, (height() - icon) / 2, icon, icon).toRect());
    const qreal x = inset + icon + t::archive_gap;
    qreal y = inset;
    const qreal w = width() - x - inset;
    p.setFont(uiFont(t::archive_titleSize, QFont::DemiBold));
    p.setPen(th.label);
    const qreal titleH = t::archive_titleSize * 1.3;
    const QString title = (m_job.compress ? tr("Compressing %1\u2026") : tr("Expanding %1\u2026")).arg(m_job.paths.isEmpty() ? QString() : name(m_job));
    p.drawText(QRectF(x, y, w, titleH), Qt::AlignLeft | Qt::AlignVCenter, p.fontMetrics().elidedText(title, Qt::ElideMiddle, int(w)));
    y += titleH + t::archive_lineGap;
    const QRectF bar(x, y, w - t::archive_cancelSize - t::archive_gap, t::archive_barHeight);
    p.setPen(Qt::NoPen);
    p.setBrush(th.separator);
    p.drawRoundedRect(bar, bar.height() / 2, bar.height() / 2);
    const qint64 total = m_total;
    if (total > 0) {
        p.setBrush(th.accent);
        QRectF filled = bar;
        filled.setWidth(std::max(bar.height(), bar.width() * std::min(1.0, double(m_done) / total)));
        p.drawRoundedRect(filled, bar.height() / 2, bar.height() / 2);
    }
    const QRectF c = cancelRect();
    p.setBrush(m_hover ? th.secondaryLabel : th.tertiaryLabel);
    p.drawEllipse(c);
    p.setPen(QPen(qc(th.dark ? t::window_background_dark : t::window_background_light), 1.5, Qt::SolidLine, Qt::RoundCap));
    const qreal d = c.width() * 0.19;
    p.drawLine(c.center() + QPointF(-d, -d), c.center() + QPointF(d, d));
    p.drawLine(c.center() + QPointF(-d, d), c.center() + QPointF(d, -d));
    y += t::archive_barHeight + t::archive_lineGap;
    p.setFont(uiFont(t::archive_detailSize, QFont::Normal));
    p.setPen(th.secondaryLabel);
    p.drawText(QRectF(x, y, w, t::archive_detailSize * 1.4), Qt::AlignLeft | Qt::AlignVCenter, detail());
}

void ArchiveWindow::mousePressEvent(QMouseEvent *e)
{
    if (cancelRect().adjusted(-4, -4, 4, 4).contains(e->position())) cancel();
}

void ArchiveWindow::mouseMoveEvent(QMouseEvent *e)
{
    const bool hover = cancelRect().contains(e->position());
    if (hover != m_hover) { m_hover = hover; update(); }
}

void ArchiveWindow::leaveEvent(QEvent *) { m_hover = false; update(); }

void ArchiveWindow::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape || (e->key() == Qt::Key_Period && e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier))) cancel();
    else QWidget::keyPressEvent(e);
}

void ArchiveWindow::closeEvent(QCloseEvent *e)
{
    m_queue.clear();
    if (!m_thread) return;
    cancel();
    e->ignore();   // it goes when the work has stopped and cleaned up
}
