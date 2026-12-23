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
    for (int i = 1; i < arguments.size(); ++i) {
        const QString &arg = arguments.at(i);
        if (arg.startsWith(u'-'))
            continue;
        const QUrl url(arg);
        path = url.isLocalFile() ? url.toLocalFile() : arg;
        break;
    }
    if (path.isEmpty())
        return true;
    QString reason;
    if (window.loadDocument(path, &reason))
        return true;
    const QString name = QFileInfo(path).fileName();
    const QString text = QObject::tr("The file “%1” couldn’t be opened.").arg(name);
    if (error)
        *error = text + u' ' + reason;
    preview::Alert::show(&window, text, QFileInfo::exists(path) ? reason : QObject::tr("It doesn’t exist."));
    return false;
}
