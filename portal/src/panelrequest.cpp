#include "panelrequest.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

PanelRequest::PanelRequest(const FileChooser::Request &request, const QString &appId, QObject *parent)
    : QObject(parent)
    , m_request(request)
    , m_appId(appId)
    , m_filterIndex(request.currentFilter)
    , m_choices(FileChooser::initialChoices(request))
{
}

QString PanelRequest::mode() const
{
    switch (m_request.mode) {
    case FileChooser::Mode::Open:
        return u"open"_s;
    case FileChooser::Mode::Save:
        return u"save"_s;
    case FileChooser::Mode::SaveFiles:
        return u"savefiles"_s;
    }
    return u"open"_s;
}

QString PanelRequest::acceptLabel() const
{
    QString l = m_request.acceptLabel.isEmpty() ? FileChooser::defaultAcceptLabel(m_request) : m_request.acceptLabel;
    l.remove(u'_');   // GTK mnemonics ("_Open")
    l.remove(u'&');   // Qt mnemonics
    return l;
}

QVariantList PanelRequest::filters() const
{
    QVariantList out;
    for (const PortalFilter &f : m_request.filters)
        out.append(QVariantMap{{u"name"_s, f.name}, {u"extension"_s, FileChooser::filterExtension(f)}});
    return out;
}

void PanelRequest::setFilterIndex(int i)
{
    if (i < -1 || i >= m_request.filters.size() || i == m_filterIndex)
        return;
    m_filterIndex = i;
    Q_EMIT filterIndexChanged();
}

QVariantList PanelRequest::choices() const
{
    QVariantList out;
    for (const PortalChoice &c : m_request.choices) {
        QVariantList options;
        for (const PortalChoiceOption &o : c.options)
            options.append(QVariantMap{{u"id"_s, o.id}, {u"label"_s, o.label}});
        out.append(QVariantMap{{u"id"_s, c.id}, {u"label"_s, c.label}, {u"checkbox"_s, c.options.isEmpty()},
                               {u"options"_s, options}});
    }
    return out;
}

QVariantMap PanelRequest::choiceValues() const
{
    QVariantMap m;
    for (auto it = m_choices.cbegin(); it != m_choices.cend(); ++it)
        m.insert(it.key(), it.value());
    return m;
}

void PanelRequest::setChoice(const QString &id, const QString &value)
{
    if (!m_choices.contains(id) || m_choices.value(id) == value)
        return;
    m_choices.insert(id, value);
    Q_EMIT choiceValuesChanged();
}

QString PanelRequest::startFolder() const
{
    auto usable = [](const QString &path) { return !path.isEmpty() && QFileInfo(path).isDir(); };
    if (m_request.currentFolder.isLocalFile() && usable(m_request.currentFolder.toLocalFile()))
        return m_request.currentFolder.toString();
    const QString remembered = rememberedFolder(m_appId);
    if (usable(QUrl(remembered).toLocalFile()))
        return remembered;
    // macOS starts panels in Documents until the app has a last-used folder
    const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (usable(docs) && QDir(docs) != QDir::home())
        return QUrl::fromLocalFile(docs).toString();
    return QUrl::fromLocalFile(QDir::homePath()).toString();
}

bool PanelRequest::allows(const QString &name, const QString &mime, bool isDir) const
{
    if (m_request.directory)
        return isDir;
    if (isDir)
        return false;   // folders open, they aren't chosen
    if (m_request.mode != FileChooser::Mode::Open)
        return false;
    if (m_filterIndex < 0 || m_filterIndex >= m_request.filters.size())
        return true;
    return FileChooser::filterMatches(m_request.filters.at(m_filterIndex), name, mime);
}

QString PanelRequest::nameForFilter(const QString &name, int filterIndex) const
{
    if (filterIndex < 0 || filterIndex >= m_request.filters.size())
        return name;
    return FileChooser::nameForFilter(name, m_request.filters.at(filterIndex));
}

QString PanelRequest::finalName(const QString &name) const
{
    const PortalFilter *f = m_filterIndex >= 0 && m_filterIndex < m_request.filters.size() ? &m_request.filters.at(m_filterIndex) : nullptr;
    return FileChooser::finalSaveName(name, f);
}

bool PanelRequest::exists(const QString &url) const
{
    const QUrl u(url);
    return u.isLocalFile() && QFileInfo::exists(u.toLocalFile());
}

bool PanelRequest::isLocal(const QString &url) const
{
    return QUrl(url).isLocalFile();
}

QString PanelRequest::childUrl(const QString &folderUrl, const QString &name) const
{
    const QUrl u(folderUrl);
    if (!u.isLocalFile())
        return {};
    return QUrl::fromLocalFile(QDir(u.toLocalFile()).filePath(name)).toString();
}

QStringList PanelRequest::existingIn(const QString &folderUrl) const
{
    QStringList out;
    const QString dir = QUrl(folderUrl).toLocalFile();
    for (const QString &n : m_request.files)
        if (QFileInfo::exists(QDir(dir).filePath(n)))
            out.append(n);
    return out;
}

void PanelRequest::accept(const QStringList &urls)
{
    if (m_finished)
        return;
    QList<QUrl> list;
    for (const QString &s : urls) {
        const QUrl u(s);
        if (u.isValid() && !u.isEmpty())
            list.append(u);
    }
    if (list.isEmpty())
        return;
    QUrl folder;
    if (m_request.mode == FileChooser::Mode::SaveFiles) {
        folder = list.constFirst();
        list = FileChooser::saveFilesUris(folder, m_request.files);
    } else if (m_request.directory && list.size() == 1) {
        folder = list.constFirst();
    } else {
        folder = list.constFirst().adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
    }
    if (folder.isLocalFile())
        rememberFolder(m_appId, folder);
    finish(0, FileChooser::results(m_request, list, m_choices, m_filterIndex));
}

void PanelRequest::cancel()
{
    finish(1, {});
}

void PanelRequest::close()
{
    finish(2, {});
}

void PanelRequest::finish(uint response, const QVariantMap &results)
{
    if (m_finished)
        return;
    m_finished = true;
    Q_EMIT finishedChanged();
    Q_EMIT done(response, results);
    Q_EMIT closeRequested();
}

static QString settingsFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/shelf/filepanel.conf"_s;
}

bool PanelRequest::saveExpanded() const
{
    QSettings s(settingsFile(), QSettings::IniFormat);
    return s.value(u"Save/Expanded"_s, true).toBool();
}

void PanelRequest::setSaveExpanded(bool e)
{
    if (e == saveExpanded())
        return;
    QSettings s(settingsFile(), QSettings::IniFormat);
    s.setValue(u"Save/Expanded"_s, e);
    Q_EMIT saveExpandedChanged();
}

QString PanelRequest::rememberedFolder(const QString &appId)
{
    QSettings s(settingsFile(), QSettings::IniFormat);
    return s.value(u"LastFolder/"_s + (appId.isEmpty() ? u"_"_s : appId)).toString();
}

void PanelRequest::rememberFolder(const QString &appId, const QUrl &folder)
{
    QSettings s(settingsFile(), QSettings::IniFormat);
    s.setValue(u"LastFolder/"_s + (appId.isEmpty() ? u"_"_s : appId), folder.toString());
}
