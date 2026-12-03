#include "net/BulletinServer.h"

#include "config.h"
#include "db/Database.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlQuery>
#include <QTcpSocket>
#include <QTimer>

BulletinServer::BulletinServer(QObject *parent)
    : QObject(parent)
{
    connect(&m_server, &QTcpServer::newConnection, this, &BulletinServer::onNewConnection);

    m_watchdog = new QTimer(this);
    m_watchdog->setInterval(2000);
    connect(m_watchdog, &QTimer::timeout, this, &BulletinServer::checkHeartbeats);
}

bool BulletinServer::listen(quint16 port)
{
    if (m_server.isListening())
        return true;
    if (!m_server.listen(QHostAddress::AnyIPv4, port)) {
        m_port = 0;
        return false;
    }
    m_port = m_server.serverPort();
    m_watchdog->start();
    return true;
}

void BulletinServer::stop()
{
    m_watchdog->stop();
    // 先摘掉连接表再断开，否则 disconnected 信号里的 markOffline 会改写正在遍历的容器
    const auto sockets = m_conns.keys();
    m_conns.clear();
    for (QTcpSocket *sock : sockets) {
        sock->disconnect(this);
        sock->disconnectFromHost();
        sock->deleteLater();
    }
    m_server.close();
}

QStringList BulletinServer::onlineCodes() const
{
    QStringList list;
    for (auto it = m_conns.constBegin(); it != m_conns.constEnd(); ++it)
        if (!it.value().code.isEmpty())
            list << it.value().code;
    return list;
}

int BulletinServer::onlineCount() const
{
    return onlineCodes().size();
}

void BulletinServer::onNewConnection()
{
    while (QTcpSocket *sock = m_server.nextPendingConnection()) {
        Conn c;
        c.ip = sock->peerAddress().toString();
        m_conns.insert(sock, c);
        connect(sock, &QTcpSocket::readyRead, this, &BulletinServer::onReadyRead);
        connect(sock, &QTcpSocket::disconnected, this, &BulletinServer::onDisconnected);
        logMsg("→", c.ip, "connect", QStringLiteral("来自 %1 的连接已建立").arg(c.ip));
    }
}

void BulletinServer::onReadyRead()
{
    auto *sock = qobject_cast<QTcpSocket *>(sender());
    if (!sock || !m_conns.contains(sock))
        return;

    Conn &c = m_conns[sock];
    c.buffer += sock->readAll();

    int idx;
    while ((idx = c.buffer.indexOf('\n')) >= 0) {
        const QByteArray line = c.buffer.left(idx);
        c.buffer.remove(0, idx + 1);
        if (line.trimmed().isEmpty())
            continue;

        QJsonParseError err{};
        const auto doc = QJsonDocument::fromJson(line, &err);
        if (err.error != QJsonParseError::NoError) {
            logMsg("←", c.code.isEmpty() ? c.ip : c.code, "bad_json",
                   QStringLiteral("解析失败：%1；原文 %2")
                       .arg(err.errorString(), QString::fromUtf8(line.left(120))));
            continue;
        }
        handleMessage(sock, doc.object());
    }
}

