#pragma once
#include <QObject>
#include <QQmlEngine>

#include <functional>

// Settings > Accessibility: the KDE/KWin half of each setting (Shelf's own half lives in ShellSettings).
//  - Pointer size and colours: kcminputrc [Mouse] cursorSize / cursorTheme, which KWin reads again when told over
//    KGlobalSettings; startshelf hands both to the next session. A colour other than black and white is a theme of its
//    own (pointertheme.h), remembered in kcminputrc [Shelf]
//  - Shake to locate: kwinrc [Plugins] shakecursorEnabled + loadEffect/unloadEffect, like Zoom
//  - Zoom: kwinrc [Plugins] zoomEnabled (KWin's default: on) + org.kde.KWin /Effects loadEffect/unloadEffect("zoom")
//    so it applies now; the switch shows isEffectLoaded("zoom") when KWin answers
//  - Reduce motion: kdeglobals [KDE] AnimationDurationFactor = 0 (KWin and KDE apps animate instantly); the old
//    factor is kept in kdeglobals [Shelf] and restored when Reduce motion goes off
class AccessibilityBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Accessibility)
    QML_SINGLETON
    Q_PROPERTY(int cursorSize READ cursorSize NOTIFY changed)
    Q_PROPERTY(QVariantList cursorSizes READ cursorSizes CONSTANT)
    Q_PROPERTY(QString pointerFill READ pointerFill NOTIFY changed)         // "#000000"
    Q_PROPERTY(QString pointerOutline READ pointerOutline NOTIFY changed)   // "#ffffff"
    Q_PROPERTY(bool shakeToLocate READ shakeToLocate NOTIFY changed)
    Q_PROPERTY(bool zoomEnabled READ zoomEnabled NOTIFY changed)
    Q_PROPERTY(QString zoomInShortcut READ zoomInShortcut NOTIFY changed)
    Q_PROPERTY(QString zoomOutShortcut READ zoomOutShortcut NOTIFY changed)
    // Scrolling with a modifier key held zooms the screen (KWin's zoom effect): "" = off, "ctrl", "alt" (Option) or "meta" (Command)
    Q_PROPERTY(QString scrollZoom READ scrollZoom NOTIFY changed)
    Q_PROPERTY(bool kdeAnimationsReduced READ kdeAnimationsReduced NOTIFY changed)

public:
    // effects(method, effect): call org.kde.kwin.Effects.<method>(effect): -1 = KWin didn't answer, else the bool
    // reply (1 for void methods that succeeded)
    using EffectsCall = std::function<int(const QString &method, const QString &effect)>;
    explicit AccessibilityBackend(QObject *parent);
    AccessibilityBackend(EffectsCall effects, bool notify, QObject *parent);   // tests
    static AccessibilityBackend *create(QQmlEngine *, QJSEngine *);

    static QVariantList cursorSizes() { return {24, 32, 48, 64, 96}; }   // the slider's stops (px at scale 1)
    int cursorSize() const;
    QString pointerFill() const;
    QString pointerOutline() const;
    bool shakeToLocate() const;
    bool zoomEnabled() const;
    QString zoomInShortcut() const;
    QString zoomOutShortcut() const;
    bool kdeAnimationsReduced() const;

    Q_INVOKABLE void setCursorSize(int px);
    Q_INVOKABLE bool setPointerColours(const QString &fill, const QString &outline);   // false: the theme couldn't be made
    Q_INVOKABLE void setShakeToLocate(bool on);
    Q_INVOKABLE void setZoomEnabled(bool on);
    QString scrollZoom() const;
    Q_INVOKABLE void setScrollZoom(const QString &modifier);
    Q_INVOKABLE void setKdeReduceMotion(bool on);
    Q_INVOKABLE void playVoiceSample(const QString &text, int rate);   // speech-dispatcher's spd-say

Q_SIGNALS:
    void changed();

private:
    bool effectOn(const QString &effect) const;
    void setEffect(const QString &effect, bool on);
    void tellPointer() const;
    EffectsCall m_effects;
    bool m_notify = true;
};
