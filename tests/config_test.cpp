#include "config.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <iostream>
#include <stdexcept>

static void check(bool b)
{
    if (!b)
        throw std::runtime_error("test assertion failed");
}
static void checkSplitRouting(const QString& link)
{
    Options options;
    options.manual = 0;
    options.blockQuic = true;
    options.splitMode = SplitMode::Exclude;
    options.splitApps = {"chrome.exe", "C:\\Program Files\\Test\\Test.exe", "chrome.exe"};

    auto config = makeConfig({link}, options);
    auto rules = config["routing"].toObject()["rules"].toArray();
    const auto exclusion = rules.at(2).toObject();
    check(exclusion["inboundTag"].toArray() == QJsonArray{"mcat-tun"});
    check(exclusion["process"].toArray() == QJsonArray({"chrome", "C:/Program Files/Test/Test.exe"}));
    check(exclusion["outboundTag"].toString() == "mcat-direct");
    check(rules.at(3).toObject()["outboundTag"].toString() == "mcat-block");

    options.splitMode = SplitMode::Include;
    options.manual = -1;
    config = makeConfig({link}, options);
    rules = config["routing"].toObject()["rules"].toArray();
    check(rules.at(2).toObject()["process"] == exclusion["process"]);
    check(rules.at(2).toObject()["outboundTag"].toString() == "mcat-block");
    check(rules.at(3).toObject()["balancerTag"].toString() == "mcat-auto");
    check(rules.at(4).toObject()["outboundTag"].toString() == "mcat-direct");
    check(rules.at(5).toObject()["balancerTag"].toString() == "mcat-auto");
    check(rules.at(2).toObject()["inboundTag"].toArray() == QJsonArray{"mcat-tun"});

    options.android = true;
    options.splitApps = {"com.android.chrome"};
    config = makeConfig({link}, options);
    check(!QJsonDocument(config).toJson().contains("mcat-direct"));
    check(splitApplications(options) == QStringList{"com.android.chrome"});
    options.splitApps.clear();
    bool rejected = false;
    try
    {
        makeConfig({link}, options);
    }
    catch (const std::runtime_error&)
    {
        rejected = true;
    }
    check(rejected);
    options.android = false;
    options.mode = "system";
    check(!QJsonDocument(makeConfig({link}, options)).toJson().contains("mcat-direct"));
}
static void checkAutoRuSplit(const QString& link)
{
    for (const auto& mode : QStringList{"local", "system", "tun"})
    {
        for (bool android : {false, true})
        {
            if (android && mode != "tun")
                continue;
            for (int manual : {-1, 0})
            {
                for (auto split : {SplitMode::Off, SplitMode::Exclude, SplitMode::Include})
                {
                    Options options;
                    options.mode = mode;
                    options.android = android;
                    options.manual = manual;
                    options.splitMode = split;
                    options.splitApps = android ? QStringList{"com.example.app"} : QStringList{"chrome.exe"};
                    options.blockQuic = true;
                    options.autoRuSplit = true;
                    const auto config = makeConfig({link}, options);
                    const auto rules = config["routing"].toObject()["rules"].toArray();
                    const int index = mode == "tun" ? 2 : 0;
                    const auto rule = rules.at(index).toObject();
                    const auto tags = rule["inboundTag"].toArray();
                    check(rule["outboundTag"].toString() == "mcat-direct");
                    check(tags.contains("mcat-http") && tags.contains("mcat-socks"));
                    check(tags.contains("mcat-tun") == (mode == "tun"));
                    check(!tags.contains("mcat-dns-upstream"));
                    const auto domains = rule["domain"].toArray();
                    for (const auto& domain :
                         {"domain:ru", "domain:su", "domain:xn--p1ai", "domain:vk.com", "domain:yandex.net"})
                        check(domains.contains(QString::fromLatin1(domain)));
                    check(!domains.contains("domain:com"));
                    int count = 0;
                    for (const auto& v : config["outbounds"].toArray())
                    {
                        const auto outbound = v.toObject();
                        if (outbound["tag"].toString() == "mcat-direct")
                        {
                            ++count;
                            check(outbound["protocol"].toString() == "freedom");
                        }
                    }
                    check(count == 1);
                    for (const auto& v : config["inbounds"].toArray())
                    {
                        const auto sniff = v.toObject()["sniffing"].toObject();
                        check(sniff["enabled"].toBool() && sniff["routeOnly"].toBool());
                        check(sniff["destOverride"].toArray().contains("tls"));
                    }
                    if (mode == "tun")
                    {
                        check(rules.at(0).toObject()["outboundTag"].toString() == "mcat-dns");
                        check(rules.at(1).toObject()["inboundTag"].toArray() == QJsonArray{"mcat-dns-upstream"});
                    }
                    const auto fallback = rules.last().toObject();
                    check(fallback["outboundTag"].toString() == "mcat-block");
                    const auto normal = rules.at(rules.size() - 2).toObject();
                    check(normal["inboundTag"].toArray() == tags);
                    check(manual < 0 ? normal["balancerTag"].toString() == "mcat-auto"
                                     : normal["outboundTag"].toString() == "mcat-route-0");
                    options.autoRuSplit = false;
                    const auto old = makeConfig({link}, options);
                    check(!old["inbounds"].toArray().at(0).toObject().contains("sniffing"));
                    for (const auto& v : old["routing"].toObject()["rules"].toArray())
                        check(!v.toObject().contains("domain"));
                }
            }
        }
    }
}

