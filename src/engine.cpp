#include "engine.h"
#include "proxy.h"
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
    logFile = dataPath() + "/xray-v3.log";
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
static bool portOpen(int port)
{
    QTcpSocket s;
    s.connectToHost(QHostAddress::LocalHost, port);
    return s.waitForConnected(100);
}
void Engine::start(const QString& x, const QStringList& ls, const Options& o)
{
    if (busy())
        return;
    try
    {
        if (QFile::exists(backup) || QFile::exists(dataPath() + "/proxy-backup.json"))
            throw std::runtime_error("Restore system proxy first (v2 backup: use v2.4)");
        QFileInfo f(x);
        if (!f.isFile() || f.fileName().compare("xray.exe", Qt::CaseInsensitive) != 0)
        {
            set(Idle, "Проверьте путь к xray.exe в настройках: " + f.absoluteFilePath());
            return;
        }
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
        for (int p : {10808, 10809, 11090})
            if (portOpen(p))
                throw std::runtime_error("Local port already occupied; stop other VPN / MCAT");
        startupClock.start();
        stopError.clear();
        exe = f.absoluteFilePath();
        links = ls;
        opt = o;
        opt.excludedRoutes.clear();
        ++generation;
        resetRequests();
        tail.clear();
        emit ip("—");
        if (o.manual >= 0)
        {
            const auto profile = parseProfile(ls.at(o.manual));
            emit log(QString("Маршрут: %1 | %2 | %3:%4 | %5")
                         .arg(profile.name, profile.network, profile.address)
                         .arg(profile.port)
                         .arg(profile.security == "reality"
                                  ? QString("REALITY | SNI %1 | Flow %2")
                                        .arg(profile.sni, profile.flow.isEmpty() ? QString("none") : profile.flow)
                                  : QString("TLS | ALPN %1").arg(profile.alpn.join(','))));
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
    try
    {
        Options candidate = opt;
        candidate.mode = "local";
        candidate.manual = validationIndex;
        candidate.excludedRoutes.clear();
        writeJson(validationFile, makeConfig(links, candidate));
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
    validator.setArguments({"run", "-test", "-c", validationFile});
    deadline.start();
    validator.start();
}
void Engine::startCore()
{
    try
    {
        writeJson(configFile, makeConfig(links, opt));
        proc.setProgram(exe);
        proc.setWorkingDirectory(QFileInfo(exe).absolutePath());
        proc.setArguments({"run", "-c", configFile});
        set(Starting, "Запуск Xray / TUN…");
        deadline.start();
        proc.start();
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
    auto b = proc.readAllStandardOutput();
    tail += b;
    if (tail.size() > 16000)
        tail = tail.right(16000);
    QFile f(logFile);
    if (f.open(QIODevice::Append))
        f.write(b);
    emit log(QString::fromUtf8(b));
}
void Engine::restore()
{
    if (proxyOwned)
    {
        try
        {
            restoreProxy(backup);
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
        manager->clearConnectionCache();
    }
    probeBusy = metricsBusy = diagnosticBusy = exitIpPending = false;
    lastProbeMs = -1;
}
void Engine::finish()
{
    restore();
    ++generation;
    resetRequests();
    QFile::remove(configFile);
    QFile::remove(validationFile);
    emit ip("—");
    set(Idle, stopError.isEmpty() ? QString("Отключено") : "Ошибка: " + stopError.left(300));
}
void Engine::stop()
{
    if (st == Idle || st == Stopping)
        return;
    const int session = ++generation;
    set(Stopping, "Отключение…");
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
        if (proc.state() == QProcess::Running && portOpen(10809))
        {
            emit log(QString("Локальный прокси готов через %1 мс").arg(startupClock.elapsed()));
            set(Degraded, "Проверка маршрута…");
            probe();
        }
        else if (deadline.elapsed() > 30000)
            fail("Xray HTTP port did not open. See log.");
        return;
    }
    if (st != Online && st != Degraded)
        return;
    if (ticks % 10 == 0)
        probe();
    if (ticks % 2 || metricsBusy)
        return;
    metricsBusy = true;
    int g = generation;
    QNetworkRequest req(QUrl("http://127.0.0.1:11090/debug/vars"));
    req.setTransferTimeout(2500);
    auto r = local.get(req);
    connect(r, &QNetworkReply::finished, this,
            [this, r, g]
            {
                if (g == generation)
                {
                    metricsBusy = false;
                    if (r->error() == QNetworkReply::NoError)
                    {
                        auto d = QJsonDocument::fromJson(r->readAll());
                        if (d.isObject())
                            emit metrics(d.object());
                    }
                }
                r->deleteLater();
            });
}
void Engine::probe()
{
    if (probeBusy || (st != Online && st != Degraded))
        return;
    probeBusy = true;
    const int session = generation;
    QNetworkRequest request(QUrl("https://www.gstatic.com/generate_204"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setTransferTimeout(6000);
    healthClock.start();
    auto* reply = proxied.get(request);
    connect(
        reply, &QNetworkReply::finished, this,
        [this, reply, session]
        {
            reply->deleteLater();
            if (session != generation)
                return;
            probeBusy = false;
            if (reply->error() != QNetworkReply::NoError ||
                reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 204)
            {
                set(Degraded, "HTTPS-проверка не прошла · повторная проверка");
                emit healthFailed();
                emit log(QString("HTTPS-проверка: HTTP %1, %2")
                             .arg(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt())
                             .arg(reply->errorString()));
                return;
            }
            try
            {
                if (opt.mode == "system" && !proxyOwned)
                {
                    enableProxy(backup);
                    proxyOwned = true;
                }
                if (st != Online)
                {
                    emit log(
                        QString("HTTPS через прокси подтверждён через %1 мс от запуска").arg(startupClock.elapsed()));
                }
                lastProbeMs = int(qMin<qint64>(healthClock.elapsed(), 60000));
                set(Online, "Подключено");
                refreshExitIp();
            }
            catch (const std::exception& error)
            {
                fail(QString::fromUtf8(error.what()));
            }
        });
}

void Engine::refreshExitIp()
{
    if (exitIpPending)
        return;
    exitIpPending = true;
    const int session = generation;
    QNetworkRequest request(QUrl("https://api.ipify.org"));
    request.setTransferTimeout(10000);
    auto* reply = proxied.get(request);
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, session]
            {
                reply->deleteLater();
                if (session != generation)
                    return;
                exitIpPending = false;
                QHostAddress address;
                const QString value = QString::fromUtf8(reply->readAll()).trimmed();
                emit ip(reply->error() == QNetworkReply::NoError && address.setAddress(value) ? value
                                                                                              : QStringLiteral("—"));
            });
}
void Engine::diagnostics()
{
    if (diagnosticBusy || (st != Online && st != Degraded))
        return;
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
