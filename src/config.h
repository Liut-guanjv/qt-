#pragma once

#include <QString>

namespace cfg {
inline constexpr const char *APP_NAME = "电子班牌与班级信息发布系统";
inline constexpr const char *APP_VERSION = "1.0";
inline constexpr int DEFAULT_PORT = 8899;
inline constexpr int HEARTBEAT_SECONDS = 10;   // 终端上报间隔
inline constexpr int OFFLINE_SECONDS = 30;     // 超过该时长未上报判离线
inline constexpr int SLIDE_SECONDS = 8;        // 班牌每页停留时长

// 课程设计身份信息（界面与报告统一使用）
inline constexpr const char *STUDENT_NO = "2024414290228";
inline constexpr const char *STUDENT_NAME = "吕泽凯";
inline constexpr const char *STUDENT_CLASS = "";      // 专业班级，留空由本人填写
inline constexpr const char *TEACHER = "";            // 指导教师，留空由本人填写
}
