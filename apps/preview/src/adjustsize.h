#pragma once
#include <QDialog>
#include <QSize>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;

// Tools > Adjust Size… arithmetic, like macOS Preview's Image Dimensions sheet. Width/height are shown in the
// chosen unit; with "Resample image" off the pixels are fixed and changing the print size changes the resolution.
class SizeModel {
public:
    enum Unit { Pixels, Percent, Inches, Centimeters };
    SizeModel(const QSize &pixels = QSize(1, 1), double ppi = 72);

    Unit unit() const { return m_unit; }
    void setUnit(Unit unit) { m_unit = unit; }
    bool keepProportions() const { return m_keep || !m_resample; }
    void setKeepProportions(bool keep) { m_keep = keep; }
    bool resample() const { return m_resample; }
    void setResample(bool resample) { m_resample = resample; }

    double width() const { return toUnit(m_w, m_origW); }
    double height() const { return toUnit(m_h, m_origH); }
    void setWidth(double value);
    void setHeight(double value);
    double resolution() const { return m_ppi; }
    void setResolution(double ppi);
    QSize pixelSize() const;
    QSize originalSize() const { return QSize(qRound(m_origW), qRound(m_origH)); }

private:
    double toUnit(double px, double orig) const;
    double fromUnit(double value, double orig) const;
    void setAxis(double value, bool horizontal);
    Unit m_unit = Pixels;
    bool m_keep = true, m_resample = true;
    double m_origW, m_origH, m_origPpi, m_w, m_h, m_ppi;
};

class AdjustSizeDialog : public QDialog {
    Q_OBJECT
public:
    AdjustSizeDialog(const QSize &pixels, double ppi, QWidget *parent = nullptr);
    const SizeModel &model() const { return m_model; }

private:
    void sync();
    SizeModel m_model;
    QDoubleSpinBox *m_width, *m_height, *m_resolution;
    QComboBox *m_units;
    QCheckBox *m_keep, *m_resample;
    QLabel *m_result;
};
