#include "MainWindow.h"
#include "ComparisonWidget.h"
#include "CoordinatesWidget.h"
#include "FormEditorWidget.h"
#include "HistoryDialog.h"
#include "ImportWizardDialog.h"
#include "ObservationsWidget.h"
#include "PlotWidget.h"
#include "SelfCheckWidget.h"
#include "StepsWidget.h"
#include "ThemeManager.h"
#include "ToolsWidget.h"

#include "../core/TraverseEngine.h"
#include "../core/UnitConverter.h"
#include "../io/FormPdfExporter.h"
#include "../io/SpreadsheetIo.h"

#include <QApplication>
#include <QCloseEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QResizeEvent>
#include <QSaveFile>
#include <QScrollArea>
#include <QScroller>
#include <QShortcut>
#include <QStatusBar>
#include <QToolBar>
#include <QVBoxLayout>

#ifndef Q_OS_ANDROID
#include <QPrintDialog>
#include <QPrinter>
#endif

namespace traverse {

MainWindow::MainWindow(const QString& storageDir, QWidget* parent)
    : QMainWindow(parent), m_storage(storageDir) {
    setWindowTitle("Traverse Calculator v3");
    resize(1240, 800);

    m_undoStack = new QUndoStack(this);
    m_autoSaveTimer = new QTimer(this);
    m_autoSaveTimer->setSingleShot(true);
    m_autoSaveTimer->setInterval(350);
    connect(m_autoSaveTimer, &QTimer::timeout, this, &MainWindow::persistNow);

    m_liveComputeTimer = new QTimer(this);
    m_liveComputeTimer->setSingleShot(true);
    m_liveComputeTimer->setInterval(120);
    connect(m_liveComputeTimer, &QTimer::timeout, this, [this]() { computeTraverse(false); });

    setupUi();
    setupShortcuts();
    restoreStateOnStartup();
}

void MainWindow::setupUi() {
    auto* central = new QWidget(this);
    auto* rootLay = new QVBoxLayout(central);
    rootLay->setContentsMargins(6, 6, 6, 6);
    rootLay->setSpacing(6);

    // Responsive Top Action & Version Bar (horizontally scrollable on narrow mobile screens)
    auto* topScroll = new QScrollArea(central);
    topScroll->setWidgetResizable(true);
    topScroll->setFrameShape(QFrame::NoFrame);
    topScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    topScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    topScroll->setFixedHeight(44);
    QScroller::grabGesture(topScroll->viewport(), QScroller::LeftMouseButtonGesture);

    auto* topWrap = new QWidget(topScroll);
    auto* topLay = new QHBoxLayout(topWrap);
    topLay->setContentsMargins(4, 2, 4, 2);
    topLay->setSpacing(6);

    m_versionBadge = new QLabel("ACTIVE: ADVANCED", topWrap);
    m_versionBadge->setStyleSheet("padding: 4px 10px; border-radius: 12px; font-weight: 700; background: #1d4ed8; color: white;");
    m_versionCombo = new QComboBox(topWrap);
    m_versionCombo->addItems({"Legacy / Classic Version", "New / Advanced Version"});
    m_versionCombo->setToolTip("Switch between Legacy baseline engine and New Advanced engine without losing data");

    m_themeCombo = new QComboBox(topWrap);
    m_themeCombo->addItems({"Theme: System", "Theme: Light", "Theme: Dark"});

    m_liveCalcCheck = new QCheckBox("Live Calc", topWrap);
    m_liveCalcCheck->setChecked(true);

    auto* btnNew = new QPushButton("New", topWrap);
    auto* btnProjects = new QPushButton("Projects / History", topWrap);
    auto* btnImport = new QPushButton("Import", topWrap);
    auto* btnExport = new QPushButton("Export / Backup", topWrap);
    auto* btnUndo = new QPushButton("Undo", topWrap);
    auto* btnRedo = new QPushButton("Redo", topWrap);

    auto* exportMenu = new QMenu(btnExport);
    exportMenu->addAction("Export Form PDF (A4/A3)...", this, &MainWindow::onExportPdf);
#ifndef Q_OS_ANDROID
    exportMenu->addAction("Print Form...", this, &MainWindow::onPrintForm);
#endif
    exportMenu->addAction("Export Editable Form (.xlsx)...", this, &MainWindow::onExportFormXlsx);
    exportMenu->addAction("Export Results (.xlsx)...", this, &MainWindow::onExportResultsXlsx);
    exportMenu->addAction("Export Results (.csv)...", this, &MainWindow::onExportCsv);
    exportMenu->addAction("Download Import Template (.xlsx)...", this, &MainWindow::onDownloadTemplate);
    exportMenu->addSeparator();
    exportMenu->addAction("Open Project File (.json)...", this, &MainWindow::onOpenJsonFile);
    exportMenu->addAction("Save Project File (.json)...", this, &MainWindow::onSaveJsonFile);
    exportMenu->addSeparator();
    exportMenu->addAction("Full Workspace JSON Backup...", this, &MainWindow::onFullBackup);
    exportMenu->addAction("Restore JSON Backup...", this, &MainWindow::onRestoreBackup);
    exportMenu->addSeparator();
    exportMenu->addAction("Load Sample Traverse", this, &MainWindow::onLoadSample);
    exportMenu->addAction("Load Mandatory 5-Station Test", this, &MainWindow::onLoadMandatoryTest);
    btnExport->setMenu(exportMenu);

    topLay->addWidget(m_versionBadge);
    topLay->addWidget(m_versionCombo);
    topLay->addWidget(m_themeCombo);
    topLay->addWidget(m_liveCalcCheck);
    topLay->addStretch();
    topLay->addWidget(btnUndo);
    topLay->addWidget(btnRedo);
    topLay->addWidget(btnNew);
    topLay->addWidget(btnProjects);
    topLay->addWidget(btnImport);
    topLay->addWidget(btnExport);
    topScroll->setWidget(topWrap);
    rootLay->addWidget(topScroll);

    // Validation / Advisory Banner
    m_bannerLabel = new QLabel(central);
    m_bannerLabel->setWordWrap(true);
    m_bannerLabel->setVisible(false);
    m_bannerLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_bannerLabel->setStyleSheet("padding: 8px 12px; border-radius: 6px; font-weight: 600;");
    rootLay->addWidget(m_bannerLabel);

    // Main Tabs
    m_tabs = new QTabWidget(central);
    m_tabs->setUsesScrollButtons(true);

    m_obsTab = new ObservationsWidget(m_undoStack, m_tabs);
    m_formTab = new FormEditorWidget(m_undoStack, m_tabs);
    m_stepsTab = new StepsWidget(m_tabs);
    m_plotTab = new PlotWidget(m_tabs);
    m_selfCheckTab = new SelfCheckWidget(m_tabs);
    m_coordsTab = new CoordinatesWidget(m_tabs);
    m_compareTab = new ComparisonWidget(m_tabs);
    m_toolsTab = new ToolsWidget(m_tabs);

    m_tabs->addTab(m_obsTab, "1. Observations");
    m_tabs->addTab(m_formTab, "2. Form");
    m_tabs->addTab(m_stepsTab, "3. 18 Steps");
    m_tabs->addTab(m_plotTab, "4. Plot");
    m_tabs->addTab(m_selfCheckTab, "5. Self-Check");
    m_tabs->addTab(m_coordsTab, "6. Coordinates");
    m_tabs->addTab(m_compareTab, "7. Compare");
    m_tabs->addTab(m_toolsTab, "8. Tools");
    rootLay->addWidget(m_tabs, 1);

    setCentralWidget(central);
    statusBar()->showMessage("Offline-first JSON cache active");

    // Signals
    connect(btnNew, &QPushButton::clicked, this, &MainWindow::onNewProject);
    connect(btnProjects, &QPushButton::clicked, this, &MainWindow::onOpenHistoryDialog);
    connect(btnImport, &QPushButton::clicked, this, &MainWindow::onImportSpreadsheet);
    connect(btnUndo, &QPushButton::clicked, m_undoStack, &QUndoStack::undo);
    connect(btnRedo, &QPushButton::clicked, m_undoStack, &QUndoStack::redo);
    connect(m_undoStack, &QUndoStack::canUndoChanged, btnUndo, &QPushButton::setEnabled);
    connect(m_undoStack, &QUndoStack::canRedoChanged, btnRedo, &QPushButton::setEnabled);
    btnUndo->setEnabled(false);
    btnRedo->setEnabled(false);

    connect(m_versionCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MainWindow::onVersionChanged);
    connect(m_themeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MainWindow::onThemeChanged);
    connect(m_liveCalcCheck, &QCheckBox::toggled, this, [this](bool on) {
        m_workspace.liveRecalc = on;
        scheduleAutoSave();
    });
    connect(m_tabs, &QTabWidget::currentChanged, this, &MainWindow::onTabChanged);

    connect(m_obsTab, &ObservationsWidget::dataChanged, this, [this](bool live) {
        if (m_loading) return;
        scheduleAutoSave();
        if (live && m_liveCalcCheck->isChecked()) {
            m_liveComputeTimer->start();
        }
    });
    connect(m_obsTab, &ObservationsWidget::computeRequested, this, [this]() { computeTraverse(true); });
    connect(m_obsTab, &ObservationsWidget::importRequested, this, &MainWindow::onImportSpreadsheet);
    connect(m_obsTab, &ObservationsWidget::exportTemplateRequested, this, &MainWindow::onDownloadTemplate);
    connect(m_obsTab, &ObservationsWidget::loadMandatoryTestRequested, this, &MainWindow::onLoadMandatoryTest);

    connect(m_formTab, &FormEditorWidget::formChanged, this, &MainWindow::scheduleAutoSave);
    connect(m_formTab, &FormEditorWidget::exportPdfRequested, this, &MainWindow::onExportPdf);
    connect(m_formTab, &FormEditorWidget::printRequested, this, &MainWindow::onPrintForm);
    connect(m_formTab, &FormEditorWidget::exportXlsxFormRequested, this, &MainWindow::onExportFormXlsx);

    connect(m_selfCheckTab, &SelfCheckWidget::precisionLimitsChanged, this,
        [this](double a, double legMax, double minPrec, double cTol, int dec) {
            syncProjectFromUi();
            m_project.config.angularConstantA = a;
            m_project.config.maxAngularMisclosureSec = legMax;
            m_project.config.minRelativePrecision = minPrec;
            m_project.config.coordClosureTol = cTol;
            m_project.config.decimalPlaces = dec;
            m_loading = true;
            m_obsTab->loadFromProject(m_project);
            m_loading = false;
            computeTraverse(true);
        });

    connect(m_toolsTab, &ToolsWidget::convertProjectUnitsRequested, this, &MainWindow::onConvertProjectUnits);
}

void MainWindow::setupShortcuts() {
    auto bind = [this](const QKeySequence& seq, auto fn) {
        auto* sc = new QShortcut(seq, this);
        connect(sc, &QShortcut::activated, this, fn);
    };
    bind(QKeySequence::New, [this]() { onNewProject(); });
    bind(QKeySequence::Open, [this]() { onOpenJsonFile(); });
    bind(QKeySequence::Save, [this]() { onSaveJsonFile(); });
    bind(QKeySequence::Undo, [this]() { m_undoStack->undo(); });
    bind(QKeySequence::Redo, [this]() { m_undoStack->redo(); });
    bind(QKeySequence("Ctrl+Shift+Z"), [this]() { m_undoStack->redo(); });
    bind(QKeySequence(Qt::Key_F5), [this]() { computeTraverse(true); });
    bind(QKeySequence("Ctrl+P"), [this]() { onPrintForm(); });
    bind(QKeySequence("Ctrl+E"), [this]() { onExportPdf(); });
    bind(QKeySequence("Ctrl+C"), [this]() {
        if (m_tabs->currentIndex() == 1) m_formTab->copySelection();
    });
    bind(QKeySequence("Ctrl+V"), [this]() {
        if (m_tabs->currentIndex() == 1) m_formTab->pasteSelection();
    });
    for (int i = 0; i < 8; ++i) {
        bind(QKeySequence(QString("Ctrl+%1").arg(i + 1)), [this, i]() { m_tabs->setCurrentIndex(i); });
    }
}

void MainWindow::restoreStateOnStartup() {
    m_loading = true;
    bool wsRecovered = false;
    m_workspace = m_storage.loadWorkspace(&wsRecovered);
    bool histRecovered = false;
    m_history = m_storage.loadHistory(&histRecovered);

    m_themeCombo->setCurrentIndex(static_cast<int>(m_workspace.themeMode));
    ThemeManager::applyTheme(qApp, m_workspace.themeMode);
    m_liveCalcCheck->setChecked(m_workspace.liveRecalc);

    SavedProject loaded;
    bool projLoaded = false;
    bool projRecovered = false;
    if (!m_workspace.activeProjectId.isEmpty()) {
        projLoaded = m_storage.loadProject(m_workspace.activeProjectId, loaded, &projRecovered);
    }
    if (!projLoaded) {
        auto existing = m_storage.listProjects();
        if (!existing.isEmpty()) {
            loaded = existing.first();
            projLoaded = true;
        }
    }
    if (!projLoaded) {
        loaded.config = TraverseEngine::createSampleProject();
        loaded.config.id = JsonStorage::generateUuid().toStdString();
        loaded.stations = TraverseEngine::createSampleStations();
        loaded.createdIso = JsonStorage::currentIsoTimestamp();
        loaded.updatedIso = loaded.createdIso;
        m_storage.saveProject(loaded);
    }

    loaded.config.engineVersion = m_workspace.engineVersion;
    m_versionCombo->setCurrentIndex(m_workspace.engineVersion == EngineVersion::Legacy ? 0 : 1);
    updateVersionBadge();

    loadProjectIntoUi(loaded);
    m_formTab->setPdfOptions(m_workspace.pdfA3, m_workspace.pdfLandscape);

    m_loading = false;
    computeTraverse(false);

    if (m_workspace.activeTab >= 0 && m_workspace.activeTab < m_tabs->count()) {
        m_tabs->setCurrentIndex(m_workspace.activeTab);
    }
    m_obsTab->setScrollPosition(m_workspace.scrollPositions.value(0, 0));
    m_formTab->setScrollPosition(m_workspace.scrollPositions.value(1, 0));
    m_stepsTab->setScrollPosition(m_workspace.scrollPositions.value(2, 0));

    if (wsRecovered || histRecovered || projRecovered) {
        statusBar()->showMessage("Recovered workspace from backup file safely.", 6000);
    }
}

void MainWindow::loadProjectIntoUi(const SavedProject& proj) {
    m_project = proj;
    m_workspace.activeProjectId = QString::fromStdString(proj.config.id);
    m_undoStack->clear();
    m_obsTab->loadFromProject(m_project);
    setWindowTitle(QString("Traverse Calculator v3 — %1")
        .arg(QString::fromStdString(m_project.config.projectName)));
}

void MainWindow::syncProjectFromUi() {
    m_obsTab->writeToProject(m_project);
    m_formTab->writeToFormState(m_project.formState);
    m_project.config.engineVersion = (m_versionCombo->currentIndex() == 0)
        ? EngineVersion::Legacy
        : EngineVersion::Advanced;
    auto pdfOpt = m_formTab->pdfOptions();
    m_workspace.pdfA3 = pdfOpt.useA3;
    m_workspace.pdfLandscape = pdfOpt.landscape;
}

void MainWindow::computeTraverse(bool recordHistory) {
    syncProjectFromUi();
    m_result = TraverseEngine::compute(m_project.config, m_project.stations);

    if (m_result.isValid) {
        m_project.lastSummary = QString("%1 stns | %2 %3 | %4")
            .arg(m_result.stations.size())
            .arg(m_result.totalDistance, 0, 'f', 2)
            .arg(UnitConverter::unitSymbol(m_result.distanceUnit))
            .arg(m_result.isExactClosure ? "Exact" : QString("1:%1").arg(qRound(m_result.relativePrecisionDenom)));
    }
    refreshAllResultViews();

    if (recordHistory) {
        m_storage.appendOrUpdateHistory(m_history, m_project, m_result);
    }
    scheduleAutoSave();
}

void MainWindow::refreshAllResultViews() {
    m_obsTab->updateResultSummary(m_result);
    m_formTab->setData(m_project, m_result);
    m_stepsTab->setResult(m_result);
    m_plotTab->setResult(m_result);
    m_selfCheckTab->setData(m_project.config, m_result);
    m_coordsTab->setResult(m_result);
    m_compareTab->setContext(m_project, m_storage.listProjects());
    updateBanner();
}

void MainWindow::updateBanner() {
    if (!m_result.hasComputation) {
        m_bannerLabel->setVisible(false);
        return;
    }
    if (!m_result.isValid) {
        m_bannerLabel->setText("Validation Error: " + QString::fromStdString(m_result.errorMessage));
        m_bannerLabel->setStyleSheet("padding: 8px 12px; border-radius: 6px; font-weight: 600; background: #fee2e2; color: #991b1b;");
        m_bannerLabel->setVisible(true);
    } else if (!m_result.warningMessage.empty()) {
        m_bannerLabel->setText("Self-Check Notice: " + QString::fromStdString(m_result.warningMessage));
        m_bannerLabel->setStyleSheet("padding: 8px 12px; border-radius: 6px; font-weight: 600; background: #fef3c7; color: #92400e;");
        m_bannerLabel->setVisible(true);
    } else {
        m_bannerLabel->setVisible(false);
    }
}

void MainWindow::updateVersionBadge() {
    bool isLegacy = (m_versionCombo->currentIndex() == 0);
    if (isLegacy) {
        m_versionBadge->setText("ACTIVE: LEGACY / CLASSIC");
        m_versionBadge->setStyleSheet("padding: 4px 10px; border-radius: 12px; font-weight: 700; background: #b45309; color: white;");
    } else {
        m_versionBadge->setText("ACTIVE: NEW / ADVANCED");
        m_versionBadge->setStyleSheet("padding: 4px 10px; border-radius: 12px; font-weight: 700; background: #1d4ed8; color: white;");
    }
}

void MainWindow::scheduleAutoSave() {
    if (!m_loading) m_autoSaveTimer->start();
}

void MainWindow::persistNow() {
    if (m_loading) return;
    syncProjectFromUi();
    m_workspace.activeProjectId = QString::fromStdString(m_project.config.id);
    m_workspace.activeTab = m_tabs->currentIndex();
    m_workspace.scrollPositions[0] = m_obsTab->scrollPosition();
    m_workspace.scrollPositions[1] = m_formTab->scrollPosition();
    m_workspace.scrollPositions[2] = m_stepsTab->scrollPosition();
    m_storage.saveProject(m_project);
    m_storage.saveWorkspace(m_workspace);
    statusBar()->showMessage("Auto-saved to local JSON cache (" + QDateTime::currentDateTime().toString("hh:mm:ss") + ")", 2500);
}

void MainWindow::closeEvent(QCloseEvent* event) {
    persistNow();
    m_storage.createAutoBackup();
    QMainWindow::closeEvent(event);
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    QMainWindow::resizeEvent(event);
    m_obsTab->setCompactMode(event->size().width() < 860);
}

void MainWindow::onVersionChanged(int idx) {
    if (m_loading) return;
    persistNow();
    m_workspace.engineVersion = (idx == 0) ? EngineVersion::Legacy : EngineVersion::Advanced;
    m_project.config.engineVersion = m_workspace.engineVersion;
    updateVersionBadge();
    computeTraverse(false);
    statusBar()->showMessage(idx == 0 ? "Switched to Legacy / Classic Version (data preserved)"
                                      : "Switched to New / Advanced Version (data preserved)", 4000);
}

void MainWindow::onThemeChanged(int idx) {
    m_workspace.themeMode = static_cast<ThemeMode>(std::clamp(idx, 0, 2));
    ThemeManager::applyTheme(qApp, m_workspace.themeMode);
    m_plotTab->setResult(m_result);
    scheduleAutoSave();
}

void MainWindow::onTabChanged(int idx) {
    m_workspace.activeTab = idx;
    if (idx == 6) {
        m_compareTab->setContext(m_project, m_storage.listProjects());
    }
    scheduleAutoSave();
}

void MainWindow::onNewProject() {
    auto ans = QMessageBox::question(
        this,
        "Confirm New Project",
        "Create a new blank traverse project?\n\n"
        "Your current project is safely saved in History, and creating a new project will clear the active workspace inputs.",
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No
    );
    if (ans != QMessageBox::Yes) return;

    persistNow();
    m_storage.createAutoBackup();

    SavedProject blank;
    blank.config.id = JsonStorage::generateUuid().toStdString();
    blank.config.projectName = "Untitled Traverse";
    blank.config.engineVersion = m_workspace.engineVersion;
    blank.stations = {StationInput{}, StationInput{}, StationInput{}, StationInput{}};
    for (int i = 0; i < 4; ++i) {
        blank.stations[i].pointId = QString("P%1").arg(i + 1).toStdString();
    }
    blank.createdIso = JsonStorage::currentIsoTimestamp();
    blank.updatedIso = blank.createdIso;
    m_storage.saveProject(blank);

    m_loading = true;
    loadProjectIntoUi(blank);
    m_loading = false;
    computeTraverse(false);
}

void MainWindow::onOpenHistoryDialog() {
    persistNow();
    HistoryDialog dlg(&m_storage, QString::fromStdString(m_project.config.id), this);
    if (dlg.exec() == QDialog::Accepted && !dlg.selectedProjectToOpen().isEmpty()) {
        SavedProject opened;
        if (m_storage.loadProject(dlg.selectedProjectToOpen(), opened)) {
            m_loading = true;
            m_versionCombo->setCurrentIndex(opened.config.engineVersion == EngineVersion::Legacy ? 0 : 1);
            m_workspace.engineVersion = opened.config.engineVersion;
            updateVersionBadge();
            loadProjectIntoUi(opened);
            m_loading = false;
            computeTraverse(false);
        }
    } else if (dlg.workspaceModified()) {
        m_compareTab->setContext(m_project, m_storage.listProjects());
    }
}

void MainWindow::onOpenJsonFile() {
    QString path = QFileDialog::getOpenFileName(this, "Open Traverse Project JSON",
        QString(), "Traverse Project (*.json *.travproj);;All Files (*)");
    if (path.isEmpty()) return;

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, "Open Failed", "Unable to read selected file.");
        return;
    }
    SavedProject loaded;
    QString err;
    if (!JsonStorage::deserializeProjectJson(f.readAll(), loaded, err)) {
        QMessageBox::warning(this, "Invalid Project File", err);
        return;
    }
    loaded.config.id = JsonStorage::generateUuid().toStdString();
    m_storage.saveProject(loaded);

    m_loading = true;
    loadProjectIntoUi(loaded);
    m_loading = false;
    computeTraverse(true);
}

