#ifndef TOOLS_WIDGET_H
#define TOOLS_WIDGET_H

#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QWidget>

namespace traverse {

class ToolsWidget : public QWidget {
    Q_OBJECT
public:
    explicit ToolsWidget(QWidget* parent = nullptr);

signals:
    void convertProjectUnitsRequested(bool toFeet);

private slots:
    void updateBearingFromInput();
    void updateUnitConversion();

private:
    QLineEdit* m_bearingInput = nullptr;
    QLabel* m_wcbDmsOut = nullptr;
    QLabel* m_wcbDdOut = nullptr;
    QLabel* m_qbOut = nullptr;
    QLabel* m_azOut = nullptr;
    QLabel* m_backBearingOut = nullptr;
    QLabel* m_radGradOut = nullptr;
    QLabel* m_bearingErr = nullptr;

    QLineEdit* m_unitVal = nullptr;
    QComboBox* m_unitType = nullptr;
    QLabel* m_unitResult = nullptr;
};

} // namespace traverse

#endif // TOOLS_WIDGET_H
