#pragma once
#include <QByteArray>
#include <QStringView>
#include <QtPlugin>

// A password while it is being typed. It lives in one page of its own that is locked into memory (never in swap or a core dump),
// is never copied into a QString, and is overwritten by clear() and on destruction. Only its crypt() hash leaves it.
class Secret
{
public:
    static constexpr int Capacity = 256;   // UTF-16 units
    Secret();
    ~Secret();
    Q_DISABLE_COPY_MOVE(Secret)

    int length() const { return m_length; }
    bool insert(int at, QStringView text);   // control characters are left out; false = didn't fit
    void remove(int at, int count);
    void clear();
    bool operator==(const Secret &o) const;
    // What /etc/shadow stores (yescrypt with a salt of its own, libxcrypt's default, as passwd makes it); empty = failed.
    QByteArray crypted() const;

    static int previous(const Secret &s, int at);   // whole characters: an emoji is two units
    static int next(const Secret &s, int at);
    static void wipe(QString &s);        // overwrites it in place when nobody else has it

private:
    char16_t *m_text = nullptr;
    int m_length = 0;
};

// An item that holds a Secret (controls/SecretField.qml), for backends that know no QML items
class SecretSource
{
public:
    virtual ~SecretSource() = default;
    virtual Secret &secret() = 0;
    virtual void wipeSecret() = 0;
};
Q_DECLARE_INTERFACE(SecretSource, "org.shelf.settings.SecretSource/1")
