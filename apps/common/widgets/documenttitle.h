#pragma once
// What a document's title does in Shelf's own document apps (TextEdit, Preview), as on the Mac: the file's small picture beside it
// (proxy icon) while the pointer is over the title, Cmd+click shows the folders it is in, a click opens a popover with its name and
// place. Nothing here touches a file: the popover asks, the app moves it (SafeSave::move).
#include <QAbstractButton>
#include <QIcon>
#include <QMenu>
#include <QWidget>

class QLabel;
class QLineEdit;

namespace shelfui {

QIcon documentIcon(const QString &path);           // by its kind; pixmaps only, so an icon with a name is never one of these
QString folderName(const QString &dir);            // as Finder's title says it: the home folder by the user's name, / is the computer
// The file, then every folder up to the disk. Choosing one shows it in Finder
QMenu *documentPathMenu(const QString &file, QWidget *parent);
void showInFinder(const QString &path);            // selected in its folder

// The file name to use for what was typed; empty: `why` says what is wrong with it. An ending that was left out comes back, and
// where it says what the file is (`fixedSuffix`) it can't be changed
QString checkedName(const QString &typed, const QString &old, bool fixedSuffix, QString *why);

// Return or a folder from "Where" renames or moves; Esc and a click elsewhere leave everything as it was.
class DocumentPopover : public QWidget {
    Q_OBJECT
public:
    DocumentPopover(const QString &file, bool fixedSuffix, QWidget *parent);
    void showAt(const QPoint &inParent);           // its pointer's tip
    void complain(const QString &why);             // stays open and says so
Q_SIGNALS:
    void wanted(const QString &path);              // close() it when that worked, else complain()
protected:
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
private:
    void apply(const QString &folder);
    void chooseFolder();
    QMenu *places();
    QString m_file, m_dir;
    bool m_fixed;
    QLineEdit *m_name;
    QAbstractButton *m_where;
    QLabel *m_error;
};

} // namespace shelfui
