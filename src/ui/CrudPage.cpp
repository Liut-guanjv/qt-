#include "ui/CrudPage.h"

#include "db/Database.h"

#include <QComboBox>
#include <QDateTimeEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSortFilterProxyModel>
#include <QSpinBox>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QSqlRelationalDelegate>
#include <QSqlRelationalTableModel>
#include <QTableView>
#include <QToolBar>
#include <QVBoxLayout>

namespace {

QLabel *titleLabel(const QString &text)
{
    auto *label = new QLabel(text);
    label->setObjectName("pageTitle");
    return label;
}

} // namespace

CrudPage::CrudPage(const QString &table, const QString &title, const QString &subtitle,
                   const QVector<FieldDef> &fields, const QStringList &headers,
                   const QString &orderBy, const RelationDef &relation, QWidget *parent)
    : QWidget(parent), m_table(table), m_fields(fields)
{
    m_model = new QSqlRelationalTableModel(this, Database::instance().db());
    m_model->setTable(table);
    m_model->setEditStrategy(QSqlTableModel::OnManualSubmit);
    if (relation.column >= 0)
        m_model->setRelation(relation.column,
                             QSqlRelation(relation.table, relation.idColumn, relation.nameColumn));
    m_model->setSort(0, Qt::AscendingOrder);
    m_model->select();
    if (!orderBy.isEmpty())
        m_model->setSort(m_model->record().indexOf(orderBy), Qt::AscendingOrder);
    for (int i = 0; i < headers.size() && i < m_model->columnCount(); ++i)
        m_model->setHeaderData(i, Qt::Horizontal, headers[i]);

    buildUi(title, subtitle, headers);

    const int sortCol = qMax(0, m_model->record().indexOf(orderBy));
    m_view->sortByColumn(sortCol, Qt::AscendingOrder);
}

void CrudPage::buildUi(const QString &title, const QString &subtitle,
                       const QStringList &headers)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 18);
    root->setSpacing(12);

    auto *head = new QHBoxLayout;
    auto *titles = new QVBoxLayout;
    titles->setSpacing(2);
    titles->addWidget(titleLabel(title));
    auto *sub = new QLabel(subtitle);
    sub->setObjectName("pageSubtitle");
    titles->addWidget(sub);
    head->addLayout(titles);
    head->addStretch();

    m_search = new QLineEdit;
    m_search->setPlaceholderText("输入关键字筛选");
    m_search->setObjectName("searchBox");
    m_search->setFixedWidth(220);
    head->addWidget(m_search);

    auto *btnAdd = new QPushButton("＋ 新增");
    btnAdd->setObjectName("primaryButton");
    auto *btnEdit = new QPushButton("修改");
    auto *btnDel = new QPushButton("删除");
    btnDel->setObjectName("dangerButton");
    auto *btnRefresh = new QPushButton("刷新");
    head->addWidget(btnAdd);
    head->addWidget(btnEdit);
    head->addWidget(btnDel);
    head->addWidget(btnRefresh);
    root->addLayout(head);

    m_toolbar = new QToolBar;
    m_toolbar->setObjectName("pageToolbar");
    m_toolbar->setMovable(false);
    m_toolbar->hide();          // 由具体页面决定是否显示额外按钮
    root->addWidget(m_toolbar);

    m_proxy = new QSortFilterProxyModel(this);
    m_proxy->setSourceModel(m_model);
    m_proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
    m_proxy->setFilterKeyColumn(-1);

    m_view = new QTableView;
    m_view->setModel(m_proxy);
    m_view->setSortingEnabled(true);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 只能通过表单修改
    m_view->setAlternatingRowColors(true);
    m_view->verticalHeader()->setDefaultSectionSize(34);
    m_view->verticalHeader()->setVisible(false);
    m_view->horizontalHeader()->setStretchLastSection(true);
    m_view->horizontalHeader()->setDefaultSectionSize(126);
    m_view->horizontalHeader()->setHighlightSections(false);
    m_view->setItemDelegate(new QSqlRelationalDelegate(m_view));
    m_view->setColumnHidden(0, false);
    m_view->setColumnWidth(0, 60);
    m_view->setShowGrid(false);
    root->addWidget(m_view, 1);

    connect(m_search, &QLineEdit::textChanged, m_proxy, &QSortFilterProxyModel::setFilterFixedString);
    connect(btnAdd, &QPushButton::clicked, this, &CrudPage::addRow);
    connect(btnEdit, &QPushButton::clicked, this, &CrudPage::editRow);
    connect(btnDel, &QPushButton::clicked, this, &CrudPage::removeRow);
    connect(btnRefresh, &QPushButton::clicked, this, &CrudPage::refresh);
    connect(m_view, &QTableView::doubleClicked, this, &CrudPage::editRow);

    Q_UNUSED(headers)
}

