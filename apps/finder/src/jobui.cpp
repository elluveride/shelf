#include "jobui.h"
#include "fileops.h"
#include "finderutil.h"

#include <KIO/CopyJob>
#include <KIO/WorkerBase>
#include <QDir>
#include <QFileInfo>

using namespace Qt::StringLiterals;

namespace
{
QString quoted(const QString &s) { return u"\u201c"_s + s + u"\u201d"_s; }
QString nameOf(const QUrl &u) { return u.fileName().isEmpty() ? u.toDisplayString(QUrl::PreferLocalFile) : u.fileName(); }
}

FinderAskUser::FinderAskUser(FileOps *ops, QObject *parent)
    : KIO::AskUserActionInterface(parent)
    , m_ops(ops)
{
}

// "An item named “X” already exists in this location. Do you want to replace it with the one you're moving?"
// Keep Both / Stop / Replace (Merge for a folder onto a folder). KIO would overwrite the old item for good, and in a merged
// folder without asking again: on this computer FileOps::makeRoom puts what is in the way in the Trash first;
// Skip and Apply to All for multi-item jobs. The choice with Apply to All is remembered for the rest of the job.
void FinderAskUser::askUserRename(KJob *job, const QString &, const QUrl &src, const QUrl &dest, KIO::RenameDialog_Options options,
                                  KIO::filesize_t, KIO::filesize_t, const QDateTime &, const QDateTime &, const QDateTime &,
                                  const QDateTime &)
{
    QPointer<KJob> j(job);
    // (for a move on one volume KIO says nothing about folders)
    const auto folder = [](const QUrl &u) { const QFileInfo fi(u.toLocalFile()); return u.isLocalFile() && fi.isDir(); };
    const bool dirs = ((options & KIO::RenameDialog_DestIsDirectory) && (options & KIO::RenameDialog_SourceIsDirectory))
        || (folder(src) && !QFileInfo(src.toLocalFile()).isSymLink() && folder(dest));
    auto reply = [this, j, src, dest, dirs](const QString &choice, bool all) {
        if (!j)
            return;
        if (choice == u"keepBoth") {
            const QUrl dir = dest.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
            QStringList existing;
            if (dir.isLocalFile())
                existing = QDir(dir.toLocalFile()).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
            existing.append(dest.fileName());
            QUrl to = dir;
            to.setPath(to.path() + u'/' + FinderUtil::keepBothName(dest.fileName(), existing));
            Q_EMIT askUserRenameResult(KIO::Result_Rename, to, j);
        } else if (choice == u"replace" && dest.isLocalFile() && m_ops) {
            // never OverwriteAll: every conflict has to come through here ("Apply to All" is remembered in FileOps)
            // a folder in place of a file: told to overwrite, KIO takes the file for the folder and makes none. The name is free
            // now, so it is told to use that.
            const QFileInfo from(src.toLocalFile());
            const bool fresh = !dirs && src.isLocalFile() && from.isDir() && !from.isSymLink();
            m_ops->makeRoom(j, src, dest, dirs, [this, j, dest, fresh](bool ok) {
                if (j)
                    Q_EMIT askUserRenameResult(!ok ? KIO::Result_Cancel : fresh ? KIO::Result_Rename : KIO::Result_Overwrite, ok && fresh ? dest : QUrl(), j);
            });
        } else if (choice == u"replace") {
            Q_EMIT askUserRenameResult(all ? KIO::Result_OverwriteAll : KIO::Result_Overwrite, {}, j);
        } else if (choice == u"skip") {
            Q_EMIT askUserRenameResult(all ? KIO::Result_AutoSkip : KIO::Result_Skip, {}, j);
        } else {
            Q_EMIT askUserRenameResult(KIO::Result_Cancel, {}, j);
        }
    };
    if (!m_ops) {
        reply(u"stop"_s, false);
        return;
    }
    if (dirs && m_ops->merges(job, src)) {   // KIO asks again for every folder inside
        Q_EMIT askUserRenameResult(KIO::Result_Overwrite, {}, job);
        return;
    }
    // KIO compares the addresses only: through a linked folder one item has two
    const QFileInfo from(src.toLocalFile()), to(dest.toLocalFile());
    const bool same = src.isLocalFile() && dest.isLocalFile() && !from.isSymLink() && !to.isSymLink() && from.exists()
        && from.canonicalFilePath() == to.canonicalFilePath();
    const bool itself = same || (options & KIO::RenameDialog_OverwriteItself);
    const bool canReplace = (options & (KIO::RenameDialog_Overwrite | KIO::RenameDialog_OverwriteItself)) && !itself;
    const bool moving = qobject_cast<KIO::CopyJob *>(job) && static_cast<KIO::CopyJob *>(job)->operationMode() == KIO::CopyJob::Move;
    QVariantList buttons;
    if (canReplace)
        buttons.append(QVariantMap{{u"id"_s, u"replace"_s}, {u"text"_s, dirs ? u"Merge"_s : u"Replace"_s}});
    if (!(options & KIO::RenameDialog_NoRename))
        buttons.append(QVariantMap{{u"id"_s, u"keepBoth"_s}, {u"text"_s, u"Keep Both"_s}, {u"default"_s, true}});   // Return never replaces a file
    if (options & KIO::RenameDialog_Skip)
        buttons.append(QVariantMap{{u"id"_s, u"skip"_s}, {u"text"_s, u"Skip"_s}});
    buttons.append(QVariantMap{{u"id"_s, u"stop"_s}, {u"text"_s, u"Stop"_s}, {u"cancel"_s, true}});
    const QString name = nameOf(dest);
    QString info = itself ? u"The item can\u2019t be replaced by itself."_s
                          : (moving ? u"Do you want to replace it with the one you\u2019re moving?"_s
                                    : u"Do you want to replace it with the one you\u2019re copying?"_s);
    if (dirs)
        info = moving ? u"Do you want to merge it with the folder you\u2019re moving? Items with the same name are replaced."_s
                      : u"Do you want to merge it with the folder you\u2019re copying? Items with the same name are replaced."_s;
    if (canReplace)
        info += !dest.isLocalFile() ? (dirs ? u" The older ones are deleted immediately."_s : u" The older one is deleted immediately."_s)
                                    : (dirs ? u" The older ones go to the Trash."_s : u" The older one goes to the Trash."_s);
    m_ops->ask(job, u"conflict"_s,
               QVariantMap{{u"title"_s, u"An item named %1 already exists in this location."_s.arg(quoted(name))},
                           {u"info"_s, info},
                           {u"icon"_s, u"finder"_s},
                           {u"name"_s, name},
                           {u"buttons"_s, buttons},
                           {u"applyToAll"_s, bool(options & KIO::RenameDialog_MultipleItems)}},
               reply);
}