static void checkSubscription(const QString& first, const QString& second)
{
    const auto body = (first + "\r\n" + second + "\n" + first).toUtf8();
    const QStringList expected{first, second};
    check(parseSubscription(body) == expected);
    check(parseSubscription(body.toBase64()) == expected);
    check(parseSubscription(body.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)) == expected);
    check(parseSubscription(QByteArray("\xef\xbb\xbf") + body) == expected);
    check(parseSubscription("\n" + body.toBase64() + "\r\n") == expected);
    QByteArray tooMany;
    for (int i = 0; i < 31; ++i)
        tooMany += first.section('#', 0, 0).toUtf8() + "#" + QByteArray::number(i) + "\n";
    for (const auto& bad : QList<QByteArray>{QByteArray{}, "<html>Unauthorized</html>", "!!!", body + "\ninvalid",
                                             tooMany, QByteArray(256 * 1024 + 1, 'x')})
    {
        bool rejected = false;
        try
        {
            parseSubscription(bad);
        }
        catch (const std::runtime_error&)
        {
            rejected = true;
        }
        check(rejected);
    }
    check(reconnectDelaySeconds(-1) == 2 && reconnectDelaySeconds(0) == 2 && reconnectDelaySeconds(1) == 4);
    check(reconnectDelaySeconds(4) == 32 && reconnectDelaySeconds(5) == 60 && reconnectDelaySeconds(999) == 60);
}
static void checkProbeAndImport(const QString& link, const QString& other)
{
    check(mergeProfileLinks({}, link + "\n" + link + "\r\n" + other) == QStringList({link, other}));
    check(mergeProfileLinks({link}, link) == QStringList{link});
    for (const auto& bad : {QString("  "), other + "\nnot-a-link"})
    {
        bool rejected = false;
        try
        {
            mergeProfileLinks({link}, bad);
        }
        catch (const std::runtime_error&)
        {
            rejected = true;
        }
        check(rejected);
    }
    for (const auto& profile : {link, other})
    {
        for (int port : {0, 18089})
        {
            const auto c = makeProbeConfig(profile, port);
            check(c["outbounds"].toArray().size() == 1);
            check(c["outbounds"].toArray().at(0).toObject()["protocol"].toString() == "vless");
            check(!c.contains("routing") && !c.contains("metrics") && !c.contains("observatory") && !c.contains("dns"));
            if (port)
            {
                const auto in = c["inbounds"].toArray();
                check(in.size() == 1 && in.at(0).toObject()["port"].toInt() == port);
                check(in.at(0).toObject()["listen"].toString() == "127.0.0.1");
                check(in.at(0).toObject()["protocol"].toString() == "http");
            }
            else
                check(!c.contains("inbounds"));
        }
    }
}
int main(int argc, char** argv)
{
    QCoreApplication a(argc, argv);
    try
    {
        QString s = "vless://"
                    "12345678-1234-4234-8234-1234567890ab@cdn.example.com:443?type=ws&security=tls&path=%2Fmcat&"
                    "encryption=mlkem768x25519plus.native.0rtt.TEST%2Babc%3D#Bunny";
        checkSplitRouting(s);
        auto p = parseProfile(s);
        check(p.path == "/mcat" && p.name == "Bunny" && p.encryption.endsWith("TEST+abc="));
        Options o;
        auto c = makeConfig({s}, o);
        auto in = c["inbounds"].toArray();
        check(in.size() == 3);
        auto t = in.at(2).toObject()["settings"].toObject();
        check(t["mtu"].toInt() == 1400);
        check(t["autoOutboundsInterface"].toString() == "auto");
        auto r = c["routing"].toObject()["rules"].toArray();
        check(r.at(0).toObject()["outboundTag"].toString() == "mcat-dns");
        check(c["dns"].toObject()["tag"].toString() == "mcat-dns-upstream");
        check(!QJsonDocument(c).toJson().contains("freedom"));
        o.manual = 0;
        o.blockQuic = true;
        o.mtu = 1280;
        o.ipv4Dns = true;
        auto m = makeConfig({s}, o);
        auto rules = m["routing"].toObject()["rules"].toArray();
        check(rules.at(1).toObject()["outboundTag"].toString() == "mcat-route-0");
        check(rules.at(2).toObject()["outboundTag"].toString() == "mcat-block");
        check(m["dns"].toObject()["queryStrategy"].toString() == "UseIPv4");
        o.android = true;
        auto ac = makeConfig({s}, o);
        auto at = ac["inbounds"].toArray().at(2).toObject()["settings"].toObject();
        check(!at.contains("autoOutboundsInterface") && !at.contains("autoSystemRoutingTable") &&
              !at.contains("autoSystemWfpBlockLeak"));
        check(at["mtu"].toInt() == 1280);
        check(ac["dns"].toObject()["tag"].toString() == "mcat-dns-upstream");
        o.android = false;
        o.mode = "local";
        check(makeConfig({s}, o)["inbounds"].toArray().size() == 2);
        const auto noneLink = s.section("&encryption=", 0, 0) + "&encryption=none";
        check(parseProfile(noneLink).encryption == "none");
        check(parseProfile(s.section("&encryption=", 0, 0)).encryption == "none");
        const QString xhttp = "vless://12345678-1234-4234-8234-1234567890ab@xhttp.example.com:443"
                              "?type=xhttp&security=tls&path=%2Fmcat-xhttp&mode=packet-up&encryption=none"
                              "&alpn=http%2F1.1&extra=%7B%22xPaddingBytes%22%3A%22100-1000%22%7D#XHTTP";
        auto xp = parseProfile(xhttp);
        check(xp.alpn == QStringList{"http/1.1"});
        check(xp.xhttpSettings["mode"].toString() == "packet-up");
        check(xp.xhttpSettings["extra"].toObject()["xPaddingBytes"].toString() == "100-1000");
        // Synthetic credentials only; never embed an actual user's VLESS link.
        const QString reality = "vless://12345678-1234-4234-8234-1234567890ab@relay.example.com:443"
                                "?encryption=none&flow=xtls-rprx-vision&fp=chrome"
                                "&pbk=hSDwCYkwp1R0i33ctD73Wg2_Og0mOBr066SpjqqbTmo"
                                "&security=reality&sid=b6&sni=example.com&spx=%2Ftest%3Fa%3D1"
                                "&support-x25519mlkem768=true&type=tcp#Relay";
        checkAutoRuSplit(noneLink);
        checkAutoRuSplit(reality);
        checkProbeAndImport(noneLink, reality);
        checkSubscription(noneLink, reality);
        checkProbeAndImport(xhttp, reality);
        const auto rp = parseProfile(reality);
        check(rp.network == "tcp" && rp.security == "reality" && rp.flow == "xtls-rprx-vision");
        check(rp.shortId == "b6" && rp.spiderX == "/test?a=1" && rp.sni == "example.com");
        check(rp.alpn.isEmpty());
        QString raw = reality;
        raw.replace("type=tcp", "type=raw");
        check(parseProfile(raw).network == "tcp");
        QString noFlow = reality;
        noFlow.replace("&flow=xtls-rprx-vision", "");
        check(parseProfile(noFlow).flow.isEmpty());
        QString emptySid = reality;
        emptySid.replace("sid=b6", "sid=");
        check(parseProfile(emptySid).shortId.isEmpty());
        for (const auto& bad : {QString("pbk=invalid"), QString("sid=xyz"), QString("sni=%09example.com"),
                                QString("flow=invalid"), QString("security=tls"), QString("type=ws")})
        {
            QString link = reality;
            const auto param = bad.section('=', 0, 0);
            const auto start = link.indexOf(param + "=");
            auto end = link.indexOf('&', start);
            if (end < 0)
                end = link.indexOf('#', start);
            link.replace(start, end - start, bad);
            bool rejected = false;
            try
            {
                parseProfile(link);
            }
            catch (const std::runtime_error&)
            {
                rejected = true;
            }
            check(rejected);
        }
        for (const QString& mode : QStringList{"local", "system", "tun"})
        {
            for (bool android : {false, true})
            {
                if (android && mode != "tun")
                    continue;
                Options test;
                test.mode = mode;
                test.android = android;
                for (auto split : {SplitMode::Off, SplitMode::Exclude, SplitMode::Include})
                {
                    if (mode != "tun" && split != SplitMode::Off)
                        continue;
                    test.splitMode = split;
                    test.splitApps = android ? QStringList{"com.example.app"} : QStringList{"app.exe"};
                    for (int manual : {-1, 0, 1, 2})
                    {
                        test.manual = manual;
                        const auto cfg = makeConfig({noneLink, xhttp, reality}, test);
                        const auto out = cfg["outbounds"].toArray();
                        int count = 0;
                        for (const auto& value : out)
                        {
                            const auto obj = value.toObject();
                            if (obj["protocol"].toString() != "vless")
                                continue;
                            ++count;
                            if (manual >= 0)
                                check(obj["tag"].toString() == QString("mcat-route-%1").arg(manual));
                            const auto stream = obj["streamSettings"].toObject();
                            if (stream["network"].toString() == "xhttp")
                                check(stream["tlsSettings"].toObject()["alpn"].toArray() == QJsonArray{"http/1.1"});
                            if (stream["network"].toString() == "tcp")
                            {
                                const auto rs = stream["realitySettings"].toObject();
                                check(stream["security"].toString() == "reality");
                                check(!stream.contains("tlsSettings") && !stream.contains("wsSettings") &&
                                      !stream.contains("xhttpSettings"));
                                check(rs["password"].toString() == rp.publicKey &&
                                      rs["shortId"].toString() == rp.shortId);
                                check(rs["serverName"].toString() == rp.sni && rs["fingerprint"].toString() == rp.fp);
                                check(rs["spiderX"].toString() == rp.spiderX && !rs.contains("alpn"));
                                check(obj["settings"].toObject()["flow"].toString() == "xtls-rprx-vision");
                                check(obj["mux"].toObject()["enabled"] == QJsonValue(false));
                            }
                        }
                        check(count == (manual < 0 ? 3 : 1));
                        check(cfg.contains("observatory") == (manual < 0));
                        if (manual < 0)
                            check(cfg["routing"]
                                      .toObject()["balancers"]
                                      .toArray()
                                      .at(0)
                                      .toObject()["fallbackTag"]
                                      .toString() == "mcat-block");
                    }
                }
            }
        }
        Options isolated;
        isolated.mode = "local";
        isolated.manual = 1;
        auto only = makeConfig({"not a valid URL", xhttp}, isolated);
        check(only["outbounds"].toArray().at(0).toObject()["tag"].toString() == "mcat-route-1");
        isolated.manual = -1;
        isolated.excludedRoutes.insert(0);
        auto filtered = makeConfig({"not a valid URL", xhttp}, isolated);
        check(filtered["outbounds"].toArray().at(0).toObject()["tag"].toString() == "mcat-route-1");
        isolated.excludedRoutes.insert(1);
        bool allRejected = false;
        try
        {
            makeConfig({noneLink, xhttp}, isolated);
        }
        catch (const std::runtime_error&)
        {
            allRejected = true;
        }
        check(allRejected);
        std::cout << "Config assertions OK\n";
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
