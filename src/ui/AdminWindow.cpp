#include "ui/AdminWindow.h"

#include "config.h"
#include "db/Database.h"
#include "net/BulletinServer.h"
#include "ui/AdminPages.h"
#include "ui/CrudPage.h"

#include <QApplication>
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

AdminWindow::AdminWindow(QWidget *parent)
    : QWidget(parent)
{
    m_server = new BulletinServer(this);
    buildUi();
    loadStyle();
}

void AdminWindow::buildUi()
{
    setWindowTitle(QStringLiteral("%1 v%2").arg(cfg::APP_NAME, cfg::APP_VERSION));
    setMinimumSize(1180, 720);
    resize(1280, 800);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // 自绘标题栏
    auto *titleBar = new QWidget;
    titleBar->setObjectName("titleBar");
    titleBar->setFixedHeight(46);
    auto *tl = new QHBoxLayout(titleBar);
    tl->setContentsMargins(16, 0, 0, 0);

    auto *logo = new QLabel("◈");
    logo->setStyleSheet("color:#60a5fa;font-size:18px;");
    auto *titles = new QVBoxLayout;
    titles->setSpacing(0);
    m_title = new QLabel("电子班牌与班级信息发布系统");
    m_title->setObjectName("titleText");
    auto *sub = new QLabel(QStringLiteral("管理端 · 计算机科学与技术学院 · %1 %2")
                               .arg(cfg::STUDENT_NO, cfg::STUDENT_NAME));
    sub->setObjectName("titleSub");
    titles->addWidget(m_title);
    titles->addWidget(sub);
    tl->addWidget(logo);
    tl->addLayout(titles);
    tl->addStretch();

    auto *btnMin = new QPushButton("—");
    btnMin->setObjectName("winButton");
    auto *btnClose = new QPushButton("✕");
    btnClose->setObjectName("closeButton");
    tl->addWidget(btnMin);
    tl->addWidget(btnClose);
    root->addWidget(titleBar);

    connect(btnMin, &QPushButton::clicked, this, &QWidget::showMinimized);
    connect(btnClose, &QPushButton::clicked, this, &QWidget::close);

    // 主体：侧栏 + 内容
    auto *body = new QWidget;
    body->setObjectName("root");
    auto *bl = new QHBoxLayout(body);
    bl->setContentsMargins(0, 0, 0, 0);
    bl->setSpacing(0);

    auto *sidebar = new QWidget;
    sidebar->setObjectName("sidebar");
    sidebar->setFixedWidth(218);
    auto *sl = new QVBoxLayout(sidebar);
    sl->setContentsMargins(14, 14, 14, 12);
    sl->setSpacing(4);
    buildSidebar(sl);
    bl->addWidget(sidebar);

    m_stack = new QStackedWidget;
    bl->addWidget(m_stack, 1);
    root->addWidget(body, 1);

    // 状态栏
    auto *status = new QWidget;
    status->setObjectName("statusBar");
    status->setFixedHeight(32);
    auto *stl = new QHBoxLayout(status);
    stl->setContentsMargins(16, 0, 16, 0);
    auto *dot = new QLabel("●");
    dot->setObjectName("statusDot");
    m_status = new QLabel("就绪");
    stl->addWidget(dot);
    stl->addWidget(m_status);
    stl->addStretch();
    auto *ver = new QLabel(QStringLiteral("Qt %1 · SQLite · TCP").arg(QT_VERSION_STR));
    ver->setStyleSheet("color:#94a3b8;");
    stl->addWidget(ver);
    root->addWidget(status);

    buildPages();

    // 定时任务轮询
    m_taskTimer = new QTimer(this);
    m_taskTimer->setInterval(5000);
    connect(m_taskTimer, &QTimer::timeout, m_publishPage, &PublishPage::checkScheduled);
    m_taskTimer->start();
}