void MainWindow::onSaveJsonFile() {
    persistNow();
    QString defaultName = QString::fromStdString(m_project.config.projectName).replace(' ', '_') + ".json";
    QString path = QFileDialog::getSaveFileName(this, "Save Traverse Project JSON",
        defaultName, "Traverse Project (*.json *.travproj)");
    if (path.isEmpty()) return;

    QByteArray jsonBytes = JsonStorage::serializeProjectJson(m_project);
    if (path.startsWith("content://")) {
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(jsonBytes) != jsonBytes.size()) {
            QMessageBox::warning(this, "Save Failed", "Cannot write to selected Android URI.");
            return;
        }
        f.close();
        statusBar()->showMessage("Saved project to " + path, 4000);
        return;
    }

    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, "Save Failed", "Cannot open file for writing.");
        return;
    }
    f.write(jsonBytes);
    if (!f.commit()) {
        QMessageBox::warning(this, "Save Failed", "Atomic write failed.");
        return;
    }
    statusBar()->showMessage("Saved project to " + path, 4000);
}

void MainWindow::onImportSpreadsheet() {
    QString path = QFileDialog::getOpenFileName(
        this, "Import Traverse Data", QString(),
        "Spreadsheets (*.xlsx *.xls *.csv);;All Files (*)");
    if (path.isEmpty()) return;

    SpreadsheetWorkbook wb = SpreadsheetIo::readFile(path);
    if (!wb.ok) {
        QMessageBox::warning(this, "Import Error", wb.errorMessage);
        return;
    }

    ImportWizardDialog wiz(wb, m_project.config.angleType, m_project.config.angleInputMode, this);
    if (wiz.exec() == QDialog::Accepted) {
        auto imported = wiz.importedStations();
        if (!imported.empty()) {
            m_storage.createAutoBackup();
            m_loading = true;
            m_project.stations = imported;
            m_obsTab->loadFromProject(m_project);
            m_loading = false;
            computeTraverse(true);
            statusBar()->showMessage(QString("Imported %1 valid stations.").arg(imported.size()), 4000);
        }
    }
}

