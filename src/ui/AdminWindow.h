#pragma once

#include <QWidget>

class BulletinServer;
class CrudPage;
class DashboardPage;
class LogPage;
class PublishPage;
class TerminalPage;
class QLabel;
class QPushButton;
class QStackedWidget;
class QTimer;

// 管理端主窗口：无边框 + 自绘标题栏 + 左侧导航 + 页面堆栈
class AdminWindow : public QWidget
{
    Q_OBJECT
public:
    explicit AdminWindow(QWidget *parent = nullptr);

    bool startServer(quint16 port);
    void navigate(int index);          // 供 --shots 使用
    int pageCount() const;
    void showStatus(const QString &text);

private:
    void buildUi();
    void buildSidebar(class QVBoxLayout *layout);
    void buildPages();
    void loadStyle();

    BulletinServer *m_server = nullptr;
    QStackedWidget *m_stack = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_title = nullptr;
    QList<QPushButton *> m_navButtons;

    DashboardPage *m_dashboard = nullptr;
    CrudPage *m_classPage = nullptr;
    CrudPage *m_coursePage = nullptr;
    CrudPage *m_noticePage = nullptr;
    CrudPage *m_mediaPage = nullptr;
    TerminalPage *m_terminalPage = nullptr;
    PublishPage *m_publishPage = nullptr;
    LogPage *m_logPage = nullptr;
    QTimer *m_taskTimer = nullptr;
};
