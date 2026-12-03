#pragma once

#include <QDateTime>
#include <QWidget>

class BulletinServer;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QSqlQueryModel;
class QTableView;
class QTableWidget;
class QCheckBox;
class QDateTimeEdit;

// 总览：统计卡片 + 终端在线表 + 最近发布记录
class DashboardPage : public QWidget
{
    Q_OBJECT
public:
    explicit DashboardPage(BulletinServer *server, QWidget *parent = nullptr);
    void refresh();

signals:
    void statusMessage(const QString &text);

private:
    BulletinServer *m_server = nullptr;
    QLabel *m_cardClass = nullptr;
    QLabel *m_cardOnline = nullptr;
    QLabel *m_cardNotice = nullptr;
    QLabel *m_cardCourse = nullptr;
    QTableWidget *m_terminals = nullptr;
    QTableWidget *m_logs = nullptr;
};

// 终端管理：在线状态、当前页面、启动模拟终端、推送与切页
class TerminalPage : public QWidget
{
    Q_OBJECT
public:
    explicit TerminalPage(BulletinServer *server, QWidget *parent = nullptr);
    void refresh();

signals:
    void statusMessage(const QString &text);
    void terminalLaunched(const QString &code);

private:
    QString selectedCode() const;
    BulletinServer *m_server = nullptr;
    QTableWidget *m_table = nullptr;
};

// 通信日志：MsgLog 表格 + 过滤 + 清空 + 导出
class LogPage : public QWidget
{
    Q_OBJECT
public:
    explicit LogPage(QWidget *parent = nullptr);
    void refresh();
    void appendLine(const QString &ts, const QString &dir, const QString &terminal,
                    const QString &type, const QString &payload);
    void exportCsv();

private:
    void applyColumnWidths();
    QSqlQueryModel *m_model = nullptr;
    QTableView *m_view = nullptr;
    QComboBox *m_filter = nullptr;
    QLineEdit *m_search = nullptr;
    QLabel *m_count = nullptr;
};

// 发布中心：选班级 / 选内容 / 定时 或 立即发布，并记录任务
class PublishPage : public QWidget
{
    Q_OBJECT
public:
    explicit PublishPage(BulletinServer *server, QWidget *parent = nullptr);
    void refresh();
    void checkScheduled();

signals:
    void statusMessage(const QString &text);

private:
    void doPublish(bool fromTimer);
    BulletinServer *m_server = nullptr;
    QComboBox *m_classCombo = nullptr;
    QComboBox *m_contentCombo = nullptr;
    QLineEdit *m_note = nullptr;
    QCheckBox *m_immediate = nullptr;
    QDateTimeEdit *m_planEdit = nullptr;
    QListWidget *m_targets = nullptr;
    QTableWidget *m_tasks = nullptr;

public:
    void setPlanTime(const QDateTime &dt);
    QDateTimeEdit *planEdit() const { return m_planEdit; }
};
