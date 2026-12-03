#ifndef COORDINATES_WIDGET_H
#define COORDINATES_WIDGET_H

#include "../core/TraverseTypes.h"
#include <QLabel>
#include <QTableWidget>
#include <QWidget>

namespace traverse {

class CoordinatesWidget : public QWidget {
    Q_OBJECT
public:
    explicit CoordinatesWidget(QWidget* parent = nullptr);
    void setResult(const TraverseResult& result);

private slots:
    void copyAllTsv();
    void copyAllCsv();
    void copySelected();

private:
    QTableWidget* m_table = nullptr;
    QLabel* m_statusLabel = nullptr;
};

} // namespace traverse

#endif // COORDINATES_WIDGET_H
