#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QStringList>

// The families Settings > Appearance offers. Left out: Apple's own cuts of the default (it stands at the top of the list), fonts of
// symbols only, private ones, the names fontconfig gives to whatever is the default, and weights that call themselves a family
// ("JetBrains Mono ExtraBold" beside "JetBrains Mono").
class FontList : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;
    Q_INVOKABLE QStringList text() const;
    Q_INVOKABLE QStringList fixed() const;
    Q_INVOKABLE QString standard(bool fixed) const;   // the default's name here: Apple's fonts, or the free ones where they aren't installed
    Q_INVOKABLE bool installed(const QString &family) const;
    static QStringList withoutWeights(const QStringList &families);
};
