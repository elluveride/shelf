#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QUrl>
#include <QVariantList>

// Settings > Appearance > Customize Icons…: a picture of the user's, or an icon of an installed set, for one app. The picture is read
// by a process of its own (this program, --read-picture) with little memory and time, so a damaged or hostile file can neither stop
// the window nor take it down. What it hands back is a plain PNG of at most 1024 px; only that is kept (ShelfKit::Icons::setOwn).
class IconChooser : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList sets READ sets NOTIFY setsChanged)          // [{value, text}], for the pop-up
    Q_PROPERTY(QStringList names READ names NOTIFY namesChanged)        // the icons of the set asked for last
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)       // own() and asIs() may answer something else

public:
    explicit IconChooser(QObject *parent = nullptr);
    ~IconChooser() override;
    QVariantList sets() const { return m_sets; }
    QStringList names() const { return m_names; }
    bool busy() const { return m_busy; }
    QString problem() const { return m_problem; }
    int revision() const { return m_revision; }

    Q_INVOKABLE void findSets();
    Q_INVOKABLE void findNames(const QString &set);
    Q_INVOKABLE void choose(const QString &icon, const QUrl &picture);
    Q_INVOKABLE void chooseDropped(const QString &icon, const QList<QUrl> &urls, const QString &own);   // own: "application/x-shelf-files"
    Q_INVOKABLE void chooseFromSet(const QString &icon, const QString &set, const QString &name);
    Q_INVOKABLE void useOriginal(const QString &icon);
    Q_INVOKABLE void setAsIs(const QString &icon, bool asIs);
    Q_INVOKABLE bool own(const QString &icon) const;
    Q_INVOKABLE bool asIs(const QString &icon) const;
    Q_INVOKABLE void forgetProblem() { setProblem({}); }

    static int readPicture(int argc, char *argv[]);   // the other process
    static QString s_reader;                          // tests: the program with --read-picture ("" = this one)
    static int s_patience;                            // ms

Q_SIGNALS:
    void setsChanged();
    void namesChanged();
    void busyChanged();
    void problemChanged();
    void revisionChanged();

private:
    void read(const QString &icon, const QString &file);
    void setProblem(const QString &text);
    void done(const QString &problem);
    QVariantList m_sets;
    QStringList m_names;
    QString m_asked;
    QString m_problem;
    int m_revision = 0;
    bool m_busy = false;
};
