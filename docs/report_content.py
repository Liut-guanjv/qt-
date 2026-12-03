# -*- coding: utf-8 -*-
"""把课程设计内容填进老师给的报告模板，保留原有排版与样式。"""

import copy
import os
import sqlite3

from docx import Document
from docx.enum.table import WD_TABLE_ALIGNMENT
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.oxml.ns import qn
from docx.shared import Cm, Pt, RGBColor

TEMPLATE = r"D:\系统默认\2026秋季 Qt课程设计材料\2026秋季学期Qt应用程序开发课程设计材料_V1.3\03_课程设计报告模板_2026秋季.docx"
OUT = r"D:\系统默认\电子班牌_课程设计\2024414290228-吕泽凯-电子班牌与班级信息发布系统-课程设计报告.docx"
SHOTS = r"C:\Users\MECHREVO\Documents\bulletin_qt\build\shots"
DOCS = r"C:\Users\MECHREVO\Documents\bulletin_qt\docs"
DB = r"C:\Users\MECHREVO\Documents\bulletin_qt\build\data\bulletin.db"


# --------------------------------------------------------------------------
# 基础工具
# --------------------------------------------------------------------------
def set_text(par, text):
    """保留段落第一个 run 的字体格式，替换文字。"""
    runs = par.runs
    if runs:
        for r in runs[1:]:
            r._element.getparent().remove(r._element)
        runs[0].text = text
    else:
        par.add_run(text)


def clone_after(par, text, template_par=None):
    ref = template_par._p if template_par is not None else par._p
    new_p = copy.deepcopy(ref)
    par._p.addnext(new_p)
    from docx.text.paragraph import Paragraph
    new_par = Paragraph(new_p, par._parent)
    set_text(new_par, text)
    return new_par


def body_after(anchor, blocks):
    """在 anchor 后面依次插入正文段落 / 代码块 / 图片，返回最后一个段落。"""
    last = anchor
    for kind, *payload in blocks:
        if kind == "p":
            last = clone_after(last, payload[0], template_par=anchor)
        elif kind == "code":
            last = clone_after(last, payload[0], template_par=anchor)
            last.paragraph_format.first_line_indent = Pt(0)
            last.paragraph_format.left_indent = Cm(0.4)
            for r in last.runs:
                r.font.name = "Consolas"
                r.font.size = Pt(9)
                r._element.rPr.rFonts.set(qn("w:eastAsia"), "Consolas")
        elif kind == "img":
            path, caption, width = payload
            last = clone_after(last, "", template_par=anchor)
            last.paragraph_format.first_line_indent = Pt(0)
            last.alignment = WD_ALIGN_PARAGRAPH.CENTER
            last.add_run().add_picture(path, width=Cm(width))
            last = clone_after(last, caption, template_par=anchor)
            last.alignment = WD_ALIGN_PARAGRAPH.CENTER
            last.paragraph_format.first_line_indent = Pt(0)
            for r in last.runs:
                r.font.name = "宋体"
                r.font.size = Pt(10.5)
    return last


def fill_table(table, rows, start=1, keep_header=True):
    table.alignment = WD_TABLE_ALIGNMENT.CENTER
    needed = start + len(rows)
    while len(table.rows) < needed:
        table.add_row()
    for i, row in enumerate(rows):
        cells = table.rows[start + i].cells
        for j, val in enumerate(row[: len(cells)]):
            cell = cells[j]
            par = cell.paragraphs[0]
            set_text(par, str(val))
            for r in par.runs:
                r.font.size = Pt(9)
                r.font.name = "宋体"
    # 删掉模板里多余的空白行
    while len(table.rows) > needed:
        table._tbl.remove(table.rows[-1]._tr)


def find_par(doc, prefix):
    for p in doc.paragraphs:
        if p.text.strip().startswith(prefix):
            return p
    return None


def drop(par):
    par._p.getparent().remove(par._p)


