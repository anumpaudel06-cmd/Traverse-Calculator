#ifndef COMPARISON_WIDGET_H
#define COMPARISON_WIDGET_H

#include "../io/JsonStorage.h"
#include "../core/TraverseTypes.h"

#include <QComboBox>
#include <QLabel>
#include <QTableWidget>
#include <QWidget>

namespace traverse {

class ComparisonWidget : public QWidget {
    Q_OBJECT
public:
    explicit ComparisonWidget(QWidget* parent = nullptr);

    void setContext(const SavedProject& currentProject, const QVector<SavedProject>& allProjects);

private slots:
    void runComparison();

private:
    SavedProject m_currentProject;
    QVector<SavedProject> m_allProjects;

    QComboBox* m_modeCombo = nullptr;
    QComboBox* m_secondProjCombo = nullptr;
    QTableWidget* m_summaryTable = nullptr;
    QTableWidget* m_stationTable = nullptr;
    QLabel* m_noteLabel = nullptr;

    void setupUi();
};

} // namespace traverse

#endif // COMPARISON_WIDGET_H
