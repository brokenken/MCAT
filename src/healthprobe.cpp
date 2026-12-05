#include "engine.h"
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QHostAddress>
#include <QUrl>
#include <exception>
#ifdef Q_OS_WIN
#include "proxy.h"
#endif

void Engine::probe()
{
#ifdef Q_OS_ANDROID
    if (!syncAndroidProxy())
        return;
#endif
    if (probeBusy || (st != Online && st != Degraded))
        return;
    probeBusy = true;
    probeEndpoint(0, generation);
}
void Engine::probeEndpoint(int endpoint, int session)
{
    if (session != generation || (st != Online && st != Degraded))
        return;
#ifdef Q_OS_WIN
    if (!ownedLoopbackListener(proc, httpPort))
    {
        probeBusy = false;
        fail("MCAT HTTP listener ownership changed");
        return;
    }
#endif
    const bool ipCheck = endpoint == 1;
    const QString name = ipCheck ? QStringLiteral("api.ipify.org") : QStringLiteral("www.gstatic.com");
    const QUrl url(ipCheck ? QStringLiteral("https://api.ipify.org")
                           : QStringLiteral("https://www.gstatic.com/generate_204"));
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    request.setTransferTimeout(6000);
    healthClock.start();
    auto* reply = proxied.get(request);
    // Bound a whole endpoint request even if a peer slowly sends bytes.
    QTimer::singleShot(7000, reply,
                       [reply]
                       {
                           if (reply->isRunning())
                               reply->abort();
                       });
    connect(reply, &QIODevice::readyRead, reply,
            [reply]
            {
                if (reply->bytesAvailable() > 256)
                    reply->abort();
            });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, endpoint, session, ipCheck, name]
            {
                reply->deleteLater();
                if (session != generation || (st != Online && st != Degraded))
                    return;
                const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                const auto body = reply->readAll();
                const QString value = QString::fromUtf8(body).trimmed();
                QHostAddress address;
                const bool ok = reply->error() == QNetworkReply::NoError && body.size() <= 256 &&
                    (ipCheck ? status == 200 && address.setAddress(value) &&
                             address.protocol() == QAbstractSocket::IPv4Protocol
                             : status == 204 && body.isEmpty());
                if (!ok)
                {
                    healthSummary =
                        QString("HTTPS: %1 · HTTP %2 · ошибка %3").arg(name).arg(status).arg(int(reply->error()));
                    emit log(healthSummary);
                    if (endpoint == 0)
                    {
                        probeEndpoint(1, session);
                        return;
                    }
                    probeBusy = false;
                    healthSummary = "HTTPS: обе проверки не пройдены (gstatic / ipify)";
                    emit ip("—");
                    set(Degraded, "HTTPS-проверка не прошла · повторная проверка");
                    emit healthFailed();
                    return;
                }
                probeBusy = false;
                try
                {
#ifdef Q_OS_WIN
                    if (opt.mode == "system" && !proxyOwned)
                    {
                        // Never install a proxy that is not owned by our core.
                        if (!ownedLoopbackListener(proc, httpPort))
                        {
                            fail("MCAT HTTP listener ownership changed");
                            return;
                        }
                        enableProxy(backup, httpPort);
                        proxyOwned = true;
                    }
#endif
                    lastProbeMs = int(qMin<qint64>(healthClock.elapsed(), 60000));
                    healthSummary = QString("HTTPS: %1 · HTTP %2 · %3 мс").arg(name).arg(status).arg(lastProbeMs);
                    if (ipCheck)
                        emit ip(value);
                    set(Online, "Подключено");
                    if (!ipCheck)
                        refreshExitIp();
                }
                catch (const std::exception& error)
                {
                    fail(QString::fromUtf8(error.what()));
                }
            });
}

void Engine::refreshExitIp()
{
    if (exitIpPending)
        return;
#ifdef Q_OS_WIN
    if (!ownedLoopbackListener(proc, httpPort))
    {
        fail("MCAT HTTP listener ownership changed");
        return;
    }
#endif
    exitIpPending = true;
    const int session = generation;
    QNetworkRequest req(QUrl(QStringLiteral("https://api.ipify.org")));
    req.setTransferTimeout(6000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    auto* reply = proxied.get(req);
    QTimer::singleShot(7000, reply,
                       [reply]
                       {
                           if (reply->isRunning())
                               reply->abort();
                       });
    connect(reply, &QIODevice::readyRead, reply,
            [reply]
            {
                if (reply->bytesAvailable() > 256)
                    reply->abort();
            });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, session]
            {
                reply->deleteLater();
                if (session != generation)
                    return;
                exitIpPending = false;
                if (st != Online)
                    return;
                QHostAddress addr;
                const auto value = QString::fromUtf8(reply->readAll()).trimmed();
                if (reply->error() == QNetworkReply::NoError &&
                    reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200 &&
                    addr.setAddress(value) && addr.protocol() == QAbstractSocket::IPv4Protocol)
                    emit ip(value);
                // A failed ancillary IP lookup must not invalidate a successful health check.
            });
}
