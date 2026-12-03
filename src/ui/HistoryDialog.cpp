#include "HistoryDialog.h"

#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScroller>
#include <QVBoxLayout>

namespace traverse {

HistoryDialog::HistoryDialog(JsonStorage* storage, const QString& activeProjectId, QWidget* parent)
    : QDialog(parent), m_storage(storage), m_activeProjectId(activeProjectId) {
    setWindowTitle("Projects, History & JSON Backup Manager");
    resize(860, 520);

    auto* lay = new QVBoxLayout(this);
    lay->setSpacing(10);

    auto* searchRow = new QHBoxLayout();
    searchRow->addWidget(new QLabel("Search Projects / History:"));
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText("Filter by project name, type, date, surveyor, or summary...");
    searchRow->addWidget(m_searchEdit, 1);
    lay->addLayout(searchRow);

    m_table = new QTableWidget(0, 6, this);
    m_table->setHorizontalHeaderLabels({"Project Name", "Stations", "Type", "Updated / Timestamp", "Summary", "Status"});
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setAlternatingRowColors(true);
    m_table->horizontalHeader()->setStretchLastSection(true);
    QScroller::grabGesture(m_table->viewport(), QScroller::LeftMouseButtonGesture);
    lay->addWidget(m_table, 1);

    auto* btnRow = new QHBoxLayout();
    auto* btnOpen = new QPushButton("Open Selected", this);
    btnOpen->setProperty("primary", true);
    auto* btnDup = new QPushButton("Duplicate", this);
    auto* btnRen = new QPushButton("Rename", this);
    auto* btnDel = new QPushButton("Delete", this);
    auto* btnBackup = new QPushButton("JSON Backup...", this);
    auto* btnRestore = new QPushButton("Restore Backup...", this);
    auto* btnClose = new QPushButton("Close", this);

    btnRow->addWidget(btnOpen);
    btnRow->addWidget(btnDup);
    btnRow->addWidget(btnRen);
    btnRow->addWidget(btnDel);
    btnRow->addStretch();
    btnRow->addWidget(btnBackup);
    btnRow->addWidget(btnRestore);
    btnRow->addWidget(btnClose);
    lay->addLayout(btnRow);

    connect(m_searchEdit, &QLineEdit::textChanged, this, &HistoryDialog::refreshLists);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int, int) { onOpenProject(); });
    connect(btnOpen, &QPushButton::clicked, this, &HistoryDialog::onOpenProject);
    connect(btnDup, &QPushButton::clicked, this, &HistoryDialog::onDuplicateProject);
    connect(btnRen, &QPushButton::clicked, this, &HistoryDialog::onRenameProject);
    connect(btnDel, &QPushButton::clicked, this, &HistoryDialog::onDeleteProject);
    connect(btnBackup, &QPushButton::clicked, this, &HistoryDialog::onExportBackup);
    connect(btnRestore, &QPushButton::clicked, this, &HistoryDialog::onRestoreBackup);
    connect(btnClose, &QPushButton::clicked, this, &QDialog::accept);

    refreshLists();
}

void HistoryDialog::refreshLists() {
    m_projects = m_storage->listProjects();
    m_history = m_storage->loadHistory();

    QMap<QString, HistoryEntry> latestHist;
    for (const auto& h : m_history) {
        if (!latestHist.contains(h.projectId)) latestHist[h.projectId] = h;
    }

    QString q = m_searchEdit->text().trimmed().toLower();
    m_table->setRowCount(0);

    for (const auto& p : m_projects) {
        QString pid = QString::fromStdString(p.config.id);
        QString name = QString::fromStdString(p.config.projectName);
        QString type = (p.config.traverseType == TraverseType::ClosedLoop)
            ? "Closed-Loop"
            : (p.config.traverseType == TraverseType::Link ? "Link" : "Open");
        QString ts = p.updatedIso;
        QString sum = p.lastSummary;
        if (sum.isEmpty() && latestHist.contains(pid)) {
            sum = latestHist[pid].summary;
        }
        QString status = (pid == m_activeProjectId) ? "Active" : "Saved";

        QString searchable = (name + " " + type + " " + ts + " " + sum + " " +
            QString::fromStdString(p.config.surveyor) + " " + QString::fromStdString(p.config.location)).toLower();
        if (!q.isEmpty() && !searchable.contains(q)) continue;

        int r = m_table->rowCount();
        m_table->insertRow(r);
        auto* nameIt = new QTableWidgetItem(name);
        nameIt->setData(Qt::UserRole, pid);
        m_table->setItem(r, 0, nameIt);
        m_table->setItem(r, 1, new QTableWidgetItem(QString::number(p.stations.size())));
        m_table->setItem(r, 2, new QTableWidgetItem(type));
        m_table->setItem(r, 3, new QTableWidgetItem(ts));
        m_table->setItem(r, 4, new QTableWidgetItem(sum));
        m_table->setItem(r, 5, new QTableWidgetItem(status));
    }
    m_table->resizeColumnsToContents();
}

