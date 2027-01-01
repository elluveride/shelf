#pragma once
#include <QByteArray>
#include <QSslCertificate>
#include <QSslKey>
#include <QString>

// Who this PC is for a phone, and which phone it knows: ~/.local/share/shelf/phone, readable by the user only.
class Identity
{
public:
    explicit Identity(const QString &folder = defaultFolder());
    static QString defaultFolder();
    static QString onFile();   // ~/.config/shelf/phone-on: Phone is switched on (shelf-phone.service asks for it)

    bool load();               // makes the key the first time; false: the folder can't be written
    const QSslKey &key() const { return m_key; }
    const QSslCertificate &certificate() const { return m_certificate; }
    QByteArray hash() const;

    bool paired() const { return !m_phone.isEmpty(); }
    QByteArray phone() const { return m_phone; }   // the hash of its certificate
    QString phoneName() const { return m_name; }
    bool pair(const QByteArray &hash, const QString &name);
    bool unpair();             // false: the disk still says paired

private:
    QString m_folder, m_name;
    QSslKey m_key;
    QSslCertificate m_certificate;
    QByteArray m_phone;
};
