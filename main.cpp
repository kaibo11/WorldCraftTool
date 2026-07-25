#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>

#include "autokeycontroller.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName("worldcraftautoclick");
    QCoreApplication::setApplicationName("worldcraftautoclick");

    QQmlApplicationEngine engine;
    AutoKeyController autoKeyController;

    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);
    engine.rootContext()->setContextProperty("autoKeyController", &autoKeyController);
    engine.loadFromModule("worldcraftautoclick", "Main");

    return app.exec();
}