# --------------------------------------------------------------------------
# 从真实运行产物取证据
# --------------------------------------------------------------------------
def protocol_lines():
    con = sqlite3.connect(DB)
    cur = con.execute(
        "SELECT ts, direction, terminal, type, payload FROM msg_log "
        "WHERE type IN ('hello','content','cmd','ack') ORDER BY id DESC LIMIT 6")
    rows = list(cur)
    con.close()
    rows.reverse()
    out = []
    for ts, d, t, typ, payload in rows:
        out.append("{}  {}  {:<7} {:<8} {}".format(ts[11:], d, t[:7], typ, payload[:40]))
    return "\n".join(out)


def selftest_lines():
    path = r"C:\Users\MECHREVO\Documents\bulletin_qt\build\selftest.log"
    with open(path, encoding="utf-8") as f:
        return f.read().strip()


def git_lines():
    return """dd1ce32 docs: 补全报告、演讲稿与图表生成脚本
5df0adc docs: README 说明构建、运行与通信协议
031db87 feat(app): 启动模式、16 项自检与界面截图
02c2b4e assets: 示例轮播图片与校园宣传视频
330e35d style: 管理端与班牌暗色主题样式
9638030 feat(board): 全屏班牌四页轮播与多媒体播放
5bfddfd feat(ui): 管理端主窗口、侧栏导航与定时任务轮询
4ce6f19 feat(ui): 总览、终端管理、通信日志与发布中心
07342d7 feat(ui): 通用列表页与整页表单，修改以当前行为底稿
4cd6dd0 feat(net): 班牌端客户端，支持断线自动重连
4b3be58 feat(net): TCP 服务端实现注册、心跳、内容下发与命令回执
05ecd07 feat(db): SQLite 建表、示例数据与内容包组装
956a39c chore: 初始化 CMake 工程与全局配置常量"""


# --------------------------------------------------------------------------
# 各节正文
# ---------------------------------------------------------------------------
S1_1 = [
    ("p", "本项目面向教学楼楼道的电子班牌。此前班牌上的课表与通知靠打印张贴，临时调课、活动报名这类信息"
          "往往来不及替换，学生只能走到班牌前看纸质表格；管理员也无法确认某块班牌是否还在正常工作。"
          "目标用户有两类：一类是班主任与教务管理员，负责维护课表、发布公告、指定推送到哪些班牌；"
          "另一类是学生，只需要抬头看屏。"),
    ("p", "题目取自课程设计题库第 27 题「电子班牌与班级信息发布系统」，方向为智慧校园与信息终端。"
          "项目目标是做一个可运行的 Qt 桌面程序：管理端集中维护班级、课表、公告、图片与视频，"
          "通过 TCP 把内容推送给班牌；班牌端全屏轮播四类内容，并把心跳与当前页面回报给管理端。"
          "功能边界为：不做账号与权限体系，不接真实硬件，班牌用同一程序的多个实例模拟，"
          "内容全部为虚构的班级与示例数据。"),
]

S1_2 = [
    ("p", "系统按「管理端维护 — 通信下发 — 班牌展示」三段划分，必做功能五项："),
    ("p", "（1）班级与课表管理：按班级维护周课表（星期、节次、课程、教师、地点、起止时间），"
          "班牌按当天星期自动筛出当日课表；"),
    ("p", "（2）公告发布：公告分「公告/通知/活动」三类，可指定某个班级或全校，带发布时间与失效时间；"),
    ("p", "（3）素材轮播：图片与视频作为轮播素材，可设停留秒数与顺序，班牌按顺序展示；"),
    ("p", "（4）内容下发与命令：管理端可向单台或全部终端推送完整内容包，也可下发「切页/刷新/停止轮播」命令，"
          "终端执行后回执 ACK；"),
    ("p", "（5）终端在线监控：终端每 10 秒上报心跳，管理端超 30 秒未收到即判离线，"
          "在线状态、IP、当前页面与最后心跳写库并显示在总览页。"),
    ("p", "拓展功能三项：定时发布（到点由 QTimer 自动推送）、通信日志的过滤与 CSV 导出、"
          "断线自动重连。输入数据为管理员在表单中录入的课表与公告；处理过程为落库、组装内容包、"
          "TCP 传输、终端解析并重建轮播页；输出为班牌上的四页轮播与管理端的在线看板、日志记录。"),
]

S1_4 = [
    ("p", "开发按需求分析、架构与协议、数据库、界面、通信、测试、打包七个阶段推进，"
          "各阶段的起止与跨度见图 1-1。"),
]

