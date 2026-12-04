#pragma once
#include <QThread>
#include <QStringList>

class RouteProbe final : public QThread
{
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
