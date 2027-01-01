#include "phoneclipboard.h"
#include "clipboardhistory.h"
#include "phonestate.h"

#include <QMimeData>
#include <QUrl>

#include <KSystemClipboard>

#include <algorithm>

using namespace Qt::StringLiterals;

static constexpr int kMost = 65536;   // protocol.json, clip

PhoneClipboard::PhoneClipboard(PhoneState *phone, QObject *parent)
    : QObject(parent), m_phone(phone)
{
    connect(phone, &PhoneState::changed, this, &PhoneClipboard::update);
    connect(phone, &PhoneState::clipArrived, this, &PhoneClipboard::arrived);
    update();
}

void PhoneClipboard::update()
{
    const bool on = m_phone->able(u"clipboard"_s);
    if (on == bool(m_following))
        return;
    if (!on) {
        disconnect(m_following);
        m_following = {};
        return;
    }
    // from now on: what was copied before somebody switched this on, or before the phone came, isn't sent
    m_following = connect(KSystemClipboard::instance(), &KSystemClipboard::changed, this, [this](QClipboard::Mode mode) {
        if (mode == QClipboard::Clipboard)
            copied();
    });
}

QString PhoneClipboard::shareable(const QMimeData *mime)
{
    if (!mime || ClipboardHistory::isSecret(mime) || !mime->hasText())
        return {};
    const QList<QUrl> urls = mime->urls();
    if (std::any_of(urls.cbegin(), urls.cend(), [](const QUrl &u) { return u.isLocalFile(); }))
        return {};   // a file's path means nothing on the phone
    const QString text = mime->text();
    return text.size() <= kMost ? text : QString();
}

void PhoneClipboard::copied()
{
    if (const QString text = shareable(KSystemClipboard::instance()->mimeData(QClipboard::Clipboard)); !text.isEmpty())
        m_phone->call(u"Copied"_s, {text});
}

void PhoneClipboard::arrived()
{
    m_phone->call(u"TakeClip"_s, {}, [this](const QString &text, const QString &) {
        if (text.isEmpty() || !m_phone->able(u"clipboard"_s))
            return;
        auto *mime = new QMimeData;
        mime->setText(text);
        KSystemClipboard::instance()->setMimeData(mime, QClipboard::Clipboard);
    });
}