void AdminWindow::buildSidebar(QVBoxLayout *layout)
{
    auto *brand = new QLabel("电子班牌");
    brand->setObjectName("brand");
    auto *brandSub = new QLabel("Bulletin Board Console");
    brandSub->setObjectName("brandSub");
    layout->addWidget(brand);
    layout->addWidget(brandSub);

    struct Item { QString text; QString hint; };
    const QList<Item> items = {
        {"总览", "运行状态"},
        {"班级管理", "班级与班主任"},
        {"课表管理", "周课表"},
        {"公告发布", "公告/通知/活动"},
        {"素材库", "图片与视频"},
        {"终端管理", "班牌与命令"},
        {"发布中心", "定时推送"},
        {"通信日志", "报文记录"},
        {"关于", "项目信息"}
    };

    for (int i = 0; i < items.size(); ++i) {
        auto *btn = new QPushButton(items[i].text);
        btn->setObjectName("navButton");
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setToolTip(items[i].hint);
        layout->addWidget(btn);
        m_navButtons << btn;
        connect(btn, &QPushButton::clicked, this, [this, i] { navigate(i); });
    }
    layout->addStretch();

    auto *foot = new QLabel(QStringLiteral("课程设计 · %1\n%2")
                                .arg(cfg::STUDENT_NAME, cfg::STUDENT_NO));
    foot->setObjectName("sideFoot");
    layout->addWidget(foot);
}

void AdminWindow::buildPages()
{
    m_dashboard = new DashboardPage(m_server);
    m_stack->addWidget(m_dashboard);

    m_classPage = new CrudPage(
        "class", "班级管理", "维护班级基本信息，班牌按班级取课表与公告",
        {{"name", "班级名称", FieldDef::Text, {}, {}, true, "如 计算机2401"},
         {"grade", "年级", FieldDef::Text, {}, {}, false, "如 2024级"},
         {"head_teacher", "班主任", FieldDef::Text, {}, {}, false, ""},
         {"room", "教室", FieldDef::Text, {}, {}, false, "如 实训楼A302"},
         {"remark", "备注", FieldDef::Text, {}, {}, false, ""}},
        {"编号", "班级名称", "年级", "班主任", "教室", "备注"}, "id");
    m_stack->addWidget(m_classPage);

    RelationDef classRel{1, "class", "id", "name"};
    m_coursePage = new CrudPage(
        "course", "课表管理", "按班级维护周课表，班牌端按当天星期自动筛选",
        {{"class_id", "所属班级", FieldDef::Combo, {}, "class", true, ""},
         {"weekday", "星期", FieldDef::Combo,
          {"周一", "周二", "周三", "周四", "周五", "周六", "周日"}, {}, true, ""},
         {"period", "节次", FieldDef::Int, {}, {}, true, "", 1, 12},
         {"subject", "课程名称", FieldDef::Text, {}, {}, true, ""},
         {"teacher", "任课教师", FieldDef::Text, {}, {}, false, ""},
         {"room", "上课地点", FieldDef::Text, {}, {}, false, ""},
         {"start_time", "开始时间", FieldDef::Text, {}, {}, false, "08:00"},
         {"end_time", "结束时间", FieldDef::Text, {}, {}, false, "09:40"}},
        {"编号", "班级", "星期", "节次", "课程名称", "教师", "地点", "开始", "结束"},
        "class_id", classRel);
    m_stack->addWidget(m_coursePage);

    m_noticePage = new CrudPage(
        "notice", "公告发布", "公告对所有班级可见；指定班级时只推送给该班",
        {{"class_id", "目标班级（空=全部）", FieldDef::Combo, {}, "class", false, ""},
         {"title", "标题", FieldDef::Text, {}, {}, true, ""},
         {"category", "类型", FieldDef::Combo, {"公告", "通知", "活动"}, {}, true, ""},
         {"content", "正文", FieldDef::MultiLine, {}, {}, true, ""},
         {"publish_at", "发布时间", FieldDef::DateTime, {}, {}, false, ""},
         {"expire_at", "失效时间", FieldDef::DateTime, {}, {}, false, ""},
         {"status", "状态", FieldDef::Combo, {"已发布", "草稿", "已过期"}, {}, true, ""}},
        {"编号", "班级", "标题", "类型", "发布时间", "状态"}, "id");
    m_stack->addWidget(m_noticePage);

    m_mediaPage = new CrudPage(
        "media", "素材库", "图片与视频会进入班牌轮播；路径相对于程序目录",
        {{"class_id", "适用班级（空=全部）", FieldDef::Combo, {}, "class", false, ""},
         {"type", "类型", FieldDef::Combo, {"图片", "视频"}, {}, true, ""},
         {"title", "标题", FieldDef::Text, {}, {}, true, ""},
         {"path", "文件", FieldDef::Path, {}, {}, true, "assets/media/banner1.jpg",
          0, 0, "图片 (*.jpg *.jpeg *.png);;视频 (*.mp4 *.avi *.mkv)"},
         {"duration", "停留秒数", FieldDef::Int, {}, {}, false, "", 3, 120},
         {"sort", "排序", FieldDef::Int, {}, {}, false, "", 0, 99}},
        {"编号", "班级", "类型", "标题", "路径", "秒数", "排序"}, "sort");
    m_stack->addWidget(m_mediaPage);

    m_terminalPage = new TerminalPage(m_server);
    m_stack->addWidget(m_terminalPage);

    m_publishPage = new PublishPage(m_server);
    m_stack->addWidget(m_publishPage);

    m_logPage = new LogPage;
    m_stack->addWidget(m_logPage);

    // 关于页
    auto *about = new QWidget;
    auto *al = new QVBoxLayout(about);
    al->setContentsMargins(32, 28, 32, 28);
    auto *t = new QLabel("关于本项目");
    t->setObjectName("pageTitle");
    al->addWidget(t);
    auto *info = new QLabel(QStringLiteral(
        "<p style='line-height:180%%'>"
        "<b>题目：</b>27 电子班牌与班级信息发布系统（智慧校园与信息终端）<br>"
        "<b>技术栈：</b>Qt %1 Widgets · Model/View · Qt SQL(SQLite) · Qt Network(TCP) · "
        "Qt Multimedia · QTimer<br>"
        "<b>学号：</b>%2　<b>姓名：</b>%3<br>"
        "<b>通信：</b>QTcpServer/QTcpSocket，行分隔 JSON，心跳 %4 秒，超时 %5 秒判离线<br>"
        "<b>终端：</b>同一程序加 <code>--display --terminal=BP-01</code> 启动全屏班牌<br>"
        "</p>").arg(QT_VERSION_STR, cfg::STUDENT_NO, cfg::STUDENT_NAME)
                  .arg(cfg::HEARTBEAT_SECONDS).arg(cfg::OFFLINE_SECONDS));
    info->setWordWrap(true);
    al->addWidget(info);
    al->addStretch();
    m_stack->addWidget(about);

    // 事件：日志、状态
    connect(m_server, &BulletinServer::logLine, this,
            [this](const QString &ts, const QString &dir, const QString &terminal,
                   const QString &type, const QString &payload) {
                if (m_logPage)
                    m_logPage->appendLine(ts, dir, terminal, type, payload);
                showStatus(QStringLiteral("%1 %2 %3 · %4").arg(ts, dir, terminal, type));
            });
    connect(m_server, &BulletinServer::terminalStateChanged, this,
            [this](const QString &code, bool online, const QString &ip, const QString &page) {
                showStatus(QStringLiteral("终端 %1 %2（%3）· %4")
                               .arg(code, online ? "上线" : "离线", ip, page));
            });

    for (CrudPage *page : {m_classPage, m_coursePage, m_noticePage, m_mediaPage}) {
        connect(page, &CrudPage::dataChanged, this, [this] {
            if (m_dashboard) m_dashboard->refresh();
            if (m_publishPage) m_publishPage->refresh();
        });
        connect(page, &CrudPage::statusMessage, this, &AdminWindow::showStatus);
    }
    connect(m_terminalPage, &TerminalPage::statusMessage, this, &AdminWindow::showStatus);
    connect(m_publishPage, &PublishPage::statusMessage, this, &AdminWindow::showStatus);

    navigate(0);
}

