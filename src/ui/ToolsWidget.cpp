#include "ToolsWidget.h"
#include "../core/AngleUtils.h"
#include "../core/UnitConverter.h"

#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QPushButton>
#include <QScrollArea>
#include <QScroller>
#include <QVBoxLayout>

namespace traverse {

ToolsWidget::ToolsWidget(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    QScroller::grabGesture(scroll->viewport(), QScroller::LeftMouseButtonGesture);

    auto* content = new QWidget(scroll);
    auto* lay = new QVBoxLayout(content);
    lay->setContentsMargins(14, 14, 14, 14);
    lay->setSpacing(14);

    // 1. Bearing & Angle Converter
    auto* bGroup = new QGroupBox("Bearing & Angle Converter (WCB, QB, Azimuth, DMS, Decimal Degrees)", content);
    auto* bGrid = new QGridLayout(bGroup);
    bGrid->setSpacing(8);

    m_bearingInput = new QLineEdit(bGroup);
    m_bearingInput->setPlaceholderText("Enter e.g. 125° 30' 45\", 125.5125, S 54° 29' 15\" E, or N45.5W");
    m_bearingInput->setText("72° 15' 20\"");

    m_wcbDmsOut = new QLabel(bGroup); m_wcbDmsOut->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_wcbDdOut = new QLabel(bGroup); m_wcbDdOut->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_qbOut = new QLabel(bGroup); m_qbOut->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_azOut = new QLabel(bGroup); m_azOut->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_backBearingOut = new QLabel(bGroup); m_backBearingOut->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_radGradOut = new QLabel(bGroup); m_radGradOut->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_bearingErr = new QLabel(bGroup);
    m_bearingErr->setStyleSheet("color: #dc2626; font-weight: 600;");

    bGrid->addWidget(new QLabel("Input Bearing / Angle:"), 0, 0);
    bGrid->addWidget(m_bearingInput, 0, 1, 1, 3);
    bGrid->addWidget(new QLabel("Whole Circle Bearing (DMS):"), 1, 0); bGrid->addWidget(m_wcbDmsOut, 1, 1);
    bGrid->addWidget(new QLabel("Decimal Degrees (Azimuth):"), 1, 2); bGrid->addWidget(m_wcbDdOut, 1, 3);
    bGrid->addWidget(new QLabel("Quadrant Bearing (QB):"), 2, 0); bGrid->addWidget(m_qbOut, 2, 1);
    bGrid->addWidget(new QLabel("Azimuth (0-360°):"), 2, 2); bGrid->addWidget(m_azOut, 2, 3);
    bGrid->addWidget(new QLabel("Back Bearing (WCB / QB):"), 3, 0); bGrid->addWidget(m_backBearingOut, 3, 1);
    bGrid->addWidget(new QLabel("Radians / Gradians (gon):"), 3, 2); bGrid->addWidget(m_radGradOut, 3, 3);
    bGrid->addWidget(m_bearingErr, 4, 0, 1, 4);
    lay->addWidget(bGroup);

    // 2. Surveying Unit Converter
    auto* uGroup = new QGroupBox("Surveying Unit Converter (Distance, Area, Angle)", content);
    auto* uLay = new QVBoxLayout(uGroup);

    auto* uTop = new QHBoxLayout();
    m_unitVal = new QLineEdit("100.000", uGroup);
    m_unitType = new QComboBox(uGroup);
    m_unitType->addItems({
        "Distance: Meters -> Feet / km / yards",
        "Distance: Feet (Intl) -> Meters / US Survey Feet",
        "Area: Square Meters -> Hectares / Acres / Sq. Feet",
        "Area: Square Feet -> Sq. Meters / Acres / Hectares",
        "Area: Hectares -> Sq. Meters / Acres",
        "Angle: Decimal Degrees -> DMS / Radians / Gradians"
    });
    uTop->addWidget(new QLabel("Value:"));
    uTop->addWidget(m_unitVal);
    uTop->addWidget(new QLabel("Conversion:"));
    uTop->addWidget(m_unitType, 1);
    uLay->addLayout(uTop);

    m_unitResult = new QLabel(uGroup);
    m_unitResult->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_unitResult->setWordWrap(true);
    m_unitResult->setStyleSheet("padding: 10px; font-family: monospace; font-size: 13px;");
    uLay->addWidget(m_unitResult);

    auto* projBtnRow = new QHBoxLayout();
    auto* btnToFt = new QPushButton("Convert Active Project Coordinates & Distances: Meters -> Feet", uGroup);
    auto* btnToM = new QPushButton("Convert Active Project Coordinates & Distances: Feet -> Meters", uGroup);
    projBtnRow->addWidget(btnToFt);
    projBtnRow->addWidget(btnToM);
    projBtnRow->addStretch();
    uLay->addLayout(projBtnRow);

    lay->addWidget(uGroup);
    lay->addStretch();

    scroll->setWidget(content);
    root->addWidget(scroll);

    connect(m_bearingInput, &QLineEdit::textChanged, this, &ToolsWidget::updateBearingFromInput);
    connect(m_unitVal, &QLineEdit::textChanged, this, &ToolsWidget::updateUnitConversion);
    connect(m_unitType, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &ToolsWidget::updateUnitConversion);
    connect(btnToFt, &QPushButton::clicked, this, [this]() { emit convertProjectUnitsRequested(true); });
    connect(btnToM, &QPushButton::clicked, this, [this]() { emit convertProjectUnitsRequested(false); });

    updateBearingFromInput();
    updateUnitConversion();
}

void ToolsWidget::updateBearingFromInput() {
    ParsedAngle pa = parseAngleString(m_bearingInput->text().toStdString());
    if (!pa.valid) {
        m_bearingErr->setText(QString::fromStdString(pa.errorMessage));
        return;
    }
    m_bearingErr->clear();

    double wcb = normalizeBearing(pa.decimalDeg);
    double back = normalizeBearing(wcb + 180.0);
    m_wcbDmsOut->setText(QString::fromStdString(formatDms(wcb, true, false, false)));
    m_wcbDdOut->setText(QString::number(wcb, 'f', 8) + "°");
    m_qbOut->setText(QString::fromStdString(formatQuadrantBearing(wcb, false)));
    m_azOut->setText(QString("%1 (%2°)").arg(QString::fromStdString(formatDms(wcb, true, false, false))).arg(wcb, 0, 'f', 6));
    m_backBearingOut->setText(QString("%1  |  %2")
        .arg(QString::fromStdString(formatDms(back, true, false, false)),
             QString::fromStdString(formatQuadrantBearing(back, false))));
    m_radGradOut->setText(QString("%1 rad  |  %2 gon")
        .arg(degToRad(wcb), 0, 'f', 8)
        .arg(degToGrad(wcb), 0, 'f', 6));
}

void ToolsWidget::updateUnitConversion() {
    bool ok = false;
    double val = m_unitVal->text().trimmed().toDouble(&ok);
    if (!ok) {
        m_unitResult->setText("Enter a valid numeric value.");
        return;
    }

    int idx = m_unitType->currentIndex();
    QString out;
    if (idx == 0) {
        double ft = UnitConverter::convertDistance(val, DistanceUnit::Meters, DistanceUnit::Feet);
        double usFt = val / UnitConverter::METERS_PER_US_SURVEY_FOOT;
        out = QString("%1 m = %2 ft (Intl) = %3 US Survey ft = %4 km = %5 yd")
            .arg(val, 0, 'f', 6).arg(ft, 0, 'f', 6).arg(usFt, 0, 'f', 6)
            .arg(val / 1000.0, 0, 'f', 6).arg(ft / 3.0, 0, 'f', 6);
    } else if (idx == 1) {
        double m = UnitConverter::convertDistance(val, DistanceUnit::Feet, DistanceUnit::Meters);
        double usM = val * UnitConverter::METERS_PER_US_SURVEY_FOOT;
        out = QString("%1 ft = %2 m (Intl)  |  %1 US Survey ft = %3 m")
            .arg(val, 0, 'f', 6).arg(m, 0, 'f', 6).arg(usM, 0, 'f', 6);
    } else if (idx == 2) {
        double ha = val / 10000.0;
        double ac = val / UnitConverter::SQ_METERS_PER_ACRE;
        double sqft = UnitConverter::convertArea(val, DistanceUnit::Meters, DistanceUnit::Feet);
        out = QString("%1 m\xC2\xB2 = %2 ha = %3 acres = %4 ft\xC2\xB2")
            .arg(val, 0, 'f', 4).arg(ha, 0, 'f', 6).arg(ac, 0, 'f', 6).arg(sqft, 0, 'f', 4);
    } else if (idx == 3) {
        double sqm = UnitConverter::convertArea(val, DistanceUnit::Feet, DistanceUnit::Meters);
        double ac = val / UnitConverter::SQ_FEET_PER_ACRE;
        double ha = sqm / 10000.0;
        out = QString("%1 ft\xC2\xB2 = %2 m\xC2\xB2 = %3 acres = %4 ha")
            .arg(val, 0, 'f', 4).arg(sqm, 0, 'f', 4).arg(ac, 0, 'f', 6).arg(ha, 0, 'f', 6);
    } else if (idx == 4) {
        double sqm = val * 10000.0;
        double ac = sqm / UnitConverter::SQ_METERS_PER_ACRE;
        out = QString("%1 ha = %2 m\xC2\xB2 = %3 acres")
            .arg(val, 0, 'f', 6).arg(sqm, 0, 'f', 3).arg(ac, 0, 'f', 6);
    } else {
        out = QString("%1° = %2 = %3 rad = %4 gon")
            .arg(val, 0, 'f', 8)
            .arg(QString::fromStdString(formatDms(val, false, false, false)))
            .arg(degToRad(val), 0, 'f', 8)
            .arg(degToGrad(val), 0, 'f', 6);
    }
    m_unitResult->setText(out);
}

} // namespace traverse
