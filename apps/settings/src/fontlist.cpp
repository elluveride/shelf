#include "fontlist.h"

#include <QFontDatabase>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

using namespace Qt::StringLiterals;

QStringList FontList::withoutWeights(const QStringList &families)
{
    static const QRegularExpression weight(u" (Thin|Hairline|(Extra|Ultra|Semi|Demi)? ?(Light|Bold)|Regular|Medium|Heavy|Black|(Extra|Ultra)Black|Th|Lt|Med|Md|SemBd|ExtBd|ExtLt|Blk|Bk)$"_s);
    const QSet<QString> all(families.cbegin(), families.cend());
    QStringList out;
    for (const QString &f : families)
        if (const auto m = weight.match(f); !m.hasMatch() || !all.contains(f.left(m.capturedStart())))
            out << f;
    return out;
}

static QStringList list(bool fixed)
{
    static const QStringList names{u"monospace"_s, u"sans serif"_s, u"sans"_s, u"serif"_s, u"system-ui"_s};
    QStringList out;
    for (const QString &f : QFontDatabase::families()) {
        const auto scripts = QFontDatabase::writingSystems(f);
        if (QFontDatabase::isPrivateFamily(f) || names.contains(f.toLower()) || !QFontDatabase::isSmoothlyScalable(f)
            || std::all_of(scripts.cbegin(), scripts.cend(), [](auto s) { return s == QFontDatabase::Symbol; })
            || (fixed ? !QFontDatabase::isFixedPitch(f) || f == u"SF Mono" : f == u"SF Pro" || f.startsWith(u"SF Pro ")))
            continue;
        out << f;
    }
    out = FontList::withoutWeights(out);
    std::sort(out.begin(), out.end(), [](const QString &a, const QString &b) { return a.compare(b, Qt::CaseInsensitive) < 0; });
    return out;
}

QStringList FontList::text() const { return list(false); }
QStringList FontList::fixed() const { return list(true); }
QString FontList::standard(bool fixed) const
{
    if (fixed)
        return QFontDatabase::hasFamily(u"SF Mono"_s) ? u"SF Mono"_s : u"JetBrains Mono"_s;
    return QFontDatabase::hasFamily(u"SF Pro"_s) || QFontDatabase::hasFamily(u"SF Pro Text"_s) ? u"SF Pro"_s : u"Inter"_s;
}
bool FontList::installed(const QString &family) const { return family.isEmpty() || QFontDatabase::hasFamily(family); }
