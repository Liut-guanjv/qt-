#include "ui/AdminPages.h"

#include "config.h"
#include "db/Database.h"
#include "net/BulletinServer.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QFileDialog>
#include <QFile>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSortFilterProxyModel>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlQueryModel>
#include <QTableView>
#include <QTableWidget>
#include <QTextStream>
#include <QVBoxLayout>

namespace {

QLabel *pageTitle(const QString &text)
{
    auto *label = new QLabel(text);
    label->setObjectName("pageTitle");
    return label;
}

QWidget *statCard(const QString &caption, QLabel **valueLabel, const QString &unit)
{
    auto *card = new QWidget;
    card->setObjectName("statCard");
    auto *lay = new QVBoxLayout(card);
    lay->setContentsMargins(20, 16, 20, 16);
    lay->setSpacing(4);

    auto *cap = new QLabel(caption);
    cap->setObjectName("statCaption");
    *valueLabel = new QLabel("0");
    (*valueLabel)->setObjectName("statValue");
    auto *unitLabel = new QLabel(unit);
    unitLabel->setObjectName("statUnit");

    auto *row = new QHBoxLayout;
    row->addWidget(*valueLabel);
    row->addWidget(unitLabel, 0, Qt::AlignBottom);
    row->addStretch();

    lay->addWidget(cap);
    lay->addLayout(row);
    return card;
}

void styleTable(QTableWidget *table, const QStringList &headers)
{
    table->setColumnCount(headers.size());
    table->setHorizontalHeaderLabels(headers);
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setDefaultSectionSize(34);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->horizontalHeader()->setStretchLastSection(true);
    table->horizontalHeader()->setHighlightSections(false);
}

int scalar(const QString &sql)
{
    QSqlQuery q(Database::instance().db());
    if (q.exec(sql) && q.next())
        return q.value(0).toInt();
    return 0;
}

} // namespace

// ---------------------------------------------------------------------------
// DashboardPage
// ---------------------------------------------------------------------------
DashboardPage::DashboardPage(BulletinServer *server, QWidget *parent)
    : QWidget(parent), m_server(server)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 18);
    root->setSpacing(16);

    auto *head = new QHBoxLayout;
    auto *titles = new QVBoxLayout;
    titles->setSpacing(2);
    titles->addWidget(pageTitle("运行总览"));
    auto *sub = new QLabel("班级信息发布与终端状态一览，数据来自 SQLite 与本机 TCP 服务");
    sub->setObjectName("pageSubtitle");
    titles->addWidget(sub);
    head->addLayout(titles);
    head->addStretch();
    auto *refreshBtn = new QPushButton("刷新");
    head->addWidget(refreshBtn);
    root->addLayout(head);

    auto *cards = new QHBoxLayout;
    cards->setSpacing(16);
    cards->addWidget(statCard("班级数量", &m_cardClass, "个"));
    cards->addWidget(statCard("在线终端", &m_cardOnline, "台"));
    cards->addWidget(statCard("有效公告", &m_cardNotice, "条"));
    cards->addWidget(statCard("本周课表", &m_cardCourse, "节"));
    root->addLayout(cards);

    auto *body = new QHBoxLayout;
    body->setSpacing(16);

    auto *leftBox = new QGroupBox("终端在线状态");
    auto *leftLay = new QVBoxLayout(leftBox);
    m_terminals = new QTableWidget;
    styleTable(m_terminals, {"终端", "所属班级", "IP 地址", "状态", "当前页面", "最后心跳"});
    leftLay->addWidget(m_terminals);
    body->addWidget(leftBox, 3);

    auto *rightBox = new QGroupBox("最近发布记录");
    auto *rightLay = new QVBoxLayout(rightBox);
    m_logs = new QTableWidget;
    styleTable(m_logs, {"时间", "终端", "动作", "结果"});
    rightLay->addWidget(m_logs);
    body->addWidget(rightBox, 2);

    root->addLayout(body, 1);

    connect(refreshBtn, &QPushButton::clicked, this, &DashboardPage::refresh);
    if (m_server) {
        connect(m_server, &BulletinServer::terminalStateChanged, this,
                [this] { refresh(); });
    }
    refresh();
}

