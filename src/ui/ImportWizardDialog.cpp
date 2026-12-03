#include "ImportWizardDialog.h"
#include "../core/AngleUtils.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QScroller>
#include <QVBoxLayout>

namespace traverse {

ImportWizardDialog::ImportWizardDialog(
    const SpreadsheetWorkbook& workbook,
    AngleType angleType,
    AngleInputMode inputMode,
    QWidget* parent
) : QDialog(parent), m_workbook(workbook), m_angleType(angleType), m_inputMode(inputMode) {
    setWindowTitle("Import Traverse Data (XLSX / XLS / CSV)");
    resize(960, 620);

    auto* lay = new QVBoxLayout(this);
    lay->setSpacing(8);

    // Top controls: Sheet selector + Header row selector
    auto* top = new QHBoxLayout();
    top->addWidget(new QLabel("Sheet:"));
    m_sheetCombo = new QComboBox(this);
    for (const auto& sh : m_workbook.sheets) {
        m_sheetCombo->addItem(sh.name);
    }
    top->addWidget(m_sheetCombo);

    top->addSpacing(16);
    top->addWidget(new QLabel("Header Row (1-based, 0 = none):"));
    m_headerRowSpin = new QSpinBox(this);
    m_headerRowSpin->setRange(0, 100);
    top->addWidget(m_headerRowSpin);
    top->addStretch();
    lay->addLayout(top);

    // Manual Column Mapping Bar
    auto* mapScroll = new QScrollArea(this);
    mapScroll->setWidgetResizable(true);
    mapScroll->setMaximumHeight(82);
    m_mappingRowWidget = new QWidget(mapScroll);
    new QHBoxLayout(m_mappingRowWidget);
    mapScroll->setWidget(m_mappingRowWidget);
    lay->addWidget(new QLabel("Column Mapping (auto-detected — adjust any column dropdown manually):"));
    lay->addWidget(mapScroll);

    // Editable Preview Table
    lay->addWidget(new QLabel("Preview & Inline Validation (double-click any highlighted invalid cell to fix manually):"));
    m_previewTable = new QTableWidget(0, 8, this);
    m_previewTable->setHorizontalHeaderLabels({
        "Row", "Status", "Point ID", "Station", "Angle / Bearing", "Distance", "Elevation", "Remarks"
    });
    m_previewTable->horizontalHeader()->setStretchLastSection(true);
    QScroller::grabGesture(m_previewTable->viewport(), QScroller::LeftMouseButtonGesture);
    lay->addWidget(m_previewTable, 1);

    m_statusLabel = new QLabel(this);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setStyleSheet("font-weight: 600; padding: 6px;");
    lay->addWidget(m_statusLabel);

    auto* btnRow = new QHBoxLayout();
    auto* btnRevalidate = new QPushButton("Re-validate Edits", this);
    auto* btnImportValid = new QPushButton("Import Valid Rows", this);
    btnImportValid->setProperty("primary", true);
    auto* btnCancel = new QPushButton("Cancel", this);

    btnRow->addWidget(btnRevalidate);
    btnRow->addStretch();
    btnRow->addWidget(btnCancel);
    btnRow->addWidget(btnImportValid);
    lay->addLayout(btnRow);

    connect(m_sheetCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &ImportWizardDialog::onSheetChanged);
    connect(m_headerRowSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImportWizardDialog::onMappingOrHeaderChanged);
    connect(m_previewTable, &QTableWidget::itemChanged, this, &ImportWizardDialog::onPreviewCellEdited);
    connect(btnRevalidate, &QPushButton::clicked, this, [this]() {
        // Re-read current table rows into m_parsedRows and revalidate
        for (int r = 0; r < m_previewTable->rowCount() && r < m_parsedRows.size(); ++r) {
            onPreviewCellEdited(m_previewTable->item(r, 3));
        }
    });
    connect(btnImportValid, &QPushButton::clicked, this, &ImportWizardDialog::onImportValid);
    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);

    if (!m_workbook.sheets.isEmpty()) {
        onSheetChanged(0);
    }
}

void ImportWizardDialog::onSheetChanged(int idx) {
    if (idx < 0 || idx >= m_workbook.sheets.size()) return;
    m_suppress = true;
    int hdrIdx = SpreadsheetIo::detectHeaderRowIndex(m_workbook.sheets[idx]);
    m_headerRowSpin->setValue(hdrIdx + 1);
    buildMappingControls();
    m_suppress = false;
    reparsePreview();
}

