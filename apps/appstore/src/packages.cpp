#include "packages.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace appstore::pkg
{

namespace
{

bool digit(QChar c) { return c >= u'0' && c <= u'9'; }
bool alpha(QChar c) { return (c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z'); }

// rpmvercmp as in libalpm
int compareParts(const QString &a, const QString &b)
{
    if (a == b)
        return 0;
    qsizetype i = 0, j = 0, endA = 0, endB = 0;
    while (i < a.size() && j < b.size()) {
        while (i < a.size() && !digit(a[i]) && !alpha(a[i]))
            ++i;
        while (j < b.size() && !digit(b[j]) && !alpha(b[j]))
            ++j;
        if (i == a.size() || j == b.size())
            break;
        if (i - endA != j - endB)
            return i - endA < j - endB ? -1 : 1;
        const bool number = digit(a[i]);
        const auto same = [number](QChar c) { return number ? digit(c) : alpha(c); };
        endA = i;
        endB = j;
        while (endA < a.size() && same(a[endA]))
            ++endA;
        while (endB < b.size() && same(b[endB]))
            ++endB;
        if (endB == j)
            return number ? 1 : -1;
        if (number) {
            while (i < endA && a[i] == u'0')
                ++i;
            while (j < endB && b[j] == u'0')
                ++j;
            if (endA - i != endB - j)
                return endA - i > endB - j ? 1 : -1;
        }
        if (const int c = QStringView(a).mid(i, endA - i).compare(QStringView(b).mid(j, endB - j)))
            return c < 0 ? -1 : 1;
        i = endA;
        j = endB;
    }
    const bool overA = i >= a.size(), overB = j >= b.size();
    if (overA && overB)
        return 0;
    return (overA && !alpha(b[j])) || (!overA && alpha(a[i])) ? -1 : 1;   // 1.0 is newer than 1.0rc
}

QStringList words(const QString &list)
{
    return list == u"None" ? QStringList() : list.split(u' ', Qt::SkipEmptyParts);
}

} // namespace

int compareVersions(const QString &a, const QString &b)
{
    const auto split = [](const QString &v) {
        qsizetype colon = 0;
        while (colon < v.size() && digit(v[colon]))
            ++colon;
        const bool epoch = colon < v.size() && v[colon] == u':';
        const QString rest = epoch ? v.mid(colon + 1) : v;
        const qsizetype dash = rest.lastIndexOf(u'-');
        return QStringList{epoch && colon > 0 ? v.left(colon) : u"0"_s, dash < 0 ? rest : rest.left(dash), dash < 0 ? QString() : rest.mid(dash + 1)};
    };
    const QStringList x = split(a), y = split(b);
    if (const int c = compareParts(x[0], y[0]))
        return c;
    if (const int c = compareParts(x[1], y[1]))
        return c;
    return x[2].isEmpty() || y[2].isEmpty() ? 0 : compareParts(x[2], y[2]);
}

bool validName(const QString &name)
{
    static const QRegularExpression re(uR"(\A[a-zA-Z0-9@_+][a-zA-Z0-9@._+-]{0,254}\z)"_s);
    return re.match(name).hasMatch();
}

bool isVcs(const QString &name)
{
    static const QRegularExpression re(u"-(git|svn|hg|bzr|cvs|darcs|fossil|nightly)\\z"_s);
    return re.match(name).hasMatch();
}

Dep parseDep(const QString &text)
{
    static const QRegularExpression re(uR"(\A([a-zA-Z0-9@_+][a-zA-Z0-9@._+-]{0,254})(?:(<=|>=|=|<|>)([a-zA-Z0-9._+:~^-]{1,255}))?\z)"_s);
    const auto m = re.match(text.trimmed());
    if (!m.hasMatch())
        return {};
    return {m.captured(1), m.captured(2), m.captured(3), true};
}

bool satisfies(const QString &name, const QString &version, const QStringList &provides, const Dep &dep)
{
    const auto fits = [&dep](const QString &have) {
        if (dep.op.isEmpty())
            return true;
        if (have.isEmpty())
            return false;
        const int c = compareVersions(have, dep.version);
        return dep.op == u"=" ? c == 0 : dep.op == u">=" ? c >= 0 : dep.op == u"<=" ? c <= 0 : dep.op == u">" ? c > 0 : c < 0;
    };
    if (!dep.valid)
        return false;
    if (name == dep.name && fits(version))
        return true;
    for (const QString &p : provides)
        if (p.section(u'=', 0, 0) == dep.name && fits(p.section(u'=', 1)))
            return true;
    return false;
}

QHash<QString, Package> readInstalled(const QString &dbDir)
{
    QHash<QString, Package> out;
    const QDir local(dbDir + u"/local"_s);
    for (const QString &d : local.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile f(local.filePath(d + u"/desc"_s));
        if (!f.open(QIODevice::ReadOnly))
            continue;
        Package p;
        QString key;
        for (const QString &line : QString::fromUtf8(f.readAll()).split(u'\n')) {
            if (line.isEmpty())
                key.clear();
            else if (key.isEmpty())
                key = line;
            else if (key == u"%NAME%")
                p.name = line;
            else if (key == u"%VERSION%")
                p.version = line;
            else if (key == u"%DEPENDS%")
                p.depends << line;
            else if (key == u"%PROVIDES%")
                p.provides << line;
            else if (key == u"%CONFLICTS%")
                p.conflicts << line;
        }
        if (!p.name.isEmpty())
            out.insert(p.name, p);
    }
    return out;
}

bool installedSatisfies(const QHash<QString, Package> &installed, const QString &text)
{
    const Dep dep = parseDep(text);
    if (const auto it = installed.constFind(dep.name); it != installed.constEnd() && satisfies(it->name, it->version, it->provides, dep))
        return true;
    for (const Package &p : installed)
        if (!p.provides.isEmpty() && satisfies(p.name, p.version, p.provides, dep))
            return true;
    return false;
}

QStringList conflictsWith(const QList<Package> &fresh, const QHash<QString, Package> &installed)
{
    const auto against = [](const Package &a, const Package &b) {
        for (const QString &c : a.conflicts)
            if (satisfies(b.name, b.version, b.provides, parseDep(c)))
                return true;
        return false;
    };
    QStringList out;
    for (const Package &old : installed) {
        bool replaced = false, hit = false;
        for (const Package &p : fresh) {
            replaced |= p.name == old.name;
            hit |= against(p, old) || against(old, p);
        }
        if (hit && !replaced)
            out << old.name;
    }
    out.sort();
    return out;
}

Package parsePkginfo(const QString &text)
{
    Package p;
    for (const QString &line : text.split(u'\n')) {
        const QString key = line.section(u" = "_s, 0, 0), value = line.section(u" = "_s, 1).trimmed();
        if (key == u"pkgname")
            p.name = value;
        else if (key == u"pkgver")
            p.version = value;
        else if (key == u"arch")
            p.arch = value;
        else if (key == u"depend")
            p.depends << value;
        else if (key == u"provides")
            p.provides << value;
        else if (key == u"conflict")
            p.conflicts << value;
    }
    return p;
}

const Package *Srcinfo::find(const QString &name) const
{
    for (const Package &p : packages)
        if (p.name == name)
            return &p;
    return nullptr;
}

Srcinfo parseSrcinfo(const QString &text, const QString &arch)
{
    // values of the base, then per package; what a package names itself replaces the base's, an empty value clears it
    using Fields = QHash<QString, QStringList>;
    Fields base;
    QList<std::pair<QString, Fields>> packages;
    for (const QString &raw : text.split(u'\n')) {
        const QString line = raw.trimmed();
        const qsizetype eq = line.indexOf(u'=');
        if (line.startsWith(u'#') || eq < 1)
            continue;
        const QString key = line.left(eq).trimmed(), value = line.mid(eq + 1).trimmed();
        if (key == u"pkgname") {
            packages.append({value, {}});
            continue;
        }
        QStringList &list = (packages.isEmpty() ? base : packages.last().second)[key];
        if (!value.isEmpty())
            list << value;
    }
    const auto all = [&arch](const Fields &f, const QString &key) { return f.value(key) + f.value(key + u'_' + arch); };
    Srcinfo s;
    s.base = base.value(u"pkgbase"_s).value(0);
    const QString epoch = base.value(u"epoch"_s).value(0), ver = base.value(u"pkgver"_s).value(0);
    if (!ver.isEmpty())
        s.version = (epoch.isEmpty() ? QString() : epoch + u':') + ver + u'-' + base.value(u"pkgrel"_s).value(0);
    s.arch = base.value(u"arch"_s);
    s.sources = all(base, u"source"_s);
    // whole fingerprints only: they become file names, and "../../x" would carry a file of the user's into the build
    static const QRegularExpression fingerprint(uR"(\A[0-9A-F]{40}\z)"_s);
    for (const QString &k : base.value(u"validpgpkeys"_s))
        if (fingerprint.match(k.toUpper()).hasMatch())
            s.keys << k.toUpper();
    s.buildDepends = all(base, u"depends"_s) + all(base, u"makedepends"_s);
    s.buildDepends.removeDuplicates();
    for (const auto &[name, own] : std::as_const(packages)) {
        const auto of = [&, &own = own](const QString &key) {
            return (own.contains(key) ? own.value(key) : base.value(key)) + (own.contains(key + u'_' + arch) ? own.value(key + u'_' + arch) : base.value(key + u'_' + arch));
        };
        s.packages.append({name, s.version, {}, of(u"depends"_s), of(u"provides"_s), of(u"conflicts"_s)});
    }
    return s;
}

QList<RepoPackage> parseSearch(const QString &out)
{
    QList<RepoPackage> list;
    for (const QString &line : out.split(u'\n')) {
        if (line.startsWith(u' ')) {
            if (!list.isEmpty())
                list.last().description = line.trimmed();
            continue;
        }
        const QString head = line.section(u' ', 0, 0);
        const RepoPackage p{head.section(u'/', 1), head.section(u'/', 0, 0), line.section(u' ', 1, 1), {}};
        if (validName(p.name))
            list.append(p);
    }
    return list;
}

QHash<QString, QString> parseInfo(const QString &out)
{
    QHash<QString, QString> f;
    QString key;
    for (const QString &line : out.split(u'\n')) {
        if (line.isEmpty()) {
            if (!f.isEmpty())
                break;
            continue;
        }
        const qsizetype colon = line.indexOf(u" : "_s);
        if (!line.startsWith(u' ') && colon > 0) {
            key = line.left(colon).trimmed();
            f.insert(key, line.mid(colon + 3).trimmed());
        } else if (!key.isEmpty()) {
            f[key] += u'\n' + line.trimmed();
        }
    }
    for (const auto &k : {u"Depends On"_s, u"Licenses"_s, u"Provides"_s})
        if (f.contains(k))
            f[k] = words(f[k]).join(u", "_s);
    return f;
}

QString visible(const QString &line)
{
    QString out;
    out.reserve(line.size());
    qsizetype blanks = 0;
    const auto flush = [&] {
        if (blanks > 40)
            out += u"\u27e8%1 spaces\u27e9"_s.arg(blanks);
        else
            out += QString(blanks, u' ');
        blanks = 0;
    };
    const auto list = line.toUcs4();
    for (const char32_t c : list) {
        if (c == U' ' || c == U'\t') {
            blanks += c == U'\t' ? 4 : 1;
            continue;
        }
        flush();
        const auto cat = QChar::category(c);
        if (cat == QChar::Other_Control || cat == QChar::Other_Format || cat == QChar::Other_PrivateUse || cat == QChar::Other_Surrogate
            || cat == QChar::Separator_Line || cat == QChar::Separator_Paragraph || (cat == QChar::Separator_Space))
            out += u"\u27e8U+%1\u27e9"_s.arg(QString::number(uint(c), 16).toUpper().rightJustified(4, u'0'));
        else
            out += QString::fromUcs4(&c, 1);
    }
    flush();
    return out;
}

} // namespace appstore::pkg
