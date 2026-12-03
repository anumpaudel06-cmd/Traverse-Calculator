#include "PlotWidget.h"
#include "../core/UnitConverter.h"

#include <QFileDialog>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace traverse {

TraverseCanvas::TraverseCanvas(QWidget* parent) : QWidget(parent) {
    setMinimumHeight(300);
    setCursor(Qt::OpenHandCursor);
}

void TraverseCanvas::setResult(const TraverseResult& result) {
    m_result = result;
    update();
}

void TraverseCanvas::setShowGrid(bool show) { m_showGrid = show; update(); }
void TraverseCanvas::setShowLabels(bool show) { m_showLabels = show; update(); }
void TraverseCanvas::setShowUnadjusted(bool show) { m_showUnadjusted = show; update(); }

void TraverseCanvas::zoomBy(double factor) {
    m_zoom = std::clamp(m_zoom * factor, 0.25, 20.0);
    update();
}

void TraverseCanvas::resetView() {
    m_zoom = 1.0;
    m_pan = QPointF(0.0, 0.0);
    update();
}

bool TraverseCanvas::exportPng(const QString& filePath) {
    QPixmap pix(1600, 1000);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);
    paintScene(p, pix.size());
    p.end();
    return pix.save(filePath, "PNG");
}

void TraverseCanvas::wheelEvent(QWheelEvent* event) {
    double delta = event->angleDelta().y();
    zoomBy(delta > 0 ? 1.15 : (1.0 / 1.15));
    event->accept();
}

void TraverseCanvas::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        m_lastMouse = event->pos();
        setCursor(Qt::ClosedHandCursor);
    }
}

void TraverseCanvas::mouseMoveEvent(QMouseEvent* event) {
    if (m_dragging) {
        QPoint d = event->pos() - m_lastMouse;
        m_lastMouse = event->pos();
        m_pan += QPointF(d.x(), d.y());
        update();
    }
}

void TraverseCanvas::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        m_dragging = false;
        setCursor(Qt::OpenHandCursor);
    }
}

void TraverseCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    paintScene(p, size());
}

