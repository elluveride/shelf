#include "identity.h"
#include "protocol.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/x509.h>

#include <memory>

using namespace Qt::StringLiterals;

namespace
{
QByteArray read(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.read(65536) : QByteArray();
}

bool write(const QString &path, const QByteArray &data)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);   // before there is anything in it
    return f.write(data) == data.size() && f.commit();
}

template<auto F>
using Free = std::integral_constant<decltype(F), F>;

// A P-256 key and a certificate signed with it. Its dates and names say nothing: only its hash counts.
bool make(QByteArray &key, QByteArray &certificate)
{
    const std::unique_ptr<EVP_PKEY, Free<EVP_PKEY_free>> pkey(EVP_EC_gen("P-256"));
    const std::unique_ptr<X509, Free<X509_free>> x(X509_new());
    const std::unique_ptr<BIO, Free<BIO_free_all>> kb(BIO_new(BIO_s_mem())), cb(BIO_new(BIO_s_mem()));
    unsigned char serial[16];
    if (!pkey || !x || !kb || !cb || RAND_bytes(serial, sizeof serial) != 1)
        return false;
    serial[0] = (serial[0] & 0x7f) | 0x40;   // positive, and never short
    const std::unique_ptr<BIGNUM, Free<BN_free>> number(BN_bin2bn(serial, sizeof serial, nullptr));
    const std::unique_ptr<X509_NAME, Free<X509_NAME_free>> name(X509_NAME_new());
    const bool ok = number && name && BN_to_ASN1_INTEGER(number.get(), X509_get_serialNumber(x.get())) && X509_set_version(x.get(), 2)
        && ASN1_TIME_set_string_X509(X509_getm_notBefore(x.get()), "20200101000000Z") && ASN1_TIME_set_string_X509(X509_getm_notAfter(x.get()), "99991231235959Z")
        && X509_NAME_add_entry_by_txt(name.get(), "CN", MBSTRING_ASC, reinterpret_cast<const unsigned char *>("Shelf"), -1, -1, 0)
        && X509_set_subject_name(x.get(), name.get()) && X509_set_issuer_name(x.get(), name.get()) && X509_set_pubkey(x.get(), pkey.get()) && X509_sign(x.get(), pkey.get(), EVP_sha256())
        && PEM_write_bio_PrivateKey(kb.get(), pkey.get(), nullptr, nullptr, 0, nullptr, nullptr) && PEM_write_bio_X509(cb.get(), x.get());
    if (!ok)
        return false;
    char *data = nullptr;
    long size = BIO_get_mem_data(kb.get(), &data);
    key = QByteArray(data, size);
    size = BIO_get_mem_data(cb.get(), &data);
    certificate = QByteArray(data, size);
    return true;
}
} // namespace

Identity::Identity(const QString &folder)
    : m_folder(folder)
{
}

QString Identity::defaultFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/shelf/phone"_s;
}

QString Identity::onFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/shelf/phone-on"_s;
}

bool Identity::load()
{
    if (!QDir().mkpath(m_folder) || !QFile::setPermissions(m_folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner))
        return false;
    // one file: a key without its certificate would be a new PC for the phone
    const QString file = m_folder + u"/pc.pem"_s;
    if (QFile::exists(file) && !QFile::setPermissions(file, QFile::ReadOwner | QFile::WriteOwner))   // copied back from a backup, perhaps
        return false;
    const auto take = [this](const QByteArray &pem) {
        m_key = QSslKey(pem, QSsl::Ec, QSsl::Pem);
        m_certificate = QSslCertificate(pem, QSsl::Pem);
        return !m_key.isNull() && !m_certificate.isNull();
    };
    if (!take(read(file))) {
        QByteArray key, certificate;
        if (!make(key, certificate) || !write(file, key + certificate) || !take(key + certificate))
            return false;
        QFile::remove(m_folder + u"/phone.json"_s);   // it knows the old certificate
    }
    m_phone.clear();
    m_name.clear();
    const QJsonObject o = QJsonDocument::fromJson(read(m_folder + u"/phone.json"_s)).object();
    if (const auto h = phone::data64(o[u"hash"].toString(), 32)) {
        m_phone = *h;
        m_name = phone::oneLine(o[u"name"].toString());
    }
    return true;
}

QByteArray Identity::hash() const
{
    return phone::hash(m_certificate.toDer());
}

bool Identity::pair(const QByteArray &hash, const QString &name)
{
    if (!write(m_folder + u"/phone.json"_s, QJsonDocument(QJsonObject{{u"hash"_s, phone::text64(hash)}, {u"name"_s, name}}).toJson()))
        return false;
    m_phone = hash;
    m_name = name;
    return true;
}

bool Identity::unpair()
{
    m_phone.clear();
    m_name.clear();
    const QString file = m_folder + u"/phone.json"_s;
    return !QFile::exists(file) || QFile::remove(file) || write(file, "{}");   // a folder that can't change may still let the file be emptied
}
