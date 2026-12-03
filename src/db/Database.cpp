#include "db/Database.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QDebug>

Database &Database::instance()
{
    static Database db;
    return db;
}

bool Database::open(const QString &filePath)
{
    m_path = filePath;
    QDir().mkpath(QFileInfo(filePath).absolutePath());

    if (!m_db.isValid())
        m_db = QSqlDatabase::addDatabase("QSQLITE");   // 默认连接，模型才能直接使用
    m_db.setDatabaseName(filePath);
    if (!m_db.open()) {
        m_error = m_db.lastError().text();
        return false;
    }
    QSqlQuery q(m_db);
    q.exec("PRAGMA foreign_keys = ON");
    q.exec("PRAGMA journal_mode = WAL");

    const QStringList ddl = {
        "CREATE TABLE IF NOT EXISTS class ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  name TEXT NOT NULL UNIQUE,"
        "  grade TEXT, head_teacher TEXT, room TEXT, remark TEXT)",

        "CREATE TABLE IF NOT EXISTS course ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  class_id INTEGER NOT NULL REFERENCES class(id) ON DELETE CASCADE,"
        "  weekday INTEGER NOT NULL, period INTEGER NOT NULL,"
        "  subject TEXT NOT NULL, teacher TEXT, room TEXT,"
        "  start_time TEXT, end_time TEXT)",

        "CREATE TABLE IF NOT EXISTS notice ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  class_id INTEGER REFERENCES class(id) ON DELETE CASCADE,"
        "  title TEXT NOT NULL, category TEXT, content TEXT,"
        "  publish_at TEXT, expire_at TEXT, status TEXT DEFAULT '已发布')",

        "CREATE TABLE IF NOT EXISTS media ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  class_id INTEGER REFERENCES class(id) ON DELETE CASCADE,"
        "  type TEXT NOT NULL, title TEXT, path TEXT NOT NULL,"
        "  duration INTEGER DEFAULT 10, sort INTEGER DEFAULT 0)",

        "CREATE TABLE IF NOT EXISTS terminal ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  code TEXT NOT NULL UNIQUE, class_id INTEGER REFERENCES class(id),"
        "  ip TEXT, online INTEGER DEFAULT 0, last_hb TEXT, current_page TEXT)",

        "CREATE TABLE IF NOT EXISTS publish_task ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  class_id INTEGER, content TEXT, targets TEXT,"
        "  plan_time TEXT, status TEXT, created_at TEXT, done_at TEXT)",

        "CREATE TABLE IF NOT EXISTS msg_log ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  ts TEXT, direction TEXT, terminal TEXT, type TEXT, payload TEXT)",

        "CREATE TABLE IF NOT EXISTS publish_log ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  ts TEXT, terminal TEXT, action TEXT, detail TEXT, result TEXT)"
    };
    for (const QString &sql : ddl) {
        if (!exec(sql)) {
            m_error = QStringLiteral("建表失败：%1 (%2)").arg(sql.left(40), m_error);
            return false;
        }
    }
    return true;
}

bool Database::exec(const QString &sql)
{
    QSqlQuery q(m_db);
    if (!q.exec(sql)) {
        m_error = q.lastError().text();
        return false;
    }
    return true;
}

void Database::close()
{
    if (m_db.isOpen())
        m_db.close();
}

