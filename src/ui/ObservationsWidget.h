#ifndef OBSERVATIONS_WIDGET_H
#define OBSERVATIONS_WIDGET_H

#include "../io/JsonStorage.h"
#include "../core/TraverseTypes.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTableWidget>
#include <QUndoStack>
#include <QWidget>

namespace traverse {

class ObservationsWidget : public QWidget {
    Q_OBJECT
public:
    explicit ObservationsWidget(QUndoStack* undoStack, QWidget* parent = nullptr);

    void loadFromProject(const SavedProject& project);
    void writeToProject(SavedProject& project) const;
    void updateResultSummary(const TraverseResult& result);

    int scrollPosition() const;
    void setScrollPosition(int pos);

    void addStationRow();
    void removeSelectedStationRow();
    void setCompactMode(bool compact);

signals:
    void dataChanged(bool triggerLiveCompute);
    void computeRequested();
    void importRequested();
    void exportTemplateRequested();
    void loadMandatoryTestRequested();

private slots:
    void onConfigFieldEdited();
    void onModeChanged();
    void onTableItemChanged(QTableWidgetItem* item);

private:
    QUndoStack* m_undoStack = nullptr;
    bool m_suppressSignals = false;
    QScrollArea* m_scrollArea = nullptr;

    // Metadata
    QLineEdit* m_projectName = nullptr;
    QLineEdit* m_location = nullptr;
    QLineEdit* m_date = nullptr;
    QLineEdit* m_surveyor = nullptr;
    QLineEdit* m_instrument = nullptr;
    QLineEdit* m_computedBy = nullptr;
    QLineEdit* m_checkedBy = nullptr;

    // Traverse settings
    QComboBox* m_traverseType = nullptr;
    QComboBox* m_angleType = nullptr;
    QComboBox* m_angleInputMode = nullptr;
    QComboBox* m_angPrecMode = nullptr;
    QComboBox* m_obsDir = nullptr;
    QComboBox* m_travDir = nullptr;
    QComboBox* m_adjMethod = nullptr;
    QComboBox* m_distUnit = nullptr;
    QComboBox* m_decimals = nullptr;

    // Initial & Link closing
    QLineEdit* m_initBDeg = nullptr;
    QLineEdit* m_initBMin = nullptr;
    QLineEdit* m_initBSec = nullptr;
    QLineEdit* m_initBDD = nullptr;
    QLineEdit* m_initE = nullptr;
    QLineEdit* m_initN = nullptr;
    QLineEdit* m_initZ = nullptr;

    QWidget* m_linkGroup = nullptr;
    QLineEdit* m_endE = nullptr;
    QLineEdit* m_endN = nullptr;
    QCheckBox* m_hasEndBearing = nullptr;
    QLineEdit* m_endBDeg = nullptr;
    QLineEdit* m_endBMin = nullptr;
    QLineEdit* m_endBSec = nullptr;
    QLineEdit* m_endBDD = nullptr;

    // Tolerances
    QLineEdit* m_angConstA = nullptr;
    QLineEdit* m_legacyMaxSec = nullptr;
    QLineEdit* m_minRelPrec = nullptr;
    QLineEdit* m_coordTol = nullptr;

    // Station table & controls
    QTableWidget* m_table = nullptr;
    QPushButton* m_btnAdd = nullptr;
    QPushButton* m_btnInsert = nullptr;
    QPushButton* m_btnRemove = nullptr;
    QPushButton* m_btnCompute = nullptr;
    QLabel* m_summaryLabel = nullptr;

    std::vector<StationInput> m_cachedStations;

    void setupUi();
    void rebuildTable();
    void updateColumnVisibility();
    void refreshInitBearingVisibility();
    StationInput rowToStation(int row) const;
    void applyStationToRow(int row, const StationInput& st);
};

} // namespace traverse

#endif // OBSERVATIONS_WIDGET_H