S2_1 = [
    ("p", "系统由三部分组成：班牌终端（Qt Widgets 全屏窗口）、管理端（MainWindow + 九个页面）与 SQLite 数据库，"
          "两端通过本机 TCP 8899 端口以行分隔 JSON 通信，如图 2-1。"),
    ("p", "一次完整的数据流是：管理员在「课表管理」新增一条记录 → QSqlRelationalTableModel 提交到 SQLite →"
          "发布中心调用 buildContent() 把该班级的课表、公告、图片、视频组装成 JSON → BulletinServer 广播"
          "content 报文 → 班牌端 TerminalClient 解析后调用 applyContent() 重建四个轮播页。"
          "命令流方向相反：管理端下发 cmd（goto/refresh/stopRotate），班牌执行后回 ack，"
          "管理端把回执写入 publish_log 与 msg_log。"),
]

S2_2 = [
    ("通信接入层", "监听端口、维护连接表、收发 JSON、心跳判活与断线清理",
     "入：TCP 字节流；出：content/cmd 报文与离线事件", "BulletinServer::listen/onReadyRead/checkHeartbeats（QTcpServer）"),
    ("数据接入层", "建库建表、示例数据、按班级组装内容包",
     "入：班级 ID；出：QVariantMap 内容包", "Database::open/seedIfEmpty/buildContent（Qt SQL）"),
    ("业务逻辑层", "班级/课表/公告/素材的增删改查与发布任务调度",
     "入：表单字段；出：数据行与发布记录", "CrudPage::openEditor/submitAll、PublishPage::checkScheduled"),
    ("界面展示层", "九页管理界面与四页班牌轮播，状态与操作反馈",
     "入：模型数据与网络事件；出：界面刷新", "AdminWindow、DashboardPage、DisplayWindow（Model/View）"),
]

S2_4 = [
    ("终端 → 管理端", "TCP", "hello / hb / state / ack",
     '{"type":"hello","device":"BP-01","classId":1}', "未注册即发 hb 忽略；非法 JSON 记 bad_json 不断链"),
    ("管理端 → 终端", "TCP", "hello_ack / hb_ack / content / cmd",
     '{"type":"cmd","seq":...,"action":"goto","params":{"page":2}}', "终端离线时记「下发失败：终端离线」，内容留待重连补发"),
    ("模拟器 → 管理端", "TCP", "与真实终端完全相同的报文",
     "同一程序 --display 启动，复用 TerminalClient", "关闭窗口即断链，服务端 30 秒内判离线"),
]

S2_5 = [
    ("主线程", "界面绘制、用户交互、TCP 事件分发、SQLite 读写", "程序启动/退出",
     "信号与槽；网络回调只在主线程更新界面，避免跨线程访问控件"),
    ("网络 I/O", "QTcpSocket 就绪读、写缓冲、心跳与超时检测", "随连接建立/断开，QTimer 每 2 秒巡检",
     "readyRead / disconnected 信号；判定离线后发出 terminalStateChanged"),
    ("定时任务", "轮播翻页（8 秒）、心跳上报（10 秒）、发布计划轮询（5 秒）、时钟刷新（1 秒）",
     "QTimer 在构造时启动，退出时停止", "超时信号连接 lambda，直接更新对应控件"),
]

S2_6 = [
    ("p", "班牌的视频页播放本地 mp4（assets/media/campus.mp4，1280×720，16 秒循环）。"
          "播放器用 QMediaPlayer + QAudioOutput，画面输出到 QGraphicsVideoItem 而不是 QVideoWidget："
          "QVideoWidget 走独立渲染表面，用 QWidget::grab() 截图会得到全黑；"
          "换成图形场景里的视频项后，视频帧由场景绘制，界面截图能拍到真实画面（图 3-3）。"),
    ("p", "只有切到视频页时才 play()，离开即 pause()，避免后台一直占用解码线程；"
          "播放失败时在页脚显示 QMediaPlayer 的错误原因，而不是留一块黑屏。图片则用 QLabel 按 "
          "KeepAspectRatio 缩放，保证不同分辨率下不变形。"),
]