bool Database::seedIfEmpty()
{
    QSqlQuery q(m_db);
    q.exec("SELECT COUNT(*) FROM class");
    if (q.next() && q.value(0).toInt() > 0)
        return true;   // 已有数据，不动用户的库

    const QString now = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
    m_db.transaction();

    const QList<QStringList> classes = {
        {"计算机2401", "2024级", "陈志强", "实训楼A302", "物联网方向"},
        {"计算机2402", "2024级", "李慧敏", "实训楼A304", "软件方向"},
        {"电子信息2401", "2024级", "黄文博", "实训楼B201", "嵌入式方向"}
    };
    for (const QStringList &c : classes) {
        QSqlQuery ins(m_db);
        ins.prepare("INSERT INTO class(name,grade,head_teacher,room,remark) VALUES(?,?,?,?,?)");
        for (const QString &v : c) ins.addBindValue(v);
        ins.exec();
    }

    // 课表：周一到周五，每天 4 节
    const QList<QStringList> plan = {
        {"1", "高等数学", "王建国", "A302", "08:00", "09:40"},
        {"2", "大学英语", "刘雅琴", "A302", "10:00", "11:40"},
        {"3", "数据结构", "陈志强", "机房A-1", "14:00", "15:40"},
        {"4", "体育", "赵鹏", "田径场", "16:00", "17:40"},

        {"1", "物联网导论", "陈志强", "A302", "08:00", "09:40"},
        {"2", "Java 程序设计", "李慧敏", "机房A-2", "10:00", "11:40"},
        {"3", "大学物理", "周敏", "A302", "14:00", "15:40"},
        {"4", "形势与政策", "孙浩", "A302", "16:00", "17:40"},

        {"1", "数据结构", "陈志强", "机房A-1", "08:00", "09:40"},
        {"2", "计算机网络", "黄文博", "A302", "10:00", "11:40"},
        {"3", "大学英语", "刘雅琴", "A302", "14:00", "15:40"},
        {"4", "创新创业", "吴静", "报告厅", "16:00", "17:40"},

        {"1", "高等数学", "王建国", "A302", "08:00", "09:40"},
        {"2", "操作系统", "黄文博", "A302", "10:00", "11:40"},
        {"3", "程序设计实训", "陈志强", "机房A-1", "14:00", "15:40"},
        {"4", "体育", "赵鹏", "田径场", "16:00", "17:40"},

        {"1", "大学物理", "周敏", "A302", "08:00", "09:40"},
        {"2", "网络综合实训", "黄文博", "机房A-3", "10:00", "11:40"},
        {"3", "班级班会", "陈志强", "A302", "14:00", "15:40"},
        {"4", "自习", "—", "A302", "16:00", "17:40"}
    };
    int weekday = 1, slot = 0;
    for (const QStringList &p : plan) {
        QSqlQuery ins(m_db);
        ins.prepare("INSERT INTO course(class_id,weekday,period,subject,teacher,room,start_time,end_time)"
                    " VALUES(1,?,?,?,?,?,?,?)");
        ins.addBindValue(weekday);
        ins.addBindValue(p[0].toInt());
        for (int i = 1; i <= 5; ++i) ins.addBindValue(p[i]);
        ins.exec();
        if (++slot % 4 == 0) ++weekday;
    }

    const QList<QStringList> notices = {
        {"关于开展2026年秋季消防安全演练的通知", "通知",
         "定于本周四下午15:00在实训楼A栋开展消防疏散演练，请各班提前10分钟到指定集合点，"
         "听从现场指挥，演练期间请勿乘坐电梯。", "2026-11-20 08:00", "2026-12-31 23:59"},
        {"第十四周课程调整说明", "公告",
         "因实训周安排，第十四周周三第3-4节的《大学英语》调整至周四第1-2节，"
         "地点不变。请同学们及时更新课表。", "2026-11-24 09:00", "2026-12-15 23:59"},
        {"校园文化节志愿者招募", "活动",
         "12月18日校园文化节招募志愿者30名，负责展位引导与秩序维护，"
         "可计入第二课堂学时，报名截止12月10日。", "2026-11-25 10:30", "2026-12-10 18:00"}
    };
    for (const QStringList &n : notices) {
        QSqlQuery ins(m_db);
        ins.prepare("INSERT INTO notice(class_id,title,category,content,publish_at,expire_at,status)"
                    " VALUES(NULL,?,?,?,?,?,'已发布')");
        for (const QString &v : n) ins.addBindValue(v);
        ins.exec();
    }

    const QStringList banners = {
        "assets/media/banner1.jpg", "assets/media/banner2.jpg", "assets/media/banner3.jpg"};
    for (int i = 0; i < banners.size(); ++i) {
        QSqlQuery ins(m_db);
        ins.prepare("INSERT INTO media(class_id,type,title,path,duration,sort)"
                    " VALUES(NULL,'图片',?,?,10,?)");
        ins.addBindValue(QStringLiteral("校园速览 %1").arg(i + 1));
        ins.addBindValue(banners[i]);
        ins.addBindValue(i);
        ins.exec();
    }
    {
        QSqlQuery ins(m_db);
        ins.prepare("INSERT INTO media(class_id,type,title,path,duration,sort)"
                    " VALUES(NULL,'视频',?,?,25,9)");
        ins.addBindValue("校园宣传片");
        ins.addBindValue("assets/media/campus.mp4");
        ins.exec();
    }

    const QList<QStringList> terminals = {
        {"BP-01", "1", "192.168.1.101"},
        {"BP-02", "2", "192.168.1.102"},
        {"BP-03", "3", "192.168.1.103"}
    };
    for (const QStringList &t : terminals) {
        QSqlQuery ins(m_db);
        ins.prepare("INSERT INTO terminal(code,class_id,ip,online,last_hb,current_page)"
                    " VALUES(?,?,?,0,'—','课表')");
        ins.addBindValue(t[0]);
        ins.addBindValue(t[1].toInt());
        ins.addBindValue(t[2]);
        ins.exec();
    }

    {
        QSqlQuery ins(m_db);
        ins.prepare("INSERT INTO publish_task(class_id,content,targets,plan_time,status,created_at)"
                    " VALUES(1,'课表+公告','BP-01',?,'已发布',?)");
        ins.addBindValue(now);
        ins.addBindValue(now);
        ins.exec();
    }

    m_db.commit();
    return true;
}

