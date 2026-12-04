#include "secretstore.h"
#include <QString>
#include <stdexcept>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincrypt.h>

static QByteArray crypt(const QByteArray& data, bool encrypt)
{
    DATA_BLOB input{DWORD(data.size()), reinterpret_cast<BYTE*>(const_cast<char*>(data.constData()))}, output{};
    BOOL ok = encrypt
        ? CryptProtectData(&input, L"MCAT subscription", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output)
        : CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output);
    if (!ok)
        throw std::runtime_error("Secure storage unavailable");
    QByteArray result(reinterpret_cast<const char*>(output.pbData), qsizetype(output.cbData));
    SecureZeroMemory(output.pbData, output.cbData);
    LocalFree(output.pbData);
    return result;
}
#elif defined(Q_OS_ANDROID)
#include <QJniObject>
static QByteArray crypt(const QByteArray& data, bool encrypt)
{
    auto in = QJniObject::fromString(QString::fromLatin1(data.toBase64()));
    const auto out = QJniObject::callStaticObjectMethod("org/mcat/vpn/SecretStore", "transform",
                                                        "(Ljava/lang/String;Z)Ljava/lang/String;", in.object<jstring>(),
                                                        jboolean(encrypt))
                         .toString();
    if (out.isEmpty())
        throw std::runtime_error("Secure storage unavailable");
    return QByteArray::fromBase64(out.toLatin1());
}
#endif
QByteArray protectSecret(const QByteArray& plain) { return crypt(plain, true); }
QByteArray unprotectSecret(const QByteArray& sealed) { return crypt(sealed, false); }
