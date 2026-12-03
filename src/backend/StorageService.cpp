#include "StorageService.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>

namespace fs = std::filesystem;

namespace traverse {

namespace {
double flexDouble(const nlohmann::json& j, const char* key, double fallback = 0.0) {
    if (!j.contains(key)) return fallback;
    const auto& v = j[key];
    if (v.is_number()) return v.get<double>();
    if (v.is_string()) {
        try {
            std::string s = v.get<std::string>();
            if (s.empty()) return fallback;
            return std::stod(s);
        } catch (...) { return fallback; }
    }
    return fallback;
}

int flexInt(const nlohmann::json& j, const char* key, int fallback = 0) {
    if (!j.contains(key)) return fallback;
    const auto& v = j[key];
    if (v.is_number_integer()) return v.get<int>();
    if (v.is_number()) return static_cast<int>(v.get<double>());
    if (v.is_string()) {
        try {
            std::string s = v.get<std::string>();
            if (s.empty()) return fallback;
            return std::stoi(s);
        } catch (...) { return fallback; }
    }
    return fallback;
}

std::string flexString(const nlohmann::json& j, const char* key, const std::string& fallback = "") {
    if (!j.contains(key) || j[key].is_null()) return fallback;
    if (j[key].is_string()) return j[key].get<std::string>();
    if (j[key].is_number_integer()) return std::to_string(j[key].get<long long>());
    if (j[key].is_number()) return std::to_string(j[key].get<double>());
    return fallback;
}
} // namespace

StorageService::StorageService(const std::string& baseDir) : m_baseDir(baseDir) {
    if (m_baseDir.empty()) {
        m_baseDir = "./traverse_data";
    }
    ensureDirectories();
}

std::string StorageService::workspacePath() const { return m_baseDir + "/workspace.json"; }
std::string StorageService::historyPath() const { return m_baseDir + "/history.json"; }
std::string StorageService::projectsDir() const { return m_baseDir + "/projects"; }
std::string StorageService::backupsDir() const { return m_baseDir + "/backups"; }
std::string StorageService::projectPath(const std::string& id) const { return projectsDir() + "/" + id + ".json"; }

bool StorageService::ensureDirectories() {
    std::error_code ec;
    fs::create_directories(m_baseDir, ec);
    fs::create_directories(projectsDir(), ec);
    fs::create_directories(backupsDir(), ec);
    return !ec;
}

std::string StorageService::generateId() {
    std::random_device rd;
    std::mt19937_64 gen(rd());
    std::uniform_int_distribution<uint64_t> dist;
    std::ostringstream oss;
    oss << std::hex << std::setw(12) << std::setfill('0') << (dist(gen) & 0xFFFFFFFFFFFFULL)
        << "-" << std::setw(8) << (dist(gen) & 0xFFFFFFFFULL);
    return oss.str();
}

std::string StorageService::currentIsoTime() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", &tm);
    return std::string(buf);
}

bool StorageService::atomicWriteJson(const std::string& path, const nlohmann::json& j) {
    std::error_code ec;
    fs::path p(path);
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);

    // Backup previous valid JSON to .bak
    if (fs::exists(p, ec)) {
        std::ifstream prev(path, std::ios::binary);
        if (prev.good()) {
            std::string prevStr((std::istreambuf_iterator<char>(prev)), std::istreambuf_iterator<char>());
            prev.close();
            try {
                auto parsed = nlohmann::json::parse(prevStr);
                if (parsed.is_object()) {
                    std::string bakTmp = path + ".bak.tmp";
                    std::ofstream bakOut(bakTmp, std::ios::binary | std::ios::trunc);
                    bakOut.write(prevStr.data(), static_cast<std::streamsize>(prevStr.size()));
                    bakOut.flush();
                    bakOut.close();
                    fs::rename(bakTmp, path + ".bak", ec);
                }
            } catch (...) {}
        }
    }

    std::string payload = j.dump(2);
    std::string tmpPath = path + ".tmp";
    {
        std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
        if (!out.good()) return false;
        out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
        out.flush();
        if (!out.good()) return false;
    }
    fs::rename(tmpPath, path, ec);
    if (ec) {
        fs::remove(path, ec);
        ec.clear();
        fs::rename(tmpPath, path, ec);
    }
    return !ec;
}

bool StorageService::readJsonWithBackup(const std::string& path, nlohmann::json& outJson, bool* recovered) {
    if (recovered) *recovered = false;
    auto tryRead = [&](const std::string& file) -> bool {
        std::ifstream in(file, std::ios::binary);
        if (!in.good()) return false;
        try {
            nlohmann::json parsed;
            in >> parsed;
            if (!parsed.is_object()) return false;
            outJson = std::move(parsed);
            return true;
        } catch (...) {
            return false;
        }
    };
    if (tryRead(path)) return true;
    if (tryRead(path + ".bak")) {
        if (recovered) *recovered = true;
        return true;
    }
    return false;
}

