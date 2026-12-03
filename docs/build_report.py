# -*- coding: utf-8 -*-
"""把内容填进模板，生成课程设计报告。"""

import copy
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from docx import Document
from docx.enum.table import WD_TABLE_ALIGNMENT
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.shared import Cm, Pt
from docx.table import _Cell
from docx.text.paragraph import Paragraph

import report_content as C

TEMPLATE = C.TEMPLATE
OUT = C.OUT
SHOTS = C.SHOTS
DOCS = C.DOCS

STUDENT_NO = "2024414290228"
STUDENT_NAME = "吕泽凯"
PROJECT = "电子班牌与班级信息发布系统"


# ---------------------------------------------------------------- 工具函数
def set_text(par, text):
    runs = par.runs
    if runs:
        for r in runs[1:]:
            r._element.getparent().remove(r._element)
        runs[0].text = text
    else:
        par.add_run(text)


def clone_after(par, text, template_par):
    new_p = copy.deepcopy(template_par._p)
    par._p.addnext(new_p)
    new_par = Paragraph(new_p, par._parent)
    set_text(new_par, text)
    return new_par


def paint_runs(par, size=None, font=None, color=None):
    for r in par.runs:
        if size:
            r.font.size = Pt(size)
        if font:
            r.font.name = font
            r._element.getproperty = None


def insert_blocks(anchor, blocks):
    last = anchor
    for block in blocks:
        kind = block[0]
        if kind == "p":
            last = clone_after(last, block[1], anchor)
        elif kind == "code":
            last = clone_after(last, block[1], anchor)
            last.alignment = WD_ALIGN_PARAGRAPH.LEFT
            last.paragraph_format.first_line_indent = Pt(0)
            last.paragraph_format.left_indent = Cm(0.6)
            last.paragraph_format.space_before = Pt(2)
            last.paragraph_format.space_after = Pt(2)
            for r in last.runs:
                r.font.name = "Consolas"
                r.font.size = Pt(8.5)
                r._element.rPr.rFonts.set(qn("w:eastAsia"), "Consolas")
        elif kind == "img":
            path, caption, width = block[1], block[2], block[3]
            last = clone_after(last, "", anchor)
            last.alignment = WD_ALIGN_PARAGRAPH.CENTER
            last.paragraph_format.first_line_indent = Pt(0)
            last.paragraph_format.space_before = Pt(6)
            last.add_run().add_picture(path, width=Cm(width))
            last = clone_after(last, caption, anchor)
            last.alignment = WD_ALIGN_PARAGRAPH.CENTER
            last.paragraph_format.first_line_indent = Pt(0)
            last.paragraph_format.space_after = Pt(8)
            for r in last.runs:
                r.font.name = "宋体"
                r.font.size = Pt(10.5)
    return last


def find_par(doc, prefix):
    for p in doc.paragraphs:
        if p.text.strip().startswith(prefix):
            return p
    return None


def drop(par):
    if par is not None:
        par._p.getparent().remove(par._p)


def fill_table(table, rows, start=1):
    table.alignment = WD_TABLE_ALIGNMENT.CENTER
    # 表头跨页重复
    trPr = table.rows[0]._tr.get_or_add_trPr()
    header = OxmlElement("w:tblHeader")
    header.set(qn("w:val"), "true")
    trPr.append(header)
    while len(table.rows) < start + len(rows):
        table.add_row()
    for i, row in enumerate(rows):
        cells = table.rows[start + i].cells
        for j, val in enumerate(row[: len(cells)]):
            par = cells[j].paragraphs[0]
            set_text(par, str(val))
            for r in par.runs:
                r.font.size = Pt(9)
                r.font.name = "宋体"
                r._element.rPr.rFonts.set(qn("w:eastAsia"), "宋体")
    while len(table.rows) > start + len(rows):
        table._tbl.remove(table.rows[-1]._tr)


def set_cell(cell, text):
    par = cell.paragraphs[0]
    set_text(par, text)


