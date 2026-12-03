# 电子班牌与班级信息发布系统

Qt 6 Widgets 课程设计（2026 秋季 · 题目 27）。管理端维护班级、课表、公告与素材，通过 TCP 把内容推送到班牌终端；
班牌端全屏轮播课表 / 公告 / 图片 / 视频，并上报心跳与当前页面。

- 学号：2024414290228　姓名：吕泽凯
- 题目方向：智慧校园与信息终端

## 技术栈

| 类别 | 使用的模块 | 用途 |
| --- | --- | --- |
| 界面与数据展示 | Qt Widgets、QSqlRelationalTableModel + QSortFilterProxyModel | 列表页、表单、终端看板 |
| 数据持久化 | Qt SQL（SQLite） | 班级 / 课表 / 公告 / 素材 / 终端 / 日志 |
| 网络通信 | QTcpServer、QTcpSocket | 内容下发、命令与 ACK、心跳 |
| 多媒体 | Qt Multimedia（QMediaPlayer + QGraphicsVideoItem） | 班牌视频轮播 |
| 定时与异步 | QTimer、事件循环 | 轮播、心跳、定时发布、离线判定 |

## 目录结构

```
src/
  CMakeLists.txt
  src/main.cpp              启动参数：管理端 / --display / --selftest / --shots
  src/config.h              端口、心跳、学号姓名等常量
  src/db/                   建库、示例数据、内容包组装
  src/net/BulletinServer.*  TCP 服务：注册、心跳、内容下发、命令回执、日志落库
  src/net/TerminalClient.*  班牌端客户端：注册、心跳、断线重连
  src/ui/CrudPage.*         通用列表页（表格 + 搜索 + 整页表单）
  src/ui/AdminWindow.*      管理端主窗口（侧栏 + 页面堆栈）
  src/ui/AdminPages.*       总览 / 终端 / 日志 / 发布中心
  src/ui/DisplayWindow.*    全屏班牌（四页轮播）
  assets/style.qss          主题样式
  assets/media/*.jpg|mp4    示例图片与宣传视频
```

## 构建

要求 Qt 6.5+（本工程在 Qt 6.10.3 + MinGW 13.1 + CMake 3.21 下验证），C++17。

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_PREFIX_PATH=<Qt安装目录>/6.10.3/mingw_64
cmake --build build
```

CMake 会在构建结束后自动拷贝 `assets/` 并调用 `windeployqt`，因此 `build/BulletinBoard.exe` 可直接双击运行。
也可用 Qt Creator 打开 `CMakeLists.txt` 直接构建。

## 运行

1. 双击 `BulletinBoard.exe`：启动管理端，同时监听 `0.0.0.0:8899`（可用 `--port 9000` 修改）。
2. 在「终端管理」选中一台终端 → 「启动模拟终端」，会在本机再开一个全屏班牌窗口（等价于命令行：
   `BulletinBoard.exe --display --terminal=BP-01 --server=127.0.0.1:8899`）。
3. 管理端修改课表 / 公告 → 「发布中心」点「发布」，或在「终端管理」点「推送内容」，班牌立刻刷新。
4. 班牌端每 10 秒上报心跳，管理端超过 30 秒收不到即判离线，并在日志里记录 `offline`。

数据库文件在 `data/bulletin.db`，首次运行自动建表并写入 3 个班级、20 条课表、3 条公告、4 个素材、3 台终端的示例数据。

## 通信协议

行分隔 JSON（每条消息一行，UTF-8），终端 → 服务端：

```json
{"type":"hello","device":"BP-01","classId":1}
{"type":"hb","device":"BP-01","ts":1733212345678}
{"type":"ack","seq":1733212345678,"action":"goto","ok":true,"detail":"命令已执行"}
{"type":"state","device":"BP-01","page":"班级公告"}
```

服务端 → 终端：

```json
{"type":"hello_ack","code":"BP-01","serverTime":"2026-12-03 21:01:14"}
{"type":"hb_ack","ts":1733212345690}
{"type":"content","seq":1733212346000,"payload":{"class":{...},"courses":[...],"notices":[...],"images":[...],"videos":[...]}}
{"type":"cmd","seq":1733212347000,"action":"goto","params":{"page":2}}
```

`action` 支持 `goto`（切页）、`refresh`（重渲染）、`stopRotate` / `startRotate`。
心跳超时、非法 JSON、未知类型都会写进 `msg_log`，不中断连接。

## 自检与截图

```bash
./BulletinBoard.exe --selftest     # 20 项检查，结果同时写入 selftest.log
./BulletinBoard.exe --shots shots  # 13 张界面截图（管理端 9 页 + 班牌 4 页）
```

`--selftest` 覆盖建库、示例数据、内容包、JSON 编解码、TCP 注册/下发/命令回执/心跳保持在线、级联删除、非法报文、离线判定与离线命令记录。

## 数据表

| 表 | 用途 |
| --- | --- |
| class | 班级档案 |
| course | 周课表（班级、星期、节次、课程、教师、地点、起止时间） |
| notice | 公告/通知/活动（可指定班级，空为全校） |
| media | 轮播素材（图片/视频、路径、停留秒数） |
| terminal | 班牌终端（编号、班级、IP、在线、最后心跳、当前页） |
| publish_task | 发布任务（立即/定时、目标终端、状态） |
| publish_log | 发布结果 |
| msg_log | 通信报文日志 |

## 已知限制

- 班牌终端与管理员在同一台机器演示，真实部署时把 `--server` 指向管理端 IP 即可。
- 班牌端未做本地离线缓存：断网时继续显示上一次内容，但重连后依赖服务端重新下发。
- 视频依赖 Qt Multimedia 的 FFmpeg 后端，若在缺少解码器的机器上播放失败，界面会提示原因。
