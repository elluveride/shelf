#pragma once
#include <QAbstractButton>
#include <QDialog>

// Preview's alerts, laid out like Finder's (JobAlert.qml, tokens portalDialog): app icon top left, bold title, body,
// capsule buttons. No QMessageBox: it draws KDE's dialog.
namespace preview {

class CapsuleButton : public QAbstractButton {
    Q_OBJECT
public:
    CapsuleButton(const QString &text, bool primary, QWidget *parent = nullptr);
    QSize sizeHint() const override;
protected:
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
private:
    bool m_primary;
};

class Alert : public QDialog {
    Q_OBJECT
public:
    Alert(const QString &title, const QString &info, QWidget *parent);
    QString title() const { return m_title; }
    QString info() const { return m_info; }
    // shows it (window-modal for `parent`) and deletes it when it is closed
    static Alert *show(QWidget *parent, const QString &title, const QString &info);
protected:
    void paintEvent(QPaintEvent *) override;
    void showEvent(QShowEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
private:
    QString m_title, m_info;
};

} // namespace preview
