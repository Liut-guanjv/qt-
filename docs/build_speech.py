# -*- coding: utf-8 -*-
"""生成 3–5 分钟演示视频的讲解稿（含分镜与时间轴）。"""

import os

from docx import Document
from docx.enum.table import WD_TABLE_ALIGNMENT
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.oxml.ns import qn
from docx.shared import Cm, Pt, RGBColor

OUT = r"D:\系统默认\电子班牌_课程设计\2024414290228-吕泽凯-电子班牌与班级信息发布系统-演讲稿.docx"

SEGMENTS = [
    ("0:00–0:20", "开场", "画面：管理端主界面全屏",
     "老师好，我是计算机科学与技术学院的吕泽凯，学号 2024414290228。我的课程设计是题库第 27 题，"
     "电子班牌与班级信息发布系统。整个系统由管理端和班牌终端两部分组成，中间用 TCP 通信，"
     "数据存在 SQLite 里。下面我按「界面—通信—展示—验证」的顺序演示。"),
    ("0:20–0:55", "管理端界面", "画面：左侧导航逐项点开，最后停在总览",
     "左边是九个功能入口：总览、班级、课表、公告、素材、终端、发布中心、通信日志和关于。"
     "总览页四张卡片分别是在线终端、班级数、有效公告和课表条数，右边两张表是终端在线状态和最近的发布记录。"
     "现在在线终端是 1 台，因为我已经开了一个模拟班牌；另外两台没启动，显示灰色离线。"),
    ("0:55–1:40", "内容维护", "画面：课表管理 → 修改一条教室；公告发布 → 新增一条",
     "先看课表管理。列表用 QSqlRelationalTableModel，把 class_id 直接显示成班级名，"
     "上面的搜索框是 QSortFilterProxyModel 做的过滤。新增和修改都走同一个整页表单，"
     "表格本身是只读的，避免两条编辑路径绕过校验。这里我把「程序设计实训」的教室从机房 A-1 改成机房 A-2，"
     "点保存，数据立刻写进 SQLite。公告发布是一样的表单，可以指定某个班或者全校，"
     "还能设发布时间和失效时间。"),
    ("1:40–2:20", "通信链路", "画面：终端管理 → 启动模拟终端 → 推送内容 → 远程切页；再切到通信日志",
     "接下来是通信。管理端启动时会监听 8899 端口，班牌端用同一个程序加 --display 参数启动，"
     "连上来先发 hello 注册，服务端回 hello_ack，然后马上把该班级的内容包推下去，"
     "班牌回一个 ack。之后终端每 10 秒发一次心跳，服务端 30 秒收不到就判离线。"
     "我现在点「发送命令—远程切页」，班牌会跳到公告页，同时回执写进日志。"
     "切到通信日志页，可以看到 hello、content、ack 三条一组，方向、终端、报文内容都在，"
     "还能按类型过滤、导出 CSV。"),
    ("2:20–3:05", "班牌展示", "画面：切到班牌窗口，等待自动轮播一圈",
     "这是班牌端，全屏显示，四页自动轮播，每页 8 秒。第一页今日课表，按当天星期自动筛选，"
     "节次、时间、课程、教师、教室五列；第二页公告，按发布时间倒序，类型用颜色区分；"
     "第三页图片轮播；第四页是宣传视频。视频用 QMediaPlayer 加 QGraphicsVideoItem 输出，"
     "只有切到这一页才解码，离开就暂停。右下角显示当前页码，同时这个页码会作为 state 报文发给管理端，"
     "所以管理端看到的「当前页面」和屏上是一致的。"),
    ("3:05–3:35", "异常与测试", "画面：关掉班牌窗口 → 管理端变离线；命令行运行 --selftest",
     "异常处理也做了验证：把班牌窗口关掉，30 秒内管理端会把它标成离线并记一条 offline；"
     "如果向离线终端下发命令，日志里会写「下发失败：终端离线」，不会静默失败；"
     "收到非法 JSON 只记一条 bad_json，连接不会断。程序自带 --selftest，20 项检查全部通过，"
     "包括建库、内容包、TCP 注册、心跳、级联删除和上面这几种异常。"),
    ("3:35–3:50", "AI 使用与收尾", "画面：回到总览页",
     "开发过程中用 AI 辅助生成界面骨架和报告排版脚本，关键逻辑我都逐行读过并自己调通，"
     "其中视频截图全黑和服务端退出崩溃两个问题，是我自己定位并修复的，报告 4.3 节有完整过程。"
     "我的演示到此结束，谢谢老师。"),
]

