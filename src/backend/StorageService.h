#ifndef STORAGE_SERVICE_H
#define STORAGE_SERVICE_H

#include "../core/TraverseTypes.h"
#include "../../third_party/nlohmann/json.hpp"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace traverse {

struct FormStateData {
    std::string topRightNote = "For Academic / Professional Surveying Use";
    std::string headerOrg = "SURVEYING & GEOMATICS COMPUTATION";
    std::string headerSub = "Traverse Calculation Sheet";
    std::string formTitle = "Traverse Computation Form";
    std::string footerLeft = "Checked By:";
    std::string footerRight = "Signature:";
    bool lockCalculatedCells = true;
    std::map<std::string, std::string> cellOverrides;
    std::set<std::string> lockedCells;
    std::vector<std::vector<std::string>> extraRows;
};

struct SavedProjectData {
    TraverseProjectConfig config;
    std::vector<StationInput> stations;
    FormStateData formState;
    std::string createdIso;
    std::string updatedIso;
    std::string lastSummary;
};

struct HistoryEntryData {
    std::string id;
    std::string projectId;
    std::string projectName;
    std::string timestampIso;
    std::string traverseType;
    std::string engineVersion;
    int stationCount = 0;
    double totalDistance = 0.0;
    double linearMisclosure = 0.0;
    std::string relativePrecision;
    double areaSqM = 0.0;
    std::string unitSymbol = "m";
    std::string summary;
};

struct WorkspaceData {
    int schemaVersion = 1;
    std::string activeProjectId;
    int activeTab = 0;
    std::string themeMode = "system"; // "system" | "light" | "dark"
    EngineVersion engineVersion = EngineVersion::Advanced;
    bool liveRecalc = true;
    bool pdfA3 = false;
    bool pdfLandscape = true;
    std::map<std::string, int> scrollPositions;
};

class StorageService {
public:
    explicit StorageService(const std::string& baseDir);

    bool ensureDirectories();
    std::string baseDir() const { return m_baseDir; }

    bool saveWorkspace(const WorkspaceData& ws);
    WorkspaceData loadWorkspace(bool* recovered = nullptr);

    bool saveProject(const SavedProjectData& project);
    bool loadProject(const std::string& id, SavedProjectData& outProj, bool* recovered = nullptr);
    bool deleteProject(const std::string& id);
    std::vector<SavedProjectData> listProjects();

    bool saveHistory(const std::vector<HistoryEntryData>& entries);
    std::vector<HistoryEntryData> loadHistory(bool* recovered = nullptr);
    void recordHistory(std::vector<HistoryEntryData>& entries, const SavedProjectData& project, const TraverseResult& result);

    bool exportFullBackupBytes(std::string& outJsonStr, std::string& outErr);
    bool importFullBackupBytes(const std::string& jsonStr, bool replaceExisting, std::string& outErr);
    bool createAutoBackup();

    static nlohmann::json projectToJson(const SavedProjectData& p);
    static bool jsonToProject(const nlohmann::json& j, SavedProjectData& outProj, std::string& outErr);
    static nlohmann::json resultToJson(const TraverseResult& r);
    static nlohmann::json workspaceToJson(const WorkspaceData& ws);
    static WorkspaceData jsonToWorkspace(const nlohmann::json& j);
    static nlohmann::json historyToJson(const std::vector<HistoryEntryData>& entries);
    static std::vector<HistoryEntryData> jsonToHistory(const nlohmann::json& j);

    static std::string generateId();
    static std::string currentIsoTime();

private:
    std::string m_baseDir;
    std::string workspacePath() const;
    std::string historyPath() const;
    std::string projectsDir() const;
    std::string backupsDir() const;
    std::string projectPath(const std::string& id) const;

    static bool atomicWriteJson(const std::string& path, const nlohmann::json& j);
    static bool readJsonWithBackup(const std::string& path, nlohmann::json& outJson, bool* recovered);
};

} // namespace traverse

#endif // STORAGE_SERVICE_H
