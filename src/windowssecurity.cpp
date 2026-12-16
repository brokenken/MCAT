#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>
#include "windowssecurity.h"
#include "listenersnapshot.h"
#include <cstddef>
#include "core_hashes.h"
#include "config.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcessEnvironment>
#include <shlobj.h>

namespace
{
    bool samePath(const QString& a, const QString& b)
    {
        return !a.isEmpty() && !b.isEmpty() &&
            QDir::fromNativeSeparators(a).compare(QDir::fromNativeSeparators(b), Qt::CaseInsensitive) == 0;
    }
    bool matches(const QString& path, const char* expected)
    {
        const QFileInfo info(path);
        if (!info.isFile() || info.isSymLink() || !samePath(info.canonicalFilePath(), info.absoluteFilePath()))
            return false;
        const QByteArray hash(expected);
        if (hash.size() != 64)
            return false;
        QFile file(path);
        QCryptographicHash digest(QCryptographicHash::Sha256);
        return file.open(QIODevice::ReadOnly) && digest.addData(&file) && digest.result().toHex() == hash;
    }
} // namespace
bool trustedBundledCore(const QString& exe)
{
    const QDir core(QCoreApplication::applicationDirPath() + "/core");
    const auto path = core.absoluteFilePath("xray.exe");
    if (!samePath(QFileInfo(exe).absoluteFilePath(), path))
        return false;
    return matches(path, MCAT_XRAY_SHA256) && matches(core.filePath("wintun.dll"), MCAT_WINTUN_SHA256) &&
        matches(core.filePath("geoip.dat"), MCAT_GEOIP_SHA256) &&
        matches(core.filePath("geosite.dat"), MCAT_GEOSITE_SHA256);
}
bool protectedInstallLocation()
{
    wchar_t path[MAX_PATH]{};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_PROGRAM_FILES, nullptr, SHGFP_TYPE_CURRENT, path)))
        return false;
    const QString expected = QDir(QString::fromWCharArray(path)).absoluteFilePath("MCAT/bin");
    const auto dir = QCoreApplication::applicationDirPath();
    return samePath(dir, expected) && samePath(QFileInfo(dir).canonicalFilePath(), expected);
}
bool ownedLoopbackListener(const QProcess& process, int port)
{
    if (process.state() != QProcess::Running || port < 1 || port > 65535)
        return false;
    QByteArray bytes;
    const auto query = [](void* buffer, DWORD* size)
    { return GetExtendedTcpTable(buffer, size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0); };
    constexpr auto headerSize = offsetof(MIB_TCPTABLE_OWNER_PID, table);
    if (!mcat::readListenerSnapshot(bytes, ERROR_INSUFFICIENT_BUFFER, query) || std::size_t(bytes.size()) < headerSize)
        return false;
    const auto* table = reinterpret_cast<const MIB_TCPTABLE_OWNER_PID*>(bytes.constData());
    if (table->dwNumEntries > (std::size_t(bytes.size()) - headerSize) / sizeof(MIB_TCPROW_OWNER_PID))
        return false;
    bool found = false;
    for (DWORD i = 0; i < table->dwNumEntries; ++i)
    {
        const auto& row = table->table[i];
        if (ntohs(u_short(row.dwLocalPort)) != port ||
            (row.dwLocalAddr != htonl(INADDR_LOOPBACK) && row.dwLocalAddr != INADDR_ANY))
            continue;
        if (row.dwOwningPid != DWORD(process.processId()) || row.dwLocalAddr != htonl(INADDR_LOOPBACK))
            return false;
        found = true;
    }
    return found;
}
void removeLegacyCoreConfigs()
{
    QDir dir(dataPath());
    for (const auto& name : {QStringLiteral("generated-xray-v3.json"), QStringLiteral("validate-xray-v4.json")})
        QFile::remove(dir.filePath(name));
    for (const auto& name : dir.entryList({"probe-*.json"}, QDir::Files | QDir::NoSymLinks))
        QFile::remove(dir.filePath(name));
}
CoreJob::~CoreJob()
{
    if (handle)
        CloseHandle(static_cast<HANDLE>(handle));
}
bool CoreJob::attach(QProcess& process)
{
    if (handle)
    {
        CloseHandle(static_cast<HANDLE>(handle));
        handle = nullptr;
    }
    const HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (!job)
        return false;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
    info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    const HANDLE child = OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE, DWORD(process.processId()));
    const bool ok = child && SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info, sizeof(info)) &&
        AssignProcessToJobObject(job, child);
    if (child)
        CloseHandle(child);
    if (!ok)
    {
        CloseHandle(job);
        return false;
    }
    handle = job;
    return true;
}
bool startCoreJson(QProcess& process, CoreJob& job, const QJsonObject& config, bool validate)
{
    QStringList args{"run"};
    if (validate)
        args.append("-test");
    args.append(QStringList{"-config", "stdin:", "-format", "json"});
    process.setArguments(args);
    // Do not accept an inherited Xray asset location or alternate config path.
    auto env = QProcessEnvironment::systemEnvironment();
    for (const auto& key : env.keys())
        if (key.startsWith("XRAY_", Qt::CaseInsensitive))
            env.remove(key);
    env.insert("XRAY_LOCATION_ASSET", process.workingDirectory());
    wchar_t systemDir[MAX_PATH]{};
    const UINT length = GetSystemDirectoryW(systemDir, MAX_PATH);
    if (length == 0 || length >= MAX_PATH)
        return false;
    env.insert("PATH", process.workingDirectory() + ";" + QString::fromWCharArray(systemDir));
    process.setProcessEnvironment(env);
    const auto bytes = QJsonDocument(config).toJson(QJsonDocument::Compact);
    process.start(QIODevice::ReadWrite);
    // Native core cannot load its config or open an inbound until stdin is delivered.
    if (!process.waitForStarted(3000) || !job.attach(process) || process.write(bytes) != bytes.size())
    {
        process.kill();
        process.waitForFinished(1000);
        return false;
    }
    process.closeWriteChannel();
    return true;
}
