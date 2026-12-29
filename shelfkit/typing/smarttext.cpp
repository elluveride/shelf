#include "smarttext.h"

#include <QSet>

using namespace Qt::StringLiterals;

static bool opens(QStringView before)
{
    if (before.isEmpty())
        return true;
    const QChar p = before.back();
    return p.isSpace() || QStringView(u"([{<\u2014\u2013-/\u201c\u2018").contains(p);
}

std::optional<SmartText::Change> SmartText::punctuation(QStringView text)
{
    if (text.isEmpty())
        return {};
    const qsizetype at = text.size() - 1;
    const QStringView before = text.first(at);
    // a quotation that breaks off with a dash is closed, not opened again
    const bool broken = before.endsWith(u'\u2014') && before.lastIndexOf(u'\u201c') > before.lastIndexOf(u'\u201d');
    if (text.back() == u'"')
        return Change{at, 1, opens(before) && !broken ? u"\u201c"_s : u"\u201d"_s};
    if (text.back() == u'\'')
        return Change{at, 1, opens(before) ? u"\u2018"_s : u"\u2019"_s};
    // two hyphens; a longer row of them is a line somebody draws
    if (text.back() == u'-' && before.endsWith(u'-') && !before.chopped(1).endsWith(u'-') && !before.chopped(1).endsWith(u'\u2014'))
        return Change{at - 1, 2, u"\u2014"_s};
    return {};
}

std::optional<SmartText::Change> SmartText::capital(QStringView text)
{
    qsizetype from = text.size();
    while (from > 0 && !text[from - 1].isSpace())
        --from;
    while (from < text.size() && QStringView(u"\"'(\u201c\u2018[").contains(text[from]))
        ++from;
    const QStringView word = text.sliced(from);
    if (word.isEmpty())
        return {};
    // addresses, file names and names like iPhone stay as they are
    for (qsizetype i = 0; i < word.size(); ++i)
        if (!word[i].isLower() && !(i && (word[i] == u'\'' || word[i] == u'\u2019')))
            return {};
    const Change up{from, 1, QString(word.front()).toUpper()};
    if (up.with.size() != 1 || up.with.front() == word.front())
        return {};
    if (word == u"i" || word.startsWith(u"i'") || word.startsWith(u"i\u2019"))
        return up;
    QStringView before = text.first(from);
    while (!before.isEmpty() && QStringView(u"\"'(\u201c\u2018[").contains(before.back()))
        before.chop(1);
    if (before.isEmpty())
        return up;   // the first word of a paragraph
    if (!before.back().isSpace())
        return {};
    before = before.trimmed();
    while (!before.isEmpty() && QStringView(u"\"')\u201d\u2019]").contains(before.back()))
        before.chop(1);
    if (before.isEmpty() || !QStringView(u".!?").contains(before.back()))
        return {};
    if (before.back() == u'.') {   // the dot of an abbreviation ends no sentence
        qsizetype w = before.size() - 1;
        while (w > 0 && !before[w - 1].isSpace())
            --w;
        QString last = before.sliced(w).chopped(1).toString().toLower();
        while (!last.isEmpty() && !last.front().isLetterOrNumber() && last.front() != u'.')
            last.remove(0, 1);
        static const QSet<QString> k{u"mr"_s, u"mrs"_s, u"ms"_s, u"dr"_s, u"prof"_s, u"st"_s, u"vs"_s, u"etc"_s, u"no"_s, u"approx"_s, u"inc"_s, u"jr"_s, u"sr"_s, u"dept"_s, u"fig"_s, u"min"_s, u"max"_s, u"cf"_s};
        if (last.isEmpty() || last.contains(u'.') || (last.size() == 1 && last != u"i") || k.contains(last))
            return {};
    }
    return up;
}

std::optional<SmartText::Change> SmartText::replacement(QStringView text, const QList<std::pair<QString, QString>> &list)
{
    qsizetype from = text.size();
    while (from > 0 && !text[from - 1].isSpace())
        --from;
    for (; from < text.size(); ++from) {   // the whole word, or what follows an opening quote or bracket
        const QStringView word = text.sliced(from);
        for (const auto &[what, with] : list)
            if (word == what)
                return Change{from, word.size(), with};
        if (!QStringView(u"\"'(\u201c\u2018[{").contains(text[from]))
            break;
    }
    return {};
}
