#pragma once
#include <QByteArray>
#include <QJsonArray>
#include <QString>
#include <QJsonObject>

namespace mcat
{
    QJsonArray openManualProfiles(const QJsonObject& settings);
    QByteArray manualProfilePayload(const QJsonArray& profiles);
    void sealManualProfiles(QJsonObject& settings, const QByteArray& payload);
} // namespace mcat
