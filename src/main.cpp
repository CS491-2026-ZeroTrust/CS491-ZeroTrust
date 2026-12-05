#include <QGuiApplication>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QUrl>
#include <iostream>

class Controller : public QObject
{
    Q_OBJECT

public:
    explicit Controller(QObject *parent = nullptr)
        : QObject(parent)
    {}

    Q_INVOKABLE void foo(){
        std::cout << "Foo called." << std::endl;
    }
};

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    Controller cnt;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("_controller"), &cnt);
    

    const QUrl url(QStringLiteral("qrc:/qt/qml/ZeroTrust/qml/main.qml"));
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);
    engine.load(url);

    return app.exec();
}

#include "main.moc"
