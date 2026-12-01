#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
struct Profile
{
    QString name, address, uuid, encryption, sni, host, path, fp;
    int port = 443;
};
enum class SplitMode
{
    Off,
    Exclude,
    Include
};

struct Options
{
    QString mode = "tun";
    int manual = -1, mtu = 1400;
    bool android = false, strict = false, blockQuic = false, ipv4Dns = false;
    QString logLevel = "warning";
    SplitMode splitMode = SplitMode::Off;
    QStringList splitApps;
};
QString normalizeSplitApp(QString app, bool android);
QStringList splitApplications(const Options& options);
Profile parseProfile(const QString& link);
QJsonObject makeConfig(const QStringList& links, const Options& opt);
QJsonObject readJson(const QString& path);
void writeJson(const QString& path, const QJsonObject& data);
QString dataPath();
QString hashLink(const QString& link);
