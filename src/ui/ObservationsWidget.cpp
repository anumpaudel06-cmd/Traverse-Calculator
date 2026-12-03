#include "ObservationsWidget.h"
#include "../core/AngleUtils.h"
#include "../core/UnitConverter.h"

#include <QAbstractItemView>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QScrollBar>
#include <QScroller>
#include <QVBoxLayout>

namespace traverse {

namespace {
class StationCellEditCommand : public QUndoCommand {
public:
    StationCellEditCommand(QTableWidget* tbl, int row, int col,
                           const QString& oldVal, const QString& newVal,
                           bool* suppressFlag, std::function<void()> onDone)
        : m_tbl(tbl), m_row(row), m_col(col), m_old(oldVal), m_new(newVal),
          m_suppress(suppressFlag), m_onDone(std::move(onDone)), m_first(true) {
        setText(QString("Edit Row %1 Col %2").arg(row + 1).arg(col + 1));
    }
    void undo() override {
        if (!m_tbl || m_row >= m_tbl->rowCount() || m_col >= m_tbl->columnCount()) return;
        *m_suppress = true;
        if (auto* it = m_tbl->item(m_row, m_col)) it->setText(m_old);
        *m_suppress = false;
        m_onDone();
    }
    void redo() override {
        if (m_first) { m_first = false; return; }
        if (!m_tbl || m_row >= m_tbl->rowCount() || m_col >= m_tbl->columnCount()) return;
        *m_suppress = true;
        if (auto* it = m_tbl->item(m_row, m_col)) it->setText(m_new);
        *m_suppress = false;
        m_onDone();
    }
private:
    QTableWidget* m_tbl;
    int m_row, m_col;
    QString m_old, m_new;
    bool* m_suppress;
    std::function<void()> m_onDone;
    bool m_first;
};
} // namespace

ObservationsWidget::ObservationsWidget(QUndoStack* undoStack, QWidget* parent)
    : QWidget(parent), m_undoStack(undoStack) {
    setupUi();
}

void ObservationsWidget::setupUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);

    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setFrameShape(QFrame::NoFrame);
    QScroller::grabGesture(m_scrollArea->viewport(), QScroller::LeftMouseButtonGesture);

    auto* content = new QWidget(m_scrollArea);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(10);

    // 1. Project & Metadata Group
    auto* metaGroup = new QGroupBox("Project & Survey Metadata", content);
    auto* metaGrid = new QGridLayout(metaGroup);
    metaGrid->setSpacing(8);

    m_projectName = new QLineEdit(metaGroup);
    m_location = new QLineEdit(metaGroup);
    m_date = new QLineEdit(metaGroup);
    m_date->setPlaceholderText("YYYY-MM-DD");
    m_surveyor = new QLineEdit(metaGroup);
    m_instrument = new QLineEdit(metaGroup);
    m_instrument->setPlaceholderText("e.g. Total Station / Theodolite");
    m_computedBy = new QLineEdit(metaGroup);
    m_checkedBy = new QLineEdit(metaGroup);

    metaGrid->addWidget(new QLabel("Project Name:"), 0, 0);
    metaGrid->addWidget(m_projectName, 0, 1);
    metaGrid->addWidget(new QLabel("Location:"), 0, 2);
    metaGrid->addWidget(m_location, 0, 3);
    metaGrid->addWidget(new QLabel("Date:"), 0, 4);
    metaGrid->addWidget(m_date, 0, 5);

    metaGrid->addWidget(new QLabel("Surveyor:"), 1, 0);
    metaGrid->addWidget(m_surveyor, 1, 1);
    metaGrid->addWidget(new QLabel("Instrument:"), 1, 2);
    metaGrid->addWidget(m_instrument, 1, 3);
    metaGrid->addWidget(new QLabel("Computed / Checked:"), 1, 4);
    auto* ccBox = new QHBoxLayout();
    ccBox->setSpacing(4);
    m_computedBy->setPlaceholderText("Computed By");
    m_checkedBy->setPlaceholderText("Checked By");
    ccBox->addWidget(m_computedBy);
    ccBox->addWidget(m_checkedBy);
    metaGrid->addLayout(ccBox, 1, 5);
    layout->addWidget(metaGroup);

    // 2. Traverse Configuration & Starting Parameters
    auto* cfgGroup = new QGroupBox("Traverse Configuration, Conventions & Tolerances", content);
    auto* cfgGrid = new QGridLayout(cfgGroup);
    cfgGrid->setSpacing(8);

    m_traverseType = new QComboBox(cfgGroup);
    m_traverseType->addItems({"Closed-Loop Traverse", "Link (Connecting) Traverse", "Open Traverse"});

    m_angleType = new QComboBox(cfgGroup);
    m_angleType->addItems({"Interior Angles", "Exterior Angles", "Deflection Angles", "Direct Bearings (WCB/QB)", "Direct Azimuths"});

    m_angleInputMode = new QComboBox(cfgGroup);
    m_angleInputMode->addItems({"DMS (Deg / Min / Sec)", "Decimal Degrees"});

    m_angPrecMode = new QComboBox(cfgGroup);
    m_angPrecMode->addItems({"Decimal-Second Equal Adj.", "Whole-Second Remainder Adj."});

    m_obsDir = new QComboBox(cfgGroup);
    m_obsDir->addItems({"Clockwise (Right)", "Anticlockwise (Left)"});

    m_travDir = new QComboBox(cfgGroup);
    m_travDir->addItems({"Clockwise Traverse", "Anticlockwise Traverse"});

    m_adjMethod = new QComboBox(cfgGroup);
    m_adjMethod->addItems({"Bowditch (Compass) Rule", "Transit Rule"});

    m_distUnit = new QComboBox(cfgGroup);
    m_distUnit->addItems({"Meters (m)", "Feet (ft)"});

    m_decimals = new QComboBox(cfgGroup);
    m_decimals->addItems({"3 Decimals (0.000)", "4 Decimals (0.0000)", "5 Decimals", "6 Decimals", "7 Decimals", "8 Decimals"});

    cfgGrid->addWidget(new QLabel("Traverse Type:"), 0, 0);
    cfgGrid->addWidget(m_traverseType, 0, 1);
    cfgGrid->addWidget(new QLabel("Angle Type:"), 0, 2);
    cfgGrid->addWidget(m_angleType, 0, 3);
    cfgGrid->addWidget(new QLabel("Angle Format:"), 0, 4);
    cfgGrid->addWidget(m_angleInputMode, 0, 5);

    cfgGrid->addWidget(new QLabel("Angular Prec.:"), 1, 0);
    cfgGrid->addWidget(m_angPrecMode, 1, 1);
    cfgGrid->addWidget(new QLabel("Obs. Direction:"), 1, 2);
    cfgGrid->addWidget(m_obsDir, 1, 3);
    cfgGrid->addWidget(new QLabel("Traverse Dir.:"), 1, 4);
    cfgGrid->addWidget(m_travDir, 1, 5);

    cfgGrid->addWidget(new QLabel("Adjustment:"), 2, 0);
    cfgGrid->addWidget(m_adjMethod, 2, 1);
    cfgGrid->addWidget(new QLabel("Distance Unit:"), 2, 2);
    cfgGrid->addWidget(m_distUnit, 2, 3);
    cfgGrid->addWidget(new QLabel("Display Decimals:"), 2, 4);
    cfgGrid->addWidget(m_decimals, 2, 5);

    // Initial bearing + coordinates row
    m_initBDeg = new QLineEdit(cfgGroup); m_initBDeg->setPlaceholderText("Deg"); m_initBDeg->setMaximumWidth(60);
    m_initBMin = new QLineEdit(cfgGroup); m_initBMin->setPlaceholderText("Min"); m_initBMin->setMaximumWidth(55);
    m_initBSec = new QLineEdit(cfgGroup); m_initBSec->setPlaceholderText("Sec"); m_initBSec->setMaximumWidth(70);
    m_initBDD = new QLineEdit(cfgGroup); m_initBDD->setPlaceholderText("Decimal Deg"); m_initBDD->setMaximumWidth(120);
    auto* ibRow = new QHBoxLayout();
    ibRow->setSpacing(4);
    ibRow->addWidget(m_initBDeg);
    ibRow->addWidget(m_initBMin);
    ibRow->addWidget(m_initBSec);
    ibRow->addWidget(m_initBDD);
    ibRow->addStretch();

    m_initE = new QLineEdit(cfgGroup);
    m_initN = new QLineEdit(cfgGroup);
    m_initZ = new QLineEdit(cfgGroup);
    m_initZ->setPlaceholderText("Optional");

    cfgGrid->addWidget(new QLabel("Initial Bearing:"), 3, 0);
    cfgGrid->addLayout(ibRow, 3, 1);
    cfgGrid->addWidget(new QLabel("Initial Easting:"), 3, 2);
    cfgGrid->addWidget(m_initE, 3, 3);
    cfgGrid->addWidget(new QLabel("Initial Northing:"), 3, 4);
    cfgGrid->addWidget(m_initN, 3, 5);

    m_angConstA = new QLineEdit(cfgGroup); m_angConstA->setToolTip("Angular tolerance constant a in a * sqrt(n) arcseconds");
    m_legacyMaxSec = new QLineEdit(cfgGroup); m_legacyMaxSec->setToolTip("Legacy mode max angular misclosure (arcseconds)");
    m_minRelPrec = new QLineEdit(cfgGroup); m_minRelPrec->setToolTip("Minimum precision denominator N for 1:N (0 = advisory only)");
    m_coordTol = new QLineEdit(cfgGroup); m_coordTol->setToolTip("Coordinate closure check tolerance");

    cfgGrid->addWidget(new QLabel("Initial Elev. (Opt.):"), 4, 0);
    cfgGrid->addWidget(m_initZ, 4, 1);
    cfgGrid->addWidget(new QLabel("Tol. a*sqrt(n) [a\"]:"), 4, 2);
    auto* tolBox = new QHBoxLayout();
    tolBox->addWidget(m_angConstA);
    tolBox->addWidget(new QLabel("Legacy max\":"));
    tolBox->addWidget(m_legacyMaxSec);
    cfgGrid->addLayout(tolBox, 4, 3);
    cfgGrid->addWidget(new QLabel("Min Prec (1:N) / Coord Tol:"), 4, 4);
    auto* precBox = new QHBoxLayout();
    precBox->addWidget(m_minRelPrec);
    precBox->addWidget(m_coordTol);
    cfgGrid->addLayout(precBox, 4, 5);

    layout->addWidget(cfgGroup);

    // 3. Link Traverse Closing Parameters
    m_linkGroup = new QGroupBox("Link Traverse Closing Control Station", content);
    auto* linkLay = new QHBoxLayout(m_linkGroup);
    m_endE = new QLineEdit(m_linkGroup);
    m_endN = new QLineEdit(m_linkGroup);
    m_hasEndBearing = new QCheckBox("Verify Closing Bearing:", m_linkGroup);
    m_endBDeg = new QLineEdit(m_linkGroup); m_endBDeg->setMaximumWidth(55); m_endBDeg->setPlaceholderText("Deg");
    m_endBMin = new QLineEdit(m_linkGroup); m_endBMin->setMaximumWidth(50); m_endBMin->setPlaceholderText("Min");
    m_endBSec = new QLineEdit(m_linkGroup); m_endBSec->setMaximumWidth(65); m_endBSec->setPlaceholderText("Sec");
    m_endBDD = new QLineEdit(m_linkGroup); m_endBDD->setMaximumWidth(100); m_endBDD->setPlaceholderText("DD");
    linkLay->addWidget(new QLabel("Known End E:"));
    linkLay->addWidget(m_endE);
    linkLay->addWidget(new QLabel("Known End N:"));
    linkLay->addWidget(m_endN);
    linkLay->addWidget(m_hasEndBearing);
    linkLay->addWidget(m_endBDeg);
    linkLay->addWidget(m_endBMin);
    linkLay->addWidget(m_endBSec);
    linkLay->addWidget(m_endBDD);
    m_linkGroup->setVisible(false);
    layout->addWidget(m_linkGroup);

    // 4. Station Observations Table
    auto* stnGroup = new QGroupBox("Station Observations", content);
    auto* stnLay = new QVBoxLayout(stnGroup);

    auto* btnRow = new QHBoxLayout();
    m_btnAdd = new QPushButton("+ Add Station", stnGroup);
    m_btnInsert = new QPushButton("Insert Row", stnGroup);
    m_btnRemove = new QPushButton("Remove Selected", stnGroup);
    auto* btnImport = new QPushButton("Import XLSX/XLS/CSV", stnGroup);
    auto* btnTemplate = new QPushButton("Download XLSX Template", stnGroup);
    auto* btnTestSample = new QPushButton("Load 5-Stn Test Case", stnGroup);
    m_btnCompute = new QPushButton("Compute Traverse", stnGroup);
    m_btnCompute->setProperty("primary", true);

    btnRow->addWidget(m_btnAdd);
    btnRow->addWidget(m_btnInsert);
    btnRow->addWidget(m_btnRemove);
    btnRow->addWidget(btnImport);
    btnRow->addWidget(btnTemplate);
    btnRow->addWidget(btnTestSample);
    btnRow->addStretch();
    btnRow->addWidget(m_btnCompute);
    stnLay->addLayout(btnRow);

    m_table = new QTableWidget(0, 11, stnGroup);
    m_table->setMinimumHeight(260);
    m_table->setAlternatingRowColors(true);
    m_table->setSelectionBehavior(QAbstractItemView::SelectItems);
    m_table->horizontalHeader()->setStretchLastSection(true);
    QScroller::grabGesture(m_table->viewport(), QScroller::LeftMouseButtonGesture);
    stnLay->addWidget(m_table);

    m_summaryLabel = new QLabel("Ready. Enter station observations or click Compute.", stnGroup);
    m_summaryLabel->setWordWrap(true);
    m_summaryLabel->setStyleSheet("padding: 8px; border-radius: 6px; font-weight: 600;");
    stnLay->addWidget(m_summaryLabel);

    layout->addWidget(stnGroup);
    m_scrollArea->setWidget(content);
    root->addWidget(m_scrollArea);

    // Connections
    auto connectLine = [this](QLineEdit* le) {
        connect(le, &QLineEdit::textChanged, this, &ObservationsWidget::onConfigFieldEdited);
    };
    connectLine(m_projectName);
    connectLine(m_location);
    connectLine(m_date);
    connectLine(m_surveyor);
    connectLine(m_instrument);
    connectLine(m_computedBy);
    connectLine(m_checkedBy);
    connectLine(m_initBDeg);
    connectLine(m_initBMin);
    connectLine(m_initBSec);
    connectLine(m_initBDD);
    connectLine(m_initE);
    connectLine(m_initN);
    connectLine(m_initZ);
    connectLine(m_endE);
    connectLine(m_endN);
    connectLine(m_endBDeg);
    connectLine(m_endBMin);
    connectLine(m_endBSec);
    connectLine(m_endBDD);
    connectLine(m_angConstA);
    connectLine(m_legacyMaxSec);
    connectLine(m_minRelPrec);
    connectLine(m_coordTol);

    auto connectCombo = [this](QComboBox* cb) {
        connect(cb, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &ObservationsWidget::onModeChanged);
    };
    connectCombo(m_traverseType);
    connectCombo(m_angleType);
    connectCombo(m_angleInputMode);
    connectCombo(m_angPrecMode);
    connectCombo(m_obsDir);
    connectCombo(m_travDir);
    connectCombo(m_adjMethod);
    connectCombo(m_distUnit);
    connectCombo(m_decimals);
    connect(m_hasEndBearing, &QCheckBox::toggled, this, &ObservationsWidget::onModeChanged);

    connect(m_table, &QTableWidget::itemChanged, this, &ObservationsWidget::onTableItemChanged);
    connect(m_btnAdd, &QPushButton::clicked, this, &ObservationsWidget::addStationRow);
    connect(m_btnInsert, &QPushButton::clicked, this, [this]() {
        int r = m_table->currentRow();
        if (r < 0) r = m_table->rowCount();
        m_suppressSignals = true;
        StationInput st;
        st.pointId = QString("P%1").arg(r + 1).toStdString();
        m_cachedStations.insert(m_cachedStations.begin() + r, st);
        rebuildTable();
        m_suppressSignals = false;
        emit dataChanged(true);
    });
    connect(m_btnRemove, &QPushButton::clicked, this, &ObservationsWidget::removeSelectedStationRow);
    connect(m_btnCompute, &QPushButton::clicked, this, &ObservationsWidget::computeRequested);
    connect(btnImport, &QPushButton::clicked, this, &ObservationsWidget::importRequested);
    connect(btnTemplate, &QPushButton::clicked, this, &ObservationsWidget::exportTemplateRequested);
    connect(btnTestSample, &QPushButton::clicked, this, &ObservationsWidget::loadMandatoryTestRequested);
}

