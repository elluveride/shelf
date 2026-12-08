#include "adjustsize.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QVBoxLayout>

#include <algorithm>

using namespace Qt::StringLiterals;

static constexpr double kCmPerInch = 2.54;

SizeModel::SizeModel(const QSize &pixels, double ppi)
    : m_origW(std::max(1, pixels.width())), m_origH(std::max(1, pixels.height())), m_origPpi(ppi > 0 ? ppi : 72),
      m_w(m_origW), m_h(m_origH), m_ppi(m_origPpi) {}

double SizeModel::toUnit(double px, double orig) const {
    switch (m_unit) {
    case Pixels: return px;
    case Percent:
        // resampling: share of the original pixels; otherwise share of the original print size
        return m_resample ? px / orig * 100 : (px / m_ppi) / (orig / m_origPpi) * 100;
    case Inches: return px / m_ppi;
    case Centimeters: return px / m_ppi * kCmPerInch;
    }
    return px;
}

double SizeModel::fromUnit(double value, double orig) const {
    switch (m_unit) {
    case Pixels: return value;
    case Percent: return orig * value / 100;
    case Inches: return value * m_ppi;
    case Centimeters: return value / kCmPerInch * m_ppi;
    }
    return value;
}

void SizeModel::setAxis(double value, bool horizontal) {
    double &px = horizontal ? m_w : m_h;
    double &other = horizontal ? m_h : m_w;
    const double orig = horizontal ? m_origW : m_origH;
    if (!m_resample) {
        // pixels are fixed: a new print size means a new resolution
        if (value <= 0) return;
        switch (m_unit) {
        case Pixels: return;
        case Percent: m_ppi = m_origPpi * 100 / value; return;
        case Inches: m_ppi = px / value; return;
        case Centimeters: m_ppi = px / (value / kCmPerInch); return;
        }
        return;
    }
    const double ratio = other / px;
    px = std::max(1.0, fromUnit(value, orig));
    if (keepProportions())
        other = std::max(1.0, px * ratio);
}

void SizeModel::setWidth(double value) { setAxis(value, true); }
void SizeModel::setHeight(double value) { setAxis(value, false); }

void SizeModel::setResolution(double ppi) {
    if (ppi <= 0) return;
    if (m_resample) {   // keep the print size, change the pixel count
        m_w = std::max(1.0, m_w / m_ppi * ppi);
        m_h = std::max(1.0, m_h / m_ppi * ppi);
    }
    m_ppi = ppi;
}

QSize SizeModel::pixelSize() const { return QSize(std::max(1, qRound(m_w)), std::max(1, qRound(m_h))); }

AdjustSizeDialog::AdjustSizeDialog(const QSize &pixels, double ppi, QWidget *parent)
    : QDialog(parent), m_model(pixels, ppi) {
    setWindowTitle(tr("Adjust Size"));
    auto spin = [this](const QString &name) {
        auto *s = new QDoubleSpinBox(this);
        s->setObjectName(name);
        s->setRange(0.01, 1000000);
        s->setKeyboardTracking(false);
        return s;
    };
    m_width = spin(u"width"_s);
    m_height = spin(u"height"_s);
    m_resolution = spin(u"resolution"_s);
    m_resolution->setDecimals(0);
    m_units = new QComboBox(this);
    m_units->setObjectName(u"units"_s);
    m_units->addItems({tr("pixels"), tr("percent"), tr("inches"), tr("cm")});
    m_keep = new QCheckBox(tr("Scale proportionally"), this);
    m_keep->setObjectName(u"keepProportions"_s);
    m_keep->setChecked(true);
    m_resample = new QCheckBox(tr("Resample image"), this);
    m_resample->setObjectName(u"resample"_s);
    m_resample->setChecked(true);
    m_result = new QLabel(this);

    auto *form = new QFormLayout;
    auto *widthRow = new QHBoxLayout;
    widthRow->addWidget(m_width);
    widthRow->addWidget(m_units);
    form->addRow(tr("Width:"), widthRow);
    form->addRow(tr("Height:"), m_height);
    form->addRow(tr("Resolution:"), m_resolution);
    form->addRow(QString(), m_keep);
    form->addRow(QString(), m_resample);
    form->addRow(tr("Resulting Size:"), m_result);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *box = new QVBoxLayout(this);
    box->addLayout(form);
    box->addWidget(buttons);

    connect(m_width, &QDoubleSpinBox::valueChanged, this, [this](double v) { m_model.setWidth(v); sync(); });
    connect(m_height, &QDoubleSpinBox::valueChanged, this, [this](double v) { m_model.setHeight(v); sync(); });
    connect(m_resolution, &QDoubleSpinBox::valueChanged, this, [this](double v) { m_model.setResolution(v); sync(); });
    connect(m_units, &QComboBox::currentIndexChanged, this, [this](int i) { m_model.setUnit(SizeModel::Unit(i)); sync(); });
    connect(m_keep, &QCheckBox::toggled, this, [this](bool on) { m_model.setKeepProportions(on); sync(); });
    connect(m_resample, &QCheckBox::toggled, this, [this](bool on) { m_model.setResample(on); sync(); });
    sync();
}

void AdjustSizeDialog::sync() {
    const QSignalBlocker b1(m_width), b2(m_height), b3(m_resolution), b4(m_keep);
    const int decimals = m_model.unit() == SizeModel::Pixels ? 0 : 2;
    m_width->setDecimals(decimals);
    m_height->setDecimals(decimals);
    m_width->setValue(m_model.width());
    m_height->setValue(m_model.height());
    m_resolution->setValue(m_model.resolution());
    m_keep->setChecked(m_model.keepProportions());
    m_keep->setEnabled(m_model.resample());
    const bool pixelsLocked = !m_model.resample() && m_model.unit() == SizeModel::Pixels;
    m_width->setEnabled(!pixelsLocked);
    m_height->setEnabled(!pixelsLocked);
    const QSize px = m_model.pixelSize();
    m_result->setText(tr("%1 × %2 pixels").arg(px.width()).arg(px.height()));
}
