#include "textbridge.h"
#include "shelf_tokens.h"
#include "typing.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QInputMethodEvent>
#include <QTextCursor>
#include <QTextDocument>

#include <chrono>

using namespace Qt::StringLiterals;

TextBridge::TextBridge(QObject *parent) : QObject(parent)
{
    // by name: only what the shell sends arrives
    QDBusConnection::sessionBus().connect(u"org.shelf.Shell"_s, u"/Emoji"_s, u"org.shelf.Emoji"_s, u"Insert"_s, this,
                                          SLOT(onInsert(uint,uint,qlonglong,QString)));
}

TextBridge::Result TextBridge::insert(QObject *field, const QString &text)
{
    if (!field || field->property("readOnly").toBool())
        return NoField;
    if (Typing::isSecret(field))
        return Secret;
    QInputMethodQueryEvent ask(Qt::ImCurrentSelection | Qt::ImAbsolutePosition);
    QCoreApplication::sendEvent(field, &ask);
    if (QTextDocument *doc = Typing::instance() ? Typing::instance()->document(field) : nullptr; doc && ask.value(Qt::ImCurrentSelection).toString().isEmpty()) {
        // Undo joins what is typed in one go, and one insertion counts as typing; an edit of two steps stands for itself
        QTextCursor c(doc);
        c.setPosition(ask.value(Qt::ImAbsolutePosition).toInt());
        const QTextCharFormat f = c.charFormat();
        c.beginEditBlock();
        c.insertText(u'x' + text, f);
        c.setPosition(c.position() - int(text.size()) - 1);
        c.deleteChar();
        c.endEditBlock();
        return Inserted;
    }
    QInputMethodEvent e;
    e.setCommitString(text);
    QCoreApplication::sendEvent(field, &e);
    return Inserted;
}

void TextBridge::writeWithJarvis(const QString &text)
{
    if (text.trimmed().isEmpty())
        return;
    auto m = QDBusMessage::createMethodCall(u"org.shelf.Shell"_s, u"/Shell"_s, u"org.shelf.Shell"_s, u"WriteWithJarvis"_s);
    m << text;
    m.setAutoStartService(false);
    QDBusConnection::sessionBus().send(m);
}

void TextBridge::onInsert(uint pid, uint id, qlonglong stamp, const QString &text)
{
    if (qint64(pid) != QCoreApplication::applicationPid())
        return;
    // this app hung meanwhile, and the shell has long found another way
    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (now - stamp > shelf::tokens::emoji_answerMs * 0.8)
        return;
    auto m = QDBusMessage::createMethodCall(u"org.shelf.Shell"_s, u"/Emoji"_s, u"org.shelf.Emoji"_s, u"Inserted"_s);
    m << id << int(insert(Typing::instance() ? Typing::instance()->textField() : nullptr, text));
    QDBusConnection::sessionBus().send(m);
}
