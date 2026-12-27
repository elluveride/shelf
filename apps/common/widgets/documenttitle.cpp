#include "documenttitle.h"

#include "icons.h"
#include "symbols.h"
#include "theme.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMimeDatabase>
#include <QPainter>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

#include <functional>

using namespace Qt::StringLiterals;

namespace shelfui {

static QIcon pictures(const std::function<QImage(int)> &draw)
{
    QIcon out;
    for (int px : {16, 32, 48}) out.addPixmap(QPixmap::fromImage(draw(px)));
    return out;
}

QIcon documentIcon(const QString &path)
{
    using ShelfKit::Icons;
    // no lettering: at this size it is a smear
    const QString key = Icons::docKey(QFileInfo(path).fileName(), QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).name(), false);
    return pictures([&key](int px) { return Icons::renderDoc(key, px); });
}

static QIcon folderIcon(const QString &dir)
{
    using ShelfKit::Icons;
    const QString name = Icons::forFolder(dir, dir == u"/" ? u"drive-harddisk"_s : QString());
    return pictures([&name](int px) { return Icons::render(name, px, false, true); });
}

QString folderName(const QString &dir)
{
    if (dir == u"/") return QObject::tr("Computer");
    return QDir(dir).dirName();
}

// the usual menu leaves room for a tick before the text; here pictures stand there
static QMenu *pictureMenu(QWidget *parent)
{
    QMenu *m = newMenu(parent);
    QObject::connect(m, &QMenu::aboutToShow, m, [m] {
        m->setStyleSheet(m->styleSheet() + u"QMenu::item { padding-left: %1px; } QMenu::icon { padding-left: %1px; }"_s.arg(int(t::documentTitle_iconGap)));
    });
    return m;
}

void showInFinder(const QString &path)
{
    QProcess::startDetached(u"shelf-finder"_s, {u"--select"_s, QUrl::fromLocalFile(path).toString()});
}

QMenu *documentPathMenu(const QString &file, QWidget *parent)
{
    QMenu *m = pictureMenu(parent);
    m->setObjectName(u"documentPath"_s);
    m->setAttribute(Qt::WA_DeleteOnClose);
    const auto add = [m](const QIcon &icon, QString text, const QString &path) {
        QObject::connect(m->addAction(icon, text.replace(u'&', u"&&"_s)), &QAction::triggered, m, [path] { showInFinder(path); });
    };
    add(documentIcon(file), QFileInfo(file).fileName(), file);
    // a folder is shown open, with the item selected that led here
    for (QString child = QFileInfo(file).absoluteFilePath(), dir = QFileInfo(child).absolutePath();; child = dir, dir = QFileInfo(dir).absolutePath()) {
        add(folderIcon(dir), folderName(dir), child);
        if (dir == QFileInfo(dir).absolutePath()) break;
    }
    return m;
}

QString checkedName(const QString &typed, const QString &old, bool fixedSuffix, QString *why)
{
    const auto tr = [](const char *s) { return QObject::tr(s); };
    QString name = typed.trimmed();
    const auto no = [why](const QString &reason) { *why = reason; return QString(); };
    if (name.isEmpty()) return no(tr("Type a name."));
    if (name.contains(u'/')) return no(tr("A name can\u2019t contain \u201c/\u201d."));
    if (name.startsWith(u'.')) return no(tr("Names that begin with a dot are reserved for the system."));
    for (QChar c : std::as_const(name))
        if (c.category() == QChar::Other_Control) return no(tr("A name can\u2019t contain line breaks."));
    const QString had = QFileInfo(old).suffix(), has = QFileInfo(name).suffix();
    if (!had.isEmpty() && has.compare(had, Qt::CaseInsensitive) != 0 && (has.isEmpty() || fixedSuffix)) name += u'.' + had;
    // a plain text file called .rtf would be read as rich text the next time
    if (!fixedSuffix && had.compare(u"rtf"_s, Qt::CaseInsensitive) != 0 && QFileInfo(name).suffix().compare(u"rtf"_s, Qt::CaseInsensitive) == 0)
        return no(tr("Plain text can\u2019t be called .rtf. Use Format > Make Rich Text."));
    return name;
}