void AdminWindow::navigate(int index)
{
    if (index < 0 || index >= m_stack->count())
        return;
    m_stack->setCurrentIndex(index);
    for (int i = 0; i < m_navButtons.size(); ++i)
        m_navButtons[i]->setChecked(i == index);

    switch (index) {
    case 0: m_dashboard->refresh(); break;
    case 5: m_terminalPage->refresh(); break;
    case 6: m_publishPage->refresh(); break;
    case 7: m_logPage->refresh(); break;
    default: break;
    }
}

int AdminWindow::pageCount() const
{
    return m_stack->count();
}

void AdminWindow::showStatus(const QString &text)
{
    if (m_status)
        m_status->setText(text);
}

bool AdminWindow::startServer(quint16 port)
{
    if (m_server->listen(port)) {
        showStatus(QStringLiteral("TCP 服务已监听 0.0.0.0:%1，等待班牌终端接入").arg(port));
        return true;
    }
    showStatus(QStringLiteral("端口 %1 监听失败，终端将无法连接").arg(port));
    return false;
}

void AdminWindow::loadStyle()
{
    QFile f(QCoreApplication::applicationDirPath() + "/assets/style.qss");
    if (f.open(QIODevice::ReadOnly | QIODevice::Text))
        setStyleSheet(QString::fromUtf8(f.readAll()));
}
