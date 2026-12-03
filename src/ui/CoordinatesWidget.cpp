#include "CoordinatesWidget.h"
#include "../core/UnitConverter.h"

#include <QApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QScroller>
#include <QVBoxLayout>

namespace traverse {

CoordinatesWidget::CoordinatesWidget(QWidget* parent) : QWidget(parent) {
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(10, 10, 10, 10);
    lay->setSpacing(8);

    auto* top = new QHBoxLayout();
    m_statusLabel = new QLabel("Adjusted Coordinate List", this);
    m_statusLabel->setStyleSheet("font-weight: 600;");
    auto* btnCopySel = new QPushButton("Copy Selected", this);
    auto* btnCopyTsv = new QPushButton("Copy All (Tab-Separated)", this);
    auto* btnCopyCsv = new QPushButton("Copy All (CSV)", this);
    btnCopyTsv->setProperty("primary", true);

    top->addWidget(m_statusLabel, 1);
    top->addWidget(btnCopySel);
    top->addWidget(btnCopyTsv);
    top->addWidget(btnCopyCsv);
    lay->addLayout(top);

    m_table = new QTableWidget(0, 6, this);
    m_table->setHorizontalHeaderLabels({"S.N", "Point ID", "Station", "Easting", "Northing", "Elevation / Remarks"});
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->horizontalHeader()->setStretchLastSection(true);
    QScroller::grabGesture(m_table->viewport(), QScroller::LeftMouseButtonGesture);
    lay->addWidget(m_table, 1);

    connect(btnCopySel, &QPushButton::clicked, this, &CoordinatesWidget::copySelected);
    connect(btnCopyTsv, &QPushButton::clicked, this, &CoordinatesWidget::copyAllTsv);
    connect(btnCopyCsv, &QPushButton::clicked, this, &CoordinatesWidget::copyAllCsv);
}

void CoordinatesWidget::setResult(const TraverseResult& r) {
    m_table->setRowCount(0);
    if (!r.isValid || r.stations.empty()) {
        m_statusLabel->setText("Compute a valid traverse to inspect final coordinates.");
        return;
    }

    const int p = r.decimalPlaces;
    const QString u = UnitConverter::unitSymbol(r.distanceUnit);
    m_table->setHorizontalHeaderLabels({
        "S.N", "Point ID", "Station",
        QString("Easting (%1)").arg(u),
        QString("Northing (%1)").arg(u),
        QString("Elevation (%1) | Remarks").arg(u)
    });

    int totalRows = static_cast<int>(r.stations.size()) + 1;
    m_table->setRowCount(totalRows);
    for (int i = 0; i < static_cast<int>(r.stations.size()); ++i) {
        const auto& s = r.stations[i];
        QString er = s.hasElevation ? QString::number(s.elevation, 'f', p) : "";
        if (!s.remarks.empty()) {
            er = er.isEmpty() ? QString::fromStdString(s.remarks)
                              : (er + " | " + QString::fromStdString(s.remarks));
        }
        m_table->setItem(i, 0, new QTableWidgetItem(QString::number(i + 1)));
        m_table->setItem(i, 1, new QTableWidgetItem(QString::fromStdString(s.pointId)));
        m_table->setItem(i, 2, new QTableWidgetItem(QString::fromStdString(s.stationName)));
        m_table->setItem(i, 3, new QTableWidgetItem(QString::number(s.dispEasting, 'f', p)));
        m_table->setItem(i, 4, new QTableWidgetItem(QString::number(s.dispNorthing, 'f', p)));
        m_table->setItem(i, 5, new QTableWidgetItem(er));
    }

    int last = totalRows - 1;
    const auto& first = r.stations.front();
    QString endName = (r.traverseType == TraverseType::ClosedLoop)
        ? QString::fromStdString(first.stationName) + " (Close)"
        : (r.traverseType == TraverseType::Link ? "END (Known)" : "FINAL");
    m_table->setItem(last, 0, new QTableWidgetItem(QString::number(totalRows)));
    m_table->setItem(last, 1, new QTableWidgetItem(r.traverseType == TraverseType::ClosedLoop ? QString::fromStdString(first.pointId) : ""));
    m_table->setItem(last, 2, new QTableWidgetItem(endName));
    m_table->setItem(last, 3, new QTableWidgetItem(QString::number(r.dispClosingEasting, 'f', p)));
    m_table->setItem(last, 4, new QTableWidgetItem(QString::number(r.dispClosingNorthing, 'f', p)));
    m_table->setItem(last, 5, new QTableWidgetItem(""));

    m_table->resizeColumnsToContents();
    m_statusLabel->setText(QString("Adjusted Coordinates (%1 stations) — Click Copy to paste into CAD / Excel").arg(r.stations.size()));
}

void CoordinatesWidget::copyAllTsv() {
    QStringList lines;
    QStringList hdrs;
    for (int c = 0; c < m_table->columnCount(); ++c) hdrs << m_table->horizontalHeaderItem(c)->text();
    lines << hdrs.join('\t');
    for (int r = 0; r < m_table->rowCount(); ++r) {
        QStringList cols;
        for (int c = 0; c < m_table->columnCount(); ++c) {
            cols << (m_table->item(r, c) ? m_table->item(r, c)->text() : "");
        }
        lines << cols.join('\t');
    }
    if (auto* cb = QApplication::clipboard()) cb->setText(lines.join('\n'));
    m_statusLabel->setText("Copied all coordinates (Tab-Separated) to clipboard.");
}

void CoordinatesWidget::copyAllCsv() {
    QStringList lines;
    QStringList hdrs;
    for (int c = 0; c < m_table->columnCount(); ++c) hdrs << "\"" + m_table->horizontalHeaderItem(c)->text() + "\"";
    lines << hdrs.join(',');
    for (int r = 0; r < m_table->rowCount(); ++r) {
        QStringList cols;
        for (int c = 0; c < m_table->columnCount(); ++c) {
            QString v = m_table->item(r, c) ? m_table->item(r, c)->text() : "";
            v.replace('"', "\"\"");
            cols << "\"" + v + "\"";
        }
        lines << cols.join(',');
    }
    if (auto* cb = QApplication::clipboard()) cb->setText(lines.join('\n'));
    m_statusLabel->setText("Copied all coordinates (CSV) to clipboard.");
}

void CoordinatesWidget::copySelected() {
    auto ranges = m_table->selectedRanges();
    if (ranges.isEmpty()) { copyAllTsv(); return; }
    QStringList lines;
    for (const auto& rg : ranges) {
        for (int r = rg.topRow(); r <= rg.bottomRow(); ++r) {
            QStringList cols;
            for (int c = 0; c < m_table->columnCount(); ++c) {
                cols << (m_table->item(r, c) ? m_table->item(r, c)->text() : "");
            }
            lines << cols.join('\t');
        }
    }
    if (auto* cb = QApplication::clipboard()) cb->setText(lines.join('\n'));
    m_statusLabel->setText("Copied selected rows to clipboard.");
}

} // namespace traverse