void ObservationsWidget::setCompactMode(bool compact) {
    m_table->setMinimumHeight(compact ? 220 : 280);
}

int ObservationsWidget::scrollPosition() const {
    return m_scrollArea && m_scrollArea->verticalScrollBar() ? m_scrollArea->verticalScrollBar()->value() : 0;
}

void ObservationsWidget::setScrollPosition(int pos) {
    if (m_scrollArea && m_scrollArea->verticalScrollBar()) {
        m_scrollArea->verticalScrollBar()->setValue(pos);
    }
}

void ObservationsWidget::loadFromProject(const SavedProject& project) {
    m_suppressSignals = true;
    const auto& c = project.config;

    m_projectName->setText(QString::fromStdString(c.projectName));
    m_location->setText(QString::fromStdString(c.location));
    m_date->setText(QString::fromStdString(c.computationDate));
    m_surveyor->setText(QString::fromStdString(c.surveyor));
    m_instrument->setText(QString::fromStdString(c.instrument));
    m_computedBy->setText(QString::fromStdString(c.computedBy));
    m_checkedBy->setText(QString::fromStdString(c.checkedBy));

    m_traverseType->setCurrentIndex(static_cast<int>(c.traverseType));
    m_angleType->setCurrentIndex(static_cast<int>(c.angleType));
    m_angleInputMode->setCurrentIndex(static_cast<int>(c.angleInputMode));
    m_angPrecMode->setCurrentIndex(static_cast<int>(c.angularPrecisionMode));
    m_obsDir->setCurrentIndex(static_cast<int>(c.obsDirection));
    m_travDir->setCurrentIndex(static_cast<int>(c.traverseDirection));
    m_adjMethod->setCurrentIndex(static_cast<int>(c.adjustmentMethod));
    m_distUnit->setCurrentIndex(static_cast<int>(c.distanceUnit));
    m_decimals->setCurrentIndex(std::clamp(c.decimalPlaces - 3, 0, 5));

    m_initBDeg->setText(QString::number(c.initBearingDeg));
    m_initBMin->setText(QString::number(c.initBearingMin));
    m_initBSec->setText(QString::number(c.initBearingSec, 'g', 10));
    m_initBDD->setText(QString::number(c.initBearingDecimalDeg, 'f', 8));
    m_initE->setText(QString::number(c.initEasting, 'f', c.decimalPlaces));
    m_initN->setText(QString::number(c.initNorthing, 'f', c.decimalPlaces));
    m_initZ->setText(c.hasInitElevation ? QString::number(c.initElevation, 'f', c.decimalPlaces) : "");

    m_endE->setText(QString::number(c.endEasting, 'f', c.decimalPlaces));
    m_endN->setText(QString::number(c.endNorthing, 'f', c.decimalPlaces));
    m_hasEndBearing->setChecked(c.hasClosingBearing);
    m_endBDeg->setText(QString::number(c.endBearingDeg));
    m_endBMin->setText(QString::number(c.endBearingMin));
    m_endBSec->setText(QString::number(c.endBearingSec, 'g', 10));
    m_endBDD->setText(QString::number(c.endBearingDecimalDeg, 'f', 8));

    m_angConstA->setText(QString::number(c.angularConstantA, 'g', 8));
    m_legacyMaxSec->setText(QString::number(c.maxAngularMisclosureSec, 'g', 8));
    m_minRelPrec->setText(QString::number(c.minRelativePrecision, 'g', 8));
    m_coordTol->setText(QString::number(c.coordClosureTol, 'g', 8));

    m_cachedStations = project.stations;
    refreshInitBearingVisibility();
    rebuildTable();
    m_suppressSignals = false;
}

