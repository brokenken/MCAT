#include "engine.h"
#include <QJniObject>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonArray>
#include <QHostAddress>
#include <QSharedPointer>
#include <stdexcept>

static constexpr auto activity = "org/mcat/vpn/McatActivity";
static constexpr auto vpnService = "org/mcat/vpn/McatVpnService";
static QString javaState()
{
    return QJniObject::callStaticObjectMethod(activity, "vpnState", "()Ljava/lang/String;").toString();
}
Engine::Engine(QObject* p) : QObject(p)
{
    proxied.setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", 10809));
    local.setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
    connect(&timer, &QTimer::timeout, this, &Engine::tick);
    timer.start(1000);
    const auto state = javaState();
    if (state == "running")
        set(Degraded, "VPN запущен · проверка маршрута");
    else if (state == "starting" || state == "reconnecting")
    {
        deadline.start();
        set(Starting, "Запуск Android VPN…");
    }
    else if (state == "blocked")
        set(Degraded, "VPN заблокирован · отключите и подключите заново");
    else if (state == "stopping")
        set(Stopping, "Отключение…");
}
bool Engine::syncAndroidProxy()
{
    const auto secret =
        QJniObject::callStaticObjectMethod(vpnService, "sessionProxySecret", "()Ljava/lang/String;").toString();
    if (secret.size() != 64)
        return false;
    if (secret != androidProxySecret)
    {
        ++generation;
        resetRequests();
        androidProxySecret = secret;
        proxied.setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", 10809, "mcat", secret));
        if (st == Online)
        {
            emit ip("—");
            set(Degraded, "Проверка нового соединения…");
        }
    }
    return true;
}
Engine::~Engine() = default; // VPN service owns its lifecycle; closing the UI does not stop it.
void Engine::set(State s, const QString& t)
{
    if (s != Online)
        lastProbeMs = -1;
    st = s;
    emit status(t);
    emit changed();
}
void Engine::start(const QString&, const QStringList& profiles, const Options& options)
{
    if (busy())
        return;
    try
    {
        opt = options;
        opt.android = true;
        opt.mode = "tun";
        links = profiles;
        const auto config = QJsonDocument(makeConfig(links, opt)).toJson(QJsonDocument::Compact);
        const auto appList =
            QJsonDocument(QJsonArray::fromStringList(splitApplications(opt))).toJson(QJsonDocument::Compact);
        const auto javaConfig = QJniObject::fromString(QString::fromUtf8(config));
        const auto javaApps = QJniObject::fromString(QString::fromUtf8(appList));
        ++generation;
        resetRequests();
        emit ip("—");
        set(Starting, "Разрешение Android VPN / запуск…");
        deadline.start();
        QJniObject::callStaticMethod<void>(activity, "requestStart", "(Ljava/lang/String;ILjava/lang/String;Z)V",
                                           javaConfig.object<jstring>(), jint(opt.splitMode),
                                           javaApps.object<jstring>(), jboolean(opt.autoReconnect));
    }
    catch (const std::exception& error)
    {
        fail(QString::fromUtf8(error.what()));
    }
}
void Engine::stop()
{
    if (st == Idle || st == Stopping)
        return;
    ++generation;
    set(Stopping, "Отключение…");
    resetRequests();
    QJniObject::callStaticMethod<void>(activity, "requestStop", "()V");
}
void Engine::resetRequests()
{
    // Increment generation before calling this so aborted callbacks cannot
    // update state or start another request for the previous session.
    for (auto* manager : {&proxied, &local})
    {
        const auto replies = manager->findChildren<QNetworkReply*>();
        for (auto* reply : replies)
            if (reply->isRunning())
                reply->abort();
        manager->clearAccessCache();
    }
    probeBusy = metricsBusy = diagnosticBusy = exitIpPending = false;
    lastProbeMs = -1;
    androidHealthSnapshot.clear();
    healthSummary = "HTTPS: проверка ещё не выполнялась";
}
void Engine::finish()
{
    ++generation;
    resetRequests();
    androidProxySecret.clear();
    proxied.setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", 10809));
    emit ip("—");
    set(Idle, "Отключено");
}
void Engine::fail(const QString& m)
{
    emit log(m);
    finish();
    set(Idle, m);
}
void Engine::restore() {}
void Engine::drain() {}
void Engine::tick()
{
    ++ticks;
    auto js = javaState();
    if (js.startsWith("error:"))
    {
        if (st != Idle)
            fail(js);
        return;
    }
    if (js == "idle")
    {
        if (st != Idle)
            finish();
        return;
    }
    if (js == "blocked")
    {
        if (healthSummary != "VPN заблокирован")
        {
            ++generation;
            resetRequests();
            androidProxySecret.clear();
            healthSummary = "VPN заблокирован";
            emit ip("—");
            set(Degraded, "VPN заблокирован · отключите и подключите заново");
        }
        return;
    }
    if (js == "stopping")
    {
        if (st != Stopping)
        {
            ++generation;
            resetRequests();
            emit ip("—");
            set(Stopping, "Отключение…");
        }
        return;
    }
    if ((js == "starting" || js == "reconnecting") && st != Starting && st != Stopping)
    {
        ++generation;
        resetRequests();
        deadline.start();
        emit ip("—");
        set(Starting, "Android VPN · переподключение…");
    }
    if (js == "running" && !syncAndroidProxy())
    {
        if (st == Online)
        {
            ++generation;
            resetRequests();
            androidProxySecret.clear();
            emit ip("—");
            set(Degraded, "Ожидание защищённого прокси…");
        }
        return;
    }
    if (js == "running" && (st == Starting || st == Idle))
    {
        set(Degraded, "Проверка маршрута…");
    }
    if (st == Starting && js == "starting" && deadline.isValid() && deadline.elapsed() > 120000)
    {
        stop();
        emit log("VPN startup timed out");
    }
    if (st != Online && st != Degraded)
        return;
    if (js == "running")
        syncAndroidHealth();
    // No unauthenticated metrics HTTP listener on Android. Per-route counters
    // are intentionally unavailable until a private native stats API is wired.
}
void Engine::probe()
{
    if (st == Stopping || javaState() != "running" || !syncAndroidProxy())
        return;
    QJniObject::callStaticMethod<void>(vpnService, "requestHealthCheck", "()V");
}
void Engine::syncAndroidHealth()
{
    const auto snapshot =
        QJniObject::callStaticObjectMethod(vpnService, "healthSnapshot", "()Ljava/lang/String;").toString();
    if (snapshot.isEmpty() || snapshot == androidHealthSnapshot)
        return;
    const auto doc = QJsonDocument::fromJson(snapshot.toUtf8());
    if (!doc.isObject())
        return;
    const auto result = doc.object();
    if (!result.value("ok").isBool())
        return;
    androidHealthSnapshot = snapshot;
    healthSummary = "HTTPS: " + result.value("detail").toString();
    if (!result.value("ok").toBool())
    {
        emit log(healthSummary);
        emit ip("—");
        set(Degraded, "HTTPS-проверка не прошла · повторная проверка");
        return;
    }
    lastProbeMs = qBound(0, result.value("latencyMs").toInt(), 60000);
    healthSummary += QString(" · %1 мс").arg(lastProbeMs);
    const auto value = result.value("ip").toString();
    QHostAddress address;
    emit ip(address.setAddress(value) && address.protocol() == QAbstractSocket::IPv4Protocol ? value
                                                                                             : QStringLiteral("—"));
    set(Online, "Подключено");
}
void Engine::diagnostics()
{
    if (!syncAndroidProxy())
        return;
    if (diagnosticBusy || (st != Online && st != Degraded))
        return;
    diagnosticBusy = true;
    int g = generation;
    QNetworkRequest req(QUrl("https://speed.cloudflare.com/__down?bytes=1000000"));
    req.setTransferTimeout(30000);
    auto r = proxied.get(req);
    auto t = QSharedPointer<QElapsedTimer>::create();
    t->start();
    connect(r, &QNetworkReply::finished, this,
            [this, r, g, t]
            {
                if (g != generation || (st != Online && st != Degraded))
                {
                    if (g == generation)
                        diagnosticBusy = false;
                    r->deleteLater();
                    return;
                }
                auto n = r->readAll().size();
                if (r->error() != QNetworkReply::NoError || n != 1000000)
                {
                    diagnosticBusy = false;
                    emit diagnostic("Download failed: " + r->errorString());
                    r->deleteLater();
                    return;
                }
                QString down = QString("Download: %1 bytes / %2 ms").arg(n).arg(t->elapsed());
                r->deleteLater();
                QNetworkRequest u(QUrl("https://speed.cloudflare.com/__up"));
                u.setTransferTimeout(30000);
                u.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
                auto up = proxied.post(u, QByteArray(1024 * 1024, '\0'));
                t->restart();
                connect(up, &QNetworkReply::finished, this,
                        [this, up, g, t, down]
                        {
                            if (g == generation)
                            {
                                diagnosticBusy = false;
                                emit diagnostic(
                                    down + "\n" +
                                    (up->error() == QNetworkReply::NoError
                                         ? QString("Upload: HTTP %1 / %2 ms")
                                               .arg(up->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt())
                                               .arg(t->elapsed())
                                         : up->errorString()));
                            }
                            up->deleteLater();
                        });
            });
}