nlohmann::json StorageService::workspaceToJson(const WorkspaceData& ws) {
    return {
        {"schemaVersion", ws.schemaVersion},
        {"activeProjectId", ws.activeProjectId},
        {"activeTab", ws.activeTab},
        {"themeMode", ws.themeMode},
        {"engineVersion", static_cast<int>(ws.engineVersion)},
        {"liveRecalc", ws.liveRecalc},
        {"pdfA3", ws.pdfA3},
        {"pdfLandscape", ws.pdfLandscape},
        {"scrollPositions", ws.scrollPositions}
    };
}

WorkspaceData StorageService::jsonToWorkspace(const nlohmann::json& j) {
    WorkspaceData ws;
    ws.schemaVersion = flexInt(j, "schemaVersion", 1);
    ws.activeProjectId = flexString(j, "activeProjectId");
    ws.activeTab = flexInt(j, "activeTab", 0);
    ws.themeMode = flexString(j, "themeMode", "system");
    ws.engineVersion = (flexInt(j, "engineVersion", 1) == 0) ? EngineVersion::Legacy : EngineVersion::Advanced;
    ws.liveRecalc = j.value("liveRecalc", true);
    ws.pdfA3 = j.value("pdfA3", false);
    ws.pdfLandscape = j.value("pdfLandscape", true);
    if (j.contains("scrollPositions") && j["scrollPositions"].is_object()) {
        for (auto it = j["scrollPositions"].begin(); it != j["scrollPositions"].end(); ++it) {
            if (it.value().is_number()) ws.scrollPositions[it.key()] = it.value().get<int>();
        }
    }
    return ws;
}

bool StorageService::saveWorkspace(const WorkspaceData& ws) {
    ensureDirectories();
    return atomicWriteJson(workspacePath(), workspaceToJson(ws));
}

WorkspaceData StorageService::loadWorkspace(bool* recovered) {
    nlohmann::json j;
    if (!readJsonWithBackup(workspacePath(), j, recovered)) return WorkspaceData{};
    return jsonToWorkspace(j);
}

nlohmann::json StorageService::projectToJson(const SavedProjectData& p) {
    const auto& c = p.config;
    nlohmann::json stns = nlohmann::json::array();
    for (const auto& s : p.stations) {
        stns.push_back({
            {"pointId", s.pointId},
            {"stationName", s.stationName},
            {"hasAngle", s.hasAngle},
            {"angleDeg", s.angleDeg},
            {"angleMin", s.angleMin},
            {"angleSec", s.angleSec},
            {"deflectionDir", s.deflectionDir},
            {"angleDecimalDeg", s.angleDecimalDeg},
            {"rawAngleText", s.rawAngleText},
            {"hasBearing", s.hasBearing},
            {"bearingDeg", s.bearingDeg},
            {"bearingMin", s.bearingMin},
            {"bearingSec", s.bearingSec},
            {"bearingDecimalDeg", s.bearingDecimalDeg},
            {"rawBearingText", s.rawBearingText},
            {"hasDistance", s.hasDistance},
            {"distance", s.distance},
            {"hasElevation", s.hasElevation},
            {"elevation", s.elevation},
            {"remarks", s.remarks}
        });
    }

    return {
        {"schemaVersion", 3},
        {"id", c.id},
        {"createdIso", p.createdIso},
        {"updatedIso", p.updatedIso},
        {"lastSummary", p.lastSummary},
        {"projectName", c.projectName},
        {"location", c.location},
        {"instrument", c.instrument},
        {"surveyor", c.surveyor},
        {"computedBy", c.computedBy},
        {"checkedBy", c.checkedBy},
        {"computationDate", c.computationDate},
        {"engineVersion", static_cast<int>(c.engineVersion)},
        {"traverseType", static_cast<int>(c.traverseType)},
        {"angleType", static_cast<int>(c.angleType)},
        {"angleInputMode", static_cast<int>(c.angleInputMode)},
        {"angularPrecisionMode", static_cast<int>(c.angularPrecisionMode)},
        {"obsDirection", static_cast<int>(c.obsDirection)},
        {"traverseDirection", static_cast<int>(c.traverseDirection)},
        {"adjustmentMethod", static_cast<int>(c.adjustmentMethod)},
        {"distanceUnit", static_cast<int>(c.distanceUnit)},
        {"decimalPlaces", c.decimalPlaces},
        {"hasInitBearing", c.hasInitBearing},
        {"initBearingDeg", c.initBearingDeg},
        {"initBearingMin", c.initBearingMin},
        {"initBearingSec", c.initBearingSec},
        {"initBearingDecimalDeg", c.initBearingDecimalDeg},
        {"initEasting", c.initEasting},
        {"initNorthing", c.initNorthing},
        {"hasInitElevation", c.hasInitElevation},
        {"initElevation", c.initElevation},
        {"hasClosingCoords", c.hasClosingCoords},
        {"endEasting", c.endEasting},
        {"endNorthing", c.endNorthing},
        {"hasClosingBearing", c.hasClosingBearing},
        {"endBearingDeg", c.endBearingDeg},
        {"endBearingMin", c.endBearingMin},
        {"endBearingSec", c.endBearingSec},
        {"endBearingDecimalDeg", c.endBearingDecimalDeg},
        {"maxAngularMisclosureSec", c.maxAngularMisclosureSec},
        {"angularConstantA", c.angularConstantA},
        {"minRelativePrecision", c.minRelativePrecision},
        {"coordClosureTol", c.coordClosureTol},
        {"levelClosureConstM", c.levelClosureConstM},
        {"hasClosingElevation", c.hasClosingElevation},
        {"endElevation", c.endElevation},
        {"stations", stns},
        {"formState", {
            {"topRightNote", p.formState.topRightNote},
            {"headerOrg", p.formState.headerOrg},
            {"headerSub", p.formState.headerSub},
            {"formTitle", p.formState.formTitle},
            {"footerLeft", p.formState.footerLeft},
            {"footerRight", p.formState.footerRight},
            {"lockCalculatedCells", p.formState.lockCalculatedCells},
            {"cellOverrides", p.formState.cellOverrides},
            {"lockedCells", std::vector<std::string>(p.formState.lockedCells.begin(), p.formState.lockedCells.end())},
            {"extraRows", p.formState.extraRows}
        }}
    };
}

