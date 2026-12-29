#pragma once
// ShelfKit's side of shelfkit/typing: accents and Emacs keys in every QML text field, spelling in the multi-line ones. A field
// needs nothing for it. TextBehavior is what System Settings shows and changes.
#include "shelfkit_export.h"

#include <QObject>
#include <QRectF>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

void installQuickTyping();   // once per app; providers.cpp does it

// For the shell's Emoji & Symbols: the field of this process that has the keyboard (null: none), and putting text into it
namespace ShelfKit {
enum TextResult { TextInserted, TextNoField, TextSecret };   // = TextBridge::Result
SHELFKIT_EXPORT QObject *textField();
SHELFKIT_EXPORT bool isSecretField(QObject *field);
SHELFKIT_EXPORT QRectF caretInWindow(QObject *field);
SHELFKIT_EXPORT TextResult insertText(QObject *field, const QString &text);
}

class TextBehavior : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool accents READ accents WRITE setAccents NOTIFY changed)
    Q_PROPERTY(bool spelling READ spelling WRITE setSpelling NOTIFY changed)
    Q_PROPERTY(bool smartQuotes READ smartQuotes WRITE setSmartQuotes NOTIFY changed)
    Q_PROPERTY(bool capitals READ capitals WRITE setCapitals NOTIFY changed)
    Q_PROPERTY(bool keyboardNavigation READ keyboardNavigation WRITE setKeyboardNavigation NOTIFY changed)
    Q_PROPERTY(QVariantList replacements READ replacements NOTIFY changed)   // [{replace, with}]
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
    bool keyboardNavigation() const;
    void setKeyboardNavigation(bool on);
    QVariantList replacements() const;
    // a new one, or another text for one there is; false: nothing to replace, or a space in it
    Q_INVOKABLE bool setReplacement(const QString &replace, const QString &with);
    Q_INVOKABLE void removeReplacement(const QString &replace);

Q_SIGNALS:
    void changed();
};
