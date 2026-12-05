#include "updater.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QVersionNumber>
#include <memory>
#ifdef Q_OS_WIN
#include "proxy.h"
#include <windows.h>
#include <bcrypt.h>
#include <QProcess>
#else
#include <QJniObject>
#endif

namespace
{
#ifdef Q_OS_WIN
    const QString assetName = "MCAT-Windows-x64-Setup.exe";

    bool verifyWindows(const QByteArray& message, const QByteArray& signature)
    {
        const auto modulus = QByteArray::fromHex(QByteArrayLiteral(MCAT_UPDATE_MODULUS));
        if (modulus.size() != 384 || signature.size() != 384)
            return false;
        BCRYPT_RSAKEY_BLOB header{BCRYPT_RSAPUBLIC_MAGIC, 3072, 3, 384, 0, 0};
        QByteArray blob(reinterpret_cast<const char*>(&header), sizeof(header));
        blob += QByteArray::fromHex("010001");
        blob += modulus;
        auto hash = QCryptographicHash::hash(message, QCryptographicHash::Sha256);
        BCRYPT_ALG_HANDLE alg = nullptr;
        BCRYPT_KEY_HANDLE key = nullptr;
        if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_RSA_ALGORITHM, nullptr, 0) != 0)
            return false;
        bool valid = false;
        if (BCryptImportKeyPair(alg, nullptr, BCRYPT_RSAPUBLIC_BLOB, &key, reinterpret_cast<PUCHAR>(blob.data()),
                                blob.size(), 0) == 0)
        {
            BCRYPT_PKCS1_PADDING_INFO padding{BCRYPT_SHA256_ALGORITHM};
            valid = BCryptVerifySignature(key, &padding, reinterpret_cast<PUCHAR>(hash.data()), hash.size(),
                                          reinterpret_cast<PUCHAR>(const_cast<char*>(signature.constData())),
                                          signature.size(), BCRYPT_PAD_PKCS1) == 0;
            BCryptDestroyKey(key);
        }
        BCryptCloseAlgorithmProvider(alg, 0);
        return valid;
    }
#else
    const QString assetName = "MCAT-Android-arm64.apk";
    constexpr auto activity = "org/mcat/vpn/McatActivity";
#endif
    QNetworkRequest request(const QUrl& url)
    {
        QNetworkRequest req(url);
        req.setTransferTimeout(30000);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setRawHeader("User-Agent", "MCAT/" MCAT_VERSION);
        return req;
    }
} // namespace

void Updater::finish(const QString& message)
{
    busy = false;
    status = message;
    emit changed();
}

