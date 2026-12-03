#include "ComparisonWidget.h"
#include "../core/TraverseEngine.h"
#include "../core/UnitConverter.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QScroller>
#include <QSplitter>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace traverse {

ComparisonWidget::ComparisonWidget(QWidget* parent) : QWidget(parent) {
    setupUi();
}

void ComparisonWidget::setupUi() {
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(10, 10, 10, 10);
    lay->setSpacing(8);

    auto* top = new QHBoxLayout();
    m_modeCombo = new QComboBox(this);
    m_modeCombo->addItems({
        "Legacy / Classic vs New / Advanced (Current Data)",
        "Bowditch Rule vs Transit Rule (Current Data)",
        "Whole-Second vs Decimal-Second Angle Adj. (Current Data)",
        "Current Project vs Saved Project"
    });
    m_secondProjCombo = new QComboBox(this);
    m_secondProjCombo->setVisible(false);
    auto* btnRun = new QPushButton("Compare Side-by-Side", this);
    btnRun->setProperty("primary", true);

    top->addWidget(new QLabel("Comparison Mode:"));
    top->addWidget(m_modeCombo, 1);
    top->addWidget(m_secondProjCombo, 1);
    top->addWidget(btnRun);
    lay->addLayout(top);

    m_noteLabel = new QLabel(this);
    m_noteLabel->setWordWrap(true);
    lay->addWidget(m_noteLabel);

    auto* splitter = new QSplitter(Qt::Vertical, this);

    m_summaryTable = new QTableWidget(0, 4, this);
    m_summaryTable->setHorizontalHeaderLabels({"Metric", "Left (A)", "Right (B)", "Difference (B - A)"});
    m_summaryTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_summaryTable->setAlternatingRowColors(true);
    m_summaryTable->horizontalHeader()->setStretchLastSection(true);
    QScroller::grabGesture(m_summaryTable->viewport(), QScroller::LeftMouseButtonGesture);

    m_stationTable = new QTableWidget(0, 7, this);
    m_stationTable->setHorizontalHeaderLabels({
        "Station", "Easting (A)", "Easting (B)", "Delta E (B-A)",
        "Northing (A)", "Northing (B)", "Delta N (B-A)"
    });
    m_stationTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_stationTable->setAlternatingRowColors(true);
    m_stationTable->horizontalHeader()->setStretchLastSection(true);
    QScroller::grabGesture(m_stationTable->viewport(), QScroller::LeftMouseButtonGesture);

    splitter->addWidget(m_summaryTable);
    splitter->addWidget(m_stationTable);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 2);
    lay->addWidget(splitter, 1);

    connect(m_modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        m_secondProjCombo->setVisible(idx == 3);
        runComparison();
    });
    connect(m_secondProjCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &ComparisonWidget::runComparison);
    connect(btnRun, &QPushButton::clicked, this, &ComparisonWidget::runComparison);
}

void ComparisonWidget::setContext(const SavedProject& currentProject, const QVector<SavedProject>& allProjects) {
    m_currentProject = currentProject;
    m_allProjects = allProjects;

    m_secondProjCombo->blockSignals(true);
    m_secondProjCombo->clear();
    for (const auto& p : m_allProjects) {
        m_secondProjCombo->addItem(QString::fromStdString(p.config.projectName), QString::fromStdString(p.config.id));
    }
    m_secondProjCombo->blockSignals(false);
    runComparison();
}

