#include "BackendRpc.h"
#include "PdfService.h"
#include "SpreadsheetService.h"
#include "StorageService.h"
#include "../core/AngleUtils.h"
#include "../core/TraverseEngine.h"
#include "../core/UnitConverter.h"

#include <iomanip>
#include <sstream>

namespace traverse {

namespace {
nlohmann::json makeErr(const std::string& msg) {
    return {{"ok", false}, {"error", msg}};
}

std::string fmtF(double v, int dec) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(dec) << v;
    return oss.str();
}
} // namespace

std::string handleBackendRequest(const std::string& requestJson, const std::string& dataDir) {
    nlohmann::json req;
    try {
        req = nlohmann::json::parse(requestJson);
    } catch (const std::exception& e) {
        return makeErr(std::string("Invalid JSON request: ") + e.what()).dump();
    }

    std::string method = req.value("method", "");
    nlohmann::json params = req.contains("params") && req["params"].is_object()
        ? req["params"]
        : nlohmann::json::object();

    StorageService storage(dataDir);

    try {
        if (method == "startupRestore") {
            bool wsRec = false, hRec = false, pRec = false;
            WorkspaceData ws = storage.loadWorkspace(&wsRec);
            auto hist = storage.loadHistory(&hRec);
            SavedProjectData proj;
            bool loaded = false;
            if (!ws.activeProjectId.empty()) {
                loaded = storage.loadProject(ws.activeProjectId, proj, &pRec);
            }
            if (!loaded) {
                auto all = storage.listProjects();
                if (!all.empty()) {
                    proj = all.front();
                    loaded = true;
                }
            }
            if (!loaded) {
                proj.config = TraverseEngine::createSampleProject();
                proj.config.id = StorageService::generateId();
                proj.stations = TraverseEngine::createSampleStations();
                proj.createdIso = StorageService::currentIsoTime();
                proj.updatedIso = proj.createdIso;
                storage.saveProject(proj);
            }
            proj.config.engineVersion = ws.engineVersion;
            ws.activeProjectId = proj.config.id;
            storage.saveWorkspace(ws);

            TraverseResult res = TraverseEngine::compute(proj.config, proj.stations);
            nlohmann::json projsArr = nlohmann::json::array();
            for (const auto& p : storage.listProjects()) projsArr.push_back(StorageService::projectToJson(p));

            return nlohmann::json({
                {"ok", true},
                {"workspace", StorageService::workspaceToJson(ws)},
                {"project", StorageService::projectToJson(proj)},
                {"result", StorageService::resultToJson(res)},
                {"projects", projsArr},
                {"history", StorageService::historyToJson(hist)["entries"]},
                {"recoveredFromBackup", wsRec || hRec || pRec}
            }).dump();
        }

        if (method == "compute") {
            SavedProjectData proj;
            std::string err;
            if (!StorageService::jsonToProject(params.at("project"), proj, err)) return makeErr(err).dump();
            TraverseResult res = TraverseEngine::compute(proj.config, proj.stations);
            if (res.isValid) {
                std::ostringstream oss;
                oss << res.stations.size() << " stns | " << std::fixed << std::setprecision(2)
                    << res.totalDistance << " " << UnitConverter::unitSymbol(res.distanceUnit)
                    << " | " << (res.isExactClosure ? "Exact" : ("1:" + std::to_string(static_cast<long long>(std::llround(res.relativePrecisionDenom)))));
                proj.lastSummary = oss.str();
            }
            storage.saveProject(proj);
            if (params.contains("workspace") && params["workspace"].is_object()) {
                WorkspaceData ws = StorageService::jsonToWorkspace(params["workspace"]);
                ws.activeProjectId = proj.config.id;
                storage.saveWorkspace(ws);
            }
            if (params.value("recordHistory", false)) {
                auto hist = storage.loadHistory();
                storage.recordHistory(hist, proj, res);
            }
            return nlohmann::json({
                {"ok", true},
                {"project", StorageService::projectToJson(proj)},
                {"result", StorageService::resultToJson(res)}
            }).dump();
        }

        if (method == "saveState") {
            if (params.contains("project") && params["project"].is_object()) {
                SavedProjectData proj;
                std::string err;
                if (StorageService::jsonToProject(params["project"], proj, err)) {
                    storage.saveProject(proj);
                }
            }
            if (params.contains("workspace") && params["workspace"].is_object()) {
                storage.saveWorkspace(StorageService::jsonToWorkspace(params["workspace"]));
            }
            return nlohmann::json({{"ok", true}}).dump();
        }

        if (method == "newProject") {
            storage.createAutoBackup();
            SavedProjectData blank;
            blank.config.id = StorageService::generateId();
            blank.config.projectName = "Untitled Traverse";
            int ev = params.value("engineVersion", 1);
            blank.config.engineVersion = (ev == 0) ? EngineVersion::Legacy : EngineVersion::Advanced;
            for (int i = 0; i < 4; ++i) {
                StationInput s;
                s.pointId = "P" + std::to_string(i + 1);
                s.stationName = std::string(1, static_cast<char>('A' + i));
                s.hasAngle = true;
                s.hasDistance = true;
                blank.stations.push_back(s);
            }
            blank.createdIso = StorageService::currentIsoTime();
            blank.updatedIso = blank.createdIso;
            storage.saveProject(blank);
            WorkspaceData ws = storage.loadWorkspace();
            ws.activeProjectId = blank.config.id;
            storage.saveWorkspace(ws);
            TraverseResult res = TraverseEngine::compute(blank.config, blank.stations);
            return nlohmann::json({
                {"ok", true},
                {"project", StorageService::projectToJson(blank)},
                {"result", StorageService::resultToJson(res)}
            }).dump();
        }

        if (method == "loadSample" || method == "loadMandatoryTest") {
            storage.createAutoBackup();
            SavedProjectData p;
            if (method == "loadSample") {
                p.config = TraverseEngine::createSampleProject();
                p.stations = TraverseEngine::createSampleStations();
            } else {
                p.config = TraverseEngine::createMandatoryTestProject(p.stations);
            }
            p.config.id = StorageService::generateId();
            int ev = params.value("engineVersion", 1);
            p.config.engineVersion = (ev == 0) ? EngineVersion::Legacy : EngineVersion::Advanced;
            p.createdIso = StorageService::currentIsoTime();
            p.updatedIso = p.createdIso;
            storage.saveProject(p);
            WorkspaceData ws = storage.loadWorkspace();
            ws.activeProjectId = p.config.id;
            storage.saveWorkspace(ws);
            TraverseResult res = TraverseEngine::compute(p.config, p.stations);
            auto hist = storage.loadHistory();
            storage.recordHistory(hist, p, res);
            return nlohmann::json({
                {"ok", true},
                {"project", StorageService::projectToJson(p)},
                {"result", StorageService::resultToJson(res)}
            }).dump();
        }

        if (method == "listProjects") {
            nlohmann::json projsArr = nlohmann::json::array();
            for (const auto& p : storage.listProjects()) projsArr.push_back(StorageService::projectToJson(p));
            auto hist = storage.loadHistory();
            return nlohmann::json({
                {"ok", true},
                {"projects", projsArr},
                {"history", StorageService::historyToJson(hist)["entries"]}
            }).dump();
        }

        if (method == "openProject") {
            std::string pid = params.value("projectId", "");
            SavedProjectData p;
            if (!storage.loadProject(pid, p)) return makeErr("Project not found: " + pid).dump();
            WorkspaceData ws = storage.loadWorkspace();
            ws.activeProjectId = pid;
            p.config.engineVersion = ws.engineVersion;
            storage.saveWorkspace(ws);
            TraverseResult res = TraverseEngine::compute(p.config, p.stations);
            return nlohmann::json({
                {"ok", true},
                {"project", StorageService::projectToJson(p)},
                {"result", StorageService::resultToJson(res)}
            }).dump();
        }

        if (method == "duplicateProject") {
            std::string pid = params.value("projectId", "");
            SavedProjectData p;
            if (!storage.loadProject(pid, p)) return makeErr("Project not found.").dump();
            p.config.id = StorageService::generateId();
            p.config.projectName += " (Copy)";
            p.createdIso = StorageService::currentIsoTime();
            storage.saveProject(p);
            nlohmann::json projsArr = nlohmann::json::array();
            for (const auto& pr : storage.listProjects()) projsArr.push_back(StorageService::projectToJson(pr));
            return nlohmann::json({{"ok", true}, {"projects", projsArr}}).dump();
        }

        if (method == "renameProject") {
            std::string pid = params.value("projectId", "");
            std::string newName = params.value("newName", "");
            SavedProjectData p;
            if (!storage.loadProject(pid, p)) return makeErr("Project not found.").dump();
            if (newName.empty()) return makeErr("Project name cannot be empty.").dump();
            p.config.projectName = newName;
            storage.saveProject(p);
            nlohmann::json projsArr = nlohmann::json::array();
            for (const auto& pr : storage.listProjects()) projsArr.push_back(StorageService::projectToJson(pr));
            return nlohmann::json({{"ok", true}, {"projects", projsArr}}).dump();
        }

        if (method == "deleteProject") {
            std::string pid = params.value("projectId", "");
            storage.deleteProject(pid);
            nlohmann::json projsArr = nlohmann::json::array();
            for (const auto& pr : storage.listProjects()) projsArr.push_back(StorageService::projectToJson(pr));
            return nlohmann::json({{"ok", true}, {"projects", projsArr}}).dump();
        }

        if (method == "importProjectJson") {
            std::string jsonText = params.value("jsonText", "");
            nlohmann::json parsed = nlohmann::json::parse(jsonText);
            SavedProjectData p;
            std::string err;
            if (!StorageService::jsonToProject(parsed, p, err)) return makeErr(err).dump();
            p.config.id = StorageService::generateId();
            storage.saveProject(p);
            WorkspaceData ws = storage.loadWorkspace();
            ws.activeProjectId = p.config.id;
            storage.saveWorkspace(ws);
            TraverseResult res = TraverseEngine::compute(p.config, p.stations);
            return nlohmann::json({
                {"ok", true},
                {"project", StorageService::projectToJson(p)},
                {"result", StorageService::resultToJson(res)}
            }).dump();
        }

        if (method == "exportProjectJson") {
            SavedProjectData p;
            std::string err;
            if (!StorageService::jsonToProject(params.at("project"), p, err)) return makeErr(err).dump();
            return nlohmann::json({{"ok", true}, {"jsonText", StorageService::projectToJson(p).dump(2)}}).dump();
        }

        if (method == "exportBackup") {
            std::string jsonStr, err;
            if (!storage.exportFullBackupBytes(jsonStr, err)) return makeErr(err).dump();
            return nlohmann::json({{"ok", true}, {"jsonText", jsonStr}}).dump();
        }

        if (method == "importBackup") {
            std::string jsonText = params.value("jsonText", "");
            bool replace = params.value("replaceExisting", false);
            std::string err;
            if (!storage.importFullBackupBytes(jsonText, replace, err)) return makeErr(err).dump();
            nlohmann::json projsArr = nlohmann::json::array();
            for (const auto& pr : storage.listProjects()) projsArr.push_back(StorageService::projectToJson(pr));
            return nlohmann::json({{"ok", true}, {"projects", projsArr}}).dump();
        }

        if (method == "compare") {
            SavedProjectData leftP, rightP;
            std::string err;
            if (!StorageService::jsonToProject(params.at("leftProject"), leftP, err)) return makeErr(err).dump();
            if (!StorageService::jsonToProject(params.at("rightProject"), rightP, err)) return makeErr(err).dump();
            TraverseResult lr = TraverseEngine::compute(leftP.config, leftP.stations);
            TraverseResult rr = TraverseEngine::compute(rightP.config, rightP.stations);
            return nlohmann::json({
                {"ok", true},
                {"leftResult", StorageService::resultToJson(lr)},
                {"rightResult", StorageService::resultToJson(rr)}
            }).dump();
        }

        if (method == "convertBearing") {
            std::string input = params.value("input", "");
            ParsedAngle pa = parseAngleString(input);
            if (!pa.valid) return makeErr(pa.errorMessage).dump();
            double wcb = normalizeBearing(pa.decimalDeg);
            double back = normalizeBearing(wcb + 180.0);
            return nlohmann::json({
                {"ok", true},
                {"wcbDms", formatDms(wcb, true, false, false)},
                {"wcbDd", fmtF(wcb, 8)},
                {"qb", formatQuadrantBearing(wcb, false)},
                {"backWcbDms", formatDms(back, true, false, false)},
                {"backQb", formatQuadrantBearing(back, false)},
                {"rad", fmtF(degToRad(wcb), 8)},
                {"grad", fmtF(degToGrad(wcb), 6)}
            }).dump();
        }

        if (method == "convertUnits") {
            double val = params.value("value", 0.0);
            int mode = params.value("mode", 0);
            std::string text;
            if (mode == 0) {
                double ft = UnitConverter::convertDistance(val, DistanceUnit::Meters, DistanceUnit::Feet);
                double us = val / UnitConverter::METERS_PER_US_SURVEY_FOOT;
                text = fmtF(val, 4) + " m = " + fmtF(ft, 6) + " ft (Intl) = " + fmtF(us, 6) + " US Survey ft = " + fmtF(val / 1000.0, 6) + " km";
            } else if (mode == 1) {
                double m = UnitConverter::convertDistance(val, DistanceUnit::Feet, DistanceUnit::Meters);
                double usM = val * UnitConverter::METERS_PER_US_SURVEY_FOOT;
                text = fmtF(val, 4) + " ft = " + fmtF(m, 6) + " m (Intl)  |  US Survey ft = " + fmtF(usM, 6) + " m";
            } else if (mode == 2) {
                double ha = val / 10000.0;
                double ac = val / UnitConverter::SQ_METERS_PER_ACRE;
                double sqft = UnitConverter::convertArea(val, DistanceUnit::Meters, DistanceUnit::Feet);
                text = fmtF(val, 3) + " m2 = " + fmtF(ha, 6) + " ha = " + fmtF(ac, 6) + " acres = " + fmtF(sqft, 3) + " ft2";
            } else if (mode == 3) {
                double sqm = UnitConverter::convertArea(val, DistanceUnit::Feet, DistanceUnit::Meters);
                double ac = val / UnitConverter::SQ_FEET_PER_ACRE;
                text = fmtF(val, 3) + " ft2 = " + fmtF(sqm, 4) + " m2 = " + fmtF(ac, 6) + " acres = " + fmtF(sqm / 10000.0, 6) + " ha";
            } else {
                text = fmtF(val, 8) + " deg = " + formatDms(val, false, false, false) + " = " + fmtF(degToRad(val), 8) + " rad = " + fmtF(degToGrad(val), 6) + " gon";
            }
            return nlohmann::json({{"ok", true}, {"text", text}}).dump();
        }

        if (method == "parseSpreadsheet") {
            std::string filename = params.value("filename", "import.csv");
            std::string b64 = params.value("base64Bytes", "");
            std::string bytes = SpreadsheetService::base64Decode(b64);
            WorkbookData wb = SpreadsheetService::readFromBytes(filename, bytes);
            if (!wb.ok) return makeErr(wb.errorMessage).dump();

            nlohmann::json sheetsArr = nlohmann::json::array();
            for (const auto& sh : wb.sheets) {
                int hdrRow = SpreadsheetService::detectHeaderRow(sh);
                auto roles = SpreadsheetService::autoDetectColumns(sh, hdrRow);
                std::vector<int> roleInts;
                for (auto r : roles) roleInts.push_back(static_cast<int>(r));
                sheetsArr.push_back({
                    {"name", sh.name},
                    {"rows", sh.rows},
                    {"detectedHeaderRow", hdrRow},
                    {"autoMapping", roleInts}
                });
            }
            return nlohmann::json({{"ok", true}, {"sheets", sheetsArr}}).dump();
        }

        if (method == "validateImportRows") {
            SheetData sh;
            sh.name = params.value("sheetName", "Sheet1");
            if (params.contains("rows") && params["rows"].is_array()) {
                for (const auto& r : params["rows"]) {
                    std::vector<std::string> row;
                    for (const auto& c : r) row.push_back(c.is_string() ? c.get<std::string>() : "");
                    sh.rows.push_back(std::move(row));
                }
            }
            int startRow = params.value("startDataRow", 1);
            std::vector<ImportRole> mapping;
            if (params.contains("mapping") && params["mapping"].is_array()) {
                for (const auto& m : params["mapping"]) mapping.push_back(static_cast<ImportRole>(m.get<int>()));
            }
            AngleType at = static_cast<AngleType>(params.value("angleType", 0));
            auto parsed = SpreadsheetService::parseRows(sh, startRow, mapping, at);

            nlohmann::json outRows = nlohmann::json::array();
            for (const auto& pr : parsed) {
                nlohmann::json stJ = StorageService::projectToJson({{}, {pr.station}, {}, "", "", ""})["stations"][0];
                outRows.push_back({
                    {"sourceRowIndex", pr.sourceRowIndex},
                    {"valid", pr.valid},
                    {"errorReason", pr.errorReason},
                    {"station", stJ}
                });
            }
            return nlohmann::json({{"ok", true}, {"rows", outRows}}).dump();
        }

        if (method == "exportTemplateXlsx") {
            std::string bytes, err;
            if (!SpreadsheetService::buildTemplateXlsx(bytes, err)) return makeErr(err).dump();
            return nlohmann::json({
                {"ok", true},
                {"filename", "Traverse_Import_Template.xlsx"},
                {"base64", SpreadsheetService::base64Encode(bytes)}
            }).dump();
        }

        if (method == "exportResultsXlsx") {
            SavedProjectData p;
            std::string err;
            if (!StorageService::jsonToProject(params.at("project"), p, err)) return makeErr(err).dump();
            TraverseResult res = TraverseEngine::compute(p.config, p.stations);
            std::string bytes;
            if (!SpreadsheetService::buildResultsXlsx(p, res, bytes, err)) return makeErr(err).dump();
            return nlohmann::json({
                {"ok", true},
                {"filename", "Traverse_Results.xlsx"},
                {"base64", SpreadsheetService::base64Encode(bytes)}
            }).dump();
        }

        if (method == "exportFormXlsx") {
            SavedProjectData p;
            std::string err;
            if (!StorageService::jsonToProject(params.at("project"), p, err)) return makeErr(err).dump();
            TraverseResult res = TraverseEngine::compute(p.config, p.stations);
            std::vector<std::string> headers = params.value("headers", std::vector<std::string>{});
            std::vector<std::vector<std::string>> rows = params.value("rows", std::vector<std::vector<std::string>>{});
            std::string bytes;
            if (!SpreadsheetService::buildFormXlsx(p, res, headers, rows, bytes, err)) return makeErr(err).dump();
            return nlohmann::json({
                {"ok", true},
                {"filename", "Traverse_Form.xlsx"},
                {"base64", SpreadsheetService::base64Encode(bytes)}
            }).dump();
        }

        if (method == "exportCsv") {
            SavedProjectData p;
            std::string err;
            if (!StorageService::jsonToProject(params.at("project"), p, err)) return makeErr(err).dump();
            TraverseResult res = TraverseEngine::compute(p.config, p.stations);
            if (!res.isValid || !res.validationPassed) {
                return makeErr("VALIDATION FAILED: " + (res.hardErrors.empty() ? res.errorMessage : res.hardErrors.front())).dump();
            }
            std::string bytes = SpreadsheetService::buildCsvBytes(res);
            return nlohmann::json({
                {"ok", true},
                {"filename", "Traverse_Results.csv"},
                {"base64", SpreadsheetService::base64Encode(bytes)}
            }).dump();
        }

        if (method == "exportFormPdf") {
            SavedProjectData p;
            std::string err;
            if (!StorageService::jsonToProject(params.at("project"), p, err)) return makeErr(err).dump();
            TraverseResult res = TraverseEngine::compute(p.config, p.stations);
            if (!res.isValid || !res.validationPassed) {
                return makeErr("VALIDATION FAILED: " + (res.hardErrors.empty() ? res.errorMessage : res.hardErrors.front())).dump();
            }
            std::vector<std::string> headers = params.value("headers", std::vector<std::string>{});
            std::vector<std::vector<std::string>> rows = params.value("rows", std::vector<std::vector<std::string>>{});
            for (auto& rw : rows) rw.resize(headers.size(), "");
            PdfExportOptions opts;
            opts.useA3 = params.value("useA3", false);
            opts.landscape = params.value("landscape", true);
            std::string pdfBytes = PdfService::buildFormPdfBytes(p, res, headers, rows, opts);
            if (pdfBytes.empty()) return makeErr("Failed generating PDF.").dump();
            return nlohmann::json({
                {"ok", true},
                {"filename", "Traverse_Form.pdf"},
                {"base64", SpreadsheetService::base64Encode(pdfBytes)}
            }).dump();
        }

        return makeErr("Unknown method: " + method).dump();
    } catch (const std::exception& e) {
        return makeErr(std::string("Backend error: ") + e.what()).dump();
    }
}

} // namespace traverse
