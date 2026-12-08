#pragma once
#include "engine.h"
#include <QVariantList>
#include <QHash>
#include <QUrl>
#include <QList>

class QTcpSocket;
class QNetworkReply;
class RouteProbe;
class Controller : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString ip READ ip NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool online READ online NOTIFY changed)
    Q_PROPERTY(bool profileStorageLocked READ profileStorageLocked NOTIFY changed)
    Q_PROPERTY(QString healthDetails READ healthDetails NOTIFY changed)
    Q_PROPERTY(int probeLatencyMs READ probeLatencyMs NOTIFY changed)
    Q_PROPERTY(bool android READ android CONSTANT)
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY changed)
    Q_PROPERTY(QStringList names READ names NOTIFY changed)
    Q_PROPERTY(int selected READ selected WRITE select NOTIFY changed)
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY changed)
    Q_PROPERTY(QString xrayPath READ xrayPath WRITE setPath NOTIFY changed)
    Q_PROPERTY(QString localProxyPassword READ localProxyPassword NOTIFY changed)
    Q_PROPERTY(int mtu READ mtu WRITE setMtu NOTIFY changed)
    Q_PROPERTY(bool blockQuic READ blockQuic WRITE setQuic NOTIFY changed)
    Q_PROPERTY(bool strict READ strict WRITE setStrict NOTIFY changed)
    Q_PROPERTY(bool reconnectGuard READ reconnectGuard WRITE setReconnectGuard NOTIFY changed)
    Q_PROPERTY(bool reconnectGuardActive READ reconnectGuardActive NOTIFY changed)
    Q_PROPERTY(bool ipv4Dns READ ipv4Dns WRITE setIpv4Dns NOTIFY changed)
    Q_PROPERTY(bool autoRuSplit READ autoRuSplit WRITE setAutoRuSplit NOTIFY changed)
    Q_PROPERTY(bool checkingEndpoints READ checkingEndpoints NOTIFY changed)
    Q_PROPERTY(bool checkingRoutes READ checkingRoutes NOTIFY changed)
    Q_PROPERTY(int splitMode READ splitMode WRITE setSplitMode NOTIFY splitChanged)
    Q_PROPERTY(QStringList splitApps READ splitApps NOTIFY splitChanged)
    Q_PROPERTY(QString splitError READ splitError NOTIFY splitChanged)
    Q_PROPERTY(QString journal READ journal NOTIFY changed)
    Q_PROPERTY(QString speedDown READ speedDown NOTIFY changed)
    Q_PROPERTY(QString speedUp READ speedUp NOTIFY changed)
    Q_PROPERTY(bool autoReconnect READ autoReconnect WRITE setAutoReconnect NOTIFY changed)
    Q_PROPERTY(bool subscriptionActive READ subscriptionActive NOTIFY changed)
    Q_PROPERTY(bool subscriptionBusy READ subscriptionBusy NOTIFY changed)
    Q_PROPERTY(QString subscriptionStatus READ subscriptionStatus NOTIFY changed)
    Q_PROPERTY(QString duration READ duration NOTIFY durationChanged)
