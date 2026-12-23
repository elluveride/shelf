#pragma once
#include <QAbstractButton>
#include <QDialog>
#include <QList>

#include <functional>

class QLineEdit;

// Alerts of Shelf's Qt Widgets apps, laid out like Finder's (JobAlert.qml, tokens portalDialog): app icon top left, bold
// title, body, optional password field, capsule buttons. No QMessageBox: it draws KDE's dialog.
namespace shelfui {

class CapsuleButton : public QAbstractButton {
    Q_OBJECT
public:
    CapsuleButton(const QString &text, bool primary, QWidget *parent = nullptr);
    QSize sizeHint() const override;
    void setDestructive(bool on) { m_destructive = on; update(); }
protected:
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
private:
    bool m_primary;
    bool m_destructive = false;
};

struct AlertButton {
    enum Role { Normal, Default, Cancel, Destructive };
    QString id, text;
    Role role = Normal;
};

struct AlertSpec {
    QString title, info;
    QList<AlertButton> buttons;      // empty = OK
    bool password = false;           // a password field above the buttons; the default button waits for text
    QString error;                   // red line under the field ("The password is incorrect.")
};

class Alert : public QDialog {
    Q_OBJECT
public:
    // the button's id ("" = closed without one) and what was typed. The typed text is wiped from the field afterwards.
    using Reply = std::function<void(const QString &id, const QString &password)>;

    Alert(const AlertSpec &spec, QWidget *parent);
    QString title() const { return m_title; }
    QString info() const { return m_info; }
    void choose(const QString &id);

    // shows it (window-modal for `parent`) and deletes it when it is closed
    static Alert *show(QWidget *parent, const QString &title, const QString &info);
    static Alert *ask(QWidget *parent, const AlertSpec &spec, Reply reply);
    // the asset-pack picture and theme icon of this app's alerts ("textedit", "shelf-textedit"); Preview's by default
    static void setAppIcon(const QString &asset, const QString &themeIcon);
protected:
    void paintEvent(QPaintEvent *) override;
    void showEvent(QShowEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void done(int result) override;
private:
    QString m_title, m_info, m_choice, m_cancel;
    QLineEdit *m_field = nullptr;
    Reply m_reply;
};

} // namespace shelfui
