#include "StepsWidget.h"
#include "../core/AngleUtils.h"
#include "../core/UnitConverter.h"

#include <QApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QPushButton>
#include <QScrollBar>
#include <QScroller>
#include <QVBoxLayout>

namespace traverse {

StepsWidget::StepsWidget(QWidget* parent) : QWidget(parent) {
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(10, 10, 10, 10);

    auto* topBar = new QHBoxLayout();
    auto* btnCopy = new QPushButton("Copy All Steps to Clipboard", this);
    topBar->addStretch();
    topBar->addWidget(btnCopy);
    lay->addLayout(topBar);

    m_browser = new QTextBrowser(this);
    m_browser->setOpenExternalLinks(false);
    QScroller::grabGesture(m_browser->viewport(), QScroller::LeftMouseButtonGesture);
    lay->addWidget(m_browser, 1);

    connect(btnCopy, &QPushButton::clicked, this, [this]() {
        if (auto* cb = QApplication::clipboard()) {
            cb->setText(m_browser->toPlainText());
        }
    });
}

int StepsWidget::scrollPosition() const {
    return m_browser->verticalScrollBar() ? m_browser->verticalScrollBar()->value() : 0;
}

void StepsWidget::setScrollPosition(int pos) {
    if (m_browser->verticalScrollBar()) m_browser->verticalScrollBar()->setValue(pos);
}

void StepsWidget::setResult(const TraverseResult& r) {
    if (!r.isValid || r.stations.empty()) {
        m_browser->setHtml("<p style='padding:16px;'>Compute a valid traverse to inspect the 18 step-by-step calculations.</p>");
        return;
    }

    const int p = r.decimalPlaces;
    const QString u = UnitConverter::unitSymbol(r.distanceUnit);
    const QString aSym = UnitConverter::areaUnitSymbol(r.distanceUnit);
    const int n = static_cast<int>(r.stations.size());
    const bool isBowditch = (r.adjustmentMethod == AdjustmentMethod::Bowditch);

    auto f = [](double v, int dec) { return QString::number(v, 'f', dec); };
    auto fs = [](double v, int dec) {
        return (v >= 0 ? "+" : "") + QString::number(v, 'f', dec);
    };

    QString html = "<style>"
        "body { font-family: sans-serif; line-height: 1.45; }"
        ".card { border: 1px solid #94a3b8; border-radius: 6px; padding: 10px 12px; margin-bottom: 10px; }"
        ".hdr { font-weight: bold; font-size: 14px; color: #1d4ed8; margin-bottom: 6px; }"
        ".mono { font-family: monospace; font-size: 12px; white-space: pre-wrap; }"
        "</style>";

    auto addCard = [&](int num, const QString& title, const QStringList& lines) {
        html += QString("<div class='card'><div class='hdr'>%1. %2</div><div class='mono'>%3</div></div>")
            .arg(num).arg(title.toHtmlEscaped(), lines.join("\n").toHtmlEscaped());
    };

    QStringList obsList;
    for (const auto& s : r.stations) {
        obsList << QString("%1: %2").arg(QString::fromStdString(s.stationName), QString::fromStdString(s.obsAngleDms));
    }
    addCard(1, "Angular Sum", {
        "Observed Angles: " + obsList.join(" + "),
        QString("Sum Observed = %1 (%2 deg)").arg(QString::fromStdString(r.sumObsAnglesDms), f(r.sumObsAnglesDeg, 8))
    });

    addCard(2, "Angular Misclosure", {
        QString("Theoretical Sum = %1 (%2 deg)").arg(QString::fromStdString(r.theoreticalAngleSumDms), f(r.theoreticalAngleSumDeg, 6)),
        QString("Angular Misclosure (obs - theo) = %1\"").arg(fs(r.angularMisclosureSec, 2)),
        QString("Total Correction Needed (theo - obs) = %1\"").arg(fs(r.totalAngleCorrectionSec, 2)),
        QString("Allowable Tolerance = +/- %1\"").arg(f(r.angularToleranceSec, 2))
    });

    addCard(3, "Angular Correction", {
        QString("Precision Mode: %1").arg(r.angularPrecisionMode == AngularPrecisionMode::WholeSeconds
            ? "Whole-Second Deterministic Remainder Distribution"
            : "Decimal-Second Equal Distribution"),
        QString("Equal Share = %1\" / %2 = %3\" per angle")
            .arg(fs(r.totalAngleCorrectionSec, 2)).arg(n).arg(fs(r.totalAngleCorrectionSec / std::max(1, n), 4))
    });

    QStringList step4;
    for (const auto& s : r.stations) {
        step4 << QString("%1: %2 + (%3) = %4")
            .arg(QString::fromStdString(s.stationName).leftJustified(8))
            .arg(QString::fromStdString(s.obsAngleDms))
            .arg(QString::fromStdString(s.angleCorrectionText))
            .arg(QString::fromStdString(s.corrAngleDms));
    }
    step4 << QString("Check Sum Corrected = %1 (Theoretical = %2)")
        .arg(QString::fromStdString(r.sumCorrAnglesDms), QString::fromStdString(r.theoreticalAngleSumDms));
    addCard(4, "Corrected Angles", step4);

    addCard(5, "Initial Bearing", {
        QString("Line %1: Beta_1 = %2 (%3 deg)")
            .arg(QString::fromStdString(r.stations.front().lineName),
                 QString::fromStdString(r.initBearingDms),
                 f(r.initBearingDeg, 8))
    });

    QStringList step6;
    for (const auto& s : r.stations) {
        step6 << QString("Line %1: WCB = %2  |  QB = %3")
            .arg(QString::fromStdString(s.lineName).leftJustified(10))
            .arg(QString::fromStdString(s.bearingDms))
            .arg(QString::fromStdString(s.quadrantBearing));
    }
    step6 << QString("Bearing Closure Check: %1 (Err = %2\")")
        .arg(QString::fromStdString(r.closingBearingDms), f(r.bearingClosureErrDeg * 3600.0, 4));
    addCard(6, "Bearings & Bearing Closure Check", step6);

    QStringList step7, step8;
    for (const auto& s : r.stations) {
        step7 << QString("Line %1: dN = %2 x cos(%3) = %4 %5")
            .arg(QString::fromStdString(s.lineName).leftJustified(10), f(s.distance, p),
                 QString::fromStdString(s.bearingDms), fs(s.deltaNRaw, 8), u);
        step8 << QString("Line %1: dE = %2 x sin(%3) = %4 %5")
            .arg(QString::fromStdString(s.lineName).leftJustified(10), f(s.distance, p),
                 QString::fromStdString(s.bearingDms), fs(s.deltaERaw, 8), u);
    }
    addCard(7, "Latitude (dN = d x cos B)", step7);
    addCard(8, "Departure (dE = d x sin B)", step8);

    addCard(9, "Total Latitude", {
        QString("Sum dN = %1 %2  |  Sum |dN| = %3 %2").arg(fs(r.sumDeltaN, 8), u, f(r.sumAbsDeltaN, 8))
    });
    addCard(10, "Total Departure & Perimeter", {
        QString("Sum dE = %1 %2  |  Sum |dE| = %3 %2").arg(fs(r.sumDeltaE, 8), u, f(r.sumAbsDeltaE, 8)),
        QString("Total Distance = %1 %2").arg(f(r.totalDistance, p), u)
    });
    addCard(11, "Linear Misclosure & Closing Line", {
        QString("e_L = %1 %2").arg(f(r.linearMisclosure, 6), u),
        QString("Closing Line Bearing = %1, Distance = %2 %3")
            .arg(QString::fromStdString(r.closingLineBearingDms), f(r.closingLineDistance, 6), u)
    });
    addCard(12, "Relative Precision", {
        r.traverseType == TraverseType::Open
            ? "Open Traverse (no closure ratio)"
            : (r.isExactClosure ? "Exact Closure (e_L = 0)"
                                : QString("Relative Precision = 1 : %1").arg(qRound(r.relativePrecisionDenom)))
    });

    QStringList step13, step14, step15;
    step13 << QString("Method: %1").arg(isBowditch ? "Bowditch (Compass) Rule" : "Transit Rule");
    for (const auto& s : r.stations) {
        step13 << QString("Line %1: C(dE) = %2 %4  |  C(dN) = %3 %4")
            .arg(QString::fromStdString(s.lineName).leftJustified(10), fs(s.corrERaw, 8), fs(s.corrNRaw, 8), u);
        step14 << QString("Line %1: Raw = %2, RoundBal = %3 -> Disp dN = %4 %5")
            .arg(QString::fromStdString(s.lineName).leftJustified(10), fs(s.adjDeltaNRaw, 8),
                 fs(s.roundingAdjN, p), fs(s.dispAdjDeltaN, p), u);
        step15 << QString("Line %1: Raw = %2, RoundBal = %3 -> Disp dE = %4 %5")
            .arg(QString::fromStdString(s.lineName).leftJustified(10), fs(s.adjDeltaERaw, 8),
                 fs(s.roundingAdjE, p), fs(s.dispAdjDeltaE, p), u);
    }
    step14 << QString("Sum Displayed Adj dN = %1 %2").arg(f(r.sumDispAdjDeltaN, p), u);
    step15 << QString("Sum Displayed Adj dE = %1 %2").arg(f(r.sumDispAdjDeltaE, p), u);
    addCard(13, "Linear Adjustments (Bowditch / Transit)", step13);
    addCard(14, "Adjusted Latitude & Rounding Balance", step14);
    addCard(15, "Adjusted Departure & Rounding Balance", step15);

    QStringList step16;
    for (const auto& s : r.stations) {
        step16 << QString("%1: E = %2 %4, N = %3 %4 -> Next (%5, %6)")
            .arg(QString::fromStdString(s.stationName).leftJustified(8),
                 f(s.dispEasting, p), f(s.dispNorthing, p), u,
                 f(s.dispNextEasting, p), f(s.dispNextNorthing, p));
    }
    addCard(16, "Consecutive Coordinates", step16);

    addCard(17, "Final Coordinate Closure", {
        QString("Target Closing : E = %1 %3, N = %2 %3").arg(f(r.targetClosingEasting, p), f(r.targetClosingNorthing, p), u),
        QString("Computed Closing: E = %1 %3, N = %2 %3").arg(f(r.dispClosingEasting, p), f(r.dispClosingNorthing, p), u),
        QString("Closure Residual: dE = %1 %3, dN = %2 %3").arg(fs(r.coordClosureErrE, p), fs(r.coordClosureErrN, p), u)
    });

    QStringList step18;
    if (r.traverseType == TraverseType::ClosedLoop) {
        for (const auto& s : r.stations) {
            step18 << QString("Edge %1: E*N_next = %2 | N*E_next = %3")
                .arg(QString::fromStdString(s.lineName).leftJustified(10), f(s.areaTermEN, 4), f(s.areaTermNE, 4));
        }
        step18 << QString("2A_signed = %1 - %2 = %3").arg(f(r.sumAreaEN, 4), f(r.sumAreaNE, 4), fs(r.signedDoubleArea, 4));
        step18 << QString("Area = %1 %2 (%3 m2, %4 ha)")
            .arg(f(r.areaSqUnits, 4), aSym, f(r.areaSqM, 4), f(r.areaHectares, 6));
    } else {
        step18 << "Area calculation applies to Closed-Loop traverses only.";
    }
    addCard(18, "Area Calculation (Shoelace Method)", step18);

    m_browser->setHtml(html);
}

} // namespace traverse