// An item the job can't read/write: "The operation can't be completed because ..." with Skip / Stop (and
// Try Again unless KIO says retrying is pointless).
void FinderAskUser::askUserSkip(KJob *job, KIO::SkipDialog_Options options, const QString &errorText)
{
    QPointer<KJob> j(job);
    auto reply = [this, j](const QString &choice, bool all) {
        if (!j)
            return;
        if (choice == u"skip")
            Q_EMIT askUserSkipResult(all ? KIO::Result_AutoSkip : KIO::Result_Skip, j);
        else if (choice == u"retry")
            Q_EMIT askUserSkipResult(KIO::Result_Retry, j);
        else if (choice == u"replaceChars")
            Q_EMIT askUserSkipResult(all ? KIO::Result_ReplaceAllInvalidChars : KIO::Result_ReplaceInvalidChars, j);
        else
            Q_EMIT askUserSkipResult(KIO::Result_Cancel, j);
    };
    if (!m_ops) {
        reply(u"stop"_s, false);
        return;
    }
    QVariantList buttons;
    const bool multiple = options & KIO::SkipDialog_MultipleItems;
    if (multiple)
        buttons.append(QVariantMap{{u"id"_s, u"skip"_s}, {u"text"_s, u"Skip"_s}, {u"default"_s, true}});
    if (options & KIO::SkipDialog_Replace_Invalid_Chars)
        buttons.append(QVariantMap{{u"id"_s, u"replaceChars"_s}, {u"text"_s, u"Replace Characters"_s}});
    if (!(options & KIO::SkipDialog_Hide_Retry))
        buttons.append(QVariantMap{{u"id"_s, u"retry"_s}, {u"text"_s, u"Try Again"_s}});
    buttons.append(QVariantMap{{u"id"_s, u"stop"_s}, {u"text"_s, multiple ? u"Stop"_s : u"OK"_s}, {u"cancel"_s, true},
                               {u"default"_s, !multiple}});
    m_ops->ask(job, u"skip"_s,
               QVariantMap{{u"title"_s, u"The operation can\u2019t be completed."_s}, {u"info"_s, errorText},
                           {u"icon"_s, u"finder"_s}, {u"buttons"_s, buttons}, {u"applyToAll"_s, multiple}},
               reply);
}

