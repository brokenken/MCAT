#include "engine.h"
#include "proxy.h"
#include "runtimepolicy.h"
#include "windowssecurity.h"
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QTcpSocket>
#include <QFileInfo>
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <QHostAddress>
#include <QSharedPointer>
#include <stdexcept>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <QApplication>
#include <QMessageBox>
#include <QPushButton>
#endif

Engine::Engine(QObject* p) : QObject(p)
{
    configFile = dataPath() + "/generated-xray-v3.json";
    backup = dataPath() + "/proxy-v3-backup.json";
    removeLegacyCoreConfigs();
    proxied.setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", 10809));
    local.setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
    proc.setProcessChannelMode(QProcess::MergedChannels);
    validationFile = dataPath() + "/validate-xray-v4.json";
    validator.setProcessChannelMode(QProcess::MergedChannels);
    connect(&validator, &QProcess::readyReadStandardOutput, this, [this] { validator.readAllStandardOutput(); });
    connect(&validator, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this](int code, QProcess::ExitStatus exit)
            {
                validator.readAllStandardOutput();
                QFile::remove(validationFile);
                if (st != Checking)
                    return;
                if (code != 0 || exit != QProcess::NormalExit || validationTimedOut)
                {
                    opt.excludedRoutes.insert(validationIndex);
                    emit log(QString("Профиль %1 отклонён Xray при проверке конфигурации%2")
                                 .arg(validationIndex + 1)
                                 .arg(validationTimedOut ? QString(" (тайм-аут)") : QString()));
                }
                ++validationIndex;
                const int session = generation;
                QTimer::singleShot(0, this,
                                   [this, session]
                                   {
                                       if (session == generation && st == Checking)
                                           validateNextProfile();
                                   });
            });
    connect(&validator, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError error)
            {
                if (error == QProcess::FailedToStart && st == Checking)
                    fail("Не удалось запустить проверку Xray: " + validator.errorString());
            });
#ifdef Q_OS_WIN
    proc.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* a) { a->flags |= CREATE_NO_WINDOW; });
    validator.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* a)
                                                { a->flags |= CREATE_NO_WINDOW; });
