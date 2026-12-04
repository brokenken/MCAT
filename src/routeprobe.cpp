#include "routeprobe.h"
#include "config.h"
#include <QJsonDocument>
#include <utility>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#else
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QHostAddress>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QProcess>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryFile>
#include <QTimer>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#endif

static const auto probeUrl = QStringLiteral("https://www.gstatic.com/generate_204");

RouteProbe::RouteProbe(QString exe, QStringList links) : executable(std::move(exe)), profiles(std::move(links)) {}

#ifndef Q_OS_ANDROID
static QString measure(const QString& exe, const QString& link)
{
    auto* thread = QThread::currentThread();
    if (!QFileInfo(exe).isFile())
        return QStringLiteral("Нет Xray");
    // Ask the OS for a free loopback port. A bind race is treated as an error,
    // never fall back to a normal/direct network request.
    QTcpServer reservation;
    if (!reservation.listen(QHostAddress::LocalHost, 0))
        return QStringLiteral("Нет свободного порта");
    const auto port = reservation.serverPort();
    QTemporaryFile config(dataPath() + "/probe-XXXXXX.json");
    const auto contents = QJsonDocument(makeProbeConfig(link, port)).toJson(QJsonDocument::Compact);
    if (!config.open() || config.write(contents) != contents.size() || !config.flush())
        return QStringLiteral("Ошибка конфигурации");
    config.close();
    QProcess core;
    core.setProgram(QFileInfo(exe).absoluteFilePath());
    core.setWorkingDirectory(QFileInfo(exe).absolutePath());
    core.setArguments({"run", "-c", config.fileName()});
    core.setStandardOutputFile(QProcess::nullDevice());
    core.setStandardErrorFile(QProcess::nullDevice());
#ifdef Q_OS_WIN
    core.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* a) { a->flags |= CREATE_NO_WINDOW; });
#endif
    reservation.close();
    core.start();
    if (!core.waitForStarted(2000))
        return QStringLiteral("Ошибка запуска Xray");
    const auto stop = [&core]
    {
        if (core.state() != QProcess::NotRunning)
        {
            core.kill();
            core.waitForFinished(2000);
        }
    };
    QElapsedTimer startup;
    startup.start();
    bool ready = false;
    while (startup.elapsed() < 3000 && !thread->isInterruptionRequested())
    {
        if (core.waitForFinished(50))
            break;
        QTcpSocket socket;
        socket.setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
        socket.connectToHost(QHostAddress::LocalHost, port);
        if (socket.waitForConnected(100))
        {
            ready = true;
            break;
        }
    }
    if (!ready || thread->isInterruptionRequested())
    {
        stop();
        return thread->isInterruptionRequested() ? QStringLiteral("Отменено") : QStringLiteral("Ошибка запуска Xray");
    }
    QNetworkAccessManager manager;
    manager.setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", port));
    QNetworkRequest request{QUrl(probeUrl)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(10000);
    QElapsedTimer clock;
    clock.start();
    auto* reply = manager.get(request);
    QEventLoop loop;
    QTimer timeout, cancel;
    timeout.setSingleShot(true);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(&cancel, &QTimer::timeout, &loop,
                     [&]
                     {
                         if (thread->isInterruptionRequested())
                             loop.quit();
                     });
    timeout.start(12000);
    cancel.start(100);
    if (!reply->isFinished() && !thread->isInterruptionRequested())
        loop.exec();
    const bool success = reply->isFinished() && reply->error() == QNetworkReply::NoError &&
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 204 && core.state() == QProcess::Running;
    const auto delay = clock.elapsed();
    if (reply->isRunning())
        reply->abort();
    stop();
    if (thread->isInterruptionRequested())
        return QStringLiteral("Отменено");
    return success ? QString("%1 мс").arg(delay) : QStringLiteral("Недоступен");
}
#else
static QString measure(const QString&, const QString& link)
{
    const auto config =
        QJniObject::fromString(QString::fromUtf8(QJsonDocument(makeProbeConfig(link)).toJson(QJsonDocument::Compact)));
    const auto url = QJniObject::fromString(probeUrl);
    const auto delay = QJniObject::callStaticMethod<jlong>("org/mcat/vpn/McatActivity", "measureRouteDelay",
                                                           "(Ljava/lang/String;Ljava/lang/String;)J",
                                                           config.object<jstring>(), url.object<jstring>());
    return delay > 0 ? QString("%1 мс").arg(qint64(delay)) : QStringLiteral("Недоступен");
}
#endif

void RouteProbe::run()
{
    for (const auto& link : profiles)
    {
        if (isInterruptionRequested())
            break;
        QString status;
        try
        {
            status = measure(executable, link);
        }
        catch (...)
        {
            status = QStringLiteral("Ошибка конфигурации");
        }
        if (isInterruptionRequested())
            break;
        emit result(hashLink(link), status);
    }
}
