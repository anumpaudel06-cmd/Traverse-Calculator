#include "JsonStorage.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

namespace traverse {

JsonStorage::JsonStorage(const QString& baseDir) {
    if (baseDir.isEmpty()) {
        QString loc = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (loc.isEmpty()) loc = QDir::homePath() + "/.traverse_calculator";
        m_baseDir = loc;
    } else {
        m_baseDir = baseDir;
    }
    ensureDirectories();
}

QString JsonStorage::workspacePath() const { return m_baseDir + "/workspace.json"; }
QString JsonStorage::historyPath() const { return m_baseDir + "/history.json"; }
QString JsonStorage::projectsDir() const { return m_baseDir + "/projects"; }
QString JsonStorage::backupsDir() const { return m_baseDir + "/backups"; }
QString JsonStorage::projectPath(const QString& id) const { return projectsDir() + "/" + id + ".json"; }

bool JsonStorage::ensureDirectories() {
    QDir root(m_baseDir);
    if (!root.exists() && !root.mkpath(".")) return false;
    if (!QDir(projectsDir()).exists() && !QDir(projectsDir()).mkpath(".")) return false;
    if (!QDir(backupsDir()).exists() && !QDir(backupsDir()).mkpath(".")) return false;
    return true;
}

QString JsonStorage::generateUuid() {
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString JsonStorage::currentIsoTimestamp() {
    return QDateTime::currentDateTime().toString(Qt::ISODate);
}

bool JsonStorage::atomicWriteJson(const QString& path, const QJsonObject& obj) {
    QFileInfo fi(path);
    QDir().mkpath(fi.absolutePath());

    // Preserve previous valid file as .bak before replacing
    if (QFile::exists(path)) {
        QFile prev(path);
        if (prev.open(QIODevice::ReadOnly)) {
            QByteArray prevBytes = prev.readAll();
            prev.close();
            QJsonParseError err{};
            QJsonDocument doc = QJsonDocument::fromJson(prevBytes, &err);
            if (err.error == QJsonParseError::NoError && doc.isObject()) {
                QSaveFile bak(path + ".bak");
                if (bak.open(QIODevice::WriteOnly)) {
                    bak.write(prevBytes);
                    bak.commit();
                }
            }
        }
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    QJsonDocument doc(obj);
    file.write(doc.toJson(QJsonDocument::Indented));
    return file.commit();
}

bool JsonStorage::readJsonWithBackup(const QString& path, QJsonObject& outObj, bool* recoveredFromBackup) {
    if (recoveredFromBackup) *recoveredFromBackup = false;

    auto tryRead = [&](const QString& p) -> bool {
        QFile f(p);
        if (!f.exists() || !f.open(QIODevice::ReadOnly)) return false;
        QByteArray data = f.readAll();
        f.close();
        QJsonParseError err{};
        QJsonDocument doc = QJsonDocument::fromJson(data, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) return false;
        outObj = doc.object();
        return true;
    };

    if (tryRead(path)) return true;
    if (tryRead(path + ".bak")) {
        if (recoveredFromBackup) *recoveredFromBackup = true;
        return true;
    }
    return false;
}

QJsonObject JsonStorage::workspaceToJsonObj(const WorkspaceState& ws) {
    QJsonObject obj;
    obj["schemaVersion"] = ws.schemaVersion;
    obj["activeProjectId"] = ws.activeProjectId;
    obj["activeTab"] = ws.activeTab;
    obj["themeMode"] = static_cast<int>(ws.themeMode);
    obj["engineVersion"] = static_cast<int>(ws.engineVersion);
    obj["liveRecalc"] = ws.liveRecalc;
    obj["pdfA3"] = ws.pdfA3;
    obj["pdfLandscape"] = ws.pdfLandscape;

    QJsonObject scrolls;
    for (auto it = ws.scrollPositions.constBegin(); it != ws.scrollPositions.constEnd(); ++it) {
        scrolls[QString::number(it.key())] = it.value();
    }
    obj["scrollPositions"] = scrolls;
    return obj;
}

WorkspaceState JsonStorage::jsonObjToWorkspace(const QJsonObject& obj) {
    WorkspaceState ws;
    ws.schemaVersion = obj["schemaVersion"].toInt(1);
    ws.activeProjectId = obj["activeProjectId"].toString();
    ws.activeTab = obj["activeTab"].toInt(0);
    int tm = obj["themeMode"].toInt(0);
    ws.themeMode = (tm >= 0 && tm <= 2) ? static_cast<ThemeMode>(tm) : ThemeMode::System;
    int ev = obj["engineVersion"].toInt(1);
    ws.engineVersion = (ev == 0) ? EngineVersion::Legacy : EngineVersion::Advanced;
    ws.liveRecalc = obj["liveRecalc"].toBool(true);
    ws.pdfA3 = obj["pdfA3"].toBool(false);
    ws.pdfLandscape = obj["pdfLandscape"].toBool(true);

    QJsonObject scrolls = obj["scrollPositions"].toObject();
    for (auto it = scrolls.constBegin(); it != scrolls.constEnd(); ++it) {
        bool ok = false;
        int k = it.key().toInt(&ok);
        if (ok) ws.scrollPositions[k] = it.value().toInt(0);
    }
    return ws;
}

bool JsonStorage::saveWorkspace(const WorkspaceState& state) {
    ensureDirectories();
    return atomicWriteJson(workspacePath(), workspaceToJsonObj(state));
}

WorkspaceState JsonStorage::loadWorkspace(bool* recoveredFromBackup) {
    QJsonObject obj;
    if (!readJsonWithBackup(workspacePath(), obj, recoveredFromBackup)) {
        return WorkspaceState{};
    }
    return jsonObjToWorkspace(obj);
}

QJsonObject JsonStorage::projectToJsonObj(const SavedProject& p) {
    QJsonObject obj;
    obj["schemaVersion"] = 2;
    obj["id"] = QString::fromStdString(p.config.id);
    obj["createdIso"] = p.createdIso;
    obj["updatedIso"] = p.updatedIso;
    obj["lastSummary"] = p.lastSummary;

    const auto& c = p.config;
    obj["projectName"] = QString::fromStdString(c.projectName);
    obj["location"] = QString::fromStdString(c.location);
    obj["instrument"] = QString::fromStdString(c.instrument);
    obj["surveyor"] = QString::fromStdString(c.surveyor);
    obj["computedBy"] = QString::fromStdString(c.computedBy);
    obj["checkedBy"] = QString::fromStdString(c.checkedBy);
    obj["computationDate"] = QString::fromStdString(c.computationDate);

    obj["engineVersion"] = static_cast<int>(c.engineVersion);
    obj["traverseType"] = static_cast<int>(c.traverseType);
    obj["angleType"] = static_cast<int>(c.angleType);
    obj["angleInputMode"] = static_cast<int>(c.angleInputMode);
    obj["angularPrecisionMode"] = static_cast<int>(c.angularPrecisionMode);
    obj["obsDirection"] = static_cast<int>(c.obsDirection);
    obj["traverseDirection"] = static_cast<int>(c.traverseDirection);
    obj["adjustmentMethod"] = static_cast<int>(c.adjustmentMethod);
    obj["distanceUnit"] = static_cast<int>(c.distanceUnit);
    obj["decimalPlaces"] = c.decimalPlaces;

    obj["hasInitBearing"] = c.hasInitBearing;
    obj["initBearingDeg"] = c.initBearingDeg;
    obj["initBearingMin"] = c.initBearingMin;
    obj["initBearingSec"] = c.initBearingSec;
    obj["initBearingDecimalDeg"] = c.initBearingDecimalDeg;
    obj["initEasting"] = c.initEasting;
    obj["initNorthing"] = c.initNorthing;
    obj["hasInitElevation"] = c.hasInitElevation;
    obj["initElevation"] = c.initElevation;

    obj["hasClosingCoords"] = c.hasClosingCoords;
    obj["endEasting"] = c.endEasting;
    obj["endNorthing"] = c.endNorthing;
    obj["hasClosingBearing"] = c.hasClosingBearing;
    obj["endBearingDeg"] = c.endBearingDeg;
    obj["endBearingMin"] = c.endBearingMin;
    obj["endBearingSec"] = c.endBearingSec;
    obj["endBearingDecimalDeg"] = c.endBearingDecimalDeg;

    obj["maxAngularMisclosureSec"] = c.maxAngularMisclosureSec;
    obj["angularConstantA"] = c.angularConstantA;
    obj["minRelativePrecision"] = c.minRelativePrecision;
    obj["coordClosureTol"] = c.coordClosureTol;

    QJsonArray stnsArr;
    for (const auto& st : p.stations) {
        QJsonObject sObj;
        sObj["pointId"] = QString::fromStdString(st.pointId);
        sObj["stationName"] = QString::fromStdString(st.stationName);
        sObj["hasAngle"] = st.hasAngle;
        sObj["angleDeg"] = st.angleDeg;
        sObj["angleMin"] = st.angleMin;
        sObj["angleSec"] = st.angleSec;
        sObj["deflectionDir"] = st.deflectionDir;
        sObj["angleDecimalDeg"] = st.angleDecimalDeg;
        sObj["rawAngleText"] = QString::fromStdString(st.rawAngleText);
        sObj["hasDistance"] = st.hasDistance;
        sObj["distance"] = st.distance;
        sObj["hasElevation"] = st.hasElevation;
        sObj["elevation"] = st.elevation;
        sObj["remarks"] = QString::fromStdString(st.remarks);
        stnsArr.append(sObj);
    }
    obj["stations"] = stnsArr;

    // Form state
    QJsonObject formObj;
    formObj["topRightNote"] = p.formState.topRightNote;
    formObj["headerOrg"] = p.formState.headerOrg;
    formObj["headerSub"] = p.formState.headerSub;
    formObj["formTitle"] = p.formState.formTitle;
    formObj["footerLeft"] = p.formState.footerLeft;
    formObj["footerRight"] = p.formState.footerRight;
    formObj["lockCalculatedCells"] = p.formState.lockCalculatedCells;

    QJsonObject overridesObj;
    for (auto it = p.formState.cellOverrides.constBegin(); it != p.formState.cellOverrides.constEnd(); ++it) {
        overridesObj[it.key()] = it.value();
    }
    formObj["cellOverrides"] = overridesObj;

    QJsonArray lockedArr;
    for (const QString& k : p.formState.lockedCells) lockedArr.append(k);
    formObj["lockedCells"] = lockedArr;

    QJsonArray extraArr;
    for (const auto& row : p.formState.extraRows) {
        QJsonArray rArr;
        for (const QString& cell : row) rArr.append(cell);
        extraArr.append(rArr);
    }
    formObj["extraRows"] = extraArr;
    obj["formState"] = formObj;

    return obj;
}

namespace {
double readFlexDouble(const QJsonValue& v, double fallback = 0.0) {
    if (v.isDouble()) return v.toDouble(fallback);
    if (v.isString()) {
        bool ok = false;
        double d = v.toString().trimmed().toDouble(&ok);
        if (ok) return d;
    }
    return fallback;
}
int readFlexInt(const QJsonValue& v, int fallback = 0) {
    if (v.isDouble()) return v.toInt(fallback);
    if (v.isString()) {
        bool ok = false;
        int i = v.toString().trimmed().toInt(&ok);
        if (ok) return i;
    }
    return fallback;
}
} // namespace

bool JsonStorage::jsonObjToProject(const QJsonObject& obj, SavedProject& outProject, QString& outError) {
    if (!obj.contains("stations") || !obj["stations"].isArray()) {
        outError = "Invalid project JSON: missing 'stations' array.";
        return false;
    }

    SavedProject p;
    auto& c = p.config;

    QString id = obj["id"].toString();
    c.id = id.isEmpty() ? generateUuid().toStdString() : id.toStdString();
    p.createdIso = obj["createdIso"].toString(currentIsoTimestamp());
    p.updatedIso = obj["updatedIso"].toString(currentIsoTimestamp());
    p.lastSummary = obj["lastSummary"].toString();

    c.projectName = obj["projectName"].toString("Loaded Traverse").toStdString();
    c.location = obj["location"].toString().toStdString();
    c.instrument = obj["instrument"].toString().toStdString();
    c.surveyor = obj["surveyor"].toString().toStdString();
    c.computedBy = obj["computedBy"].toString().toStdString();
    c.checkedBy = obj["checkedBy"].toString().toStdString();
    c.computationDate = obj["computationDate"].toString().toStdString();

    c.engineVersion = (obj["engineVersion"].toInt(1) == 0) ? EngineVersion::Legacy : EngineVersion::Advanced;
    c.traverseType = static_cast<TraverseType>(std::clamp(obj["traverseType"].toInt(0), 0, 2));
    c.angleType = static_cast<AngleType>(std::clamp(obj["angleType"].toInt(0), 0, 4));
    c.angleInputMode = static_cast<AngleInputMode>(std::clamp(obj["angleInputMode"].toInt(0), 0, 1));
    c.angularPrecisionMode = static_cast<AngularPrecisionMode>(std::clamp(obj["angularPrecisionMode"].toInt(0), 0, 1));
    c.obsDirection = static_cast<ObsDirection>(std::clamp(obj["obsDirection"].toInt(0), 0, 1));
    c.traverseDirection = static_cast<TraverseDirection>(std::clamp(obj["traverseDirection"].toInt(1), 0, 1));
    c.adjustmentMethod = static_cast<AdjustmentMethod>(std::clamp(obj["adjustmentMethod"].toInt(0), 0, 1));
    c.distanceUnit = static_cast<DistanceUnit>(std::clamp(obj["distanceUnit"].toInt(0), 0, 1));
    c.decimalPlaces = std::clamp(obj["decimalPlaces"].toInt(3), 3, 8);

    c.hasInitBearing = obj.contains("hasInitBearing") ? obj["hasInitBearing"].toBool(true) : true;
    c.initBearingDeg = readFlexInt(obj["initBearingDeg"], 0);
    c.initBearingMin = readFlexInt(obj["initBearingMin"], 0);
    c.initBearingSec = readFlexDouble(obj["initBearingSec"], 0.0);
    c.initBearingDecimalDeg = obj.contains("initBearingDecimalDeg")
        ? readFlexDouble(obj["initBearingDecimalDeg"], 0.0)
        : (c.initBearingDeg + c.initBearingMin / 60.0 + c.initBearingSec / 3600.0);
    c.initEasting = readFlexDouble(obj["initEasting"], 1000.0);
    c.initNorthing = readFlexDouble(obj["initNorthing"], 1000.0);
    c.hasInitElevation = obj.contains("hasInitElevation")
        ? obj["hasInitElevation"].toBool(false)
        : !obj["initElevation"].toString().trimmed().isEmpty();
    c.initElevation = readFlexDouble(obj["initElevation"], 0.0);

    c.hasClosingCoords = obj["hasClosingCoords"].toBool(false);
    c.endEasting = readFlexDouble(obj["endEasting"], 1000.0);
    c.endNorthing = readFlexDouble(obj["endNorthing"], 1000.0);
    c.hasClosingBearing = obj["hasClosingBearing"].toBool(false);
    c.endBearingDeg = readFlexInt(obj["endBearingDeg"], 0);
    c.endBearingMin = readFlexInt(obj["endBearingMin"], 0);
    c.endBearingSec = readFlexDouble(obj["endBearingSec"], 0.0);
    c.endBearingDecimalDeg = readFlexDouble(obj["endBearingDecimalDeg"], 0.0);

    c.maxAngularMisclosureSec = readFlexDouble(obj["maxAngularMisclosureSec"], 300.0);
    c.angularConstantA = obj.contains("angularConstantA") ? readFlexDouble(obj["angularConstantA"], 60.0) : 60.0;
    c.minRelativePrecision = readFlexDouble(obj["minRelativePrecision"], 0.0);
    c.coordClosureTol = obj.contains("coordClosureTol") ? readFlexDouble(obj["coordClosureTol"], 0.01) : 0.01;

    QJsonArray stns = obj["stations"].toArray();
    for (const QJsonValue& val : stns) {
        if (!val.isObject()) continue;
        QJsonObject sObj = val.toObject();
        StationInput st;
        st.pointId = sObj["pointId"].toString().toStdString();
        st.stationName = sObj["stationName"].toString().toStdString();
        st.hasAngle = sObj.contains("hasAngle") ? sObj["hasAngle"].toBool(true) : true;
        st.angleDeg = readFlexInt(sObj["angleDeg"], 0);
        st.angleMin = readFlexInt(sObj["angleMin"], 0);
        st.angleSec = readFlexDouble(sObj["angleSec"], 0.0);
        st.deflectionDir = sObj["deflectionDir"].toInt(1) >= 0 ? 1 : -1;
        st.angleDecimalDeg = sObj.contains("angleDecimalDeg")
            ? readFlexDouble(sObj["angleDecimalDeg"], 0.0)
            : ((st.deflectionDir >= 0 ? 1.0 : -1.0) * (st.angleDeg + st.angleMin / 60.0 + st.angleSec / 3600.0));
        st.rawAngleText = sObj["rawAngleText"].toString().toStdString();
        st.hasDistance = sObj.contains("hasDistance") ? sObj["hasDistance"].toBool(true) : true;
        st.distance = readFlexDouble(sObj["distance"], 0.0);
        if (sObj.contains("hasElevation")) {
            st.hasElevation = sObj["hasElevation"].toBool(false);
        } else {
            st.hasElevation = sObj["elevation"].isDouble() || !sObj["elevation"].toString().trimmed().isEmpty();
        }
        st.elevation = readFlexDouble(sObj["elevation"], 0.0);
        st.remarks = sObj["remarks"].toString().toStdString();
        p.stations.push_back(st);
    }

    if (obj.contains("formState") && obj["formState"].isObject()) {
        QJsonObject fObj = obj["formState"].toObject();
        p.formState.topRightNote = fObj["topRightNote"].toString(p.formState.topRightNote);
        p.formState.headerOrg = fObj["headerOrg"].toString(p.formState.headerOrg);
        p.formState.headerSub = fObj["headerSub"].toString(p.formState.headerSub);
        p.formState.formTitle = fObj["formTitle"].toString(p.formState.formTitle);
        p.formState.footerLeft = fObj["footerLeft"].toString(p.formState.footerLeft);
        p.formState.footerRight = fObj["footerRight"].toString(p.formState.footerRight);
        p.formState.lockCalculatedCells = fObj["lockCalculatedCells"].toBool(true);

        QJsonObject overrides = fObj["cellOverrides"].toObject();
        for (auto it = overrides.constBegin(); it != overrides.constEnd(); ++it) {
            p.formState.cellOverrides[it.key()] = it.value().toString();
        }
        QJsonArray lockedArr = fObj["lockedCells"].toArray();
        for (const auto& lv : lockedArr) p.formState.lockedCells.insert(lv.toString());

        QJsonArray extraArr = fObj["extraRows"].toArray();
        for (const auto& rv : extraArr) {
            QVector<QString> row;
            for (const auto& cv : rv.toArray()) row.append(cv.toString());
            p.formState.extraRows.append(row);
        }
    }

    outProject = std::move(p);
    return true;
}

bool JsonStorage::saveProject(const SavedProject& project) {
    if (project.config.id.empty()) return false;
    ensureDirectories();
    SavedProject copy = project;
    if (copy.createdIso.isEmpty()) copy.createdIso = currentIsoTimestamp();
    copy.updatedIso = currentIsoTimestamp();
    return atomicWriteJson(projectPath(QString::fromStdString(copy.config.id)), projectToJsonObj(copy));
}

bool JsonStorage::loadProject(const QString& projectId, SavedProject& outProject, bool* recoveredFromBackup) {
    QJsonObject obj;
    if (!readJsonWithBackup(projectPath(projectId), obj, recoveredFromBackup)) {
        return false;
    }
    QString err;
    return jsonObjToProject(obj, outProject, err);
}

bool JsonStorage::deleteProject(const QString& projectId) {
    bool ok = true;
    QString p = projectPath(projectId);
    if (QFile::exists(p)) ok &= QFile::remove(p);
    if (QFile::exists(p + ".bak")) QFile::remove(p + ".bak");
    return ok;
}

QVector<SavedProject> JsonStorage::listProjects() {
    QVector<SavedProject> list;
    QDir dir(projectsDir());
    QStringList files = dir.entryList({"*.json"}, QDir::Files, QDir::Time);
    for (const QString& fn : files) {
        QString id = fn.left(fn.size() - 5);
        SavedProject p;
        if (loadProject(id, p)) {
            list.append(p);
        }
    }
    return list;
}

QJsonObject JsonStorage::historyToJsonObj(const QVector<HistoryEntry>& entries) {
    QJsonObject obj;
    obj["schemaVersion"] = 1;
    QJsonArray arr;
    for (const auto& h : entries) {
        QJsonObject o;
        o["id"] = h.id;
        o["projectId"] = h.projectId;
        o["projectName"] = h.projectName;
        o["timestampIso"] = h.timestampIso;
        o["traverseType"] = h.traverseType;
        o["engineVersion"] = h.engineVersion;
        o["stationCount"] = h.stationCount;
        o["totalDistance"] = h.totalDistance;
        o["linearMisclosure"] = h.linearMisclosure;
        o["relativePrecision"] = h.relativePrecision;
        o["areaSqM"] = h.areaSqM;
        o["unitSymbol"] = h.unitSymbol;
        o["summary"] = h.summary;
        arr.append(o);
    }
    obj["entries"] = arr;
    return obj;
}

QVector<HistoryEntry> JsonStorage::jsonObjToHistory(const QJsonObject& obj) {
    QVector<HistoryEntry> list;
    QJsonArray arr = obj["entries"].toArray();
    for (const auto& v : arr) {
        if (!v.isObject()) continue;
        QJsonObject o = v.toObject();
        HistoryEntry h;
        h.id = o["id"].toString();
        h.projectId = o["projectId"].toString();
        h.projectName = o["projectName"].toString();
        h.timestampIso = o["timestampIso"].toString();
        h.traverseType = o["traverseType"].toString();
        h.engineVersion = o["engineVersion"].toString();
        h.stationCount = o["stationCount"].toInt();
        h.totalDistance = o["totalDistance"].toDouble();
        h.linearMisclosure = o["linearMisclosure"].toDouble();
        h.relativePrecision = o["relativePrecision"].toString();
        h.areaSqM = o["areaSqM"].toDouble();
        h.unitSymbol = o["unitSymbol"].toString("m");
        h.summary = o["summary"].toString();
        list.append(h);
    }
    return list;
}

bool JsonStorage::saveHistory(const QVector<HistoryEntry>& entries) {
    ensureDirectories();
    return atomicWriteJson(historyPath(), historyToJsonObj(entries));
}

QVector<HistoryEntry> JsonStorage::loadHistory(bool* recoveredFromBackup) {
    QJsonObject obj;
    if (!readJsonWithBackup(historyPath(), obj, recoveredFromBackup)) {
        return {};
    }
    return jsonObjToHistory(obj);
}

void JsonStorage::appendOrUpdateHistory(QVector<HistoryEntry>& entries, const SavedProject& project, const TraverseResult& result) {
    const QString pid = QString::fromStdString(project.config.id);
    HistoryEntry h;
    h.id = generateUuid();
    h.projectId = pid;
    h.projectName = QString::fromStdString(project.config.projectName);
    h.timestampIso = currentIsoTimestamp();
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
            : QString("1:%1").arg(qRound(result.relativePrecisionDenom));
        h.areaSqM = result.areaSqM;
        h.summary = QString("%1 stns | %2 %3 | Prec: %4 | Area: %5 m\xC2\xB2")
            .arg(h.stationCount)
            .arg(result.totalDistance, 0, 'f', 2)
            .arg(h.unitSymbol)
            .arg(h.relativePrecision)
            .arg(result.areaSqM, 0, 'f', 2);
    } else {
        h.relativePrecision = "N/A";
        h.summary = QString("%1 stns | %2 | %3")
            .arg(h.stationCount)
            .arg(h.traverseType)
            .arg(result.errorMessage.empty() ? "Uncomputed" : QString::fromStdString(result.errorMessage));
    }

    // Remove older entry for same projectId if updated within the last minute, else keep history trail (cap 200)
    if (!entries.isEmpty() && entries.first().projectId == pid) {
        entries.removeFirst();
    }
    entries.prepend(h);
    while (entries.size() > 200) {
        entries.removeLast();
    }
    saveHistory(entries);
}

QByteArray JsonStorage::serializeProjectJson(const SavedProject& project) {
    return QJsonDocument(projectToJsonObj(project)).toJson(QJsonDocument::Indented);
}

bool JsonStorage::deserializeProjectJson(const QByteArray& bytes, SavedProject& outProject, QString& outError) {
    QJsonParseError err{};
    QJsonDocument doc = QJsonDocument::fromJson(bytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        outError = "Invalid JSON file: " + err.errorString();
        return false;
    }
    return jsonObjToProject(doc.object(), outProject, outError);
}

bool JsonStorage::exportFullBackup(const QString& filePath, QString& outError) {
    QJsonObject bundle;
    bundle["backupFormat"] = "traverse_calculator_backup_v1";
    bundle["exportedIso"] = currentIsoTimestamp();
    bundle["workspace"] = workspaceToJsonObj(loadWorkspace());
    bundle["history"] = historyToJsonObj(loadHistory());

    QJsonArray projArr;
    for (const auto& p : listProjects()) {
        projArr.append(projectToJsonObj(p));
    }
    bundle["projects"] = projArr;

    if (!atomicWriteJson(filePath, bundle)) {
        outError = "Failed to write backup JSON file to " + filePath;
        return false;
    }
    return true;
}

bool JsonStorage::importFullBackup(const QString& filePath, bool replaceExisting, QString& outError) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        outError = "Unable to open backup file: " + filePath;
        return false;
    }
    QByteArray data = f.readAll();
    f.close();