void FinderAskUser::askUserDelete(const QList<QUrl> &urls, DeletionType type, ConfirmationType confirmation, QWidget *parent)
{
    // Move to Trash never asks on macOS; Finder's own Empty Trash alert already asked before its job ran
    if ((type == Trash || type == EmptyTrash) && confirmation == DefaultConfirmation) {
        Q_EMIT askUserDeleteResult(true, urls, type, parent);
        return;
    }
    if (!m_ops) {
        Q_EMIT askUserDeleteResult(false, urls, type, parent);
        return;
    }
    const QString what = urls.size() == 1 ? quoted(nameOf(urls.constFirst())) : u"the %1 selected items"_s.arg(urls.size());
    QString title = u"Are you sure you want to delete %1?"_s.arg(what);
    QString info = u"This item will be deleted immediately. You can\u2019t undo this action."_s;
    if (type == DeleteInsteadOfTrash || type == DeleteNoTrashAvailable)
        info = u"It can\u2019t be moved to the Trash, so it will be deleted immediately. You can\u2019t undo this action."_s;
    if (type == EmptyTrash) {
        title = u"Are you sure you want to permanently erase the items in the Trash?"_s;
        info = u"You can\u2019t undo this action."_s;
    }
    const QVariantList buttons{QVariantMap{{u"id"_s, u"delete"_s}, {u"text"_s, type == EmptyTrash ? u"Empty Trash"_s : u"Delete"_s},
                                           {u"destructive"_s, true}},
                               QVariantMap{{u"id"_s, u"cancel"_s}, {u"text"_s, u"Cancel"_s}, {u"cancel"_s, true}, {u"default"_s, true}}};   // Return never deletes
    m_ops->ask(nullptr, u"delete"_s, QVariantMap{{u"title"_s, title}, {u"info"_s, info}, {u"icon"_s, u"finder"_s}, {u"buttons"_s, buttons}},
               [this, urls, type, parent](const QString &choice, bool) { Q_EMIT askUserDeleteResult(choice == u"delete", urls, type, parent); });
}