// "Where": the folder with its picture and the two arrows of a pop-up button
class PlaceButton : public QAbstractButton {
public:
    explicit PlaceButton(const QString &dir)
    {
        setText(folderName(dir));
        setIcon(folderIcon(dir));
        setFocusPolicy(Qt::TabFocus);
        setAccessibleName(QObject::tr("Where"));
        setAccessibleDescription(text());
    }
    QSize sizeHint() const override { return {int(t::documentTitle_placeWidth), int(t::documentTitle_fieldHeight)}; }
protected:
    void paintEvent(QPaintEvent *) override
    {
        const Theme &th = theme();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(qc(th.dark ? (isDown() ? t::portalDialog_buttonPressed_dark : t::portalDialog_button_dark)
                              : (isDown() ? t::portalDialog_buttonPressed_light : t::portalDialog_button_light)));
        p.drawRoundedRect(rect(), t::controlRadius, t::controlRadius);
        const int px = int(t::documentTitle_iconSize), pad = int(t::documentTitle_iconGap) + 2;
        icon().paint(&p, QRect(pad, (height() - px) / 2, px, px));
        p.setFont(font());
        p.setPen(th.label);
        const QPixmap arrows = symbolPixmap(u"chevron.up.chevron.down"_s, th.label, 10, devicePixelRatioF());
        const int right = width() - pad - int(arrows.deviceIndependentSize().width());
        const QRect box(pad + px + pad, 0, right - 2 * pad - px - pad, height());
        p.drawText(box, Qt::AlignLeft | Qt::AlignVCenter, fontMetrics().elidedText(text(), Qt::ElideMiddle, box.width()));
        p.drawPixmap(QPointF(right, (height() - arrows.deviceIndependentSize().height()) / 2), arrows);
        if (hasFocus()) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(th.accent, 2));
            p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), t::controlRadius, t::controlRadius);
        }
    }
};

DocumentPopover::DocumentPopover(const QString &file, bool fixedSuffix, QWidget *parent)
    : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint)
    , m_file(QFileInfo(file).absoluteFilePath()), m_dir(QFileInfo(m_file).absolutePath()), m_fixed(fixedSuffix)
    , m_name(new QLineEdit), m_where(new PlaceButton(m_dir)), m_error(new QLabel)
{
    setObjectName(u"documentPopover"_s);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    setAccessibleName(tr("Rename or move"));
    const Theme &th = theme();
    const QFont font = uiFont(t::preview_alertTextSize, QFont::Normal);
    auto *g = new QGridLayout(this);
    const int pad = int(t::documentTitle_padding);
    g->setContentsMargins(pad, pad, pad, pad);
    g->setHorizontalSpacing(int(t::documentTitle_rowGap));
    g->setVerticalSpacing(int(t::documentTitle_rowGap));
    const auto label = [&](const QString &text, int row) {
        auto *l = new QLabel(text);
        l->setFont(font);
        QPalette pal = l->palette();
        pal.setColor(QPalette::WindowText, th.label);
        l->setPalette(pal);
        l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        g->addWidget(l, row, 0);
    };
    label(tr("Name:"), 0);
    label(tr("Where:"), 1);
    m_name->setObjectName(u"documentName"_s);
    m_name->setAccessibleName(tr("Name"));
    m_name->setFont(font);
    m_name->setFixedHeight(int(t::documentTitle_fieldHeight));
    // a file's name is no prose: nothing corrects or completes it
    m_name->setInputMethodHints(Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase);
    m_name->setStyleSheet(u"QLineEdit { background: %1; border: 1px solid %2; border-radius: %3px; padding: 0 5px; color: %4; }"
                          "QLineEdit:focus { border: 2px solid %5; padding: 0 4px; }"_s
                              .arg(th.searchField.name(QColor::HexArgb), th.searchStroke.name(QColor::HexArgb))
                              .arg(int(t::controlRadius))
                              .arg(th.label.name(QColor::HexArgb), th.accent.name(QColor::HexArgb)));
    const QString name = QFileInfo(m_file).fileName();
    m_name->setText(name);
    m_name->setSelection(0, int(name.size() - (QFileInfo(name).suffix().isEmpty() ? 0 : QFileInfo(name).suffix().size() + 1)));
    g->addWidget(m_name, 0, 1);
    m_where->setObjectName(u"documentWhere"_s);
    m_where->setFont(font);
    g->addWidget(m_where, 1, 1);
    m_error->setObjectName(u"documentError"_s);
    m_error->setTextFormat(Qt::PlainText);
    m_error->setFont(uiFont(t::preview_subtitleSize, QFont::Normal));
    m_error->setWordWrap(true);
    QPalette red = m_error->palette();
    red.setColor(QPalette::WindowText, qc(th.dark ? t::portalDialog_error_dark : t::portalDialog_error_light));
    m_error->setPalette(red);
    m_error->hide();
    g->addWidget(m_error, 2, 1);
    g->setColumnStretch(1, 1);
    setFixedWidth(int(t::documentTitle_width));
    connect(m_name, &QLineEdit::returnPressed, this, [this] { apply(m_dir); });
    connect(m_name, &QLineEdit::textEdited, this, [this] { m_error->hide(); adjustSize(); });
    connect(m_where, &QAbstractButton::clicked, this, [this] {
        QMenu *m = places();
        m->popup(m_where->mapToGlobal(QPoint(0, 0)), m->actions().value(0));
    });
}

