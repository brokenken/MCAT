#include "runtimepolicy.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QTcpSocket>
#include <QTcpServer>
#include <QNetworkProxy>
#include <QHostAddress>
#include <QElapsedTimer>
#include <QThread>
#include <iostream>
#include <stdexcept>

static void check(bool ok, const char* message)
{
    if (!ok)
        throw std::runtime_error(message);
}
static QJsonObject inbound(const QJsonObject& config, const QString& tag)
{
    for (const auto& value : config.value("inbounds").toArray())
    {
        auto item = value.toObject();
        if (item.value("tag") == tag)
            return item;
    }
    return {};
}
static void nativeValidate(const QString& path, const QJsonObject& c)
{
    QProcess p;
    p.setWorkingDirectory(QFileInfo(path).absolutePath());
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(path, {"run", "-test", "-config", "stdin:", "-format", "json"});
    check(p.waitForStarted(3000), "native Xray did not start");
    const auto json = QJsonDocument(c).toJson(QJsonDocument::Compact);
    check(p.write(json) == json.size(), "cannot send test config via stdin");
    p.closeWriteChannel();
    if (!p.waitForFinished(8000))
    {
        p.kill();
        p.waitForFinished(1000);
        throw std::runtime_error("native validation timeout");
    }
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0)
    {
        // All links/passwords in this test are synthetic, never production data.
        std::cerr << p.readAll().constData() << '\n';
        throw std::runtime_error("Xray rejected runtime config");
    }
}
// Local-only negative tests against the native proxy parser. No production
// profile, external server, DNS query or outbound socket is needed.
static QByteArray readAtLeast(QTcpSocket& socket, int count)
{
    QByteArray bytes;
    QElapsedTimer clock;
    clock.start();
    while (bytes.size() < count && clock.elapsed() < 2000)
    {
        bytes += socket.readAll();
        if (bytes.size() >= count || socket.state() == QAbstractSocket::UnconnectedState)
            break;
        socket.waitForReadyRead(200);
    }
    bytes += socket.readAll();
    return bytes;
}
static void connectLocal(QTcpSocket& socket, quint16 port)
{
    socket.setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
    socket.connectToHost(QHostAddress::LocalHost, port);
    check(socket.waitForConnected(1000), "test listener unavailable");
}
static void nativeAuth(const QString& path, QJsonObject config, const QString& secret)
{
    QTcpServer httpReservation, socksReservation;
    check(httpReservation.listen(QHostAddress::LocalHost, 0) && socksReservation.listen(QHostAddress::LocalHost, 0),
          "cannot reserve test ports");
    const auto httpPort = httpReservation.serverPort(), socksPort = socksReservation.serverPort();
    auto in = config.value("inbounds").toArray();
    for (int i = 0; i < in.size(); ++i)
    {
        auto item = in.at(i).toObject();
        item["port"] = int(item.value("tag") == "mcat-http" ? httpPort : socksPort);
        in.replace(i, item);
    }
    config["inbounds"] = in;
    config["outbounds"] = QJsonArray{QJsonObject{{"tag", "mcat-block"}, {"protocol", "blackhole"}}};
    config.remove("routing");
    config.remove("observatory");
    config.remove("dns");
    QProcess p;
    p.setWorkingDirectory(QFileInfo(path).absolutePath());
    p.setProcessChannelMode(QProcess::MergedChannels);
    httpReservation.close();
    socksReservation.close();
    p.start(path, {"run", "-config", "stdin:", "-format", "json"});
    check(p.waitForStarted(3000), "auth test native core failed to start");
    auto data = QJsonDocument(config).toJson(QJsonDocument::Compact);
    check(p.write(data) == data.size(), "auth test stdin write");
    p.closeWriteChannel();
    bool ready = false;
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < 4000 && p.state() == QProcess::Running)
    {
        QCoreApplication::processEvents();
        QTcpSocket probe;
        probe.setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
        probe.connectToHost(QHostAddress::LocalHost, httpPort);
        if (probe.waitForConnected(100))
        {
            ready = true;
            break;
        }
        QThread::msleep(30);
    }
    check(ready, "auth test did not open local HTTP listener");
    for (auto bad :
         {QByteArray{}, QByteArray("Proxy-Authorization: Basic ") + QByteArray("mcat:wrong").toBase64() + "\r\n"})
    {
        QTcpSocket socket;
        connectLocal(socket, httpPort);
        socket.write(QByteArray("CONNECT 127.0.0.1:9 HTTP/1.1\r\nHost: 127.0.0.1:9\r\n") + bad + "\r\n");
        socket.flush();
        const auto reply = readAtLeast(socket, 12);
        check(reply.startsWith("HTTP/1.1 407") || reply.startsWith("HTTP/1.0 407"),
              "HTTP proxy accepted unauthenticated/incorrect credential");
    }
    {
        // SOCKS4 has no password field; password-only inbound must reject it.
        QTcpSocket socket;
        connectLocal(socket, socksPort);
        socket.write(QByteArray::fromHex("040100097f00000100"));
        socket.flush();
        const auto reply = readAtLeast(socket, 2);
        check(reply.size() >= 2 && quint8(reply.at(1)) == 91, "SOCKS4 anonymous request was not rejected");
    }
    {
        // Xray's SOCKS port can also understand HTTP CONNECT; auth must apply there.
        QTcpSocket socket;
        connectLocal(socket, socksPort);
        socket.write("CONNECT 127.0.0.1:9 HTTP/1.1\r\nHost: 127.0.0.1:9\r\n\r\n");
        socket.flush();
        const auto reply = readAtLeast(socket, 12);
        check(reply.startsWith("HTTP/1.1 407") || reply.startsWith("HTTP/1.0 407"),
              "mixed SOCKS port HTTP auth bypass");
    }
    {
        QTcpSocket socket;
        connectLocal(socket, socksPort);
        socket.write(QByteArray::fromHex("050100"));
        socket.flush();
        check(readAtLeast(socket, 2).left(2) == QByteArray::fromHex("05ff"), "SOCKS allowed anonymous method");
    }
    {
        QTcpSocket socket;
        connectLocal(socket, socksPort);
        socket.write(QByteArray::fromHex("050102"));
        socket.flush();
        check(readAtLeast(socket, 2).left(2) == QByteArray::fromHex("0502"), "SOCKS password method unavailable");
        QByteArray auth = QByteArray::fromHex("0104") + "mcat";
        auth.append(char(secret.size()));
        auth += secret.toLatin1();
        socket.write(auth);
        socket.flush();
        check(readAtLeast(socket, 2).left(2) == QByteArray::fromHex("0100"), "SOCKS rejected valid session credential");
    }
    p.kill();
    check(p.waitForFinished(2000), "auth test core shutdown");
}
int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    try
    {
        const QString link = "vless://"
                             "11111111-2222-4333-8444-555555555555@example.com:443?type=xhttp&security=tls&sni=example."
                             "com&host=example.com&path=%2Fmcat&encryption=none#Test";
        const auto secret = newProxySecret();
        check(secret.size() == 64 && secret != newProxySecret(), "random credential");
        Options o;
        o.manual = 0;
        for (const QString mode : {QStringLiteral("local"), QStringLiteral("system"), QStringLiteral("tun")})
        {
            o.mode = mode;
            auto c = windowsRuntimeConfig(makeConfig({link}, o), o, secret);
            check(!c.contains("metrics") && !c.contains("api"), "public control port");
            check(c.value("outbounds").toArray().at(0).toObject().value("protocol") == "blackhole",
                  "default route is not fail closed");
            auto http = inbound(c, "mcat-http"), socks = inbound(c, "mcat-socks");
            check(http.value("listen") == "127.0.0.1", "HTTP bind");
            const auto auth = http.value("settings").toObject().value("accounts").toArray();
            check(mode == "system" ? auth.isEmpty() : auth.size() == 1 && auth.at(0).toObject().value("pass") == secret,
                  "HTTP auth");
            check(mode == "local" ? socks.value("settings").toObject().value("auth") == "password" &&
                          !socks.value("settings").toObject().value("udp").toBool()
                                  : socks.isEmpty(),
                  "SOCKS policy");
            if (argc > 1)
            {
                nativeValidate(app.arguments().at(1), c);
                if (mode == "local")
                    nativeAuth(app.arguments().at(1), c, secret);
            }
        }
        QTcpServer occupied;
        occupied.setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
        check(occupied.listen(QHostAddress::LocalHost, 0), "test reservation failed");
        const int occupiedPort = occupied.serverPort();
        check(availableLoopbackPort(occupiedPort) == 0, "occupied loopback port not detected");
        const int alternativePort = availableLoopbackPort(0);
        check(alternativePort > 0 && alternativePort != occupiedPort, "free port allocation failed");
        // A conflict on the historical HTTP port must not force TUN/System
        // to use it. Test the actual native config with an alternative port.
        for (const QString mode : {QStringLiteral("tun"), QStringLiteral("system")})
        {
            o.mode = mode;
            const auto alternative = windowsRuntimeConfig(makeConfig({link}, o), o, secret, 54321);
            check(inbound(alternative, "mcat-http").value("port").toInt() == 54321, "HTTP port not propagated");
            check(inbound(alternative, "mcat-socks").isEmpty(), "unused SOCKS port exposed");
            if (argc > 1)
                nativeValidate(app.arguments().at(1), alternative);
        }
        for (const int invalid : {0, -1, 65536})
        {
            bool bad = false;
            try
            {
                windowsRuntimeConfig(makeConfig({link}, o), o, secret, invalid);
            }
            catch (const std::runtime_error&)
            {
                bad = true;
            }
            check(bad, "invalid HTTP port accepted");
        }
        o.mode = "tun";
        o.autoRuSplit = true;
        auto c = windowsRuntimeConfig(makeConfig({link}, o), o, secret);
        for (const auto& v : c.value("routing").toObject().value("rules").toArray())
        {
            auto r = v.toObject();
            auto tags = r.value("inboundTag").toArray();
            check(!tags.contains("mcat-socks"), "stale SOCKS tag");
            if (r.value("outboundTag") == "mcat-direct")
                check(!tags.contains("mcat-http"), "health direct bypass");
        }
        o.strict = true;
        bool rejected = false;
        try
        {
            windowsRuntimeConfig(makeConfig({link}, o), o, secret);
        }
        catch (const std::runtime_error&)
        {
            rejected = true;
        }
        check(rejected, "strict/direct conflict accepted");
        o.autoRuSplit = false;
        c = windowsRuntimeConfig(makeConfig({link}, o), o, secret);
        const auto rules = c.value("routing").toObject().value("rules").toArray();
        check(rules.at(0).toObject().value("outboundTag") == "mcat-dns", "DNS rule order");
        check(rules.at(2).toObject().value("network") == "udp" &&
                  rules.at(2).toObject().value("outboundTag") == "mcat-block",
              "strict UDP policy");
        check(c.value("dns").toObject().value("servers").toArray().at(0) == "https://1.1.1.1/dns-query", "strict DoH");
        if (argc > 1)
            nativeValidate(app.arguments().at(1), c);
        const auto probe = authenticatedProbeConfig(link, 54321, secret);
        check(inbound(probe, "mcat-probe")
                      .value("settings")
                      .toObject()
                      .value("accounts")
                      .toArray()
                      .at(0)
                      .toObject()
                      .value("pass") == secret,
              "probe auth");
        if (argc > 1)
            nativeValidate(app.arguments().at(1), probe);
        std::cout << "runtime_policy_test: PASS\n";
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