// A worker's question (sftp host key, smb "share needs a password"-style notices): its own text and buttons.
void FinderAskUser::requestUserMessageBox(MessageDialogType type, const QString &text, const QString &title,
                                          const QString &primaryActionText, const QString &secondaryActionText, const QString &,
                                          const QString &, const QString &, const QString &details, QWidget *)
{
    using WB = KIO::WorkerBase;
    QVariantList buttons;
    const auto add = [&buttons](int code, const QString &label, bool def, bool cancel = false) {
        buttons.append(QVariantMap{{u"id"_s, QString::number(code)}, {u"text"_s, label}, {u"default"_s, def}, {u"cancel"_s, cancel}});
    };
    // Return doesn't wave a warning through (a server whose key has changed)
    const bool warning = type == WarningTwoActions || type == WarningTwoActionsCancel || type == WarningContinueCancel;
    switch (type) {
    case QuestionTwoActions:
    case WarningTwoActions:
        add(WB::PrimaryAction, primaryActionText.isEmpty() ? u"Yes"_s : primaryActionText, !warning);
        add(WB::SecondaryAction, secondaryActionText.isEmpty() ? u"No"_s : secondaryActionText, warning, true);
        break;
    case QuestionTwoActionsCancel:
    case WarningTwoActionsCancel:
        add(WB::PrimaryAction, primaryActionText.isEmpty() ? u"Yes"_s : primaryActionText, !warning);
        add(WB::SecondaryAction, secondaryActionText.isEmpty() ? u"No"_s : secondaryActionText, false);
        add(WB::Cancel, u"Cancel"_s, warning, true);
        break;
    case WarningContinueCancel:
        add(WB::Continue, primaryActionText.isEmpty() ? u"Continue"_s : primaryActionText, false);
        add(WB::Cancel, u"Cancel"_s, true, true);
        break;
    case Information:
    case Error:
        add(WB::Ok, u"OK"_s, true, true);
        break;
    }
    if (!m_ops) {
        Q_EMIT messageBoxResult(type == Information || type == Error ? WB::Ok : WB::Cancel);
        return;
    }
    QString info = text;
    if (!details.isEmpty())
        info += u"\n\n"_s + details;
    m_ops->ask(nullptr, u"message"_s,
               QVariantMap{{u"title"_s, title.isEmpty() ? u"Finder"_s : title}, {u"info"_s, info},
                           {u"icon"_s, u"finder"_s}, {u"buttons"_s, buttons}},
               [this](const QString &choice, bool) { Q_EMIT messageBoxResult(choice.toInt()); });
}

void FinderAskUser::askIgnoreSslErrors(const QVariantMap &data, QWidget *)
{
    if (!m_ops) {
        Q_EMIT askIgnoreSslErrorsResult(0);
        return;
    }
    const QString host = data.value(u"hostname"_s).toString();
    const QVariantList buttons{QVariantMap{{u"id"_s, u"cancel"_s}, {u"text"_s, u"Cancel"_s}, {u"default"_s, true}, {u"cancel"_s, true}},
                               QVariantMap{{u"id"_s, u"continue"_s}, {u"text"_s, u"Continue"_s}}};
    m_ops->ask(nullptr, u"ssl"_s,
               QVariantMap{{u"title"_s, u"Finder can\u2019t verify the identity of the server %1."_s.arg(quoted(host))},
                           {u"info"_s, u"The certificate for this server is invalid. You might be connecting to a server that is "
                                       u"pretending to be %1, which could put your confidential information at risk."_s.arg(quoted(host))},
                           {u"icon"_s, u"finder"_s}, {u"buttons"_s, buttons}},
               [this](const QString &choice, bool) { Q_EMIT askIgnoreSslErrorsResult(choice == u"continue" ? 1 : 0); });
}

FinderOpenWith::FinderOpenWith(FileOps *ops, QObject *parent)
    : KIO::OpenWithHandlerInterface(parent)
    , m_ops(ops)
{
}

void FinderOpenWith::promptUserForApplication(KJob *, const QList<QUrl> &urls, const QString &)
{
    // macOS: "There is no application set to open the document “X”." The job ends cancelled (no second alert).
    if (m_ops && !urls.isEmpty())
        m_ops->noApplication(nameOf(urls.constFirst()));
    Q_EMIT canceled();
}

FinderJobUi::FinderJobUi(FileOps *ops)
    : KJobUiDelegate(KJobUiDelegate::AutoHandlingDisabled)
{
    new FinderAskUser(ops, this);
    new FinderOpenWith(ops, this);
}
