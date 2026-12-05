#include "profilevault.h"
#include "config.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <iostream>
#include <stdexcept>

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const QString link =
        "vless://"
        "11111111-2222-4333-8444-555555555555@example.org:443?encryption=none&security=tls&type=ws&path=%2Fvpn#Test";
    const QJsonArray original{link};
    QJsonObject settings{{"routes", original}, {"mode", "tun"}};
    auto check = [](bool ok, const char* reason)
    {
        if (!ok)
            throw std::runtime_error(reason);
    };
    try
    {
        check(mcat::openManualProfiles(settings) == original, "legacy read");
        mcat::sealManualProfiles(settings, mcat::manualProfilePayload(original));
        check(!settings.contains("routes") && settings.contains("routes_sealed"), "migration removes plaintext field");
        check(!QJsonDocument(settings).toJson().contains(link.toUtf8()), "plaintext not persisted");
        check(mcat::openManualProfiles(settings) == original, "DPAPI roundtrip");
        check(settings.value("mode").toString() == "tun", "unrelated setting retained");
        const auto saved = settings;
        bool invalidRejected = false;
        try
        {
            mcat::sealManualProfiles(settings, QByteArray("invalid"));
        }
        catch (...)
        {
            invalidRejected = true;
        }
        check(invalidRejected && settings == saved, "invalid input preserves state");
        settings["routes_sealed"] = "broken ciphertext";
        settings["routes"] = original; // corrupt sealed data must not fall back to plaintext
        bool corruptRejected = false;
        try
        {
            mcat::openManualProfiles(settings);
        }
        catch (...)
        {
            corruptRejected = true;
        }
        check(corruptRejected, "corrupt protected data must be rejected");
        const auto redacted = redactDiagnosticText("error: " + link + " 11111111-2222-4333-8444-555555555555");
        check(!redacted.contains(link) && !redacted.contains("11111111-2222-4333-8444-555555555555"), "log redaction");
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
