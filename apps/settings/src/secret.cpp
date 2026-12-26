#include "secret.h"

#include <QString>

#include <crypt.h>
#include <cstring>
#include <sys/mman.h>
#include <unistd.h>

namespace {
// memory for secrets: pages of their own, locked, left out of core dumps, overwritten before they go back
class Page
{
public:
    explicit Page(size_t size) : m_size(size)
    {
        void *p = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED)
            return;
        m_data = p;
        mlock(p, size);
        madvise(p, size, MADV_DONTDUMP);
    }
    ~Page()
    {
        if (!m_data)
            return;
        explicit_bzero(m_data, m_size);
        munmap(m_data, m_size);
    }
    Q_DISABLE_COPY_MOVE(Page)
    void *data() const { return m_data; }

private:
    void *m_data = nullptr;
    size_t m_size;
};
constexpr size_t kBytes = Secret::Capacity * sizeof(char16_t);
}

Secret::Secret()
{
    void *p = mmap(nullptr, kBytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED)
        return;   // nothing can be typed then
    mlock(p, kBytes);
    madvise(p, kBytes, MADV_DONTDUMP);
    m_text = static_cast<char16_t *>(p);
}

Secret::~Secret()
{
    if (!m_text)
        return;
    clear();
    munmap(m_text, kBytes);
}

bool Secret::insert(int at, QStringView text)
{
    if (!m_text || at < 0 || at > m_length)
        return false;
    int count = 0;
    for (const QChar c : text)
        count += c.category() != QChar::Other_Control;
    if (count == 0 || m_length + count > Capacity)
        return false;
    memmove(m_text + at + count, m_text + at, (m_length - at) * sizeof(char16_t));
    for (const QChar c : text)
        if (c.category() != QChar::Other_Control)
            m_text[at++] = c.unicode();
    m_length += count;
    return true;
}

void Secret::remove(int at, int count)
{
    if (!m_text || at < 0 || count <= 0 || at + count > m_length)
        return;
    memmove(m_text + at, m_text + at + count, (m_length - at - count) * sizeof(char16_t));
    m_length -= count;
    explicit_bzero(m_text + m_length, count * sizeof(char16_t));
}

void Secret::clear()
{
    if (m_text)
        explicit_bzero(m_text, kBytes);
    m_length = 0;
}

bool Secret::operator==(const Secret &o) const
{
    if (!m_text || !o.m_text || m_length != o.m_length)
        return false;
    unsigned differ = 0;
    for (int i = 0; i < m_length; ++i)
        differ |= m_text[i] ^ o.m_text[i];
    return differ == 0;
}

int Secret::previous(const Secret &s, int at)
{
    if (at <= 0)
        return 0;
    return at > 1 && QChar::isLowSurrogate(s.m_text[at - 1]) && QChar::isHighSurrogate(s.m_text[at - 2]) ? at - 2 : at - 1;
}

int Secret::next(const Secret &s, int at)
{
    if (at >= s.m_length)
        return s.m_length;
    return at + 1 < s.m_length && QChar::isHighSurrogate(s.m_text[at]) && QChar::isLowSurrogate(s.m_text[at + 1]) ? at + 2 : at + 1;
}

QByteArray Secret::crypted() const
{
    const Page utf8(CRYPT_MAX_PASSPHRASE_SIZE + 4), state(sizeof(crypt_data));
    auto *out = static_cast<char *>(utf8.data());
    auto *data = static_cast<crypt_data *>(state.data());
    if (!m_text || !out || !data || m_length == 0)
        return {};
    // by hand: QString::toUtf8 would leave a copy behind
    int n = 0;
    for (int i = 0; i < m_length; ++i) {
        char32_t c = m_text[i];
        if (QChar::isHighSurrogate(c) && i + 1 < m_length && QChar::isLowSurrogate(m_text[i + 1]))
            c = QChar::surrogateToUcs4(m_text[i], m_text[i + 1]), ++i;
        else if (QChar::isSurrogate(c))
            return {};
        if (n + 4 >= CRYPT_MAX_PASSPHRASE_SIZE)
            return {};
        if (c < 0x80) {
            out[n++] = char(c);
        } else if (c < 0x800) {
            out[n++] = char(0xc0 | c >> 6);
            out[n++] = char(0x80 | (c & 0x3f));
        } else if (c < 0x10000) {
            out[n++] = char(0xe0 | c >> 12);
            out[n++] = char(0x80 | (c >> 6 & 0x3f));
            out[n++] = char(0x80 | (c & 0x3f));
        } else {
            out[n++] = char(0xf0 | c >> 18);
            out[n++] = char(0x80 | (c >> 12 & 0x3f));
            out[n++] = char(0x80 | (c >> 6 & 0x3f));
            out[n++] = char(0x80 | (c & 0x3f));
        }
    }
    out[n] = 0;
    char salt[CRYPT_GENSALT_OUTPUT_SIZE] = {};
    if (!crypt_gensalt_rn(nullptr, 0, nullptr, 0, salt, sizeof salt))
        return {};
    const char *hash = crypt_rn(out, salt, data, sizeof(crypt_data));
    return hash && hash[0] == '$' ? QByteArray(hash) : QByteArray();   // a QByteArray of its own: `state` is wiped
}

void Secret::wipe(QString &s)
{
    if (s.isDetached() && !s.isEmpty())
        explicit_bzero(s.data(), s.size() * sizeof(QChar));
    s.clear();
}
