#pragma once

#include <QJsonObject>
#include <QObject>
#include <QTcpSocket>

// 班牌端通信客户端：注册、心跳、接收内容包与命令并回执，断线自动重连
class QTimer;
class TerminalClient : public QObject
{
    Q_OBJECT
public:
    explicit TerminalClient(QObject *parent = nullptr);

    void connectToServer(const QString &host, quint16 port,
                         const QString &code, int classId);
    void disconnectFromServer();
    bool connected() const;

signals:
    void contentReceived(const QJsonObject &content);
    void commandReceived(QString action, QJsonObject params);
    void connectionChanged(bool online, const QString &message);
    void logLine(QString dir, QString type, QString payload);

private slots:
    void onConnected();
    void onReadyRead();
    void onDisconnected();
    void sendHeartbeat();

private:
    void sendMessage(const QJsonObject &msg);
    void sendState(const QString &page);

public:
    void reportPage(const QString &page);

private:
    QTcpSocket m_socket;
    QByteArray m_buffer;
    QTimer *m_hbTimer = nullptr;
    QTimer *m_retryTimer = nullptr;
    QString m_host;
    quint16 m_port = 0;
    QString m_code;
    int m_classId = 0;
    bool m_ready = false;
};
