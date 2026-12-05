#include "proxy.h"
#include "proxypolicy.h"
#include "config.h"
#include <QFile>
#include <QByteArray>
#include <QtEndian>
#include <stdexcept>
#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wininet.h>
#include <Shlobj.h>
#include <QMessageBox>
#include <QPushButton>
#include <QDateTime>
#include <QUuid>
#include <QStringList>
#include <QJsonValue>
#include <QTcpSocket>
#include <QHostAddress>
#include <string>

namespace
{
    static_assert(mcat::proxyDirect == PROXY_TYPE_DIRECT && mcat::proxyManual == PROXY_TYPE_PROXY &&
                  mcat::proxyPac == PROXY_TYPE_AUTO_PROXY_URL && mcat::proxyAuto == PROXY_TYPE_AUTO_DETECT);
    [[noreturn]] void error(const QString& text) { throw std::runtime_error(text.toUtf8().constData()); }
    void check(BOOL ok)
    {
        if (!ok)
            error("WinINet error " + QString::number(GetLastError()));
    }
    QJsonObject query()
    {
        INTERNET_PER_CONN_OPTIONW opts[4]{};
        opts[0].dwOption = INTERNET_PER_CONN_FLAGS_UI;
        opts[1].dwOption = INTERNET_PER_CONN_PROXY_SERVER;
        opts[2].dwOption = INTERNET_PER_CONN_PROXY_BYPASS;
        opts[3].dwOption = INTERNET_PER_CONN_AUTOCONFIG_URL;
        INTERNET_PER_CONN_OPTION_LISTW list{};
        list.dwSize = sizeof(list);
        list.dwOptionCount = 4;
        list.pOptions = opts;
        DWORD n = sizeof(list);
        const BOOL ok = InternetQueryOptionW(nullptr, INTERNET_OPTION_PER_CONNECTION_OPTION, &list, &n);
        const DWORD code = ok ? ERROR_SUCCESS : GetLastError();
        QJsonObject result;
        if (ok)
            result["flags"] = int(opts[0].Value.dwValue);
        const char* names[] = {"server", "bypass", "pac"};
        for (int i = 1; i < 4; i++)
        {
            auto p = opts[i].Value.pszValue;
            if (ok)
                result[names[i - 1]] = p ? QString::fromWCharArray(p) : QString();
            if (p)
                GlobalFree(p);
        }
        if (!ok)
            error("WinINet query error " + QString::number(code));
        return result;
    }
    unsigned flags(const QJsonObject& o) { return unsigned(o.value("flags").toInt()); }
    void apply(const QJsonObject& o)
    {
        INTERNET_PER_CONN_OPTIONW opts[4]{};
        opts[0].dwOption = INTERNET_PER_CONN_FLAGS;
        opts[0].Value.dwValue = flags(o);
        opts[1].dwOption = INTERNET_PER_CONN_PROXY_SERVER;
        opts[2].dwOption = INTERNET_PER_CONN_PROXY_BYPASS;
        opts[3].dwOption = INTERNET_PER_CONN_AUTOCONFIG_URL;
        std::wstring vals[] = {o.value("server").toString().toStdWString(), o.value("bypass").toString().toStdWString(),
                               o.value("pac").toString().toStdWString()};
        for (int i = 1; i < 4; i++)
            opts[i].Value.pszValue = vals[i - 1].data();
        INTERNET_PER_CONN_OPTION_LISTW list{};
        list.dwSize = sizeof(list);
        list.dwOptionCount = 4;
        list.pOptions = opts;
        check(InternetSetOptionW(nullptr, INTERNET_OPTION_PER_CONNECTION_OPTION, &list, sizeof(list)));
        check(InternetSetOptionW(nullptr, INTERNET_OPTION_SETTINGS_CHANGED, nullptr, 0));
        check(InternetSetOptionW(nullptr, INTERNET_OPTION_REFRESH, nullptr, 0));
    }
    QJsonObject mcatProxy()
    {
        return {{"flags", int(PROXY_TYPE_DIRECT | PROXY_TYPE_PROXY)},
                {"server", "http=127.0.0.1:10809;https=127.0.0.1:10809"},
                {"bypass", "<local>"},
                {"pac", ""}};
    }
    bool sameProxy(const QJsonObject& a, const QJsonObject& b)
    {
        return flags(a) == flags(b) &&
            a.value("server").toString().trimmed().compare(b.value("server").toString().trimmed(),
                                                           Qt::CaseInsensitive) == 0 &&
            a.value("bypass").toString() == b.value("bypass").toString() &&
            a.value("pac").toString() == b.value("pac").toString();
    }
    // Ignore the DIRECT bit and inactive stored fields when verifying effective settings.
    // WinINet may normalise these values when applying a configuration.
    bool sameEffectiveProxy(const QJsonObject& a, const QJsonObject& b)
    {
        const auto active = flags(a) & mcat::proxyMask;
        if (active != (flags(b) & mcat::proxyMask))
            return false;
        if (active & PROXY_TYPE_PROXY)
        {
            if (a.value("server").toString().trimmed().compare(b.value("server").toString().trimmed(),
                                                               Qt::CaseInsensitive) != 0 ||
                a.value("bypass").toString().trimmed().compare(b.value("bypass").toString().trimmed(),
                                                               Qt::CaseInsensitive) != 0)
                return false;
        }
        if ((active & PROXY_TYPE_AUTO_PROXY_URL) && a.value("pac").toString() != b.value("pac").toString())
            return false;
        return true;
    }
    QStringList pendingBackups()
    {
        QStringList result;
        for (const auto& name : {QStringLiteral("proxy-v3-backup.json"), QStringLiteral("proxy-backup.json")})
        {
            const auto path = dataPath() + "/" + name;
            if (QFile::exists(path))
                result << path;
        }
        return result;
    }
    QString archiveName(const QString& path)
    {
        return path + ".archived-" + QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss") + "-" +
            QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    void archive(const QString& path)
    {
        if (!QFile::rename(path, archiveName(path)))
            error("Не удалось архивировать резервную копию прокси. Проверьте права доступа: " + path);
    }
    void archivePending()
    {
        for (const auto& path : pendingBackups())
            archive(path);
    }
    void requireNoOtherCore()
    {
        // Do not touch backups belonging to an older instance still serving these ports.
        for (int port : {10808, 10809, 11090})
        {
            QTcpSocket socket;
            socket.connectToHost(QHostAddress::LocalHost, quint16(port));
            if (socket.waitForConnected(100))
                error("Локальный порт " + QString::number(port) +
                      " занят. Сначала остановите другой VPN / Xray / MCAT.");
        }
    }
} // namespace
bool isAdmin() { return IsUserAnAdmin(); }

bool confirmCleanSystemProxy()
{
    const auto current = query();
    const auto pending = pendingBackups();
    switch (mcat::proxyAction(flags(current), !pending.isEmpty()))
    {
    case mcat::ProxyAction::Ready:
        return true;
    case mcat::ProxyAction::ArchiveStale:
        requireNoOtherCore();
        // Current Windows settings are direct: old snapshots are not applied blindly.
        archivePending();
        return true;
    case mcat::ProxyAction::AskToDisable:
        break;
    }
    QStringList kinds;
    if (flags(current) & PROXY_TYPE_PROXY)
        kinds << "Ручной прокси";
    if (flags(current) & PROXY_TYPE_AUTO_PROXY_URL)
        kinds << "Сценарий автоматической настройки (PAC)";
    if (flags(current) & PROXY_TYPE_AUTO_DETECT)
        kinds << "Автоматическое определение (WPAD; прокси может отсутствовать)";
    QMessageBox prompt(
        QMessageBox::Question, "MCAT · Системный прокси",
        "В Windows включены настройки прокси:\n\n" + kinds.join("\n") +
            "\n\nОтключить их перед использованием MCAT? Настройки будут сохранены в резервной копии. "
            "Изменение останется после закрытия MCAT; при необходимости включите их в параметрах Windows. "
            "Если прокси нужен для доступа к сети, выберите «Отмена».",
        QMessageBox::NoButton);
    prompt.setTextFormat(Qt::PlainText);
    auto* accept = prompt.addButton("Отключить прокси", QMessageBox::AcceptRole);
    auto* cancel = prompt.addButton("Отмена", QMessageBox::RejectRole);
    prompt.setDefaultButton(cancel);
    prompt.setEscapeButton(cancel);
    prompt.exec();
    if (prompt.clickedButton() != accept)
        return false;
    requireNoOtherCore();
    // The modal dialog may have been open while another application changed settings.
    if (!sameProxy(query(), current))
        error("Настройки прокси изменились. Повторите проверку.");
    const auto saved = archiveName(dataPath() + "/proxy-before-disable.json");
    writeJson(saved, current); // Persist before making changes; retain even on failure.
    auto direct = current;
    direct["flags"] = int(PROXY_TYPE_DIRECT);
    // Leave the stored address, bypass and PAC URL intact but disable their use.
    apply(direct);
    if (mcat::proxyConfigured(flags(query())))
        error("Windows не отключила прокси. Проверьте системные политики.");
    archivePending();
    return true;
}
void requireCleanSystemProxy()
{
    if (mcat::proxyConfigured(flags(query())) || !pendingBackups().isEmpty())
        error("Обнаружены настройки или резервная копия прокси. Повторите подключение для проверки.");
}
void enableProxy(const QString& backup)
{
    requireCleanSystemProxy();
    const auto original = query();
    if (mcat::proxyConfigured(flags(original)))
        error("Системный прокси изменился во время подключения");
    writeJson(backup, original);
    try
    {
        apply(mcatProxy());
        if (!sameEffectiveProxy(query(), mcatProxy()))
            error("Не удалось подтвердить системный прокси MCAT");
    }
    catch (...)
    {
        // Notification can fail after Windows has already applied the proxy.
        // Roll back only our own settings; retain the backup if rollback cannot be verified.
        try
        {
            if (sameEffectiveProxy(query(), mcatProxy()))
                restoreProxy(backup);
        }
        catch (...)
        {
        }
        throw;
    }
}
void restoreProxy(const QString& backup)
{
    if (!QFile::exists(backup))
        return;
    const auto original = readJson(backup);
    if (!original.value("flags").isDouble() || !original.value("server").isString() ||
        !original.value("bypass").isString() || !original.value("pac").isString())
        error("Повреждена резервная копия прокси");
    const auto current = query();
    if (!sameEffectiveProxy(current, mcatProxy()))
    {
        // A user or another app changed the proxy. Preserve that change and archive our snapshot.
        archive(backup);
        return;
    }
    apply(original);
    if (!sameEffectiveProxy(query(), original))
        error("Не удалось подтвердить восстановление прокси");
    if (!QFile::remove(backup))
        error("Не удалось удалить резервную копию прокси");
}
#else
bool isAdmin() { return false; }
void enableProxy(const QString&) { throw std::runtime_error("Windows only"); }
void restoreProxy(const QString&) {}
bool confirmCleanSystemProxy() { return true; }
void requireCleanSystemProxy() {}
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
