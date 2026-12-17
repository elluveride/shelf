#pragma once
// Finder's KIO job UI (M4 "no KDE UI"): every question a KIO job asks (name conflict, an item it can't copy, a
// worker's message box, an untrusted certificate, delete confirmation, "open with what?") goes to FileOps, which
// shows a Golden Gate alert in QML (qml/JobAlert.qml) and answers the job. Without a delegate KIO jobs just fail
// with an error string; with KIOWidgets' delegate they would show KDE's RenameDialog/SkipDialog/KMessageBox.
#include <KIO/AskUserActionInterface>
#include <KIO/OpenWithHandlerInterface>
#include <KJobUiDelegate>
#include <QPointer>

class FileOps;

class FinderAskUser : public KIO::AskUserActionInterface
{
    Q_OBJECT
public:
    FinderAskUser(FileOps *ops, QObject *parent);
    void askUserRename(KJob *job, const QString &title, const QUrl &src, const QUrl &dest, KIO::RenameDialog_Options options,
                       KIO::filesize_t sizeSrc, KIO::filesize_t sizeDest, const QDateTime &ctimeSrc, const QDateTime &ctimeDest,
                       const QDateTime &mtimeSrc, const QDateTime &mtimeDest) override;
    void askUserSkip(KJob *job, KIO::SkipDialog_Options options, const QString &errorText) override;
    void askUserDelete(const QList<QUrl> &urls, DeletionType deletionType, ConfirmationType confirmationType, QWidget *parent) override;
    void requestUserMessageBox(MessageDialogType type, const QString &text, const QString &title, const QString &primaryActionText,
                               const QString &secondaryActionText, const QString &primaryActionIconName,
                               const QString &secondaryActionIconName, const QString &dontAskAgainName, const QString &details,
                               QWidget *parent) override;
    void askIgnoreSslErrors(const QVariantMap &sslErrorData, QWidget *parent) override;

private:
    QPointer<FileOps> m_ops;
};

// "Which application?" for a file with no handler: Finder says so in an alert instead of KDE's Open With dialog.
class FinderOpenWith : public KIO::OpenWithHandlerInterface
{
    Q_OBJECT
public:
    FinderOpenWith(FileOps *ops, QObject *parent);
    void promptUserForApplication(KJob *job, const QList<QUrl> &urls, const QString &mimeType) override;

private:
    QPointer<FileOps> m_ops;
};

// One per job (KJob owns its delegate); KIO finds the interfaces as its direct children.
class FinderJobUi : public KJobUiDelegate
{
    Q_OBJECT
public:
    explicit FinderJobUi(FileOps *ops);
};
