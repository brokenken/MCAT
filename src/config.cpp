#include "config.h"
#include <QUrl>
#include <QUrlQuery>
#include <QRegularExpression>
#include <QJsonDocument>
#include <QSaveFile>
#include <QFile>
#include <QDir>
#include <QStandardPaths>
#include <QCryptographicHash>
#include <stdexcept>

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
    p.network = get("type", get("network")).toLower();
    if (p.network == "websocket")
        p.network = "ws";
    if (p.network == "raw")
        p.network = "tcp";
    p.security = get("security").toLower();
    p.flow = get("flow");
    const bool cdn = (p.network == "ws" || p.network == "xhttp") && p.security == "tls" && p.flow.isEmpty();
    const bool reality =
        p.network == "tcp" && p.security == "reality" && (p.flow.isEmpty() || p.flow == "xtls-rprx-vision");
    require(cdn || reality, "Expected VLESS WS/XHTTP + TLS or TCP/RAW + REALITY (optional Vision)");
    p.encryption = get("encryption").trimmed();

    if (p.encryption.isEmpty() || p.encryption.toLower() == "none")
    {
        p.encryption = "none";
    }
    p.sni = get("sni", reality ? QString() : p.address);
    p.fp = get("fp", "chrome");
    if (p.fp.isEmpty())
        p.fp = "chrome";
    require(QRegularExpression("^[A-Za-z0-9_-]{2,32}$").match(p.fp).hasMatch(), "Invalid fingerprint");
    if (reality)
    {
        require(p.encryption == "none", "TCP REALITY requires encryption=none in MCAT");
        require(hostOk(p.sni) && !p.sni.contains(':') && !p.sni.contains('_'), "REALITY requires a valid explicit SNI");
        require(get("headerType", "none") == "none", "TCP REALITY HTTP obfuscation is not supported");
        p.publicKey = get("pbk");
        require(QRegularExpression(R"(\A[A-Za-z0-9_-]{43}\z)").match(p.publicKey).hasMatch(),
                "Invalid REALITY public key (pbk)");
        p.shortId = get("sid");
        require(QRegularExpression(R"(\A(?:[0-9a-fA-F]{2}){0,8}\z)").match(p.shortId).hasMatch(),
                "Invalid REALITY short ID (sid)");
        p.spiderX = get("spx", "/");
        if (p.spiderX.isEmpty())
            p.spiderX = "/";
        require(p.spiderX.startsWith('/') && !p.spiderX.contains('\r') && !p.spiderX.contains('\n'),
                "Invalid REALITY SpiderX");
        // support-x25519mlkem768 is a share-link capability hint, not a
        // realitySettings field. The selected Xray core handles key exchange.
        return p;
    }
    p.host = get("host", p.sni);
    if (p.host.isEmpty())
        p.host = p.sni;
    require(hostOk(p.sni) && hostOk(p.host), "Invalid SNI / Host");
    p.path = get("path", "/");
    if (!p.path.startsWith('/'))
        p.path.prepend('/');
    require(!p.path.contains('\r') && !p.path.contains('\n'), "Invalid transport path");
    if (p.network == "xhttp")
    {
        QJsonObject extra;
        const auto extraText = get("extra");
        if (!extraText.isEmpty())
        {
            QJsonParseError error;
            const auto document = QJsonDocument::fromJson(extraText.toUtf8(), &error);
            require(error.error == QJsonParseError::NoError && document.isObject(), "Invalid XHTTP extra JSON");
            extra = document.object();
        }
        const auto mode = get("mode", extra.value("mode").toString("auto"));
        require(mode == "auto" || mode == "packet-up" || mode == "stream-up" || mode == "stream-one",
                "Invalid XHTTP mode");
        p.xhttpSettings = QJsonObject{{"host", p.host}, {"path", p.path}, {"mode", mode}};
        const auto padding = get("x_padding_bytes");
        if (!padding.isEmpty())
            extra["xPaddingBytes"] = padding;
        for (const auto key : {"host", "path", "mode", "extra"})
            extra.remove(key);
        if (!extra.isEmpty())
            p.xhttpSettings["extra"] = extra;
    }
    // XHTTP chooses its HTTP version from ALPN; multiple values do not
    // implement a fallback to HTTP/1.1 in Xray.
    const auto explicitAlpn = get("alpn").trimmed();
    if (!explicitAlpn.isEmpty())
    {
        for (auto value : explicitAlpn.split(','))
        {
            value = value.trimmed().toLower();
            require(value == "h2" || value == "http/1.1" || value == "h3", "Unsupported ALPN");
            if (!p.alpn.contains(value))
                p.alpn.append(value);
        }
        require(p.network != "ws" || p.alpn == QStringList{"http/1.1"}, "WebSocket requires HTTP/1.1 ALPN");
    }
    else
    {
        p.alpn = p.network == "ws" ? QStringList{"http/1.1"} : QStringList{"h2", "http/1.1"};
    }
    return p;
}
QStringList mergeProfileLinks(const QStringList& existing, const QString& input)
{
    require(!input.trimmed().isEmpty(), "Буфер обмена пуст");
    auto next = existing;
    for (auto line : input.split('\n'))
    {
        line = line.trimmed();
        if (line.isEmpty())
            continue;
        parseProfile(line);
        if (!next.contains(line))
            next.append(line);
    }
    require(next.size() <= 30, "Maximum 30 profiles");
    return next;
}
int reconnectDelaySeconds(int attempt) { return qMin(60, 2 << qBound(0, attempt, 5)); }
QStringList parseSubscription(const QByteArray& payload)
{
    require(payload.size() <= 256 * 1024, "Subscription too large");
    auto raw = payload.trimmed();
    if (raw.startsWith("\xef\xbb\xbf"))
        raw.remove(0, 3);
    if (!raw.startsWith("vless://"))
    {
        raw.replace("\r", "");
        raw.replace("\n", "");
        raw.replace(" ", "");
        raw.replace("\t", "");
        auto decoded = QByteArray::fromBase64Encoding(raw, QByteArray::AbortOnBase64DecodingErrors);
        if (!decoded)
            decoded = QByteArray::fromBase64Encoding(
                raw, QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
        require(bool(decoded), "Invalid subscription encoding");
        raw = decoded.decoded;
    }
    auto result = mergeProfileLinks({}, QString::fromUtf8(raw));
    require(!result.isEmpty(), "Empty subscription");
    return result;
}
QJsonObject makeConfig(const QStringList& links, const Options& opt)
{
    require(links.size() > 0 && links.size() <= 30, "Import 1 to 30 profiles");
    require(opt.manual >= -1 && opt.manual < links.size(), "Invalid manual route");
    require(opt.mode == "local" || opt.mode == "system" || opt.mode == "tun", "Invalid mode");
    require(opt.mtu >= 1280 && opt.mtu <= 9000, "MTU must be 1280..9000");
    const auto splitApps = splitApplications(opt);
    bool tun = opt.mode == "tun";
    QJsonArray out, in, rules;
    QJsonArray tags{"mcat-http", "mcat-socks"};
    for (int i = 0; i < links.size(); ++i)
    {
        // In manual mode an unrelated, even syntactically invalid profile
        // must not prevent the selected route from starting. Keep original tags
        // so the controller's per-profile metrics remain correctly associated.
        if (opt.manual >= 0 && i != opt.manual)
            continue;
        if (opt.manual < 0 && opt.excludedRoutes.contains(i))
            continue;
        const auto profile = parseProfile(links[i]);
        QJsonObject stream{{"network", profile.network}, {"security", profile.security}};
        QJsonObject settings{{"address", profile.address},
                   {"port", profile.port},
                   {"id", profile.uuid},
                   {"encryption", profile.encryption}};
        if (profile.security == "reality")
        {
            if (!profile.flow.isEmpty())
                settings["flow"] = profile.flow;
            stream["realitySettings"] = QJsonObject{{"serverName", profile.sni},
                                          {"fingerprint", profile.fp},
                                          {"password", profile.publicKey},
                                          {"shortId", profile.shortId},
                                          {"spiderX", profile.spiderX}};
        }
        else
        {
            QJsonObject tls{{"serverName", profile.sni}, {"fingerprint", profile.fp}, {"allowInsecure", false}};
            tls["alpn"] = QJsonArray::fromStringList(profile.alpn);
            if (profile.network == "xhttp")
                stream["xhttpSettings"] = profile.xhttpSettings;
            else
                stream["wsSettings"] = QJsonObject{{"path", profile.path}, {"host", profile.host}};
            stream["tlsSettings"] = tls;
        }
        QJsonObject outbound{{"tag", QString("mcat-route-%1").arg(i)},
                   {"protocol", "vless"},
                   {"settings", settings},
                   {"streamSettings", stream}};
        if (profile.security == "reality")
            outbound["mux"] = QJsonObject{{"enabled", false}};
        out.append(outbound);
    }
    require(!out.isEmpty(), "No valid VPN profiles");
    if (tun)
        out.append(QJsonObject{{"tag", "mcat-dns"}, {"protocol", "dns"}, {"settings", QJsonObject{}}});
    out.append(QJsonObject{{"tag", "mcat-block"}, {"protocol", "blackhole"}});
    in.append(QJsonObject{{"tag", "mcat-http"}, {"listen", "127.0.0.1"}, {"port", 10809}, {"protocol", "http"}});
    in.append(QJsonObject{{"tag", "mcat-socks"},
                {"listen", "127.0.0.1"},
                {"port", 10808},
                {"protocol", "socks"},
                {"settings", QJsonObject{{"auth", "noauth"}, {"udp", true}}}});
    auto route = [&](QJsonObject r)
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
        in.append(QJsonObject{{"tag", "mcat-tun"},
                    {"protocol", "tun"},
                    {"settings",
                     QJsonObject{{"name", "MCAT-TUN"},
                       {"desc", "MCAT"},
                       {"mtu", opt.mtu},
                       {"gateway", QJsonArray{"172.29.100.1/30", "fd43:4d43:4154::1/64"}},
                       {"dns", QJsonArray{"1.1.1.1", "9.9.9.9"}},
                       {"autoSystemRoutingTable", QJsonArray{"0.0.0.0/0", "::/0"}},
                       {"autoOutboundsInterface", "auto"},
                       {"autoSystemWfpBlockLeak",
                        opt.strict ? QJsonArray{"allexceptlan", "misconfigtun"} : QJsonArray{"dns", "misconfigtun"}}}}});
        rules.append(QJsonObject{{"type", "field"},
                       {"inboundTag", QJsonArray{"mcat-tun"}},
                       {"network", "tcp,udp"},
                       {"port", "53"},
                       {"outboundTag", "mcat-dns"}});
        route(QJsonObject{{"type", "field"}, {"inboundTag", QJsonArray{"mcat-dns-upstream"}}});
    }
    const QJsonObject quicRule{{"type", "field"},
                     {"inboundTag", QJsonArray{"mcat-tun"}},
                     {"network", "udp"},
                     {"port", "443"},
                     {"outboundTag", "mcat-block"}};
    // Explicit, bundled domain rules: no external geoip/geosite files required.
    // DNS interception stays first. Domain matching must precede the VPN
    // catch-all and the manual application include rule. Unknown hosts use VPN.
    const bool processSplit = !opt.android && !splitApps.isEmpty();
    if (opt.autoRuSplit || processSplit)
        out.append(QJsonObject{{"tag", "mcat-direct"}, {"protocol", "freedom"}});
    if (opt.autoRuSplit)
    {
        const QJsonArray ruDomains{"domain:ru",         "domain:su",          "domain:xn--p1ai",        "domain:vk.com",
                          "domain:vk.me",      "domain:userapi.com", "domain:vkuseraudio.net", "domain:vkuserlive.net",
                          "domain:yandex.com", "domain:yandex.net",  "domain:yastatic.net"};
        rules.append(QJsonObject{{"type", "field"}, {"inboundTag", tags}, {"domain", ruDomains}, {"outboundTag", "mcat-direct"}});
        // TUN normally carries IP destinations. Sniff only for routing; retain
        // the original address. Also cover SOCKS requests sent as IP addresses.
        for (int j = 0; j < in.size(); ++j)
        {
            auto inbound = in.at(j).toObject();
            inbound["sniffing"] = QJsonObject{{"enabled", true}, {"destOverride", QJsonArray{"http", "tls", "quic"}}, {"routeOnly", true}};
            in.replace(j, inbound);
        }
    }
    // Manual process rules are Windows TUN only; Android uses VpnService.
    // Non-RU HTTP/SOCKS and diagnostics always use the selected VPN route.
    if (processSplit)
    {
        const bool include = opt.splitMode == SplitMode::Include;
        QJsonObject processRule{{"type", "field"}, {"inboundTag", QJsonArray{"mcat-tun"}}, {"process", QJsonArray::fromStringList(splitApps)}};
        if (include)
        {
            if (opt.blockQuic)
            {
                QJsonObject selectiveQuic = quicRule;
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
            rules.append(QJsonObject{{"type", "field"}, {"inboundTag", QJsonArray{"mcat-tun"}}, {"outboundTag", "mcat-direct"}});
    }
    if (tun && opt.blockQuic && (opt.android || splitApps.isEmpty() || opt.splitMode == SplitMode::Exclude))
        rules.append(quicRule);
    route(QJsonObject{{"type", "field"}, {"inboundTag", tags}});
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
    rules.append(QJsonObject{{"type", "field"}, {"network", "tcp,udp"}, {"outboundTag", "mcat-block"}});
    QJsonObject c{{"log", QJsonObject{{"loglevel", opt.logLevel}}},
        {"inbounds", in},
        {"outbounds", out},
        {"routing",
         QJsonObject{{"domainStrategy", "AsIs"},
           {"rules", rules},
           {"balancers",
            QJsonArray{QJsonObject{{"tag", "mcat-auto"},
                {"selector", QJsonArray{"mcat-route-"}},
                {"fallbackTag", "mcat-block"},
                {"strategy", QJsonObject{{"type", "leastPing"}}}}}}}},
        {"observatory",
         QJsonObject{{"subjectSelector", QJsonArray{"mcat-route-"}},
           {"probeUrl", "https://www.gstatic.com/generate_204"},
           {"probeInterval", "30s"},
           {"enableConcurrency", true}}},
        {"stats", QJsonObject{}},
        {"policy", QJsonObject{{"system", QJsonObject{{"statsOutboundUplink", true}, {"statsOutboundDownlink", true}}}}},
        {"metrics", QJsonObject{{"listen", "127.0.0.1:11090"}}}};
    if (opt.manual >= 0)
    {
        auto routing = c.value("routing").toObject();
        routing.remove("balancers");
        c["routing"] = routing;
        c.remove("observatory");
    }
    if (tun)
        c["dns"] = QJsonObject{{"tag", "mcat-dns-upstream"},
                     {"servers", QJsonArray{"tcp://1.1.1.1:53", "tcp://8.8.8.8:53"}},
                     {"queryStrategy", opt.ipv4Dns ? "UseIPv4" : "UseIP"}};
    return c;
}
QJsonObject makeProbeConfig(const QString& link, int port)
{
    require(port >= 0 && port <= 65535, "Invalid probe port");
    Options options;
    options.mode = "local";
    options.manual = 0;
    const auto full = makeConfig({link}, options);
    // One VPN outbound only. No freedom, balancer, TUN or system proxy.
    QJsonObject config{{"log", QJsonObject{{"loglevel", "warning"}}}, {"outbounds", QJsonArray{full.value("outbounds").toArray().at(0)}}};
    if (port != 0)
        config["inbounds"] = QJsonArray{QJsonObject{{"tag", "mcat-probe"}, {"protocol", "http"}, {"listen", "127.0.0.1"}, {"port", port}}};
    return config;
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