QMenu *DocumentPopover::places()
{
    QMenu *m = pictureMenu(this);
    m->setObjectName(u"documentPlaces"_s);
    m->setAttribute(Qt::WA_DeleteOnClose);
    QStringList dirs{m_dir};
    for (const auto l : {QStandardPaths::DesktopLocation, QStandardPaths::DocumentsLocation, QStandardPaths::DownloadLocation, QStandardPaths::HomeLocation})
        if (const QString dir = QStandardPaths::writableLocation(l); QFileInfo(dir).isDir() && !dirs.contains(dir)) dirs << dir;
    for (const QString &dir : std::as_const(dirs)) {
        connect(m->addAction(folderIcon(dir), folderName(dir).replace(u'&', u"&&"_s)), &QAction::triggered, this, [this, dir] {
            if (dir != m_dir) apply(dir);
        });
        if (dir == m_dir) m->addSeparator();
    }
    m->addSeparator();
    connect(m->addAction(tr("Other\u2026")), &QAction::triggered, this, &DocumentPopover::chooseFolder);
    return m;
}

void DocumentPopover::chooseFolder()
{
    // the panel takes the popover's place; what was typed goes along
    QWidget *over = parentWidget() ? parentWidget()->window() : nullptr;
    auto *panel = new QFileDialog(over, tr("Move"), m_dir);
    panel->setAttribute(Qt::WA_DeleteOnClose);
    panel->setFileMode(QFileDialog::Directory);
    panel->setOption(QFileDialog::ShowDirsOnly);
    panel->setLabelText(QFileDialog::Accept, tr("Move"));
    panel->setWindowModality(Qt::WindowModal);
    setAttribute(Qt::WA_DeleteOnClose, false);
    hide();
    connect(panel, &QFileDialog::fileSelected, this, [this](const QString &dir) { if (!dir.isEmpty()) apply(dir); });
    connect(panel, &QDialog::finished, this, [this] { if (!isVisible()) deleteLater(); }, Qt::QueuedConnection);
    panel->open();
}

void DocumentPopover::apply(const QString &folder)
{
    QString why;
    const QString name = checkedName(m_name->text(), m_file, m_fixed, &why);
    if (name.isEmpty()) return complain(why);
    const QString to = QDir(folder).filePath(name);
    if (to == m_file) {
        close();
        return;
    }
    Q_EMIT wanted(to);
}

void DocumentPopover::complain(const QString &why)
{
    m_error->setText(why);
    m_error->show();
    m_error->setMinimumHeight(m_error->heightForWidth(width() - m_name->x() - int(t::documentTitle_padding)));
    adjustSize();
    m_name->setFocus();
    m_name->selectAll();
}

void DocumentPopover::showAt(const QPoint &inParent)
{
    adjustSize();
    move(parentWidget()->mapToGlobal(inParent - QPoint(int(t::documentTitle_tipInset), 0)));
    show();
    m_name->setFocus();
}

void DocumentPopover::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape || (e->key() == Qt::Key_Period && e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier))) close();
    else QWidget::keyPressEvent(e);
}

void DocumentPopover::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = theme().dark;
    p.setPen(QPen(qc(dark ? t::portalDialog_stroke_dark : t::portalDialog_stroke_light), 1));
    p.setBrush(qc(dark ? t::portalDialog_background_dark : t::portalDialog_background_light));
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), t::documentTitle_radius, t::documentTitle_radius);
}

} // namespace shelfui
