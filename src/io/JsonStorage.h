#ifndef JSON_STORAGE_H
#define JSON_STORAGE_H

#include "../core/TraverseTypes.h"

#include <QJsonObject>
#include <QMap>
#include <QSet>
#include <QString>
#include <QVector>
#include <vector>

namespace traverse {

enum class ThemeMode {
    System = 0,
    Light = 1,
    Dark = 2
};

struct FormDocumentState {
    QString topRightNote = "For Academic / Professional Surveying Use";
    QString headerOrg = "SURVEYING & GEOMATICS COMPUTATION";
    QString headerSub = "Traverse Calculation Sheet";
    QString formTitle = "Traverse Computation Form";
    QString footerLeft = "Checked By:";
    QString footerRight = "Signature:";
    bool lockCalculatedCells = true;
    // Key: "row:col" -> overridden string
    QMap<QString, QString> cellOverrides;
    // Key: "row:col" explicitly locked by user
    QSet<QString> lockedCells;
    // Extra manual rows appended to the Form
    QVector<QVector<QString>> extraRows;
};

struct SavedProject {
    TraverseProjectConfig config;
    std::vector<StationInput> stations;
    FormDocumentState formState;
    QString createdIso;
    QString updatedIso;
    QString lastSummary;
};

struct HistoryEntry {
    QString id;
    QString projectId;
    QString projectName;
    QString timestampIso;
    QString traverseType;
    QString engineVersion;
    int stationCount = 0;
    double totalDistance = 0.0;
    double linearMisclosure = 0.0;
    QString relativePrecision;
    double areaSqM = 0.0;
    QString unitSymbol = "m";
    QString summary;
};

struct WorkspaceState {
    int schemaVersion = 1;
    QString activeProjectId;
    int activeTab = 0;
    ThemeMode themeMode = ThemeMode::System;
    EngineVersion engineVersion = EngineVersion::Advanced;
    bool liveRecalc = true;
    bool pdfA3 = false;
    bool pdfLandscape = true;
    QMap<int, int> scrollPositions;
};

class JsonStorage {
public:
    explicit JsonStorage(const QString& baseDir = QString());

    QString baseDir() const { return m_baseDir; }
    bool ensureDirectories();

    // Workspace state
    bool saveWorkspace(const WorkspaceState& state);
    WorkspaceState loadWorkspace(bool* recoveredFromBackup = nullptr);

    // Projects
    bool saveProject(const SavedProject& project);
    bool loadProject(const QString& projectId, SavedProject& outProject, bool* recoveredFromBackup = nullptr);
    bool deleteProject(const QString& projectId);
    QVector<SavedProject> listProjects();

    // History
    bool saveHistory(const QVector<HistoryEntry>& entries);
    QVector<HistoryEntry> loadHistory(bool* recoveredFromBackup = nullptr);
    void appendOrUpdateHistory(QVector<HistoryEntry>& entries, const SavedProject& project, const TraverseResult& result);

    // Single project JSON import/export (supports both v3 and legacy .travproj)
    static QByteArray serializeProjectJson(const SavedProject& project);
    static bool deserializeProjectJson(const QByteArray& bytes, SavedProject& outProject, QString& outError);

    // Full workspace JSON backup & restore
    bool exportFullBackup(const QString& filePath, QString& outError);
    bool importFullBackup(const QString& filePath, bool replaceExisting, QString& outError);
    bool createAutoBackup(QString* outBackupPath = nullptr);

    // Helpers
    static QString generateUuid();
    static QString currentIsoTimestamp();

private:
    QString m_baseDir;

    QString workspacePath() const;
    QString historyPath() const;
    QString projectsDir() const;
    QString backupsDir() const;
    QString projectPath(const QString& id) const;

    static bool atomicWriteJson(const QString& path, const QJsonObject& obj);
    static bool readJsonWithBackup(const QString& path, QJsonObject& outObj, bool* recoveredFromBackup);
    static QJsonObject projectToJsonObj(const SavedProject& project);
    static bool jsonObjToProject(const QJsonObject& obj, SavedProject& outProject, QString& outError);
    static QJsonObject workspaceToJsonObj(const WorkspaceState& ws);
    static WorkspaceState jsonObjToWorkspace(const QJsonObject& obj);
    static QJsonObject historyToJsonObj(const QVector<HistoryEntry>& entries);
    static QVector<HistoryEntry> jsonObjToHistory(const QJsonObject& obj);
};

} // namespace traverse

#endif // JSON_STORAGE_H
