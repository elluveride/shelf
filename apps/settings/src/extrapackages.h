#pragma once
#include "packagekitbackend.h"

#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QVariantMap>

// Something a row needs that doesn't come with Shelf ("extra/orca"): is it there, and installing it, the App Store's way
// (packagekitbackend.h: with the question about the system's other updates, and the password from PackageKit).
class ExtraPackages : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QStringList packages MEMBER m_packages NOTIFY changed)    // repository/name
    Q_PROPERTY(QStringList files MEMBER m_files NOTIFY changed)          // all there = installed: a program's name, or a path
    Q_PROPERTY(QString command READ command NOTIFY changed)              // the same in Terminal
    Q_PROPERTY(bool installed READ installed NOTIFY changed)
    Q_PROPERTY(bool possible READ possible CONSTANT)                     // there is a PackageKit
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QVariantMap question READ question NOTIFY changed)        // {title, info, action}, {} = none

public:
    explicit ExtraPackages(QObject *parent = nullptr);
    bool installed() const;
    QString command() const;
    bool possible() const { return m_backend.available(); }
    bool busy() const { return m_busy; }
    double progress() const { return m_progress; }
    QString error() const { return m_error; }
    QVariantMap question() const { return m_question; }
    Q_INVOKABLE void install();
    Q_INVOKABLE void answer(bool yes);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void look() { Q_EMIT changed(); }

Q_SIGNALS:
    void changed();

private:
    appstore::PackageKitBackend m_backend;
    QStringList m_packages, m_files;
    QVariantMap m_question;
    QString m_error;
    double m_progress = 0;
    bool m_busy = false;
};