void DashboardPage::refresh()
{
    m_cardClass->setText(QString::number(scalar("SELECT COUNT(*) FROM class")));
    m_cardOnline->setText(QString::number(scalar("SELECT COUNT(*) FROM terminal WHERE online=1")));
    m_cardNotice->setText(QString::number(scalar("SELECT COUNT(*) FROM notice WHERE status='已发布'")));
    m_cardCourse->setText(QString::number(scalar("SELECT COUNT(*) FROM course")));

    QSqlQuery q(Database::instance().db());
    q.exec("SELECT t.code, IFNULL(c.name,'—'), IFNULL(t.ip,'—'), t.online,"
           " IFNULL(t.current_page,'—'), IFNULL(t.last_hb,'—') FROM terminal t"
           " LEFT JOIN class c ON c.id=t.class_id ORDER BY t.code");
    m_terminals->setRowCount(0);
    while (q.next()) {
        const int row = m_terminals->rowCount();
        m_terminals->insertRow(row);
        const bool online = q.value(3).toInt() == 1;
        const QStringList cells = {q.value(0).toString(), q.value(1).toString(),
                                   q.value(2).toString(), online ? "在线" : "离线",
                                   q.value(4).toString(), q.value(5).toString()};
        for (int c = 0; c < cells.size(); ++c) {
            auto *item = new QTableWidgetItem(cells[c]);
            item->setTextAlignment(Qt::AlignCenter);
            if (c == 3)
                item->setForeground(online ? QColor("#16a34a") : QColor("#94a3b8"));
            m_terminals->setItem(row, c, item);
        }
    }
    m_terminals->setColumnWidth(0, 80);
    m_terminals->setColumnWidth(2, 128);

    q.exec("SELECT ts, terminal, action, result FROM publish_log ORDER BY id DESC LIMIT 12");
    m_logs->setRowCount(0);
    while (q.next()) {
        const int row = m_logs->rowCount();
        m_logs->insertRow(row);
        for (int c = 0; c < 4; ++c) {
            auto *item = new QTableWidgetItem(q.value(c).toString());
            item->setTextAlignment(c == 0 ? Qt::AlignLeft | Qt::AlignVCenter
                                          : Qt::AlignCenter);
            m_logs->setItem(row, c, item);
        }
    }
    m_logs->setColumnWidth(0, 148);
    m_logs->setColumnWidth(1, 78);
    m_logs->setColumnWidth(2, 78);
}

// ---------------------------------------------------------------------------
// TerminalPage
// ---------------------------------------------------------------------------
TerminalPage::TerminalPage(BulletinServer *server, QWidget *parent)
    : QWidget(parent), m_server(server)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 18);
    root->setSpacing(14);

    auto *head = new QHBoxLayout;
    auto *titles = new QVBoxLayout;
    titles->setSpacing(2);
    titles->addWidget(pageTitle("终端管理"));
    auto *sub = new QLabel("每块班牌是一个 TCP 客户端；可用「启动模拟终端」在本机开多个窗口验证多终端");
    sub->setObjectName("pageSubtitle");
    titles->addWidget(sub);
    head->addLayout(titles);
    head->addStretch();

    auto *btnLaunch = new QPushButton("启动模拟终端");
    btnLaunch->setObjectName("primaryButton");
    auto *btnPush = new QPushButton("推送内容");
    auto *btnGoto = new QPushButton("远程切页");
    auto *btnStop = new QPushButton("停止轮播");
    auto *btnRefresh = new QPushButton("刷新");
    head->addWidget(btnLaunch);
    head->addWidget(btnPush);
    head->addWidget(btnGoto);
    head->addWidget(btnStop);
    head->addWidget(btnRefresh);
    root->addLayout(head);

    m_table = new QTableWidget;
    styleTable(m_table, {"终端编号", "所属班级", "IP 地址", "状态", "当前页面", "最后心跳"});
    m_table->setColumnWidth(0, 110);
    root->addWidget(m_table, 1);

    auto *tip = new QLabel("提示：切页命令与推送动作都会写入「通信日志」，终端收到后回执 ACK。");
    tip->setObjectName("pageSubtitle");
    root->addWidget(tip);

    connect(btnRefresh, &QPushButton::clicked, this, &TerminalPage::refresh);
    connect(btnLaunch, &QPushButton::clicked, this, [this] {
        const QString code = selectedCode();
        if (code.isEmpty()) {
            QMessageBox::information(this, "提示", "请先选择一台终端。");
            return;
        }
        QStringList args{"--display", QStringLiteral("--terminal=%1").arg(code),
                         QStringLiteral("--server=127.0.0.1:%1").arg(cfg::DEFAULT_PORT)};
        QProcess::startDetached(QCoreApplication::applicationFilePath(), args);
        emit statusMessage(QStringLiteral("已启动模拟终端 %1").arg(code));
        emit terminalLaunched(code);
    });
    connect(btnPush, &QPushButton::clicked, this, [this] {
        const QString code = selectedCode();
        if (code.isEmpty())
            return;
        QSqlQuery q(Database::instance().db());
        q.prepare("SELECT class_id FROM terminal WHERE code=?");
        q.addBindValue(code);
        q.exec();
        const int classId = q.next() ? q.value(0).toInt() : 1;
        m_server->pushContent(code, classId);
        emit statusMessage(QStringLiteral("已向 %1 推送最新内容").arg(code));
        refresh();
    });
    connect(btnGoto, &QPushButton::clicked, this, [this] {
        const QString code = selectedCode();
        if (code.isEmpty())
            return;
        QMessageBox box(this);
        box.setWindowTitle("远程切页");
        box.setText("选择要切换到的页面：");
        auto *combo = new QComboBox(&box);
        combo->addItems({"课表", "班级公告", "校园掠影", "宣传视频"});
        box.layout()->addWidget(combo);
        box.setStandardButtons(QMessageBox::Ok | QMessageBox::Cancel);
        if (box.exec() != QMessageBox::Ok)
            return;
        m_server->sendCommand(code, "goto", QJsonObject{{"page", combo->currentIndex()}});
        emit statusMessage(QStringLiteral("已向 %1 下发切页命令").arg(code));
    });
    connect(btnStop, &QPushButton::clicked, this, [this] {
        const QString code = selectedCode();
        if (code.isEmpty())
            return;
        m_server->sendCommand(code, "stopRotate");
        emit statusMessage(QStringLiteral("已通知 %1 停止轮播").arg(code));
    });

    connect(m_server, &BulletinServer::terminalStateChanged, this, [this] { refresh(); });
    refresh();
}

