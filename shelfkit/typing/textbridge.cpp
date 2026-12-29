#include "textbridge.h"
#include "shelf_tokens.h"
#include "typing.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QInputMethodEvent>
#include <QTextCursor>
#include <QTextDocument>
#include <QUuid>

using namespace Qt::StringLiterals;
using namespace FieldReply;

TextBridge::Source TextBridge::s_source;

namespace {
QTextDocument *documentOf(QObject *field) { return Typing::instance() ? Typing::instance()->document(field) : nullptr; }

QString wholeText(QObject *field)
{
    const QTextDocument *doc = documentOf(field);
    return doc ? doc->toPlainText() : field->property("text").toString();
}

QByteArray hashOf(QObject *field)
{
    const QString all = wholeText(field);
    return QCryptographicHash::hash(QByteArrayView(reinterpret_cast<const char *>(all.constData()), all.size() * qsizetype(sizeof(QChar))), QCryptographicHash::Sha256);
}
}

TextBridge::TextBridge(QObject *parent) : QObject(parent)
{
    QDBusConnection::sessionBus().registerObject(u"/Field"_s, this, QDBusConnection::ExportScriptableSlots);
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

QString TextBridge::writeFromField(QObject *field, const QString &text, int start, int end)
{
    if (!field || text.trimmed().isEmpty() || Typing::isSecret(field))
        return {};
    if (field->property("readOnly").toBool() || start < 0 || end <= start) {
        writeWithJarvis(text);
        return {};
    }
    s_source = {QUuid::createUuid().toString(QUuid::Id128), field, documentOf(field), start, end, hashOf(field)};
    auto bus = QDBusConnection::sessionBus();
    auto m = QDBusMessage::createMethodCall(u"org.shelf.Shell"_s, u"/Shell"_s, u"org.shelf.Shell"_s, u"WriteForField"_s);
    m << text << bus.baseService() << s_source.id;
    m.setAutoStartService(false);
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(m, AnswerMs), qApp);
    QObject::connect(w, &QDBusPendingCallWatcher::finished, w, [w, text] {
        if (w->isError() && w->error().type() == QDBusError::UnknownMethod)      // updated, and the shell of before still runs
            writeWithJarvis(text);
        w->deleteLater();
    });
    return s_source.id;
}

FieldReply::Replaced TextBridge::canReplace(const QString &id)
{
    QObject *field = s_source.field;
    if (id.isEmpty() || id != s_source.id || !field || !Typing::instance()->inSight(field) || field->property("readOnly").toBool() || Typing::isSecret(field))
        return Gone;
    return documentOf(field) == s_source.document && hashOf(field) == s_source.hash ? Done : Changed;
}

FieldReply::Replaced TextBridge::replace(const QString &id, const QString &text)
{
    if (const Replaced r = canReplace(id); r != Done)
        return r;
    QObject *field = s_source.field;
    const int start = s_source.start, end = s_source.end;
    if (text.isEmpty())
        return Gone;
    if (QTextDocument *doc = s_source.document) {
        QTextCursor c(doc);
        c.setPosition(start + 1);
        const QTextCharFormat f = c.charFormat();      // as its first letter
        c.setPosition(start);
        c.setPosition(end, QTextCursor::KeepAnchor);
        if (c.position() != end)
            return Changed;
        c.beginEditBlock();
        c.removeSelectedText();
        c.insertText(text, f);
        c.endEditBlock();
        if (field->metaObject()->indexOfProperty("cursorPosition") >= 0)      // Qt Quick; a widget's cursor has moved along
            field->setProperty("cursorPosition", c.position());
    } else {
        const QString before = wholeText(field);
        QString line = text;
        line.replace(u'\n', u' ');
        QInputMethodEvent choose(QString(), {QInputMethodEvent::Attribute(QInputMethodEvent::Selection, start, end - start)}), put;
        QCoreApplication::sendEvent(field, &choose);
        put.setCommitString(line);
        QCoreApplication::sendEvent(field, &put);
        if (const QString now = wholeText(field); now != before.first(start) + line + before.sliced(end)) {      // too long for it, or not what it takes
            if (now != before)
                QMetaObject::invokeMethod(field, "undo");
            return Changed;
        }
    }
    s_source = {};
    return Done;
}

bool TextBridge::fromShell() const
{
    const auto bus = QDBusConnection::sessionBus();
    return calledFromDBus() && bus.interface() && bus.interface()->serviceOwner(u"org.shelf.Shell"_s).value() == message().service();
}

int TextBridge::CanReplace(const QString &id) { return fromShell() ? canReplace(id) : Gone; }

int TextBridge::Replace(const QString &id, const QString &text, qlonglong stamp) { return fromShell() && now() - stamp < AnswerMs * 8 / 10 ? replace(id, text) : Gone; }

void TextBridge::onInsert(uint pid, uint id, qlonglong stamp, const QString &text)
{
    if (qint64(pid) != QCoreApplication::applicationPid())
        return;
    // this app hung meanwhile, and the shell has long found another way
    if (now() - stamp > shelf::tokens::emoji_answerMs * 0.8)
        return;
    auto m = QDBusMessage::createMethodCall(u"org.shelf.Shell"_s, u"/Emoji"_s, u"org.shelf.Emoji"_s, u"Inserted"_s);
    m << id << int(insert(Typing::instance() ? Typing::instance()->textField() : nullptr, text));
    QDBusConnection::sessionBus().send(m);
}
