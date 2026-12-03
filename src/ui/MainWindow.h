#ifndef MAIN_WINDOW_H
#define MAIN_WINDOW_H

#include "../io/JsonStorage.h"
#include "../core/TraverseTypes.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QMainWindow>
#include <QTabWidget>
#include <QTimer>
#include <QUndoStack>

namespace traverse {

class ObservationsWidget;
class FormEditorWidget;
class StepsWidget;
class PlotWidget;
class SelfCheckWidget;
class CoordinatesWidget;
class ComparisonWidget;
class ToolsWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QString& storageDir = QString(), QWidget* parent = nullptr);
    ~MainWindow() override = default;

protected:
    void closeEvent(QCloseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void computeTraverse(bool recordHistory = false);
    void scheduleAutoSave();
    void persistNow();

    void onNewProject();
    void onOpenJsonFile();
    void onSaveJsonFile();
    void onOpenHistoryDialog();
    void onImportSpreadsheet();
    void onDownloadTemplate();
    void onExportResultsXlsx();
    void onExportFormXlsx();
    void onExportCsv();
    void onExportPdf();
    void onPrintForm();
    void onFullBackup();
    void onRestoreBackup();
    void onLoadSample();
    void onLoadMandatoryTest();

    void onVersionChanged(int idx);
    void onThemeChanged(int idx);
    void onTabChanged(int idx);
    void onConvertProjectUnits(bool toFeet);

private:
    JsonStorage m_storage;
    WorkspaceState m_workspace;
    SavedProject m_project;
    TraverseResult m_result;
    QVector<HistoryEntry> m_history;

    QUndoStack* m_undoStack = nullptr;
    QTimer* m_autoSaveTimer = nullptr;
    QTimer* m_liveComputeTimer = nullptr;
    bool m_loading = false;

    QLabel* m_versionBadge = nullptr;
    QComboBox* m_versionCombo = nullptr;
    QComboBox* m_themeCombo = nullptr;
    QCheckBox* m_liveCalcCheck = nullptr;
    QLabel* m_bannerLabel = nullptr;
    QTabWidget* m_tabs = nullptr;

    ObservationsWidget* m_obsTab = nullptr;
    FormEditorWidget* m_formTab = nullptr;
    StepsWidget* m_stepsTab = nullptr;
    PlotWidget* m_plotTab = nullptr;
    SelfCheckWidget* m_selfCheckTab = nullptr;
    CoordinatesWidget* m_coordsTab = nullptr;
    ComparisonWidget* m_compareTab = nullptr;
    ToolsWidget* m_toolsTab = nullptr;

    void setupUi();
    void setupShortcuts();
    void restoreStateOnStartup();
    void loadProjectIntoUi(const SavedProject& proj);
    void syncProjectFromUi();
    void updateBanner();
    void updateVersionBadge();
    void refreshAllResultViews();
};

} // namespace traverse

#endif // MAIN_WINDOW_H