bool StorageService::jsonToProject(const nlohmann::json& j, SavedProjectData& outProj, std::string& outErr) {
    if (!j.is_object() || !j.contains("stations") || !j["stations"].is_array()) {
        outErr = "Invalid project JSON: missing 'stations' array.";
        return false;
    }

    SavedProjectData p;
    auto& c = p.config;
    c.id = flexString(j, "id");
    if (c.id.empty()) c.id = generateId();
    p.createdIso = flexString(j, "createdIso", currentIsoTime());
    p.updatedIso = flexString(j, "updatedIso", currentIsoTime());
    p.lastSummary = flexString(j, "lastSummary");

    c.projectName = flexString(j, "projectName", "Loaded Traverse");
    c.location = flexString(j, "location");
    c.instrument = flexString(j, "instrument");
    c.surveyor = flexString(j, "surveyor");
    c.computedBy = flexString(j, "computedBy");
    c.checkedBy = flexString(j, "checkedBy");
    c.computationDate = flexString(j, "computationDate");

    c.engineVersion = (flexInt(j, "engineVersion", 1) == 0) ? EngineVersion::Legacy : EngineVersion::Advanced;
    c.traverseType = static_cast<TraverseType>(std::clamp(flexInt(j, "traverseType", 0), 0, 2));
    c.angleType = static_cast<AngleType>(std::clamp(flexInt(j, "angleType", 0), 0, 4));
    c.angleInputMode = static_cast<AngleInputMode>(std::clamp(flexInt(j, "angleInputMode", 0), 0, 1));
    c.angularPrecisionMode = static_cast<AngularPrecisionMode>(std::clamp(flexInt(j, "angularPrecisionMode", 0), 0, 1));
    c.obsDirection = static_cast<ObsDirection>(std::clamp(flexInt(j, "obsDirection", 0), 0, 1));
    c.traverseDirection = static_cast<TraverseDirection>(std::clamp(flexInt(j, "traverseDirection", 1), 0, 1));
    c.adjustmentMethod = static_cast<AdjustmentMethod>(std::clamp(flexInt(j, "adjustmentMethod", 0), 0, 1));
    c.distanceUnit = static_cast<DistanceUnit>(std::clamp(flexInt(j, "distanceUnit", 0), 0, 1));
    c.decimalPlaces = std::clamp(flexInt(j, "decimalPlaces", 3), 3, 8);

    c.hasInitBearing = j.value("hasInitBearing", false);
    c.initBearingDeg = flexInt(j, "initBearingDeg", 0);
    c.initBearingMin = flexInt(j, "initBearingMin", 0);
    c.initBearingSec = flexDouble(j, "initBearingSec", 0.0);
    c.initBearingDecimalDeg = j.contains("initBearingDecimalDeg")
        ? flexDouble(j, "initBearingDecimalDeg", 0.0)
        : (c.initBearingDeg + c.initBearingMin / 60.0 + c.initBearingSec / 3600.0);

    c.initEasting = flexDouble(j, "initEasting", 1000.0);
    c.initNorthing = flexDouble(j, "initNorthing", 1000.0);
    c.hasInitElevation = j.contains("hasInitElevation")
        ? j.value("hasInitElevation", false)
        : !flexString(j, "initElevation").empty();
    c.initElevation = flexDouble(j, "initElevation", 0.0);

    c.hasClosingCoords = j.value("hasClosingCoords", false);
    c.endEasting = flexDouble(j, "endEasting", 1000.0);
    c.endNorthing = flexDouble(j, "endNorthing", 1000.0);
    c.hasClosingBearing = j.value("hasClosingBearing", false);
    c.endBearingDeg = flexInt(j, "endBearingDeg", 0);
    c.endBearingMin = flexInt(j, "endBearingMin", 0);
    c.endBearingSec = flexDouble(j, "endBearingSec", 0.0);
    c.endBearingDecimalDeg = flexDouble(j, "endBearingDecimalDeg", 0.0);

    c.maxAngularMisclosureSec = flexDouble(j, "maxAngularMisclosureSec", 300.0);
    c.angularConstantA = flexDouble(j, "angularConstantA", 15.0);
    c.minRelativePrecision = flexDouble(j, "minRelativePrecision", 0.0);
    c.coordClosureTol = flexDouble(j, "coordClosureTol", 0.001);
    c.levelClosureConstM = flexDouble(j, "levelClosureConstM", 0.005);
    c.hasClosingElevation = j.value("hasClosingElevation", false);
    c.endElevation = flexDouble(j, "endElevation", 0.0);

    bool anyRowHasBearing = false;
    for (const auto& sObj : j["stations"]) {
        if (!sObj.is_object()) continue;
        StationInput st;
        st.pointId = flexString(sObj, "pointId");
        st.stationName = flexString(sObj, "stationName");
        st.hasAngle = sObj.value("hasAngle", true);
        st.angleDeg = flexInt(sObj, "angleDeg", 0);
        st.angleMin = flexInt(sObj, "angleMin", 0);
        st.angleSec = flexDouble(sObj, "angleSec", 0.0);
        st.deflectionDir = (flexInt(sObj, "deflectionDir", 1) >= 0) ? 1 : -1;
        st.angleDecimalDeg = sObj.contains("angleDecimalDeg")
            ? flexDouble(sObj, "angleDecimalDeg", 0.0)
            : ((st.deflectionDir >= 0 ? 1.0 : -1.0) * (st.angleDeg + st.angleMin / 60.0 + st.angleSec / 3600.0));
        st.rawAngleText = flexString(sObj, "rawAngleText");

        st.hasBearing = sObj.value("hasBearing", false);
        st.bearingDeg = flexInt(sObj, "bearingDeg", 0);
        st.bearingMin = flexInt(sObj, "bearingMin", 0);
        st.bearingSec = flexDouble(sObj, "bearingSec", 0.0);
        st.bearingDecimalDeg = sObj.contains("bearingDecimalDeg")
            ? flexDouble(sObj, "bearingDecimalDeg", 0.0)
            : (st.bearingDeg + st.bearingMin / 60.0 + st.bearingSec / 3600.0);
        st.rawBearingText = flexString(sObj, "rawBearingText");
        if (!st.rawBearingText.empty()) st.hasBearing = true;
        if (st.hasBearing) anyRowHasBearing = true;

        st.hasDistance = sObj.value("hasDistance", true);
        st.distance = flexDouble(sObj, "distance", 0.0);
        if (sObj.contains("hasElevation")) {
            st.hasElevation = sObj.value("hasElevation", false);
        } else {
            st.hasElevation = !flexString(sObj, "elevation").empty();
        }
        st.elevation = flexDouble(sObj, "elevation", 0.0);
        st.remarks = flexString(sObj, "remarks");
        p.stations.push_back(st);
    }

    // Migrate old .travproj top-level initBearing directly into row 0 of the table
    if (!anyRowHasBearing && !p.stations.empty() &&
        (!flexString(j, "initBearingDeg").empty() || j.value("hasInitBearing", false))) {
        p.stations[0].hasBearing = true;
        p.stations[0].bearingDeg = c.initBearingDeg;
        p.stations[0].bearingMin = c.initBearingMin;
        p.stations[0].bearingSec = c.initBearingSec;
        p.stations[0].bearingDecimalDeg = c.initBearingDecimalDeg;
        p.stations[0].rawBearingText = std::to_string(c.initBearingDeg) + "° " +
            std::to_string(c.initBearingMin) + "' " + std::to_string(c.initBearingSec) + "\"";
    }

    if (j.contains("formState") && j["formState"].is_object()) {
        const auto& f = j["formState"];
        p.formState.topRightNote = flexString(f, "topRightNote", p.formState.topRightNote);
        p.formState.headerOrg = flexString(f, "headerOrg", p.formState.headerOrg);
        p.formState.headerSub = flexString(f, "headerSub", p.formState.headerSub);
        p.formState.formTitle = flexString(f, "formTitle", p.formState.formTitle);
        p.formState.footerLeft = flexString(f, "footerLeft", p.formState.footerLeft);
        p.formState.footerRight = flexString(f, "footerRight", p.formState.footerRight);
        p.formState.lockCalculatedCells = f.value("lockCalculatedCells", true);
        if (f.contains("cellOverrides") && f["cellOverrides"].is_object()) {
            for (auto it = f["cellOverrides"].begin(); it != f["cellOverrides"].end(); ++it) {
                if (it.value().is_string()) p.formState.cellOverrides[it.key()] = it.value().get<std::string>();
            }
        }
        if (f.contains("lockedCells") && f["lockedCells"].is_array()) {
            for (const auto& lv : f["lockedCells"]) {
                if (lv.is_string()) p.formState.lockedCells.insert(lv.get<std::string>());
            }
        }
        if (f.contains("extraRows") && f["extraRows"].is_array()) {
            for (const auto& rv : f["extraRows"]) {
                if (!rv.is_array()) continue;
                std::vector<std::string> row;
                for (const auto& cv : rv) row.push_back(cv.is_string() ? cv.get<std::string>() : "");
                p.formState.extraRows.push_back(row);
            }
        }
    }

    outProj = std::move(p);
    return true;
}

