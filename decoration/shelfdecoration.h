// shelf-decoration: Golden Gate title band + traffic lights for third-party windows (IDEA.md 5.3).
// Every visible value comes from design tokens (shelf_tokens.h); ShelfKit's TrafficLights.qml draws the same
// thing for Shelf's own apps.
#pragma once

#include <KDecoration3/Decoration>
#include <KDecoration3/DecorationButton>
#include <KDecoration3/DecorationShadow>

#include "tilemenubutton.h"

#include <QColor>
#include <QVariantAnimation>
#include <QVariantList>

#include <memory>

namespace KDecoration3 { class DecorationButtonGroup; }

namespace Shelf
{

class Decoration : public KDecoration3::Decoration
{
    Q_OBJECT
public:
    explicit Decoration(QObject *parent = nullptr, const QVariantList &args = QVariantList());
    ~Decoration() override;

    bool init() override;
    void paint(QPainter *painter, const QRectF &repaintArea) override;

    bool isDark() const;
    bool isEdited() const;   // unsaved changes: a dot in the close light
    bool lightsHovered() const { return m_lightsHovered; }
    void setLightsHovered(bool hovered);

    // Shared with tests: the shadow image for a preset. sigma is the Gaussian standard deviation (pt);
    // padding = ceil(3 sigma + |offsetY|) on every side.
    static QImage renderShadow(float radius, float offsetY, float sigma, float alpha, QMarginsF *padding);

private:
    void updateLayout();
    void updateShape();
    void updateShadow();

    KDecoration3::DecorationButtonGroup *m_lights = nullptr;
    bool m_lightsHovered = false;
};

class Button : public KDecoration3::DecorationButton
{
    Q_OBJECT
public:
    Button(KDecoration3::DecorationButtonType type, Decoration *decoration, QObject *parent = nullptr);
    Button(QObject *parent, const QVariantList &args); // plugin factory entry (KCM previews)
    void paint(QPainter *painter, const QRectF &repaintArea) override;

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    bool m_optionPress = false;   // Option (Alt) held when the green light was pressed: zoom instead of full screen
    std::unique_ptr<TileMenuButton> m_tileMenu;   // green light only
    bool m_menuHeld = false;
    // Hover grows only the pointed light (hoverScale, ~130 ms in / 100 ms out); all three show glyphs.
    QVariantAnimation *m_scaleAnim = nullptr;
    qreal m_scale = 1.0;
};

} // namespace Shelf
