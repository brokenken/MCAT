#pragma once
#include <QString>

bool isAdmin();
void enableProxy(const QString& backup, int httpPort = 10809);
void restoreProxy(const QString& backup, int httpPort = 10809);
bool peAmd64(const QString& file);
bool confirmCleanSystemProxy();
void requireCleanSystemProxy();
