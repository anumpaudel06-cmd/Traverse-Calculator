#ifndef FORM_EDITOR_WIDGET_H
#define FORM_EDITOR_WIDGET_H

#include "../io/JsonStorage.h"
#include "../io/FormPdfExporter.h"
#include "../core/TraverseTypes.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QUndoStack>
#include <QWidget>

namespace traverse {

class FormEditorWidget : public QWidget {
    Q_OBJECT
public:
    explicit FormEditorWidget(QUndoStack* undoStack, QWidget* parent = nullptr);

    void setData(const SavedProject& project, const TraverseResult& result);
    void writeToFormState(FormDocumentState& state) const;
    void setPdfOptions(bool useA3, bool landscape);
    PdfPrintOptions pdfOptions() const;

    QStringList currentHeaders() const;
    QVector<QStringList> currentTableRows() const;

    int scrollPosition() const;
    void setScrollPosition(int pos);

    void copySelection();
    void pasteSelection();

signals:
    void formChanged();
    void exportPdfRequested();
    void printRequested();
    void exportXlsxFormRequested();

private slots:
    void onHeaderFooterChanged();
    void onTableItemChanged(QTableWidgetItem* item);
    void onAddRow();
    void onRemoveRow();
    void onToggleLockSelectedCell();
    void onLockCalculatedToggled(bool checked);
    void onResetOverrides();

private:
    QUndoStack* m_undoStack = nullptr;
    bool m_suppress = false;
    SavedProject m_project;
    TraverseResult m_result;

    QLineEdit* m_topNote = nullptr;
    QLineEdit* m_headerOrg = nullptr;
    QLineEdit* m_headerSub = nullptr;
    QLineEdit* m_formTitle = nullptr;
    QLabel* m_metaLine = nullptr;
    QLineEdit* m_footerLeft = nullptr;
    QLineEdit* m_footerRight = nullptr;

    QCheckBox* m_chkLockCalc = nullptr;
    QComboBox* m_pageSizeCombo = nullptr;
    QComboBox* m_orientCombo = nullptr;
    QTableWidget* m_table = nullptr;

    void setupUi();
    void populateTable();
    void applyLockVisuals();
    bool isCellLocked(int row, int col) const;
    static bool isCalculatedColumn(int col);
};

} // namespace traverse

#endif // FORM_EDITOR_WIDGET_H
