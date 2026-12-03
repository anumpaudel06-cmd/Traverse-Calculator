#ifndef SPREADSHEET_SERVICE_H
#define SPREADSHEET_SERVICE_H

#include "StorageService.h"
#include "../core/TraverseTypes.h"

#include <string>
#include <vector>

namespace traverse {

enum class ImportRole {
    Ignore = 0,
    PointId,
    StationName,
    AngleFull,
    AngleDeg,
    AngleMin,
    AngleSec,
    DeflectionDir,
    BearingFull,
    Distance,
    Elevation,
    Remarks
};

struct SheetData {
    std::string name;
    std::vector<std::vector<std::string>> rows;
};

struct WorkbookData {
    bool ok = false;
    std::string errorMessage;
    std::vector<SheetData> sheets;
};

struct ParsedImportRow {
    int sourceRowIndex = 0;
    bool valid = true;
    std::string errorReason;
    StationInput station;
};

class SpreadsheetService {
public:
    static WorkbookData readFromBytes(const std::string& filename, const std::string& bytes);
    static WorkbookData readCsvBytes(const std::string& sheetName, const std::string& bytes);
    static WorkbookData readXlsxBytes(const std::string& bytes);
    static WorkbookData readXlsBytes(const std::string& sheetName, const std::string& bytes);

    static int detectHeaderRow(const SheetData& sheet);
    static std::vector<ImportRole> autoDetectColumns(const SheetData& sheet, int headerRow);
    static std::vector<ParsedImportRow> parseRows(
        const SheetData& sheet,
        int startDataRow,
        const std::vector<ImportRole>& mapping,
        AngleType angleType
    );

    static bool buildTemplateXlsx(std::string& outBytes, std::string& outErr);
    static bool buildResultsXlsx(const SavedProjectData& project, const TraverseResult& result,
                                 std::string& outBytes, std::string& outErr);
    static bool buildFormXlsx(const SavedProjectData& project, const TraverseResult& result,
                              const std::vector<std::string>& headers,
                              const std::vector<std::vector<std::string>>& tableRows,
                              std::string& outBytes, std::string& outErr);
    static std::string buildCsvBytes(const TraverseResult& result);

    static std::string base64Encode(const std::string& bytes);
    static std::string base64Decode(const std::string& b64);
};

} // namespace traverse

#endif // SPREADSHEET_SERVICE_H
