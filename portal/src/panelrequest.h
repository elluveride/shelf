#pragma once
#include <QObject>
#include <QVariantList>
#include <QVariantMap>

#include "filechooserrequest.h"

// One Open/Save panel as QML sees it (portal/qml/FilePanel.qml): what the app asked for, the filter/choice state
// and accept()/cancel(), which end the portal request. Created by FileChooserPortal per D-Bus call.
class PanelRequest : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString mode READ mode CONSTANT)                 // "open" | "save" | "savefiles"
    Q_PROPERTY(QString title READ title CONSTANT)
    Q_PROPERTY(QString acceptLabel READ acceptLabel CONSTANT)
    Q_PROPERTY(QString appId READ appId CONSTANT)
    Q_PROPERTY(bool multiple READ multiple CONSTANT)
    Q_PROPERTY(bool directory READ directory CONSTANT)
    Q_PROPERTY(QVariantList filters READ filters CONSTANT)      // [{ name, extension }]
    Q_PROPERTY(int filterIndex READ filterIndex WRITE setFilterIndex NOTIFY filterIndexChanged)
    Q_PROPERTY(QVariantList choices READ choices CONSTANT)      // [{ id, label, checkbox, options: [{ id, label }] }]
    Q_PROPERTY(QVariantMap choiceValues READ choiceValues NOTIFY choiceValuesChanged)
    Q_PROPERTY(QString startFolder READ startFolder CONSTANT)   // file:// URL
    Q_PROPERTY(QString currentName READ currentName CONSTANT)
    Q_PROPERTY(QStringList files READ files CONSTANT)           // SaveFiles: names written into the folder
    Q_PROPERTY(bool finished READ isFinished NOTIFY finishedChanged)
    // Save panels: browser shown (expanded) or the small panel; remembered for all apps like macOS
    Q_PROPERTY(bool saveExpanded READ saveExpanded WRITE setSaveExpanded NOTIFY saveExpandedChanged)

public:
    PanelRequest(const FileChooser::Request &request, const QString &appId, QObject *parent = nullptr);

    QString mode() const;
    QString title() const { return m_request.title; }
    QString acceptLabel() const;
    QString appId() const { return m_appId; }
    bool multiple() const { return m_request.multiple; }
    bool directory() const { return m_request.directory; }
    QVariantList filters() const;
    int filterIndex() const { return m_filterIndex; }
    void setFilterIndex(int i);
    QVariantList choices() const;
    QVariantMap choiceValues() const;
    QString startFolder() const;
    QString currentName() const { return m_request.currentName; }
    QStringList files() const { return m_request.files; }
    bool isFinished() const { return m_finished; }
    bool saveExpanded() const;
    void setSaveExpanded(bool e);
    const FileChooser::Request &request() const { return m_request; }

    // Whether the panel lets this item be chosen: folders only in directory mode; files must pass the current
    // filter in Open mode; Save panels choose a folder, so files are only shown (dimmed).
    Q_INVOKABLE bool allows(const QString &name, const QString &mime, bool isDir) const;
    Q_INVOKABLE void setChoice(const QString &id, const QString &value);
    Q_INVOKABLE QString nameForFilter(const QString &name, int filterIndex) const;
    Q_INVOKABLE QString finalName(const QString &name) const;
    Q_INVOKABLE int baseNameLength(const QString &name) const { return FileChooser::baseNameLength(name); }
    Q_INVOKABLE bool exists(const QString &url) const;
    Q_INVOKABLE bool isLocal(const QString &url) const;
    Q_INVOKABLE QString childUrl(const QString &folderUrl, const QString &name) const;
    // SaveFiles: names of `files` that already exist in folderUrl (the panel asks before replacing them)
    Q_INVOKABLE QStringList existingIn(const QString &folderUrl) const;

    // End the request. Open: the chosen URLs; Save: [folder/name]; SaveFiles: [folder] (expanded here).
    Q_INVOKABLE void accept(const QStringList &urls);
    Q_INVOKABLE void cancel();
    // the portal's Request.Close (the app gave up): end without an answer the app will read
    void close();

    // per-app last folder (~/.config/shelf/filepanel.conf), shared between Open and Save like macOS
    static QString rememberedFolder(const QString &appId);
    static void rememberFolder(const QString &appId, const QUrl &folder);

Q_SIGNALS:
    void filterIndexChanged();
    void choiceValuesChanged();
    void finishedChanged();
    void saveExpandedChanged();
    // response: 0 success, 1 cancelled, 2 other (closed)
    void done(uint response, const QVariantMap &results);
    void closeRequested();   // QML closes the window

private:
    void finish(uint response, const QVariantMap &results);
    FileChooser::Request m_request;
    QString m_appId;
    int m_filterIndex = -1;
    QHash<QString, QString> m_choices;
    bool m_finished = false;
};
