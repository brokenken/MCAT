#pragma once
#include <QByteArray>

QByteArray protectSecret(const QByteArray& plain);
QByteArray unprotectSecret(const QByteArray& sealed);
