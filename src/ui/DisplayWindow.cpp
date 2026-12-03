#include "ui/DisplayWindow.h"

#include "config.h"
#include "net/TerminalClient.h"

#include <QAudioOutput>
#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QFrame>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QGraphicsVideoItem>
#include <QResizeEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonValue>
#include <QLabel>
#include <QMediaPlayer>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QVideoWidget>

namespace {

const char *kPageNames[] = {"课表", "班级公告", "校园掠影", "宣传视频"};

QString resolvePath(const QString &path)
{
    if (path.isEmpty())
        return path;
    QFileInfo info(path);
    if (info.isAbsolute())
        return path;
    return QCoreApplication::applicationDirPath() + "/" + path;
}

} // namespace

DisplayWindow::DisplayWindow(QString code, int classId, bool standalone, QWidget *parent)
    : QWidget(parent), m_code(std::move(code)), m_classId(classId), m_standalone(standalone)
{
    setWindowTitle(QStringLiteral("电子班牌终端 %1").arg(m_code));
    setStyleSheet("background:#0f1420;color:#e8ecf4;");
    buildUi();

    m_clockTimer = new QTimer(this);
    m_clockTimer->setInterval(1000);
    connect(m_clockTimer, &QTimer::timeout, this, &DisplayWindow::updateClock);
    m_clockTimer->start();
    updateClock();

    m_rotateTimer = new QTimer(this);
    m_rotateTimer->setInterval(cfg::SLIDE_SECONDS * 1000);
    connect(m_rotateTimer, &QTimer::timeout, this, &DisplayWindow::rotateNext);

    m_client = new TerminalClient(this);
    connect(m_client, &TerminalClient::contentReceived, this, &DisplayWindow::applyContent);
    connect(m_client, &TerminalClient::commandReceived, this,
            [this](const QString &action, const QJsonObject &params) {
                if (action == "goto") {
                    gotoSlide(params.value("page").toInt(0));
                    m_rotateTimer->stop();
                    QTimer::singleShot(cfg::SLIDE_SECONDS * 1000, this, [this] {
                        m_rotateTimer->start();
                    });
                } else if (action == "refresh") {
                    applyContent(m_content);
                } else if (action == "stopRotate") {
                    m_rotateTimer->stop();
                } else if (action == "startRotate") {
                    m_rotateTimer->start();
                }
            });
    connect(m_client, &TerminalClient::connectionChanged, this,
            [this](bool online, const QString &text) {
                showStatus(online, text);
                if (online)
                    m_rotateTimer->start();
            });
    connect(m_client, &TerminalClient::logLine, this,
            [](const QString &dir, const QString &type, const QString &payload) {
                qInfo("[终端%s] %s %s", qPrintable(dir), qPrintable(type), qPrintable(payload));
            });
}

void DisplayWindow::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // 顶栏
    auto *header = new QWidget;
    header->setObjectName("displayHeader");
    header->setFixedHeight(92);
    header->setStyleSheet("#displayHeader{background:#151c2c;border-bottom:1px solid #223; }");
    auto *hl = new QHBoxLayout(header);
    hl->setContentsMargins(36, 10, 36, 10);

    auto *left = new QVBoxLayout;
    left->setSpacing(2);
    auto *school = new QLabel("东莞理工学院 · 计算机科学与技术学院");
    school->setStyleSheet("color:#8fa3c8;font-size:15px;");
    m_classLabel = new QLabel(QStringLiteral("班级 %1").arg(m_code));
    m_classLabel->setStyleSheet("font-size:30px;font-weight:700;color:#ffffff;");
    left->addWidget(school);
    left->addWidget(m_classLabel);
    hl->addLayout(left);
    hl->addStretch();

    auto *right = new QVBoxLayout;
    right->setSpacing(0);
    m_clockLabel = new QLabel("--:--:--");
    m_clockLabel->setAlignment(Qt::AlignRight);
    m_clockLabel->setStyleSheet("font-size:38px;font-weight:600;color:#ffffff;");
    m_dateLabel = new QLabel;
    m_dateLabel->setAlignment(Qt::AlignRight);
    m_dateLabel->setStyleSheet("font-size:15px;color:#8fa3c8;");
    right->addWidget(m_clockLabel);
    right->addWidget(m_dateLabel);
    hl->addLayout(right);

    hl->addSpacing(28);
    auto *stateBox = new QVBoxLayout;
    stateBox->setSpacing(2);
    m_statusDot = new QLabel("●");
    m_statusDot->setStyleSheet("color:#f59e0b;font-size:22px;");
    m_statusText = new QLabel("未连接");
    m_statusText->setStyleSheet("color:#8fa3c8;font-size:13px;");
    stateBox->addWidget(m_statusDot, 0, Qt::AlignCenter);
    stateBox->addWidget(m_statusText, 0, Qt::AlignCenter);
    hl->addLayout(stateBox);

    root->addWidget(header);

    // 内容页
    m_stack = new QStackedWidget;
    buildSlides();
    root->addWidget(m_stack, 1);

    // 底部
    auto *footer = new QWidget;
    footer->setFixedHeight(54);
    footer->setStyleSheet("background:#151c2c;border-top:1px solid #223;");
    auto *fl = new QHBoxLayout(footer);
    fl->setContentsMargins(36, 0, 36, 0);
    m_pageLabel = new QLabel(QStringLiteral("1 / 4"));
    m_pageLabel->setStyleSheet("color:#8fa3c8;font-size:14px;");
    auto *hint = new QLabel(QStringLiteral("终端编号 %1　·　%2").arg(m_code, cfg::APP_VERSION));
    hint->setStyleSheet("color:#5c6b85;font-size:13px;");
    fl->addWidget(m_pageLabel);
    fl->addStretch();
    fl->addWidget(hint);
    root->addWidget(footer);
}

