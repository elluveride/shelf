#pragma once
// What a document's title does in Shelf's own document apps (TextEdit, Preview), as on the Mac: the file's small picture beside it
// (proxy icon) while the pointer is over the title, Cmd+click shows the folders it is in, a click opens a popover with its name and
// place. Nothing here touches a file: the popover asks, the app moves it (SafeSave::move).
#include <QAbstractButton>
#include <QIcon>
#include <QMenu>
#include <QTimer>
#include <QWidget>

#include <functional>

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

QIcon dimmed(const QIcon &icon);                   // unsaved changes nobody writes by themselves: the picture can't be dragged

// The proxy icon dragged as the file. Finder and the desktop move it (with Option they copy), other programs only read it, the
// Trash refuses it: a document that is open isn't thrown away by its title. `moved` hears where the file went, also when Finder
// takes that back, for ten minutes; it lives as long as `source`.
void dragDocument(QWidget *source, const QString &path, std::function<void(const QString &path)> moved);

// Where KWin draws the frame, a press on it never reaches the app, and Wayland starts drags only from the app's own surface: this
// lies over the icon in the frame, unseen, while the pointer is there.
class ProxyHandle : public QWidget {
    Q_OBJECT
public:
    explicit ProxyHandle(QWidget *window);
    void showOver(const QRect &inWindow);
Q_SIGNALS:
    void clicked(bool pathMenu);
    void doubleClicked();
    void dragged();
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
private:
    bool m_pressed = false;
    QPoint m_pressedAt;
    QTimer m_click;                                // a second click zooms the window instead
};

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
