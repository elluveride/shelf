#pragma once
#include <QObject>
#include <QProcess>
#include <QQmlEngine>
#include <QUrl>
#include <QVariantList>

// Backend of the Setup Assistant (first-login onboarding, IDEA.md 9.3): the install markers, the system-wide keyd
// Cmd-key layout (switched by a tiny root helper through pkexec), and the account picture SDDM shows. Appearance,
// accent, wallpaper and Dock choices go through ShellSettings (the shell's own class), never through here.
class SetupAssistant : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // "pc" (Alt acts as Cmd), "mac" (Mac keyboard), "off" (no Shelf keyd config) or "custom" (edited by hand)
    Q_PROPERTY(QString keyboardLayout READ keyboardLayout NOTIFY keyboardChanged)
    Q_PROPERTY(bool keyboardBusy READ keyboardBusy NOTIFY keyboardChanged)
    Q_PROPERTY(QString keyboardError READ keyboardError NOTIFY keyboardChanged)
    // pkexec and the helper are installed, so the switch can be made from here
    Q_PROPERTY(bool canChangeKeyboard READ canChangeKeyboard CONSTANT)
    // shelf-keyd's layouts are installed (without them there's nothing to switch to)
    Q_PROPERTY(bool keydLayoutsInstalled READ keydLayoutsInstalled CONSTANT)
    Q_PROPERTY(QUrl userPicture READ userPicture NOTIFY pictureChanged)
    Q_PROPERTY(QString userName READ userName CONSTANT)

public:
    explicit SetupAssistant(QObject *parent = nullptr);

    // ~/.local/share/shelf (XDG_DATA_HOME): install.sh leaves setup-assistant.pending there
    static QString dataDir();
    // Launch at login only in a Shelf session, with .pending present and .done absent. `reason` says why not.
    static bool shouldAutostart(const QString &dir, bool shelfSession, QString *reason = nullptr);
    static bool validLayout(const QString &layout);
    // Which shared layout /etc/keyd/shelf.conf is a copy of
    static QString detectLayout(const QString &conf, const QString &shareDir);

    QString keyboardLayout() const { return m_layout; }
    bool keyboardBusy() const { return m_proc != nullptr; }
    QString keyboardError() const { return m_keyboardError; }
    bool canChangeKeyboard() const;
    bool keydLayoutsInstalled() const;
    QUrl userPicture() const;
    QString userName() const;

    // Removes .pending, writes .done. Emits finished().
    Q_INVOKABLE bool finish();
    // Pictures the owner can pick: the asset pack's user-pictures (and the raw ~/apple-assets copy), or, when
    // there are none, the FOSS Plasma avatars. [{name, url}] sorted by name, one per name.
    Q_INVOKABLE QVariantList userPictures() const;
    // Square-crops and saves the image as ~/.face.icon (SDDM) and ~/.face (KDE); backs up files Shelf didn't write.
    Q_INVOKABLE bool setUserPicture(const QUrl &source);
    // Runs `pkexec <helper> <layout>` asynchronously; false = rejected (bad layout, busy, or no pkexec).
    Q_INVOKABLE bool setKeyboard(const QString &layout);
    // The command the owner can run by hand
    Q_INVOKABLE QString keyboardCommand(const QString &layout) const;

Q_SIGNALS:
    void keyboardChanged();
    void pictureChanged();
    void finished();

private:
    QString keydConf() const;
    QString keydShare() const;
    QString helper() const;
    QString pkexec() const;
    QProcess *m_proc = nullptr;
    QString m_layout;
    QString m_keyboardError;
    int m_pictureRevision = 0;
};