public:
    explicit Controller(QObject* p = nullptr);
    ~Controller();
    QString status() const { return message; }
    QString ip() const { return exitIp; }
    bool busy() const { return engine.busy() || reconnectTimer.isActive() || reconnectGuardActive(); }
    bool online() const { return engine.state() == Engine::Online; }
    bool profileStorageLocked() const { return storageLocked; }
    QString healthDetails() const { return engine.healthDetails(); }
    int probeLatencyMs() const { return engine.probeLatencyMs(); }
    bool android() const;
    QVariantList profiles() const;
    QStringList names() const;
    int selected() const { return opt.manual + 1; }
    QString mode() const { return opt.mode; }
    QString xrayPath() const { return exe; }
    QString localProxyPassword() const { return engine.localProxyPassword(); }
    int mtu() const { return opt.mtu; }
    bool blockQuic() const { return opt.blockQuic; }
    bool strict() const { return opt.strict; }
    bool reconnectGuard() const { return opt.reconnectGuard; }
    bool reconnectGuardActive() const { return engine.reconnectGuardActive(); }
    bool ipv4Dns() const { return opt.ipv4Dns; }
    QString journal() const { return logs; }
    QString speedDown() const { return down; }
    QString speedUp() const { return up; }
    QString duration() const;
    int splitMode() const { return static_cast<int>(opt.splitMode); }
    QStringList splitApps() const { return opt.splitApps; }
    QString splitError() const { return splitMessage; }
    bool autoReconnect() const { return opt.autoReconnect; }
    void setAutoReconnect(bool enabled);
    bool subscriptionActive() const { return !subscriptionUrl.isEmpty(); }
    bool subscriptionBusy() const { return subscriptionReply != nullptr; }
    QString subscriptionStatus() const { return subscriptionMessage; }
    Q_INVOKABLE void activateSubscription(QString url);
    Q_INVOKABLE void refreshSubscription();
    Q_INVOKABLE void removeSubscription();
    bool autoRuSplit() const { return opt.autoRuSplit; }
    bool checkingEndpoints() const { return !endpointSockets.isEmpty(); }
    void setAutoRuSplit(bool enabled);
    Q_INVOKABLE void checkEndpoints();
    bool checkingRoutes() const { return routeProbe != nullptr; }
    Q_INVOKABLE void checkRoutes(int index);
    Q_INVOKABLE void cancelRouteChecks();
    Q_INVOKABLE bool importClipboard();
    void setSplitMode(int mode);
    Q_INVOKABLE bool addSplitApp(QString app);
    Q_INVOKABLE void pickSplitExecutable(const QUrl& url);
    Q_INVOKABLE void pickXray(const QUrl& url);
    Q_INVOKABLE void removeSplitApp(int index);
    Q_INVOKABLE QVariantList installedApps() const;
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void probe();
    Q_INVOKABLE void diagnose();
    Q_INVOKABLE bool importLinks(QString);
    Q_INVOKABLE void remove(int);
    Q_INVOKABLE void move(int, int);
    Q_INVOKABLE void clearLog();
    Q_INVOKABLE void recoverProxy();
    void select(int);
    void setMode(QString);
    void setPath(QString);
    void setMtu(int);
    void setQuic(bool);
    void setStrict(bool);
    void setReconnectGuard(bool enabled);
    void setIpv4Dns(bool);
signals:
    void changed();
    void durationChanged();
    void splitChanged();
    void trafficSample(double downBytesPerSecond, double upBytesPerSecond);

private:
    bool checkSystemProxy();
    bool proxyPromptActive = false;
    void startConnection();
    void engineChanged();
    void scheduleReconnect();
    void requestSubscription(const QUrl& url);
    void applySubscription(const QStringList& profiles, const QString& url);
    void loadSubscription();
    void checkTileRequest();
#ifdef Q_OS_ANDROID
    void syncTileConfig();
    QByteArray tileConfigFingerprint;
#endif
    QNetworkAccessManager subscriptionNetwork;
    QNetworkReply* subscriptionReply = nullptr;
    QString subscriptionUrl, subscriptionMessage;
    QStringList managedLinks;
    QTimer reconnectTimer;
    bool desiredConnection = false, retrying = false, releasingGuard = false;
    int reconnectAttempts = 0, failedChecks = 0;
    bool storageLocked = false, usageDirty = false;
    QElapsedTimer stableOnlineClock, lastOnlineProbeClock, usageFlushClock;
    bool coreWasReady = false;
    bool networkDisconnected() const;
    void retryAfterDelay();
    QByteArray savedManualPayload;
    void cancelEndpointChecks();
    void finishEndpointCheck(QTcpSocket* socket, const QString& key, const QString& result);
    QHash<QString, QString> endpointHealth, routeHealth;
    RouteProbe* routeProbe = nullptr;
    QList<QTcpSocket*> endpointSockets;
    bool save();
    void append(QString);
    void updateMetrics(QJsonObject);
    Engine engine;
    Options opt;
    QStringList links;
    QString exe, message = "Отключено", exitIp = "—", logs, down = "—", up = "—";
    QTimer uiTimer;
    QElapsedTimer uptime, metricsClock;
    QHash<QString, QPair<qint64, qint64>> previous;
    QJsonObject observations, usage, settings;
    QString file, splitMessage;
};
