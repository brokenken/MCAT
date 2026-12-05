#include "updater.h"
#include "controller.h"
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QLockFile>
#include <QTemporaryDir>
#include <QTimer>
#include <QDebug>
#include <memory>
#ifdef Q_OS_WIN
#include <QApplication>
#include <QIcon>
#else
#include <QGuiApplication>
#endif

int main(int argc, char** argv)
{
#ifdef Q_OS_WIN
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon(QStringLiteral(":/mcat/app.png")));
#else
    QGuiApplication app(argc, argv);
#endif
    const bool smoke = app.arguments().contains("--qml-smoke-test");
    std::unique_ptr<QTemporaryDir> testDir;
    if (smoke)
    {
        testDir = std::make_unique<QTemporaryDir>();
        if (!testDir->isValid())
            return 3;
        qputenv("LOCALAPPDATA", testDir->path().toUtf8());
    }
    app.setApplicationVersion(MCAT_VERSION);
    app.setOrganizationName("MCAT");
    app.setApplicationName(smoke ? "MCAT-QmlSmoke" : "MCAT");
    QQuickStyle::setStyle("Material");
    QLockFile lock(dataPath() + "/mcat-v4.lock");
    // During UAC handoff the previous instance still owns the lock until it exits.
    const int lockWaitMs = app.arguments().contains("--elevated-restart") ? 10000 : 0;
    if (!lock.tryLock(lockWaitMs))
        return 2;
    Controller controller;
    Updater updater;
    bool qmlWarnings = false;
    QQmlApplicationEngine e;
    e.rootContext()->setContextProperty("updater", &updater);
    e.rootContext()->setContextProperty("mcat", &controller);
    e.rootContext()->setContextProperty("releaseRepository", QStringLiteral(MCAT_REPO));
    e.rootContext()->setContextProperty("qmlSmokeTest", smoke);
    e.rootContext()->setContextProperty("qmlSmokeMobile", smoke && app.arguments().contains("--qml-smoke-mobile"));
    if (smoke)
        QObject::connect(&e, &QQmlEngine::warnings, &app,
                         [&qmlWarnings](const QList<QQmlError>& errors)
                         {
                             for (const auto& error : errors)
                             {
                                 qWarning().noquote() << error.toString();
                                 qmlWarnings = true;
                             }
                         });
    e.loadFromModule("Mcat", "Main");
    if (e.rootObjects().isEmpty())
        return 1;
    if (smoke)
    {
        auto* root = e.rootObjects().constFirst();
        for (int i = 0; i < 6; ++i)
            QTimer::singleShot(150 + i * 200, &app, [root, i] { root->setProperty("tab", i); });
        QTimer::singleShot(1800, &app, [&app, &qmlWarnings] { app.exit(qmlWarnings ? 4 : 0); });
    }
    return app.exec();
}