void ObservationsWidget::writeToProject(SavedProject& project) const {
    auto& c = project.config;
    c.projectName = m_projectName->text().toStdString();
    c.location = m_location->text().toStdString();
    c.computationDate = m_date->text().toStdString();
    c.surveyor = m_surveyor->text().toStdString();
    c.instrument = m_instrument->text().toStdString();
    c.computedBy = m_computedBy->text().toStdString();
    c.checkedBy = m_checkedBy->text().toStdString();

    c.traverseType = static_cast<TraverseType>(m_traverseType->currentIndex());
    c.angleType = static_cast<AngleType>(m_angleType->currentIndex());
    c.angleInputMode = static_cast<AngleInputMode>(m_angleInputMode->currentIndex());
    c.angularPrecisionMode = static_cast<AngularPrecisionMode>(m_angPrecMode->currentIndex());
    c.obsDirection = static_cast<ObsDirection>(m_obsDir->currentIndex());
    c.traverseDirection = static_cast<TraverseDirection>(m_travDir->currentIndex());
    c.adjustmentMethod = static_cast<AdjustmentMethod>(m_adjMethod->currentIndex());
    c.distanceUnit = static_cast<DistanceUnit>(m_distUnit->currentIndex());
    c.decimalPlaces = m_decimals->currentIndex() + 3;

    c.hasInitBearing = true;
    c.initBearingDeg = m_initBDeg->text().trimmed().toInt();
    c.initBearingMin = m_initBMin->text().trimmed().toInt();
    c.initBearingSec = m_initBSec->text().trimmed().toDouble();
    c.initBearingDecimalDeg = m_initBDD->text().trimmed().toDouble();
    if (c.angleInputMode == AngleInputMode::DMS) {
        c.initBearingDecimalDeg = dmsToDecimal(c.initBearingDeg, c.initBearingMin, c.initBearingSec, 1);
    }
    c.initEasting = m_initE->text().trimmed().toDouble();
    c.initNorthing = m_initN->text().trimmed().toDouble();
    QString iz = m_initZ->text().trimmed();
    c.hasInitElevation = !iz.isEmpty();
    c.initElevation = iz.isEmpty() ? 0.0 : iz.toDouble();

    c.hasClosingCoords = (c.traverseType == TraverseType::Link);
    c.endEasting = m_endE->text().trimmed().toDouble();
    c.endNorthing = m_endN->text().trimmed().toDouble();
    c.hasClosingBearing = m_hasEndBearing->isChecked();
    c.endBearingDeg = m_endBDeg->text().trimmed().toInt();
    c.endBearingMin = m_endBMin->text().trimmed().toInt();
    c.endBearingSec = m_endBSec->text().trimmed().toDouble();
    c.endBearingDecimalDeg = m_endBDD->text().trimmed().toDouble();
    if (c.angleInputMode == AngleInputMode::DMS) {
        c.endBearingDecimalDeg = dmsToDecimal(c.endBearingDeg, c.endBearingMin, c.endBearingSec, 1);
    }

    c.angularConstantA = m_angConstA->text().trimmed().toDouble();
    c.maxAngularMisclosureSec = m_legacyMaxSec->text().trimmed().toDouble();
    c.minRelativePrecision = m_minRelPrec->text().trimmed().toDouble();
    c.coordClosureTol = m_coordTol->text().trimmed().toDouble();

    project.stations.clear();
    for (int r = 0; r < m_table->rowCount(); ++r) {
        project.stations.push_back(rowToStation(r));
    }
}