void ComparisonWidget::runComparison() {
    TraverseProjectConfig cfgA = m_currentProject.config;
    TraverseProjectConfig cfgB = m_currentProject.config;
    std::vector<StationInput> stnA = m_currentProject.stations;
    std::vector<StationInput> stnB = m_currentProject.stations;

    QString labelA = "A", labelB = "B";
    int mode = m_modeCombo->currentIndex();
    if (mode == 0) {
        cfgA.engineVersion = EngineVersion::Legacy;
        cfgB.engineVersion = EngineVersion::Advanced;
        labelA = "Legacy / Classic";
        labelB = "New / Advanced";
    } else if (mode == 1) {
        cfgA.adjustmentMethod = AdjustmentMethod::Bowditch;
        cfgB.adjustmentMethod = AdjustmentMethod::Transit;
        labelA = "Bowditch Rule";
        labelB = "Transit Rule";
    } else if (mode == 2) {
        cfgA.engineVersion = EngineVersion::Advanced;
        cfgB.engineVersion = EngineVersion::Advanced;
        cfgA.angularPrecisionMode = AngularPrecisionMode::WholeSeconds;
        cfgB.angularPrecisionMode = AngularPrecisionMode::DecimalSeconds;
        labelA = "Whole-Second Adj.";
        labelB = "Decimal-Second Adj.";
    } else {
        labelA = "Current: " + QString::fromStdString(cfgA.projectName);
        int idx = m_secondProjCombo->currentIndex();
        if (idx >= 0 && idx < m_allProjects.size()) {
            cfgB = m_allProjects[idx].config;
            stnB = m_allProjects[idx].stations;
            labelB = "Saved: " + QString::fromStdString(cfgB.projectName);
        }
    }

    TraverseResult resA = TraverseEngine::compute(cfgA, stnA);
    TraverseResult resB = TraverseEngine::compute(cfgB, stnB);

    m_summaryTable->setHorizontalHeaderLabels({"Metric", labelA, labelB, "Difference (B - A)"});
    m_stationTable->setHorizontalHeaderLabels({
        "Station", "Easting (" + labelA + ")", "Easting (" + labelB + ")", "Delta E",
        "Northing (" + labelA + ")", "Northing (" + labelB + ")", "Delta N"
    });

    if (!resA.isValid || !resB.isValid) {
        m_noteLabel->setText(QString("Comparison status: %1 (%2)  |  %3 (%4)")
            .arg(labelA, resA.isValid ? "Valid" : QString::fromStdString(resA.errorMessage),
                 labelB, resB.isValid ? "Valid" : QString::fromStdString(resB.errorMessage)));
    } else {
        m_noteLabel->setText(QString("Comparing %1 vs %2").arg(labelA, labelB));
    }

    struct MetricRow { QString name, a, b, diff; };
    QVector<MetricRow> rows;
    auto fmtD = [](double a, double b, int dec, const QString& unit = "") {
        return QString("%1%2").arg((b - a >= 0 ? "+" : "")).arg(b - a, 0, 'f', dec) + unit;
    };

    if (resA.isValid && resB.isValid) {
        int p = std::max(resA.decimalPlaces, resB.decimalPlaces);
        QString u = UnitConverter::unitSymbol(resA.distanceUnit);
        rows.append({"Angular Misclosure (\")",
            QString::number(resA.angularMisclosureSec, 'f', 2),
            QString::number(resB.angularMisclosureSec, 'f', 2),
            fmtD(resA.angularMisclosureSec, resB.angularMisclosureSec, 3, "\"")});
        rows.append({"Total Distance (" + u + ")",
            QString::number(resA.totalDistance, 'f', p),
            QString::number(resB.totalDistance, 'f', p),
            fmtD(resA.totalDistance, resB.totalDistance, p, " " + u)});
        rows.append({"Linear Misclosure (" + u + ")",
            QString::number(resA.linearMisclosure, 'f', 5),
            QString::number(resB.linearMisclosure, 'f', 5),
            fmtD(resA.linearMisclosure, resB.linearMisclosure, 5, " " + u)});
        rows.append({"Relative Precision (1:N)",
            resA.isExactClosure ? "Exact" : QString("1:%1").arg(qRound(resA.relativePrecisionDenom)),
            resB.isExactClosure ? "Exact" : QString("1:%1").arg(qRound(resB.relativePrecisionDenom)),
            fmtD(resA.relativePrecisionDenom, resB.relativePrecisionDenom, 1)});
        rows.append({"Area (m\xC2\xB2)",
            QString::number(resA.areaSqM, 'f', 4),
            QString::number(resB.areaSqM, 'f', 4),
            fmtD(resA.areaSqM, resB.areaSqM, 4, " m\xC2\xB2")});
        rows.append({"Area (ha)",
            QString::number(resA.areaHectares, 'f', 6),
            QString::number(resB.areaHectares, 'f', 6),
            fmtD(resA.areaHectares, resB.areaHectares, 6, " ha")});
    } else {
        rows.append({"Validity",
            resA.isValid ? "Valid" : QString::fromStdString(resA.errorMessage),
            resB.isValid ? "Valid" : QString::fromStdString(resB.errorMessage),
            "N/A"});
    }

    m_summaryTable->setRowCount(rows.size());
    for (int r = 0; r < rows.size(); ++r) {
        m_summaryTable->setItem(r, 0, new QTableWidgetItem(rows[r].name));
        m_summaryTable->setItem(r, 1, new QTableWidgetItem(rows[r].a));
        m_summaryTable->setItem(r, 2, new QTableWidgetItem(rows[r].b));
        m_summaryTable->setItem(r, 3, new QTableWidgetItem(rows[r].diff));
    }
    m_summaryTable->resizeColumnsToContents();

    m_stationTable->setRowCount(0);
    if (resA.isValid && resB.isValid) {
        int count = std::min(resA.stations.size(), resB.stations.size());
        int p = std::max(resA.decimalPlaces, resB.decimalPlaces);
        m_stationTable->setRowCount(count);
        for (int i = 0; i < count; ++i) {
            const auto& sa = resA.stations[i];
            const auto& sb = resB.stations[i];
            m_stationTable->setItem(i, 0, new QTableWidgetItem(QString::fromStdString(sa.stationName)));
            m_stationTable->setItem(i, 1, new QTableWidgetItem(QString::number(sa.eastingRaw, 'f', p)));
            m_stationTable->setItem(i, 2, new QTableWidgetItem(QString::number(sb.eastingRaw, 'f', p)));
            m_stationTable->setItem(i, 3, new QTableWidgetItem(fmtD(sa.eastingRaw, sb.eastingRaw, 6)));
            m_stationTable->setItem(i, 4, new QTableWidgetItem(QString::number(sa.northingRaw, 'f', p)));
            m_stationTable->setItem(i, 5, new QTableWidgetItem(QString::number(sb.northingRaw, 'f', p)));
            m_stationTable->setItem(i, 6, new QTableWidgetItem(fmtD(sa.northingRaw, sb.northingRaw, 6)));
        }
        m_stationTable->resizeColumnsToContents();
    }
}

} // namespace traverse