QString TerminalPage::selectedCode() const
{
    const int row = m_table->currentRow();
    if (row < 0)
        return {};
    return m_table->item(row, 0)->text();
}

void TerminalPage::refresh()
{
    QSqlQuery q(Database::instance().db());
    q.exec("SELECT t.code, IFNULL(c.name,'—'), IFNULL(t.ip,'—'), t.online,"
           " IFNULL(t.current_page,'—'), IFNULL(t.last_hb,'—') FROM terminal t"
           " LEFT JOIN class c ON c.id=t.class_id ORDER BY t.code");
    m_table->setRowCount(0);
    while (q.next()) {
        const int row = m_table->rowCount();
        m_table->insertRow(row);
        const bool online = q.value(3).toInt() == 1;
        const QStringList cells = {q.value(0).toString(), q.value(1).toString(),
                                   q.value(2).toString(), online ? "在线" : "离线",
                                   q.value(4).toString(), q.value(5).toString()};
        for (int c = 0; c < cells.size(); ++c) {
            auto *item = new QTableWidgetItem(cells[c]);
            item->setTextAlignment(Qt::AlignCenter);
            if (c == 3) {
                item->setForeground(online ? QColor("#16a34a") : QColor("#94a3b8"));
                item->setText(online ? "● 在线" : "○ 离线");
            }
            m_table->setItem(row, c, item);
        }
    }
    m_table->setColumnWidth(0, 100);
    m_table->setColumnWidth(1, 130);
    m_table->setColumnWidth(2, 132);
    m_table->setColumnWidth(3, 80);
    m_table->setColumnWidth(4, 110);
}

