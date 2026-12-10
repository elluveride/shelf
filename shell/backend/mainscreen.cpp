#include "mainscreen.h"

#include <QGuiApplication>
#include <QScreen>

#include <KScreen/Config>
#include <KScreen/ConfigMonitor>
#include <KScreen/GetConfigOperation>
#include <KScreen/Output>

MainScreen::MainScreen(QObject *parent)
    : QObject(parent)
{
    connect(qGuiApp, &QGuiApplication::screenAdded, this, &MainScreen::recompute);
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, &MainScreen::recompute);
    recompute();

    auto *op = new KScreen::GetConfigOperation(KScreen::GetConfigOperation::NoEDID, this);
    connect(op, &KScreen::ConfigOperation::finished, this, [this](KScreen::ConfigOperation *op) {
        if (op->hasError())
            return;   // no kscreen backend (e.g. a bare compositor): keep the first screen
        m_config = qobject_cast<KScreen::GetConfigOperation *>(op)->config();
        KScreen::ConfigMonitor::instance()->addConfig(m_config);
        connect(m_config.data(), &KScreen::Config::prioritiesChanged, this, &MainScreen::recompute);
        connect(m_config.data(), &KScreen::Config::outputAdded, this, &MainScreen::recompute);
        connect(m_config.data(), &KScreen::Config::outputRemoved, this, &MainScreen::recompute);
        recompute();
    });
}

void MainScreen::recompute()
{
    const auto screens = QGuiApplication::screens();
    QString wanted;
    if (m_config) {
        const KScreen::OutputPtr primary = m_config->primaryOutput();
        if (primary && primary->isEnabled())
            wanted = primary->name();
    }
    QString name;
    for (QScreen *s : screens)
        if (s->name() == wanted)
            name = wanted;
    if (name.isEmpty() && !screens.isEmpty())
        name = screens.first()->name();
    if (name != m_name) {
        m_name = name;
        Q_EMIT nameChanged();
    }
}
