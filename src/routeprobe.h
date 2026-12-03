#pragma once
#include <QThread>
#include <QStringList>

// A real HTTPS request via a disposable, single-profile Xray instance.
// This never starts TUN or changes the system proxy.
class RouteProbe final : public QThread {
    Q_OBJECT
public:
    RouteProbe(QString executable, QStringList profiles);
signals:
    void result(QString key, QString status);
protected:
    void run() override;
private:
    QString executable;
    QStringList profiles;
};
