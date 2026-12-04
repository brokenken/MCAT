#pragma once
#include <QObject>
#include <QNetworkAccessManager>
#include <QUrl>

class Updater : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString status READ currentStatus NOTIFY changed)
    Q_PROPERTY(QString version READ releaseVersion NOTIFY changed)
    Q_PROPERTY(bool busy READ isBusy NOTIFY changed)
    Q_PROPERTY(bool ready READ isReady NOTIFY changed)
public:
    QString currentStatus() const { return status; }
    QString releaseVersion() const { return version; }
    bool isBusy() const { return busy; }
    bool isReady() const { return ready; }
    Q_INVOKABLE void check(const QString& repository);
    Q_INVOKABLE void download();
    Q_INVOKABLE void install();
signals:
    void changed();
    void available();

private:
    void finish(const QString& message);
    QNetworkAccessManager network;
    QString status, version, path;
    QByteArray digest, signature;
    QUrl url;
    qint64 size = 0;
    bool busy = false, ready = false;
};