nlohmann::json StorageService::resultToJson(const TraverseResult& r) {
    nlohmann::json stns = nlohmann::json::array();
    for (const auto& s : r.stations) {
        stns.push_back({
            {"index", s.index},
            {"pointId", s.pointId},
            {"stationName", s.stationName},
            {"lineName", s.lineName},
            {"obsAngleDeg", s.obsAngleDeg},
            {"obsAngleDms", s.obsAngleDms},
            {"angleCorrectionDeg", s.angleCorrectionDeg},
            {"angleCorrectionSec", s.angleCorrectionSec},
            {"angleCorrectionText", s.angleCorrectionText},
            {"corrAngleDeg", s.corrAngleDeg},
            {"corrAngleDms", s.corrAngleDms},
            {"isReferenceBearing", s.isReferenceBearing},
            {"bearingDeg", s.bearingDeg},
            {"bearingDms", s.bearingDms},
            {"backBearingDeg", s.backBearingDeg},
            {"backBearingDms", s.backBearingDms},
            {"quadrantBearing", s.quadrantBearing},
            {"hasKnownBearingCheck", s.hasKnownBearingCheck},
            {"bearingCheckDiffSec", s.bearingCheckDiffSec},
            {"distance", s.distance},
            {"deltaERaw", s.deltaERaw},
            {"deltaNRaw", s.deltaNRaw},
            {"corrERaw", s.corrERaw},
            {"corrNRaw", s.corrNRaw},
            {"adjDeltaERaw", s.adjDeltaERaw},
            {"adjDeltaNRaw", s.adjDeltaNRaw},
            {"roundingAdjE", s.roundingAdjE},
            {"roundingAdjN", s.roundingAdjN},
            {"dispAdjDeltaE", s.dispAdjDeltaE},
            {"dispAdjDeltaN", s.dispAdjDeltaN},
            {"eastingRaw", s.eastingRaw},
            {"northingRaw", s.northingRaw},
            {"dispEasting", s.dispEasting},
            {"dispNorthing", s.dispNorthing},
            {"nextEastingRaw", s.nextEastingRaw},
            {"nextNorthingRaw", s.nextNorthingRaw},
            {"dispNextEasting", s.dispNextEasting},
            {"dispNextNorthing", s.dispNextNorthing},
            {"hasElevation", s.hasElevation},
            {"elevation", s.elevation},
            {"areaTermEN", s.areaTermEN},
            {"areaTermNE", s.areaTermNE},
            {"dmdValue", s.dmdValue},
            {"latRoundingMismatch", s.latRoundingMismatch},
            {"depRoundingMismatch", s.depRoundingMismatch},
            {"remarks", s.remarks}
        });
    }

    nlohmann::json checks = nlohmann::json::array();
    for (const auto& c : r.selfChecks) {
        checks.push_back({
            {"id", c.id},
            {"title", c.title},
            {"status", static_cast<int>(c.status)},
            {"measuredValue", c.measuredValue},
            {"limitOrExpected", c.limitOrExpected},
            {"explanation", c.explanation},
            {"suggestion", c.suggestion}
        });
    }

    return {
        {"isValid", r.isValid},
        {"hasComputation", r.hasComputation},
        {"errorCode", r.errorCode},
        {"errorMessage", r.errorMessage},
        {"warningMessage", r.warningMessage},
        {"engineVersion", static_cast<int>(r.engineVersion)},
        {"traverseType", static_cast<int>(r.traverseType)},
        {"angleType", static_cast<int>(r.angleType)},
        {"angularPrecisionMode", static_cast<int>(r.angularPrecisionMode)},
        {"obsDirection", static_cast<int>(r.obsDirection)},
        {"traverseDirection", static_cast<int>(r.traverseDirection)},
        {"adjustmentMethod", static_cast<int>(r.adjustmentMethod)},
        {"distanceUnit", static_cast<int>(r.distanceUnit)},
        {"decimalPlaces", r.decimalPlaces},
        {"referenceBearingIndex", r.referenceBearingIndex},
        {"referenceStationName", r.referenceStationName},
        {"sumObsAnglesDeg", r.sumObsAnglesDeg},
        {"sumObsAnglesDms", r.sumObsAnglesDms},
        {"theoreticalAngleSumDeg", r.theoreticalAngleSumDeg},
        {"theoreticalAngleSumDms", r.theoreticalAngleSumDms},
        {"angularMisclosureDeg", r.angularMisclosureDeg},
        {"angularMisclosureSec", r.angularMisclosureSec},
        {"totalAngleCorrectionSec", r.totalAngleCorrectionSec},
        {"angularToleranceSec", r.angularToleranceSec},
        {"angleCorrectionPerStnDeg", r.angleCorrectionPerStnDeg},
        {"sumCorrAnglesDeg", r.sumCorrAnglesDeg},
        {"sumCorrAnglesDms", r.sumCorrAnglesDms},
        {"initBearingDeg", r.initBearingDeg},
        {"initBearingDms", r.initBearingDms},
        {"closingBearingCheckDeg", r.closingBearingCheckDeg},
        {"closingBearingDms", r.closingBearingDms},
        {"bearingClosureErrDeg", r.bearingClosureErrDeg},
        {"maxBearingConsistencyDiffSec", r.maxBearingConsistencyDiffSec},
        {"maxForeBackErrSec", r.maxForeBackErrSec},
        {"totalDistance", r.totalDistance},
        {"sumDeltaE", r.sumDeltaE},
        {"sumDeltaN", r.sumDeltaN},
        {"sumAbsDeltaE", r.sumAbsDeltaE},
        {"sumAbsDeltaN", r.sumAbsDeltaN},
        {"sumCorrERaw", r.sumCorrERaw},
        {"sumCorrNRaw", r.sumCorrNRaw},
        {"sumAdjDeltaERaw", r.sumAdjDeltaERaw},
        {"sumAdjDeltaNRaw", r.sumAdjDeltaNRaw},
        {"sumDispAdjDeltaE", r.sumDispAdjDeltaE},
        {"sumDispAdjDeltaN", r.sumDispAdjDeltaN},
        {"totalRoundingAdjE", r.totalRoundingAdjE},
        {"totalRoundingAdjN", r.totalRoundingAdjN},
        {"linearMisclosure", r.linearMisclosure},
        {"closingLineBearingDeg", r.closingLineBearingDeg},
        {"closingLineBearingDms", r.closingLineBearingDms},
        {"closingLineDistance", r.closingLineDistance},
        {"isExactClosure", r.isExactClosure},
        {"relativePrecisionDenom", r.relativePrecisionDenom},
        {"closingEastingRaw", r.closingEastingRaw},
        {"closingNorthingRaw", r.closingNorthingRaw},
        {"dispClosingEasting", r.dispClosingEasting},
        {"dispClosingNorthing", r.dispClosingNorthing},
        {"targetClosingEasting", r.targetClosingEasting},
        {"targetClosingNorthing", r.targetClosingNorthing},
        {"coordClosureErrE", r.coordClosureErrE},
        {"coordClosureErrN", r.coordClosureErrN},
        {"sumAreaEN", r.sumAreaEN},
        {"sumAreaNE", r.sumAreaNE},
        {"signedDoubleArea", r.signedDoubleArea},
        {"areaSqM", r.areaSqM},
        {"areaHectares", r.areaHectares},
        {"areaSqUnits", r.areaSqUnits},
        {"dmdAreaSqUnits", r.dmdAreaSqUnits},
        {"dmdAreaSqM", r.dmdAreaSqM},
        {"detectedClockwise", r.detectedClockwise},
        {"hasSelfIntersection", r.hasSelfIntersection},
        {"selfIntersectionInfo", r.selfIntersectionInfo},
        {"validationStatus", r.validationStatus},
        {"validationPassed", r.validationPassed},
        {"hardErrors", r.hardErrors},
        {"hardErrorFixes", r.hardErrorFixes},
        {"warnings", r.warnings},
        {"roundingMismatchLines", r.roundingMismatchLines},
        {"roundingNote", r.roundingNote},
        {"levelClosureChecked", r.levelClosureChecked},
        {"levelClosurePass", r.levelClosurePass},
        {"levelMisclosure", r.levelMisclosure},
        {"levelTolerance", r.levelTolerance},
        {"levelClosureStatus", r.levelClosureStatus},
        {"missingElevationStations", r.missingElevationStations},
        {"roundedLinearMisclosure", r.roundedLinearMisclosure},
        {"roundedRelPrecisionDenom", r.roundedRelPrecisionDenom},
        {"stations", stns},
        {"selfChecks", checks}
    };
}