void DisplayWindow::buildSlides()
{
    // 1. 课表
    auto *coursePage = new QWidget;
    auto *cl = new QVBoxLayout(coursePage);
    cl->setContentsMargins(36, 24, 36, 16);
    auto *courseTitle = new QLabel("今日课表");
    courseTitle->setStyleSheet("font-size:24px;font-weight:600;color:#ffffff;");
    cl->addWidget(courseTitle);
    m_courseTable = new QTableWidget;
    m_courseTable->setColumnCount(5);
    m_courseTable->setHorizontalHeaderLabels({"节次", "时间", "课程", "教师", "教室"});
    m_courseTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_courseTable->horizontalHeader()->setFixedHeight(46);
    m_courseTable->verticalHeader()->setVisible(false);
    m_courseTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_courseTable->setSelectionMode(QAbstractItemView::NoSelection);
    m_courseTable->setShowGrid(false);
    m_courseTable->setAlternatingRowColors(true);
    m_courseTable->setStyleSheet(
        "QTableWidget{background:transparent;alternate-background-color:#151c2c;color:#e8ecf4;"
        "font-size:19px;border:none;}"
        "QHeaderView::section{background:#1b2436;color:#8fa3c8;font-size:15px;border:none;"
        "padding:6px;}");
    cl->addWidget(m_courseTable, 1);
    m_stack->addWidget(coursePage);

    // 2. 公告
    auto *noticePage = new QWidget;
    auto *nl = new QVBoxLayout(noticePage);
    nl->setContentsMargins(36, 24, 36, 16);
    auto *noticeTitle = new QLabel("班级公告 · 通知");
    noticeTitle->setStyleSheet("font-size:24px;font-weight:600;color:#ffffff;");
    nl->addWidget(noticeTitle);
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet("background:transparent;");
    auto *holder = new QWidget;
    m_noticeLayout = new QVBoxLayout(holder);
    m_noticeLayout->setContentsMargins(0, 8, 0, 8);
    m_noticeLayout->setSpacing(14);
    m_noticeLayout->addStretch();
    scroll->setWidget(holder);
    nl->addWidget(scroll, 1);
    m_stack->addWidget(noticePage);

    // 3. 图片
    auto *imagePage = new QWidget;
    auto *il = new QVBoxLayout(imagePage);
    il->setContentsMargins(36, 24, 36, 16);
    auto *imgTitle = new QLabel("校园掠影");
    imgTitle->setStyleSheet("font-size:24px;font-weight:600;color:#ffffff;");
    il->addWidget(imgTitle);
    m_imageLabel = new QLabel("暂无图片素材");
    m_imageLabel->setAlignment(Qt::AlignCenter);
    m_imageLabel->setStyleSheet("color:#5c6b85;font-size:18px;background:#151c2c;"
                                "border-radius:12px;");
    m_imageLabel->setMinimumHeight(360);
    il->addWidget(m_imageLabel, 1);
    m_imageCaption = new QLabel("");
    m_imageCaption->setStyleSheet("color:#8fa3c8;font-size:15px;");
    m_imageCaption->setAlignment(Qt::AlignCenter);
    il->addWidget(m_imageCaption);
    m_stack->addWidget(imagePage);

    // 4. 视频
    m_videoPage = new QWidget;
    auto *vl = new QVBoxLayout(m_videoPage);
    vl->setContentsMargins(36, 24, 36, 16);
    auto *videoTitle = new QLabel("校园宣传视频");
    videoTitle->setStyleSheet("font-size:24px;font-weight:600;color:#ffffff;");
    vl->addWidget(videoTitle);
    // 用 QGraphicsVideoItem 而不是 QVideoWidget：视频帧画在场景里，
    // 这样界面截图（grab）也能拍到画面，答辩与报告里的截图才可信。
    m_videoScene = new QGraphicsScene(this);
    m_videoItem = new QGraphicsVideoItem;
    m_videoItem->setAspectRatioMode(Qt::KeepAspectRatio);
    m_videoScene->addItem(m_videoItem);
    m_videoView = new QGraphicsView(m_videoScene);
    m_videoView->setMinimumHeight(360);
    m_videoView->setFrameShape(QFrame::NoFrame);
    m_videoView->setStyleSheet("background:#000000;border-radius:12px;");
    m_videoView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_videoView->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_videoView->installEventFilter(this);
    m_videoCaption = new QLabel("等待视频素材");
    m_videoCaption->setStyleSheet("color:#8fa3c8;font-size:15px;");
    m_videoCaption->setAlignment(Qt::AlignCenter);
    vl->addWidget(m_videoView, 1);
    vl->addWidget(m_videoCaption);

    m_player = new QMediaPlayer(this);
    auto *audio = new QAudioOutput(this);
    audio->setVolume(0.35);
    m_player->setAudioOutput(audio);
    m_player->setVideoOutput(m_videoItem);
    m_player->setLoops(QMediaPlayer::Infinite);
    connect(m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error err,
                                                               const QString &msg) {
        Q_UNUSED(err)
        m_videoCaption->setText(QStringLiteral("视频无法播放：%1").arg(msg));
    });
    m_stack->addWidget(m_videoPage);
}