// ---------------------------------------------------------------------------
// LogPage
// ---------------------------------------------------------------------------
LogPage::LogPage(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 18);
    root->setSpacing(14);

    auto *head = new QHBoxLayout;
    auto *titles = new QVBoxLayout;
    titles->setSpacing(2);
    titles->addWidget(pageTitle("通信日志"));
    auto *sub = new QLabel("记录终端注册、心跳、内容下发、命令与回执；支持过滤与导出 CSV");
    sub->setObjectName("pageSubtitle");
    titles->addWidget(sub);
    head->addLayout(titles);
    head->addStretch();

    m_search = new QLineEdit;
    m_search->setPlaceholderText("按终端或内容搜索");
    m_search->setObjectName("searchBox");
    m_search->setFixedWidth(200);
    m_filter = new QComboBox;
    m_filter->addItems({"全部", "content", "cmd", "ack", "hello", "hb_ack", "offline"});
    auto *btnExport = new QPushButton("导出 CSV");
    auto *btnClear = new QPushButton("清空");
    btnClear->setObjectName("dangerButton");
    auto *btnRefresh = new QPushButton("刷新");
    head->addWidget(m_search);
    head->addWidget(m_filter);
    head->addWidget(btnExport);
    head->addWidget(btnClear);
    head->addWidget(btnRefresh);
    root->addLayout(head);

    m_model = new QSqlQueryModel(this);
    auto *proxy = new QSortFilterProxyModel(this);
    proxy->setSourceModel(m_model);
    proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
    proxy->setFilterKeyColumn(-1);

    auto *view = new QTableView;
    view->setModel(proxy);
    view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view->setSelectionBehavior(QAbstractItemView::SelectRows);
    view->setAlternatingRowColors(true);
    view->verticalHeader()->setVisible(false);
    view->verticalHeader()->setDefaultSectionSize(30);
    view->horizontalHeader()->setStretchLastSection(true);
    view->setShowGrid(false);
    root->addWidget(view, 1);
    m_view = view;
    connect(m_model, &QAbstractItemModel::modelReset, this, [this] { applyColumnWidths(); });
    applyColumnWidths();

    m_count = new QLabel;
    m_count->setObjectName("pageSubtitle");
    root->addWidget(m_count);

    connect(m_search, &QLineEdit::textChanged, proxy, &QSortFilterProxyModel::setFilterFixedString);
    connect(btnRefresh, &QPushButton::clicked, this, &LogPage::refresh);
    connect(btnExport, &QPushButton::clicked, this, &LogPage::exportCsv);
    connect(btnClear, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, "确认", "清空全部通信日志？") != QMessageBox::Yes)
            return;
        QSqlQuery(Database::instance().db()).exec("DELETE FROM msg_log");
        refresh();
    });
    connect(m_filter, &QComboBox::currentTextChanged, this, [this](const QString &type) {
        QString sql = "SELECT ts AS 时间, direction AS 方向, terminal AS 终端, type AS 类型,"
                      " payload AS 内容 FROM msg_log";
        if (type != "全部")
            sql += QStringLiteral(" WHERE type='%1'").arg(type);
        sql += " ORDER BY id DESC LIMIT 500";
        m_model->setQuery(sql, Database::instance().db());
        m_count->setText(QStringLiteral("共 %1 条记录（最多显示 500 条）").arg(m_model->rowCount()));
    });

    refresh();
}

void LogPage::applyColumnWidths()
{
    if (!m_view)
        return;
    m_view->setColumnWidth(0, 178);
    m_view->setColumnWidth(1, 60);
    m_view->setColumnWidth(2, 120);
    m_view->setColumnWidth(3, 96);
}

void LogPage::refresh()
{
    m_model->setQuery("SELECT ts AS 时间, direction AS 方向, terminal AS 终端, type AS 类型,"
                      " payload AS 内容 FROM msg_log ORDER BY id DESC LIMIT 500",
                      Database::instance().db());
    m_count->setText(QStringLiteral("共 %1 条记录（最多显示 500 条）").arg(m_model->rowCount()));
}

void LogPage::appendLine(const QString &ts, const QString &dir, const QString &terminal,
                         const QString &type, const QString &payload)
{
    Q_UNUSED(ts) Q_UNUSED(dir) Q_UNUSED(terminal) Q_UNUSED(type) Q_UNUSED(payload)
    // 由定时刷新承担，避免高频写入时反复重建模型
}

void LogPage::exportCsv()
{
    const QString file = QFileDialog::getSaveFileName(
        this, "导出通信日志", QStringLiteral("msg_log_%1.csv")
            .arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmm")),
        "CSV 文件 (*.csv)");
    if (file.isEmpty())
        return;

    QFile f(file);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "导出失败", f.errorString());
        return;
    }
    QTextStream out(&f);
    out.setEncoding(QStringConverter::Utf8);
    out << "时间,方向,终端,类型,内容\n";
    QSqlQuery q(Database::instance().db());
    q.exec("SELECT ts, direction, terminal, type, payload FROM msg_log ORDER BY id");
    while (q.next()) {
        QStringList cells;
        for (int i = 0; i < 5; ++i) {
            QString v = q.value(i).toString();
            v.replace('"', "\"\"");
            cells << QStringLiteral("\"%1\"").arg(v);
        }
        out << cells.join(',') << "\n";
    }
    QMessageBox::information(this, "导出完成", file);
}

