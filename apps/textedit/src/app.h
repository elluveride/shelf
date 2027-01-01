#pragma once
#include <QObject>
#include <QPointer>
#include <QStringList>

class Document;
class EditorWindow;

// The running TextEdit: its windows, Open Recent, settings, and org.shelf.TextEdit so a second launch opens its files here.
class App : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.TextEdit")
public:
    explicit App(QObject *parent = nullptr);
    static App *instance();
    QStringList recent() const;                    // existing files, newest first
    void clearRecent();
    void noteRecent(const QString &path);
    bool newIsPlain() const;
    bool rulerShown() const;                       // View of the last window that changed it
    void setRulerShown(bool on);
    void restore();                                // documents a crash or a logout left unsaved
    QList<EditorWindow *> windows() const;
    EditorWindow *newWindow();
    bool openPath(const QString &path, QWidget *from = nullptr);

public Q_SLOTS:
    // `token`: the launcher's xdg-activation token, so the window may come to the front
    Q_SCRIPTABLE void Open(const QStringList &paths, const QString &token);

Q_SIGNALS:
    void recentChanged();

private Q_SLOTS:
    void titleClicked(const QString &windowClass, const QString &caption, double x, bool pathMenu);   // org.shelf.Decoration
    void titleIcon(const QString &windowClass, const QString &caption, double x, double y, bool active, bool shown);

private:
    EditorWindow *show(Document *doc);
    void showSettings(QWidget *from);
    void raise(EditorWindow *w);
    QList<QPointer<EditorWindow>> m_windows;
    QPointer<QWidget> m_settings;
    QString m_token;
};
