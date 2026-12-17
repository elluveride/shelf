#include "filechooserrequest.h"

#include <QDir>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace FileChooser
{

Request parse(Mode mode, const QString &title, const QVariantMap &options)
{
    PortalTypes::registerTypes();
    Request r;
    r.mode = mode;
    r.title = title;
    r.acceptLabel = options.value(u"accept_label"_s).toString();
    if (options.contains(u"modal"_s))
        r.modal = options.value(u"modal"_s).toBool();
    if (mode == Mode::Open) {
        r.multiple = options.value(u"multiple"_s).toBool();
        r.directory = options.value(u"directory"_s).toBool();
    }
    if (options.contains(u"filters"_s))
        r.filters = PortalTypes::value<PortalFilterList>(options.value(u"filters"_s));
    if (options.contains(u"current_filter"_s)) {
        const auto cur = PortalTypes::value<PortalFilter>(options.value(u"current_filter"_s));
        r.currentFilter = int(r.filters.indexOf(cur));
        if (r.currentFilter < 0) {
            // the spec allows a current_filter that isn't in the list (or no list at all): it then becomes one
            for (int i = 0; i < r.filters.size(); ++i)
                if (r.filters.at(i).name == cur.name)
                    r.currentFilter = i;
            if (r.currentFilter < 0 && !cur.rules.isEmpty()) {
                r.filters.append(cur);
                r.currentFilter = int(r.filters.size()) - 1;
            }
        }
    }
    if (r.currentFilter < 0 && !r.filters.isEmpty())
        r.currentFilter = 0;
    if (options.contains(u"choices"_s))
        r.choices = PortalTypes::value<PortalChoiceList>(options.value(u"choices"_s));
    r.currentName = options.value(u"current_name"_s).toString();
    const QString folder = PortalTypes::bytePath(options.value(u"current_folder"_s));
    if (!folder.isEmpty())
        r.currentFolder = QUrl::fromLocalFile(QDir::cleanPath(folder));
    const QString file = PortalTypes::bytePath(options.value(u"current_file"_s));
    if (!file.isEmpty() && mode == Mode::Save) {
        r.currentFile = QUrl::fromLocalFile(QDir::cleanPath(file));
        const QFileInfo fi(file);
        if (r.currentFolder.isEmpty())
            r.currentFolder = QUrl::fromLocalFile(fi.absolutePath());
        if (r.currentName.isEmpty())
            r.currentName = fi.fileName();
    }
    if (mode == Mode::SaveFiles && options.contains(u"files"_s)) {
        const QVariant v = options.value(u"files"_s);
        QList<QByteArray> list = PortalTypes::value<QList<QByteArray>>(v);
        for (const QByteArray &b : std::as_const(list)) {
            const QString name = PortalTypes::bytePath(b);
            if (!name.isEmpty())
                r.files.append(QFileInfo(name).fileName());
        }
    }
    return r;
}

QString defaultAcceptLabel(const Request &r)
{
    if (r.mode != Mode::Open)
        return u"Save"_s;
    return r.directory ? u"Choose"_s : u"Open"_s;
}

static bool globMatches(const QString &pattern, const QString &name)
{
    if (pattern == u"*"_s || pattern == u"*.*"_s)
        return true;
    const QRegularExpression re(QRegularExpression::wildcardToRegularExpression(pattern),
                                QRegularExpression::CaseInsensitiveOption);
    return re.match(name).hasMatch();
}

bool filterMatches(const PortalFilter &f, const QString &name, const QString &mime)
{
    if (f.rules.isEmpty())
        return true;
    static QMimeDatabase db;
    QMimeType type;
    for (const PortalFilterRule &rule : f.rules) {
        if (rule.type == 0) {
            if (globMatches(rule.pattern, name))
                return true;
        } else {
            if (rule.pattern == u"*"_s || rule.pattern == u"*/*"_s || rule.pattern == u"application/octet-stream"_s)
                return true;
            if (!type.isValid())
                type = mime.isEmpty() ? db.mimeTypeForFile(name, QMimeDatabase::MatchExtension) : db.mimeTypeForName(mime);
            if (rule.pattern.endsWith(u"/*"_s)) {   // "image/*"
                const QString major = rule.pattern.chopped(1);
                if (type.name().startsWith(major))
                    return true;
                continue;
            }
            if (type.isValid() && type.inherits(rule.pattern))
                return true;
        }
    }
    return false;
}

QString filterExtension(const PortalFilter &f)
{
    static const QRegularExpression plainExt(u"^\\*\\.([A-Za-z0-9_+-]+(?:\\.[A-Za-z0-9_+-]+)?)$"_s);
    for (const PortalFilterRule &rule : f.rules) {
        if (rule.type != 0)
            continue;
        const auto m = plainExt.match(rule.pattern);
        if (m.hasMatch()) {
            QString ext = m.captured(1);
            // "*.[pP][nN][gG]" style patterns don't match plainExt; lower-case "*.PNG" like GTK does
            return ext.toLower();
        }
    }
    static QMimeDatabase db;
    for (const PortalFilterRule &rule : f.rules) {
        if (rule.type != 1 || rule.pattern.endsWith(u"/*"_s))
            continue;
        const QMimeType t = db.mimeTypeForName(rule.pattern);
        if (t.isValid() && !t.preferredSuffix().isEmpty())
            return t.preferredSuffix();
    }
    return {};
}

// The extension of a name as the Save panel sees it: "a.tar.gz" -> "tar.gz" when known, else the last suffix.
static QString nameExtension(const QString &name)
{
    const int dot = name.lastIndexOf(u'.');
    if (dot <= 0 || dot == name.size() - 1)
        return {};
    static QMimeDatabase db;
    const QString suffix = db.suffixForFileName(name);
    if (!suffix.isEmpty())
        return suffix;
    return name.mid(dot + 1);
}

int baseNameLength(const QString &name)
{
    const QString ext = nameExtension(name);
    return ext.isEmpty() ? int(name.size()) : int(name.size() - ext.size() - 1);
}

QString nameForFilter(const QString &name, const PortalFilter &f)
{
    const QString ext = filterExtension(f);
    if (ext.isEmpty() || name.isEmpty())
        return name;
    const QString current = nameExtension(name);
    if (current.compare(ext, Qt::CaseInsensitive) == 0)
        return name;
    // already a name this filter accepts (e.g. ".jpeg" for a "*.jpg;*.jpeg" filter): keep it
    if (!current.isEmpty() && filterMatches(f, name, QString()))
        return name;
    const QString base = current.isEmpty() ? name : name.left(baseNameLength(name));
    return base + u'.' + ext;
}

QString finalSaveName(const QString &name, const PortalFilter *f)
{
    QString n = name.trimmed();
    while (n.endsWith(u'.'))
        n.chop(1);
    if (n.isEmpty() || !f)
        return n;
    if (!nameExtension(n).isEmpty())
        return n;
    const QString ext = filterExtension(*f);
    return ext.isEmpty() ? n : n + u'.' + ext;
}

QList<QUrl> saveFilesUris(const QUrl &folder, const QStringList &names)
{
    QList<QUrl> out;
    const QString dir = folder.toLocalFile();
    for (const QString &n : names)
        out.append(QUrl::fromLocalFile(QDir(dir).filePath(n)));
    return out;
}

QHash<QString, QString> initialChoices(const Request &r)
{
    QHash<QString, QString> out;
    for (const PortalChoice &c : r.choices) {
        if (c.options.isEmpty()) {
            out.insert(c.id, c.initial == u"true"_s ? u"true"_s : u"false"_s);
            continue;
        }
        QString v = c.options.constFirst().id;
        for (const PortalChoiceOption &o : c.options)
            if (o.id == c.initial)
                v = o.id;
        out.insert(c.id, v);
    }
    return out;
}

QVariantMap results(const Request &r, const QList<QUrl> &uris, const QHash<QString, QString> &choiceValues,
                    int filterIndex)
{
    PortalTypes::registerTypes();
    QVariantMap m;
    QStringList list;
    for (const QUrl &u : uris)
        list.append(u.toString(QUrl::FullyEncoded));
    m.insert(u"uris"_s, list);
    if (!r.choices.isEmpty()) {
        const QHash<QString, QString> initial = initialChoices(r);
        PortalChoiceOptionList chosen;
        for (const PortalChoice &c : r.choices) {
            QString v = choiceValues.value(c.id, initial.value(c.id));
            if (c.options.isEmpty()) {
                v = v == u"true"_s ? v : u"false"_s;
            } else {
                bool valid = false;
                for (const PortalChoiceOption &o : c.options)
                    valid = valid || o.id == v;
                if (!valid)
                    v = initial.value(c.id);
            }
            chosen.append({c.id, v});
        }
        m.insert(u"choices"_s, QVariant::fromValue(chosen));
    }
    if (filterIndex >= 0 && filterIndex < r.filters.size())
        m.insert(u"current_filter"_s, QVariant::fromValue(r.filters.at(filterIndex)));
    if (r.mode != Mode::Open)
        m.insert(u"writable"_s, true);
    return m;
}

} // namespace FileChooser
