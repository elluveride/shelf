#pragma once
#include <QString>
#include <QStringList>

class PreviewWindow;

// Opens the first document named on the command line (arguments as from QCoreApplication::arguments(), program
// name first; file:// URLs accepted). A path that won't load is reported in a sheet on the window, never by
// falling back to the Open dialog. Returns false only when a named document failed to open.
bool openFromArguments(PreviewWindow &window, const QStringList &arguments, QString *error = nullptr);
