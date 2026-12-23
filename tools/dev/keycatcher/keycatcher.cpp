// shelf-keycatcher: a stand-in app window that writes down what reaches it, for checking the menu bar's fallback menus
// (Menus.js) without a real browser. Dev/test tool; not installed.
//   shelf-keycatcher --app-id zen [--title T] [app.asar]      (an .asar argument makes MenuKind call it Electron)
// One line per event on stdout: "key Ctrl+Shift+T", "state fullscreen|maximized|minimized|normal", "close" (ignored,
// the window stays), "focus in|out".
#include <QGuiApplication>
#include <QKeyEvent>
#include <QKeySequence>
#include <QPainter>
#include <QRasterWindow>

#include <cstdio>

class Catcher : public QRasterWindow
{
    static void say(const QString &s) { std::printf("%s\n", qPrintable(s)); std::fflush(stdout); }
    QString m_last, m_state = QStringLiteral("normal");

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(QRect(QPoint(), size()), QColor(0xe8, 0xe8, 0xe8));
        p.drawText(QRect(QPoint(), size()), Qt::AlignCenter, title() + QLatin1Char('\n') + m_last);
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        switch (e->key()) {
        case Qt::Key_Control: case Qt::Key_Shift: case Qt::Key_Alt: case Qt::Key_Meta: return;
        }
        m_last = QKeySequence(e->keyCombination()).toString(QKeySequence::PortableText);
        say(QStringLiteral("key ") + m_last);
        update();
    }
    bool event(QEvent *e) override
    {
        if (e->type() == QEvent::Close) {
            say(QStringLiteral("close"));
            e->ignore();
            return true;
        }
        if (e->type() == QEvent::FocusIn || e->type() == QEvent::FocusOut)
            say(e->type() == QEvent::FocusIn ? QStringLiteral("focus in") : QStringLiteral("focus out"));
        if (e->type() == QEvent::WindowStateChange) {   // also sent when only the activation changed
            const QString now = windowStates() & Qt::WindowMinimized  ? QStringLiteral("minimized")
                              : windowStates() & Qt::WindowFullScreen ? QStringLiteral("fullscreen")
                              : windowStates() & Qt::WindowMaximized  ? QStringLiteral("maximized")
                                                                      : QStringLiteral("normal");
            if (now != m_state)
                say(QStringLiteral("state ") + now);
            m_state = now;
        }
        return QRasterWindow::event(e);
    }
};

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    const QStringList a = app.arguments();
    const auto opt = [&a](const char *name, const QString &def) {
        const qsizetype i = a.indexOf(QLatin1String(name));
        return i > 0 && i + 1 < a.size() ? a[i + 1] : def;
    };
    QGuiApplication::setDesktopFileName(opt("--app-id", QStringLiteral("keycatcher")));
    Catcher w;
    w.setTitle(opt("--title", QGuiApplication::desktopFileName()));
    w.resize(700, 420);
    w.show();
    return app.exec();
}
