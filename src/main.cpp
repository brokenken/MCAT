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
#include <QSettings>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#ifdef Q_OS_WIN
#include <QApplication>
#include <QIcon>
#else
#include <QGuiApplication>
#endif

namespace
{
    std::atomic<const char*> smokePhase{"before QApplication"};
    void smokeLog(const char* phase)
    {
        smokePhase.store(phase);
        std::fprintf(stderr, "MCAT QML smoke: %s\n", phase);
        std::fflush(stderr);
    }
    void smokeMessages(QtMsgType type, const QMessageLogContext&, const QString& message)
    {
        const auto bytes = message.toUtf8();
        std::fprintf(stderr, "Qt[%d] %s\n", int(type), bytes.constData());
        std::fflush(stderr);
    }
} // namespace
int main(int argc, char** argv)
{
    bool earlySmoke = false;
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--qml-smoke-test") == 0)
            earlySmoke = true;
    if (earlySmoke)
    {
#ifdef Q_OS_WIN
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
#endif
        // Native Windows QPA is guaranteed by deployment; software scene graph
        // rendering does not require the optional offscreen platform plugin.
        if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        {
#ifdef Q_OS_WIN
            qputenv("QT_QPA_PLATFORM", "windows");
#else
            qputenv("QT_QPA_PLATFORM", "offscreen");
#endif
        }
        qputenv("QT_QUICK_BACKEND", "software");
        qputenv("QSG_RENDER_LOOP", "basic");
        qputenv("QT_FORCE_STDERR_LOGGING", "1");
        qputenv("QML_DISABLE_DISK_CACHE", "1");
        qInstallMessageHandler(smokeMessages);
        smokeLog("before QApplication");
        // Independent of Qt's event loop: a hung loader or destructor still
        // fails the test and reports its last phase before CTest's 25s limit.
        std::thread(
            []
            {
                std::this_thread::sleep_for(std::chrono::seconds(20));
                std::fprintf(stderr, "MCAT QML smoke HANG: %s\n", smokePhase.load());
                std::fflush(stderr);
                std::_Exit(5);
            })
            .detach();
    }
#ifdef Q_OS_WIN
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon(QStringLiteral(":/mcat/app.png")));
#else
    QGuiApplication app(argc, argv);
#endif
    const bool smoke = earlySmoke;
    if (smoke)
    {
        smokeLog("QApplication ready");
        qInfo().noquote() << "MCAT QML smoke platform:" << QGuiApplication::platformName();
        QQuickWindow::setSceneGraphBackend(QStringLiteral("software"));
    }
    std::unique_ptr<QTemporaryDir> testDir;
    if (smoke)
    {
        testDir = std::make_unique<QTemporaryDir>();
        if (!testDir->isValid())
            return 3;
        qputenv("LOCALAPPDATA", testDir->path().toUtf8());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, testDir->path());
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, testDir->path());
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
    if (smoke)
        smokeLog("construct Controller/Updater");
    Controller controller;
    Updater updater;
    if (smoke)
        smokeLog("construct QML engine");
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
    if (smoke)
        smokeLog("load Mcat.Main");
    e.loadFromModule("Mcat", "Main");
    if (smoke)
        smokeLog("Mcat.Main loaded");
    if (e.rootObjects().isEmpty())
        return 1;
    if (smoke)
    {
        auto* root = e.rootObjects().constFirst();
        auto visited = std::make_shared<int>(0);
        for (int i = 0; i < 6; ++i)
        {
            QTimer::singleShot(150 + i * 250, &app,
                               [root, i, &qmlWarnings]
                               {
                                   std::fprintf(stderr, "MCAT QML smoke: navigate %d\n", i);
                                   std::fflush(stderr);
                                   if (!root->setProperty("tab", i))
                                       qmlWarnings = true;
                               });
            QTimer::singleShot(300 + i * 250, &app,
                               [root, i, visited, &qmlWarnings]
                               {
                                   if (root->property("tab").toInt() != i)
                                       qmlWarnings = true;
                                   else
                                       *visited |= (1 << i);
                               });
        }
        QTimer::singleShot(2000, &app,
                           [&app, &qmlWarnings, visited]
                           {
                               smokeLog("navigation complete; exit event loop");
                               app.exit(qmlWarnings || *visited != 63 ? 4 : 0);
                           });
    }
    const int result = app.exec();
    if (smoke)
        smokeLog("event loop exited; destroying objects");
    return result;
}
