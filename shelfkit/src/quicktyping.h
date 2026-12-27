#pragma once
// ShelfKit's side of shelfkit/typing: accents and Emacs keys in every QML text field, spelling in the multi-line ones. A field
// needs nothing for it. TextBehavior is what System Settings shows and changes.
#include <QObject>
#include <QtQml/qqmlregistration.h>

void installQuickTyping();   // once per app; providers.cpp does it

class TextBehavior : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool accents READ accents WRITE setAccents NOTIFY changed)
    Q_PROPERTY(bool spelling READ spelling WRITE setSpelling NOTIFY changed)
    Q_PROPERTY(bool smartQuotes READ smartQuotes WRITE setSmartQuotes NOTIFY changed)
    Q_PROPERTY(bool capitals READ capitals WRITE setCapitals NOTIFY changed)
    Q_PROPERTY(QString spellingLanguage READ spellingLanguage CONSTANT)   // empty: no dictionary installed

public:
    explicit TextBehavior(QObject *parent = nullptr);
    bool accents() const;
    bool spelling() const;
    bool smartQuotes() const;
    bool capitals() const;
    QString spellingLanguage() const;
    void setAccents(bool on);
    void setSpelling(bool on);
    void setSmartQuotes(bool on);
    void setCapitals(bool on);

Q_SIGNALS:
    void changed();
};