bool StorageService::saveProject(const SavedProjectData& project) {
    if (project.config.id.empty()) return false;
    ensureDirectories();
    SavedProjectData copy = project;
    if (copy.createdIso.empty()) copy.createdIso = currentIsoTime();
    copy.updatedIso = currentIsoTime();
    return atomicWriteJson(projectPath(copy.config.id), projectToJson(copy));
}

bool StorageService::loadProject(const std::string& id, SavedProjectData& outProj, bool* recovered) {
    nlohmann::json j;
    if (!readJsonWithBackup(projectPath(id), j, recovered)) return false;
    std::string err;
    return jsonToProject(j, outProj, err);
}

bool StorageService::deleteProject(const std::string& id) {
    std::error_code ec;
    fs::remove(projectPath(id), ec);
    fs::remove(projectPath(id) + ".bak", ec);
    return !ec;
}

std::vector<SavedProjectData> StorageService::listProjects() {
    std::vector<SavedProjectData> list;
    std::error_code ec;
    if (!fs::exists(projectsDir(), ec)) return list;
    for (const auto& entry : fs::directory_iterator(projectsDir(), ec)) {
        if (!entry.is_regular_file()) continue;
        std::string fn = entry.path().filename().string();
        if (fn.size() > 5 && fn.substr(fn.size() - 5) == ".json") {
            std::string id = fn.substr(0, fn.size() - 5);
            SavedProjectData p;
            if (loadProject(id, p)) list.push_back(std::move(p));
        }
    }
    std::sort(list.begin(), list.end(), [](const SavedProjectData& a, const SavedProjectData& b) {
        return a.updatedIso > b.updatedIso;
    });
    return list;
}

