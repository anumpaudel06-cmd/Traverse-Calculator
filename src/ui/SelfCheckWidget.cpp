#include "SelfCheckWidget.h"

#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QScroller>
#include <QVBoxLayout>

namespace traverse {

SelfCheckWidget::SelfCheckWidget(QWidget* parent) : QWidget(parent) {
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(10, 10, 10, 10);
    lay->setSpacing(10);

    m_overallBanner = new QLabel("Global Self-Check Panel", this);
    m_overallBanner->setWordWrap(true);
    m_overallBanner->setStyleSheet("padding: 10px; border-radius: 6px; font-weight: bold; font-size: 13px;");
    lay->addWidget(m_overallBanner);

    auto* limGroup = new QGroupBox("Configurable Precision Limits", this);
    auto* limLay = new QHBoxLayout(limGroup);
    m_spinA = new QDoubleSpinBox(limGroup); m_spinA->setRange(0.1, 3600.0); m_spinA->setDecimals(1); m_spinA->setSuffix("\"");
    m_spinLegacyMax = new QDoubleSpinBox(limGroup); m_spinLegacyMax->setRange(1.0, 10000.0); m_spinLegacyMax->setDecimals(1); m_spinLegacyMax->setSuffix("\"");
    m_spinMinPrec = new QDoubleSpinBox(limGroup); m_spinMinPrec->setRange(0.0, 1000000.0); m_spinMinPrec->setDecimals(0); m_spinMinPrec->setPrefix("1 : ");
    m_spinCoordTol = new QDoubleSpinBox(limGroup); m_spinCoordTol->setRange(0.000001, 10.0); m_spinCoordTol->setDecimals(6);
    m_spinDecimals = new QSpinBox(limGroup); m_spinDecimals->setRange(3, 8);
    auto* btnApply = new QPushButton("Apply Limits & Recheck", limGroup);
    btnApply->setProperty("primary", true);

    limLay->addWidget(new QLabel("Ang. Tol. a*sqrt(n), a ="));
    limLay->addWidget(m_spinA);
    limLay->addWidget(new QLabel("Legacy Max\":"));
    limLay->addWidget(m_spinLegacyMax);
    limLay->addWidget(new QLabel("Min Prec:"));
    limLay->addWidget(m_spinMinPrec);
    limLay->addWidget(new QLabel("Coord Tol:"));
    limLay->addWidget(m_spinCoordTol);
    limLay->addWidget(new QLabel("Decimals:"));
    limLay->addWidget(m_spinDecimals);
    limLay->addWidget(btnApply);
    limLay->addStretch();
    lay->addWidget(limGroup);

    m_table = new QTableWidget(0, 5, this);
    m_table->setHorizontalHeaderLabels({"Status", "Check", "Measured", "Limit / Expected", "Explanation & Suggested Correction"});
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setWordWrap(true);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    QScroller::grabGesture(m_table->viewport(), QScroller::LeftMouseButtonGesture);
    lay->addWidget(m_table, 1);

    connect(btnApply, &QPushButton::clicked, this, &SelfCheckWidget::onApplyLimits);
}

void SelfCheckWidget::onApplyLimits() {
    if (m_suppress) return;
    emit precisionLimitsChanged(
        m_spinA->value(), m_spinLegacyMax->value(),
        m_spinMinPrec->value(), m_spinCoordTol->value(),
        m_spinDecimals->value()
    );
}

void SelfCheckWidget::setData(const TraverseProjectConfig& cfg, const TraverseResult& result) {
    m_suppress = true;
    m_spinA->setValue(cfg.angularConstantA);
    m_spinLegacyMax->setValue(cfg.maxAngularMisclosureSec);
    m_spinMinPrec->setValue(cfg.minRelativePrecision);
    m_spinCoordTol->setValue(cfg.coordClosureTol);
    m_spinDecimals->setValue(cfg.decimalPlaces);
    m_suppress = false;

    int passCount = 0, warnCount = 0, failCount = 0;
    m_table->setRowCount(static_cast<int>(result.selfChecks.size()));

    for (int i = 0; i < static_cast<int>(result.selfChecks.size()); ++i) {
        const auto& c = result.selfChecks[i];
        QString stText;
        QColor bg, fg;
        switch (c.status) {
            case CheckStatus::Pass:
                stText = "PASS"; bg = QColor(220, 252, 231); fg = QColor(22, 101, 52); ++passCount; break;
            case CheckStatus::Warning:
                stText = "WARNING"; bg = QColor(254, 243, 199); fg = QColor(146, 64, 14); ++warnCount; break;
            case CheckStatus::Fail:
                stText = "FAIL"; bg = QColor(254, 226, 226); fg = QColor(153, 27, 27); ++failCount; break;
            case CheckStatus::Info:
                stText = "INFO"; bg = QColor(224, 242, 254); fg = QColor(7, 89, 133); break;
        }

        auto* stItem = new QTableWidgetItem(stText);
        stItem->setTextAlignment(Qt::AlignCenter);
        stItem->setBackground(bg);
        stItem->setForeground(fg);
        QFont f = stItem->font(); f.setBold(true); stItem->setFont(f);

        QString detail = QString::fromStdString(c.explanation);
        if (!c.suggestion.empty()) {
            detail += "\nSuggestion: " + QString::fromStdString(c.suggestion);
        }

        m_table->setItem(i, 0, stItem);
        m_table->setItem(i, 1, new QTableWidgetItem(QString::fromStdString(c.title)));
        m_table->setItem(i, 2, new QTableWidgetItem(QString::fromStdString(c.measuredValue)));
        m_table->setItem(i, 3, new QTableWidgetItem(QString::fromStdString(c.limitOrExpected)));
        m_table->setItem(i, 4, new QTableWidgetItem(detail));
    }

    m_table->setColumnWidth(0, 90);
    m_table->setColumnWidth(1, 220);
    m_table->setColumnWidth(2, 200);
    m_table->setColumnWidth(3, 180);

    if (failCount > 0) {
        m_overallBanner->setText(QString("SELF-CHECK SUMMARY: %1 FAIL, %2 WARNING, %3 PASS — Review failed checks below.")
            .arg(failCount).arg(warnCount).arg(passCount));
        m_overallBanner->setStyleSheet("padding: 10px; border-radius: 6px; font-weight: bold; background: #fee2e2; color: #991b1b;");
    } else if (warnCount > 0) {
        m_overallBanner->setText(QString("SELF-CHECK SUMMARY: 0 FAIL, %1 WARNING, %2 PASS").arg(warnCount).arg(passCount));
        m_overallBanner->setStyleSheet("padding: 10px; border-radius: 6px; font-weight: bold; background: #fef3c7; color: #92400e;");
    } else {
        m_overallBanner->setText(QString("SELF-CHECK SUMMARY: ALL CHECKS PASSED (%1 PASS)").arg(passCount));
        m_overallBanner->setStyleSheet("padding: 10px; border-radius: 6px; font-weight: bold; background: #dcfce7; color: #166534;");
    }
}

} // namespace traverse