QVariantMap Database::buildContent(int classId)
{
    QVariantMap content;
    QSqlQuery q(m_db);

    q.prepare("SELECT id,name,grade,head_teacher,room FROM class WHERE id=?");
    q.addBindValue(classId);
    q.exec();
    if (q.next()) {
        content["class"] = QVariantMap{{"id", q.value(0)}, {"name", q.value(1)},
                                       {"grade", q.value(2)}, {"head", q.value(3)},
                                       {"room", q.value(4)}};
    }

    QJsonArray courses;
    q.prepare("SELECT weekday,period,subject,teacher,room,start_time,end_time"
              " FROM course WHERE class_id=? ORDER BY weekday,period");
    q.addBindValue(classId);
    q.exec();
    while (q.next()) {
        courses.append(QJsonObject{{"weekday", q.value(0).toInt()},
                                   {"period", q.value(1).toInt()},
                                   {"subject", q.value(2).toString()},
                                   {"teacher", q.value(3).toString()},
                                   {"room", q.value(4).toString()},
                                   {"start", q.value(5).toString()},
                                   {"end", q.value(6).toString()}});
    }
    content["courses"] = courses;

    QJsonArray notices;
    q.prepare("SELECT title,category,content,publish_at,expire_at FROM notice"
              " WHERE (class_id IS NULL OR class_id=?) AND status='已发布'"
              " ORDER BY publish_at DESC LIMIT 6");
    q.addBindValue(classId);
    q.exec();
    while (q.next()) {
        notices.append(QJsonObject{{"title", q.value(0).toString()},
                                   {"category", q.value(1).toString()},
                                   {"content", q.value(2).toString()},
                                   {"publishAt", q.value(3).toString()},
                                   {"expireAt", q.value(4).toString()}});
    }
    content["notices"] = notices;

    QJsonArray images, videos;
    q.prepare("SELECT type,title,path,duration FROM media"
              " WHERE class_id IS NULL OR class_id=? ORDER BY sort,id");
    q.addBindValue(classId);
    q.exec();
    while (q.next()) {
        QJsonObject item{{"title", q.value(1).toString()},
                         {"path", q.value(2).toString()},
                         {"duration", q.value(3).toInt()}};
        if (q.value(0).toString() == "视频")
            videos.append(item);
        else
            images.append(item);
    }
    content["images"] = images;
    content["videos"] = videos;
    content["generatedAt"] = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");

    return content;
}