nlohmann::json StorageService::historyToJson(const std::vector<HistoryEntryData>& entries) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& h : entries) {
        arr.push_back({
            {"id", h.id}, {"projectId", h.projectId}, {"projectName", h.projectName},
            {"timestampIso", h.timestampIso}, {"traverseType", h.traverseType},
            {"engineVersion", h.engineVersion}, {"stationCount", h.stationCount},
            {"totalDistance", h.totalDistance}, {"linearMisclosure", h.linearMisclosure},
            {"relativePrecision", h.relativePrecision}, {"areaSqM", h.areaSqM},
            {"unitSymbol", h.unitSymbol}, {"summary", h.summary}
        });
    }
    return {{"schemaVersion", 1}, {"entries", arr}};
}

std::vector<HistoryEntryData> StorageService::jsonToHistory(const nlohmann::json& j) {
    std::vector<HistoryEntryData> list;
    if (!j.contains("entries") || !j["entries"].is_array()) return list;
    for (const auto& o : j["entries"]) {
        if (!o.is_object()) continue;
        HistoryEntryData h;
        h.id = flexString(o, "id");
        h.projectId = flexString(o, "projectId");
        h.projectName = flexString(o, "projectName");
        h.timestampIso = flexString(o, "timestampIso");
        h.traverseType = flexString(o, "traverseType");
        h.engineVersion = flexString(o, "engineVersion");
        h.stationCount = flexInt(o, "stationCount", 0);
        h.totalDistance = flexDouble(o, "totalDistance", 0.0);
        h.linearMisclosure = flexDouble(o, "linearMisclosure", 0.0);
        h.relativePrecision = flexString(o, "relativePrecision");
        h.areaSqM = flexDouble(o, "areaSqM", 0.0);
        h.unitSymbol = flexString(o, "unitSymbol", "m");
        h.summary = flexString(o, "summary");
        list.push_back(std::move(h));
    }
    return list;
}

