#include "controller.h"
#include "recoverypolicy.h"
#include "profilevault.h"
#include <QFile>
#include <QNetworkInformation>
#include <QRegularExpression>
#include "routeprobe.h"
#include "secretstore.h"
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QClipboard>
#include <QTcpSocket>
#include <QNetworkProxy>
#include <QSharedPointer>
#include <QFileInfo>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QCryptographicHash>
#endif
#include <QVariantMap>
#include <stdexcept>
#ifdef Q_OS_WIN
#include "proxy.h"
#endif

static QString speed(double b)
{
    return b >= 1e6 ? QString::number(b / 1e6, 'f', 2) + " МБ/с" : QString::number(b / 1e3, 'f', 1) + " КБ/с";
}
bool Controller::android() const
{
#ifdef Q_OS_ANDROID
    return true;
#else
    return QCoreApplication::arguments().contains("--qml-smoke-test") &&
        QCoreApplication::arguments().contains("--qml-smoke-mobile");
#endif
}
Controller::Controller(QObject* p) : QObject(p)
{
    file = dataPath() + "/settings-v4.json";
    opt.android = android();
    // Smoke tests use the real backend's public properties, but never touch
    // DPAPI, profile persistence, subscriptions or system proxy dialogs.
    if (QCoreApplication::arguments().contains("--qml-smoke-test"))
        return;
    try
    {
        auto source = file;
        if (!android() && !QFileInfo::exists(source))
        {
            source = dataPath() + "/settings-v3.json";
            if (!QFileInfo::exists(source))
                source = dataPath() + "/settings.json";
        }
        if (QFileInfo::exists(source))
        {
            QFile input(source);
            if (!input.open(QIODevice::ReadOnly))
                throw std::runtime_error("Settings unavailable");
            QJsonParseError err;
            const auto doc = QJsonDocument::fromJson(input.readAll(), &err);
            if (err.error != QJsonParseError::NoError || !doc.isObject())
                throw std::runtime_error("Invalid settings");
            settings = doc.object();
        }
        const QJsonArray storedRoutes = mcat::openManualProfiles(settings);
        if (settings.contains("routes_sealed"))
            savedManualPayload = mcat::manualProfilePayload(storedRoutes);
        const int storedIndex = settings.value("manual").toInt(-1);
        const auto selectedHash = settings.value("manual_profile_hash").toString();
        opt.manual = -1;
        for (int i = 0; i < storedRoutes.size(); ++i)
        {
            const auto value = storedRoutes.at(i);
            if (!value.isString())
                continue;
            const auto link = value.toString();
            try
            {
                parseProfile(link);
                if ((!selectedHash.isEmpty() && hashLink(link) == selectedHash) ||
                    (selectedHash.isEmpty() && i == storedIndex))
                    opt.manual = links.size();
                links << link;
            }
            catch (const std::exception& error)
            {
                append(QString("Профиль %1 пропущен: %2").arg(i + 1).arg(QString::fromUtf8(error.what())));
            }
        }
        loadSubscription();
        if (!selectedHash.isEmpty())
            for (int i = 0; i < links.size(); ++i)
                if (hashLink(links.at(i)) == selectedHash)
                    opt.manual = i;
        if ((storedIndex >= 0 || !selectedHash.isEmpty()) && opt.manual < 0)
        {
            message = "Сохранённый профиль недоступен · выберите маршрут";
            append(message);
        }
        opt.mode = android() ? "tun" : settings.value("mode").toString("tun");
        if (opt.mode != "tun" && opt.mode != "system" && opt.mode != "local")
            opt.mode = "tun";
        opt.mtu = qBound(1280, settings.value("mtu").toInt(1400), 9000);
        opt.strict = settings.value("strict_block").toBool();
#ifndef Q_OS_ANDROID
        opt.reconnectGuard = settings.value("strict_tun_reconnect_guard").toBool();
#endif
        opt.blockQuic = settings.value("block_quic").toBool();
        opt.ipv4Dns = settings.value("ipv4_dns").toBool();
        opt.autoRuSplit = settings.value("auto_ru_split").toBool(false);
        opt.autoReconnect = settings.value("auto_reconnect").toBool(true);
        if (!android())
            exe = QCoreApplication::applicationDirPath() + "/core/xray.exe";
        usage = settings.value("usage").toObject();
        const int split = settings.value("split_mode").toInt();
        if (split >= 0 && split <= 2)
            opt.splitMode = static_cast<SplitMode>(split);
        for (const auto value : settings.value("split_apps").toArray())
            if (value.isString())
                opt.splitApps.append(value.toString());
    }
    catch (...)
    {
        storageLocked = true;
        links.clear();
        managedLinks.clear();
        opt.manual = -1;
        message = "Хранилище профилей недоступно · исходный файл сохранён";
        append(message);
    }
    subscriptionNetwork.setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
    reconnectTimer.setSingleShot(true);
    connect(&reconnectTimer, &QTimer::timeout, this, &Controller::retryAfterDelay);
#ifndef Q_OS_ANDROID
    if (!QCoreApplication::arguments().contains("--qml-smoke-test") && QNetworkInformation::loadDefaultBackend())
    {
        auto* network = QNetworkInformation::instance();
        connect(network, &QNetworkInformation::reachabilityChanged, this,
                [this](QNetworkInformation::Reachability state)
                {
                    if (!desiredConnection || !engine.busy())
                        return;
                    if (state != QNetworkInformation::Reachability::Disconnected)
                        engine.probe();
                });
    }
#endif
    connect(&engine, &Engine::changed, this, &Controller::engineChanged);
    connect(&engine, &Engine::healthFailed, this,
            [this]
            {
#ifndef Q_OS_ANDROID
                if (!desiredConnection || !coreWasReady || !opt.autoReconnect || retrying ||
                    engine.state() != Engine::Degraded)
                    return;
                const auto action = mcat::recordProbeFailure(opt.mode == "tun", failedChecks);
                if (action == mcat::ProbeAction::KeepTunnel)
                    append("TUN: HTTPS-проверки через прокси не прошли. Продолжаем проверки без перезапуска Xray.");
                else if (action == mcat::ProbeAction::RestartProxy)
                {
                    retrying = true;
                    engine.stop();
                }
#endif
            });
    connect(&engine, &Engine::status, this,
            [this](QString s)
            {
                message = s;
                emit changed();
            });
    connect(&engine, &Engine::ip, this,
            [this](QString s)
            {
                exitIp = s;
                emit changed();
            });
    connect(&engine, &Engine::log, this, &Controller::append);
    connect(&engine, &Engine::diagnostic, this, &Controller::append);
    connect(&engine, &Engine::metrics, this, &Controller::updateMetrics);
    connect(&uiTimer, &QTimer::timeout, this,
            [this]
            {
                emit durationChanged();
                if (metricsClock.isValid() && metricsClock.elapsed() > 6500 && (up != "—" || down != "—"))
                {
                    up = down = "—";
                    emit changed();
                }
                if (usageDirty && (!usageFlushClock.isValid() || usageFlushClock.elapsed() >= 30000))
                    save();
                checkTileRequest();
            });
    uiTimer.start(1000);
#ifdef Q_OS_ANDROID
    if (engine.state() == Engine::Starting)
        message = "Запуск Android VPN…";
    else if (engine.state() == Engine::Degraded)
        message = "VPN запущен · проверка маршрута";
    else if (engine.state() == Engine::Stopping)
        message = "Отключение…";
    // Sync the tile only after the settings transaction succeeds.
#endif
    QTimer::singleShot(
        0, this,
        [this]
        {
            const bool smoke = QCoreApplication::arguments().contains("--qml-smoke-test");
            const bool proxyReady = smoke || checkSystemProxy();
            if (!storageLocked)
            {
                save();
                if (!smoke)
                {
                    checkTileRequest(); // Direct endpoint/subscription requests require an explicit user action.
#ifdef Q_OS_WIN
                    if (proxyReady && opt.mode == "tun" && isAdmin() && !busy() &&
                        QCoreApplication::arguments().contains("--elevated-restart"))
                        toggle(); // Resume only the connection explicitly approved before UAC.
#endif
                }
            }
        });
}
Controller::~Controller()
{
    if (QCoreApplication::arguments().contains("--qml-smoke-test"))
        return;
    desiredConnection = false;
    reconnectTimer.stop();
    engine.disconnect(this);
    if (subscriptionReply)
    {
        subscriptionReply->disconnect(this);
        subscriptionReply->abort();
    }
    cancelEndpointChecks();
    if (routeProbe)
    {
        routeProbe->disconnect(this);
        routeProbe->requestInterruption();
#ifndef Q_OS_ANDROID
        // On desktop, allow the temporary child process to be cleaned up.
        routeProbe->wait();
        delete routeProbe;
        routeProbe = nullptr;
#endif
        // Self-deletes on finished. Native Android probes cannot be interrupted
        // mid-request; they hold no Controller pointer and no TUN resources.
    }
    save();
}
bool Controller::save()
{
    if (QCoreApplication::arguments().contains("--qml-smoke-test"))
        return true;
    if (storageLocked)
        return false;
    const auto oldSettings = settings;
    QByteArray payload;
    try
    {
        QStringList manualLinks;
        for (const auto& link : links)
            if (!managedLinks.contains(link))
                manualLinks << link;
        payload = mcat::manualProfilePayload(QJsonArray::fromStringList(manualLinks));
        if (payload != savedManualPayload || !settings.contains("routes_sealed"))
        {
            mcat::sealManualProfiles(settings, payload);
        }
        settings.remove("routes");
        settings["auto_reconnect"] = opt.autoReconnect;
        settings["manual"] = opt.manual;
        settings["manual_profile_hash"] =
            opt.manual >= 0 && opt.manual < links.size() ? hashLink(links.at(opt.manual)) : QString();
        settings["mode"] = opt.mode;
        settings["mtu"] = opt.mtu;
        settings["strict_block"] = opt.strict;
#ifndef Q_OS_ANDROID
        settings["strict_tun_reconnect_guard"] = opt.reconnectGuard;
#endif
        settings["block_quic"] = opt.blockQuic;
        settings["ipv4_dns"] = opt.ipv4Dns;
        settings["auto_ru_split"] = opt.autoRuSplit;
        settings["xray_path"] = exe;
        settings["usage"] = usage;
        settings["split_mode"] = splitMode();
        settings["split_apps"] = QJsonArray::fromStringList(opt.splitApps);
        writeJson(file, settings);
    }
    catch (...)
    {
        settings = oldSettings;
        usageFlushClock.start();
        append("Ошибка защищённого сохранения · прежний файл не изменён");
        return false;
    }
    savedManualPayload = payload;
    usageDirty = false;
    usageFlushClock.start();
#ifdef Q_OS_ANDROID
    syncTileConfig();
#endif
    return true;
}
void Controller::append(QString s)
{
    if (s.trimmed().isEmpty())
        return;
    s = redactDiagnosticText(s);
    logs += QDateTime::currentDateTime().toString("HH:mm:ss ") + s + "\n";
    if (logs.size() > 24000)
        logs = logs.right(24000);
    emit changed();
}
QStringList Controller::names() const
{
    QStringList n{"Автоматически"};
    for (auto s : links)
        n << parseProfile(s).name;
    return n;
}
QVariantList Controller::profiles() const
{
    QVariantList a;
    for (int i = 0; i < links.size(); i++)
    {
        auto p = parseProfile(links[i]);
        auto o = observations.value(QString("mcat-route-%1").arg(i)).toObject();
        auto bytes =
            usage.value(QDate::currentDate().toString("yyyy-MM")).toObject().value(hashLink(links[i])).toDouble();
        a << QVariantMap{{"title", p.name},
                         {"managed", managedLinks.contains(links[i])},
                         {"host", p.address},
                         {"transport",
                          p.network.toUpper() + " + " + p.security.toUpper() +
                              (p.flow.isEmpty() ? QString() : QString(" + Vision"))},
                         {"health",
                          o.isEmpty()                     ? QString("—")
                              : o.value("alive").toBool() ? QString("%1 ms").arg(o.value("delay").toInt())
                                                          : QString("Недоступен")},
                         {"endpoint", endpointHealth.value(hashLink(links[i]), QString("—"))},
                         {"preflight", routeHealth.value(hashLink(links[i]), QString("—"))},
                         {"traffic", QString::number(bytes / 1e6, 'f', 1) + " МБ"}};
    }
    return a;
}
QString Controller::duration() const
{
#ifdef Q_OS_ANDROID
    auto s = QJniObject::callStaticMethod<jlong>("org/mcat/vpn/McatActivity", "sessionSeconds", "()J");
#else
    auto s = uptime.isValid() ? uptime.elapsed() / 1000 : 0;
#endif
    return QString("%1:%2:%3")
        .arg(s / 3600, 2, 10, QChar('0'))
        .arg(s / 60 % 60, 2, 10, QChar('0'))
        .arg(s % 60, 2, 10, QChar('0'));
}
void Controller::toggle()
{
    if (proxyPromptActive)
        return;
    if (busy())
    {
        stop();
        return;
    }
    if (storageLocked)
    {
        message = "Хранилище профилей недоступно";
        emit changed();
        return;
    }
    if (checkingRoutes() || subscriptionBusy())
        return;
    if (links.isEmpty())
    {
        message = "Добавь VLESS-профиль";
        emit changed();
        return;
    }
    desiredConnection = true;
    coreWasReady = false;
    retrying = false;
    reconnectAttempts = failedChecks = 0;
    startConnection();
}
void Controller::startConnection()
{
    if (engine.busy() || links.isEmpty() || !desiredConnection)
        return;
    if (!checkSystemProxy())
    {
        desiredConnection = false;
        retrying = false;
        reconnectTimer.stop();
        emit changed();
        return;
    }
    if (!desiredConnection || engine.busy())
        return;
    retrying = false;
    failedChecks = 0;
    cancelEndpointChecks();
    if (!save())
    {
        desiredConnection = false;
        retrying = false;
        emit changed();
        return;
    }
    previous.clear();
    observations = {};
    metricsClock.invalidate();
    uptime.start();
    auto runOptions = opt;
    const auto level = qEnvironmentVariable("MCAT_LOG_LEVEL").trimmed().toLower();
    if (QStringList{"debug", "info", "warning", "error", "none"}.contains(level))
        runOptions.logLevel = level;
    engine.start(exe, links, runOptions);
    if (!engine.busy() && !reconnectTimer.isActive())
    {
        if (coreWasReady && opt.autoReconnect)
            scheduleReconnect();
        else
            desiredConnection = false;
    }
}
void Controller::engineChanged()
{
    if (engine.state() == Engine::Starting)
    {
        previous.clear();
        metricsClock.invalidate();
        up = down = "—";
        observations = {};
    }
    if (engine.state() == Engine::Degraded || engine.state() == Engine::Online)
        coreWasReady = true;
    if (engine.state() == Engine::Online)
    {
        failedChecks = 0;
        retrying = false;
        // Count only a run of successful probes, not time spent asleep/offline.
        if (!stableOnlineClock.isValid() || !lastOnlineProbeClock.isValid() || lastOnlineProbeClock.elapsed() > 30000)
            stableOnlineClock.start();
        lastOnlineProbeClock.start();
        if (mcat::resetRecoveryBudget(stableOnlineClock.elapsed()))
            reconnectAttempts = 0;
    }
    else
    {
        stableOnlineClock.invalidate();
        lastOnlineProbeClock.invalidate();
    }
    if (!engine.busy())
    {
        uptime.invalidate();
        down = up = "—";
        observations = {};
        previous.clear();
        metricsClock.invalidate();
        if (usageDirty)
            save();
#ifndef Q_OS_ANDROID
        if (releasingGuard)
        {
            releasingGuard = false;
            const auto error = engine.releaseReconnectGuard();
            if (!error.isEmpty())
                message = error;
        }
        else if (desiredConnection && coreWasReady && opt.autoReconnect)
            scheduleReconnect();
        else
            desiredConnection = false;
#else
        desiredConnection =
            false; // Android service owns background recovery; never restart after a tile/notification stop.
#endif
    }
    emit changed();
}
bool Controller::networkDisconnected() const
{
#ifndef Q_OS_ANDROID
    const auto* network = QNetworkInformation::instance();
    return network && network->reachability() == QNetworkInformation::Reachability::Disconnected;
#else
    return false;
#endif
}
void Controller::retryAfterDelay()
{
    if (!desiredConnection)
        return;
    if (mcat::waitForNetworkSignal(networkDisconnected(), reconnectGuardActive()))
    {
        message = "Ожидание восстановления сети…";
        reconnectTimer.start(5000);
        emit changed();
        return;
    }
    ++reconnectAttempts;
    startConnection();
}
void Controller::scheduleReconnect()
{
    if (!desiredConnection || !opt.autoReconnect || reconnectTimer.isActive() || engine.busy())
        return;
    if (!mcat::retryAllowed(desiredConnection, opt.autoReconnect, coreWasReady, reconnectAttempts))
    {
        desiredConnection = false;
        retrying = false;
        message = reconnectGuardActive() ? "Автоповторы исчерпаны. Трафик заблокирован · нажмите «Отключить»"
                                         : "Переподключение остановлено · подключитесь вручную";
        emit changed();
        return;
    }
    const int seconds = reconnectDelaySeconds(reconnectAttempts);
    message = QString("Повторное подключение через %1 с").arg(seconds);
    reconnectTimer.start(seconds * 1000);
    emit changed();
}
void Controller::stop()
{
    desiredConnection = false;
    retrying = false;
    reconnectTimer.stop();
#ifndef Q_OS_ANDROID
    releasingGuard = reconnectGuardActive();
#endif
    if (engine.busy())
        engine.stop();
    else
    {
        message = "Отключено";
#ifndef Q_OS_ANDROID
        releasingGuard = false;
        const auto error = engine.releaseReconnectGuard();
        if (!error.isEmpty())
            message = error;
#endif
        emit changed();
    }
}
void Controller::setAutoReconnect(bool enabled)
{
    if (busy())
        return;
    opt.autoReconnect = enabled;
    save();
    emit changed();
}
void Controller::probe() { engine.probe(); }
void Controller::diagnose() { engine.diagnostics(); }
void Controller::clearLog()
{
    logs.clear();
    emit changed();
}
#ifdef Q_OS_ANDROID
void Controller::syncTileConfig()
{
    if (storageLocked)
        return;
    // Fingerprint only inputs that affect the VPN, not monthly traffic counters.
    auto options = opt;
    options.android = true;
    options.mode = "tun";
    const auto level = qEnvironmentVariable("MCAT_LOG_LEVEL").trimmed().toLower();
    if (QStringList{"debug", "info", "warning", "error", "none"}.contains(level))
        options.logLevel = level;
    const QJsonObject inputs{{"links", QJsonArray::fromStringList(links)},
                             {"manual", options.manual},
                             {"mtu", options.mtu},
                             {"strict", options.strict},
                             {"quic", options.blockQuic},
                             {"ipv4", options.ipv4Dns},
                             {"ru", options.autoRuSplit},
                             {"reconnect", options.autoReconnect},
                             {"split", static_cast<int>(options.splitMode)},
                             {"apps", QJsonArray::fromStringList(options.splitApps)},
                             {"log", options.logLevel}};
    const auto fingerprint =
        QCryptographicHash::hash(QJsonDocument(inputs).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256);
    if (fingerprint == tileConfigFingerprint)
        return;
    QString config, apps = "[]";
    bool valid = true;
    try
    {
        if (!links.isEmpty())
        {
            config = QString::fromUtf8(QJsonDocument(makeConfig(links, options)).toJson(QJsonDocument::Compact));
            apps = QString::fromUtf8(
                QJsonDocument(QJsonArray::fromStringList(splitApplications(options))).toJson(QJsonDocument::Compact));
        }
    }
    catch (...)
    {
        config.clear();
        valid = false;
    }
    const auto javaConfig = QJniObject::fromString(config), javaApps = QJniObject::fromString(apps);
    const bool saved = QJniObject::callStaticMethod<jboolean>(
        "org/mcat/vpn/McatActivity", "saveTileConfig", "(Ljava/lang/String;ILjava/lang/String;Z)Z",
        javaConfig.object<jstring>(), jint(options.splitMode), javaApps.object<jstring>(),
        jboolean(options.autoReconnect));
    if (saved)
        tileConfigFingerprint = fingerprint;
    if (!saved || !valid)
        append("Запуск из шторки недоступен · проверьте настройки VPN");
}
#endif
void Controller::checkTileRequest()
{
#ifdef Q_OS_ANDROID
    if (!busy() && !checkingRoutes() && !subscriptionBusy() &&
        QJniObject::callStaticMethod<jboolean>("org/mcat/vpn/McatActivity", "consumeTileStart", "()Z"))
        toggle();
#endif
}
void Controller::setAutoRuSplit(bool enabled)
{
    if (busy() || opt.autoRuSplit == enabled)
        return;
    opt.autoRuSplit = enabled;
    save();
    emit changed();
}

