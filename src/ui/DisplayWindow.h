#pragma once

#include <QJsonObject>
#include <QWidget>

class QGraphicsScene;
class QGraphicsVideoItem;
class QGraphicsView;

class QLabel;
class QMediaPlayer;
class QStackedWidget;
class QTableWidget;
class QTimer;
class QVBoxLayout;

class TerminalClient;

// 全屏班牌端：课表 / 公告 / 图片轮播 / 视频 四页自动轮播，接收管理端下发的内容与命令
class DisplayWindow : public QWidget
{
    Q_OBJECT
public:
    DisplayWindow(QString code, int classId, bool standalone, QWidget *parent = nullptr);

    void connectToServer(const QString &host, quint16 port);
    void applyContent(const QJsonObject &content);
    void gotoSlide(int index);
    int slideCount() const { return 4; }
    QString currentPageName() const;

    // 供截图与自检使用
    void setClockText(const QString &text);
    void stopRotation();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void buildUi();
    void buildSlides();
    void rotateNext();
    void updateClock();
    void showStatus(bool online, const QString &text);

    void fillCourses(const QJsonObject &content);
    void fillNotices(const QJsonObject &content);
    void fillImages(const QJsonObject &content);
    void fillVideos(const QJsonObject &content);

    QString m_code;
    int m_classId = 0;
    bool m_standalone = false;
    QJsonObject m_content;
    int m_current = 0;

    QLabel *m_classLabel = nullptr;
    QLabel *m_clockLabel = nullptr;
    QLabel *m_dateLabel = nullptr;
    QLabel *m_statusDot = nullptr;
    QLabel *m_statusText = nullptr;
    QLabel *m_pageLabel = nullptr;

    QStackedWidget *m_stack = nullptr;
    QTableWidget *m_courseTable = nullptr;
    QVBoxLayout *m_noticeLayout = nullptr;
    QLabel *m_imageLabel = nullptr;
    QLabel *m_imageCaption = nullptr;
    QWidget *m_videoPage = nullptr;
    QGraphicsView *m_videoView = nullptr;
    QGraphicsScene *m_videoScene = nullptr;
    QGraphicsVideoItem *m_videoItem = nullptr;
    QMediaPlayer *m_player = nullptr;
    QLabel *m_videoCaption = nullptr;

    QTimer *m_rotateTimer = nullptr;
    QTimer *m_clockTimer = nullptr;

    TerminalClient *m_client = nullptr;

    int m_imageIndex = 0;
    int m_videoIndex = 0;
};
