#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QStandardPaths>
#include <QSysInfo>
#include <QUrl>

#include "Backend.hpp"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("ZeroTrust"));

    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption nameOption(QStringLiteral("name"),
        QStringLiteral("Name shown to other devices (default: host name)."), QStringLiteral("name"),
        QSysInfo::machineHostName());
    const QCommandLineOption dataDirOption(QStringLiteral("data-dir"),
        QStringLiteral("Where the identity and trusted peers are stored."), QStringLiteral("dir"),
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    parser.addOptions({nameOption, dataDirOption});
    parser.process(app);

    // Declared before the engine so that it outlives the QML that uses it
    Backend backend({parser.value(dataDirOption), parser.value(nameOption)});

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);

    const QUrl url(QStringLiteral("qrc:/qt/qml/ZeroTrust/main.qml"));
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);
    engine.load(url);

    return app.exec();
}
