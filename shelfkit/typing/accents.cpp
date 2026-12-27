#include "accents.h"

#include <QHash>

using namespace Qt::StringLiterals;

QStringList accentsFor(QChar letter)
{
    // No reference in the pack: written down from memory of macOS's US keyboard, to be compared with a Mac (docs/typing.md)
    static const QHash<QChar, QString> k{
        {u'a', u"àáâäǎæãåā"_s}, {u'c', u"çćčċ"_s}, {u'd', u"ďð"_s}, {u'e', u"èéêëěẽēėę"_s}, {u'g', u"ğġ"_s}, {u'h', u"ħ"_s},
        {u'i', u"ìíîïǐĩīıį"_s}, {u'k', u"ķ"_s}, {u'l', u"łļľ"_s}, {u'n', u"ñńņň"_s}, {u'o', u"òóôöǒœøõō"_s}, {u'r', u"ř"_s},
        {u's', u"ßśšşș"_s}, {u't', u"țťþ"_s}, {u'u', u"ùúûüǔũūűů"_s}, {u'w', u"ŵ"_s}, {u'y', u"ýŷÿ"_s}, {u'z', u"źžż"_s}};
    QStringList out;
    const bool upper = letter.isUpper();
    for (const QChar c : k.value(letter.toLower())) {
        if (upper && c == u'ı')   // its capital is the plain I
            out << u"İ"_s;
        else
            out << QString(upper ? (c == u'ß' ? QChar(0x1e9e) : c.toUpper()) : c);
    }
    return out;
}
