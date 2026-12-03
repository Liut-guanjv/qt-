#pragma once

#include <QSqlDatabase>
#include <QString>
#include <QVariantMap>

class Database
{
public:
    static Database &instance();

    bool open(const QString &filePath);
    void close();
    QSqlDatabase db() const { return m_db; }
    QString lastError() const { return m_error; }
    QString filePath() const { return m_path; }

    // 首次创建时写入演示数据（仅在表为空时执行）
    bool seedIfEmpty();

    // 供班牌使用的“内容包”：一个班级的课表、公告、图片、视频
    QVariantMap buildContent(int classId);

private:
    Database() = default;
    bool exec(const QString &sql);

    QSqlDatabase m_db;
    QString m_path;
    QString m_error;
};
