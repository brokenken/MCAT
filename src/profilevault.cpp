#include "profilevault.h"
#include "secretstore.h"
#include "config.h"
#include <QJsonDocument>
#include <stdexcept>

namespace mcat
{
    QByteArray manualProfilePayload(const QJsonArray& profiles)
    {
        if (profiles.size() > 30)
            throw std::runtime_error("Profile limit");
        for (const auto& profile : profiles)
        {
            if (!profile.isString())
                throw std::runtime_error("Invalid profile");
            parseProfile(profile.toString());
        }
        return QJsonDocument(profiles).toJson(QJsonDocument::Compact);
    }
    QJsonArray openManualProfiles(const QJsonObject& settings)
    {
        if (!settings.contains("routes_sealed"))
        {
            if (settings.contains("routes") && !settings.value("routes").isArray())
                throw std::runtime_error("Invalid legacy profiles");
            const auto profiles = settings.value("routes").toArray();
            manualProfilePayload(profiles);
            return profiles;
        }
        const auto blob = QByteArray::fromBase64Encoding(settings.value("routes_sealed").toString().toLatin1(),
                                                         QByteArray::AbortOnBase64DecodingErrors);
        if (!blob || blob.decoded.isEmpty())
            throw std::runtime_error("Invalid protected profiles");
        const auto payload = unprotectSecret(blob.decoded);
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(payload, &err);
        if (err.error != QJsonParseError::NoError || !doc.isArray())
            throw std::runtime_error("Invalid protected profiles");
        const auto profiles = doc.array();
        manualProfilePayload(profiles);
        return profiles;
    }
    void sealManualProfiles(QJsonObject& settings, const QByteArray& payload)
    {
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(payload, &err);
        if (err.error != QJsonParseError::NoError || !doc.isArray())
            throw std::runtime_error("Invalid profile payload");
        manualProfilePayload(doc.array());
        const auto sealed = protectSecret(payload);
        if (sealed.isEmpty())
            throw std::runtime_error("Secure storage unavailable");
        settings["routes_sealed"] = QString::fromLatin1(sealed.toBase64());
        settings.remove("routes");
    }
} // namespace mcat
