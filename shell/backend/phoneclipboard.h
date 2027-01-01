#pragma once
#include <QObject>

class PhoneState;
class QMimeData;

// The shared clipboard (docs/phone.md): text copied here goes to the phone, text copied there comes onto the clipboard. Only while
// somebody switched it on in the app Phone and the phone is there; what a password manager marks as secret and files stay here.
class PhoneClipboard : public QObject
{
    Q_OBJECT
public:
    explicit PhoneClipboard(PhoneState *phone, QObject *parent = nullptr);
    static QString shareable(const QMimeData *mime);   // the text to send, or ""

private:
    void update();
    void copied();
    void arrived();
    PhoneState *m_phone;
    QMetaObject::Connection m_following;
};
