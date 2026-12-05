#include "runtimepolicy.h"
#include <QRandomGenerator>
#include <QTcpSocket>
#include <QHostAddress>
#include <QNetworkProxy>
#include <QRegularExpression>
#include <stdexcept>

namespace
{
    using O = QJsonObject;
    using A = QJsonArray;
    void require(bool ok, const char* message)
    {
        if (!ok)
            throw std::runtime_error(message);
    }
    A accounts(const QString& secret)
    {
        static const QRegularExpression hex("\\A[0-9a-f]{64}\\z");
        require(hex.match(secret).hasMatch(), "Invalid session proxy credential");
        return A{O{{"user", "mcat"}, {"pass", secret}}};
    }
} // namespace
// Only loopback, and never resolve/connect through an existing proxy.
int availableLoopbackPort(int preferred)
{
    if (preferred < 0 || preferred > 65535)
        return 0;
    QTcpSocket reservation;
    reservation.setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
    if (!reservation.bind(QHostAddress::LocalHost, quint16(preferred), QAbstractSocket::DontShareAddress))
        return 0;
    return int(reservation.localPort());
}
QString newProxySecret()
{
    QByteArray bytes(32, '\0');
    for (int i = 0; i < bytes.size(); i += 4)
    {
        const quint32 n = QRandomGenerator::system()->generate();
        for (int j = 0; j < 4; ++j)
            bytes[i + j] = char(n >> (8 * j));
    }
    return QString::fromLatin1(bytes.toHex());
}
QJsonObject windowsRuntimeConfig(QJsonObject config, const Options& opt, const QString& secret, int httpPort)
{
    require(httpPort > 0 && httpPort <= 65535, "Invalid HTTP port");
    const bool tun = opt.mode == "tun", local = opt.mode == "local", system = opt.mode == "system";
    require(tun || local || system, "Invalid Windows runtime mode");
    require(!tun || !opt.strict || (opt.splitMode == SplitMode::Off && !opt.autoRuSplit),
            "Strict TUN requires split tunneling and direct domain routing to be disabled");
    const auto auth = accounts(secret);
    A in, rules, out;
    int http = 0, socks = 0, tunCount = 0, blocks = 0;
    for (const auto& value : config.value("inbounds").toArray())
    {
        auto item = value.toObject();
        const auto tag = item.value("tag").toString();
        if (tag == "mcat-http" && item.value("protocol") == "http")
        {
            ++http;
            item["listen"] = "127.0.0.1";
            item["port"] = httpPort;
            item["settings"] = system ? O{} : O{{"accounts", auth}};
        }
        else if (tag == "mcat-socks" && item.value("protocol") == "socks")
        {
            ++socks;
            if (!local)
                continue;
            item["listen"] = "127.0.0.1";
            item["port"] = 10808;
            item["settings"] = O{{"auth", "password"}, {"accounts", auth}, {"udp", false}};
        }
        else if (tag == "mcat-tun" && item.value("protocol") == "tun" && tun)
        {
            ++tunCount;
        }
        else
            throw std::runtime_error("Unexpected Windows inbound");
        in.append(item);
    }
    require(http == 1 && socks == 1 && tunCount == (tun ? 1 : 0), "Invalid inbound template");
    // Xray's implicit/default route is the first outbound, not the last rule.
    const auto previousOut = config.value("outbounds").toArray();
    for (const auto& value : previousOut)
    {
        const auto item = value.toObject();
        if (item.value("tag") == "mcat-block")
        {
            require(item.value("protocol") == "blackhole", "Invalid blocking outbound");
            out.append(item);
            ++blocks;
        }
        if (tun && opt.strict)
            require(item.value("protocol") != "freedom", "Direct outbound in strict TUN");
    }
    require(blocks == 1, "Missing or duplicate blocking outbound");
    for (const auto& value : previousOut)
        if (value.toObject().value("tag") != "mcat-block")
            out.append(value);
    auto routing = config.value("routing").toObject();
    bool upstream = false;
    for (const auto& value : routing.value("rules").toArray())
    {
        auto rule = value.toObject();
        if (!rule.contains("inboundTag"))
        {
            require(rule.value("outboundTag") == "mcat-block" && !rule.contains("balancerTag"),
                    "Unscoped non-blocking rule");
            continue;
        }
        A tags;
        for (const auto& tag : rule.value("inboundTag").toArray())
        {
            if (tag == "mcat-socks" && !local)
                continue;
            // Internal health checks must never follow domain/process bypass rules.
            if (rule.value("outboundTag") == "mcat-direct" && tag == "mcat-http" && tun)
                continue;
            tags.append(tag);
        }
        if (tags.isEmpty())
            continue;
        rule["inboundTag"] = tags;
        rules.append(rule);
        if (tags.contains("mcat-dns-upstream"))
        {
            upstream = true;
            if (tun && opt.strict)
                rules.append(O{{"type", "field"},
                               {"inboundTag", A{"mcat-tun"}},
                               {"network", "udp"},
                               {"outboundTag", "mcat-block"}});
        }
    }
    require(!tun || upstream, "Missing routed DNS upstream");
    rules.append(O{{"type", "field"}, {"network", "tcp,udp"}, {"outboundTag", "mcat-block"}});
    routing["rules"] = rules;
    config["routing"] = routing;
    config["inbounds"] = in;
    config["outbounds"] = out;
    config.remove("metrics");
    config.remove("api");
    config.remove("stats");
    config.remove("policy");
    config["log"] = O{{"loglevel", "warning"}, {"access", "none"}};
    if (tun && opt.strict)
    {
        // Non-local DoH enters the routing engine using mcat-dns-upstream.
        auto dns = config.value("dns").toObject();
        dns["servers"] = A{"https://1.1.1.1/dns-query", "https://8.8.8.8/dns-query"};
        config["dns"] = dns;
    }
    return config;
}
QJsonObject authenticatedProbeConfig(const QString& link, int port, const QString& secret)
{
    require(port > 0, "Invalid probe port");
    auto config = makeProbeConfig(link, port);
    auto in = config.value("inbounds").toArray();
    auto http = in.at(0).toObject();
    http["settings"] = O{{"accounts", accounts(secret)}};
    in.replace(0, http);
    config["inbounds"] = in;
    config["log"] = O{{"loglevel", "warning"}, {"access", "none"}};
    return config;
}