void BulletinServer::handleMessage(QTcpSocket *sock, const QJsonObject &msg)
{
    Conn &c = m_conns[sock];
    const QString type = msg.value("type").toString();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    if (type == "hello") {
        c.code = msg.value("device").toString();
        c.classId = msg.value("classId").toInt();
        c.lastHb = now;
        logMsg("←", c.code, "hello",
               QStringLiteral("终端注册：班级ID=%1，地址=%2").arg(c.classId).arg(c.ip));

        QJsonObject ack{{"type", "hello_ack"},
                        {"code", c.code},
                        {"serverTime", QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss")}};
        send(sock, ack);

        QSqlQuery q(Database::instance().db());
        q.prepare("UPDATE terminal SET online=1, ip=?, last_hb=? WHERE code=?");
        q.addBindValue(c.ip);
        q.addBindValue(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
        q.addBindValue(c.code);
        q.exec();

        emit terminalStateChanged(c.code, true, c.ip, c.page.isEmpty() ? "课表" : c.page);
        pushContent(c.code, c.classId);   // 上线即下发一次内容（离线缓存之后可用）
        return;
    }

    if (type == "hb") {
        c.lastHb = now;
        send(sock, QJsonObject{{"type", "hb_ack"}, {"ts", now}});
        QSqlQuery q(Database::instance().db());
        q.prepare("UPDATE terminal SET last_hb=? WHERE code=?");
        q.addBindValue(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
        q.addBindValue(c.code);
        q.exec();
        return;
    }

    if (type == "ack") {
        const QString action = msg.value("action").toString();
        const bool ok = msg.value("ok").toBool(true);
        const QString detail = msg.value("detail").toString();
        logMsg("←", c.code, "ack",
               QStringLiteral("命令 %1 执行%2 %3").arg(action, ok ? "成功" : "失败", detail));
        emit ackReceived(c.code, action, ok, detail);

        QSqlQuery q(Database::instance().db());
        q.prepare("INSERT INTO publish_log(ts,terminal,action,detail,result) VALUES(?,?,?,?,?)");
        q.addBindValue(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
        q.addBindValue(c.code);
        q.addBindValue(action);
        q.addBindValue(detail);
        q.addBindValue(ok ? "成功" : "失败");
        q.exec();
        return;
    }

    if (type == "state") {
        c.page = msg.value("page").toString();
        logMsg("←", c.code, "state", QStringLiteral("当前页面：%1").arg(c.page));
        QSqlQuery q(Database::instance().db());
        q.prepare("UPDATE terminal SET current_page=? WHERE code=?");
        q.addBindValue(c.page);
        q.addBindValue(c.code);
        q.exec();
        emit terminalStateChanged(c.code, true, c.ip, c.page);
        return;
    }

    logMsg("←", c.code, type.isEmpty() ? "unknown" : type,
           QString::fromUtf8(QJsonDocument(msg).toJson(QJsonDocument::Compact)).left(200));
}

void BulletinServer::send(QTcpSocket *sock, const QJsonObject &msg)
{
    QByteArray line = QJsonDocument(msg).toJson(QJsonDocument::Compact);
    line.append('\n');
    sock->write(line);
}

void BulletinServer::pushContent(const QString &code, int classId)
{
    QJsonObject content = QJsonDocument::fromVariant(
                              Database::instance().buildContent(classId)).object();
    const QJsonObject msg{{"type", "content"},
                          {"seq", QDateTime::currentMSecsSinceEpoch()},
                          {"payload", content}};

    bool sent = false;
    for (auto it = m_conns.begin(); it != m_conns.end(); ++it) {
        if (!code.isEmpty() && it.value().code != code)
            continue;
        if (code.isEmpty() && it.value().classId != classId)
            continue;
        send(it.key(), msg);
        sent = true;
        logMsg("→", it.value().code, "content",
               QStringLiteral("下发内容包：课表%1条、公告%2条、图片%3张、视频%4个")
                   .arg(content.value("courses").toArray().size())
                   .arg(content.value("notices").toArray().size())
                   .arg(content.value("images").toArray().size())
                   .arg(content.value("videos").toArray().size()));
    }
    if (!sent)
        logMsg("→", code.isEmpty() ? QStringLiteral("全部") : code, "content",
               "终端不在线，内容已跳过（下次上线自动补发）");
}

void BulletinServer::pushAll()
{
    QMap<QString, int> byCode;
    for (auto it = m_conns.constBegin(); it != m_conns.constEnd(); ++it)
        if (!it.value().code.isEmpty())
            byCode.insert(it.value().code, it.value().classId);
    for (auto it = byCode.constBegin(); it != byCode.constEnd(); ++it)
        pushContent(it.key(), it.value());
}

void BulletinServer::sendCommand(const QString &code, const QString &action,
                                 const QJsonObject &params)
{
    const QJsonObject msg{{"type", "cmd"},
                          {"seq", QDateTime::currentMSecsSinceEpoch()},
                          {"action", action},
                          {"params", params}};
    bool found = false;
    for (auto it = m_conns.begin(); it != m_conns.end(); ++it) {
        if (it.value().code != code)
            continue;
        send(it.key(), msg);
        found = true;
        logMsg("→", code, "cmd", QStringLiteral("%1 %2").arg(action,
               QString::fromUtf8(QJsonDocument(params).toJson(QJsonDocument::Compact))));
    }
    if (!found)
        logMsg("→", code, "cmd", QStringLiteral("%1 下发失败：终端离线").arg(action));
}

void BulletinServer::broadcastCommand(const QString &action, const QJsonObject &params)
{
    const QStringList codes = onlineCodes();
    for (const QString &c : codes)
        sendCommand(c, action, params);
}

void BulletinServer::checkHeartbeats()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (auto it = m_conns.begin(); it != m_conns.end(); ++it) {
        const Conn &c = it.value();
        if (c.code.isEmpty() || c.lastHb == 0)
            continue;
        if (now - c.lastHb > cfg::OFFLINE_SECONDS * 1000LL)
            markOffline(it.key(), QStringLiteral("心跳超时"));
    }
}

void BulletinServer::markOffline(QTcpSocket *sock, const QString &reason)
{
    const Conn c = m_conns.take(sock);
    sock->disconnect(this);
    sock->disconnectFromHost();

    QSqlQuery q(Database::instance().db());
    q.prepare("UPDATE terminal SET online=0 WHERE code=?");
    q.addBindValue(c.code);
    q.exec();

    logMsg("←", c.code, "offline", reason);
    emit terminalStateChanged(c.code, false, c.ip, c.page);
}

void BulletinServer::onDisconnected()
{
    auto *sock = qobject_cast<QTcpSocket *>(sender());
    if (!sock)
        return;
    if (m_conns.contains(sock))
        markOffline(sock, "连接断开");
    sock->deleteLater();
}

void BulletinServer::logMsg(const QString &dir, const QString &terminal,
                            const QString &type, const QString &payload)
{
    const QString ts = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
    QSqlQuery q(Database::instance().db());
    q.prepare("INSERT INTO msg_log(ts,direction,terminal,type,payload) VALUES(?,?,?,?,?)");
    q.addBindValue(ts);
    q.addBindValue(dir);
    q.addBindValue(terminal);
    q.addBindValue(type);
    q.addBindValue(payload.left(500));
    q.exec();

    emit logLine(ts, dir, terminal, type, payload);
}
