#include "proxy.h"
#include "config.h"
#include <QFile>
#include <QtEndian>
#include <stdexcept>
#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <wininet.h>
#include <Shlobj.h>

static void check(BOOL ok)
{
    if (!ok)
        throw std::runtime_error(("WinINet error " + QString::number(GetLastError())).toStdString());
}
static QJsonObject query()
{
    INTERNET_PER_CONN_OPTIONW opts[4]{};
    opts[0].dwOption = INTERNET_PER_CONN_FLAGS;
    opts[1].dwOption = INTERNET_PER_CONN_PROXY_SERVER;
    opts[2].dwOption = INTERNET_PER_CONN_PROXY_BYPASS;
    opts[3].dwOption = INTERNET_PER_CONN_AUTOCONFIG_URL;
    INTERNET_PER_CONN_OPTION_LISTW list{};
    list.dwSize = sizeof(list);
    list.dwOptionCount = 4;
    list.pOptions = opts;
    DWORD n = sizeof(list);
    check(InternetQueryOptionW(nullptr, INTERNET_OPTION_PER_CONNECTION_OPTION, &list, &n));
    QJsonObject o{{"flags", int(opts[0].Value.dwValue)}};
    const char* names[] = {"server", "bypass", "pac"};
    for (int i = 1; i < 4; i++)
    {
        auto p = opts[i].Value.pszValue;
        o[names[i - 1]] = p ? QString::fromWCharArray(p) : QString();
        if (p)
            GlobalFree(p);
    }
    return o;
}
static void apply(const QJsonObject& o)
{
    INTERNET_PER_CONN_OPTIONW opts[4]{};
    opts[0].dwOption = INTERNET_PER_CONN_FLAGS;
    opts[0].Value.dwValue = o.value("flags").toInt();
    opts[1].dwOption = INTERNET_PER_CONN_PROXY_SERVER;
    opts[2].dwOption = INTERNET_PER_CONN_PROXY_BYPASS;
    opts[3].dwOption = INTERNET_PER_CONN_AUTOCONFIG_URL;
    std::wstring vals[] = {o.value("server").toString().toStdWString(), o.value("bypass").toString().toStdWString(),
                           o.value("pac").toString().toStdWString()};
    for (int i = 1; i < 4; i++)
        opts[i].Value.pszValue = vals[i - 1].data();
    INTERNET_PER_CONN_OPTION_LISTW l{};
    l.dwSize = sizeof(l);
    l.dwOptionCount = 4;
    l.pOptions = opts;
    check(InternetSetOptionW(nullptr, INTERNET_OPTION_PER_CONNECTION_OPTION, &l, sizeof(l)));
    check(InternetSetOptionW(nullptr, INTERNET_OPTION_SETTINGS_CHANGED, nullptr, 0));
    check(InternetSetOptionW(nullptr, INTERNET_OPTION_REFRESH, nullptr, 0));
}
bool isAdmin() { return IsUserAnAdmin(); }
void enableProxy(const QString& b)
{
    if (QFile::exists(b))
        throw std::runtime_error("Restore previous proxy first");
    writeJson(b, query());
    try
    {
        apply({{"flags", int(PROXY_TYPE_DIRECT | PROXY_TYPE_PROXY)},
               {"server", "http=127.0.0.1:10809;https=127.0.0.1:10809"},
               {"bypass", "<local>"},
               {"pac", ""}});
    }
    catch (...)
    {
        restoreProxy(b);
        throw;
    }
}
void restoreProxy(const QString& b)
{
    if (!QFile::exists(b))
        return;
    auto o = readJson(b);
    if (!o.contains("flags"))
        throw std::runtime_error("Invalid proxy backup");
    apply(o);
    if (!QFile::remove(b))
        throw std::runtime_error("Cannot remove proxy backup");
}
#else
bool isAdmin() { return false; }
void enableProxy(const QString&) { throw std::runtime_error("Windows only"); }
void restoreProxy(const QString&) {}
#endif
bool peAmd64(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    auto b = f.read(64);
    if (b.size() != 64 || b.left(2) != "MZ")
        return false;
    auto off = qFromLittleEndian<quint32>(b.constData() + 60);
    if (off > quint64(f.size()) || !f.seek(off))
        return false;
    auto h = f.read(6);
    return h.size() == 6 && h.left(4) == QByteArray("PE\0\0", 4) &&
        qFromLittleEndian<quint16>(h.constData() + 4) == 0x8664;
}
