#include "launch.h"
#include "alert.h"
#include "previewwindow.h"

#include <QFileInfo>
#include <QUrl>

using namespace Qt::StringLiterals;

bool openFromArguments(PreviewWindow &window, const QStringList &arguments, QString *error)
{
    if (error)
        error->clear();
    QString path;
    bool markup = false;
    for (int i = 1; i < arguments.size(); ++i) {
        const QString &arg = arguments.at(i);
        if (arg == u"--markup") markup = true;   // from a screenshot's thumbnail
        if (arg.startsWith(u'-'))
            continue;
        const QUrl url(arg);
        path = url.isLocalFile() ? url.toLocalFile() : arg;
        break;
    }
    if (path.isEmpty())
        return true;
    QString reason;
    if (window.loadDocument(path, &reason)) {
        if (markup) window.showMarkup();
        return true;
    }
    if (window.needsPassword()) {   // the question alone, the window comes with the document
        window.openInteractively(path, markup, u" "_s);
        return false;
    }
    const QString name = QFileInfo(path).fileName();
    const QString text = QObject::tr("The file “%1” couldn’t be opened.").arg(name);
    if (error)
        *error = text + u' ' + reason;
    shelfui::Alert::show(&window, text, QFileInfo::exists(path) ? reason : QObject::tr("It doesn’t exist."));
    return false;
}