// ---------------------------------------------------------------------------
// PublishPage
// ---------------------------------------------------------------------------
PublishPage::PublishPage(BulletinServer *server, QWidget *parent)
    : QWidget(parent), m_server(server)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 18);
    root->setSpacing(14);

    auto *titles = new QVBoxLayout;
    titles->setSpacing(2);
    titles->addWidget(pageTitle("发布中心"));
    auto *sub = new QLabel("选择班级与内容 → 立即或定时推送；任务与结果写入数据库"
                           "（publish_task / publish_log）");
    sub->setObjectName("pageSubtitle");
    titles->addWidget(sub);
    root->addLayout(titles);

    auto *form = new QGroupBox("新建发布任务");
    auto *fl = new QFormLayout(form);
    fl->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    fl->setContentsMargins(20, 18, 20, 16);

    m_classCombo = new QComboBox;
    m_contentCombo = new QComboBox;
    m_contentCombo->addItems({"课表 + 公告 + 图片（完整内容包）", "仅课表", "仅公告", "仅图片"});
    m_note = new QLineEdit;
    m_note->setPlaceholderText("例如：第十四周课表更新");
    m_immediate = new QCheckBox("立即发布");
    m_immediate->setChecked(true);
    m_planEdit = new QDateTimeEdit(QDateTime::currentDateTime().addSecs(300));
    m_planEdit->setCalendarPopup(true);
    m_planEdit->setDisplayFormat("yyyy-MM-dd HH:mm");
    m_planEdit->setEnabled(false);

    m_targets = new QListWidget;
    m_targets->setFixedHeight(120);

    fl->addRow("目标班级", m_classCombo);
    fl->addRow("发布内容", m_contentCombo);
    fl->addRow("备注", m_note);
    fl->addRow("定时", m_planEdit);
    fl->addRow("", m_immediate);
    fl->addRow("目标终端", m_targets);

    auto *btnRow = new QHBoxLayout;
    auto *btnPublish = new QPushButton("发布");
    btnPublish->setObjectName("primaryButton");
    auto *btnRefresh = new QPushButton("刷新任务");
    btnRow->addStretch();
    btnRow->addWidget(btnRefresh);
    btnRow->addWidget(btnPublish);
    auto *holder = new QWidget(this);
    auto *hlay = new QHBoxLayout(holder);
    hlay->setContentsMargins(0, 0, 0, 0);
    hlay->addLayout(btnRow);
    fl->addRow(holder);

    root->addWidget(form);

    auto *taskBox = new QGroupBox("发布任务");
    auto *tl = new QVBoxLayout(taskBox);
    m_tasks = new QTableWidget;
    styleTable(m_tasks, {"编号", "班级", "内容", "目标终端", "计划时间", "状态", "完成时间"});
    m_tasks->setColumnWidth(0, 56);
    m_tasks->setColumnWidth(1, 110);
    m_tasks->setColumnWidth(2, 110);
    m_tasks->setColumnWidth(3, 120);
    m_tasks->setColumnWidth(4, 150);
    m_tasks->setColumnWidth(5, 80);
    tl->addWidget(m_tasks);
    root->addWidget(taskBox, 1);

    connect(m_immediate, &QCheckBox::toggled, this, [this](bool checked) {
        m_planEdit->setEnabled(!checked);
    });
    connect(btnRefresh, &QPushButton::clicked, this, &PublishPage::refresh);
    connect(btnPublish, &QPushButton::clicked, this, [this] { doPublish(false); });

    refresh();
}

void PublishPage::setPlanTime(const QDateTime &dt)
{
    m_immediate->setChecked(false);
    m_planEdit->setDateTime(dt);
}

void PublishPage::refresh()
{
    const QString keep = m_classCombo->currentText();
    m_classCombo->clear();
    QSqlQuery q(Database::instance().db());
    q.exec("SELECT id,name FROM class ORDER BY id");
    while (q.next())
        m_classCombo->addItem(q.value(1).toString(), q.value(0));
    const int idx = m_classCombo->findText(keep);
    if (idx >= 0)
        m_classCombo->setCurrentIndex(idx);

    m_targets->clear();
    QSqlQuery t(Database::instance().db());
    t.exec("SELECT code FROM terminal ORDER BY code");
    while (t.next()) {
        auto *item = new QListWidgetItem(t.value(0).toString(), m_targets);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Checked);
    }

    m_tasks->setRowCount(0);
    QSqlQuery r(Database::instance().db());
    r.exec("SELECT p.id, IFNULL(c.name,'—'), p.content, p.targets, p.plan_time, p.status,"
           " IFNULL(p.done_at,'—') FROM publish_task p LEFT JOIN class c ON c.id=p.class_id"
           " ORDER BY p.id DESC");
    while (r.next()) {
        const int row = m_tasks->rowCount();
        m_tasks->insertRow(row);
        for (int c = 0; c < 7; ++c) {
            auto *item = new QTableWidgetItem(r.value(c).toString());
            item->setTextAlignment(c == 2 || c == 3 ? Qt::AlignLeft | Qt::AlignVCenter
                                                    : Qt::AlignCenter);
            if (c == 5)
                item->setForeground(r.value(c).toString() == "已发布" ? QColor("#16a34a")
                                                                     : QColor("#d97706"));
            m_tasks->setItem(row, c, item);
        }
    }
}