QString HistoryDialog::currentSelectedProjectId() const {
    int r = m_table->currentRow();
    if (r < 0) return {};
    auto* it = m_table->item(r, 0);
    return it ? it->data(Qt::UserRole).toString() : QString();
}

void HistoryDialog::onOpenProject() {
    QString pid = currentSelectedProjectId();
    if (pid.isEmpty()) return;
    m_openProjectId = pid;
    accept();
}

void HistoryDialog::onDuplicateProject() {
    QString pid = currentSelectedProjectId();
    if (pid.isEmpty()) return;
    SavedProject p;
    if (!m_storage->loadProject(pid, p)) return;
    p.config.id = JsonStorage::generateUuid().toStdString();
    p.config.projectName += " (Copy)";
    p.createdIso = JsonStorage::currentIsoTimestamp();
    m_storage->saveProject(p);
    m_modified = true;
    refreshLists();
}

void HistoryDialog::onRenameProject() {
    QString pid = currentSelectedProjectId();
    if (pid.isEmpty()) return;
    SavedProject p;
    if (!m_storage->loadProject(pid, p)) return;
    bool ok = false;
    QString newName = QInputDialog::getText(this, "Rename Project", "New project name:",
        QLineEdit::Normal, QString::fromStdString(p.config.projectName), &ok);
    if (!ok || newName.trimmed().isEmpty()) return;
    p.config.projectName = newName.trimmed().toStdString();
    m_storage->saveProject(p);
    m_modified = true;
    refreshLists();
}

void HistoryDialog::onDeleteProject() {
    QString pid = currentSelectedProjectId();
    if (pid.isEmpty()) return;
    if (pid == m_activeProjectId) {
        QMessageBox::information(this, "Cannot Delete Active Project",
            "Switch to or create another project before deleting the currently active project.");
        return;
    }
    auto ans = QMessageBox::question(this, "Confirm Delete",
        "Permanently delete the selected project from local cache?",
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ans != QMessageBox::Yes) return;

    m_storage->deleteProject(pid);
    m_modified = true;
    refreshLists();
}

void HistoryDialog::onExportBackup() {
    QString path = QFileDialog::getSaveFileName(this, "Save Full Workspace JSON Backup",
        "traverse_backup.json", "JSON Backup (*.json)");
    if (path.isEmpty()) return;
    QString err;
    if (!m_storage->exportFullBackup(path, err)) {
        QMessageBox::warning(this, "Backup Failed", err);
    } else {
        QMessageBox::information(this, "Backup Saved", "Full JSON backup exported successfully.");
    }
}

void HistoryDialog::onRestoreBackup() {
    QString path = QFileDialog::getOpenFileName(this, "Restore Workspace JSON Backup",
        QString(), "JSON Backup (*.json)");
    if (path.isEmpty()) return;

    auto ans = QMessageBox::question(this, "Restore Mode",
        "Merge restored projects into your existing projects?\n"
        "Click 'Yes' to Merge (safe, preserves existing projects) or 'No' to Cancel.",
        QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
    if (ans != QMessageBox::Yes) return;

    QString err;
    if (!m_storage->importFullBackup(path, false, err)) {
        QMessageBox::warning(this, "Restore Validation Failed", err);
    } else {
        m_modified = true;
        refreshLists();
        QMessageBox::information(this, "Restore Complete", "Backup validated and restored successfully.");
    }
}

} // namespace traverse
