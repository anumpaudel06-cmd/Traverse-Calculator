#include <QtTest/QtTest>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include "core/AngleUtils.h"
#include "core/TraverseEngine.h"
#include "core/UnitConverter.h"
#include "io/FormPdfExporter.h"
#include "io/JsonStorage.h"
#include "io/SpreadsheetIo.h"
#include "ui/MainWindow.h"

using namespace traverse;

class TestTraverse : public QObject {
    Q_OBJECT

private slots:
    void testMandatory5StationWholeSecondAndDecimalSecond();
    void testLegacyBaselineCompatibility();
    void testLegacyBowditchAndTransitAndDeflection();
    void testAdvancedLinkAndOpenTraverses();
    void testDirectBearingsAndFeetUnits();
    void testAngleParserAndBearingConverter();
    void testJsonPersistenceBackupAndRecovery();
    void testBaselineJsonCompatibility();
    void testCsvXlsxTemplateAndResultsRoundTrip();
    void testPdfExportA4AndA3();
    void testMainWindowStartupAndStateRestore();
};

void TestTraverse::testMandatory5StationWholeSecondAndDecimalSecond() {
    std::vector<StationInput> stns;
    TraverseProjectConfig cfg = TraverseEngine::createMandatoryTestProject(stns);

    // 1. Whole-second deterministic remainder distribution
    cfg.angularPrecisionMode = AngularPrecisionMode::WholeSeconds;
    TraverseResult rWhole = TraverseEngine::compute(cfg, stns);
    QVERIFY(rWhole.isValid);
    QCOMPARE(rWhole.stations.size(), size_t(5));

    // Observed sum: 539° 59' 21"
    QCOMPARE(QString::fromStdString(rWhole.sumObsAnglesDms), QString("539° 59' 21\""));
    // Theoretical sum: 540° 00' 00"
    QCOMPARE(QString::fromStdString(rWhole.theoreticalAngleSumDms), QString("540° 00' 00\""));
    // Total correction needed: +39" (error obs-theo = -39")
    QVERIFY(std::abs(rWhole.totalAngleCorrectionSec - 39.0) < 1e-6);
    QVERIFY(std::abs(rWhole.angularMisclosureSec + 39.0) < 1e-6);

    // Whole-second corrections: +8", +8", +8", +8", +7"
    QCOMPARE(QString::fromStdString(rWhole.stations[0].angleCorrectionText), QString("+8\""));
    QCOMPARE(QString::fromStdString(rWhole.stations[1].angleCorrectionText), QString("+8\""));
    QCOMPARE(QString::fromStdString(rWhole.stations[2].angleCorrectionText), QString("+8\""));
    QCOMPARE(QString::fromStdString(rWhole.stations[3].angleCorrectionText), QString("+8\""));
    QCOMPARE(QString::fromStdString(rWhole.stations[4].angleCorrectionText), QString("+7\""));

    // Adjusted angles:
    QCOMPARE(QString::fromStdString(rWhole.stations[0].corrAngleDms), QString("97° 39' 33\""));
    QCOMPARE(QString::fromStdString(rWhole.stations[1].corrAngleDms), QString("112° 06' 48\""));
    QCOMPARE(QString::fromStdString(rWhole.stations[2].corrAngleDms), QString("125° 59' 04\""));
    QCOMPARE(QString::fromStdString(rWhole.stations[3].corrAngleDms), QString("105° 40' 14\""));
    QCOMPARE(QString::fromStdString(rWhole.stations[4].corrAngleDms), QString("98° 34' 21\""));

    // Adjusted sum: exactly 540°00'00"
    QCOMPARE(QString::fromStdString(rWhole.sumCorrAnglesDms), QString("540° 00' 00\""));
    QVERIFY(std::abs(rWhole.sumCorrAnglesDeg - 540.0) < 1e-10);

    // 2. Decimal-second equal correction: +7.8" per angle
    cfg.angularPrecisionMode = AngularPrecisionMode::DecimalSeconds;
    TraverseResult rDec = TraverseEngine::compute(cfg, stns);
    QVERIFY(rDec.isValid);
    for (int i = 0; i < 5; ++i) {
        QVERIFY(std::abs(rDec.stations[i].angleCorrectionSec - 7.8) < 1e-8);
    }
    QVERIFY(std::abs(rDec.sumCorrAnglesDeg - 540.0) < 1e-10);
    QCOMPARE(QString::fromStdString(rDec.sumCorrAnglesDms), QString("540° 00' 00.00\""));
}

