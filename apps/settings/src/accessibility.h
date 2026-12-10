#pragma once
#include <QObject>
#include <QQmlEngine>

#include <functional>

// Settings > Accessibility: the KDE/KWin half of each setting (Shelf's own half lives in ShellSettings).
//  - Pointer size: kcminputrc [Mouse] cursorSize (KWin re-reads it on the change notification)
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
    Q_PROPERTY(bool zoomEnabled READ zoomEnabled NOTIFY changed)
    Q_PROPERTY(QString zoomInShortcut READ zoomInShortcut NOTIFY changed)
    Q_PROPERTY(QString zoomOutShortcut READ zoomOutShortcut NOTIFY changed)
    Q_PROPERTY(bool kdeAnimationsReduced READ kdeAnimationsReduced NOTIFY changed)

public:
    // effects(method, effect): call org.kde.kwin.Effects.<method>(effect): -1 = KWin didn't answer, else the bool
    // reply (1 for void methods that succeeded)
    using EffectsCall = std::function<int(const QString &method, const QString &effect)>;
    explicit AccessibilityBackend(QObject *parent = nullptr);
    AccessibilityBackend(EffectsCall effects, bool notify, QObject *parent);   // tests
    static AccessibilityBackend *create(QQmlEngine *, QJSEngine *);

    static QVariantList cursorSizes() { return {24, 32, 48, 64, 96}; }   // the slider's stops (px at scale 1)
    int cursorSize() const;
    bool zoomEnabled() const;
    QString zoomInShortcut() const;
    QString zoomOutShortcut() const;
    bool kdeAnimationsReduced() const;

    Q_INVOKABLE void setCursorSize(int px);
    Q_INVOKABLE void setZoomEnabled(bool on);
    Q_INVOKABLE void setKdeReduceMotion(bool on);

Q_SIGNALS:
    void changed();

private:
    EffectsCall m_effects;
    bool m_notify = true;
};
