#include "updater.h"
#include "controller.h"
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QLockFile>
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
    app.setApplicationVersion(MCAT_VERSION);
    app.setOrganizationName("MCAT");
    app.setApplicationName("MCAT");
    QQuickStyle::setStyle("Material");
    QLockFile lock(dataPath() + "/mcat-v4.lock");
    // During UAC handoff the previous instance still owns the lock until it exits.
    const int lockWaitMs = app.arguments().contains("--elevated-restart") ? 10000 : 0;
    if (!lock.tryLock(lockWaitMs))
        return 2;
    Controller controller;
    Updater updater;
    QQmlApplicationEngine e;
    e.rootContext()->setContextProperty("updater", &updater);
    e.rootContext()->setContextProperty("mcat", &controller);
    e.rootContext()->setContextProperty("releaseRepository", QStringLiteral(MCAT_REPO));
    e.loadFromModule("Mcat", "Main");
    if (e.rootObjects().isEmpty())
        return 1;
    return app.exec();
}
