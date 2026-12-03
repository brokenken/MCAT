#include "controller.h"
#include "routeprobe.h"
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
#endif
#include <QVariantMap>
#include <stdexcept>
#ifdef Q_OS_WIN
#include "proxy.h"
#endif
static QString speed(double b){return b>=1e6?QString::number(b/1e6,'f',2)+" МБ/с":QString::number(b/1e3,'f',1)+" КБ/с";}
bool Controller::android()const{
#ifdef Q_OS_ANDROID
 return true;
#else
 return false;
#endif
}
Controller::Controller(QObject*p):QObject(p){file=dataPath()+"/settings-v4.json";opt.android=android();try{auto source=file;if(!android()&&!QFileInfo::exists(source)){source=dataPath()+"/settings-v3.json";if(!QFileInfo::exists(source))source=dataPath()+"/settings.json";}settings=readJson(source);const auto storedRoutes=settings.value("routes").toArray();
 const int storedIndex=settings.value("manual").toInt(-1);
 const auto selectedHash=settings.value("manual_profile_hash").toString();
 opt.manual=-1;
 for(int i=0;i<storedRoutes.size();++i){
     const auto value=storedRoutes.at(i);
     if(!value.isString())continue;
     const auto link=value.toString();
     try{
         parseProfile(link);
         if((!selectedHash.isEmpty() && hashLink(link)==selectedHash) ||
             (selectedHash.isEmpty() && i==storedIndex))opt.manual=links.size();
         links<<link;
     }catch(const std::exception &error){
         append(QString("Профиль %1 пропущен: %2").arg(i+1).arg(QString::fromUtf8(error.what())));
     }
 }
 if((storedIndex>=0 || !selectedHash.isEmpty()) && opt.manual<0){
     message="Сохранённый профиль недоступен · выберите маршрут";
     append(message);
 }opt.mode=android()?"tun":settings.value("mode").toString("tun");if(opt.mode!="tun"&&opt.mode!="system"&&opt.mode!="local")opt.mode="tun";opt.mtu=qBound(1280,settings.value("mtu").toInt(1400),9000);opt.strict=settings.value("strict_block").toBool();opt.blockQuic=settings.value("block_quic").toBool();opt.ipv4Dns=settings.value("ipv4_dns").toBool();opt.autoRuSplit=settings.value("auto_ru_split").toBool(false);exe=settings.value("xray_path").toString();if(!android()&&exe.isEmpty())exe=QCoreApplication::applicationDirPath()+"/core/xray.exe";usage=settings.value("usage").toObject();
 const int split=settings.value("split_mode").toInt();
 if(split>=0&&split<=2)opt.splitMode=static_cast<SplitMode>(split);
 for(const auto value : settings.value("split_apps").toArray())
     if(value.isString())opt.splitApps.append(value.toString());}catch(...){append("Не удалось прочитать настройки");}
 connect(&engine,&Engine::changed,this,[this]{if(!engine.busy()){uptime.invalidate();down=up="—";observations={};}emit changed();});connect(&engine,&Engine::status,this,[this](QString s){message=s;emit changed();});connect(&engine,&Engine::ip,this,[this](QString s){exitIp=s;emit changed();});connect(&engine,&Engine::log,this,&Controller::append);connect(&engine,&Engine::diagnostic,this,&Controller::append);connect(&engine,&Engine::metrics,this,&Controller::updateMetrics);connect(&uiTimer,&QTimer::timeout,this,&Controller::durationChanged);uiTimer.start(1000);QTimer::singleShot(0,this,&Controller::checkEndpoints);}