bool StorageService::saveHistory(const std::vector<HistoryEntryData>& entries) {
    ensureDirectories();
    return atomicWriteJson(historyPath(), historyToJson(entries));
}

std::vector<HistoryEntryData> StorageService::loadHistory(bool* recovered) {
    nlohmann::json j;
    if (!readJsonWithBackup(historyPath(), j, recovered)) return {};
    return jsonToHistory(j);
}

void StorageService::recordHistory(std::vector<HistoryEntryData>& entries, const SavedProjectData& project, const TraverseResult& result) {
    HistoryEntryData h;
    h.id = generateId();
    h.projectId = project.config.id;
    h.projectName = project.config.projectName;
    h.timestampIso = currentIsoTime();
    h.traverseType = (project.config.traverseType == TraverseType::ClosedLoop)
        ? "Closed-Loop"
        : (project.config.traverseType == TraverseType::Link ? "Link" : "Open");
    h.engineVersion = (project.config.engineVersion == EngineVersion::Legacy) ? "Legacy" : "Advanced";
    h.stationCount = static_cast<int>(project.stations.size());
    h.unitSymbol = (project.config.distanceUnit == DistanceUnit::Meters) ? "m" : "ft";

    if (result.isValid) {
        h.totalDistance = result.totalDistance;
        h.linearMisclosure = result.linearMisclosure;
        h.relativePrecision = result.isExactClosure
            ? "Exact"
            : ("1:" + std::to_string(static_cast<long long>(std::llround(result.relativePrecisionDenom))));
        h.areaSqM = result.areaSqM;
        std::ostringstream oss;
        oss << h.stationCount << " stns | " << std::fixed << std::setprecision(2) << result.totalDistance
            << " " << h.unitSymbol << " | Prec: " << h.relativePrecision
            << " | Area: " << result.areaSqM << " m2";
        h.summary = oss.str();
    } else {
        h.relativePrecision = "N/A";
        h.summary = std::to_string(h.stationCount) + " stns | " + h.traverseType + " | " + result.errorMessage;
    }

    if (!entries.empty() && entries.front().projectId == project.config.id) {
        entries.erase(entries.begin());
    }
    entries.insert(entries.begin(), h);
    if (entries.size() > 200) entries.resize(200);
    saveHistory(entries);
}