void DisplayWindow::updateClock()
{
    const QDateTime now = QDateTime::currentDateTime();
    m_clockLabel->setText(now.toString("HH:mm:ss"));
    static const char *week[] = {"周一", "周二", "周三", "周四", "周五", "周六", "周日"};
    m_dateLabel->setText(QStringLiteral("%1　%2").arg(now.toString("yyyy年M月d日"),
                                                     week[now.date().dayOfWeek() - 1]));
}

bool DisplayWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_videoView && event->type() == QEvent::Resize && m_videoItem) {
        const QSize sz = m_videoView->viewport()->size();
        m_videoScene->setSceneRect(0, 0, sz.width(), sz.height());
        m_videoItem->setSize(QSizeF(qMax(10, sz.width() - 6), qMax(10, sz.height() - 6)));
    }
    return QWidget::eventFilter(watched, event);
}

void DisplayWindow::connectToServer(const QString &host, quint16 port)
{
    showStatus(false, QStringLiteral("正在连接 %1:%2 …").arg(host).arg(port));
    if (m_client)
        m_client->connectToServer(host, port, m_code, m_classId);
}

void DisplayWindow::setClockText(const QString &text)
{
    m_clockLabel->setText(text);
}

void DisplayWindow::stopRotation()
{
    m_rotateTimer->stop();
    m_clockTimer->stop();
}

void DisplayWindow::rotateNext()
{
    gotoSlide((m_current + 1) % slideCount());
}

QString DisplayWindow::currentPageName() const
{
    return kPageNames[m_current];
}

void DisplayWindow::gotoSlide(int index)
{
    if (index < 0 || index >= m_stack->count())
        return;
    m_current = index;
    m_stack->setCurrentIndex(index);
    m_pageLabel->setText(QStringLiteral("%1 / %2").arg(index + 1).arg(m_stack->count()));
    m_pageLabel->setText(QStringLiteral("%1 / %2　·　%3")
                             .arg(index + 1).arg(m_stack->count())
                             .arg(kPageNames[index]));
    if (m_player) {   // 只有视频页才播放，离开时暂停，避免后台占用解码资源
        if (index == 3 && !m_player->source().isEmpty())
            m_player->play();
        else
            m_player->pause();
    }
    if (!m_standalone && m_client)
        m_client->reportPage(currentPageName());
}

void DisplayWindow::showStatus(bool online, const QString &text)
{
    m_statusDot->setStyleSheet(online ? "color:#22c55e;font-size:22px;"
                                      : "color:#ef4444;font-size:22px;");
    m_statusText->setText(online ? "在线" : "离线");
    setToolTip(text);
}

void DisplayWindow::applyContent(const QJsonObject &content)
{
    m_content = content;
    const QJsonObject cls = content.value("class").toObject();
    if (!cls.isEmpty())
        m_classLabel->setText(QStringLiteral("%1　·　%2")
                                  .arg(cls.value("name").toString(),
                                       cls.value("head").toString()));
    fillCourses(content);
    fillNotices(content);
    fillImages(content);
    fillVideos(content);
}