void PublishPage::doPublish(bool fromTimer)
{
    const int classId = m_classCombo->currentData().toInt();
    QStringList targets;
    for (int i = 0; i < m_targets->count(); ++i)
        if (m_targets->item(i)->checkState() == Qt::Checked)
            targets << m_targets->item(i)->text();
    if (targets.isEmpty()) {
        if (!fromTimer)
            QMessageBox::information(this, "提示", "请至少选择一个目标终端。");
        return;
    }

    const QString content = m_contentCombo->currentText();
    const QString note = m_note->text().trimmed();
    const bool immediate = m_immediate->isChecked();
    const QString planTime = immediate ? QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm")
                                       : m_planEdit->dateTime().toString("yyyy-MM-dd HH:mm");
    const QString now = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");

    QSqlQuery ins(Database::instance().db());
    ins.prepare("INSERT INTO publish_task(class_id,content,targets,plan_time,status,created_at)"
                " VALUES(?,?,?,?,?,?)");
    ins.addBindValue(classId);
    ins.addBindValue(note.isEmpty() ? content : QStringLiteral("%1（%2）").arg(content, note));
    ins.addBindValue(targets.join(","));
    ins.addBindValue(planTime);
    ins.addBindValue(immediate ? "已发布" : "待发布");
    ins.addBindValue(now);
    ins.exec();
    const int taskId = ins.lastInsertId().toInt();

    if (!immediate) {
        if (!fromTimer)
            emit statusMessage(QStringLiteral("任务 #%1 已排入计划，%2 到点自动执行")
                                   .arg(taskId).arg(planTime));
        refresh();
        return;
    }

    for (const QString &code : targets) {
        m_server->pushContent(code, classId);
        QSqlQuery log(Database::instance().db());
        log.prepare("INSERT INTO publish_log(ts,terminal,action,detail,result)"
                    " VALUES(?,?,?,?,?)");
        log.addBindValue(now);
        log.addBindValue(code);
        log.addBindValue("publish");
        log.addBindValue(QStringLiteral("任务#%1 %2").arg(taskId).arg(content));
        log.addBindValue("成功");
        log.exec();
    }
    emit statusMessage(QStringLiteral("任务 #%1 已发布到 %2 台终端").arg(taskId).arg(targets.size()));
    refresh();
}

void PublishPage::checkScheduled()
{
    const QString now = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm");
    QSqlQuery q(Database::instance().db());
    q.prepare("SELECT id,class_id,targets FROM publish_task WHERE status='待发布'"
              " AND plan_time<=? ");
    q.addBindValue(now);
    q.exec();
    QList<QVariantList> due;
    while (q.next())
        due << QVariantList{q.value(0), q.value(1), q.value(2)};

    for (const QVariantList &row : due) {
        const int id = row[0].toInt();
        const int classId = row[1].toInt();
        const QStringList targets = row[2].toString().split(',', Qt::SkipEmptyParts);
        for (const QString &code : targets) {
            m_server->pushContent(code, classId);
            QSqlQuery log(Database::instance().db());
            log.prepare("INSERT INTO publish_log(ts,terminal,action,detail,result)"
                        " VALUES(?,?,?,?,?)");
            log.addBindValue(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
            log.addBindValue(code);
            log.addBindValue("scheduled");
            log.addBindValue(QStringLiteral("定时任务#%1 到点执行").arg(id));
            log.addBindValue("成功");
            log.exec();
        }
        QSqlQuery upd(Database::instance().db());
        upd.prepare("UPDATE publish_task SET status='已发布', done_at=? WHERE id=?");
        upd.addBindValue(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
        upd.addBindValue(id);
        upd.exec();
        emit statusMessage(QStringLiteral("定时任务 #%1 已执行").arg(id));
    }
    if (!due.isEmpty())
        refresh();
}