void TestTraverse::testLegacyBaselineCompatibility() {
    TraverseProjectConfig cfg = TraverseEngine::createSampleProject();
    auto stns = TraverseEngine::createSampleStations();

    cfg.engineVersion = EngineVersion::Legacy;
    TraverseResult rLeg = TraverseEngine::compute(cfg, stns);
    QVERIFY(rLeg.isValid);
    QCOMPARE(rLeg.stations.size(), size_t(5));
    QVERIFY(std::abs(rLeg.sumDispAdjDeltaE) < 1e-9);
    QVERIFY(std::abs(rLeg.sumDispAdjDeltaN) < 1e-9);
    QVERIFY(std::abs(rLeg.coordClosureErrE) < 1e-9);
    QVERIFY(std::abs(rLeg.coordClosureErrN) < 1e-9);
    QVERIFY(rLeg.areaSqM > 1000.0);

    cfg.engineVersion = EngineVersion::Advanced;
    TraverseResult rAdv = TraverseEngine::compute(cfg, stns);
    QVERIFY(rAdv.isValid);
    QVERIFY(std::abs(rLeg.areaSqM - rAdv.areaSqM) < 1e-6);
    QVERIFY(std::abs(rLeg.linearMisclosure - rAdv.linearMisclosure) < 1e-8);
}

void TestTraverse::testLegacyBowditchAndTransitAndDeflection() {
    TraverseProjectConfig cfg = TraverseEngine::createSampleProject();
    auto stns = TraverseEngine::createSampleStations();

    cfg.engineVersion = EngineVersion::Legacy;
    cfg.adjustmentMethod = AdjustmentMethod::Transit;
    TraverseResult rTransit = TraverseEngine::compute(cfg, stns);
    QVERIFY(rTransit.isValid);
    QVERIFY(std::abs(rTransit.coordClosureErrE) < 1e-9);
    QVERIFY(std::abs(rTransit.coordClosureErrN) < 1e-9);

    // Test 4-station deflection angle square traverse (clockwise)
    TraverseProjectConfig dCfg = cfg;
    dCfg.angleType = AngleType::Deflection;
    dCfg.traverseDirection = TraverseDirection::Clockwise;
    dCfg.obsDirection = ObsDirection::Clockwise;
    dCfg.initBearingDeg = 0; dCfg.initBearingMin = 0; dCfg.initBearingSec = 0;
    std::vector<StationInput> sq(4);
    for (int i = 0; i < 4; ++i) {
        sq[i].stationName = std::string(1, 'A' + i);
        sq[i].angleDeg = 90; sq[i].angleMin = 0; sq[i].angleSec = 0;
        sq[i].deflectionDir = 1;
        sq[i].distance = 100.0;
    }
    TraverseResult rSq = TraverseEngine::compute(dCfg, sq);
    QVERIFY(rSq.isValid);
    QVERIFY(rSq.isExactClosure);
    QVERIFY(std::abs(rSq.areaSqM - 10000.0) < 1e-4);
}