void ObservationsWidget::refreshInitBearingVisibility() {
    bool isLink = (m_traverseType->currentIndex() == static_cast<int>(TraverseType::Link));
    bool isDD = (m_angleInputMode->currentIndex() == static_cast<int>(AngleInputMode::DecimalDegrees));
    bool isDirect = (m_angleType->currentIndex() == static_cast<int>(AngleType::Bearing) ||
                     m_angleType->currentIndex() == static_cast<int>(AngleType::Azimuth));

    m_linkGroup->setVisible(isLink);
    m_initBDeg->setVisible(!isDD);
    m_initBMin->setVisible(!isDD);
    m_initBSec->setVisible(!isDD);
    m_initBDD->setVisible(isDD);
    m_initBDeg->setEnabled(!isDirect);
    m_initBMin->setEnabled(!isDirect);
    m_initBSec->setEnabled(!isDirect);
    m_initBDD->setEnabled(!isDirect);

    bool useEndB = m_hasEndBearing->isChecked() && !isDirect;
    m_endBDeg->setVisible(!isDD);
    m_endBMin->setVisible(!isDD);
    m_endBSec->setVisible(!isDD);
    m_endBDD->setVisible(isDD);
    m_endBDeg->setEnabled(useEndB);
    m_endBMin->setEnabled(useEndB);
    m_endBSec->setEnabled(useEndB);
    m_endBDD->setEnabled(useEndB);
}

