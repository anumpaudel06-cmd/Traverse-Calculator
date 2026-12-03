#ifndef HISTORY_DIALOG_H
#define HISTORY_DIALOG_H

#include "../io/JsonStorage.h"

#include <QDialog>
#include <QLineEdit>
#include <QTableWidget>

namespace traverse {

class HistoryDialog : public QDialog {
    Q_OBJECT
public:
    explicit HistoryDialog(JsonStorage* storage, const QString& activeProjectId, QWidget* parent = nullptr);

    QString selectedProjectToOpen() const { return m_openProjectId; }
    bool workspaceModified() const { return m_modified; }

private slots:
    void refreshLists();
    void onOpenProject();
    void onDuplicateProject();
    void onRenameProject();
    void onDeleteProject();
    void onExportBackup();
    void onRestoreBackup();

private:
    JsonStorage* m_storage = nullptr;
    QString m_activeProjectId;
    QString m_openProjectId;
    bool m_modified = false;

    QLineEdit* m_searchEdit = nullptr;
    QTableWidget* m_table = nullptr;
    QVector<SavedProject> m_projects;
    QVector<HistoryEntry> m_history;

    QString currentSelectedProjectId() const;
};

} // namespace traverse

#endif // HISTORY_DIALOG_H