    QJsonParseError err{};
    QJsonDocument doc = QJsonDocument::fromJson(data, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        outError = "Backup file is not valid JSON: " + err.errorString();
        return false;
    }

    QJsonObject bundle = doc.object();
    if (bundle["backupFormat"].toString() != "traverse_calculator_backup_v1" ||
        !bundle["projects"].isArray()) {
        outError = "Unrecognized or invalid backup format.";
        return false;
    }

    // Validate all projects before touching existing data!
    QVector<SavedProject> validated;
    QJsonArray projArr = bundle["projects"].toArray();
    for (const QJsonValue& val : projArr) {
        if (!val.isObject()) {
            outError = "Backup contains an invalid project entry.";
            return false;
        }
        SavedProject p;
        QString pErr;
        if (!jsonObjToProject(val.toObject(), p, pErr)) {
            outError = "Backup validation failed: " + pErr;
            return false;
        }
        validated.append(p);
    }

    if (replaceExisting) {
        for (const auto& oldP : listProjects()) {
            deleteProject(QString::fromStdString(oldP.config.id));
        }
    }

    for (const auto& p : validated) {
        if (!saveProject(p)) {
            outError = "Failed while saving restored project.";
            return false;
        }
    }

    if (bundle.contains("history") && bundle["history"].isObject()) {
        auto incomingHist = jsonObjToHistory(bundle["history"].toObject());
        if (replaceExisting) {
            saveHistory(incomingHist);
        } else {
            auto existingHist = loadHistory();
            for (const auto& ih : incomingHist) existingHist.append(ih);
            saveHistory(existingHist);
        }
    }

    if (replaceExisting && bundle.contains("workspace") && bundle["workspace"].isObject()) {
        saveWorkspace(jsonObjToWorkspace(bundle["workspace"].toObject()));
    }

    return true;
}

bool JsonStorage::createAutoBackup(QString* outBackupPath) {
    ensureDirectories();
    QString ts = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
    QString path = backupsDir() + "/auto_backup_" + ts + ".json";
    QString err;
    if (!exportFullBackup(path, err)) return false;
    if (outBackupPath) *outBackupPath = path;

    // Keep only the 10 most recent auto-backups
    QDir dir(backupsDir());
    QStringList files = dir.entryList({"auto_backup_*.json"}, QDir::Files, QDir::Time);
    for (int i = 10; i < files.size(); ++i) {
        QFile::remove(backupsDir() + "/" + files[i]);
    }
    return true;
}

} // namespace traverse