void TraverseCanvas::paintScene(QPainter& p, const QSize& sz) {
    const bool dark = palette().color(QPalette::Window).lightness() < 128;
    p.fillRect(QRect(QPoint(0, 0), sz), dark ? QColor(18, 22, 30) : Qt::white);

    if (!m_result.isValid || m_result.stations.empty()) {
        p.setPen(dark ? QColor(180, 190, 205) : QColor(100, 116, 139));
        p.drawText(QRect(QPoint(0, 0), sz), Qt::AlignCenter,
                   "Compute a valid traverse to preview the traverse plot.");
        return;
    }

    const auto& stns = m_result.stations;
    double minE = stns.front().eastingRaw, maxE = stns.front().eastingRaw;
    double minN = stns.front().northingRaw, maxN = stns.front().northingRaw;
    auto expandBounds = [&](double e, double n) {
        minE = std::min(minE, e); maxE = std::max(maxE, e);
        minN = std::min(minN, n); maxN = std::max(maxN, n);
    };
    for (const auto& s : stns) {
        expandBounds(s.eastingRaw, s.northingRaw);
        expandBounds(s.nextEastingRaw, s.nextNorthingRaw);
    }
    if (m_result.traverseType == TraverseType::Link) {
        expandBounds(m_result.targetClosingEasting, m_result.targetClosingNorthing);
    }

    const double spanE = std::max(1.0, maxE - minE);
    const double spanN = std::max(1.0, maxN - minN);
    const double margin = 70.0;
    const double drawW = std::max(80.0, sz.width() - 2.0 * margin);
    const double drawH = std::max(80.0, sz.height() - 2.0 * margin);
    const double baseScale = std::min(drawW / spanE, drawH / spanN);
    const double scale = baseScale * m_zoom;

    const double centerE = 0.5 * (minE + maxE);
    const double centerN = 0.5 * (minN + maxN);

    auto toScreen = [&](double e, double n) -> QPointF {
        double x = sz.width() * 0.5 + (e - centerE) * scale + m_pan.x();
        double y = sz.height() * 0.5 - (n - centerN) * scale + m_pan.y();
        return QPointF(x, y);
    };

    // Grid
    if (m_showGrid) {
        p.setPen(QPen(dark ? QColor(45, 55, 72) : QColor(226, 232, 240), 1.0));
        p.setFont(QFont("Sans Serif", 8));
        constexpr int steps = 6;
        for (int i = 0; i <= steps; ++i) {
            double eVal = minE + spanE * (static_cast<double>(i) / steps);
            double nVal = minN + spanN * (static_cast<double>(i) / steps);
            double px = toScreen(eVal, minN).x();
            double py = toScreen(minE, nVal).y();
            p.drawLine(QPointF(px, 24), QPointF(px, sz.height() - 24));
            p.drawLine(QPointF(34, py), QPointF(sz.width() - 24, py));
            p.setPen(dark ? QColor(148, 163, 184) : QColor(100, 116, 139));
            p.drawText(QPointF(px - 24, sz.height() - 8), QString("E %1").arg(eVal, 0, 'f', 1));
            p.drawText(QPointF(6, py - 4), QString("N %1").arg(nVal, 0, 'f', 1));
            p.setPen(QPen(dark ? QColor(45, 55, 72) : QColor(226, 232, 240), 1.0));
        }
    }

    // Optional unadjusted trace
    if (m_showUnadjusted && m_result.traverseType != TraverseType::Open) {
        QPainterPath unadjPath;
        double ue = stns.front().eastingRaw;
        double un = stns.front().northingRaw;
        unadjPath.moveTo(toScreen(ue, un));
        for (const auto& s : stns) {
            ue += s.deltaERaw;
            un += s.deltaNRaw;
            unadjPath.lineTo(toScreen(ue, un));
        }
        p.setPen(QPen(QColor(245, 158, 11), 1.6, Qt::DashLine));
        p.drawPath(unadjPath);
    }

    // Main adjusted polygon/polyline
    QPainterPath path;
    path.moveTo(toScreen(stns.front().eastingRaw, stns.front().northingRaw));
    for (const auto& s : stns) {
        path.lineTo(toScreen(s.nextEastingRaw, s.nextNorthingRaw));
    }
    if (m_result.traverseType == TraverseType::ClosedLoop) {
        path.closeSubpath();
        p.fillPath(path, dark ? QColor(59, 130, 246, 35) : QColor(25, 118, 210, 28));
    }

    QColor lineColor = dark ? QColor(96, 165, 250) : QColor(13, 71, 161);
    p.setPen(QPen(lineColor, 2.2));
    p.drawPath(path);

    // Direction arrows and leg labels
    p.setFont(QFont("Sans Serif", 8));
    const QString u = UnitConverter::unitSymbol(m_result.distanceUnit);
    for (const auto& s : stns) {
        QPointF p1 = toScreen(s.eastingRaw, s.northingRaw);
        QPointF p2 = toScreen(s.nextEastingRaw, s.nextNorthingRaw);
        QPointF mid = 0.5 * (p1 + p2);
        double ang = std::atan2(p2.y() - p1.y(), p2.x() - p1.x());
        constexpr double alen = 9.0;
        p.setPen(QPen(lineColor, 2.0));
        p.drawLine(mid, QPointF(mid.x() - alen * std::cos(ang - 0.45), mid.y() - alen * std::sin(ang - 0.45)));
        p.drawLine(mid, QPointF(mid.x() - alen * std::cos(ang + 0.45), mid.y() - alen * std::sin(ang + 0.45)));

        if (m_showLabels) {
            QString lbl = QString("%1\n%2 %3")
                .arg(QString::fromStdString(s.bearingDms))
                .arg(s.distance, 0, 'f', m_result.decimalPlaces)
                .arg(u);
            p.setPen(dark ? QColor(226, 232, 240) : QColor(30, 41, 59));
            p.drawText(QRectF(mid.x() + 6, mid.y() - 16, 150, 36), Qt::AlignLeft, lbl);
        }
    }

    // Station points
    p.setFont(QFont("Sans Serif", 9, QFont::Bold));
    auto drawVertex = [&](double e, double n, const QString& label) {
        QPointF pt = toScreen(e, n);
        p.setBrush(QColor(220, 38, 38));
        p.setPen(QPen(Qt::white, 2.0));
        p.drawEllipse(pt, 5.5, 5.5);
        p.setBrush(Qt::NoBrush);
        if (m_showLabels) {
            p.setPen(dark ? QColor(252, 165, 165) : QColor(183, 28, 28));
            p.drawText(QPointF(pt.x() + 9, pt.y() - 8), label);
        }
    };

    for (const auto& s : stns) {
        QString lbl = QString("%1 (%2, %3)")
            .arg(QString::fromStdString(s.stationName))
            .arg(s.dispEasting, 0, 'f', m_result.decimalPlaces)
            .arg(s.dispNorthing, 0, 'f', m_result.decimalPlaces);
        drawVertex(s.eastingRaw, s.northingRaw, lbl);
    }
    if (m_result.traverseType != TraverseType::ClosedLoop) {
        QString endLbl = QString("%1 (%2, %3)")
            .arg(m_result.traverseType == TraverseType::Link ? "END" : "FINAL")
            .arg(m_result.dispClosingEasting, 0, 'f', m_result.decimalPlaces)
            .arg(m_result.dispClosingNorthing, 0, 'f', m_result.decimalPlaces);
        drawVertex(m_result.closingEastingRaw, m_result.closingNorthingRaw, endLbl);
    }

    // North Arrow
    QPointF na(sz.width() - 42.0, 56.0);
    p.setPen(QPen(dark ? Qt::white : Qt::black, 2.0));
    p.drawLine(QPointF(na.x(), na.y() + 20), QPointF(na.x(), na.y() - 18));
    p.drawLine(QPointF(na.x(), na.y() - 18), QPointF(na.x() - 7, na.y() - 5));
    p.drawLine(QPointF(na.x(), na.y() - 18), QPointF(na.x() + 7, na.y() - 5));
    p.drawText(QPointF(na.x() - 5, na.y() - 24), "N");
}

