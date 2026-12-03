#ifndef FORM_PDF_EXPORTER_H
#define FORM_PDF_EXPORTER_H

#include "JsonStorage.h"
#include "../core/TraverseTypes.h"

#include <QPageLayout>
#include <QPageSize>
#include <QString>
#include <QStringList>
#include <QVector>

class QPagedPaintDevice;

namespace traverse {

struct PdfPrintOptions {
    bool useA3 = false;
    bool landscape = true;
};

class FormPdfExporter {
public:
    static bool exportPdf(
        const QString& filePath,
        const SavedProject& project,
        const TraverseResult& result,
        const QStringList& headers,
        const QVector<QStringList>& rows,
        const PdfPrintOptions& options,
        QString& outError
    );

    static void renderToPagedDevice(
        QPagedPaintDevice* device,
        const SavedProject& project,
        const TraverseResult& result,
        const QStringList& headers,
        const QVector<QStringList>& rows
    );
};

} // namespace traverse

#endif // FORM_PDF_EXPORTER_H