void ImportWizardDialog::buildMappingControls() {
    int idx = m_sheetCombo->currentIndex();
    if (idx < 0 || idx >= m_workbook.sheets.size()) return;
    const auto& sh = m_workbook.sheets[idx];
    int hdrRow = m_headerRowSpin->value() - 1;
    auto autoRoles = SpreadsheetIo::autoDetectColumns(sh, hdrRow);

    auto* lay = qobject_cast<QHBoxLayout*>(m_mappingRowWidget->layout());
    while (QLayoutItem* child = lay->takeAt(0)) {
        if (child->widget()) child->widget()->deleteLater();
        delete child;
    }
    m_mappingCombos.clear();

    const QVector<ImportColumnRole> allRoles = {
        ImportColumnRole::Ignore, ImportColumnRole::PointId, ImportColumnRole::StationName,
        ImportColumnRole::AngleFull, ImportColumnRole::AngleDeg, ImportColumnRole::AngleMin,
        ImportColumnRole::AngleSec, ImportColumnRole::DeflectionDir,
        ImportColumnRole::Distance, ImportColumnRole::Elevation, ImportColumnRole::Remarks
    };

    for (int c = 0; c < autoRoles.size(); ++c) {
        auto* box = new QWidget(m_mappingRowWidget);
        auto* v = new QVBoxLayout(box);
        v->setContentsMargins(2, 2, 2, 2);
        v->setSpacing(2);
        QString colHdr = (hdrRow >= 0 && hdrRow < sh.rows.size() && c < sh.rows[hdrRow].size())
            ? sh.rows[hdrRow][c]
            : QString("Col %1").arg(c + 1);
        if (colHdr.trimmed().isEmpty()) colHdr = QString("Col %1").arg(c + 1);
        auto* lbl = new QLabel(colHdr, box);
        lbl->setStyleSheet("font-size: 11px; font-weight: 600;");
        auto* cb = new QComboBox(box);
        for (ImportColumnRole role : allRoles) {
            cb->addItem(SpreadsheetIo::roleDisplayName(role), static_cast<int>(role));
        }
        int selIdx = allRoles.indexOf(autoRoles[c]);
        cb->setCurrentIndex(selIdx >= 0 ? selIdx : 0);
        connect(cb, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &ImportWizardDialog::onMappingOrHeaderChanged);

        v->addWidget(lbl);
        v->addWidget(cb);
        lay->addWidget(box);
        m_mappingCombos.append(cb);
    }
    lay->addStretch();
}

void ImportWizardDialog::onMappingOrHeaderChanged() {
    if (m_suppress) return;
    reparsePreview();
}

void ImportWizardDialog::reparsePreview() {
    int idx = m_sheetCombo->currentIndex();
    if (idx < 0 || idx >= m_workbook.sheets.size()) return;

    QVector<ImportColumnRole> mapping;
    for (auto* cb : m_mappingCombos) {
        mapping.append(static_cast<ImportColumnRole>(cb->currentData().toInt()));
    }

    int startRow = m_headerRowSpin->value(); // 1-based header -> 0-based next row
    m_parsedRows = SpreadsheetIo::parseSheetRows(
        m_workbook.sheets[idx], startRow, mapping, m_angleType, m_inputMode);

    m_suppress = true;
    m_previewTable->setRowCount(m_parsedRows.size());
    int validCnt = 0, invalidCnt = 0;

    for (int r = 0; r < m_parsedRows.size(); ++r) {
        const auto& st = m_parsedRows[r];
        if (st.valid) ++validCnt; else ++invalidCnt;

        auto* rowIt = new QTableWidgetItem(QString::number(st.sourceRowIndex));
        rowIt->setFlags(rowIt->flags() & ~Qt::ItemIsEditable);
        auto* statusIt = new QTableWidgetItem(st.valid ? "Valid" : ("Invalid: " + st.errorReason));
        statusIt->setFlags(statusIt->flags() & ~Qt::ItemIsEditable);

        QString angDisp = !st.station.rawAngleText.empty()
            ? QString::fromStdString(st.station.rawAngleText)
            : (st.station.hasAngle ? QString::fromStdString(formatDms(st.station.angleDecimalDeg, false, m_angleType == AngleType::Deflection)) : "");

        m_previewTable->setItem(r, 0, rowIt);
        m_previewTable->setItem(r, 1, statusIt);
        m_previewTable->setItem(r, 2, new QTableWidgetItem(QString::fromStdString(st.station.pointId)));
        m_previewTable->setItem(r, 3, new QTableWidgetItem(QString::fromStdString(st.station.stationName)));
        m_previewTable->setItem(r, 4, new QTableWidgetItem(angDisp));
        m_previewTable->setItem(r, 5, new QTableWidgetItem(st.station.hasDistance ? QString::number(st.station.distance, 'g', 12) : ""));
        m_previewTable->setItem(r, 6, new QTableWidgetItem(st.station.hasElevation ? QString::number(st.station.elevation, 'g', 12) : ""));
        m_previewTable->setItem(r, 7, new QTableWidgetItem(QString::fromStdString(st.station.remarks)));

        updateRowVisuals(r, st);
    }
    m_previewTable->resizeColumnsToContents();
    m_suppress = false;

    m_statusLabel->setText(QString("Parsed %1 non-blank rows: %2 valid, %3 invalid (highlighted in red — edit inline or skip).")
        .arg(m_parsedRows.size()).arg(validCnt).arg(invalidCnt));
}