void CrudPage::refresh()
{
    m_model->select();
    // 让视图的排序指示与模型一致，避免新增后顺序看起来是倒的
    if (m_view)
        m_view->sortByColumn(m_view->horizontalHeader()->sortIndicatorSection(),
                             Qt::AscendingOrder);
}

int CrudPage::currentSourceRow() const
{
    const QModelIndex idx = m_view->currentIndex();
    if (!idx.isValid())
        return -1;
    return m_proxy->mapToSource(idx).row();
}

void CrudPage::addRow()
{
    openEditor(true, -1);
}

void CrudPage::editRow()
{
    const int row = currentSourceRow();
    if (row < 0) {
        QMessageBox::information(this, "提示", "请先在列表中选择一行。");
        return;
    }
    openEditor(false, row);
}

void CrudPage::removeRow()
{
    const int row = currentSourceRow();
    if (row < 0) {
        QMessageBox::information(this, "提示", "请先在列表中选择一行。");
        return;
    }
    const QString name = m_model->record(row).value(1).toString();
    if (QMessageBox::question(this, "删除确认",
                              QStringLiteral("确定删除「%1」吗？该操作不可撤销。").arg(name))
        != QMessageBox::Yes)
        return;

    m_model->removeRow(row);
    if (!m_model->submitAll()) {
        const QString err = m_model->lastError().text();
        m_model->revertAll();
        QMessageBox::warning(this, "删除失败", err);
        return;
    }
    emit dataChanged();
    emit statusMessage(QStringLiteral("已删除「%1」").arg(name));
}