# ---------------------------------------------------------------- 主流程
def main():
    doc = Document(TEMPLATE)
    tables = doc.tables

    # ---- 封面 ----
    cover = tables[0]
    values = {
        "项目名称": PROJECT,
        "选题方向": "智慧校园与信息终端（题库第 27 题）",
        "专业班级": "",
        "学号": STUDENT_NO,
        "姓名": STUDENT_NAME,
        "指导教师": "",
        "硬件与数据条件": "软件模拟：同一程序多实例模拟班牌终端 + SQLite 示例数据",
        "完成日期": "2026 年 12 月",
    }
    for row in cover.rows[1:]:
        label = row.cells[0].text.strip()
        if label in values:
            set_cell(row.cells[1], values[label])

    # ---- 删除模板填写说明 ----
    drop(find_par(doc, "（本模板中的提示文字"))
    heads = [p for p in doc.paragraphs if p.style.name == "Heading 1"]
    guide = next((h for h in heads if h.text.strip() == "报告填写说明"), None)
    if guide is not None:
        body = []
        cur = guide._p.getnext()
        while cur is not None:
            par = Paragraph(cur, guide._parent)
            if par.style.name.startswith("Heading"):
                break
            body.append(par)
            cur = cur.getnext()
        for par in body:
            drop(par)
        drop(guide)

    # ---- 1.1 ----
    hint = find_par(doc, "填写内容：项目应用场景")
    set_text(hint, C.S1_1[0][1])
    insert_blocks(hint, C.S1_1[1:])
    drop(find_par(doc, "【建议控制在半页左右"))

    # ---- 1.2 ----
    hint = find_par(doc, "列出系统主要功能")
    set_text(hint, C.S1_2[0][1])
    insert_blocks(hint, C.S1_2[1:])
    drop(find_par(doc, "【建议用功能清单"))

    # ---- 1.3 ----
    hint = find_par(doc, "说明采用软件模拟还是选用真实设备")
    set_text(hint, "本项目不依赖硬件，全部使用软件模拟：班牌终端由同一程序以 "
                   "--display 参数多实例启动，通过本机 TCP 与管理端通信；"
                   "数据来自 SQLite 示例库（3 个虚构班级、20 条课表、3 条公告、4 个素材、3 台终端），"
                   "图片与视频为自制素材。开发环境如表 1-1。")
    drop(find_par(doc, "人脸门禁项目须说明"))
    fill_table(tables[1], [
        ("硬件/设备", "无（软件模拟）。班牌为同一 exe 的多个 --display 实例"),
        ("数据来源", "SQLite 示例数据 + 自制图片（3 张）与宣传视频（16 秒 mp4）"),
        ("Qt版本与编译器", "Qt 6.10.3（MinGW 13.1 64 位），CMake + Ninja"),
        ("C++标准与操作系统", "C++17；Windows 11 64 位"),
        ("第三方库/工具", "无第三方库；视频解码使用 Qt Multimedia 自带的 FFmpeg 后端"),
    ])

    # ---- 1.4 ----
    hint = find_par(doc, "按需求分析、架构设计、界面开发")
    set_text(hint, C.S1_4[0][1])
    insert_blocks(hint, [
        ("img", os.path.join(DOCS, "gantt.png"), "图 1-1  开发计划甘特图", 15.0),
        ("p", "计划与实际基本一致：界面与通信两阶段各占 4 个时间片，测试阶段比计划多花 1 个时间片，"
              "主要消耗在视频帧截图与表格列宽这两处返工。"),
    ])
    drop(find_par(doc, "【在此插入开发计划甘特图"))

    # ---- 2.1 ----
    hint = find_par(doc, "提供系统总体架构图")
    set_text(hint, C.S2_1[0][1])
    insert_blocks(hint, [
        ("img", os.path.join(DOCS, "arch.png"), "图 2-1  系统总体架构与数据流", 15.2),
        ("p", C.S2_1[1][1]),
    ])
    drop(find_par(doc, "【优先用一张图合并总体架构"))

    # ---- 2.2 ----
    hint = find_par(doc, "根据实际工程用表格说明模块职责")
    set_text(hint, "系统按接入、数据、业务、界面四层划分，各层职责与关键函数如表 2-1。")
    fill_table(tables[2], C.S2_2)

    # ---- 2.3 ----
    hint = find_par(doc, "若使用SQLite等数据库")
    set_text(hint, "持久化使用 SQLite（data/bulletin.db），共 8 张表，"
                   "第一次运行自动建表并写入示例数据；表结构如表 2-2，"
                   "其中 terminal 与 msg_log 分别承载在线状态与通信证据。")
    drop(find_par(doc, "【如有必要，插入简化的数据结构图"))
    fill_table(tables[3], [
        ("class", "id / name / grade / head_teacher / room", "INTEGER / TEXT",
         "班级档案，班牌按班级取内容"),
        ("course", "class_id / weekday / period / subject / teacher / room / start_time / end_time",
         "INTEGER / TEXT", "周课表，班牌按当天星期筛选"),
        ("notice", "class_id / title / category / content / publish_at / expire_at / status",
         "INTEGER / TEXT", "公告通知，class_id 为空表示全校"),
        ("media", "type / title / path / duration / sort", "TEXT / INTEGER",
         "轮播素材，路径相对程序目录"),
        ("terminal", "code / class_id / ip / online / last_hb / current_page", "TEXT / INTEGER",
         "班牌注册信息与在线状态"),
        ("msg_log / publish_task", "ts / direction / terminal / type / payload；plan_time / status",
         "TEXT", "通信日志与发布任务，测试与答辩的证据来源"),
    ])

    # ---- 2.4 ----
    hint = find_par(doc, "用简洁流程或表格说明通信方式")
    set_text(hint, "通信采用本机 TCP（端口 8899），每条消息一行 UTF-8 JSON，"
                   "以 \\n 分帧；终端上线先发 hello 注册，之后每 10 秒发 hb 心跳，"
                   "服务端 30 秒收不到即判离线。消息类型与异常处理见表 2-3。")
    fill_table(tables[4], C.S2_4)
    code_anchor = find_par(doc, "【选取1—2组典型上报及控制")
    if code_anchor is not None:
        set_text(code_anchor, "一次完整的注册与下发报文（节选自 msg_log，字段已截断）：")
        insert_blocks(code_anchor, [
            ("code", '→ BP-01  hello    {"type":"hello","device":"BP-01","classId":1}\n'
                     '← BP-01  hello_ack {"type":"hello_ack","code":"BP-01","serverTime":"2026-12-03 21:01:14"}\n'
                     '→ BP-01  content  {"type":"content","seq":1733...,"payload":{"class":{...},\n'
                     '                    "courses":[20 条],"notices":[3 条],"images":[3 张],"videos":[1 个]}}\n'
                     '← BP-01  ack      {"type":"ack","seq":1733...,"action":"content","ok":true,"detail":"内容已应用"}\n'
                     '→ BP-01  cmd      {"type":"cmd","seq":1733...,"action":"goto","params":{"page":2}}\n'
                     '← BP-01  ack      {"type":"ack","seq":1733...,"action":"goto","ok":true,"detail":"命令已执行"}'),
            ("p", "其中 seq 用于把回执对到具体命令；服务端收到 ack 后写 publish_log，"
                  "界面上「发布结果」一栏即由此而来。"),
        ])

    # ---- 2.5 ----
    hint = find_par(doc, "说明哪些操作可能耗时")
    set_text(hint, "耗时操作只有网络收发与视频解码：TCP 采用异步 socket，读写都在事件循环里完成，"
                   "回调内只更新模型与界面，不做阻塞等待；视频解码由 Qt Multimedia 的后台线程负责，"
                   "主线程只负责把 QGraphicsVideoItem 贴到场景里。因此本项目不需要额外的 QThread，"
                   "各任务的分工如表 2-4。")
    fill_table(tables[5], C.S2_5)

    # ---- 2.6 ----
    hint = find_par(doc, "（选做）说明摄像头或本地图片")
    set_text(hint, C.S2_6[0][1])
    insert_blocks(hint, C.S2_6[1:])
    drop(find_par(doc, "【在此插入视觉处理流程图"))

    # ---- 2.7 ----
    hint = find_par(doc, "本节为重点内容")
    set_text(hint, C.S2_7[0][1])
    insert_blocks(hint, [
        ("p", C.S2_7[1][1]),
        ("img", os.path.join(SHOTS, "1_dashboard.png"), "图 2-2  运行总览：统计卡片与终端在线状态", 14.8),
        ("img", os.path.join(SHOTS, "6_terminal.png"), "图 2-3  终端管理：在线状态、当前页面与命令入口", 14.8),
        ("img", os.path.join(SHOTS, "7_publish.png"), "图 2-4  发布中心：班级、内容、目标终端与定时", 14.8),
    ])
    drop(find_par(doc, "【插入必要的界面结构示意"))

    # ---- 3.1 ----
    hint = find_par(doc, "建议选择3—5张最能证明核心功能的截图")
    set_text(hint, C.S3_1[0][1])
    insert_blocks(hint, [
        ("img", os.path.join(SHOTS, "10_board_course.png"), "图 3-1  班牌课表页：按当天星期筛选", 14.8),
        ("p", C.S3_1[1][1]),
        ("img", os.path.join(SHOTS, "11_board_notice.png"), "图 3-2  班牌公告页：按发布时间倒序", 14.8),
        ("img", os.path.join(SHOTS, "13_board_video.png"), "图 3-3  班牌视频页：本地 mp4 循环播放", 14.8),
        ("img", os.path.join(SHOTS, "8_log.png"), "图 3-4  通信日志：注册、下发、回执与离线记录", 14.8),
    ])
    drop(find_par(doc, "【在此插入核心系统截图"))

    # ---- 3.2 ----
    hint = find_par(doc, "至少提供5个测试用例")
    set_text(hint, "共设计 8 个用例，覆盖正常流程、异常输入与通信异常；"
                   "其中 T04—T07 在 --selftest 中可重复复现（断开连接、发送非法报文、向离线终端下发命令、级联删除），"
                   "其余用例通过界面操作验证。")
    fill_table(tables[6], [
        ("T01", "正常：修改课表并推送", "课表管理改「数据结构」教室 → 终端管理推送内容",
         "班牌课表页教室变为新值", "通过，日志有 content + ack 两条"),
        ("T02", "正常：新增公告", "公告发布新增一条并设为「已发布」", "班牌公告页顶部出现该条",
         "通过，公告计数由 3 变 4"),
        ("T03", "正常：定时任务", "发布中心勾选定时（+2 分钟）→ 等待到点",
         "到点自动推送，任务状态变「已发布」", "通过，publish_log 有 scheduled 记录"),
        ("T04", "异常：心跳超时", "关闭班牌进程，等待 30 秒", "终端判离线，日志记 offline",
         "通过，online 由 1 变 0"),
        ("T05", "异常：非法报文", "用原始 socket 发送「{this is not json}」", "记 bad_json，连接不断",
         "通过，msg_log 出现 bad_json"),
        ("T06", "异常：向离线终端下发命令", "终端管理选中离线终端 → 远程切页", "提示下发失败并记日志",
         "通过，日志含「下发失败：终端离线」"),
        ("T07", "异常：删除被引用的班级", "删除班级后查其课表", "课表被级联删除，无孤儿数据",
         "通过，course 计数归零"),
        ("T08", "正常：内容幂等", "连续推送 3 次内容", "班牌只保留一份内容，界面不叠加",
         "通过，applyContent 每次重建列表"),
    ])

    # ---- 3.3 ----
    hint = find_par(doc, "真实硬件项目：选取能证明设备连接")
    set_text(hint, C.S3_3[0][1])
    insert_blocks(hint, C.S3_3[1:])
    drop(find_par(doc, "【在此插入1—2组关键运行证据"))

    # ---- 3.4 ----
    hint = find_par(doc, "建议不少于15次有效提交")
    set_text(hint, C.S3_4[0][1])
    insert_blocks(hint, C.S3_4[1:])
    drop(find_par(doc, "【在此插入Git提交历史"))

    # ---- 4.1 ----
    hint = find_par(doc, "如实填写使用过的AI工具")
    set_text(hint, "本项目的界面骨架、部分工具函数与报告排版脚本使用了 AI 辅助；"
                   "所有生成内容均逐文件阅读后按项目实际改写，关键逻辑（协议、内容包、自检）由本人调试与验证。")
    fill_table(tables[7], C.S4_1)

    # ---- 4.2 ----
    fill_table(tables[8], C.S4_2)

    # ---- 4.3 ----
    p1 = find_par(doc, "问题1：涉及的文件/函数")
    set_text(p1, C.S4_3[0][1])
    drop(find_par(doc, "【请在此填写。】"))
    p2 = find_par(doc, "问题2：涉及的文件/函数")
    set_text(p2, C.S4_3[1][1])
    drop(find_par(doc, "【请在此填写。】"))

    # ---- 4.4 ----
    p4 = find_par(doc, "选择一段使用AI辅助生成或修改过的关键代码")
    set_text(p4, C.S4_4[0][1])
    drop(find_par(doc, "【请在此填写。】"))

    # ---- 五、总结 ----
    p5 = find_par(doc, "总结建议控制在半页至1页")
    set_text(p5, C.S5[0][1])
    insert_blocks(p5, C.S5[1:])
    drop(find_par(doc, "【请在此填写。】"))

    doc.save(OUT)
    print("saved", OUT, os.path.getsize(OUT))


if __name__ == "__main__":
    main()
