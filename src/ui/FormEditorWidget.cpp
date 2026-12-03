#include "FormEditorWidget.h"
#include "../core/UnitConverter.h"

#include <QApplication>
#include <QClipboard>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QScrollBar>
#include <QScroller>
#include <QVBoxLayout>

namespace traverse {

namespace {
class FormCellUndoCommand : public QUndoCommand {
public:
    FormCellUndoCommand(QTableWidget* tbl, int row, int col,
                        const QString& oldVal, const QString& newVal,
                        bool* suppress, std::function<void()> onDone)
        : m_tbl(tbl), m_row(row), m_col(col), m_old(oldVal), m_new(newVal),
          m_suppress(suppress), m_onDone(std::move(onDone)), m_first(true) {
        setText(QString("Form Edit R%1C%2").arg(row + 1).arg(col + 1));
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

FormEditorWidget::FormEditorWidget(QUndoStack* undoStack, QWidget* parent)
    : QWidget(parent), m_undoStack(undoStack) {
    setupUi();
}

void FormEditorWidget::setupUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(8);

    // Toolbar
    auto* bar = new QHBoxLayout();
    bar->setSpacing(6);
    auto* btnAddRow = new QPushButton("+ Add Row", this);
    auto* btnRemRow = new QPushButton("Remove Row", this);
    auto* btnToggleLock = new QPushButton("Lock/Unlock Cell", this);
    m_chkLockCalc = new QCheckBox("Lock Calculated Cells", this);
    m_chkLockCalc->setChecked(true);
    auto* btnCopy = new QPushButton("Copy", this);
    auto* btnPaste = new QPushButton("Paste", this);
    auto* btnReset = new QPushButton("Reset Overrides", this);

    m_pageSizeCombo = new QComboBox(this);
    m_pageSizeCombo->addItems({"A4", "A3"});
    m_orientCombo = new QComboBox(this);
    m_orientCombo->addItems({"Landscape", "Portrait"});

    auto* btnPdf = new QPushButton("Export PDF", this);
    btnPdf->setProperty("primary", true);
    auto* btnPrint = new QPushButton("Print", this);
    auto* btnXlsx = new QPushButton("Export Form XLSX", this);

#ifdef Q_OS_ANDROID
    btnPrint->setVisible(false);
#endif

    bar->addWidget(btnAddRow);
    bar->addWidget(btnRemRow);
    bar->addWidget(btnToggleLock);
    bar->addWidget(m_chkLockCalc);
    bar->addWidget(btnCopy);
    bar->addWidget(btnPaste);
    bar->addWidget(btnReset);
    bar->addStretch();
    bar->addWidget(new QLabel("Page:"));
    bar->addWidget(m_pageSizeCombo);
    bar->addWidget(m_orientCombo);
    bar->addWidget(btnPdf);
    bar->addWidget(btnPrint);
    bar->addWidget(btnXlsx);
    root->addLayout(bar);

    // Editable Header Block
    auto* hdrGroup = new QGroupBox("Editable Form Header & Project Info", this);
    auto* hdrGrid = new QGridLayout(hdrGroup);
    hdrGrid->setSpacing(6);
    m_headerOrg = new QLineEdit(hdrGroup);
    m_headerSub = new QLineEdit(hdrGroup);
    m_formTitle = new QLineEdit(hdrGroup);
    m_topNote = new QLineEdit(hdrGroup);
    m_metaLine = new QLabel(hdrGroup);
    m_metaLine->setWordWrap(true);

    hdrGrid->addWidget(new QLabel("Organization / Header:"), 0, 0);
    hdrGrid->addWidget(m_headerOrg, 0, 1);
    hdrGrid->addWidget(new QLabel("Subtitle:"), 0, 2);
    hdrGrid->addWidget(m_headerSub, 0, 3);
    hdrGrid->addWidget(new QLabel("Form Title:"), 1, 0);
    hdrGrid->addWidget(m_formTitle, 1, 1);
    hdrGrid->addWidget(new QLabel("Top-Right Note:"), 1, 2);
    hdrGrid->addWidget(m_topNote, 1, 3);
    hdrGrid->addWidget(m_metaLine, 2, 0, 1, 4);
    root->addWidget(hdrGroup);

    // Editable Form Table (18 columns)
    m_table = new QTableWidget(0, 18, this);
    m_table->setAlternatingRowColors(true);
    m_table->setSelectionMode(QAbstractItemView::ContiguousSelection);
    QScroller::grabGesture(m_table->viewport(), QScroller::LeftMouseButtonGesture);
    root->addWidget(m_table, 1);

    // Editable Footer Block
    auto* ftrRow = new QHBoxLayout();
    m_footerLeft = new QLineEdit(this);
    m_footerRight = new QLineEdit(this);
    ftrRow->addWidget(new QLabel("Footer Left:"));
    ftrRow->addWidget(m_footerLeft);
    ftrRow->addSpacing(16);
    ftrRow->addWidget(new QLabel("Footer Right:"));
    ftrRow->addWidget(m_footerRight);
    root->addLayout(ftrRow);

    connect(m_topNote, &QLineEdit::textChanged, this, &FormEditorWidget::onHeaderFooterChanged);
    connect(m_headerOrg, &QLineEdit::textChanged, this, &FormEditorWidget::onHeaderFooterChanged);
    connect(m_headerSub, &QLineEdit::textChanged, this, &FormEditorWidget::onHeaderFooterChanged);
    connect(m_formTitle, &QLineEdit::textChanged, this, &FormEditorWidget::onHeaderFooterChanged);
    connect(m_footerLeft, &QLineEdit::textChanged, this, &FormEditorWidget::onHeaderFooterChanged);
    connect(m_footerRight, &QLineEdit::textChanged, this, &FormEditorWidget::onHeaderFooterChanged);
    connect(m_pageSizeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &FormEditorWidget::onHeaderFooterChanged);
    connect(m_orientCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &FormEditorWidget::onHeaderFooterChanged);

    connect(m_table, &QTableWidget::itemChanged, this, &FormEditorWidget::onTableItemChanged);
    connect(btnAddRow, &QPushButton::clicked, this, &FormEditorWidget::onAddRow);
    connect(btnRemRow, &QPushButton::clicked, this, &FormEditorWidget::onRemoveRow);
    connect(btnToggleLock, &QPushButton::clicked, this, &FormEditorWidget::onToggleLockSelectedCell);
    connect(m_chkLockCalc, &QCheckBox::toggled, this, &FormEditorWidget::onLockCalculatedToggled);
    connect(btnCopy, &QPushButton::clicked, this, &FormEditorWidget::copySelection);
    connect(btnPaste, &QPushButton::clicked, this, &FormEditorWidget::pasteSelection);
    connect(btnReset, &QPushButton::clicked, this, &FormEditorWidget::onResetOverrides);
    connect(btnPdf, &QPushButton::clicked, this, &FormEditorWidget::exportPdfRequested);
    connect(btnPrint, &QPushButton::clicked, this, &FormEditorWidget::printRequested);
    connect(btnXlsx, &QPushButton::clicked, this, &FormEditorWidget::exportXlsxFormRequested);
}

bool FormEditorWidget::isCalculatedColumn(int col) {
    // 0:SN, 3:AngCorr, 4:AdjAngle, 5:Line, 6:Bearing, 8:Lat, 9:LatCorr, 10:AdjLat,
    // 11:Dep, 12:DepCorr, 13:AdjDep, 14:Easting, 15:Northing
    return col == 0 || col == 3 || col == 4 || col == 5 || col == 6 ||
           col == 8 || col == 9 || col == 10 || col == 11 || col == 12 ||
           col == 13 || col == 14 || col == 15;
}

bool FormEditorWidget::isCellLocked(int row, int col) const {
    if (col == 0) return true;
    QString key = QString("%1:%2").arg(row).arg(col);
    if (m_project.formState.lockedCells.contains(key)) return true;
    if (m_chkLockCalc->isChecked() && isCalculatedColumn(col)) return true;
    return false;
}

void FormEditorWidget::setData(const SavedProject& project, const TraverseResult& result) {
    m_suppress = true;
    m_project = project;
    m_result = result;

    m_topNote->setText(project.formState.topRightNote);
    m_headerOrg->setText(project.formState.headerOrg);
    m_headerSub->setText(project.formState.headerSub);
    m_formTitle->setText(project.formState.formTitle);
    m_footerLeft->setText(project.formState.footerLeft.isEmpty()
        ? QString("Checked By: %1").arg(QString::fromStdString(project.config.checkedBy))
        : project.formState.footerLeft);
    m_footerRight->setText(project.formState.footerRight);
    m_chkLockCalc->setChecked(project.formState.lockCalculatedCells);

    m_metaLine->setText(QString(
        "<b>Project:</b> %1 &nbsp;|&nbsp; <b>Location:</b> %2 &nbsp;|&nbsp; "
        "<b>Date:</b> %3 &nbsp;|&nbsp; <b>Surveyor:</b> %4 &nbsp;|&nbsp; <b>Instrument:</b> %5")
        .arg(QString::fromStdString(project.config.projectName).toHtmlEscaped(),
             QString::fromStdString(project.config.location).toHtmlEscaped(),
             QString::fromStdString(project.config.computationDate).toHtmlEscaped(),
             QString::fromStdString(project.config.surveyor).toHtmlEscaped(),
             QString::fromStdString(project.config.instrument).toHtmlEscaped()));

    populateTable();
    m_suppress = false;
}

QStringList FormEditorWidget::currentHeaders() const {
    QString u = UnitConverter::unitSymbol(m_result.hasComputation ? m_result.distanceUnit : m_project.config.distanceUnit);
    return {
        "S.N", "Station", "Observed Angle", "Ang. Corr.", "Adjusted Angle",
        "Line", "Bearing (DMS)", QString("Distance (%1)").arg(u),
        QString("Lat dN (%1)").arg(u), "Lat. Corr.", QString("Adj. dN (%1)").arg(u),
        QString("Dep dE (%1)").arg(u), "Dep. Corr.", QString("Adj. dE (%1)").arg(u),
        QString("Easting (%1)").arg(u), QString("Northing (%1)").arg(u),
        QString("Elev (%1)").arg(u), "Remarks"
    };
}

void FormEditorWidget::populateTable() {
    m_table->setRowCount(0);
    m_table->setHorizontalHeaderLabels(currentHeaders());

    const int p = m_result.hasComputation ? m_result.decimalPlaces : m_project.config.decimalPlaces;
    auto fmtS = [p](double v) {
        return (v >= 0 ? "+" : "") + QString::number(v, 'f', p);
    };

    QVector<QStringList> baseRows;
    if (m_result.isValid) {
        for (const auto& st : m_result.stations) {
            baseRows.append({
                QString::number(st.index + 1),
                QString::fromStdString(st.stationName),
                QString::fromStdString(st.obsAngleDms),
                QString::fromStdString(st.angleCorrectionText),
                QString::fromStdString(st.corrAngleDms),
                QString::fromStdString(st.lineName),
                QString::fromStdString(st.bearingDms),
                QString::number(st.distance, 'f', p),
                fmtS(st.deltaNRaw),
                fmtS(st.corrNRaw),
                fmtS(st.dispAdjDeltaN),
                fmtS(st.deltaERaw),
                fmtS(st.corrERaw),
                fmtS(st.dispAdjDeltaE),
                QString::number(st.dispEasting, 'f', p),
                QString::number(st.dispNorthing, 'f', p),
                st.hasElevation ? QString::number(st.elevation, 'f', p) : "",
                QString::fromStdString(st.remarks)
            });
        }
        // Closing station row
        const auto& first = m_result.stations.front();
        QString closeName = (m_result.traverseType == TraverseType::ClosedLoop)
            ? QString::fromStdString(first.stationName)
            : (m_result.traverseType == TraverseType::Link ? "END" : "FINAL");
        baseRows.append({
            QString::number(m_result.stations.size() + 1),
            closeName,
            "", "", "", "", "", "", "", "", "", "", "", "",
            QString::number(m_result.dispClosingEasting, 'f', p),
            QString::number(m_result.dispClosingNorthing, 'f', p),
            (m_result.traverseType == TraverseType::ClosedLoop && first.hasElevation)
                ? QString::number(first.elevation, 'f', p) : "",
            m_result.traverseType == TraverseType::ClosedLoop ? "Closing" : "End Station"
        });
    } else {
        for (size_t i = 0; i < m_project.stations.size(); ++i) {
            const auto& st = m_project.stations[i];
            baseRows.append({
                QString::number(i + 1),
                QString::fromStdString(st.stationName),
                QString::fromStdString(st.rawAngleText),
                "", "", "", "",
                st.hasDistance ? QString::number(st.distance, 'f', p) : "",
                "", "", "", "", "", "", "", "",
                st.hasElevation ? QString::number(st.elevation, 'f', p) : "",
                QString::fromStdString(st.remarks)
            });
        }
    }

    for (const auto& er : m_project.formState.extraRows) {
        QStringList padded = er;
        while (padded.size() < 18) padded.append("");
        baseRows.append(padded.mid(0, 18));
    }

    m_table->setRowCount(baseRows.size());
    for (int r = 0; r < baseRows.size(); ++r) {
        for (int c = 0; c < 18; ++c) {
            QString key = QString("%1:%2").arg(r).arg(c);
            QString val = m_project.formState.cellOverrides.contains(key)
                ? m_project.formState.cellOverrides.value(key)
                : baseRows[r][c];
            auto* item = new QTableWidgetItem(val);
            item->setData(Qt::UserRole, val);
            item->setData(Qt::UserRole + 1, baseRows[r][c]); // computed baseline
            m_table->setItem(r, c, item);
        }
    }
    applyLockVisuals();
    m_table->resizeColumnsToContents();
}

void FormEditorWidget::applyLockVisuals() {
    bool prev = m_suppress;
    m_suppress = true;
    for (int r = 0; r < m_table->rowCount(); ++r) {
        for (int c = 0; c < m_table->columnCount(); ++c) {
            auto* item = m_table->item(r, c);
            if (!item) continue;
            bool locked = isCellLocked(r, c);
            if (locked) {
                item->setFlags(item->flags() & ~Qt::ItemIsEditable);
                item->setToolTip("Locked cell (click 'Lock/Unlock Cell' or uncheck 'Lock Calculated Cells' to edit)");
            } else {
                item->setFlags(item->flags() | Qt::ItemIsEditable);
                item->setToolTip("");
            }
        }
    }
    m_suppress = prev;
}

void FormEditorWidget::writeToFormState(FormDocumentState& state) const {
    state.topRightNote = m_topNote->text();
    state.headerOrg = m_headerOrg->text();
    state.headerSub = m_headerSub->text();
    state.formTitle = m_formTitle->text();
    state.footerLeft = m_footerLeft->text();
    state.footerRight = m_footerRight->text();
    state.lockCalculatedCells = m_chkLockCalc->isChecked();

    state.cellOverrides.clear();
    int baseCount = m_result.isValid
        ? static_cast<int>(m_result.stations.size()) + 1
        : static_cast<int>(m_project.stations.size());

    for (int r = 0; r < std::min(baseCount, m_table->rowCount()); ++r) {
        for (int c = 0; c < m_table->columnCount(); ++c) {
            auto* it = m_table->item(r, c);
            if (!it) continue;
            QString cur = it->text();
            QString base = it->data(Qt::UserRole + 1).toString();
            if (cur != base) {
                state.cellOverrides[QString("%1:%2").arg(r).arg(c)] = cur;
            }
        }
    }

    state.extraRows.clear();
    for (int r = baseCount; r < m_table->rowCount(); ++r) {
        QVector<QString> row;
        for (int c = 0; c < m_table->columnCount(); ++c) {
            auto* it = m_table->item(r, c);
            row.append(it ? it->text() : "");
        }
        state.extraRows.append(row);
    }
    state.lockedCells = m_project.formState.lockedCells;
}

QVector<QStringList> FormEditorWidget::currentTableRows() const {
    QVector<QStringList> rows;
    for (int r = 0; r < m_table->rowCount(); ++r) {
        QStringList row;
        for (int c = 0; c < m_table->columnCount(); ++c) {
            auto* it = m_table->item(r, c);
            row.append(it ? it->text() : "");
        }
        rows.append(row);
    }
    return rows;
}

void FormEditorWidget::setPdfOptions(bool useA3, bool landscape) {
    m_suppress = true;
    m_pageSizeCombo->setCurrentIndex(useA3 ? 1 : 0);
    m_orientCombo->setCurrentIndex(landscape ? 0 : 1);
    m_suppress = false;
}

PdfPrintOptions FormEditorWidget::pdfOptions() const {
    PdfPrintOptions opt;
    opt.useA3 = (m_pageSizeCombo->currentIndex() == 1);
    opt.landscape = (m_orientCombo->currentIndex() == 0);
    return opt;
}

int FormEditorWidget::scrollPosition() const {
    return m_table->verticalScrollBar() ? m_table->verticalScrollBar()->value() : 0;
}

void FormEditorWidget::setScrollPosition(int pos) {
    if (m_table->verticalScrollBar()) m_table->verticalScrollBar()->setValue(pos);
}

void FormEditorWidget::onHeaderFooterChanged() {
    if (m_suppress) return;
    emit formChanged();
}

void FormEditorWidget::onTableItemChanged(QTableWidgetItem* item) {
    if (m_suppress || !item || item->column() == 0) return;
    QString oldVal = item->data(Qt::UserRole).toString();
    QString newVal = item->text();
    if (oldVal == newVal) return;
    item->setData(Qt::UserRole, newVal);

    if (m_undoStack) {
        m_undoStack->push(new FormCellUndoCommand(
            m_table, item->row(), item->column(), oldVal, newVal,
            &m_suppress, [this]() { emit formChanged(); }
        ));
    }
    emit formChanged();
}

void FormEditorWidget::onAddRow() {
    m_suppress = true;
    int r = m_table->rowCount();
    m_table->insertRow(r);
    for (int c = 0; c < m_table->columnCount(); ++c) {
        QString txt = (c == 0) ? QString::number(r + 1) : "";
        auto* it = new QTableWidgetItem(txt);
        it->setData(Qt::UserRole, txt);
        it->setData(Qt::UserRole + 1, "");
        m_table->setItem(r, c, it);
    }
    applyLockVisuals();
    m_suppress = false;
    emit formChanged();
}

void FormEditorWidget::onRemoveRow() {
    int baseCount = m_result.isValid
        ? static_cast<int>(m_result.stations.size()) + 1
        : static_cast<int>(m_project.stations.size());
    int r = m_table->currentRow();
    if (r < 0) r = m_table->rowCount() - 1;
    if (r < baseCount) {
        QMessageBox::information(this, "Form Row",
            "Computed station rows reflect the Observations tab. You can remove extra custom rows or remove stations in the Observations tab.");
        return;
    }
    m_suppress = true;
    m_table->removeRow(r);
    m_suppress = false;
    emit formChanged();
}

void FormEditorWidget::onToggleLockSelectedCell() {
    const auto ranges = m_table->selectedRanges();
    if (ranges.isEmpty()) return;
    for (const auto& rg : ranges) {
        for (int r = rg.topRow(); r <= rg.bottomRow(); ++r) {
            for (int c = rg.leftColumn(); c <= rg.rightColumn(); ++c) {
                QString key = QString("%1:%2").arg(r).arg(c);
                if (m_project.formState.lockedCells.contains(key)) {
                    m_project.formState.lockedCells.remove(key);
                } else {
                    m_project.formState.lockedCells.insert(key);
                }
            }
        }
    }
    applyLockVisuals();
    emit formChanged();
}

void FormEditorWidget::onLockCalculatedToggled(bool) {
    applyLockVisuals();
    emit formChanged();
}

void FormEditorWidget::onResetOverrides() {
    m_project.formState.cellOverrides.clear();
    m_suppress = true;
    populateTable();
    m_suppress = false;
    emit formChanged();
}

void FormEditorWidget::copySelection() {
    auto ranges = m_table->selectedRanges();
    if (ranges.isEmpty()) return;
    QStringList lines;
    const auto& rg = ranges.first();
    for (int r = rg.topRow(); r <= rg.bottomRow(); ++r) {
        QStringList cols;
        for (int c = rg.leftColumn(); c <= rg.rightColumn(); ++c) {
            auto* it = m_table->item(r, c);
            cols.append(it ? it->text() : "");
        }
        lines.append(cols.join('\t'));
    }
    if (auto* cb = QApplication::clipboard()) {
        cb->setText(lines.join('\n'));
    }
}

void FormEditorWidget::pasteSelection() {
    auto* cb = QApplication::clipboard();
    if (!cb) return;
    QString text = cb->text();
    if (text.isEmpty()) return;

    int startR = std::max(0, m_table->currentRow());
    int startC = std::max(1, m_table->currentColumn());
    QStringList lines = text.split('\n');
    for (int dr = 0; dr < lines.size(); ++dr) {
        QString line = lines[dr];
        if (line.endsWith('\r')) line.chop(1);
        if (dr == lines.size() - 1 && line.isEmpty()) break;
        int r = startR + dr;
        if (r >= m_table->rowCount()) break;
        QStringList cols = line.split('\t');
        for (int dc = 0; dc < cols.size(); ++dc) {
            int c = startC + dc;
            if (c >= m_table->columnCount()) break;
            if (isCellLocked(r, c)) continue;
            if (auto* it = m_table->item(r, c)) {
                it->setText(cols[dc]);
            }
        }
    }
}

} // namespace traverse