TIPS = [
    "录屏前先运行一次程序，确认 data/bulletin.db 已生成，终端 BP-01 在线；",
    "演示顺序建议：管理端总览 → 课表/公告 → 终端管理（启动模拟终端、推送、切页）→ 通信日志 → 班牌全屏 → 关闭班牌看离线 → --selftest；",
    "讲解时语速放慢，每段切换前先停 1 秒再开口，避免与画面抢拍；",
    "视频分辨率建议 1920×1080，管理端窗口 1280×800，班牌窗口全屏；",
    "若现场没有第二个屏幕，可把班牌窗口放在管理端右侧，用 Alt+Tab 切换展示。",
]


def style_run(run, size=12, bold=False, east="宋体", color=None):
    run.font.name = "Times New Roman"
    run.font.size = Pt(size)
    run.bold = bold
    run._element.rPr.rFonts.set(qn("w:eastAsia"), east)
    if color:
        run.font.color.rgb = color


def para(doc, text, size=12, bold=False, east="宋体", align=None, space_after=6, indent=True):
    p = doc.add_paragraph()
    if align is not None:
        p.alignment = align
    p.paragraph_format.space_after = Pt(space_after)
    p.paragraph_format.line_spacing = 1.5
    if indent:
        p.paragraph_format.first_line_indent = Pt(size * 2)
    style_run(p.add_run(text), size, bold, east)
    return p


def main():
    doc = Document()
    sec = doc.sections[0]
    sec.top_margin = Cm(2.5)
    sec.bottom_margin = Cm(2.5)
    sec.left_margin = Cm(2.8)
    sec.right_margin = Cm(2.6)

    p = doc.add_paragraph()
    p.alignment = WD_ALIGN_PARAGRAPH.CENTER
    style_run(p.add_run("电子班牌与班级信息发布系统"), 20, True, "黑体")
    p = doc.add_paragraph()
    p.alignment = WD_ALIGN_PARAGRAPH.CENTER
    style_run(p.add_run("课程设计演示视频讲解稿（3 分 50 秒）"), 14, False, "黑体")
    p = doc.add_paragraph()
    p.alignment = WD_ALIGN_PARAGRAPH.CENTER
    style_run(p.add_run("吕泽凯　2024414290228　计算机科学与技术学院"), 10.5)
    doc.add_paragraph()

    para(doc, "说明：本稿按录制顺序编排，左列是时间轴，右列是画面提示；正文为口播文字，"
              "按每分钟约 250 字控制，全文约 950 字，正常语速约 3 分 50 秒。", 10.5, indent=False)

    table = doc.add_table(rows=1, cols=4)
    table.style = "Table Grid"
    table.alignment = WD_TABLE_ALIGNMENT.CENTER
    heads = ["时间", "环节", "画面提示", "口播内容"]
    widths = [Cm(2.2), Cm(2.4), Cm(3.6), Cm(7.6)]
    for i, h in enumerate(heads):
        cell = table.rows[0].cells[i]
        cell.width = widths[i]
        par = cell.paragraphs[0]
        par.alignment = WD_ALIGN_PARAGRAPH.CENTER
        style_run(par.add_run(h), 10, True, "黑体")

    for t, name, shot, text in SEGMENTS:
        row = table.add_row().cells
        for i, val in enumerate((t, name, shot, text)):
            row[i].width = widths[i]
            par = row[i].paragraphs[0]
            par.paragraph_format.line_spacing = 1.25
            if i < 3:
                par.alignment = WD_ALIGN_PARAGRAPH.CENTER if i < 2 else WD_ALIGN_PARAGRAPH.LEFT
            style_run(par.add_run(val), 9.5)

    doc.add_paragraph()
    para(doc, "录制前检查清单", 12, True, "黑体", indent=False, space_after=4)
    for tip in TIPS:
        p = doc.add_paragraph(style="List Bullet")
        p.paragraph_format.line_spacing = 1.4
        style_run(p.add_run(tip), 10.5)

    doc.save(OUT)
    print("saved", OUT, os.path.getsize(OUT))


if __name__ == "__main__":
    main()