void MainWindow::onDownloadTemplate() {
    QString path = QFileDialog::getSaveFileName(this, "Save Import XLSX Template",
        "Traverse_Import_Template.xlsx", "Excel Workbook (*.xlsx)");
    if (path.isEmpty()) return;
    QString err;
    if (!SpreadsheetIo::exportTemplateXlsx(path, err)) {
        QMessageBox::warning(this, "Template Export Failed", err);
    } else {
        statusBar()->showMessage("Template exported to " + path, 4000);
    }
}

void MainWindow::onExportResultsXlsx() {
    computeTraverse(false);
    QString path = QFileDialog::getSaveFileName(this, "Export Results XLSX",
        "Traverse_Results.xlsx", "Excel Workbook (*.xlsx)");
    if (path.isEmpty()) return;
    QString err;
    if (!SpreadsheetIo::exportResultsXlsx(path, m_project, m_result, err)) {
        QMessageBox::warning(this, "Export Failed", err);
    } else {
        statusBar()->showMessage("Results XLSX exported to " + path, 4000);
    }
}

void MainWindow::onExportFormXlsx() {
    computeTraverse(false);
    QString path = QFileDialog::getSaveFileName(this, "Export Editable Form XLSX",
        "Traverse_Form.xlsx", "Excel Workbook (*.xlsx)");
    if (path.isEmpty()) return;
    QVector<QStringList> rows;
    rows << m_formTab->currentHeaders();
    rows << m_formTab->currentTableRows();
    QString err;
    if (!SpreadsheetIo::exportFormXlsx(path, m_project, m_result, rows, err)) {
        QMessageBox::warning(this, "Export Failed", err);
    } else {
        statusBar()->showMessage("Form XLSX exported to " + path, 4000);
    }
}

