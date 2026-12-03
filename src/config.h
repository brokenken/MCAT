#pragma once
#include <QString>
#include <QStringList>
#include <QSet>
#include <QJsonObject>
#include <QJsonArray>
struct Profile { QString name, address, uuid, encryption, sni, host, path, fp, network, security, flow, publicKey, shortId, spiderX; QJsonObject xhttpSettings; QStringList alpn; int port=443; };
enum class SplitMode { Off, Exclude, Include };

struct Options { QString mode="tun"; int manual=-1, mtu=1400; bool android=false, strict=false, blockQuic=false, ipv4Dns=false, autoRuSplit=false; QString logLevel="warning"; SplitMode splitMode=SplitMode::Off; QStringList splitApps; QSet<int> excludedRoutes; };
QString normalizeSplitApp(QString app, bool android);
QStringList splitApplications(const Options &options);
Profile parseProfile(const QString &link);
QStringList mergeProfileLinks(const QStringList &existing, const QString &input);
QJsonObject makeConfig(const QStringList &links, const Options &opt);
QJsonObject makeProbeConfig(const QString &link, int port=0);
QJsonObject readJson(const QString &path);
void writeJson(const QString &path, const QJsonObject &data);
QString dataPath();
QString hashLink(const QString &link);
