#include "config.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>
#include <stdexcept>
using O = QJsonObject;
using A = QJsonArray;
static void require(bool ok, const char* msg)
{
    if (!ok)
        throw std::runtime_error(msg);
}
QString normalizeSplitApp(QString app, bool android)
{
    app = app.trimmed();
    if (android)
    {
        static const QRegularExpression package(R"(\A[A-Za-z][A-Za-z0-9_]*(\.[A-Za-z][A-Za-z0-9_]*)*\z)");
        require(package.match(app).hasMatch(), "Укажите имя пакета Android, например com.android.chrome.");
    }
    else
    {
        app.replace('\\', '/');
        static const QRegularExpression executable(
            R"(\A(?:[A-Za-z]:/(?:[^/<>:"|?*\p{Cc}]+/)*)?[^/<>:"|?*\p{Cc}]+\.exe\z)",
            QRegularExpression::CaseInsensitiveOption);
        require(executable.match(app).hasMatch(), "Укажите имя EXE или абсолютный путь на диске.");
        app = QDir::cleanPath(app);
    }
    return app;
}

QStringList splitApplications(const Options& options)
{
    if (options.splitMode == SplitMode::Off || options.mode != "tun")
        return {};
    QStringList apps;
    for (const auto& entry : options.splitApps)
    {
        QString app = normalizeSplitApp(entry, options.android);
        if (!options.android && !app.contains('/'))
            app.chop(4); // Xray's process-name matcher strips .exe.
        require(!app.isEmpty(), "Пустое имя процесса.");
        if (!apps.contains(app))
            apps.append(app);
    }
    require(!apps.isEmpty(), "Выберите приложения для раздельного туннелирования.");
    return apps;
}
Profile parseProfile(const QString& link)
{
    QUrl u(link.trimmed(), QUrl::StrictMode);
    QUrlQuery q(u);
    auto get = [&](const QString& k, const QString& d = QString())
    {
        auto all = q.allQueryItemValues(k, QUrl::FullyDecoded);
        return all.isEmpty() ? d : all.last();
    };
    auto hostOk = [](const QString& s)
    { return QRegularExpression("^[A-Za-z0-9_.:-]+$").match(s).hasMatch() && !s.startsWith('.'); };
    Profile p;
    p.address = u.host();
    p.port = u.port(443);
    p.uuid = u.userName(QUrl::FullyDecoded);
    p.name = u.fragment(QUrl::FullyDecoded).left(80);
    if (p.name.isEmpty())
        p.name = p.address;
    require(u.isValid() && u.scheme() == "vless" && hostOk(p.address) && p.port > 0 && p.port <= 65535,
            "Invalid VLESS URL / port");
    require(QRegularExpression("^[0-9a-fA-F]{8}(-[0-9a-fA-F]{4}){3}-[0-9a-fA-F]{12}$").match(p.uuid).hasMatch(),
            "Invalid UUID");
    auto net = get("type", get("network")).toLower();
    require((net == "ws" || net == "websocket") && get("security").toLower() == "tls" && get("flow").isEmpty(),
            "Expected VLESS + WS + TLS without flow");
    p.encryption = get("encryption");
    require(!p.encryption.isEmpty() && p.encryption.toLower() != "none", "VLESS Encryption is required");
    p.sni = get("sni", p.address);
    p.host = get("host", p.sni);
    if (p.host.isEmpty())
        p.host = p.sni;
    require(hostOk(p.sni) && hostOk(p.host), "Invalid SNI / Host");
    p.path = get("path", "/");
    if (!p.path.startsWith('/'))
        p.path.prepend('/');
    require(!p.path.contains('\r') && !p.path.contains('\n'), "Invalid WS path");
    p.fp = get("fp", "chrome");
    if (p.fp.isEmpty())
        p.fp = "chrome";
    require(QRegularExpression("^[A-Za-z0-9_-]{2,32}$").match(p.fp).hasMatch(), "Invalid fingerprint");
    return p;
}
QJsonObject makeConfig(const QStringList& links, const Options& opt)
{
    require(links.size() > 0 && links.size() <= 30, "Import 1 to 30 profiles");
    require(opt.manual >= -1 && opt.manual < links.size(), "Invalid manual route");
    require(opt.mtu >= 1280 && opt.mtu <= 9000, "MTU must be 1280..9000");
    const auto splitApps = splitApplications(opt);
    bool tun = opt.mode == "tun";
    A out, in, rules;
    A tags{"mcat-http", "mcat-socks"};
    for (int i = 0; i < links.size(); ++i)
    {
        auto p = parseProfile(links[i]);
        out.append(
            O{{"tag", QString("mcat-route-%1").arg(i)},
              {"protocol", "vless"},
              {"settings", O{{"address", p.address}, {"port", p.port}, {"id", p.uuid}, {"encryption", p.encryption}}},
              {"streamSettings",
               O{{"network", "ws"},
                 {"security", "tls"},
                 {"tlsSettings",
                  O{{"serverName", p.sni}, {"fingerprint", p.fp}, {"alpn", A{"http/1.1"}}, {"allowInsecure", false}}},
                 {"wsSettings", O{{"path", p.path}, {"host", p.host}}}}}});
    }
    if (tun)
        out.append(O{{"tag", "mcat-dns"}, {"protocol", "dns"}, {"settings", O{}}});
    out.append(O{{"tag", "mcat-block"}, {"protocol", "blackhole"}});
    in.append(O{{"tag", "mcat-http"}, {"listen", "127.0.0.1"}, {"port", 10809}, {"protocol", "http"}});
    in.append(O{{"tag", "mcat-socks"},
                {"listen", "127.0.0.1"},
                {"port", 10808},
                {"protocol", "socks"},
                {"settings", O{{"auth", "noauth"}, {"udp", true}}}});
    auto route = [&](O r)
    {
        if (opt.manual < 0)
            r["balancerTag"] = "mcat-auto";
        else
            r["outboundTag"] = QString("mcat-route-%1").arg(opt.manual);
        rules.append(r);
    };
    if (tun)
    {
        tags.append("mcat-tun");
        in.append(O{{"tag", "mcat-tun"},
                    {"protocol", "tun"},
                    {"settings",
                     O{{"name", "MCAT-TUN"},
                       {"desc", "MCAT"},
                       {"mtu", opt.mtu},
                       {"gateway", A{"172.29.100.1/30", "fd43:4d43:4154::1/64"}},
                       {"dns", A{"1.1.1.1", "9.9.9.9"}},
                       {"autoSystemRoutingTable", A{"0.0.0.0/0", "::/0"}},
                       {"autoOutboundsInterface", "auto"},
                       {"autoSystemWfpBlockLeak",
                        opt.strict ? A{"allexceptlan", "misconfigtun"} : A{"dns", "misconfigtun"}}}}});
        rules.append(O{{"type", "field"},
                       {"inboundTag", A{"mcat-tun"}},
                       {"network", "tcp,udp"},
                       {"port", "53"},
                       {"outboundTag", "mcat-dns"}});
        route(O{{"type", "field"}, {"inboundTag", A{"mcat-dns-upstream"}}});
    }
    const O quicRule{{"type", "field"},
                     {"inboundTag", A{"mcat-tun"}},
                     {"network", "udp"},
                     {"port", "443"},
                     {"outboundTag", "mcat-block"}};
    // Keep DNS interception ahead of process routing on Windows. Local
    // HTTP/SOCKS and the CDN diagnostics always use the selected VPN route.
    if (!opt.android && !splitApps.isEmpty())
    {
        const bool include = opt.splitMode == SplitMode::Include;
        out.append(O{{"tag", "mcat-direct"}, {"protocol", "freedom"}});
        O processRule{{"type", "field"}, {"inboundTag", A{"mcat-tun"}}, {"process", A::fromStringList(splitApps)}};
        if (include)
        {
            if (opt.blockQuic)
            {
                O selectiveQuic = quicRule;
                selectiveQuic["process"] = processRule["process"];
                rules.append(selectiveQuic);
            }
            route(processRule);
        }
        else
        {
            processRule["outboundTag"] = "mcat-direct";
            rules.append(processRule);
        }
        if (include)
            rules.append(O{{"type", "field"}, {"inboundTag", A{"mcat-tun"}}, {"outboundTag", "mcat-direct"}});
    }
    if (tun && opt.blockQuic && (opt.android || splitApps.isEmpty() || opt.splitMode == SplitMode::Exclude))
        rules.append(quicRule);
    route(O{{"type", "field"}, {"inboundTag", tags}});
    if (tun && opt.android)
    {
        auto v = in.at(2).toObject();
        auto t = v.value("settings").toObject();
        for (auto k : {"autoSystemRoutingTable", "autoOutboundsInterface", "autoSystemWfpBlockLeak", "dns", "desc"})
            t.remove(k);
        v["settings"] = t;
        in.replace(2, v);
    }
    // Unknown inbound tags must not default to the first CDN.
    rules.append(O{{"type", "field"}, {"network", "tcp,udp"}, {"outboundTag", "mcat-block"}});
    O c{{"log", O{{"loglevel", opt.logLevel}}},
        {"inbounds", in},
        {"outbounds", out},
        {"routing",
         O{{"domainStrategy", "AsIs"},
           {"rules", rules},
           {"balancers",
            A{O{{"tag", "mcat-auto"},
                {"selector", A{"mcat-route-"}},
                {"fallbackTag", "mcat-route-0"},
                {"strategy", O{{"type", "leastPing"}}}}}}}},
        {"observatory",
         O{{"subjectSelector", A{"mcat-route-"}},
           {"probeUrl", "https://www.gstatic.com/generate_204"},
           {"probeInterval", "30s"},
           {"enableConcurrency", true}}},
        {"stats", O{}},
        {"policy", O{{"system", O{{"statsOutboundUplink", true}, {"statsOutboundDownlink", true}}}}},
        {"metrics", O{{"listen", "127.0.0.1:11090"}}}};
    if (tun)
        c["dns"] = O{{"tag", "mcat-dns-upstream"},
                     {"servers", A{"https://1.1.1.1/dns-query", "https://8.8.8.8/dns-query"}},
                     {"queryStrategy", opt.ipv4Dns ? "UseIPv4" : "UseIP"}};
    return c;
}
QJsonObject readJson(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QJsonParseError e;
    auto d = QJsonDocument::fromJson(f.readAll(), &e);
    require(e.error == QJsonParseError::NoError && d.isObject(), "Invalid JSON file");
    return d.object();
}
void writeJson(const QString& path, const QJsonObject& d)
{
    QSaveFile f(path);
    auto b = QJsonDocument(d).toJson();
    require(f.open(QIODevice::WriteOnly) && f.write(b) == b.size() && f.commit(), "Cannot save JSON");
}
QString dataPath()
{
#ifdef Q_OS_ANDROID
    auto p = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
#else
    auto p = qEnvironmentVariable("LOCALAPPDATA");
    if (p.isEmpty())
        p = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    p += "/MCAT";
#endif
    QDir().mkpath(p);
    return p;
}
QString hashLink(const QString& l)
{
    return QString::fromLatin1(QCryptographicHash::hash(l.toUtf8(), QCryptographicHash::Sha256).toHex());
}