void MainWindow::onExportCsv() {
    computeTraverse(false);
    QString path = QFileDialog::getSaveFileName(this, "Export Traverse CSV",
        "Traverse_Results.csv", "CSV (*.csv)");
    if (path.isEmpty()) return;
    QString err;
    if (!SpreadsheetIo::exportCsv(path, m_result, err)) {
        QMessageBox::warning(this, "Export Failed", err);
    } else {
        statusBar()->showMessage("CSV exported to " + path, 4000);
    }
}

void MainWindow::onExportPdf() {
    computeTraverse(false);
    QString path = QFileDialog::getSaveFileName(this, "Export Form PDF",
        "Traverse_Form.pdf", "PDF Document (*.pdf)");
    if (path.isEmpty()) return;
    QString err;
    if (!FormPdfExporter::exportPdf(path, m_project, m_result,
            m_formTab->currentHeaders(), m_formTab->currentTableRows(),
            m_formTab->pdfOptions(), err)) {
        QMessageBox::warning(this, "PDF Export Failed", err);
    } else {
        statusBar()->showMessage("PDF exported to " + path, 4000);
    }
}

void MainWindow::onPrintForm() {
#ifndef Q_OS_ANDROID
    computeTraverse(false);
    QPrinter printer(QPrinter::HighResolution);
    auto opts = m_formTab->pdfOptions();
    printer.setPageLayout(QPageLayout(
        QPageSize(opts.useA3 ? QPageSize::A3 : QPageSize::A4),
        opts.landscape ? QPageLayout::Landscape : QPageLayout::Portrait,
        QMarginsF(10, 10, 10, 10), QPageLayout::Millimeter));

    QPrintDialog dlg(&printer, this);
    if (dlg.exec() == QDialog::Accepted) {
        FormPdfExporter::renderToPagedDevice(&printer, m_project, m_result,
            m_formTab->currentHeaders(), m_formTab->currentTableRows());
    }
#endif
}