void Controller::cancelEndpointChecks()
{
    const auto sockets = endpointSockets;
    endpointSockets.clear();
    for (auto* socket : sockets)
    {
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
    }
    for (auto it = endpointHealth.begin(); it != endpointHealth.end(); ++it)
        if (it.value() == QStringLiteral("Проверка…"))
            it.value() = QStringLiteral("—");
}

void Controller::finishEndpointCheck(QTcpSocket* socket, const QString& key, const QString& result)
{
    if (!endpointSockets.removeOne(socket))
        return;
    socket->disconnect(this);
    socket->abort();
    socket->deleteLater();
    endpointHealth[key] = result;
    emit changed();
}

void Controller::checkEndpoints()
{
    if (busy() || checkingEndpoints() || links.isEmpty())
        return;
    // Endpoint RTT only: no VPN, no HTTP probe and no UUID sent. In particular
    // TCP success does not prove that TLS/REALITY or the server cascade works.
    for (const auto& link : links)
    {
        const auto profile = parseProfile(link);
        const auto key = hashLink(link);
        endpointHealth[key] = QStringLiteral("Проверка…");
        auto* socket = new QTcpSocket(this);
        socket->setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
        endpointSockets.append(socket);
        const auto clock = QSharedPointer<QElapsedTimer>::create();
        clock->start();
        connect(socket, &QTcpSocket::connected, this, [this, socket, key, clock]
                { finishEndpointCheck(socket, key, QString("%1 мс").arg(clock->elapsed())); });
        connect(socket, &QTcpSocket::errorOccurred, this, [this, socket, key](QAbstractSocket::SocketError)
                { finishEndpointCheck(socket, key, QStringLiteral("Недоступен")); });
        QTimer::singleShot(5000, socket,
                           [this, socket, key] { finishEndpointCheck(socket, key, QStringLiteral("Тайм-аут")); });
        // Defer start until all checks are registered (an immediate socket
        // error must not briefly mark the entire batch complete).
        QTimer::singleShot(0, socket,
                           [this, socket, profile]
                           {
                               if (endpointSockets.contains(socket))
                                   socket->connectToHost(profile.address, quint16(profile.port));
                           });
    }
    emit changed();
}

