#include "config.h"
#include "db/Database.h"
#include "net/BulletinServer.h"
#include "net/TerminalClient.h"
#include "ui/AdminWindow.h"
#include "ui/DisplayWindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlQuery>
#include <QTcpSocket>
#include <QTimer>
#include <QtGlobal>
#include <cstdio>

namespace {

QString dbPath()
{
    return QCoreApplication::applicationDirPath() + "/data/bulletin.db";
}

void prepareDb()
{
    Database::instance().open(dbPath());
    Database::instance().seedIfEmpty();
}

// ---------------------------------------------------------------------------
// 自检：数据库、内容包、协议、TCP 回环
// ---------------------------------------------------------------------------
int g_pass = 0;
int g_fail = 0;

QStringList g_lines;

void flushLog()
{
    QFile f(QCoreApplication::applicationDirPath() + "/selftest.log");
    if (f.open(QIODevice::WriteOnly | QIODevice::Text))
        f.write(g_lines.join('\n').toUtf8() + "\n");
}

void check(bool ok, const QString &name, const QString &detail = {})
{
    g_lines << QStringLiteral("[%1] %2 %3").arg(ok ? "PASS" : "FAIL", name, detail);
    flushLog();
    if (ok) {
        ++g_pass;
        std::printf("[PASS] %s %s\n", qPrintable(name), qPrintable(detail));
    } else {
        ++g_fail;
        std::printf("[FAIL] %s %s\n", qPrintable(name), qPrintable(detail));
    }
    std::fflush(stdout);
}

int runSelfTest()
{
    prepareDb();
    auto &db = Database::instance();

    // 1. 数据库结构
    check(db.db().isOpen(), "SQLite 已打开", db.filePath());
    QSqlQuery q(db.db());
    q.exec("SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%'");
    const int tables = q.next() ? q.value(0).toInt() : 0;
    check(tables >= 8, "业务表已创建", QStringLiteral("共 %1 张").arg(tables));

    // 2. 示例数据
    auto count = [&](const QString &sql) {
        QSqlQuery c(db.db());
        return (c.exec(sql) && c.next()) ? c.value(0).toInt() : -1;
    };
    check(count("SELECT COUNT(*) FROM class") >= 3, "班级数据",
          QString::number(count("SELECT COUNT(*) FROM class")));
    check(count("SELECT COUNT(*) FROM course") >= 20, "课表数据",
          QString::number(count("SELECT COUNT(*) FROM course")));
    check(count("SELECT COUNT(*) FROM notice") >= 3, "公告数据",
          QString::number(count("SELECT COUNT(*) FROM notice")));
    check(count("SELECT COUNT(*) FROM terminal") >= 3, "终端数据",
          QString::number(count("SELECT COUNT(*) FROM terminal")));

    // 3. 内容包
    const QVariantMap content = db.buildContent(1);
    check(content.value("class").toMap().value("name").toString() == "计算机2401",
          "内容包带班级信息", content.value("class").toMap().value("name").toString());
    check(!content.value("courses").toList().isEmpty(), "内容包含课表",
          QString::number(content.value("courses").toList().size()) + " 节");
    check(!content.value("notices").toList().isEmpty(), "内容包含公告",
          QString::number(content.value("notices").toList().size()) + " 条");
    check(!content.value("images").toList().isEmpty(), "内容包含图片素材",
          QString::number(content.value("images").toList().size()) + " 张");

    // 4. 协议往返
    const QJsonObject hello{{"type", "hello"}, {"device", "BP-T1"}, {"classId", 1}};
    const QByteArray line = QJsonDocument(hello).toJson(QJsonDocument::Compact) + '\n';
    const QJsonObject back = QJsonDocument::fromJson(line.trimmed()).object();
    check(back.value("device").toString() == "BP-T1" && back.value("classId").toInt() == 1,
          "JSON 报文编解码");

    // 5. TCP 回环：服务端 + 终端客户端
    BulletinServer server;
    const bool listening = server.listen(0);   // 0 = 系统分配空闲端口
    check(listening, "TCP 服务可监听", QStringLiteral("端口 %1").arg(server.port()));

    TerminalClient client;
    bool connected = false;
    QJsonObject received;
    bool gotContent = false;

    QEventLoop loop;
    QObject::connect(&client, &TerminalClient::connectionChanged, &loop,
                     [&](bool online, const QString &text) {
                         if (online) { connected = true; loop.quit(); }
                         Q_UNUSED(text)
                     });
    QObject::connect(&client, &TerminalClient::contentReceived, &loop,
                     [&](const QJsonObject &c) { received = c; gotContent = true; });
    QObject::connect(&server, &BulletinServer::ackReceived, &loop,
                     [&](const QString &code, QString action, bool ok, const QString &) {
                         if (code == "BP-T1" && action == "goto" && ok) {
                             check(true, "命令回执 ACK");
                             loop.quit();
                         }
                     });
    QTimer::singleShot(6000, &loop, &QEventLoop::quit);

    client.connectToServer("127.0.0.1", server.port(), "BP-T1", 1);
    loop.exec();
    check(connected, "终端注册（hello → hello_ack）");
    check(gotContent, "上线自动下发内容包",
          QStringLiteral("课表 %1 节").arg(received.value("courses").toArray().size()));

    // 命令下发与回执
    server.sendCommand("BP-T1", "goto", QJsonObject{{"page", 2}});
    QEventLoop ackLoop;
    QObject::connect(&server, &BulletinServer::ackReceived, &ackLoop,
                     [&](const QString &code, QString action, bool ok, const QString &) {
                         if (code == "BP-T1" && action == "goto" && ok)
                             ackLoop.quit();
                     });
    QTimer::singleShot(3000, &ackLoop, &QEventLoop::quit);
    ackLoop.exec();

    // 心跳：等待 > 1 个周期，确认服务端仍认为在线
    QEventLoop hbLoop;
    QTimer::singleShot(cfg::HEARTBEAT_SECONDS * 1000 + 1500, &hbLoop, &QEventLoop::quit);
    hbLoop.exec();
    check(server.onlineCodes().contains("BP-T1"), "心跳维持在线",
          QStringLiteral("在线 %1 台").arg(server.onlineCount()));

    client.disconnectFromServer();

    // 6. 级联删除：删除班级时其课表一起删掉
    {
        QSqlQuery c(db.db());
        c.exec("INSERT INTO class(name,grade) VALUES('测试班级T','2024级')");
        const int cid = c.lastInsertId().toInt();
        c.prepare("INSERT INTO course(class_id,weekday,period,subject) VALUES(?,1,1,'测试课')");
        c.addBindValue(cid);
        c.exec();
        c.prepare("DELETE FROM class WHERE id=?");
        c.addBindValue(cid);
        c.exec();
        QSqlQuery k(db.db());
        k.prepare("SELECT COUNT(*) FROM course WHERE class_id=?");
        k.addBindValue(cid);
        k.exec();
        check(k.next() && k.value(0).toInt() == 0, "删除班级级联删除课表");
    }

    // 7. 非法 JSON：不断链，只记一条 bad_json
    {
        QTcpSocket raw;
        raw.connectToHost("127.0.0.1", server.port());
        QEventLoop l1;
        QObject::connect(&raw, &QTcpSocket::connected, &l1, &QEventLoop::quit);
        QTimer::singleShot(2000, &l1, &QEventLoop::quit);
        l1.exec();
        raw.write("{this is not json}\n");
        raw.flush();
        QEventLoop l2;
        QTimer::singleShot(500, &l2, &QEventLoop::quit);
        l2.exec();
        QSqlQuery q2(db.db());
        q2.exec("SELECT COUNT(*) FROM msg_log WHERE type='bad_json'");
        check(q2.next() && q2.value(0).toInt() > 0, "非法 JSON 被记录且不断链");
        raw.disconnectFromHost();
    }

    // 8. 心跳超时判离线：注册后直接断开，在线标志应被清零
    {
        QTcpSocket raw;
        raw.connectToHost("127.0.0.1", server.port());
        QEventLoop l1;
        QObject::connect(&raw, &QTcpSocket::connected, &l1, &QEventLoop::quit);
        QTimer::singleShot(2000, &l1, &QEventLoop::quit);
        l1.exec();
        raw.write(QJsonDocument(QJsonObject{{"type", "hello"}, {"device", "BP-02"},
                                            {"classId", 2}}).toJson(QJsonDocument::Compact) + '\n');
        raw.flush();
        QEventLoop l2;
        QTimer::singleShot(400, &l2, &QEventLoop::quit);
        l2.exec();
        raw.disconnectFromHost();
        QEventLoop l3;
        QTimer::singleShot(600, &l3, &QEventLoop::quit);
        l3.exec();
        QSqlQuery q3(db.db());
        q3.exec("SELECT online FROM terminal WHERE code='BP-02'");
        const bool offline = q3.next() && q3.value(0).toInt() == 0;
        QSqlQuery q4(db.db());
        q4.exec("SELECT COUNT(*) FROM msg_log WHERE type='offline'");
        check(offline && q4.next() && q4.value(0).toInt() > 0, "断链后判离线并记录 offline");
    }

    // 9. 向离线终端下发命令：记录失败而不是静默
    {
        server.sendCommand("BP-99", "goto", QJsonObject{{"page", 1}});
        QSqlQuery q5(db.db());
        q5.exec("SELECT COUNT(*) FROM msg_log WHERE type='cmd' AND payload LIKE '%下发失败%'");
        check(q5.next() && q5.value(0).toInt() > 0, "离线终端命令下发失败有记录");
    }

    server.stop();

    check(g_fail == 0, "自检汇总",
          QStringLiteral("PASS %1 / FAIL %2").arg(g_pass).arg(g_fail));
    return g_fail == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------
// 截图：管理端各页 + 班牌四页
// ---------------------------------------------------------------------------
void grabWidget(QWidget *w, const QString &file, int delay = 260)
{
    QApplication::processEvents();
    QTimer::singleShot(delay / 2, [w, file] {
        QApplication::processEvents();
        w->grab().save(file);
    });
    QEventLoop small;
    QTimer::singleShot(delay, &small, &QEventLoop::quit);
    small.exec();
}

int runShots(const QString &dir)
{
    prepareDb();
    QDir().mkpath(dir);

    AdminWindow admin;
    admin.resize(1280, 800);
    admin.show();
    admin.startServer(cfg::DEFAULT_PORT);

    // 截图时接入一台模拟终端，让“在线状态”不是空的
    TerminalClient demo;
    demo.connectToServer("127.0.0.1", cfg::DEFAULT_PORT, "BP-01", 1);
    QEventLoop waitOnline;
    QTimer::singleShot(900, &waitOnline, &QEventLoop::quit);
    waitOnline.exec();

    const QStringList names = {"1_dashboard", "2_class", "3_course", "4_notice", "5_media",
                               "6_terminal", "7_publish", "8_log", "9_about"};
    for (int i = 0; i < admin.pageCount() && i < names.size(); ++i) {
        admin.navigate(i);
        grabWidget(&admin, QStringLiteral("%1/%2.png").arg(dir, names[i]));
    }

    DisplayWindow display("BP-01", 1, true);
    display.resize(1280, 720);
    display.show();
    display.applyContent(
        QJsonDocument::fromVariant(Database::instance().buildContent(1)).object());
    display.setClockText("08:42:15");
    display.stopRotation();
    const QStringList slides = {"10_board_course", "11_board_notice", "12_board_image",
                                "13_board_video"};
    for (int i = 0; i < display.slideCount(); ++i) {
        display.gotoSlide(i);
        grabWidget(&display, QStringLiteral("%1/%2.png").arg(dir, slides[i]),
                   i == 3 ? 1200 : 300);   // 视频页多等一会儿，等首帧解码出来
    }
    demo.disconnectFromServer();

    std::printf("shots saved to %s\n", qPrintable(dir));
    std::fflush(stdout);
    return 0;
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(cfg::APP_NAME);
    QCoreApplication::setApplicationVersion(cfg::APP_VERSION);

    QCommandLineParser parser;
    parser.setApplicationDescription("电子班牌与班级信息发布系统");
    parser.addHelpOption();
    parser.addOption({"display", "以全屏班牌端启动"});
    parser.addOption({"terminal", "班牌编号，例如 BP-01", "code", "BP-01"});
    parser.addOption({"class-id", "班牌对应班级 ID", "id", "1"});
    parser.addOption({"server", "服务端地址 host:port", "addr", "127.0.0.1:8899"});
    parser.addOption({"port", "管理端监听端口", "port", QString::number(cfg::DEFAULT_PORT)});
    parser.addOption({"selftest", "运行控制台自检"});
    parser.addOption({"shots", "抓取界面截图", "dir", "shots"});
    parser.process(app);

    if (parser.isSet("selftest"))
        return runSelfTest();

    prepareDb();

    if (parser.isSet("display")) {
        const QString code = parser.value("terminal");
        const int classId = parser.value("class-id").toInt();
        const QString addr = parser.value("server");
        const QString host = addr.section(':', 0, 0);
        const quint16 port = static_cast<quint16>(addr.section(':', 1, 1).toUInt());

        auto *board = new DisplayWindow(code, classId, false);
        board->showFullScreen();
        // 本地先渲染一份内容，避免连不上服务端时白屏
        board->applyContent(
            QJsonDocument::fromVariant(Database::instance().buildContent(classId)).object());
        board->connectToServer(host, port);
        return app.exec();
    }

    if (parser.isSet("shots"))
        return runShots(parser.value("shots"));

    AdminWindow window;
    window.show();
    window.startServer(static_cast<quint16>(parser.value("port").toUInt()));
    return app.exec();
}
