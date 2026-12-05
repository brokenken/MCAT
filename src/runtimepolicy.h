#pragma once
#include "config.h"

QString newProxySecret();
int availableLoopbackPort(int preferred);
QJsonObject windowsRuntimeConfig(QJsonObject config, const Options& options, const QString& secret,
                                 int httpPort = 10809);
QJsonObject authenticatedProbeConfig(const QString& link, int port, const QString& secret);