void TestTraverse::testAdvancedLinkAndOpenTraverses() {
    // Link traverse: 2 legs going North 100m then East 100m from (1000,1000) to (1100,1100)
    TraverseProjectConfig cfg;
    cfg.engineVersion = EngineVersion::Advanced;
    cfg.traverseType = TraverseType::Link;
    cfg.angleType = AngleType::Interior;
    cfg.obsDirection = ObsDirection::Clockwise;
    cfg.initBearingDeg = 0; cfg.initBearingMin = 0; cfg.initBearingSec = 0;
    cfg.initEasting = 1000.0;
    cfg.initNorthing = 1000.0;
    cfg.hasClosingCoords = true;
    cfg.endEasting = 1101.0; // slight 1m discrepancy to verify Bowditch distribution
    cfg.endNorthing = 1100.0;
    cfg.hasClosingBearing = true;
    cfg.endBearingDeg = 90; cfg.endBearingMin = 0; cfg.endBearingSec = 0;
    cfg.minRelativePrecision = 0;

    std::vector<StationInput> stns(2);
    stns[0].stationName = "S1"; stns[0].hasAngle = false; stns[0].distance = 100.0;
    stns[1].stationName = "S2"; stns[1].angleDeg = 270; stns[1].angleMin = 0; stns[1].angleSec = 0; stns[1].distance = 100.0;

    TraverseResult rLink = TraverseEngine::compute(cfg, stns);
    QVERIFY(rLink.isValid);
    QVERIFY(std::abs(rLink.dispClosingEasting - 1101.0) < 1e-6);
    QVERIFY(std::abs(rLink.dispClosingNorthing - 1100.0) < 1e-6);
    QVERIFY(std::abs(rLink.linearMisclosure - 1.0) < 1e-6);

    // Open traverse
    cfg.traverseType = TraverseType::Open;
    cfg.hasClosingCoords = false;
    cfg.hasClosingBearing = false;
    TraverseResult rOpen = TraverseEngine::compute(cfg, stns);
    QVERIFY(rOpen.isValid);
    QVERIFY(std::abs(rOpen.dispClosingEasting - 1100.0) < 1e-6);
    QVERIFY(std::abs(rOpen.dispClosingNorthing - 1100.0) < 1e-6);
}

void TestTraverse::testDirectBearingsAndFeetUnits() {
    TraverseProjectConfig cfg;
    cfg.engineVersion = EngineVersion::Advanced;
    cfg.traverseType = TraverseType::ClosedLoop;
    cfg.angleType = AngleType::Bearing;
    cfg.angleInputMode = AngleInputMode::DecimalDegrees;
    cfg.distanceUnit = DistanceUnit::Feet;
    cfg.initEasting = 5000.0;
    cfg.initNorthing = 5000.0;
    cfg.minRelativePrecision = 0;

    std::vector<StationInput> stns(4);
    double brgs[4] = {0.0, 90.0, 180.0, 270.0};
    for (int i = 0; i < 4; ++i) {
        stns[i].stationName = std::string(1, 'P' + i);
        stns[i].angleDecimalDeg = brgs[i];
        stns[i].distance = 100.0;
    }
    TraverseResult r = TraverseEngine::compute(cfg, stns);
    QVERIFY(r.isValid);
    QVERIFY(r.isExactClosure);
    QVERIFY(std::abs(r.areaSqUnits - 10000.0) < 1e-6);
    QVERIFY(std::abs(r.areaSqM - UnitConverter::convertArea(10000.0, DistanceUnit::Feet, DistanceUnit::Meters)) < 1e-4);
}

void TestTraverse::testAngleParserAndBearingConverter() {
    ParsedAngle p1 = parseAngleString("97°39'25\"");
    QVERIFY(p1.valid);
    QCOMPARE(p1.deg, 97);
    QCOMPARE(p1.min, 39);
    QVERIFY(std::abs(p1.sec - 25.0) < 1e-6);

    ParsedAngle p2 = parseAngleString("N 45° 30' 00\" E");
    QVERIFY(p2.valid);
    QVERIFY(p2.isQuadrantBearing);
    QVERIFY(std::abs(p2.decimalDeg - 45.5) < 1e-8);

    ParsedAngle p3 = parseAngleString("S 30° 00' 00\" W");
    QVERIFY(p3.valid);
    QVERIFY(std::abs(p3.decimalDeg - 210.0) < 1e-8);

    QCOMPARE(QString::fromStdString(formatQuadrantBearing(210.0, true)), QString("S 30° 00' 00\" W"));
}