void Controller::checkRoutes(int index)
{
    if (busy() || subscriptionBusy() || checkingRoutes() || links.isEmpty() || index < -1 || index >= links.size())
        return;
    const QStringList targets = index < 0 ? links : QStringList{links.at(index)};
    for (const auto& link : targets)
        routeHealth[hashLink(link)] = QStringLiteral("Проверка…");
    auto* probe = new RouteProbe(exe, targets);
    routeProbe = probe;
    connect(probe, &RouteProbe::result, this,
            [this, probe](const QString& key, const QString& status)
            {
                if (routeProbe != probe)
                    return;
                routeHealth[key] = status;
                emit changed();
            });
    connect(probe, &QThread::finished, this,
            [this, probe]
            {
                if (routeProbe != probe)
                    return;
                routeProbe = nullptr;
                for (auto it = routeHealth.begin(); it != routeHealth.end(); ++it)
                    if (it.value() == QStringLiteral("Проверка…"))
                        it.value() = QStringLiteral("—");
                emit changed();
            });
    connect(probe, &QThread::finished, probe, &QObject::deleteLater);
    probe->start();
    emit changed();
}

void Controller::cancelRouteChecks()
{
    if (routeProbe)
        routeProbe->requestInterruption();
}

bool Controller::importClipboard()
{
    if (busy() || checkingRoutes() || subscriptionBusy())
        return false;
    return importLinks(QGuiApplication::clipboard()->text());
}

