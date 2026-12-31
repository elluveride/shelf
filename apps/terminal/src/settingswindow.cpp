#include "settingswindow.h"

#include "overlayscroll.h"
#include "theme.h"
#include "uifont.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPointer>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

using namespace shelfui;

ColorWell::ColorWell(QWidget *parent) : QAbstractButton(parent)
{
    setFixedSize(sizeHint());
    connect(this, &QAbstractButton::clicked, this, [this] {
        const QColor c = QColorDialog::getColor(m_color, window(), toolTip());
        if (c.isValid())
            Q_EMIT picked(c);
    });
}

void ColorWell::setColor(const QColor &c)
{
    m_color = c;
    update();
}

void ColorWell::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (!isEnabled())
        p.setOpacity(0.4);
    p.setPen(QPen(theme().separator, 1));
    p.setBrush(m_color);
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), t::controlRadius, t::controlRadius);
}

// the profile as Terminal's list shows it: a small window with its text
static QIcon preview(const TermProfile &p, qreal dpr)
{
    const QSize size(44, 32);
    QPixmap pm(size * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter g(&pm);
    g.setRenderHint(QPainter::Antialiasing);
    g.setPen(QPen(theme().separator, 1));
    g.setBrush(p.background);
    g.drawRoundedRect(QRectF(QPointF(), size).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
    QFont f = Profile::terminalFont(p);
    f.setPixelSize(9);
    g.setFont(f);
    g.setPen(p.text);
    g.drawText(QRectF(5, 4, 34, 12), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("ls -a"));
    g.fillRect(QRectF(5, 19, 5, 8), p.cursor);
    return QIcon(pm);
}

SettingsWindow *SettingsWindow::open(QWidget *from)
{
    static QPointer<SettingsWindow> w;
    if (!w)
        w = new SettingsWindow(from);
    w->show();
    w->raise();
    w->activateWindow();
    return w;
}

SettingsWindow::SettingsWindow(QWidget *parent) : QDialog(parent)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("Profiles"));
    setFont(uiFont(13, QFont::Normal));
    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(20, 18, 20, 20);
    root->setSpacing(20);

    auto *left = new QVBoxLayout;
    left->setSpacing(8);
    m_list = new QListWidget;
    m_list->setObjectName(QStringLiteral("profiles"));
    installScroll(m_list, [] { return shelfui::theme().dark; });
    m_list->setIconSize({44, 32});
    m_list->setFixedWidth(200);
    m_list->setMinimumHeight(330);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    left->addWidget(m_list, 1);
    auto *row = new QHBoxLayout;
    row->setSpacing(6);
    const auto button = [&](const QString &text, const QString &tip) {
        auto *b = new QToolButton;
        b->setText(text);
        b->setToolTip(tip);
        row->addWidget(b);
        return b;
    };
    m_add = button(QStringLiteral("+"), tr("New profile, like this one"));
    m_add->setObjectName(QStringLiteral("add"));
    m_remove = button(QStringLiteral("\u2212"), QString());
    m_remove->setObjectName(QStringLiteral("remove"));
    row->addStretch(1);
    m_default = button(tr("Default"), tr("New windows use this profile"));
    m_default->setObjectName(QStringLiteral("default"));
    left->addLayout(row);
    root->addLayout(left);

    auto *form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(10);
    const auto well = [&](const QString &label, QColor TermProfile::*member) {
        auto *w = new ColorWell;
        w->setToolTip(label);
        form->addRow(label + u':', w);
        connect(w, &ColorWell::picked, this, [this, member](const QColor &c) { change([&](TermProfile &p) { p.*member = c; }); });
        return w;
    };
    m_family = new QComboBox;
    m_family->addItem(QString(), QString());   // the one of System Settings, named below
    const auto nameStandard = [this] {
        const QString chosen = ShelfKit::UiFont::instance()->fixed();
        m_family->setItemText(0, chosen.isEmpty() ? (QFontDatabase::hasFamily(QStringLiteral("SF Mono")) ? QStringLiteral("SF Mono") : QStringLiteral("JetBrains Mono")) : tr("Default (%1)").arg(chosen));
    };
    nameStandard();
    connect(ShelfKit::UiFont::instance(), &ShelfKit::UiFont::changed, this, nameStandard);
    for (const QString &f : QFontDatabase::families())
        if (QFontDatabase::isFixedPitch(f) && !QFontDatabase::isPrivateFamily(f) && f != u"SF Mono")
            m_family->addItem(f, f);
    m_family->setMaximumWidth(200);
    connect(m_family, &QComboBox::activated, this, [this] { change([&](TermProfile &p) { p.family = m_family->currentData().toString(); }); });
    form->addRow(tr("Font:"), m_family);
    const auto spin = [&](const QString &label, int from, int to, int TermProfile::*member) {
        auto *s = new QSpinBox;
        s->setRange(from, to);
        s->setKeyboardTracking(false);
        form->addRow(label, s);
        connect(s, &QSpinBox::valueChanged, this, [this, member](int v) { change([&](TermProfile &p) { p.*member = v; }); });
        return s;
    };
    m_size = spin(tr("Size:"), 6, 72, &TermProfile::size);
    m_size->setObjectName(QStringLiteral("size"));
    m_text = well(tr("Text"), &TermProfile::text);
    m_background = well(tr("Background"), &TermProfile::background);
    m_cursor = well(tr("Cursor"), &TermProfile::cursor);
    m_opacity = spin(tr("Opacity:"), 10, 100, &TermProfile::opacity);
    m_opacity->setObjectName(QStringLiteral("opacity"));
    m_opacity->setSuffix(QStringLiteral(" %"));
    m_opacity->setSingleStep(5);
    m_blur = new QCheckBox(tr("Blur what shows through"));
    m_blur->setObjectName(QStringLiteral("blur"));
    connect(m_blur, &QCheckBox::toggled, this, [this](bool on) { change([&](TermProfile &p) { p.blur = on; }); });
    form->addRow(QString(), m_blur);
    m_shape = new QComboBox;
    m_shape->addItems({tr("Block"), tr("Vertical Bar"), tr("Underline")});
    connect(m_shape, &QComboBox::activated, this, [this](int i) { change([&](TermProfile &p) { p.cursorShape = i; }); });
    form->addRow(tr("Cursor shape:"), m_shape);
    m_blink = new QCheckBox(tr("Blink cursor"));
    connect(m_blink, &QCheckBox::toggled, this, [this](bool on) { change([&](TermProfile &p) { p.blink = on; }); });
    form->addRow(QString(), m_blink);
    m_columns = spin(tr("Columns:"), 20, 400, &TermProfile::columns);
    m_lines = spin(tr("Rows:"), 5, 200, &TermProfile::lines);
    m_note = new QLabel;
    m_note->setWordWrap(true);
    m_note->setFont(uiFont(11, QFont::Normal));
    m_note->setFixedWidth(240);
    form->addRow(QString(), m_note);
    root->addLayout(form, 1);

    connect(m_list, &QListWidget::currentRowChanged, this, &SettingsWindow::showProfile);
    connect(m_list, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {   // renamed
        if (m_filling)
            return;
        const QString was = item->data(Qt::UserRole).toString(), now = item->text().trimmed();
        Profile *store = Profile::instance();
        TermProfile p = store->profile(was);
        if (now.isEmpty() || now == was || p.builtIn) {
            fillList();
            return;
        }
        p.name = store->unusedName(now);
        const bool standard = store->defaultName() == was;
        store->save(p);
        if (standard)
            store->setDefault(p.name);
        store->remove(was);
        fillList();
        for (int i = 0; i < m_list->count(); ++i)
            if (m_list->item(i)->data(Qt::UserRole) == p.name)
                m_list->setCurrentRow(i);
    });
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) { if (item->flags() & Qt::ItemIsEditable) m_list->editItem(item); });
    connect(m_add, &QAbstractButton::clicked, this, [this] {
        TermProfile p = Profile::instance()->profile(selected());
        p.name = Profile::instance()->unusedName(p.builtIn ? tr("%1 copy").arg(p.name) : p.name);
        p.builtIn = p.followsAppearance = false;
        Profile::instance()->save(p);
        fillList();
        m_list->setCurrentRow(m_list->count() - 1);
    });
    connect(m_remove, &QAbstractButton::clicked, this, [this] {
        Profile::instance()->remove(selected());
        fillList();
    });
    connect(m_default, &QAbstractButton::clicked, this, [this] {
        Profile::instance()->setDefault(selected());
        fillList();
    });
    connect(Profile::instance(), &Profile::changed, this, [this] { applyTheme(); fillList(); });
    applyTheme();
    fillList();
    const QString standard = Profile::instance()->defaultName();
    for (int i = 0; i < m_list->count(); ++i)
        if (m_list->item(i)->data(Qt::UserRole) == standard)
            m_list->setCurrentRow(i);
}