void Updater::check(const QString& repository)
{
    if (busy)
        return;
    url.clear();
    version.clear();
    ready = false;
    static const QRegularExpression repoPattern("^[a-zA-Z0-9-]+/[a-zA-Z0-9_.-]+$");
    if (!repoPattern.match(repository).hasMatch())
        return finish("Укажите владелец/репозиторий");
    busy = true;
    status = "Проверка релиза…";
    emit changed();
    auto reply = network.get(request(QUrl("https://api.github.com/repos/" + repository + "/releases/latest")));
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, repository]
            {
                reply->deleteLater();
                if (reply->error())
                    return finish("Не удалось проверить релиз: " + reply->errorString());
                const auto release = QJsonDocument::fromJson(reply->readAll()).object();
                const auto tag = release.value("tag_name").toString();
                static const QRegularExpression tags(R"(^v?([0-9]+\.[0-9]+\.[0-9]+)$)");
                const auto match = tags.match(tag);
                if (!match.hasMatch() || release.value("draft").toBool() || release.value("prerelease").toBool())
                    return finish("Формат стабильного релиза не распознан");
                if (QVersionNumber::fromString(match.captured(1)) <= QVersionNumber::fromString(MCAT_VERSION))
                    return finish("Установлена актуальная версия");
                for (const auto& entry : release.value("assets").toArray())
                {
                    const auto asset = entry.toObject();
                    if (asset.value("name").toString() != assetName)
                        continue;
                    const auto hash = asset.value("digest").toString();
                    static const QRegularExpression sha("^sha256:([a-fA-F0-9]{64})$");
                    const auto digestMatch = sha.match(hash);
                    size = asset.value("size").toInteger();
                    if (!digestMatch.hasMatch() || size <= 0 || size > 1024LL * 1024 * 1024)
                        return finish("Некорректный размер или SHA-256 пакета " + tag);
                    digest = digestMatch.captured(1).toLatin1().toLower();
#ifdef Q_OS_WIN
                    static const QRegularExpression marker(R"((?:^|\n)MCAT-RSA-SHA256: ([A-Za-z0-9+/=]+)\r?(?:\n|$))");
                    signature =
                        QByteArray::fromBase64(marker.match(release.value("body").toString()).captured(1).toLatin1());
                    if (!verifyWindows(tag.toLatin1() + "\n" + assetName.toLatin1() + "\n" + digest + "\n", signature))
                        return finish("Подпись релиза " + tag + " не подтверждена. Проверьте ключ сборки.");
#else
                    static const QRegularExpression apkMarker(R"((?:^|\n)MCAT-APK-RSA-SHA256: ([A-Za-z0-9+/=]+)\r?(?:\n|$))");
                    const auto apkSignature = apkMarker.match(release.value("body").toString()).captured(1);
                    const auto modulus = QJniObject::fromString(QStringLiteral(MCAT_UPDATE_MODULUS));
                    const auto message = QJniObject::fromString(QString::fromLatin1(tag.toLatin1() + "\n" + assetName.toLatin1() + "\n" + digest + "\n"));
                    const auto sig = QJniObject::fromString(apkSignature);
                    if (!QJniObject::callStaticMethod<jboolean>(activity, "verifyReleaseSignature",
                        "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Z", modulus.object<jstring>(), message.object<jstring>(), sig.object<jstring>()))
                        return finish("Подпись APK-релиза не подтверждена");
#endif
                    url = QUrl("https://github.com/" + repository + "/releases/download/" + tag + "/" + assetName);
                    version = tag;
                    finish("Доступна версия " + tag);
                    emit available();
                    return;
                }
                finish("В релизе " + tag + " пока нет " + assetName);
            });
}

void Updater::download()
{
    if (busy || url.isEmpty() || ready)
        return;
#ifdef Q_OS_WIN
    if (isAdmin())
        return finish("Для установки обновления откройте MCAT без прав администратора.");
#endif
#ifdef Q_OS_ANDROID
    QString cache = QJniObject::callStaticObjectMethod(activity, "updateDirectory", "()Ljava/lang/String;").toString();
#else
    QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/updates";
#endif
    if (cache.isEmpty() || !QDir().mkpath(cache))
        return finish("Каталог загрузки недоступен");
    path = QDir(cache).filePath(assetName);
    auto file = std::make_shared<QSaveFile>(path);
    if (!file->open(QIODevice::WriteOnly))
        return finish(file->errorString());
    auto hash = std::make_shared<QCryptographicHash>(QCryptographicHash::Sha256);
    busy = true;
    status = "Загрузка " + version + "…";
    emit changed();
    auto reply = network.get(request(url));
    reply->setReadBufferSize(256 * 1024);
    auto consume = [this, reply, file, hash]
    {
        const auto chunk = reply->readAll();
        if (file->pos() + chunk.size() > size || file->write(chunk) != chunk.size())
            return false;
        hash->addData(chunk);
        return true;
    };
    connect(reply, &QIODevice::readyRead, this,
            [reply, consume]
            {
                if (!consume())
                    reply->abort();
            });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, file, hash, consume]
            {
                reply->deleteLater();
                if (reply->error())
                    return finish("Ошибка загрузки: " + reply->errorString());
                if (!consume() || file->pos() != size || hash->result().toHex() != digest)
                    return finish("Размер или SHA-256 загруженного пакета не совпадает");
                if (!file->commit())
                    return finish(file->errorString());
                ready = true;
                finish("Обновление готово к установке");
            });
}

void Updater::install()
{
    if (!ready || busy)
        return;
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file) || hash.result().toHex() != digest)
    {
        ready = false;
        return finish("Файл изменился. Скачайте обновление ещё раз.");
    }
#ifdef Q_OS_WIN
    if (!QProcess::startDetached(path, QStringList{}))
        return finish("Не удалось запустить установщик");
    QCoreApplication::quit();
#else
    const auto result =
        QJniObject::callStaticObjectMethod(activity, "installUpdate", "(Ljava/lang/String;)Ljava/lang/String;",
                                           QJniObject::fromString(path).object<jstring>());
    finish(result.toString());
#endif
}
