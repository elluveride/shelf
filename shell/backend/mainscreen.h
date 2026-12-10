#pragma once

#include <QObject>
#include <QString>

#include <KScreen/Types>

// The main display (macOS "Main display"; KDE output priority 1) by Qt screen name, kept in sync with libkscreen.
// Qt lists screens in the order outputs appeared, so Qt.application.screens[0] is not necessarily the main one.
// `name` always names an existing QScreen (falls back to the first screen until libkscreen answers).
class MainScreen : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString name READ name NOTIFY nameChanged)

public:
    explicit MainScreen(QObject *parent = nullptr);
    QString name() const { return m_name; }

Q_SIGNALS:
    void nameChanged();

private:
    void recompute();
    KScreen::ConfigPtr m_config;
    QString m_name;
};
