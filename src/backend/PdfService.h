#ifndef PDF_SERVICE_H
#define PDF_SERVICE_H

#include "StorageService.h"
#include "../core/TraverseTypes.h"

#include <string>
#include <vector>

namespace traverse {

struct PdfExportOptions {
    bool useA3 = false;
    bool landscape = true;
};

class PdfService {
public:
    static std::string buildFormPdfBytes(
        const SavedProjectData& project,
        const TraverseResult& result,
        const std::vector<std::string>& headers,
        const std::vector<std::vector<std::string>>& rows,
        const PdfExportOptions& options
    );
};

} // namespace traverse

#endif // PDF_SERVICE_H
