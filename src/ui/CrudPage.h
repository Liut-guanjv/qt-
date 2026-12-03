#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QLineEdit;
class QSortFilterProxyModel;
class QSqlRelationalTableModel;
class QSqlTableModel;
class QTableView;
class QToolBar;
class QLabel;

// 一个字段的表单描述：新增/修改对话框据此自动生成
struct FieldDef {
    enum Kind { Text, Int, DateTime, Combo, MultiLine, Path };

    QString column;
    QString label;
    Kind kind = Text;
    QStringList options;      // Combo 的固定选项
    QString sourceTable;      // Combo 的选项来源表（取 id, name）
    bool required = false;
    QString placeholder;
    int minValue = 0;
    int maxValue = 9999;
    QString pathFilter;       // Path 类型的文件过滤
};

struct RelationDef {
    int column = -1;
    QString table;
    QString idColumn = "id";
    QString nameColumn = "name";
};

// 通用列表页：表格 + 搜索 + 新增/修改/删除/刷新，编辑统一走整页对话框
class CrudPage : public QWidget
{
    Q_OBJECT
public:
    CrudPage(const QString &table, const QString &title, const QString &subtitle,
             const QVector<FieldDef> &fields, const QStringList &headers,
             const QString &orderBy, const RelationDef &relation = {},
             QWidget *parent = nullptr);

    void refresh();
    QSqlTableModel *model() const { return reinterpret_cast<QSqlTableModel *>(m_model); }
    QTableView *view() const { return m_view; }
    QToolBar *toolbar() const { return m_toolbar; }
    QString tableName() const { return m_table; }
    int currentSourceRow() const;

    void addRow();
    void editRow();
    void removeRow();

signals:
    void dataChanged();
    void statusMessage(const QString &text);

private:
    void buildUi(const QString &title, const QString &subtitle, const QStringList &headers);
    bool openEditor(bool isNew, int sourceRow);

    QString m_table;
    QVector<FieldDef> m_fields;
    QSqlRelationalTableModel *m_model = nullptr;
    QSortFilterProxyModel *m_proxy = nullptr;
    QTableView *m_view = nullptr;
    QToolBar *m_toolbar = nullptr;
    QLineEdit *m_search = nullptr;
};