Controller::~Controller(){
 cancelEndpointChecks();
 if (routeProbe) {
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
void Controller::save(){settings["routes"]=QJsonArray::fromStringList(links);settings["manual"]=opt.manual;settings["manual_profile_hash"]=opt.manual>=0&&opt.manual<links.size()?hashLink(links.at(opt.manual)):QString();settings["mode"]=opt.mode;settings["mtu"]=opt.mtu;settings["strict_block"]=opt.strict;settings["block_quic"]=opt.blockQuic;settings["ipv4_dns"]=opt.ipv4Dns;settings["auto_ru_split"]=opt.autoRuSplit;settings["xray_path"]=exe;settings["usage"]=usage;settings["split_mode"]=splitMode();settings["split_apps"]=QJsonArray::fromStringList(opt.splitApps);try{writeJson(file,settings);}catch(...){append("Ошибка сохранения настроек");}}
void Controller::append(QString s){if(s.trimmed().isEmpty())return;logs+=QDateTime::currentDateTime().toString("HH:mm:ss ")+s+"\n";if(logs.size()>24000)logs=logs.right(24000);emit changed();}
QStringList Controller::names()const{QStringList n{"Автоматически"};for(auto s:links)n<<parseProfile(s).name;return n;}
QVariantList Controller::profiles()const{QVariantList a;for(int i=0;i<links.size();i++){auto p=parseProfile(links[i]);auto o=observations.value(QString("mcat-route-%1").arg(i)).toObject();auto bytes=usage.value(QDate::currentDate().toString("yyyy-MM")).toObject().value(hashLink(links[i])).toDouble();a<<QVariantMap{{"title",p.name},{"host",p.address},{"transport",p.network.toUpper()+" + "+p.security.toUpper()+(p.flow.isEmpty()?QString():QString(" + Vision"))},{"health",o.isEmpty()?QString("—"):o.value("alive").toBool()?QString("%1 ms").arg(o.value("delay").toInt()):QString("Недоступен")},{"endpoint",endpointHealth.value(hashLink(links[i]),QString("—"))},{"preflight",routeHealth.value(hashLink(links[i]),QString("—"))},{"traffic",QString::number(bytes/1e6,'f',1)+" МБ"}};}return a;}
QString Controller::duration()const{auto s=uptime.isValid()?uptime.elapsed()/1000:0;return QString("%1:%2:%3").arg(s/3600,2,10,QChar('0')).arg(s/60%60,2,10,QChar('0')).arg(s%60,2,10,QChar('0'));}
void Controller::toggle(){if(busy()){stop();return;}if(checkingRoutes())return;if(links.isEmpty()){message="Добавь VLESS-профиль";emit changed();return;}cancelEndpointChecks();save();previous.clear();observations={};metricsClock.invalidate();uptime.start();
 auto runOptions=opt;
 const auto level=qEnvironmentVariable("MCAT_LOG_LEVEL").trimmed().toLower();
 if(QStringList{"debug","info","warning","error","none"}.contains(level))runOptions.logLevel=level;
 engine.start(exe,links,runOptions);}
void Controller::stop(){engine.stop();}void Controller::probe(){engine.probe();}void Controller::diagnose(){engine.diagnostics();}void Controller::clearLog(){logs.clear();emit changed();}
void Controller::setAutoRuSplit(bool enabled)
{
    if (busy() || opt.autoRuSplit == enabled) return;
    opt.autoRuSplit = enabled;
    save();
    emit changed();
}

void Controller::cancelEndpointChecks()
{
    const auto sockets = endpointSockets;
    endpointSockets.clear();
    for (auto *socket : sockets) {
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
    }
    for (auto it = endpointHealth.begin(); it != endpointHealth.end(); ++it)
        if (it.value() == QStringLiteral("Проверка…")) it.value() = QStringLiteral("—");
}

void Controller::finishEndpointCheck(QTcpSocket *socket, const QString &key, const QString &result)
{
    if (!endpointSockets.removeOne(socket)) return;
    socket->disconnect(this);
    socket->abort();
    socket->deleteLater();
    endpointHealth[key] = result;
    emit changed();
}

void Controller::checkEndpoints()
{
    if (busy() || checkingEndpoints() || links.isEmpty()) return;
    // Endpoint RTT only: no VPN, no HTTP probe and no UUID sent. In particular
    // TCP success does not prove that TLS/REALITY or the server cascade works.
    for (const auto &link : links) {
        const auto profile = parseProfile(link);
        const auto key = hashLink(link);
        endpointHealth[key] = QStringLiteral("Проверка…");
        auto *socket = new QTcpSocket(this);
        socket->setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
        endpointSockets.append(socket);
        const auto clock = QSharedPointer<QElapsedTimer>::create();
        clock->start();
        connect(socket, &QTcpSocket::connected, this, [this, socket, key, clock] {
            finishEndpointCheck(socket, key, QString("%1 мс").arg(clock->elapsed()));
        });
        connect(socket, &QTcpSocket::errorOccurred, this, [this, socket, key](QAbstractSocket::SocketError) {
            finishEndpointCheck(socket, key, QStringLiteral("Недоступен"));
        });
        QTimer::singleShot(5000, socket, [this, socket, key] {
            finishEndpointCheck(socket, key, QStringLiteral("Тайм-аут"));
        });
        // Defer start until all checks are registered (an immediate socket
        // error must not briefly mark the entire batch complete).
        QTimer::singleShot(0, socket, [this, socket, profile] {
            if (endpointSockets.contains(socket)) socket->connectToHost(profile.address, quint16(profile.port));
        });
    }
    emit changed();
}

void Controller::checkRoutes(int index)
{
    if (busy() || checkingRoutes() || links.isEmpty() || index < -1 || index >= links.size()) return;
    const QStringList targets = index < 0 ? links : QStringList{links.at(index)};
    for (const auto &link : targets) routeHealth[hashLink(link)] = QStringLiteral("Проверка…");
    auto *probe = new RouteProbe(exe, targets);
    routeProbe = probe;
    connect(probe, &RouteProbe::result, this, [this, probe](const QString &key, const QString &status) {
        if (routeProbe != probe) return;
        routeHealth[key] = status;
        emit changed();
    });
    connect(probe, &QThread::finished, this, [this, probe] {
        if (routeProbe != probe) return;
        routeProbe = nullptr;
        for (auto it = routeHealth.begin(); it != routeHealth.end(); ++it)
            if (it.value() == QStringLiteral("Проверка…")) it.value() = QStringLiteral("—");
        emit changed();
    });
    connect(probe, &QThread::finished, probe, &QObject::deleteLater);
    probe->start();
    emit changed();
}

void Controller::cancelRouteChecks()
{
    if (routeProbe) routeProbe->requestInterruption();
}

bool Controller::importClipboard()
{
    if (busy() || checkingRoutes()) return false;
    return importLinks(QGuiApplication::clipboard()->text());
}

bool Controller::importLinks(QString input)
{
    if (busy() || checkingRoutes())
        return false;
    try {
        const auto next = mergeProfileLinks(links, input);
        const int added = next.size() - links.size();
        if (added > 0) cancelEndpointChecks();
        links = next;
        message = added > 0 ? QString("Добавлено профилей: %1").arg(added) : QStringLiteral("Профили уже добавлены");
        save();
        emit changed();
        if (added > 0) checkEndpoints();
        return true;
    } catch (const std::exception &error) {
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
    try {
        app = normalizeSplitApp(app, android());
        if (android() && app == "org.mcat.vpn")
            throw std::runtime_error("MCAT использует прямое подключение для работы VPN.");
        if (!opt.splitApps.contains(app))
            opt.splitApps.append(app);
        splitMessage.clear();
        save();
        emit splitChanged();
        return true;
    } catch (const std::exception &error) {
        splitMessage = QString::fromUtf8(error.what());
        emit splitChanged();
        return false;
    }
}

void Controller::pickSplitExecutable(const QUrl &url)
{
    if (!android() && url.isLocalFile())
        addSplitApp(url.toLocalFile());
}

void Controller::pickXray(const QUrl &url)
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
    const auto json = QJniObject::callStaticObjectMethod("org/mcat/vpn/McatActivity",
        "installedApps", "()Ljava/lang/String;");
    return QJsonDocument::fromJson(json.toString().toUtf8()).array().toVariantList();
#else
    return {};
#endif
}
void Controller::remove(int i){if(busy()||checkingRoutes()||i<0||i>=links.size())return;cancelEndpointChecks();endpointHealth.remove(hashLink(links[i]));routeHealth.remove(hashLink(links[i]));links.removeAt(i);if(opt.manual==i)opt.manual=-1;else if(opt.manual>i)--opt.manual;save();emit changed();}
void Controller::move(int i,int delta){int j=i+delta;if(busy()||i<0||j<0||i>=links.size()||j>=links.size())return;links.swapItemsAt(i,j);if(opt.manual==i)opt.manual=j;else if(opt.manual==j)opt.manual=i;save();emit changed();}
void Controller::select(int i){if(busy()||i<0||i>links.size())return;opt.manual=i-1;save();emit changed();}
void Controller::setMode(QString v){if(!busy()&&!android()&&(v=="tun"||v=="local"||v=="system")){opt.mode=v;save();emit changed();}}
void Controller::setPath(QString v){if(!busy()&&!android()){exe=v;save();emit changed();}}
void Controller::setMtu(int v){if(!busy()){opt.mtu=qBound(1280,v,9000);save();emit changed();}}
void Controller::setQuic(bool v){if(!busy()){opt.blockQuic=v;save();emit changed();}}
void Controller::setStrict(bool v){if(!busy()){opt.strict=v;save();emit changed();}}
void Controller::setIpv4Dns(bool v){if(!busy()){opt.ipv4Dns=v;save();emit changed();}}
void Controller::recoverProxy(){
#ifdef Q_OS_WIN
 if(!busy())try{restoreProxy(dataPath()+"/proxy-v3-backup.json");append("Прокси восстановлен (если была резервная копия)");}catch(const std::exception&e){append(e.what());}
#endif
}
void Controller::updateMetrics(QJsonObject d){auto s=d.value("stats").toObject().value("outbound").toObject();observations=d.value("observatory").toObject();auto month=QDate::currentDate().toString("yyyy-MM");auto bucket=usage.value(month).toObject();double u=0,v=0;double dt=metricsClock.isValid()?metricsClock.restart()/1000.0:0;if(!metricsClock.isValid())metricsClock.start();for(int i=0;i<links.size();++i){auto c=s.value(QString("mcat-route-%1").arg(i)).toObject();if(c.isEmpty())continue;auto k=hashLink(links[i]);auto a=c.value("uplink").toInteger(),b=c.value("downlink").toInteger();auto old=previous.value(k);auto du=a>=old.first?a-old.first:a,dv=b>=old.second?b-old.second:b;previous[k]={a,b};u+=du;v+=dv;bucket[k]=bucket.value(k).toDouble()+du+dv;}usage[month]=bucket;if(dt>0.01&&!s.isEmpty()){up=speed(u/dt);down=speed(v/dt);}save();emit changed();}
