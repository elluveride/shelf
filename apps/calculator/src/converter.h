// Calculator > Convert: the number on display in another unit. Pure exact arithmetic on Num: every factor below is the
// unit's legal definition written as a decimal or a fraction, so 1 mi is 1.609344 km and 100 degrees F is 37.7777... C with
// nothing rounded before the display. Only radians have no exact factor (pi).
//
// Two rows: the upper one in `from`, the lower one in `to`. The row that is typed in (`row`) is the CalcEngine's own
// number, the other one follows it. Currency takes the European Central Bank's daily reference rates (no key, no account);
// they are asked for when somebody picks Currency and never before, and kept with their date for when there is no network.
#pragma once

#include "calcengine.h"

#include <QDate>
#include <QHash>
#include <QPointer>

class QNetworkAccessManager;

class Converter : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(CalcEngine *engine READ engine WRITE setEngine NOTIFY changed)
    Q_PROPERTY(QString category READ category NOTIFY changed)
    Q_PROPERTY(QString from READ from NOTIFY changed)
    Q_PROPERTY(QString to READ to NOTIFY changed)
    Q_PROPERTY(int row READ row WRITE setRow NOTIFY changed)
    Q_PROPERTY(QString upper READ upper NOTIFY changed)
    Q_PROPERTY(QString lower READ lower NOTIFY changed)
    Q_PROPERTY(QVariantList categories READ categories CONSTANT)      // [{id, name}]
    // Currency only: "loading", "offline" (no rates at all: it needs the internet), "ready"
    Q_PROPERTY(QString rates READ rates NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)

public:
    explicit Converter(QObject *parent = nullptr);

    CalcEngine *engine() const { return m_engine; }
    void setEngine(CalcEngine *e);
    QString category() const;
    QString from() const { return m_unit[0]; }
    QString to() const { return m_unit[1]; }
    int row() const { return m_row; }
    void setRow(int row);        // the other row's number becomes the entry
    QString upper() const { return shown(0); }
    QString lower() const { return shown(1); }
    QVariantList categories() const;
    QString rates() const;
    QString status() const;

    Q_INVOKABLE QVariantList units(const QString &category) const;    // [{id, name, symbol}]
    Q_INVOKABLE QString symbol(const QString &unit) const;
    Q_INVOKABLE QString name(const QString &unit) const;
    // A unit of another category takes the other row along, to the unit it was last used with there
    Q_INVOKABLE void setUnit(int row, const QString &unit);
    Q_INVOKABLE bool restore(const QString &from, const QString &to); // false: not two units of one category
    Q_INVOKABLE void swap();                                          // the units change places, the entry stays
    Q_INVOKABLE void refresh();                                       // Try Again

    // for tests: `v` in another unit; an error when the units don't belong together or there are no rates
    Num convert(const Num &v, const QString &from, const QString &to) const;
    // The bank's file; false when it isn't one (then nothing changes)
    bool readRates(const QByteArray &xml);
    void setCacheFile(const QString &path) { m_cache = path; }

Q_SIGNALS:
    void changed();

private:
    QString shown(int row) const;
    void needRates();
    void loadCache();
    static QString categoryOf(const QString &unit);

    QPointer<CalcEngine> m_engine;
    QString m_unit[2];
    int m_row = 0;
    QHash<QString, QPair<QString, QString>> m_last;    // category -> its two units
    QHash<QString, Num> m_perEuro;
    QDate m_ratesOf;
    QString m_cache;
    bool m_cacheRead = false, m_loading = false;
    qint64 m_fetched = 0;                              // seconds since 1970
    QNetworkAccessManager *m_net = nullptr;
};