void TestTraverse::testJsonPersistenceBackupAndRecovery() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    JsonStorage storage(tmp.path());
    WorkspaceState ws;
    ws.activeTab = 2;
    ws.themeMode = ThemeMode::Dark;
    ws.engineVersion = EngineVersion::Legacy;
    ws.scrollPositions[0] = 145;

    SavedProject proj;
    proj.config = TraverseEngine::createSampleProject();
    proj.config.id = "proj-1";
    proj.stations = TraverseEngine::createSampleStations();
    proj.formState.headerOrg = "Custom Survey Dept";
    proj.formState.cellOverrides["0:17"] = "Edited Remark";
    ws.activeProjectId = "proj-1";

    QVERIFY(storage.saveProject(proj));
    QVERIFY(storage.saveWorkspace(ws));

    // Save project a second time so .bak exists, then corrupt primary JSON!
    proj.config.projectName = "Updated Name";
    QVERIFY(storage.saveProject(proj));
    QFile primary(tmp.path() + "/projects/proj-1.json");
    QVERIFY(primary.open(QIODevice::WriteOnly));
    primary.write("{corrupted_json!!!");
    primary.close();

    bool recovered = false;
    SavedProject loaded;
    QVERIFY(storage.loadProject("proj-1", loaded, &recovered));
    QVERIFY(recovered);
    QCOMPARE(loaded.formState.headerOrg, QString("Custom Survey Dept"));
    QCOMPARE(loaded.formState.cellOverrides.value("0:17"), QString("Edited Remark"));

    WorkspaceState loadedWs = storage.loadWorkspace();
    QCOMPARE(loadedWs.activeTab, 2);
    QCOMPARE(loadedWs.themeMode, ThemeMode::Dark);
    QCOMPARE(loadedWs.engineVersion, EngineVersion::Legacy);
    QCOMPARE(loadedWs.scrollPositions.value(0), 145);

    // Full backup export & restore
    QString backupFile = tmp.path() + "/full_backup.json";
    QString err;
    QVERIFY(storage.exportFullBackup(backupFile, err));
    QVERIFY(storage.importFullBackup(backupFile, true, err));
}

void TestTraverse::testBaselineJsonCompatibility() {
    // Baseline .travproj JSON from lib/models.dart
    QByteArray legacyJson = R"({
        "projectName": "Old Flutter Project",
        "computedBy": "Student A",
        "initBearingDeg": "72",
        "initBearingMin": "15",
        "initBearingSec": "20",
        "initEasting": "1000.000",
        "initNorthing": "1000.000",
        "angleType": 0,
        "obsDirection": 0,
        "traverseDirection": 1,
        "adjustmentMethod": 0,
        "decimalPlaces": 3,
        "stations": [
            {"stationName": "A", "angleDeg": "108", "angleMin": "24", "angleSec": "15", "distance": "120.0", "elevation": "256.45", "remarks": "BM"}
        ]
    })";
    SavedProject proj;
    QString err;
    QVERIFY(JsonStorage::deserializeProjectJson(legacyJson, proj, err));
    QCOMPARE(QString::fromStdString(proj.config.projectName), QString("Old Flutter Project"));
    QCOMPARE(proj.config.initBearingDeg, 72);
    QCOMPARE(proj.stations.size(), size_t(1));
    QCOMPARE(QString::fromStdString(proj.stations[0].stationName), QString("A"));
    QVERIFY(std::abs(proj.stations[0].distance - 120.0) < 1e-6);
}

