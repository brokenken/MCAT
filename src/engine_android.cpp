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
    else if (state == "stopping")
        set(Stopping, "Отключение…");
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
        manager->clearConnectionCache();
    }
    probeBusy = metricsBusy = diagnosticBusy = exitIpPending = false;
    lastProbeMs = -1;
}
void Engine::finish()
{
    ++generation;
    resetRequests();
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
    if (js == "running" && (st == Starting || st == Idle))
    {
        set(Degraded, "Проверка маршрута…");
        probe();
    }
    if (st == Starting && js == "starting" && deadline.isValid() && deadline.elapsed() > 120000)
    {
        stop();
        emit log("VPN startup timed out");
    }
    if (st != Online && st != Degraded)
        return;
    if (ticks % 10 == 0)
        probe();
    if (ticks % 2 || metricsBusy)
        return;
    metricsBusy = true;
    int g = generation;
    QNetworkRequest req(QUrl("http://127.0.0.1:11090/debug/vars"));
    req.setTransferTimeout(2500);
    auto r = local.get(req);
    connect(r, &QNetworkReply::finished, this,
            [this, r, g]
            {
                if (g == generation)
                {
                    metricsBusy = false;
                    if (r->error() == QNetworkReply::NoError)
                    {
                        auto d = QJsonDocument::fromJson(r->readAll());
                        if (d.isObject())
                            emit metrics(d.object());
                    }
                }
                r->deleteLater();
            });
}
void Engine::probe()
{
    if (probeBusy || (st != Online && st != Degraded))
        return;
    probeBusy = true;
    int g = generation;
    QNetworkRequest req(QUrl("https://api.ipify.org"));
    req.setTransferTimeout(10000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    healthClock.start();
    auto r = proxied.get(req);
    connect(r, &QNetworkReply::finished, this,
            [this, r, g]
            {
                if (g == generation && (st == Online || st == Degraded))
                {
                    probeBusy = false;
                    auto s = QString::fromUtf8(r->readAll()).trimmed();
                    QHostAddress a;
                    if (r->error() == QNetworkReply::NoError &&
                        r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200 && a.setAddress(s))
                    {
                        try
                        {
                            lastProbeMs = int(qMin<qint64>(healthClock.elapsed(), 60000));
                            emit ip(s);
                            set(Online, "Подключено");
                        }
                        catch (const std::exception& e)
                        {
                            fail(QString::fromUtf8(e.what()));
                        }
                    }
                    else
                    {
                        emit ip("—");
                        set(Degraded, "Маршрут недоступен · повторная проверка");
                        emit log(r->errorString());
                    }
                }
                r->deleteLater();
            });
}
void Engine::diagnostics()
{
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