void ObservationsWidget::rebuildTable() {
    m_table->setRowCount(0);
    QString u = (m_distUnit->currentIndex() == 0) ? "m" : "ft";
    m_table->setHorizontalHeaderLabels({
        "S.N", "Point ID", "Station",
        "Deg (°)", "Min (')", "Sec (\")", "Dir (R/L)",
        "Angle / Bearing (DD or DMS)",
        QString("Distance (%1)").arg(u), "Elevation (Opt.)", "Remarks"
    });

    m_table->setRowCount(static_cast<int>(m_cachedStations.size()));
    for (int r = 0; r < static_cast<int>(m_cachedStations.size()); ++r) {
        applyStationToRow(r, m_cachedStations[r]);
    }
    updateColumnVisibility();
}

void ObservationsWidget::updateColumnVisibility() {
    bool isDD = (m_angleInputMode->currentIndex() == static_cast<int>(AngleInputMode::DecimalDegrees));
    bool isDefl = (m_angleType->currentIndex() == static_cast<int>(AngleType::Deflection));
    bool isDirect = (m_angleType->currentIndex() == static_cast<int>(AngleType::Bearing) ||
                     m_angleType->currentIndex() == static_cast<int>(AngleType::Azimuth));

    m_table->setColumnHidden(3, isDD || isDirect);
    m_table->setColumnHidden(4, isDD || isDirect);
    m_table->setColumnHidden(5, isDD || isDirect);
    m_table->setColumnHidden(6, isDD || !isDefl);
    m_table->setColumnHidden(7, !(isDD || isDirect));

    m_table->setColumnWidth(0, 45);
    m_table->setColumnWidth(1, 70);
    m_table->setColumnWidth(2, 90);
    m_table->setColumnWidth(3, 68);
    m_table->setColumnWidth(4, 64);
    m_table->setColumnWidth(5, 78);
    m_table->setColumnWidth(6, 72);
    m_table->setColumnWidth(7, 150);
    m_table->setColumnWidth(8, 105);
    m_table->setColumnWidth(9, 105);
}