void TestTraverse::testCsvXlsxTemplateAndResultsRoundTrip() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    QString tplPath = tmp.path() + "/template.xlsx";
    QString err;
    QVERIFY(SpreadsheetIo::exportTemplateXlsx(tplPath, err));
    QVERIFY(QFile::exists(tplPath));

    SpreadsheetWorkbook wb = SpreadsheetIo::readXlsx(tplPath);
    QVERIFY(wb.ok);
    QCOMPARE(wb.sheets.size(), 1);

    int hdrIdx = SpreadsheetIo::detectHeaderRowIndex(wb.sheets[0]);
    auto mapping = SpreadsheetIo::autoDetectColumns(wb.sheets[0], hdrIdx);
    auto rows = SpreadsheetIo::parseSheetRows(wb.sheets[0], hdrIdx + 1, mapping,
                                              AngleType::Interior, AngleInputMode::DMS);
    QCOMPARE(rows.size(), 5);
    for (const auto& r : rows) {
        QVERIFY(r.valid);
    }

    // Export CSV and re-import
    SavedProject proj;
    proj.config = TraverseEngine::createSampleProject();
    proj.stations = TraverseEngine::createSampleStations();
    TraverseResult res = TraverseEngine::compute(proj.config, proj.stations);
    QVERIFY(res.isValid);

    QString csvPath = tmp.path() + "/out.csv";
    QVERIFY(SpreadsheetIo::exportCsv(csvPath, res, err));
    SpreadsheetWorkbook csvWb = SpreadsheetIo::readCsv(csvPath);
    QVERIFY(csvWb.ok);
    QVERIFY(csvWb.sheets[0].rows.size() >= 6);

    QString resXlsx = tmp.path() + "/results.xlsx";
    QVERIFY(SpreadsheetIo::exportResultsXlsx(resXlsx, proj, res, err));
    QVERIFY(QFile::exists(resXlsx));
}

void TestTraverse::testPdfExportA4AndA3() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    SavedProject proj;
    proj.config = TraverseEngine::createSampleProject();
    proj.stations = TraverseEngine::createSampleStations();
    TraverseResult res = TraverseEngine::compute(proj.config, proj.stations);
    QVERIFY(res.isValid);

    QStringList headers = {"S.N", "Station", "Line", "Bearing", "Distance", "Easting", "Northing"};
    QVector<QStringList> rows;
    for (const auto& s : res.stations) {
        rows.append({
            QString::number(s.index + 1),
            QString::fromStdString(s.stationName),
            QString::fromStdString(s.lineName),
            QString::fromStdString(s.bearingDms),
            QString::number(s.distance, 'f', 3),
            QString::number(s.dispEasting, 'f', 3),
            QString::number(s.dispNorthing, 'f', 3)
        });
    }

    QString pdfA4 = tmp.path() + "/form_a4.pdf";
    QString err;
    QVERIFY(FormPdfExporter::exportPdf(pdfA4, proj, res, headers, rows, {false, true}, err));
    QFile f1(pdfA4);
    QVERIFY(f1.open(QIODevice::ReadOnly));
    QByteArray b1 = f1.readAll();
    QVERIFY(b1.startsWith("%PDF-"));
    QVERIFY(b1.size() > 1000);

    QString pdfA3 = tmp.path() + "/form_a3.pdf";
    QVERIFY(FormPdfExporter::exportPdf(pdfA3, proj, res, headers, rows, {true, false}, err));
    QFile f2(pdfA3);
    QVERIFY(f2.open(QIODevice::ReadOnly));
    QVERIFY(f2.readAll().startsWith("%PDF-"));
}

void TestTraverse::testMainWindowStartupAndStateRestore() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    {
        MainWindow win(tmp.path());
        win.show();
        QTest::qWait(50);
        win.close();
    }
    // Verify workspace & project JSON were persisted on close
    JsonStorage storage(tmp.path());
    WorkspaceState ws = storage.loadWorkspace();
    QVERIFY(!ws.activeProjectId.isEmpty());
    QVERIFY(!storage.listProjects().isEmpty());
}

QTEST_MAIN(TestTraverse)
#include "test_traverse.moc"