void DisplayWindow::fillCourses(const QJsonObject &content)
{
    const int today = QDate::currentDate().dayOfWeek();
    QJsonArray all = content.value("courses").toArray();
    QList<QJsonObject> todayCourses;
    for (const auto &v : all) {
        const QJsonObject o = v.toObject();
        if (o.value("weekday").toInt() == today)
            todayCourses << o;
    }
    if (todayCourses.isEmpty()) {   // 周末等情况：展示周一课表，避免空屏
        for (const auto &v : all)
            if (v.toObject().value("weekday").toInt() == 1)
                todayCourses << v.toObject();
    }

    m_courseTable->setRowCount(todayCourses.size());
    for (int r = 0; r < todayCourses.size(); ++r) {
        const QJsonObject o = todayCourses.at(r);
        const QStringList cells = {
            QStringLiteral("第 %1 节").arg(o.value("period").toInt()),
            QStringLiteral("%1-%2").arg(o.value("start").toString(), o.value("end").toString()),
            o.value("subject").toString(),
            o.value("teacher").toString(),
            o.value("room").toString()};
        for (int c = 0; c < cells.size(); ++c) {
            auto *item = new QTableWidgetItem(cells[c]);
            item->setTextAlignment(Qt::AlignCenter);
            if (c == 2)
                item->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
            m_courseTable->setItem(r, c, item);
        }
        m_courseTable->setRowHeight(r, 52);
    }
}

void DisplayWindow::fillNotices(const QJsonObject &content)
{
    while (m_noticeLayout->count() > 1) {
        QLayoutItem *item = m_noticeLayout->takeAt(0);
        if (item->widget())
            item->widget()->deleteLater();
        delete item;
    }

    const QJsonArray notices = content.value("notices").toArray();
    if (notices.isEmpty()) {
        auto *empty = new QLabel("暂无公告");
        empty->setStyleSheet("color:#5c6b85;font-size:18px;");
        m_noticeLayout->insertWidget(0, empty);
        return;
    }

    int pos = 0;
    for (const auto &v : notices) {
        const QJsonObject o = v.toObject();
        auto *card = new QWidget;
        card->setStyleSheet("background:#151c2c;border-radius:10px;");
        auto *lay = new QVBoxLayout(card);
        lay->setContentsMargins(22, 16, 22, 16);
        lay->setSpacing(6);

        auto *head = new QHBoxLayout;
        auto *tag = new QLabel(o.value("category").toString());
        tag->setStyleSheet("color:#f08a3c;font-size:14px;font-weight:600;");
        auto *time = new QLabel(o.value("publishAt").toString());
        time->setStyleSheet("color:#5c6b85;font-size:13px;");
        head->addWidget(tag);
        head->addStretch();
        head->addWidget(time);
        lay->addLayout(head);

        auto *title = new QLabel(o.value("title").toString());
        title->setStyleSheet("color:#ffffff;font-size:21px;font-weight:600;");
        title->setWordWrap(true);
        lay->addWidget(title);

        auto *body = new QLabel(o.value("content").toString());
        body->setStyleSheet("color:#a9b7cd;font-size:16px;");
        body->setWordWrap(true);
        lay->addWidget(body);

        m_noticeLayout->insertWidget(pos++, card);
    }
}

void DisplayWindow::fillImages(const QJsonObject &content)
{
    const QJsonArray images = content.value("images").toArray();
    if (images.isEmpty()) {
        m_imageLabel->setText("暂无图片素材");
        m_imageCaption->clear();
        return;
    }
    m_imageIndex = m_imageIndex % images.size();
    const QJsonObject o = images.at(m_imageIndex).toObject();
    const QString path = resolvePath(o.value("path").toString());
    QPixmap pix(path);
    if (pix.isNull()) {
        m_imageLabel->setText(QStringLiteral("图片缺失：%1").arg(path));
    } else {
        m_imageLabel->setPixmap(pix.scaled(m_imageLabel->size(), Qt::KeepAspectRatio,
                                           Qt::SmoothTransformation));
        m_imageLabel->setText("");
    }
    m_imageCaption->setText(QStringLiteral("%1　（%2/%3）")
                                .arg(o.value("title").toString())
                                .arg(m_imageIndex + 1)
                                .arg(images.size()));
}

void DisplayWindow::fillVideos(const QJsonObject &content)
{
    const QJsonArray videos = content.value("videos").toArray();
    if (videos.isEmpty()) {
        m_player->stop();
        m_videoCaption->setText("暂无视频素材");
        return;
    }
    m_videoIndex = m_videoIndex % videos.size();
    const QJsonObject o = videos.at(m_videoIndex).toObject();
    const QString path = resolvePath(o.value("path").toString());
    m_videoCaption->setText(QStringLiteral("%1　·　%2").arg(o.value("title").toString(), path));
    m_player->setSource(QUrl::fromLocalFile(path));
    if (m_stack->currentIndex() == 3)
        m_player->play();
}
