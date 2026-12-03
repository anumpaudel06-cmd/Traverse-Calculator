#include "core/AngleUtils.h"
#include "core/TraverseEngine.h"
#include "core/UnitConverter.h"
#include "backend/BackendRpc.h"
#include "backend/PdfService.h"
#include "backend/SpreadsheetService.h"
#include "backend/StorageService.h"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
using namespace traverse;

#define CHECK(cond) do { if (!(cond)) { \
    std::cerr << "FAIL at line " << __LINE__ << ": " #cond "\n"; return 1; } } while(0)

int main() {
    // 1. Mandatory 5-station test (Whole-second & Decimal-second)
    {
        std::vector<StationInput> stns;
        TraverseProjectConfig cfg = TraverseEngine::createMandatoryTestProject(stns);
        cfg.angularPrecisionMode = AngularPrecisionMode::WholeSeconds;
        TraverseResult rW = TraverseEngine::compute(cfg, stns);
        CHECK(rW.isValid);
        CHECK(rW.sumObsAnglesDms == "539° 59' 21\"");
        CHECK(rW.theoreticalAngleSumDms == "540° 00' 00\"");
        CHECK(std::abs(rW.totalAngleCorrectionSec - 39.0) < 1e-6);
        CHECK(rW.stations[0].angleCorrectionText == "+8\"");
        CHECK(rW.stations[1].angleCorrectionText == "+8\"");
        CHECK(rW.stations[2].angleCorrectionText == "+8\"");
        CHECK(rW.stations[3].angleCorrectionText == "+8\"");
        CHECK(rW.stations[4].angleCorrectionText == "+7\"");
        CHECK(rW.stations[0].corrAngleDms == "97° 39' 33\"");
        CHECK(rW.stations[1].corrAngleDms == "112° 06' 48\"");
        CHECK(rW.stations[2].corrAngleDms == "125° 59' 04\"");
        CHECK(rW.stations[3].corrAngleDms == "105° 40' 14\"");
        CHECK(rW.stations[4].corrAngleDms == "98° 34' 21\"");
        CHECK(rW.sumCorrAnglesDms == "540° 00' 00\"");

        cfg.angularPrecisionMode = AngularPrecisionMode::DecimalSeconds;
        TraverseResult rD = TraverseEngine::compute(cfg, stns);
        CHECK(rD.isValid);
        for (int i = 0; i < 5; ++i) CHECK(std::abs(rD.stations[i].angleCorrectionSec - 7.8) < 1e-8);
        CHECK(rD.sumCorrAnglesDms == "540° 00' 00.00\"");
    }

    // 2. Any-Station Bearing Propagation (give bearing on station 2 or 4 instead of station 0!)
    {
        TraverseProjectConfig cfg = TraverseEngine::createSampleProject();
        auto stnsRef0 = TraverseEngine::createSampleStations();
        TraverseResult r0 = TraverseEngine::compute(cfg, stnsRef0);
        CHECK(r0.isValid);
        CHECK(r0.validationPassed);
        CHECK(r0.validationStatus == "PASS WITH WARNINGS");
        CHECK(r0.selfChecks.size() == 16);
        CHECK(r0.levelClosureStatus.find("missing elevation at station C") != std::string::npos);
        CHECK(!r0.roundingMismatchLines.empty());
        CHECK(!r0.roundingNote.empty());
        {
            std::string csv = SpreadsheetService::buildCsvBytes(r0);
            CHECK(csv.find(",N/A,No level obs") != std::string::npos);
            CHECK(csv.find("6,A,,,,,,,,,,,,,1000.000,1000.000,256.450,Closing") != std::string::npos);
            auto cfgFail = cfg;
            cfgFail.angularConstantA = 1.0; // Force angular tolerance hard error
            TraverseResult rFail = TraverseEngine::compute(cfgFail, stnsRef0);
            CHECK(!rFail.validationPassed);
            CHECK(rFail.validationStatus == "FAIL");
            CHECK(!rFail.hardErrors.empty());
            CHECK(SpreadsheetService::buildCsvBytes(rFail).empty());
        }

        // Now clear bearing on row 0 and enter the computed bearing on row 3 ('D')!
        auto stnsRef3 = stnsRef0;
        stnsRef3[0].hasBearing = false;
        stnsRef3[0].rawBearingText.clear();
        cfg.hasInitBearing = false;

        stnsRef3[3].hasBearing = true;
        stnsRef3[3].rawBearingText = r0.stations[3].bearingDms;

        TraverseResult r3 = TraverseEngine::compute(cfg, stnsRef3);
        CHECK(r3.isValid);
        CHECK(r3.referenceBearingIndex == 3);
        CHECK(r3.referenceStationName == "D");
        for (int i = 0; i < 5; ++i) {
            CHECK(std::abs(shortestAngularDiff(r3.stations[i].bearingDeg, r0.stations[i].bearingDeg)) < 1e-4);
        }
        CHECK(std::abs(r3.areaSqM - r3.dmdAreaSqM) < 1e-4);
        CHECK(!r3.hasSelfIntersection);

        // Test Legacy mode also works when bearing is given on station 3!
        cfg.engineVersion = EngineVersion::Legacy;
        TraverseResult rLeg3 = TraverseEngine::compute(cfg, stnsRef3);
        CHECK(rLeg3.isValid);
        CHECK(std::abs(rLeg3.areaSqM - r0.areaSqM) < 1e-4);
    }

    // 2b. Independent Regression Verification of 5-station traverse (A-E, Bowditch, Transit, All-Elev PASS/FAIL, Validation)
    {
        TraverseProjectConfig cfg = TraverseEngine::createSampleProject();
        auto stns = TraverseEngine::createSampleStations();
        TraverseResult r = TraverseEngine::compute(cfg, stns);
        CHECK(r.isValid);
        CHECK(r.stations.size() == 5);
        CHECK(r.sumObsAnglesDms == "540° 00' 15.00\"");
        CHECK(r.theoreticalAngleSumDms == "540° 00' 00.00\"");
        CHECK(std::abs(r.angularMisclosureSec - 15.0) < 1e-6);
        CHECK(std::abs(r.angularToleranceSec - (15.0 * std::sqrt(5.0))) < 1e-6);
        CHECK(std::abs(r.totalDistance - 550.895) < 1e-6);
        CHECK(std::abs(r.linearMisclosure - 0.0419331755) < 1e-6);
        CHECK(std::abs(r.relativePrecisionDenom - (550.895 / r.linearMisclosure)) < 1e-4);
        CHECK(std::abs(r.areaSqM - 20822.269137) < 1e-3);
        CHECK(std::abs(r.areaSqM - r.dmdAreaSqM) < 1e-4);
        CHECK(std::abs(r.dispClosingEasting - 1000.0) < 1e-6);
        CHECK(std::abs(r.dispClosingNorthing - 1000.0) < 1e-6);
        CHECK(!r.levelClosureChecked); // Station C has no elevation

        // Fill Station C elevation -> Level closure PASS (0.000 m <= 0.0037 m)
        auto stnsElevOk = stns;
        stnsElevOk[2].hasElevation = true;
        stnsElevOk[2].elevation = 256.800;
        TraverseResult rLvlPass = TraverseEngine::compute(cfg, stnsElevOk);
        CHECK(rLvlPass.isValid);
        CHECK(rLvlPass.levelClosureChecked);
        CHECK(rLvlPass.levelClosurePass);
        CHECK(rLvlPass.validationStatus == "PASS WITH WARNINGS"); // rounding mismatch warning still present

        // Station A elevation differs from Start Elevation by 0.050 m -> Level closure FAIL
        stnsElevOk[0].elevation = 256.500;
        TraverseResult rLvlFail = TraverseEngine::compute(cfg, stnsElevOk);
        CHECK(rLvlFail.isValid);
        CHECK(rLvlFail.levelClosureChecked);
        CHECK(!rLvlFail.levelClosurePass);
        CHECK(!rLvlFail.validationPassed);

        // Transit rule on 5-station traverse
        auto cfgTransit = cfg;
        cfgTransit.adjustmentMethod = AdjustmentMethod::Transit;
        TraverseResult rTr = TraverseEngine::compute(cfgTransit, stns);
        CHECK(rTr.isValid);
        CHECK(rTr.validationPassed);
        CHECK(std::abs(rTr.dispClosingEasting - 1000.0) < 1e-6);
        CHECK(std::abs(rTr.dispClosingNorthing - 1000.0) < 1e-6);

        // Duplicate Point ID detection
        auto stnsDupId = stns;
        stnsDupId[1].pointId = "P1";
        TraverseResult rDupId = TraverseEngine::compute(cfg, stnsDupId);
        CHECK(!rDupId.isValid);
        CHECK(!rDupId.hardErrors.empty());

        // Invalid DMS minutes >= 60
        auto stnsBadMin = stns;
        stnsBadMin[0].angleMin = 60;
        TraverseResult rBadMin = TraverseEngine::compute(cfg, stnsBadMin);
        CHECK(!rBadMin.isValid);

        // Invalid DMS seconds >= 60
        auto stnsBadSec = stns;
        stnsBadSec[0].angleSec = 60.0;
        TraverseResult rBadSec = TraverseEngine::compute(cfg, stnsBadSec);
        CHECK(!rBadSec.isValid);

        // Zero distance / zero perimeter guard
        auto stnsZeroDist = stns;
        stnsZeroDist[2].distance = 0.0;
        TraverseResult rZeroD = TraverseEngine::compute(cfg, stnsZeroDist);
        CHECK(!rZeroD.isValid);

        // Legacy angular check FAIL populates hardErrors
        auto cfgLegFail = cfg;
        cfgLegFail.engineVersion = EngineVersion::Legacy;
        cfgLegFail.maxAngularMisclosureSec = 5.0; // actual is 15"
        TraverseResult rLegFail = TraverseEngine::compute(cfgLegFail, stns);
        CHECK(!rLegFail.isValid);
        CHECK(!rLegFail.hardErrors.empty());
    }

    // 3. Link & Open traverses + Direct Bearing + Feet
    {
        TraverseProjectConfig cfg;
        cfg.engineVersion = EngineVersion::Advanced;
        cfg.traverseType = TraverseType::Link;
        cfg.angleType = AngleType::Interior;
        cfg.obsDirection = ObsDirection::Clockwise;
        cfg.initEasting = 1000.0; cfg.initNorthing = 1000.0;
        cfg.hasClosingCoords = true;
        cfg.endEasting = 1101.0; cfg.endNorthing = 1100.0;
        cfg.minRelativePrecision = 0;

        std::vector<StationInput> stns(2);
        stns[0].stationName = "S1"; stns[0].hasAngle = false; stns[0].distance = 100.0;
        stns[0].hasBearing = true; stns[0].rawBearingText = "0° 00' 00\"";
        stns[1].stationName = "S2"; stns[1].angleDeg = 270; stns[1].distance = 100.0;
        stns[1].hasBearing = true; stns[1].rawBearingText = "90° 00' 00\"";

        TraverseResult rLink = TraverseEngine::compute(cfg, stns);
        CHECK(rLink.isValid);
        CHECK(std::abs(rLink.dispClosingEasting - 1101.0) < 1e-6);
        CHECK(std::abs(rLink.dispClosingNorthing - 1100.0) < 1e-6);
    }

    // 4. JSON Persistence, Backup & Recovery + RPC + Spreadsheet + PDF
    {
        std::string tmpDir = (fs::temp_directory_path() / "trav_test_v3").string();
        fs::remove_all(tmpDir);

        std::string resp1 = handleBackendRequest(R"({"method":"startupRestore","params":{}})", tmpDir);
        auto j1 = nlohmann::json::parse(resp1);
        CHECK(j1["ok"] == true);
        CHECK(j1["result"]["isValid"] == true);
        std::string pid = j1["project"]["id"];

        // Corrupt primary project file and verify .bak recovery
        StorageService st(tmpDir);
        SavedProjectData p;
        CHECK(st.loadProject(pid, p));
        p.config.projectName = "Updated Project Name";
        CHECK(st.saveProject(p));

        {
            std::ofstream bad(tmpDir + "/projects/" + pid + ".json", std::ios::binary | std::ios::trunc);
            bad << "{broken json";
        }
        bool recovered = false;
        SavedProjectData pRec;
        CHECK(st.loadProject(pid, pRec, &recovered));
        CHECK(recovered);

        // Template XLSX & re-parse
        std::string tplBytes, err;
        CHECK(SpreadsheetService::buildTemplateXlsx(tplBytes, err));
        WorkbookData wb = SpreadsheetService::readXlsxBytes(tplBytes);
        CHECK(wb.ok);
        CHECK(wb.sheets.size() == 1);

        // Vector PDF export
        TraverseResult res = TraverseEngine::compute(pRec.config, pRec.stations);
        std::vector<std::string> hdrs = {"S.N", "Station", "Line", "Bearing", "Distance", "Easting", "Northing"};
        std::vector<std::vector<std::string>> rows = {{"1", "A", "A-B", "72° 15' 20\"", "120.000", "1000.000", "1000.000"}};
        std::string pdf = PdfService::buildFormPdfBytes(pRec, res, hdrs, rows, {false, true});
        CHECK(pdf.substr(0, 5) == "%PDF-");
        CHECK(pdf.size() > 800);

        fs::remove_all(tmpDir);
    }

    std::cout << "ALL C++ BACKEND & ENGINE TESTS PASSED!\n";
    return 0;
}