void MainWindow::onFullBackup() {
    persistNow();
    QString path = QFileDialog::getSaveFileName(this, "Export Full JSON Backup",
        "traverse_full_backup.json", "JSON Backup (*.json)");
    if (path.isEmpty()) return;
    QString err;
    if (!m_storage.exportFullBackup(path, err)) {
        QMessageBox::warning(this, "Backup Failed", err);
    } else {
        QMessageBox::information(this, "Backup Complete", "All projects, history, and settings backed up to JSON.");
    }
}

void MainWindow::onRestoreBackup() {
    QString path = QFileDialog::getOpenFileName(this, "Restore JSON Backup",
        QString(), "JSON Backup (*.json)");
    if (path.isEmpty()) return;
    QString err;
    if (!m_storage.importFullBackup(path, false, err)) {
        QMessageBox::warning(this, "Restore Failed", err);
    } else {
        m_compareTab->setContext(m_project, m_storage.listProjects());
        QMessageBox::information(this, "Restore Complete", "Backup validated and merged into Projects / History.");
    }
}

void MainWindow::onLoadSample() {
    persistNow();
    SavedProject sample;
    sample.config = TraverseEngine::createSampleProject();
    sample.config.id = JsonStorage::generateUuid().toStdString();
    sample.config.engineVersion = m_workspace.engineVersion;
    sample.stations = TraverseEngine::createSampleStations();
    sample.createdIso = JsonStorage::currentIsoTimestamp();
    m_storage.saveProject(sample);
    m_loading = true;
    loadProjectIntoUi(sample);
    m_loading = false;
    computeTraverse(true);
}

