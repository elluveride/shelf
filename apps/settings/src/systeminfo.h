#pragma once
#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QQmlEngine>
#include <QUrl>
#include <QVariantList>

// Read-only facts about this machine for System Settings (General > About, Storage, Date & Time, Displays…), plus
// a tiny async runner so panes can wire themselves to real system tools (nmcli, bluetoothctl, wpctl) when present.
// Everything here reads /proc, /sys, /etc or a tool's output: nothing is invented, and missing data stays empty.
class SystemInfo : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString osName READ osName CONSTANT)
    Q_PROPERTY(QString osVersion READ osVersion CONSTANT)
    Q_PROPERTY(QString kernel READ kernel CONSTANT)
    Q_PROPERTY(QString architecture READ architecture CONSTANT)
    Q_PROPERTY(QString hostName READ hostName CONSTANT)
    Q_PROPERTY(QString model READ model CONSTANT)
    Q_PROPERTY(QString cpu READ cpu CONSTANT)
    Q_PROPERTY(QString memory READ memory CONSTANT)
    Q_PROPERTY(QString graphics READ graphics NOTIFY graphicsChanged)
    Q_PROPERTY(QString serial READ serial CONSTANT)
    Q_PROPERTY(QString userName READ userName CONSTANT)
    Q_PROPERTY(QString loginName READ loginName CONSTANT)
    Q_PROPERTY(QUrl avatar READ avatar CONSTANT)
    Q_PROPERTY(bool hasBattery READ hasBattery CONSTANT)
    Q_PROPERTY(QStringList absent READ absent CONSTANT)   // ids of the panes whose hardware isn't there: "wifi", "bluetooth"
    Q_PROPERTY(QString timeZone READ timeZone CONSTANT)
    Q_PROPERTY(QString shelfVersion READ shelfVersion CONSTANT)

public:
    explicit SystemInfo(QObject *parent = nullptr);

    // Parsers (pure, unit-tested)
    static QString parseOsRelease(const QString &text, const QString &key);   // value of KEY=, unquoted
    static QString parseCpuModel(const QString &cpuinfo);                      // "<model name> (<n> threads)"
    static QString shortVendor(const QString &vendor);   // "Gigabyte Technology Co., Ltd." -> "Gigabyte"
    static qint64 parseMemTotal(const QString &meminfo);                       // bytes
    static QString parseGraphics(const QString &lspciMm);                      // first VGA/3D/Display device
    static QString formatBytes(qint64 bytes);                                  // "16 GB", "512 MB", "1.5 TB"
    static QString formatMemory(qint64 bytes);                                 // rounded like macOS: "32 GB"
    static QString zoneFromLocaltimeLink(const QString &target);               // ../usr/share/zoneinfo/A/B -> A/B

    QString osName() const { return m_osName; }
    QString osVersion() const { return m_osVersion; }
    QString kernel() const { return m_kernel; }
    QString architecture() const { return m_arch; }
    QString hostName() const;
    QString model() const { return m_model; }
    QString cpu() const { return m_cpu; }
    QString memory() const { return m_memory; }
    QString graphics() const { return m_graphics; }
    QString serial() const { return m_serial; }
    QString userName() const;
    QString loginName() const;
    QUrl avatar() const;
    bool hasBattery() const;
    Q_INVOKABLE QVariantMap charge() const;   // {level: % or -1, state: the kernel's word}
    QStringList absent() const;
    QString timeZone() const;
    QString shelfVersion() const;

    // Storage of the volume holding `path` ("/" by default): {name, total, available, used, fraction}
    Q_INVOKABLE QVariantMap storage(const QString &path = QStringLiteral("/")) const;
    // Locale facts for Language & Region: {language, region, timeFormat, dateExample, numberExample, firstDay}
    Q_INVOKABLE QVariantMap locale() const;
    // Executable in the standard system dirs (not $PATH: in WSL it lists dozens of slow /mnt/c dirs). Memoised.
    Q_INVOKABLE bool hasProgram(const QString &name) const;
    // Runs a program asynchronously; callback(exitCode, stdout). exitCode -1 = couldn't start.
    Q_INVOKABLE void run(const QString &program, const QStringList &args, const QJSValue &callback);
    Q_INVOKABLE void openUrl(const QUrl &url) const;
    Q_INVOKABLE void openPhone() const;   // the app Phone

Q_SIGNALS:
    void graphicsChanged();

private:
    QString m_osName, m_osVersion, m_kernel, m_arch, m_model, m_cpu, m_memory, m_graphics, m_serial;
    mutable QHash<QString, bool> m_programs;
};
