#ifndef PLOT_WIDGET_H
#define PLOT_WIDGET_H

#include "../core/TraverseTypes.h"
#include <QCheckBox>
#include <QLabel>
#include <QPointF>
#include <QWidget>

namespace traverse {

class TraverseCanvas : public QWidget {
    Q_OBJECT
public:
    explicit TraverseCanvas(QWidget* parent = nullptr);

    void setResult(const TraverseResult& result);
    void setShowGrid(bool show);
    void setShowLabels(bool show);
    void setShowUnadjusted(bool show);
    void zoomBy(double factor);
    void resetView();
    bool exportPng(const QString& filePath);

protected:
    void paintEvent(QPaintEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    TraverseResult m_result;
    bool m_showGrid = true;
    bool m_showLabels = true;
    bool m_showUnadjusted = false;
    double m_zoom = 1.0;
    QPointF m_pan{0.0, 0.0};
    bool m_dragging = false;
    QPoint m_lastMouse;

    void paintScene(QPainter& p, const QSize& sz);
};

class PlotWidget : public QWidget {
    Q_OBJECT
public:
    explicit PlotWidget(QWidget* parent = nullptr);
    void setResult(const TraverseResult& result);

private:
    QLabel* m_infoLabel = nullptr;
    TraverseCanvas* m_canvas = nullptr;
};

} // namespace traverse

#endif // PLOT_WIDGET_H