void MainWindow::onLoadMandatoryTest() {
    persistNow();
    SavedProject testProj;
    std::vector<StationInput> stns;
    testProj.config = TraverseEngine::createMandatoryTestProject(stns);
    testProj.config.id = JsonStorage::generateUuid().toStdString();
    testProj.config.engineVersion = m_workspace.engineVersion;
    testProj.stations = stns;
    testProj.createdIso = JsonStorage::currentIsoTimestamp();
    m_storage.saveProject(testProj);
    m_loading = true;
    loadProjectIntoUi(testProj);
    m_loading = false;
    computeTraverse(true);
}

void MainWindow::onConvertProjectUnits(bool toFeet) {
    syncProjectFromUi();
    DistanceUnit target = toFeet ? DistanceUnit::Feet : DistanceUnit::Meters;
    DistanceUnit current = m_project.config.distanceUnit;
    if (current == target) {
        QMessageBox::information(this, "Unit Conversion", "Active project is already in the selected unit.");
        return;
    }
    m_project.config.initEasting = UnitConverter::convertDistance(m_project.config.initEasting, current, target);
    m_project.config.initNorthing = UnitConverter::convertDistance(m_project.config.initNorthing, current, target);
    m_project.config.endEasting = UnitConverter::convertDistance(m_project.config.endEasting, current, target);
    m_project.config.endNorthing = UnitConverter::convertDistance(m_project.config.endNorthing, current, target);
    if (m_project.config.hasInitElevation) {
        m_project.config.initElevation = UnitConverter::convertDistance(m_project.config.initElevation, current, target);
    }
    for (auto& st : m_project.stations) {
        if (st.hasDistance) st.distance = UnitConverter::convertDistance(st.distance, current, target);
        if (st.hasElevation) st.elevation = UnitConverter::convertDistance(st.elevation, current, target);
    }
    m_project.config.distanceUnit = target;
    m_loading = true;
    m_obsTab->loadFromProject(m_project);
    m_loading = false;
    computeTraverse(true);
}

} // namespace traverse
