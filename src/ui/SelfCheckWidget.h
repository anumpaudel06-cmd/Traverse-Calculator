#ifndef SELF_CHECK_WIDGET_H
#define SELF_CHECK_WIDGET_H

#include "../core/TraverseTypes.h"
#include <QDoubleSpinBox>
#include <QLabel>
#include <QSpinBox>
#include <QTableWidget>
#include <QWidget>

namespace traverse {

class SelfCheckWidget : public QWidget {
    Q_OBJECT
public:
    explicit SelfCheckWidget(QWidget* parent = nullptr);

    void setData(const TraverseProjectConfig& cfg, const TraverseResult& result);

signals:
    void precisionLimitsChanged(double angConstA, double legacyMaxSec, double minRelPrec, double coordTol, int decimals);

private slots:
    void onApplyLimits();

private:
    QLabel* m_overallBanner = nullptr;
    QTableWidget* m_table = nullptr;
    QDoubleSpinBox* m_spinA = nullptr;
    QDoubleSpinBox* m_spinLegacyMax = nullptr;
    QDoubleSpinBox* m_spinMinPrec = nullptr;
    QDoubleSpinBox* m_spinCoordTol = nullptr;
    QSpinBox* m_spinDecimals = nullptr;
    bool m_suppress = false;
};

} // namespace traverse

#endif // SELF_CHECK_WIDGET_H
