#pragma once

#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QTcpServer>

class QTcpSocket;
class QTimer;

// 管理端的通信服务：接受班牌终端连接、收发 JSON 消息、维护在线状态并落库日志
class BulletinServer : public QObject
{
    Q_OBJECT
public:
    struct Conn {
        QString code;
        int classId = 0;
        QString ip;
        qint64 lastHb = 0;
        QString page;
        QByteArray buffer;
    };

    explicit BulletinServer(QObject *parent = nullptr);

    bool listen(quint16 port);
    void stop();
    quint16 port() const { return m_port; }
    QStringList onlineCodes() const;
    int onlineCount() const;

    void pushContent(const QString &code, int classId);
    void pushAll();
    void sendCommand(const QString &code, const QString &action,
                     const QJsonObject &params = {});
    void broadcastCommand(const QString &action, const QJsonObject &params = {});

signals:
    void logLine(const QString &ts, const QString &dir, const QString &terminal,
                 const QString &type, const QString &payload);
    void terminalStateChanged(const QString &code, bool online, const QString &ip,
                              const QString &page);
    void ackReceived(const QString &code, QString action, bool ok, const QString &detail);

private slots:
    void onNewConnection();
    void onReadyRead();
    void onDisconnected();
    void checkHeartbeats();

private:
    void handleMessage(QTcpSocket *sock, const QJsonObject &msg);
    void send(QTcpSocket *sock, const QJsonObject &msg);
    void logMsg(const QString &dir, const QString &terminal, const QString &type,
                const QString &payload);
    void markOffline(QTcpSocket *sock, const QString &reason);

    QTcpServer m_server;
    QMap<QTcpSocket *, Conn> m_conns;
    QTimer *m_watchdog = nullptr;
    quint16 m_port = 0;
};