bool StorageService::exportFullBackupBytes(std::string& outJsonStr, std::string& outErr) {
    try {
        nlohmann::json bundle;
        bundle["backupFormat"] = "traverse_calculator_backup_v1";
        bundle["exportedIso"] = currentIsoTime();
        bundle["workspace"] = workspaceToJson(loadWorkspace());
        bundle["history"] = historyToJson(loadHistory());
        nlohmann::json projArr = nlohmann::json::array();
        for (const auto& p : listProjects()) projArr.push_back(projectToJson(p));
        bundle["projects"] = projArr;
        outJsonStr = bundle.dump(2);
        return true;
    } catch (const std::exception& e) {
        outErr = e.what();
        return false;
    }
}

bool StorageService::importFullBackupBytes(const std::string& jsonStr, bool replaceExisting, std::string& outErr) {
    nlohmann::json bundle;
    try {
        bundle = nlohmann::json::parse(jsonStr);
    } catch (const std::exception& e) {
        outErr = std::string("Invalid JSON backup: ") + e.what();
        return false;
    }
    if (!bundle.is_object() || bundle.value("backupFormat", "") != "traverse_calculator_backup_v1" ||
        !bundle.contains("projects") || !bundle["projects"].is_array()) {
        outErr = "Unrecognized or invalid backup format.";
        return false;
    }

    std::vector<SavedProjectData> validated;
    for (const auto& pj : bundle["projects"]) {
        SavedProjectData p;
        std::string pErr;
        if (!jsonToProject(pj, p, pErr)) {
            outErr = "Backup validation failed: " + pErr;
            return false;
        }
        validated.push_back(std::move(p));
    }

    if (replaceExisting) {
        for (const auto& oldP : listProjects()) deleteProject(oldP.config.id);
    }
    for (const auto& p : validated) {
        if (!saveProject(p)) {
            outErr = "Failed saving restored project.";
            return false;
        }
    }
    if (bundle.contains("history") && bundle["history"].is_object()) {
        auto incoming = jsonToHistory(bundle["history"]);
        if (replaceExisting) {
            saveHistory(incoming);
        } else {
            auto existing = loadHistory();
            existing.insert(existing.end(), incoming.begin(), incoming.end());
            saveHistory(existing);
        }
    }
    if (replaceExisting && bundle.contains("workspace") && bundle["workspace"].is_object()) {
        saveWorkspace(jsonToWorkspace(bundle["workspace"]));
    }
    return true;
}

bool StorageService::createAutoBackup() {
    ensureDirectories();
    std::string payload, err;
    if (!exportFullBackupBytes(payload, err)) return false;
    std::string ts = currentIsoTime();
    std::replace(ts.begin(), ts.end(), ':', '-');
    std::string path = backupsDir() + "/auto_backup_" + ts + ".json";
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.good()) return false;
    out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
    out.close();

    // Keep latest 10 auto backups
    std::error_code ec;
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(backupsDir(), ec)) {
        if (e.is_regular_file()) files.push_back(e.path());
    }
    std::sort(files.begin(), files.end(), std::greater<fs::path>());
    for (size_t i = 10; i < files.size(); ++i) fs::remove(files[i], ec);
    return true;
}

} // namespace traverse