bool CrudPage::openEditor(bool isNew, int sourceRow)
{
    // 关键：修改时必须以“当前这一行”为底稿，否则未回写的列会被清成 NULL
    QSqlRecord base = isNew ? m_model->record() : m_model->record(sourceRow);

    QDialog dlg(this);
    dlg.setWindowTitle(isNew ? "新增记录" : "修改记录");
    dlg.setMinimumWidth(460);
    auto *form = new QFormLayout(&dlg);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setContentsMargins(24, 20, 24, 12);

    QVector<QWidget *> editors;
    QVector<QComboBox *> combos;

    for (const FieldDef &f : m_fields) {
        const int col = base.indexOf(f.column);
        const QVariant value = col >= 0 ? base.value(col) : QVariant();

        QWidget *w = nullptr;
        switch (f.kind) {
        case FieldDef::Int: {
            auto *spin = new QSpinBox;
            spin->setRange(f.minValue, f.maxValue);
            spin->setValue(value.toInt());
            w = spin;
            break;
        }
        case FieldDef::DateTime: {
            auto *edit = new QDateTimeEdit;
            edit->setCalendarPopup(true);
            edit->setDisplayFormat("yyyy-MM-dd HH:mm");
            QDateTime dt = QDateTime::fromString(value.toString(), "yyyy-MM-dd HH:mm");
            if (!dt.isValid())
                dt = QDateTime::currentDateTime();
            edit->setDateTime(dt);
            w = edit;
            break;
        }
        case FieldDef::Combo: {
            auto *combo = new QComboBox;
            if (!f.sourceTable.isEmpty()) {
                combo->addItem("—", QVariant());
                QSqlQuery q(Database::instance().db());
                q.exec(QStringLiteral("SELECT id,name FROM %1 ORDER BY id").arg(f.sourceTable));
                while (q.next())
                    combo->addItem(q.value(1).toString(), q.value(0));
                const int idx = combo->findData(value);
                combo->setCurrentIndex(idx < 0 ? 0 : idx);
            } else {
                combo->addItems(f.options);
                const int idx = combo->findText(value.toString());
                combo->setCurrentIndex(idx < 0 ? 0 : idx);
            }
            combos << combo;
            w = combo;
            break;
        }
        case FieldDef::MultiLine: {
            auto *edit = new QPlainTextEdit;
            edit->setPlainText(value.toString());
            edit->setFixedHeight(110);
            w = edit;
            break;
        }
        case FieldDef::Path: {
            auto *row = new QWidget;
            auto *lay = new QHBoxLayout(row);
            lay->setContentsMargins(0, 0, 0, 0);
            auto *edit = new QLineEdit(value.toString());
            edit->setPlaceholderText(f.placeholder);
            auto *browse = new QPushButton("浏览…");
            lay->addWidget(edit, 1);
            lay->addWidget(browse);
            connect(browse, &QPushButton::clicked, row, [edit, f, row] {
                const QString file = QFileDialog::getOpenFileName(
                    row, "选择素材文件", QString(), f.pathFilter);
                if (!file.isEmpty())
                    edit->setText(file);
            });
            row->setProperty("edit", QVariant::fromValue<QObject *>(edit));
            w = row;
            break;
        }
        case FieldDef::Text:
        default: {
            auto *edit = new QLineEdit(value.toString());
            edit->setPlaceholderText(f.placeholder);
            w = edit;
            break;
        }
        }

        if (f.kind != FieldDef::Path)
            editors << w;
        else
            editors << w;

        auto *label = new QLabel(f.required ? f.label + " *" : f.label);
        form->addRow(label, w);
    }

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText("保存");
    buttons->button(QDialogButtonBox::Cancel)->setText("取消");
    form->addRow(buttons);

    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, [&] {
        // 收集并校验
        int i = 0;
        for (const FieldDef &f : m_fields) {
            QWidget *w = editors[i++];
            QString text;
            QVariant out;

            switch (f.kind) {
            case FieldDef::Int:
                out = qobject_cast<QSpinBox *>(w)->value();
                text = out.toString();
                break;
            case FieldDef::DateTime:
                out = qobject_cast<QDateTimeEdit *>(w)->dateTime().toString("yyyy-MM-dd HH:mm");
                text = out.toString();
                break;
            case FieldDef::Combo: {
                auto *combo = qobject_cast<QComboBox *>(w);
                out = f.sourceTable.isEmpty() ? QVariant(combo->currentText())
                                              : combo->currentData();
                text = combo->currentText();
                break;
            }
            case FieldDef::MultiLine:
                text = qobject_cast<QPlainTextEdit *>(w)->toPlainText();
                out = text;
                break;
            case FieldDef::Path: {
                auto *edit = w->findChild<QLineEdit *>();
                text = edit ? edit->text() : QString();
                out = text;
                break;
            }
            case FieldDef::Text:
            default:
                text = qobject_cast<QLineEdit *>(w)->text();
                out = text;
                break;
            }

            if (f.required && text.trimmed().isEmpty()) {
                QMessageBox::warning(&dlg, "校验未通过",
                                     QStringLiteral("「%1」不能为空。").arg(f.label));
                return;
            }
            const int col = base.indexOf(f.column);
            if (col >= 0)
                base.setValue(col, out);
        }
        dlg.accept();
    });

    if (dlg.exec() != QDialog::Accepted)
        return false;

    bool ok = false;
    if (isNew)
        ok = m_model->insertRecord(-1, base);
    else
        ok = m_model->setRecord(sourceRow, base);

    if (!ok || !m_model->submitAll()) {
        const QString err = m_model->lastError().text();
        m_model->revertAll();
        QMessageBox::warning(this, "保存失败", err.isEmpty() ? "数据库拒绝写入。" : err);
        return false;
    }

    m_model->select();
    emit dataChanged();
    emit statusMessage(isNew ? "新增成功" : "修改已保存");
    return true;
}
