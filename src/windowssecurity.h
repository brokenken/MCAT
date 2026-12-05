#pragma once
#include <QString>
#include <QJsonObject>
#include <QProcess>

bool trustedBundledCore(const QString& executable);
bool protectedInstallLocation();
bool ownedLoopbackListener(const QProcess& process, int port);
void removeLegacyCoreConfigs();

class CoreJob
{
public:
    CoreJob() = default;
    ~CoreJob();
    CoreJob(const CoreJob&) = delete;
    CoreJob& operator=(const CoreJob&) = delete;
    bool attach(QProcess& process);

private:
    void* handle = nullptr;
};
bool startCoreJson(QProcess& process, CoreJob& job, const QJsonObject& config, bool validate = false);
