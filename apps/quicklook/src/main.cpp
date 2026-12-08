// shelf-quicklook: Shelf's Quick Look (IDEA.md 6.3). A D-Bus service (org.shelf.QuickLook1, see README.md) that
// shows a floating preview panel; `shelf-quicklook FILE...` previews files from the command line (testing).
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QPainterPath>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickImageProvider>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QThreadPool>

#include <KWindowEffects>

#ifdef SHELF_QL_HAVE_KIO
#include <KFileItem>
#include <KIO/PreviewJob>
#endif

#include "providers.h"
#include "quicklook.h"
#include "windowshadow.h"

using namespace Qt::StringLiterals;

namespace
{

// image://qlicon/<icon-name>: the file type's theme icon, big (the generic preview).
class FileIconProvider : public QQuickImageProvider
{
public:
    FileIconProvider()
        : QQuickImageProvider(QQuickImageProvider::Image)
    {
    }
    QImage requestImage(const QString &id, QSize *size, const QSize &requested) override
    {
        const QSize out = requested.isValid() && !requested.isEmpty() ? requested : QSize(256, 256);
        QIcon icon = QIcon::fromTheme(id);
        if (icon.isNull())
            icon = QIcon::fromTheme(u"unknown"_s, QIcon::fromTheme(u"text-x-generic"_s));
        QImage img = icon.pixmap(out).toImage();
        if (!img.isNull() && img.size() != out)
            img = img.scaled(out, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        if (size)
            *size = img.size();
        return img;
    }
};

#ifdef SHELF_QL_HAVE_KIO
// image://qlthumb/<url>: a KIO thumbnail (first PDF page, video frame, ...) when no in-process viewer exists.
class ThumbResponse : public QQuickImageResponse
{
public:
    ThumbResponse(const QUrl &url, const QSize &size)
    {
        // KIO jobs live on the GUI thread
        QMetaObject::invokeMethod(qApp, [this, url, size] {
            auto *job = KIO::filePreview(KFileItemList{KFileItem(url)}, size.isValid() ? size : QSize(1024, 1024));
            job->setScaleType(KIO::PreviewJob::Scaled);
            QObject::connect(job, &KIO::PreviewJob::gotPreview, job, [this](const KFileItem &, const QPixmap &pm) {
                m_image = pm.toImage();
            });
            QObject::connect(job, &KJob::result, job, [this] { Q_EMIT finished(); });
            job->start();
        });
    }
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }
private:
    QImage m_image;
};

class ThumbProvider : public QQuickAsyncImageProvider
{
public:
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requested) override
    {
        return new ThumbResponse(QUrl(QUrl::fromPercentEncoding(id.toUtf8())), requested);
    }
};
#endif

// Glass panel: blur behind the window's rounded shape (the shelf-glass effect honours the surface blur region).
void updateBlur(QWindow *w, qreal radius)
{
    if (!w->isVisible())
        return;
    QPainterPath path;
    path.addRoundedRect(QRectF(QPointF(0, 0), QSizeF(w->size())), radius, radius);
    KWindowEffects::enableBlurBehind(w, true, QRegion(path.toFillPolygon().toPolygon()));
}

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(u"shelf-quicklook"_s);
    QGuiApplication::setApplicationDisplayName(u"Quick Look"_s);
    QGuiApplication::setOrganizationDomain(u"shelf.org"_s);
    QGuiApplication::setDesktopFileName(u"org.shelf.quicklook"_s);
    QGuiApplication::setQuitOnLastWindowClosed(false);
    QQuickStyle::setStyle(u"Basic"_s);
    if (QIcon::themeName().isEmpty() || QIcon::themeName() == u"hicolor")
        QIcon::setThemeName(u"breeze"_s);

    QCommandLineParser p;
    p.setApplicationDescription(u"Shelf Quick Look: preview files (D-Bus service org.shelf.QuickLook1)"_s);
    p.addHelpOption();
    p.addPositionalArgument(u"files"_s, u"Files or URLs to preview; arrow keys move through them"_s, u"[file...]"_s);
    QCommandLineOption index(u"index"_s, u"Start at this item (0-based)"_s, u"n"_s, u"0"_s);
    QCommandLineOption service(u"service"_s, u"Run as the D-Bus service and stay alive when the panel closes (D-Bus activation)"_s);
    QCommandLineOption dark(u"dark"_s, u"Force Dark Mode (testing)"_s);
    QCommandLineOption light(u"light"_s, u"Force Light Mode (testing)"_s);
    p.addOptions({index, service, dark, light});
    p.process(app);

    QStringList files;
    for (const auto &f : p.positionalArguments())
        files << QuickLookInfo::toUrl(f).toString();   // resolve relative paths here, not in the service's cwd
    const int startIndex = p.value(index).toInt();

    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && !bus.registerService(u"org.shelf.QuickLook1"_s)) {
        // already running: hand the files over
        if (!files.isEmpty()) {
            auto msg = QDBusMessage::createMethodCall(u"org.shelf.QuickLook1"_s, u"/QuickLook"_s, u"org.shelf.QuickLook1"_s, u"Show"_s);
            msg << files << startIndex;
            bus.call(msg, QDBus::Block, 3000);
        }
        return 0;
    }

    auto *ql = new QuickLook(&app);
    new QuickLookAdaptor(ql);
    if (bus.isConnected())
        bus.registerObject(u"/QuickLook"_s, ql);

    QQmlApplicationEngine engine;
    ShelfKit::registerImageProviders(&engine);
    engine.addImageProvider(u"qlicon"_s, new FileIconProvider);
#ifdef SHELF_QL_HAVE_KIO
    engine.addImageProvider(u"qlthumb"_s, new ThumbProvider);
#endif
    engine.rootContext()->setContextProperty(u"quickLook"_s, ql);
    engine.rootContext()->setContextProperty(u"forcedMode"_s, p.isSet(dark) ? u"dark"_s : p.isSet(light) ? u"light"_s : QString());
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule(u"ShelfQuickLook"_s, u"Main"_s);
    if (engine.rootObjects().isEmpty())
        return 1;
    if (auto *w = qobject_cast<QWindow *>(engine.rootObjects().constFirst())) {
        const qreal radius = engine.rootObjects().constFirst()->property("panelRadius").toReal();
        new shelfapp::WindowShadow(w, float(radius));
        auto blur = [w, radius] { updateBlur(w, radius); };
        QObject::connect(w, &QWindow::visibleChanged, w, blur);
        QObject::connect(w, &QWindow::widthChanged, w, blur);
        QObject::connect(w, &QWindow::heightChanged, w, blur);
    }

    // Launched with files (CLI): quit when the panel closes. As a service: stay (Finder calls Show again).
    const bool quitOnHide = !files.isEmpty() && !p.isSet(service);
    QObject::connect(ql, &QuickLook::visibleChanged, &app, [ql, quitOnHide] {
        if (!ql->isVisible() && quitOnHide)
            QCoreApplication::quit();
    });
    if (!files.isEmpty())
        ql->show(files, startIndex);
    else if (!p.isSet(service) && !bus.isConnected())
        return 0;
    return app.exec();
}