void ObservationsWidget::applyStationToRow(int row, const StationInput& st) {
    auto setCell = [&](int col, const QString& text, bool readOnly = false) {
        auto* item = new QTableWidgetItem(text);
        if (readOnly) {
            item->setFlags(item->flags() & ~Qt::ItemIsEditable);
            item->setTextAlignment(Qt::AlignCenter);
        }
        item->setData(Qt::UserRole, text);
        m_table->setItem(row, col, item);
    };

    setCell(0, QString::number(row + 1), true);
    setCell(1, QString::fromStdString(st.pointId));
    setCell(2, QString::fromStdString(st.stationName));
    setCell(3, QString::number(st.angleDeg));
    setCell(4, QString::number(st.angleMin));
    setCell(5, QString::number(st.angleSec, 'g', 10));
    setCell(6, st.deflectionDir >= 0 ? "R" : "L");

    bool isDirect = (m_angleType->currentIndex() == static_cast<int>(AngleType::Bearing) ||
                     m_angleType->currentIndex() == static_cast<int>(AngleType::Azimuth));
    QString ddOrFull = (isDirect && !st.rawAngleText.empty())
        ? QString::fromStdString(st.rawAngleText)
        : QString::number(st.angleDecimalDeg, 'f', 8);
    setCell(7, ddOrFull);
    setCell(8, st.hasDistance ? QString::number(st.distance, 'g', 12) : "");
    setCell(9, st.hasElevation ? QString::number(st.elevation, 'g', 12) : "");
    setCell(10, QString::fromStdString(st.remarks));
}