QString SettingsWindow::selected() const
{
    return m_list->currentItem() ? m_list->currentItem()->data(Qt::UserRole).toString() : QString();
}

void SettingsWindow::applyTheme()
{
    setDarkTheme(Profile::instance()->dark());
    const Theme &th = theme();
    QPalette p = palette();
    p.setColor(QPalette::Window, qc(th.dark ? t::window_background_dark : t::window_background_light));
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(role, th.label);
    p.setColor(QPalette::Accent, th.accent);
    p.setColor(QPalette::Highlight, th.accent);
    setPalette(p);
    QPalette note = p;
    note.setColor(QPalette::WindowText, th.secondaryLabel);
    m_note->setPalette(note);
    const auto c = [](const QColor &x) { return x.name(QColor::HexArgb); };
    m_list->setStyleSheet(QStringLiteral("QListWidget { background: %1; border: 1px solid %2; border-radius: 8px; padding: 4px; color: %3; }"
                                         "QListWidget::item { border-radius: 5px; padding: 3px; }"
                                         "QListWidget::item:selected { background: %4; color: white; }")
                              .arg(c(th.searchField), c(th.separator), c(th.label), c(th.accent)));
}

void SettingsWindow::fillList()
{
    const QString keep = selected();
    Profile *store = Profile::instance();
    m_filling = true;
    m_list->blockSignals(true);
    m_list->clear();
    int row = 0;
    for (const TermProfile &raw : store->profiles()) {
        const TermProfile p = store->profile(raw.name);
        auto *i = new QListWidgetItem(preview(p, devicePixelRatioF()), p.name);
        i->setData(Qt::UserRole, p.name);
        if (!p.builtIn)
            i->setFlags(i->flags() | Qt::ItemIsEditable);
        if (p.name == store->defaultName()) {
            QFont f = m_list->font();
            f.setBold(true);
            i->setFont(f);
            i->setToolTip(tr("Default"));
        }
        m_list->addItem(i);
        if (p.name == keep)
            row = m_list->count() - 1;
    }
    m_list->setCurrentRow(row);
    m_list->blockSignals(false);
    m_filling = false;
    showProfile();
}

