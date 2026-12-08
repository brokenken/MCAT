#pragma once
#include "config.h"
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QNetworkAccessManager>
#include <QElapsedTimer>
#ifndef Q_OS_ANDROID
#include "windowssecurity.h"
#include "reconnectguard.h"
#endif

class Engine : public QObject
{
    Q_OBJECT
public:
    explicit Engine(QObject* parent = nullptr);
    ~Engine();
    enum State
    {
        Idle,
        Checking,
        Starting,
        Online,
        Degraded,
        Stopping
    };
    QString healthDetails() const { return healthSummary; }
    int probeLatencyMs() const { return st == Online ? lastProbeMs : -1; }
    State state() const { return st; }
    bool reconnectGuardActive() const
    {
#ifndef Q_OS_ANDROID
        return guard.active();
#else
        return false;
#endif
    }
#ifndef Q_OS_ANDROID
    QString releaseReconnectGuard();
#endif
    bool busy() const { return st != Idle; }
    QString localProxyPassword() const
    {
#ifndef Q_OS_ANDROID
        return opt.mode == "local" && st != Idle ? proxySecret : QString{};
#else
        return {};
#endif
    }
    void start(const QString& exe, const QStringList& links, const Options& opt);
    void stop();
    void probe();
    void diagnostics();
signals:
    void healthFailed();
    void status(QString text);
    void changed();
    void log(QString text);
    void ip(QString value);
    void metrics(QJsonObject value);
    void diagnostic(QString result);

private:
    void set(State s, const QString& text);
    void tick();
    void fail(const QString& message);
    void finish();
    void drain();
    void restore();
    QElapsedTimer startupClock, healthClock;
    int lastProbeMs = -1;
    bool exitIpPending = false;
    void refreshExitIp();
    void probeEndpoint(int endpoint, int session);
    QString healthSummary = "HTTPS: проверка ещё не выполнялась";
    void resetRequests();
#ifdef Q_OS_ANDROID
    bool syncAndroidProxy();
    void syncAndroidHealth();
    QString androidProxySecret, androidHealthSnapshot;
#endif
#ifndef Q_OS_ANDROID
    ReconnectGuard guard;
    CoreJob coreJob, validatorJob;
    QString proxySecret;
    int httpPort = 10809; // Windows session-specific HTTP inbound
    QProcess validator;
    QString validationFile;
    int validationIndex = 0;
    bool validationTimedOut = false;
    void validateNextProfile();
    void startCore();
#endif
    State st = Idle;
    QProcess proc;
    QTimer timer;
    QElapsedTimer deadline;
    QNetworkAccessManager proxied, local;
    QString exe, configFile, backup, logFile, stopError;
    Options opt;
    QStringList links;
    QByteArray tail, pendingLog;
    bool probeBusy = false, metricsBusy = false, proxyOwned = false, diagnosticBusy = false;
    int generation = 0, ticks = 0;
};