void ImportWizardDialog::updateRowVisuals(int row, const ImportedRowStatus& st) {
    QColor bg = st.valid ? QColor(220, 252, 231, 90) : QColor(254, 226, 226);
    QColor fg = st.valid ? palette().color(QPalette::Text) : QColor(153, 27, 27);
    for (int c = 0; c < m_previewTable->columnCount(); ++c) {
        if (auto* it = m_previewTable->item(row, c)) {
            it->setBackground(bg);
            it->setForeground(fg);
            if (!st.valid) it->setToolTip(st.errorReason);
            else it->setToolTip("");
        }
    }
}

void ImportWizardDialog::onPreviewCellEdited(QTableWidgetItem* item) {
    if (m_suppress || !item) return;
    int r = item->row();
    if (r < 0 || r >= m_parsedRows.size()) return;

    auto txt = [&](int c) -> QString {
        auto* it = m_previewTable->item(r, c);
        return it ? it->text().trimmed() : QString();
    };

    ImportedRowStatus& st = m_parsedRows[r];
    st.station.pointId = txt(2).toStdString();
    st.station.stationName = txt(3).toStdString();
    QString ang = txt(4);
    QString distStr = txt(5);
    QString elevStr = txt(6);
    st.station.remarks = txt(7).toStdString();

    QStringList errs;
    if (st.station.stationName.empty()) errs << "Missing station name";

    ParsedAngle pa = parseAngleString(ang.toStdString());
    if (!pa.valid) {
        errs << QString::fromStdString(pa.errorMessage);
        st.station.hasAngle = false;
    } else {
        st.station.hasAngle = true;
        st.station.rawAngleText = ang.toStdString();
        st.station.angleDeg = pa.deg;
        st.station.angleMin = pa.min;
        st.station.angleSec = pa.sec;
        st.station.angleDecimalDeg = pa.decimalDeg;
        st.station.deflectionDir = pa.hasDeflectionDir ? pa.deflectionDir : (pa.decimalDeg < 0 ? -1 : 1);
    }

    bool okD = false;
    double d = distStr.toDouble(&okD);
    if (!okD || !std::isfinite(d) || d <= 0.0) {
        errs << "Distance must be > 0";
        st.station.hasDistance = false;
    } else {
        st.station.hasDistance = true;
        st.station.distance = d;
    }

    if (elevStr.isEmpty()) {
        st.station.hasElevation = false;
    } else {
        bool okZ = false;
        double z = elevStr.toDouble(&okZ);
        if (!okZ || !std::isfinite(z)) {
            errs << "Invalid elevation";
        } else {
            st.station.hasElevation = true;
            st.station.elevation = z;
        }
    }

    st.valid = errs.isEmpty();
    st.errorReason = errs.join("; ");

    m_suppress = true;
    if (auto* sit = m_previewTable->item(r, 1)) {
        sit->setText(st.valid ? "Valid" : ("Invalid: " + st.errorReason));
    }
    updateRowVisuals(r, st);
    m_suppress = false;

    int validCnt = 0, invalidCnt = 0;
    for (const auto& pr : m_parsedRows) {
        if (pr.valid) ++validCnt; else ++invalidCnt;
    }
    m_statusLabel->setText(QString("Parsed %1 non-blank rows: %2 valid, %3 invalid.")
        .arg(m_parsedRows.size()).arg(validCnt).arg(invalidCnt));
}

void ImportWizardDialog::onImportValid() {
    m_importedStations.clear();
    for (const auto& pr : m_parsedRows) {
        if (pr.valid) {
            m_importedStations.push_back(pr.station);
        }
    }
    if (m_importedStations.empty()) {
        QMessageBox::warning(this, "No Valid Rows",
            "There are no valid rows to import. Fix highlighted rows or adjust column mapping.");
        return;
    }
    accept();
}

} // namespace traverse