bool Controller::importLinks(QString input)
{
    if (storageLocked || busy() || checkingRoutes() || subscriptionBusy())
        return false;
    try
    {
        const auto next = mergeProfileLinks(links, input);
        const int added = next.size() - links.size();
        if (added > 0)
            cancelEndpointChecks();
        const auto oldLinks = links;
        links = next;
        if (!save())
        {
            links = oldLinks;
            emit changed();
            return false;
        }
        message = added > 0 ? QString("Добавлено профилей: %1").arg(added) : QStringLiteral("Профили уже добавлены");
        emit changed();
        return true;
    }
    catch (const std::exception& error)
    {
        message = "Ошибка импорта: " + QString::fromUtf8(error.what());
        append(QString::fromUtf8(error.what()));
        return false;
    }
}

void Controller::setSplitMode(int mode)
{
    if (busy() || mode < 0 || mode > 2)
        return;
    opt.splitMode = static_cast<SplitMode>(mode);
    splitMessage.clear();
    save();
    emit splitChanged();
}

bool Controller::addSplitApp(QString app)
{
    if (busy())
        return false;
    try
    {
        app = normalizeSplitApp(app, android());
        if (android() && app == "org.mcat.vpn")
            throw std::runtime_error("MCAT использует прямое подключение для работы VPN.");
        if (!opt.splitApps.contains(app))
            opt.splitApps.append(app);
        splitMessage.clear();
        save();
        emit splitChanged();
        return true;
    }
    catch (const std::exception& error)
    {
        splitMessage = QString::fromUtf8(error.what());
        emit splitChanged();
        return false;
    }
}