PlotWidget::PlotWidget(QWidget* parent) : QWidget(parent) {
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(10, 10, 10, 10);
    lay->setSpacing(8);

    auto* topBar = new QHBoxLayout();
    m_infoLabel = new QLabel("Traverse Sketch / Plot Preview", this);
    m_infoLabel->setWordWrap(true);
    m_infoLabel->setStyleSheet("font-weight: 600;");
    topBar->addWidget(m_infoLabel, 1);

    auto* chkGrid = new QCheckBox("Grid", this); chkGrid->setChecked(true);
    auto* chkLabels = new QCheckBox("Labels", this); chkLabels->setChecked(true);
    auto* chkUnadj = new QCheckBox("Unadjusted", this); chkUnadj->setChecked(false);
    auto* btnZoomIn = new QPushButton("+", this); btnZoomIn->setMaximumWidth(36);
    auto* btnZoomOut = new QPushButton("-", this); btnZoomOut->setMaximumWidth(36);
    auto* btnFit = new QPushButton("Fit", this);
    auto* btnPng = new QPushButton("Export PNG", this);

    topBar->addWidget(chkGrid);
    topBar->addWidget(chkLabels);
    topBar->addWidget(chkUnadj);
    topBar->addWidget(btnZoomIn);
    topBar->addWidget(btnZoomOut);
    topBar->addWidget(btnFit);
    topBar->addWidget(btnPng);
    lay->addLayout(topBar);

    m_canvas = new TraverseCanvas(this);
    lay->addWidget(m_canvas, 1);

    connect(chkGrid, &QCheckBox::toggled, m_canvas, &TraverseCanvas::setShowGrid);
    connect(chkLabels, &QCheckBox::toggled, m_canvas, &TraverseCanvas::setShowLabels);
    connect(chkUnadj, &QCheckBox::toggled, m_canvas, &TraverseCanvas::setShowUnadjusted);
    connect(btnZoomIn, &QPushButton::clicked, this, [this]() { m_canvas->zoomBy(1.25); });
    connect(btnZoomOut, &QPushButton::clicked, this, [this]() { m_canvas->zoomBy(0.8); });
    connect(btnFit, &QPushButton::clicked, m_canvas, &TraverseCanvas::resetView);
    connect(btnPng, &QPushButton::clicked, this, [this]() {
        QString path = QFileDialog::getSaveFileName(this, "Export Traverse Plot PNG", "traverse_plot.png", "PNG Image (*.png)");
        if (!path.isEmpty()) {
            if (!m_canvas->exportPng(path)) {
                QMessageBox::warning(this, "Export Failed", "Could not save PNG image.");
            }
        }
    });
}

void PlotWidget::setResult(const TraverseResult& r) {
    m_canvas->setResult(r);
    if (!r.isValid) {
        m_infoLabel->setText("Traverse Plot Preview (compute a valid traverse to render)");
        return;
    }
    const QString u = UnitConverter::unitSymbol(r.distanceUnit);
    const QString a = UnitConverter::areaUnitSymbol(r.distanceUnit);
    m_infoLabel->setText(QString("Perimeter: %1 %2  |  Area: %3 %4 (%5 ha)  |  Drag to pan, Scroll/Buttons to zoom")
        .arg(r.totalDistance, 0, 'f', r.decimalPlaces)
        .arg(u)
        .arg(r.areaSqUnits, 0, 'f', 3)
        .arg(a)
        .arg(r.areaHectares, 0, 'f', 5));
}

} // namespace traverse
