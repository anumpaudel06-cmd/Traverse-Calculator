#ifndef IMPORT_WIZARD_DIALOG_H
#define IMPORT_WIZARD_DIALOG_H

#include "../io/SpreadsheetIo.h"

#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QSpinBox>
#include <QTableWidget>

namespace traverse {

class ImportWizardDialog : public QDialog {
    Q_OBJECT
public:
    explicit ImportWizardDialog(
        const SpreadsheetWorkbook& workbook,
        AngleType angleType,
        AngleInputMode inputMode,
        QWidget* parent = nullptr
    );

    std::vector<StationInput> importedStations() const { return m_importedStations; }

private slots:
    void onSheetChanged(int idx);
    void onMappingOrHeaderChanged();
    void onPreviewCellEdited(QTableWidgetItem* item);
    void onImportValid();

private:
    SpreadsheetWorkbook m_workbook;
    AngleType m_angleType;
    AngleInputMode m_inputMode;

    QComboBox* m_sheetCombo = nullptr;
    QSpinBox* m_headerRowSpin = nullptr;
    QWidget* m_mappingRowWidget = nullptr;
    QVector<QComboBox*> m_mappingCombos;
    QTableWidget* m_previewTable = nullptr;
    QLabel* m_statusLabel = nullptr;

    QVector<ImportedRowStatus> m_parsedRows;
    std::vector<StationInput> m_importedStations;
    bool m_suppress = false;

    void buildMappingControls();
    void reparsePreview();
    void updateRowVisuals(int row, const ImportedRowStatus& st);
};

} // namespace traverse

#endif // IMPORT_WIZARD_DIALOG_H