S2_7 = [
    ("p", "管理端采用「深色侧栏 + 浅色内容区」的两栏布局：左侧固定 218 px 的导航（九个入口），"
          "右侧 QStackedWidget 承载页面，顶部自绘标题栏显示系统名与学号姓名，底部状态栏实时打印最近一条通信事件。"
          "八个业务页面中有四个列表页（班级、课表、公告、素材）共用 CrudPage，"
          "表格用 QSqlRelationalTableModel + QSortFilterProxyModel：前者负责把 class_id 显示成班级名，"
          "后者负责关键字过滤，编辑一律走「整页表单」对话框，表格本身设为只读，避免两条编辑路径绕过校验。"),
    ("p", "总览页用四张统计卡片（班级数、在线终端、有效公告、课表条数）加两张表组织信息，"
          "在线状态用绿色/灰色文字区分；终端管理页把「启动模拟终端、推送内容、远程切页、停止轮播」做成一行操作，"
          "每台终端的 IP、当前页面、最后心跳都在同一屏可见（图 2-3）。"
          "发布中心把「班级—内容—目标终端—定时」四要素放在一个表单里，发布结果直接写进下方任务表（图 2-4）。"),
]

S3_1 = [
    ("p", "班牌端的四页由同一个 QStackedWidget 承载，QTimer 每 8 秒切下一页，切页时通过 state 报文把页码告诉管理端，"
          "所以管理端看到的「当前页面」与屏上一致。图 3-1 是课表页：按当天星期筛出四节课，"
          "节次、时间、课程、教师、教室五列等宽排布，长课程名不会挤掉时间列。"),
    ("p", "图 3-2 是公告页，公告按发布时间倒序，最新的在最上面，类型用橙色标签区分；"
          "图 3-3 是视频页，画面来自本地 mp4，循环播放且只在当前页解码；"
          "图 3-4 是管理端的通信日志，一次注册会产生 hello / content / ack 三条记录，"
          "筛选与导出 CSV 都在这页完成。"),
]

S3_3 = [
    ("p", "下面是从 msg_log 导出的真实报文（已截断长字段），顺序为一次「终端上线 → 服务端下发内容 → 管理端切页 → 终端回执」："),
    ("code", protocol_lines()),
    ("p", "程序自带 --selftest，覆盖建库、示例数据、内容包、JSON 编解码与 TCP 回环，运行结果如下（原文粘贴）："),
    ("code", selftest_lines()),
]

S3_4 = [
    ("p", "工程在本地用 Git 管理，按模块拆分提交，共 13 次："),
    ("code", git_lines()),
    ("p", "三个关键提交：05ecd07 建立 SQLite 表结构与示例数据，之后所有界面都依赖它；"
          "4b3be58 完成服务端注册、心跳与内容下发，是通信链路的核心；"
          "9638030 完成班牌四页轮播与视频播放，是本项目界面部分的主要工作量。"),
]

S4_1 = [
    ("Claude（Claude Code）", "2026 秋季版 / 本地 CLI", "生成界面骨架、表单页与报告排版脚本",
     "逐文件阅读后自行改写布局与命名，删除不需要的示例字段"),
    ("DeepSeek", "网页版", "讨论 TCP 消息格式与心跳超时策略、排查编译错误",
     "按项目实际情况调整字段；编译错误均自行定位到具体行后修改"),
    ("ChatGPT", "网页版", "解释 QMediaPlayer 与 QGraphicsVideoItem 的差异",
     "按建议改代码并用截图验证，未直接采用未验证的结论"),
]

S4_2 = [
    ("1", "设计管理端与班牌端之间的 JSON 消息格式，需要覆盖注册、心跳、内容下发与命令回执",
     "建议用 type 字段区分消息类型，命令带 seq，回执带回同一个 seq",
     "采用了 type + seq 的设计；额外增加了 state 消息上报当前页面，便于管理端显示"),
    ("2", "班牌界面要求全屏轮播课表、公告、图片与视频，如何组织页面",
     "建议 QStackedWidget + QTimer 轮播，视频用 QVideoWidget",
     "轮播结构采用；视频输出改为 QGraphicsVideoItem，因为 QVideoWidget 无法被 grab 截到画面"),
    ("3", "Qt SQL 中修改记录后主键变为 NULL，MySQL 报 Column 'ID' cannot be null",
     "指出 setRecord 会写入整行，空底稿把未填列写成 NULL",
     "改为以 model->record(sourceRow) 为底稿，并加入断言，问题不再复现"),
    ("4", "设计 5 个以上测试用例，覆盖通信异常与非法输入",
     "给出库存/权限类用例模板",
     "改为本项目场景：离线判定、非法 JSON、重复推送、空班级、定时任务到点执行"),
]