StationInput ObservationsWidget::rowToStation(int row) const {
    StationInput st;
    auto txt = [&](int col) -> QString {
        auto* it = m_table->item(row, col);
        return it ? it->text().trimmed() : QString();
    };
    st.pointId = txt(1).toStdString();
    st.stationName = txt(2).toStdString();

    bool isDD = (m_angleInputMode->currentIndex() == static_cast<int>(AngleInputMode::DecimalDegrees));
    bool isDefl = (m_angleType->currentIndex() == static_cast<int>(AngleType::Deflection));
    bool isDirect = (m_angleType->currentIndex() == static_cast<int>(AngleType::Bearing) ||
                     m_angleType->currentIndex() == static_cast<int>(AngleType::Azimuth));

    if (isDD || isDirect) {
        QString raw = txt(7);
        st.rawAngleText = raw.toStdString();
        if (raw.isEmpty()) {
            st.hasAngle = false;
        } else {
            ParsedAngle pa = parseAngleString(raw.toStdString());
            if (pa.valid) {
                st.hasAngle = true;
                st.angleDecimalDeg = pa.decimalDeg;
                st.angleDeg = pa.deg;
                st.angleMin = pa.min;
                st.angleSec = pa.sec;
                st.deflectionDir = pa.hasDeflectionDir ? pa.deflectionDir : (pa.decimalDeg < 0 ? -1 : 1);
            } else {
                st.hasAngle = true;
                bool okD = false;
                double v = raw.toDouble(&okD);
                st.angleDecimalDeg = okD ? v : std::numeric_limits<double>::quiet_NaN();
            }
        }
    } else {
        QString dStr = txt(3), mStr = txt(4), sStr = txt(5), dirStr = txt(6).toUpper();
        if (dStr.isEmpty() && mStr.isEmpty() && sStr.isEmpty()) {
            st.hasAngle = false;
        } else {
            bool okD = false, okM = true, okS = true;
            int d = dStr.toInt(&okD);
            int m = mStr.isEmpty() ? 0 : mStr.toInt(&okM);
            double s = sStr.isEmpty() ? 0.0 : sStr.toDouble(&okS);
            st.hasAngle = true;
            st.angleDeg = okD ? d : -1;
            st.angleMin = okM ? m : -1;
            st.angleSec = okS ? s : -1.0;
            st.deflectionDir = (dirStr.startsWith('L') || dirStr.startsWith('-')) ? -1 : 1;
            if (okD && okM && okS) {
                st.angleDecimalDeg = dmsToDecimal(d, m, s, isDefl ? st.deflectionDir : 1);
            }
        }
    }

    QString distStr = txt(8);
    if (distStr.isEmpty()) {
        st.hasDistance = false;
    } else {
        bool okDist = false;
        double dist = distStr.toDouble(&okDist);
        st.hasDistance = true;
        st.distance = okDist ? dist : -1.0;
    }

    QString elevStr = txt(9);
    if (elevStr.isEmpty()) {
        st.hasElevation = false;
    } else {
        bool okZ = false;
        double z = elevStr.toDouble(&okZ);
        st.hasElevation = okZ;
        st.elevation = okZ ? z : 0.0;
    }
    st.remarks = txt(10).toStdString();
    return st;
}

