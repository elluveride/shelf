#pragma once
#include <QDateTime>
#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>

#include <functional>

// Settings > Displays > Night Shift… on KWin's Night Light.
//  - on/off, mode, warmth: kwinrc [NightColor] Active, Mode (DarkLight = follow the schedule | Constant), NightTemperature
//  - schedule: knighttimerc [General] Source (Location = sunset to sunrise | Times), [Times] SunsetStart / SunriseStart
//  Both files are written with KConfig's change notification: KWin's nightlight plugin and knighttimed watch them and
//  apply at once. Live state (running, current temperature) and the drag preview use org.kde.KWin.NightLight.
// schedule: "off" | "sunset" (Sunset to Sunrise) | "custom" (from/to) | "always" (Shelf: Night Light's constant mode)
class NightShiftBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(NightShift)
    QML_SINGLETON
    Q_PROPERTY(bool live READ live NOTIFY changed)           // KWin's Night Light answered on D-Bus
    Q_PROPERTY(bool available READ available NOTIFY changed) // the outputs support gamma (false when KWin says so)
    Q_PROPERTY(bool running READ running NOTIFY changed)     // warming the screen right now
    Q_PROPERTY(QString schedule READ schedule NOTIFY changed)
    Q_PROPERTY(bool untilTomorrow READ untilTomorrow NOTIFY changed)   // warm now; the shell brings the schedule back (nightuntil.h)
    Q_PROPERTY(QDateTime until READ until NOTIFY changed)   // when that ends or would end
    Q_PROPERTY(QString from READ from NOTIFY changed)        // "HH:mm"
    Q_PROPERTY(QString to READ to NOTIFY changed)
    Q_PROPERTY(int temperature READ temperature NOTIFY changed)
    Q_PROPERTY(int warmest READ warmest CONSTANT)
    Q_PROPERTY(int coolest READ coolest CONSTANT)

public:
    // call(method, args): org.kde.KWin /org/kde/KWin/NightLight; "GetAll" returns the property map; others return
    // {ok: bool}. Empty map = KWin didn't answer.
    using Call = std::function<QVariantMap(const QString &method, const QVariantList &args)>;
    explicit NightShiftBackend(QObject *parent);
    NightShiftBackend(Call call, bool notify, QObject *parent);   // tests
    static NightShiftBackend *create(QQmlEngine *, QJSEngine *);

    bool live() const { return !m_live.isEmpty(); }
    bool available() const { return m_live.isEmpty() || m_live.value(QStringLiteral("available")).toBool(); }
    bool running() const { return m_live.value(QStringLiteral("running")).toBool(); }
    QString schedule() const;
    bool untilTomorrow() const;
    QDateTime until() const;
    Q_INVOKABLE void setUntilTomorrow(bool on);
    QString from() const;
    QString to() const;
    int temperature() const;
    int warmest() const { return 2300; }
    int coolest() const { return 5500; }

    Q_INVOKABLE void setSchedule(const QString &schedule);
    Q_INVOKABLE void setFrom(const QString &hhmm);
    Q_INVOKABLE void setTo(const QString &hhmm);
    Q_INVOKABLE void setTemperature(int kelvin);
    Q_INVOKABLE void preview(int kelvin);   // while the slider is dragged
    Q_INVOKABLE void stopPreview();
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void changed();

private:
    Call m_call;
    bool m_notify = true;
    QVariantMap m_live;
};