#endif
    connect(&proc, &QProcess::readyReadStandardOutput, this, &Engine::drain);
    connect(&proc, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this](int code, QProcess::ExitStatus)
            {
                drain();
                if (st == Stopping)
                {
                    finish();
                }
                else if (st != Idle)
                {
                    fail(QString("Xray завершился (код %1).\n%2").arg(code).arg(QString::fromUtf8(tail.right(2200))));
                }
            });
    connect(&proc, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError e)
            {
                if (e == QProcess::FailedToStart && st != Idle)
                    fail(proc.errorString());
            });
    connect(&timer, &QTimer::timeout, this, &Engine::tick);
    if (!QCoreApplication::arguments().contains("--qml-smoke-test"))
        timer.start(1000);
}
Engine::~Engine()
{
    stop();
    if (proc.state() != QProcess::NotRunning)
    {
        proc.kill();
        proc.waitForFinished(3000);
    }
    restore();
}
void Engine::set(State s, const QString& text)
{
    if (s != Online)
        lastProbeMs = -1;
    st = s;
    emit status(text);
    emit changed();
}
QString Engine::releaseReconnectGuard()
{
    if (busy())
        return {};
    if (const auto error = guard.release())
        return QString("Не удалось снять блокировку WFP (код 0x%1). Закройте MCAT.").arg(error, 0, 16);
    return {};
}
// Port allocation is provided by runtimepolicy; the actual listener PID
// is verified before using the selected port.
void Engine::start(const QString& x, const QStringList& ls, const Options& o)
{
    if (busy())
        return;
    try
    {
        requireCleanSystemProxy();
        proxyOwned = false;
        QFileInfo f(x);
        if (!f.isFile() || f.fileName().compare("xray.exe", Qt::CaseInsensitive) != 0)
        {
            set(Idle, "Проверьте путь к xray.exe в настройках: " + f.absoluteFilePath());
            return;
        }
        if (!trustedBundledCore(x))
            throw std::runtime_error("Bundled Xray/Wintun/assets failed integrity verification");
        if ((o.mode == "tun" || isAdmin()) && !protectedInstallLocation())
            throw std::runtime_error("TUN/elevated mode requires MCAT installed in Program Files\\MCAT");
        if (o.mode == "tun" && o.strict && (o.splitMode != SplitMode::Off || o.autoRuSplit))
            throw std::runtime_error("Strict TUN: disable split tunneling and direct domain routing first");
        if (o.mode == "tun")
        {
            const QString wintun = f.absolutePath() + "/wintun.dll";
            for (const QString& path : {f.absoluteFilePath(), wintun})
            {
                if (!QFileInfo(path).isFile())
                {
                    set(Idle, "Файл не найден: " + path);
                    return;
                }
                if (!peAmd64(path))
                {
                    set(Idle, "Требуется читаемый файл Windows AMD64: " + path);
                    return;
                }
            }
            if (!isAdmin())
            {
                set(Idle, "Для TUN нужны права администратора");
                QMessageBox prompt(QMessageBox::Question, "MCAT · TUN",
                                   "Перезапустить MCAT с правами администратора для работы в режиме TUN?",
                                   QMessageBox::NoButton);
                auto* restart = prompt.addButton("Перезапустить", QMessageBox::AcceptRole);
                auto* cancel = prompt.addButton("Отмена", QMessageBox::RejectRole);
                prompt.setDefaultButton(cancel);
                prompt.setEscapeButton(cancel);
                prompt.exec();
                if (prompt.clickedButton() != restart)
                    return;

                const auto program = QDir::toNativeSeparators(QCoreApplication::applicationFilePath()).toStdWString();
                SHELLEXECUTEINFOW launch{};
                launch.cbSize = sizeof(launch);
                launch.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
                launch.lpVerb = L"runas";
                launch.lpFile = program.c_str();
                launch.lpParameters = L"--elevated-restart";
                launch.nShow = SW_SHOWNORMAL;
                if (!ShellExecuteExW(&launch))
                {
                    const DWORD error = GetLastError();
                    set(Idle,
                        error == ERROR_CANCELLED
                            ? QStringLiteral("Перезапуск отменён")
                            : QString("Не удалось перезапустить MCAT (код Windows %1)").arg(error));
                    return;
                }
                QCoreApplication::quit();
                return;
            }
        }
        if (ls.isEmpty() || ls.size() > 30 || o.manual < -1 || o.manual >= ls.size())
            throw std::runtime_error("Invalid profile selection");
        httpPort = availableLoopbackPort(10809);
        if (o.mode == "local")
        {
            if (!availableLoopbackPort(10808))
                throw std::runtime_error(
                    "Local Proxy: SOCKS port 10808 is occupied; stop its owner or select TUN/System Proxy");
            if (!httpPort)
                throw std::runtime_error(
                    "Local Proxy: HTTP port 10809 is occupied; stop its owner or select TUN/System Proxy");
        }
        else if (!httpPort)
        {
            httpPort = availableLoopbackPort(0);
            if (!httpPort)
                throw std::runtime_error("No free loopback HTTP port");
            emit log(QString("Порт 10809 занят · MCAT использует свободный порт %1").arg(httpPort));
        }
        startupClock.start();
        stopError.clear();
        exe = f.absoluteFilePath();
        links = ls;
        opt = o;
        if (opt.mode == "tun" && opt.strict && opt.reconnectGuard)
        {
            if (const auto error = guard.arm(QDir::toNativeSeparators(f.canonicalFilePath()).toStdWString()))
                throw std::runtime_error(
                    QString("Не удалось включить блокировку WFP (код 0x%1)").arg(error, 0, 16).toStdString());
        }
        opt.excludedRoutes.clear();
        ++generation;
        resetRequests();
        proxySecret = newProxySecret();
        proxied.setProxy(opt.mode == "system" ? QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", quint16(httpPort))
                                              : QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", quint16(httpPort),
                                                              "mcat", proxySecret));
        if (opt.mode == "system")
            emit log("Compatibility mode: system HTTP proxy is accessible to local apps; use TUN for isolation.");
        tail.clear();
        pendingLog.clear();
        emit ip("—");
        if (o.manual >= 0)
        {
            const auto profile = parseProfile(ls.at(o.manual));
            emit log(QString("Маршрут %1 | %2").arg(o.manual + 1).arg(profile.network));
            startCore();
        }
        else
        {
            validationIndex = 0;
            set(Checking, "Проверка конфигураций маршрутов…");
            validateNextProfile();
        }
    }
    catch (const std::exception& e)
    {
        emit log(QString::fromUtf8(e.what()));
        set(Idle, "Ошибка: " + QString::fromUtf8(e.what()));
    }
}
void Engine::validateNextProfile()
{
    if (st != Checking)
        return;
    if (validationIndex >= links.size())
    {
        if (opt.excludedRoutes.size() >= links.size())
        {
            fail("Нет профилей, принятых Xray");
            return;
        }
        emit log(QString("Автоматический режим: %1/%2 конфигураций приняты Xray")
                     .arg(links.size() - opt.excludedRoutes.size())
                     .arg(links.size()));
        startCore();
        return;
    }
    QJsonObject config;
    try
    {
        if (!trustedBundledCore(exe))
            throw std::runtime_error("Core integrity check failed");
        Options candidate = opt;
        candidate.mode = "local";
        candidate.manual = validationIndex;
        candidate.excludedRoutes.clear();
        config = windowsRuntimeConfig(makeConfig(links, candidate), candidate, proxySecret, httpPort);
    }
    catch (const std::exception& error)
    {
        opt.excludedRoutes.insert(validationIndex);
        emit log(QString("Профиль %1: %2").arg(validationIndex + 1).arg(QString::fromUtf8(error.what())));
        ++validationIndex;
        const int session = generation;
        QTimer::singleShot(0, this,
                           [this, session]
                           {
                               if (session == generation && st == Checking)
                                   validateNextProfile();
                           });
        return;
    }
    set(Checking, QString("Проверка конфигурации %1/%2").arg(validationIndex + 1).arg(links.size()));
    validationTimedOut = false;
    validator.setProgram(exe);
    validator.setWorkingDirectory(QFileInfo(exe).absolutePath());
    deadline.start();
    if (!startCoreJson(validator, validatorJob, config, true) && st == Checking)
        fail("Cannot start isolated Xray validation process");
}
void Engine::startCore()
{
    try
    {
        if (!trustedBundledCore(exe))
            throw std::runtime_error("Core integrity check failed");
        const auto config = windowsRuntimeConfig(makeConfig(links, opt), opt, proxySecret, httpPort);
        proc.setProgram(exe);
        proc.setWorkingDirectory(QFileInfo(exe).absolutePath());
        set(Starting, "Запуск Xray / TUN…");
        deadline.start();
        if (!startCoreJson(proc, coreJob, config) && st != Idle && st != Stopping)
            fail("Cannot start isolated Xray process");
    }
    catch (const std::exception& error)
    {
        emit log(QString::fromUtf8(error.what()));
        stopError = QString::fromUtf8(error.what());
        finish();
    }
}
void Engine::drain()
{
    pendingLog += proc.readAllStandardOutput();
    const auto end = proc.state() == QProcess::NotRunning ? pendingLog.size() : pendingLog.lastIndexOf('\n') + 1;
    QByteArray raw = pendingLog.left(end);
    pendingLog.remove(0, end);
    if (pendingLog.size() > 65536)
    {
        pendingLog.clear();
        emit log("Слишком длинная строка Xray пропущена");
    }
    if (raw.isEmpty())
        return;
    auto safe = redactDiagnosticText(QString::fromUtf8(raw));
    if (!proxySecret.isEmpty())
        safe.replace(proxySecret, "[session credential]");
    const auto b = safe.toUtf8();
    tail += b;
    if (tail.size() > 16000)
        tail = tail.right(16000);
    // Do not persist destination-bearing native logs. The journal is in memory only.
    emit log(safe);
}
void Engine::restore()
{
    if (proxyOwned)
    {
        try
        {
            restoreProxy(backup, httpPort);
            proxyOwned = false;
        }
        catch (const std::exception& e)
        {
            emit log(QString::fromUtf8(e.what()));
        }
    }
}
void Engine::resetRequests()
{
    // Increment generation before calling this so aborted callbacks cannot
    // update state or start another request for the previous session.
    for (auto* manager : {&proxied, &local})
    {
        const auto replies = manager->findChildren<QNetworkReply*>();
        for (auto* reply : replies)
            if (reply->isRunning())
                reply->abort();
        manager->clearAccessCache();
    }
    probeBusy = metricsBusy = diagnosticBusy = exitIpPending = false;
    lastProbeMs = -1;
    healthSummary = "HTTPS: проверка ещё не выполнялась";
}
void Engine::finish()
{
    restore();
    ++generation;
    resetRequests();
    QFile::remove(configFile);
    QFile::remove(validationFile);
    proxySecret.clear();
    links.clear();
    proxied.setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", 10809));
    emit ip("—");
    set(Idle, stopError.isEmpty() ? QString("Отключено") : "Ошибка: " + stopError.left(300));
}
void Engine::stop()
{
    if (st == Idle || st == Stopping)
        return;
    const int session = ++generation;
    set(Stopping, "Отключение…");
    // Only the TUN permit is withdrawn. The baseline block survives core teardown and retries.
    if (const auto error = guard.updateTunnel(false))
        emit log(QString("Не удалось убрать разрешение для адаптера TUN (WFP 0x%1)").arg(error, 0, 16));
    resetRequests();
    restore();
    if (validator.state() != QProcess::NotRunning)
    {
        validator.kill();
        validator.waitForFinished(1000);
    }
    if (proc.state() == QProcess::NotRunning)
    {
        finish();
        return;
    }
    proc.terminate();
    QTimer::singleShot(1500, this,
                       [this, session]
                       {
                           if (session == generation && st == Stopping && proc.state() != QProcess::NotRunning)
                               proc.kill();
                       });
}
void Engine::fail(const QString& message)
{
    emit log(message);
    stopError = message;
    if (st == Stopping && proc.state() == QProcess::NotRunning)
        finish();
    else
        stop();
}
void Engine::tick()
{
    ++ticks;
    if (st == Checking)
    {
        if (validator.state() != QProcess::NotRunning && deadline.elapsed() > 8000)
        {
            validationTimedOut = true;
            validator.kill();
        }
        return;
    }
    if (st == Starting)
    {
        const bool listener =
            ownedLoopbackListener(proc, httpPort) && (opt.mode != "local" || ownedLoopbackListener(proc, 10808));
        if (const auto error = guard.updateTunnel(listener))
        {
            fail(QString("Не удалось обновить блокировку WFP (код 0x%1)").arg(error, 0, 16));
            return;
        }
        if (listener && (!guard.active() || guard.tunnelAllowed()))
        {
            emit log(QString("Локальный прокси готов через %1 мс").arg(startupClock.elapsed()));
            set(Degraded, "Проверка маршрута…");
            probe();
        }
        else if (deadline.elapsed() > 30000)
            fail(listener ? "Не удалось подтвердить адаптер MCAT-TUN для блокировки WFP"
                          : "Xray HTTP port did not open. See log.");
        return;
    }
    if (st != Online && st != Degraded)
        return;
    if (!ownedLoopbackListener(proc, httpPort))
    {
        fail("MCAT HTTP listener lost or replaced; stopping VPN");
        return;
    }
    if (guard.active())
    {
        if (const auto error = guard.updateTunnel(true))
        {
            fail(QString("Не удалось обновить блокировку WFP (код 0x%1)").arg(error, 0, 16));
            return;
        }
        if (!guard.tunnelAllowed())
        {
            fail("Адаптер MCAT-TUN недоступен; трафик вне туннеля остаётся заблокирован");
            return;
        }
    }
    if (ticks % 10 == 0)
        probe();
    // No unauthenticated metrics HTTP listener. Private stats IPC is pending.
}
void Engine::diagnostics()
{
    if (diagnosticBusy || (st != Online && st != Degraded))
        return;
    if (!ownedLoopbackListener(proc, httpPort))
    {
        fail("MCAT HTTP listener ownership changed");
        return;
    }
    diagnosticBusy = true;
    int g = generation;
    QNetworkRequest req(QUrl("https://speed.cloudflare.com/__down?bytes=1000000"));
    req.setTransferTimeout(30000);
    auto r = proxied.get(req);
    auto t = QSharedPointer<QElapsedTimer>::create();
    t->start();
    connect(r, &QNetworkReply::finished, this,
            [this, r, g, t]
            {
                if (g != generation)
                {
                    r->deleteLater();
                    return;
                }
                auto n = r->readAll().size();
                if (r->error() != QNetworkReply::NoError || n != 1000000)
                {
                    diagnosticBusy = false;
                    emit diagnostic("Download failed: " + r->errorString());
                    r->deleteLater();
                    return;
                }
                QString down = QString("Download: %1 bytes / %2 ms").arg(n).arg(t->elapsed());
                r->deleteLater();
                if (!ownedLoopbackListener(proc, httpPort))
                {
                    fail("MCAT HTTP listener ownership changed");
                    return;
                }
                QNetworkRequest u(QUrl("https://speed.cloudflare.com/__up"));
                u.setTransferTimeout(30000);
                u.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
                auto up = proxied.post(u, QByteArray(1024 * 1024, '\0'));
                t->restart();
                connect(up, &QNetworkReply::finished, this,
                        [this, up, g, t, down]
                        {
                            if (g == generation)
                            {
                                diagnosticBusy = false;
                                emit diagnostic(
                                    down + "\n" +
                                    (up->error() == QNetworkReply::NoError
                                         ? QString("Upload: HTTP %1 / %2 ms")
                                               .arg(up->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt())
                                               .arg(t->elapsed())
                                         : up->errorString()));
                            }
                            up->deleteLater();
                        });
            });
}
