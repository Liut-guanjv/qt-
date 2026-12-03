#include "net/TerminalClient.h"

#include "config.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QTimer>

TerminalClient::TerminalClient(QObject *parent)
    : QObject(parent)
{
    connect(&m_socket, &QTcpSocket::connected, this, &TerminalClient::onConnected);
    connect(&m_socket, &QTcpSocket::readyRead, this, &TerminalClient::onReadyRead);
    connect(&m_socket, &QTcpSocket::disconnected, this, &TerminalClient::onDisconnected);

    m_hbTimer = new QTimer(this);
    m_hbTimer->setInterval(cfg::HEARTBEAT_SECONDS * 1000);
    connect(m_hbTimer, &QTimer::timeout, this, &TerminalClient::sendHeartbeat);

    m_retryTimer = new QTimer(this);
    m_retryTimer->setInterval(3000);
    m_retryTimer->setSingleShot(true);
    connect(m_retryTimer, &QTimer::timeout, this, [this] {
        if (!m_host.isEmpty() && m_socket.state() == QAbstractSocket::UnconnectedState)
            m_socket.connectToHost(m_host, m_port);
    });
}

void TerminalClient::connectToServer(const QString &host, quint16 port,
                                     const QString &code, int classId)
{
    m_host = host;
    m_port = port;
    m_code = code;
    m_classId = classId;
    m_ready = false;
    m_socket.abort();
    m_socket.connectToHost(host, port);
}

void TerminalClient::disconnectFromServer()
{
    m_hbTimer->stop();
    m_retryTimer->stop();
    m_ready = false;
    m_socket.disconnectFromHost();
}

bool TerminalClient::connected() const
{
    return m_ready && m_socket.state() == QAbstractSocket::ConnectedState;
}

void TerminalClient::onConnected()
{
    sendMessage(QJsonObject{{"type", "hello"},
                            {"device", m_code},
                            {"classId", m_classId},
                            {"ts", QDateTime::currentMSecsSinceEpoch()}});
    emit logLine("→", "hello", QStringLiteral("向服务端注册终端 %1（班级ID=%2）")
                                  .arg(m_code).arg(m_classId));
}

void TerminalClient::onReadyRead()
{
    m_buffer += m_socket.readAll();
    int idx;
    while ((idx = m_buffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_buffer.left(idx);
        m_buffer.remove(0, idx + 1);
        if (line.trimmed().isEmpty())
            continue;
        const QJsonObject msg = QJsonDocument::fromJson(line).object();
        const QString type = msg.value("type").toString();

        if (type == "hello_ack") {
            m_ready = true;
            m_hbTimer->start();
            emit connectionChanged(true, QStringLiteral("已连接 %1:%2").arg(m_host).arg(m_port));
            emit logLine("←", "hello_ack", "服务端已确认注册");
        } else if (type == "hb_ack") {
            // 心跳应答：仅用于演示链路正常，界面不额外提示
            emit logLine("←", "hb_ack", "心跳应答");
        } else if (type == "content") {
            emit logLine("←", "content", "收到内容包 " +
                         msg.value("payload").toObject().value("generatedAt").toString());
            emit contentReceived(msg.value("payload").toObject());
            sendMessage(QJsonObject{{"type", "ack"}, {"seq", msg.value("seq")},
                                    {"action", "content"}, {"ok", true},
                                    {"detail", "内容已应用"}});
        } else if (type == "cmd") {
            const QString action = msg.value("action").toString();
            emit logLine("←", "cmd", action);
            emit commandReceived(action, msg.value("params").toObject());
            sendMessage(QJsonObject{{"type", "ack"}, {"seq", msg.value("seq")},
                                    {"action", action}, {"ok", true},
                                    {"detail", "命令已执行"}});
        }
    }
}

void TerminalClient::onDisconnected()
{
    const bool was = m_ready;
    m_ready = false;
    m_hbTimer->stop();
    if (was)
        emit connectionChanged(false, "与服务端断开，3 秒后重连");
    if (!m_host.isEmpty())
        m_retryTimer->start();
}

void TerminalClient::sendHeartbeat()
{
    if (m_socket.state() != QAbstractSocket::ConnectedState)
        return;
    sendMessage(QJsonObject{{"type", "hb"}, {"device", m_code},
                            {"ts", QDateTime::currentMSecsSinceEpoch()}});
}

void TerminalClient::reportPage(const QString &page)
{
    if (m_socket.state() != QAbstractSocket::ConnectedState)
        return;
    sendState(page);
}

void TerminalClient::sendState(const QString &page)
{
    sendMessage(QJsonObject{{"type", "state"}, {"device", m_code}, {"page", page}});
}

void TerminalClient::sendMessage(const QJsonObject &msg)
{
    if (m_socket.state() != QAbstractSocket::ConnectedState)
        return;
    QByteArray line = QJsonDocument(msg).toJson(QJsonDocument::Compact);
    line.append('\n');
    m_socket.write(line);
}