void Controller::pickSplitExecutable(const QUrl& url)
{
    if (!android() && url.isLocalFile())
        addSplitApp(url.toLocalFile());
}

void Controller::pickXray(const QUrl& url)
{
    if (url.isLocalFile())
        setPath(url.toLocalFile());
}

void Controller::removeSplitApp(int index)
{
    if (busy() || index < 0 || index >= opt.splitApps.size())
        return;
    opt.splitApps.removeAt(index);
    splitMessage.clear();
    save();
    emit splitChanged();
}

QVariantList Controller::installedApps() const
{
#ifdef Q_OS_ANDROID
    const auto json =
        QJniObject::callStaticObjectMethod("org/mcat/vpn/McatActivity", "installedApps", "()Ljava/lang/String;");
    return QJsonDocument::fromJson(json.toString().toUtf8()).array().toVariantList();
#else
    return {};
#endif
}
void Controller::remove(int i)
{
    if (busy() || checkingRoutes() || subscriptionBusy() || i < 0 || i >= links.size() ||
        managedLinks.contains(links[i]))
        return;
    cancelEndpointChecks();
    endpointHealth.remove(hashLink(links[i]));
    routeHealth.remove(hashLink(links[i]));
    const auto oldLinks = links;
    const int oldManual = opt.manual;
    links.removeAt(i);
    if (opt.manual == i)
        opt.manual = -1;
    else if (opt.manual > i)
        --opt.manual;
    if (!save())
    {
        links = oldLinks;
        opt.manual = oldManual;
    }
    emit changed();
}
void Controller::move(int i, int delta)
{
    int j = i + delta;
    if (busy() || checkingRoutes() || subscriptionBusy() || i < 0 || j < 0 || i >= links.size() || j >= links.size() ||
        managedLinks.contains(links[i]) || managedLinks.contains(links[j]))
        return;
    const int oldManual = opt.manual;
    links.swapItemsAt(i, j);
    if (opt.manual == i)
        opt.manual = j;
    else if (opt.manual == j)
        opt.manual = i;
    if (!save())
    {
        links.swapItemsAt(i, j);
        opt.manual = oldManual;
    }
    emit changed();
}
void Controller::select(int i)
{
    if (busy() || i < 0 || i > links.size())
        return;
    const int oldManual = opt.manual;
    opt.manual = i - 1;
    if (!save())
        opt.manual = oldManual;
    emit changed();
}
void Controller::setMode(QString v)
{
    if (!busy() && !android() && (v == "tun" || v == "local" || v == "system"))
    {
        opt.mode = v;
        save();
        emit changed();
    }
}
void Controller::setPath(QString v)
{
    if (!busy() && !android())
    {
        exe = v;
        save();
        emit changed();
    }
}
void Controller::setMtu(int v)
{
    if (!busy())
    {
        opt.mtu = qBound(1280, v, 9000);
        save();
        emit changed();
    }
}
void Controller::setQuic(bool v)
{
    if (!busy())
    {
        opt.blockQuic = v;
        save();
        emit changed();
    }
}
void Controller::setStrict(bool v)
{
    if (!busy())
    {
        opt.strict = v;
        save();
        emit changed();
    }
}
void Controller::setReconnectGuard(bool enabled)
{
    if (!android() && !busy() && opt.mode == "tun" && opt.strict)
    {
        opt.reconnectGuard = enabled;
        save();
        emit changed();
    }
}
void Controller::setIpv4Dns(bool v)
{
    if (!busy())
    {
        opt.ipv4Dns = v;
        save();
        emit changed();
    }
}
bool Controller::checkSystemProxy()
{
#ifdef Q_OS_WIN
    if (proxyPromptActive)
        return false;
    proxyPromptActive = true;
    bool ready = false;
    try
    {
        ready = confirmCleanSystemProxy();
        if (!ready)
        {
            message = "Системный прокси оставлен без изменений";
            append(message);
        }
    }
    catch (const std::exception& e)
    {
        message = "Проверка прокси: " + QString::fromUtf8(e.what());
        append(message);
    }
    proxyPromptActive = false;
    return ready;
#else
    return true;
#endif
}
void Controller::recoverProxy()
{
#ifdef Q_OS_WIN
    if (!busy() && checkSystemProxy())
        append("Проверка системного прокси завершена · прокси отключён");
#endif
}
void Controller::updateMetrics(QJsonObject d)
{
    const auto stats = d.value("stats").toObject().value("outbound").toObject();
    observations = d.value("observatory").toObject();
    const auto month = QDate::currentDate().toString("yyyy-MM");
    auto bucket = usage.value(month).toObject();
    const double dt = metricsClock.isValid() ? metricsClock.elapsed() / 1000.0 : 0;
    double u = 0, v = 0;
    bool valid = false, delta = false, reset = false;
    QHash<QString, QPair<qint64, qint64>> samples;
    for (int i = 0; i < links.size(); ++i)
    {
        const auto c = stats.value(QString("mcat-route-%1").arg(i)).toObject();
        if (!c.contains("uplink") && !c.contains("downlink"))
            continue;
        const auto k = hashLink(links[i]);
        const auto a = c.value("uplink").toInteger(), b = c.value("downlink").toInteger();
        if (a < 0 || b < 0)
            continue;
        valid = true;
        samples[k] = {a, b};
        if (!previous.contains(k))
            continue;
        const auto old = previous.value(k);
        if (a < old.first || b < old.second)
        {
            reset = true;
            continue;
        }
        const auto du = a - old.first, dv = b - old.second;
        u += du;
        v += dv;
        delta = true;
        bucket[k] = bucket.value(k).toDouble() + du + dv;
    }
    double downRate = -1.0, upRate = -1.0;
    if (valid)
    {
        previous = samples;
        metricsClock.start();
        if (delta && !reset && dt > 0.01 && dt <= 7)
        {
            upRate = u / dt;
            downRate = v / dt;
            up = speed(upRate);
            down = speed(downRate);
        }
        else
            up = down = "—";
        usage[month] = bucket;
        usageDirty = usageDirty || delta;
    }
    else
    {
        up = down = "—";
        previous.clear();
        metricsClock.invalidate();
    }
    // One sample per actual Xray counter update, not per GUI focus/timer tick.
    // Negative rates explicitly mark unavailable measurements.
    emit trafficSample(downRate, upRate);
    emit changed();
}

