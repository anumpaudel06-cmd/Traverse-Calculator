#ifndef SPREADSHEET_IO_H
#define SPREADSHEET_IO_H

#include "JsonStorage.h"
#include "../core/TraverseTypes.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace traverse {

enum class ImportColumnRole {
    Ignore = 0,
    PointId,
    StationName,
    AngleFull,
    AngleDeg,
    AngleMin,
    AngleSec,
    DeflectionDir,
    Distance,
    Elevation,
    Remarks
};

struct SpreadsheetSheet {
    QString name;
    QVector<QStringList> rows;
};

struct SpreadsheetWorkbook {
    bool ok = false;
    QString errorMessage;
    QVector<SpreadsheetSheet> sheets;
};

struct ImportedRowStatus {
    int sourceRowIndex = 0; // 1-based row in sheet
    bool isBlank = false;
    bool valid = true;
    QString errorReason;
    StationInput station;
};

class SpreadsheetIo {
public:
    static SpreadsheetWorkbook readFile(const QString& filePath);
    static SpreadsheetWorkbook readCsv(const QString& filePath);
    static SpreadsheetWorkbook readXlsx(const QString& filePath);
    static SpreadsheetWorkbook readXls(const QString& filePath);

    static QVector<ImportColumnRole> autoDetectColumns(const SpreadsheetSheet& sheet, int headerRowIndex);
    static int detectHeaderRowIndex(const SpreadsheetSheet& sheet);
    static QVector<ImportedRowStatus> parseSheetRows(
        const SpreadsheetSheet& sheet,
        int startDataRow,
        const QVector<ImportColumnRole>& mapping,
        AngleType angleType,
        AngleInputMode inputMode
    );

    static bool exportTemplateXlsx(const QString& filePath, QString& outError);
    static bool exportResultsXlsx(
        const QString& filePath,
        const SavedProject& project,
        const TraverseResult& result,
        QString& outError
    );
    static bool exportFormXlsx(
        const QString& filePath,
        const SavedProject& project,
        const TraverseResult& result,
        const QVector<QStringList>& formTableRows,
        QString& outError
    );
    static bool exportCsv(
        const QString& filePath,
        const TraverseResult& result,
        QString& outError
    );

    static QString roleDisplayName(ImportColumnRole role);
};

} // namespace traverse

#endif // SPREADSHEET_IO_H