void SettingsWindow::showProfile()
{
    const TermProfile p = Profile::instance()->profile(selected());
    m_filling = true;
    m_text->setColor(p.text);
    m_background->setColor(p.background);
    m_cursor->setColor(p.cursor);
    for (ColorWell *w : {m_text, m_background, m_cursor})
        w->setEnabled(!p.followsAppearance);
    m_family->setCurrentIndex(qMax(0, m_family->findData(p.family)));
    m_size->setValue(p.size);
    m_shape->setCurrentIndex(p.cursorShape);
    m_blink->setChecked(p.blink);
    m_opacity->setValue(p.opacity);
    m_blur->setChecked(p.blur);
    m_blur->setEnabled(p.opacity < 100);
    m_columns->setValue(p.columns);
    m_lines->setValue(p.lines);
    m_note->setText(p.followsAppearance ? tr("Basic follows Light and Dark Mode. Add a profile to choose its colors.") : QString());
    m_remove->setToolTip(p.builtIn ? tr("Back to how it came") : tr("Delete this profile"));
    m_default->setEnabled(p.name != Profile::instance()->defaultName());
    m_filling = false;
}

void SettingsWindow::change(const std::function<void(TermProfile &)> &f)
{
    if (m_filling)
        return;
    TermProfile p = Profile::instance()->profile(selected());
    f(p);
    Profile::instance()->save(p);
}