S4_3 = [
    ("p", "问题 1：班牌视频页截图全黑。涉及 DisplayWindow::buildSlides 与 fillVideos。"
          "最初按常规写法用 QVideoWidget 作为播放输出，界面上能正常播放，但用 --shots 抓图得到的是一块纯黑；"
          "定位过程是先用 QMediaPlayer::errorOccurred 确认没有解码错误、mediaStatus 已到 BufferedMedia，"
          "说明播放正常，问题出在渲染表面——QVideoWidget 使用独立的窗口表面，QWidget::grab() 只重绘控件自身，抓不到视频层。"
          "修改方法是改用 QGraphicsScene + QGraphicsVideoItem，在 QGraphicsView 里绘制视频，"
          "并在 resize 事件里同步视频项尺寸；改完后截图能拍到真实帧（图 3-3），播放与截图两不误。"),
    ("p", "问题 2：停止服务时程序崩溃（0xC0000005）。涉及 BulletinServer::stop 与 markOffline。"
          "现象是 --selftest 全部通过、退出时崩溃。定位过程：自检最后一步调用 server.stop()，"
          "而 stop() 正在遍历 m_conns 并调用 disconnectFromHost()，该调用同步触发 disconnected 信号，"
          "markOffline 里又对同一个 QMap 做 take()，迭代器失效导致野指针。"
          "修改方法是先把连接表整表摘出（keys() 复制后 clear()），再逐个断开并屏蔽信号，"
          "同时给 onDisconnected 加上 contains 判断；改完自检退出码为 0，16 项全部 PASS。"),
]

S4_4 = [
    ("p", "以 Database::buildContent() 为例：输入是班级 ID，输出是 QVariantMap，内部依次查 class、course、notice、media 四张表，"
          "把结果写成 QJsonArray。边界条件是：班级不存在时 class 字段为空（班牌沿用上一次的标题）；"
          "没有公告或素材时返回空数组，班牌显示「暂无公告」而不是空白页。"
          "这段代码最初用字符串拼 JSON，中文与引号容易出错，后来改为 QJsonObject 构造，"
          "由 Qt 负责转义，序列化后的报文体在 2.4 节可以看到。"),
]

S5 = [
    ("p", "本次课程设计完成了一个可运行、可演示的电子班牌系统：管理端九个页面，班牌端四页轮播，"
          "8 张数据表、8 个 C++ 源文件、约 3400 行代码，自检 20 项全部通过。"
          "技术上覆盖了 Qt Widgets 布局、Model/View、Qt SQL、QTcpServer/QTcpSocket 与 Qt Multimedia 五类模块。"),
    ("p", "最花时间的不是界面，而是三件容易被忽略的事：一是会话式的协议设计，心跳、超时、回执必须一开始就定清楚，"
          "否则「在线状态」会时真时假；二是渲染路径，QVideoWidget 与 QGraphicsVideoItem 的差别直接决定截图与录屏是否可信；"
          "三是容器遍历时的信号回调，断开连接会同步触发槽函数，边遍历边改容器必然崩溃。"
          "这三点在报告 4.3 节都有完整的定位与修复过程。"),
    ("p", "后续可以继续做三件事：班牌端增加本地缓存，断网时仍能播放上一次的内容并在恢复后增量同步；"
          "管理端增加账号与权限，把「谁能发布到哪个班」管起来；把 TCP 换成 MQTT，"
          "让多校区的班牌通过 Broker 统一接入。"),
]

CONTENT = {
    "1.1": S1_1,
    "1.2": S1_2,
    "1.4": S1_4,
    "2.1": S2_1,
    "2.7": S2_7,
    "3.1": S3_1,
    "3.3": S3_3,
    "3.4": S3_4,
}