void ObservationsWidget::addStationRow() {
    m_suppressSignals = true;
    int idx = m_table->rowCount();
    StationInput st;
    st.pointId = QString("P%1").arg(idx + 1).toStdString();
    st.hasAngle = true;
    st.hasDistance = true;
    m_table->insertRow(idx);
    applyStationToRow(idx, st);
    m_suppressSignals = false;
    emit dataChanged(true);
}

void ObservationsWidget::removeSelectedStationRow() {
    int r = m_table->currentRow();
    if (r < 0) r = m_table->rowCount() - 1;
    if (r < 0 || m_table->rowCount() <= 1) return;
    m_suppressSignals = true;
    m_table->removeRow(r);
    for (int i = 0; i < m_table->rowCount(); ++i) {
        if (auto* it = m_table->item(i, 0)) it->setText(QString::number(i + 1));
    }
    m_suppressSignals = false;
    emit dataChanged(true);
}

void ObservationsWidget::onConfigFieldEdited() {
    if (m_suppressSignals) return;
    emit dataChanged(true);
}

void ObservationsWidget::onModeChanged() {
    if (m_suppressSignals) return;
    m_suppressSignals = true;
    // Sync cached stations before rebuilding headers/visibility
    m_cachedStations.clear();
    for (int r = 0; r < m_table->rowCount(); ++r) {
        m_cachedStations.push_back(rowToStation(r));
    }
    refreshInitBearingVisibility();
    updateColumnVisibility();
    QString u = (m_distUnit->currentIndex() == 0) ? "m" : "ft";
    if (auto* hdr = m_table->horizontalHeaderItem(8)) hdr->setText(QString("Distance (%1)").arg(u));
    m_suppressSignals = false;
    emit dataChanged(true);
}

void ObservationsWidget::onTableItemChanged(QTableWidgetItem* item) {
    if (m_suppressSignals || !item || item->column() == 0) return;
    QString oldVal = item->data(Qt::UserRole).toString();
    QString newVal = item->text();
    if (oldVal == newVal) return;
    item->setData(Qt::UserRole, newVal);

    if (m_undoStack) {
        m_undoStack->push(new StationCellEditCommand(
            m_table, item->row(), item->column(), oldVal, newVal,
            &m_suppressSignals, [this]() { emit dataChanged(true); }
        ));
    }
    emit dataChanged(true);
}

void ObservationsWidget::updateResultSummary(const TraverseResult& r) {
    if (!r.hasComputation) {
        m_summaryLabel->setText("Ready. Click 'Compute Traverse' or edit observations.");
        return;
    }
    if (!r.isValid) {
        m_summaryLabel->setText(QString("Error: %1").arg(QString::fromStdString(r.errorMessage)));
        m_summaryLabel->setStyleSheet("padding: 8px; border-radius: 6px; font-weight: 600; background: #fee2e2; color: #991b1b;");
        return;
    }
    const int p = r.decimalPlaces;
    const QString u = UnitConverter::unitSymbol(r.distanceUnit);
    const QString a = UnitConverter::areaUnitSymbol(r.distanceUnit);
    QString precStr = (r.traverseType == TraverseType::Open)
        ? "Open"
        : (r.isExactClosure ? "Exact" : QString("1:%1").arg(qRound(r.relativePrecisionDenom)));

    m_summaryLabel->setText(QString(
        "Angular Misclosure: %1\"  |  Perimeter: %2 %3  |  Linear Misclosure: %4 %3  |  "
        "Precision: %5  |  Closing Line: %6 (%7 %3)  |  Area: %8 %9 (%10 ha)")
        .arg(r.angularMisclosureSec, 0, 'f', 2)
        .arg(r.totalDistance, 0, 'f', p)
        .arg(u)
        .arg(r.linearMisclosure, 0, 'f', 4)
        .arg(precStr)
        .arg(QString::fromStdString(r.closingLineBearingDms))
        .arg(r.closingLineDistance, 0, 'f', 4)
        .arg(r.areaSqUnits, 0, 'f', 3)
        .arg(a)
        .arg(r.areaHectares, 0, 'f', 5));

    bool hasFail = false;
    for (const auto& c : r.selfChecks) {
        if (c.status == CheckStatus::Fail) { hasFail = true; break; }
    }
    if (hasFail) {
        m_summaryLabel->setStyleSheet("padding: 8px; border-radius: 6px; font-weight: 600; background: #fef3c7; color: #92400e;");
    } else {
        m_summaryLabel->setStyleSheet("padding: 8px; border-radius: 6px; font-weight: 600; background: #dcfce7; color: #166534;");
    }
}

} // namespace traverse
