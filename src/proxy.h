#pragma once
#include <QString>

bool isAdmin();
void enableProxy(const QString& backup);
void restoreProxy(const QString& backup);
bool peAmd64(const QString& file);
bool confirmCleanSystemProxy();
void requireCleanSystemProxy();