static bool validSubscriptionUrl(const QUrl& url)
{
    return url.isValid() && url.scheme() == "https" && !url.host().isEmpty() && url.userInfo().isEmpty() &&
        !url.hasFragment() && url.port(443) > 0;
}
void Controller::loadSubscription()
{
    const auto blob = settings.value("subscription_sealed").toString();
    if (blob.isEmpty())
        return;
    try
    {
        const auto payload = unprotectSecret(QByteArray::fromBase64(blob.toLatin1()));
        const auto data = QJsonDocument::fromJson(payload).object();
        const QUrl url(data.value("url").toString(), QUrl::StrictMode);
        if (!validSubscriptionUrl(url))
            throw std::runtime_error("Invalid subscription URL");
        QStringList next;
        for (const auto& v : data.value("profiles").toArray())
        {
            if (!v.isString())
                throw std::runtime_error("Invalid cache");
            next = mergeProfileLinks(next, v.toString());
        }
        if (next.isEmpty())
            throw std::runtime_error("Empty cache");
        QStringList combined = links, managed;
        for (const auto& link : next)
            if (!combined.contains(link))
            {
                combined << link;
                managed << link;
            }
        if (combined.size() > 30)
            throw std::runtime_error("Profile limit");
        links = combined;
        managedLinks = managed;
        subscriptionUrl = url.toString(QUrl::FullyEncoded);
        subscriptionMessage = "Сохранённые профили загружены";
    }
    catch (...)
    {
        subscriptionMessage = "Не удалось открыть сохранённую подписку · введите ключ заново";
    }
}
void Controller::activateSubscription(QString input)
{
    if (storageLocked || busy() || checkingRoutes() || subscriptionBusy())
        return;
    const QUrl url(input.trimmed(), QUrl::StrictMode);
    if (!validSubscriptionUrl(url))
    {
        subscriptionMessage = "Нужна действительная HTTPS-ссылка подписки";
        emit changed();
        return;
    }
    requestSubscription(url);
}
void Controller::refreshSubscription()
{
    if (!subscriptionActive() || busy() || checkingRoutes() || subscriptionBusy())
        return;
    requestSubscription(QUrl(subscriptionUrl, QUrl::StrictMode));
}
void Controller::requestSubscription(const QUrl& url)
{
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    req.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    req.setRawHeader("Accept", "text/plain, application/octet-stream, */*");
    req.setRawHeader("User-Agent", ("MCAT/" + QCoreApplication::applicationVersion()).toUtf8());
    req.setTransferTimeout(10000);
    auto* reply = subscriptionNetwork.get(req);
    reply->setReadBufferSize(64 * 1024);
    subscriptionReply = reply;
    auto data = QSharedPointer<QByteArray>::create();
    auto tooLarge = QSharedPointer<bool>::create(false);
    auto drain = [reply, data, tooLarge]
    {
        data->append(reply->readAll());
        if (data->size() > 256 * 1024)
        {
            *tooLarge = true;
            reply->abort();
        }
    };
    connect(reply, &QNetworkReply::readyRead, this, drain);
    QTimer::singleShot(15000, reply,
                       [reply]
                       {
                           if (reply->isRunning())
                               reply->abort();
                       });
    subscriptionMessage = "Обновление профилей…";
    emit changed();
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, url, data, tooLarge]
            {
                if (subscriptionReply != reply)
                {
                    reply->deleteLater();
                    return;
                }
                subscriptionReply = nullptr;
                data->append(reply->readAll());
                if (*tooLarge || data->size() > 256 * 1024 || reply->error() != QNetworkReply::NoError ||
                    reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200)
                {
                    subscriptionMessage = "Подписка недоступна · сохранённые профили оставлены";
                }
                else
                    try
                    {
                        applySubscription(parseSubscription(*data), url.toString(QUrl::FullyEncoded));
                    }
                    catch (...)
                    {
                        subscriptionMessage = "Не удалось обновить подписку · сохранённые профили оставлены";
                    }
                reply->deleteLater();
                emit changed();
            });
}
void Controller::applySubscription(const QStringList& profiles, const QString& url)
{
    QStringList combined, managed;
    for (const auto& link : links)
        if (!managedLinks.contains(link))
            combined << link;
    for (const auto& link : profiles)
        if (!combined.contains(link))
        {
            combined << link;
            managed << link;
        }
    if (combined.size() > 30)
        throw std::runtime_error("Profile limit");
    const auto selected = opt.manual >= 0 && opt.manual < links.size() ? links.at(opt.manual) : QString();
    const auto payload = QJsonDocument(QJsonObject{{"url", url}, {"profiles", QJsonArray::fromStringList(profiles)}})
                             .toJson(QJsonDocument::Compact);
    const auto sealed = protectSecret(payload);
    if (sealed.isEmpty())
        throw std::runtime_error("Secure storage unavailable");
    const auto oldLinks = links, oldManaged = managedLinks;
    const auto oldUrl = subscriptionUrl;
    const auto oldSettings = settings;
    const int oldManual = opt.manual;
    cancelEndpointChecks();
    links = combined;
    managedLinks = managed;
    subscriptionUrl = url;
    settings["subscription_sealed"] = QString::fromLatin1(sealed.toBase64());
    opt.manual = links.indexOf(selected);
    routeHealth.clear();
    endpointHealth.clear();
    observations = {};
    subscriptionMessage = QString("Синхронизировано профилей: %1").arg(profiles.size());
    if (!save())
    {
        links = oldLinks;
        managedLinks = oldManaged;
        subscriptionUrl = oldUrl;
        settings = oldSettings;
        opt.manual = oldManual;
        throw std::runtime_error("Cannot persist subscription");
    }
}
void Controller::removeSubscription()
{
    if (busy() || checkingRoutes() || subscriptionBusy())
        return;
    const auto selected = opt.manual >= 0 && opt.manual < links.size() ? links.at(opt.manual) : QString();
    const auto oldLinks = links, oldManaged = managedLinks;
    const auto oldUrl = subscriptionUrl;
    const auto oldSettings = settings;
    const int oldManual = opt.manual;
    cancelEndpointChecks();
    for (const auto& link : managedLinks)
        links.removeAll(link);
    managedLinks.clear();
    subscriptionUrl.clear();
    settings.remove("subscription_sealed");
    opt.manual = links.indexOf(selected);
    routeHealth.clear();
    endpointHealth.clear();
    subscriptionMessage = "Подписка удалена с устройства";
    if (!save())
    {
        links = oldLinks;
        managedLinks = oldManaged;
        subscriptionUrl = oldUrl;
        settings = oldSettings;
        opt.manual = oldManual;
        subscriptionMessage = "Не удалось удалить подписку · сохранённые профили оставлены";
    }
    emit changed();
}
