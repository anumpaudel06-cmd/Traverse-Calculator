#include "PdfService.h"
#include "../core/UnitConverter.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace traverse {

namespace {

// Convert UTF-8 text to WinAnsi (Latin-1 compatible) for standard PDF Type1 Helvetica
std::string toPdfWinAnsi(const std::string& utf8) {
    std::string out;
    out.reserve(utf8.size());
    for (size_t i = 0; i < utf8.size();) {
        uint8_t c = static_cast<uint8_t>(utf8[i]);
        if (c < 0x80) {
            if (c == '(' || c == ')' || c == '\\') out.push_back('\\');
            out.push_back(static_cast<char>(c));
            ++i;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < utf8.size()) {
            uint32_t cp = ((c & 0x1F) << 6) | (static_cast<uint8_t>(utf8[i + 1]) & 0x3F);
            if (cp == 0x00B0 || cp == 0x00B1 || cp == 0x00B2 || cp == 0x00D7) {
                out.push_back(static_cast<char>(cp & 0xFF));
            } else if (cp == 0x0394) { // Δ
                out.push_back('d');
            } else if (cp == 0x03A3) { // Σ
                out += "Sum";
            } else if (cp == 0x00DF) { // ß
                out.push_back('B');
            } else {
                out.push_back('?');
            }
            i += 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < utf8.size()) {
            uint32_t cp = ((c & 0x0F) << 12) | ((static_cast<uint8_t>(utf8[i + 1]) & 0x3F) << 6) |
                          (static_cast<uint8_t>(utf8[i + 2]) & 0x3F);
            if (cp == 0x2032) out.push_back('\'');
            else if (cp == 0x2033) { out.push_back('\\'); out.push_back('"'); }
            else if (cp == 0x2026) out += "...";
            else if (cp == 0x221A) out += "sqrt";
            else if (cp == 0x2192) out += "->";
            else if (cp == 0x2014 || cp == 0x2013) out.push_back('-');
            else out.push_back('?');
            i += 3;
        } else {
            ++i;
        }
    }
    return out;
}

std::vector<std::string> wrapText(const std::string& text, double maxPts, double fontSize) {
    if (text.empty()) return {""};
    double avgCharW = fontSize * 0.52;
    size_t maxChars = std::max<size_t>(4, static_cast<size_t>(std::floor(maxPts / avgCharW)));
    std::vector<std::string> lines;
    std::istringstream iss(text);
    std::string seg;
    while (std::getline(iss, seg, '\n')) {
        if (seg.size() <= maxChars) {
            lines.push_back(seg);
            continue;
        }
        size_t pos = 0;
        while (pos < seg.size()) {
            size_t len = std::min(maxChars, seg.size() - pos);
            lines.push_back(seg.substr(pos, len));
            pos += len;
        }
    }
    if (lines.empty()) lines.push_back("");
    return lines;
}

} // namespace

std::string PdfService::buildFormPdfBytes(
    const SavedProjectData& project,
    const TraverseResult& result,
    const std::vector<std::string>& headers,
    const std::vector<std::vector<std::string>>& rows,
    const PdfExportOptions& options
) {
    // PDF points: 1 pt = 1/72 in. A4 = 595.28 x 841.89; A3 = 841.89 x 1190.55
    double baseW = options.useA3 ? 841.89 : 595.28;
    double baseH = options.useA3 ? 1190.55 : 841.89;
    double W = options.landscape ? baseH : baseW;
    double H = options.landscape ? baseW : baseH;

    const double margin = 26.0;
    const double usableW = std::max(100.0, W - 2.0 * margin);
    const size_t colCount = headers.size();
    if (colCount == 0) return "";

    std::vector<double> weights(colCount, 1.0);
    for (size_t c = 0; c < colCount; ++c) {
        std::string lh = headers[c];
        std::transform(lh.begin(), lh.end(), lh.begin(), ::tolower);
        if (lh.find("s.n") != std::string::npos) weights[c] = 0.55;
        else if (lh.find("station") != std::string::npos || lh.find("line") != std::string::npos) weights[c] = 0.85;
        else if (lh.find("angle") != std::string::npos || lh.find("bearing") != std::string::npos) weights[c] = 1.45;
        else if (lh.find("remark") != std::string::npos) weights[c] = 1.25;
        else weights[c] = 1.0;
    }
    double wSum = 0.0;
    for (double w : weights) wSum += w;
    std::vector<double> colW(colCount);
    for (size_t c = 0; c < colCount; ++c) colW[c] = usableW * (weights[c] / wSum);

    const double hdrFontSize = 6.2;
    const double cellFontSize = 6.2;
    const double footerY = margin + 12.0;
    const double minContentY = footerY + 22.0;

    auto calcRowH = [&](const std::vector<std::string>& rCells, double fSize, double minH) -> double {
        size_t maxLines = 1;
        for (size_t c = 0; c < colCount && c < rCells.size(); ++c) {
            auto wrapped = wrapText(rCells[c], colW[c] - 4.0, fSize);
            maxLines = std::max(maxLines, wrapped.size());
        }
        return std::max(minH, static_cast<double>(maxLines) * (fSize + 2.5) + 6.0);
    };

    double hdrRowH = calcRowH(headers, hdrFontSize, 22.0);
    std::vector<double> rowHeights(rows.size());
    for (size_t r = 0; r < rows.size(); ++r) {
        rowHeights[r] = calcRowH(rows[r], cellFontSize, 16.0);
    }

    // Build page streams
    std::vector<std::string> pageStreams;
    size_t rowIdx = 0;
    int pageNum = 0;

    while (rowIdx < rows.size() || pageNum == 0) {
        ++pageNum;
        std::ostringstream ps;
        double y = H - margin;

        auto drawText = [&](double x, double ty, const std::string& txt, double fSize, bool bold = false) {
            ps << "BT /" << (bold ? "F2" : "F1") << " " << fSize << " Tf 0 0 0 rg 1 0 0 1 "
               << std::fixed << std::setprecision(2) << x << " " << ty << " Tm ("
               << toPdfWinAnsi(txt) << ") Tj ET\n";
        };
        auto drawCenteredText = [&](double rx, double rw, double ty, const std::string& txt, double fSize, bool bold = false) {
            double estW = static_cast<double>(txt.size()) * fSize * 0.48;
            double tx = rx + std::max(2.0, (rw - estW) * 0.5);
            drawText(tx, ty, txt, fSize, bold);
        };
        auto drawRect = [&](double rx, double ry, double rw, double rh, bool fillLight = false) {
            if (fillLight) {
                ps << "0.91 0.93 0.97 rg " << rx << " " << ry << " " << rw << " " << rh << " re f\n";
            }
            ps << "0.35 0.35 0.35 RG 0.5 w " << rx << " " << ry << " " << rw << " " << rh << " re S\n";
        };

        if (pageNum == 1) {
            drawText(margin + usableW - 200.0, y - 8.0, project.formState.topRightNote, 7.0, false);
            y -= 16.0;
            drawCenteredText(margin, usableW, y - 10.0, project.formState.headerOrg, 11.0, true);
            y -= 15.0;
            drawCenteredText(margin, usableW, y - 9.0, project.formState.headerSub, 9.5, true);
            y -= 14.0;
            drawCenteredText(margin, usableW, y - 9.0, project.formState.formTitle, 10.0, true);
            y -= 16.0;

            std::string metaL = "Project: " + project.config.projectName +
                "  |  Location: " + project.config.location +
                "  |  Instrument: " + project.config.instrument;
            std::string metaR = "Surveyor: " + project.config.surveyor + "  |  Date: " + project.config.computationDate;
            drawText(margin, y - 8.0, metaL, 7.5, false);
            drawText(margin + usableW * 0.65, y - 8.0, metaR, 7.5, false);
            y -= 16.0;
        } else {
            drawText(margin, y - 10.0, project.formState.formTitle + " - " + project.config.projectName + " (cont.)", 9.0, true);
            y -= 18.0;
        }

        // Draw table header row
        {
            double x = margin;
            double ry = y - hdrRowH;
            for (size_t c = 0; c < colCount; ++c) {
                drawRect(x, ry, colW[c], hdrRowH, true);
                auto lines = wrapText(headers[c], colW[c] - 4.0, hdrFontSize);
                double ly = y - 4.0 - hdrFontSize;
                for (const auto& ln : lines) {
                    drawCenteredText(x, colW[c], ly, ln, hdrFontSize, true);
                    ly -= (hdrFontSize + 2.2);
                }
                x += colW[c];
            }
            y = ry;
        }

        // Draw rows
        while (rowIdx < rows.size()) {
            double rh = rowHeights[rowIdx];
            if (y - rh < minContentY) break;
            double x = margin;
            double ry = y - rh;
            const auto& rCells = rows[rowIdx];
            for (size_t c = 0; c < colCount; ++c) {
                drawRect(x, ry, colW[c], rh, false);
                std::string val = (c < rCells.size()) ? rCells[c] : "";
                auto lines = wrapText(val, colW[c] - 4.0, cellFontSize);
                double ly = y - 3.5 - cellFontSize;
                for (const auto& ln : lines) {
                    drawCenteredText(x, colW[c], ly, ln, cellFontSize, false);
                    ly -= (cellFontSize + 2.2);
                }
                x += colW[c];
            }
            y = ry;
            ++rowIdx;
        }

        // Summary + Rounding Note + Level Check box on final page
        if (rowIdx >= rows.size() && result.isValid && (y - 46.0 >= minContentY)) {
            y -= 8.0;
            std::string u = UnitConverter::unitSymbol(result.distanceUnit);
            std::ostringstream sss;
            sss << std::fixed << std::setprecision(result.decimalPlaces)
                << "Status: " << result.validationStatus
                << " | Perimeter: " << result.totalDistance << " " << u
                << " | Ang Err: " << std::setprecision(2) << result.angularMisclosureSec << "\""
                << " | Lin Err: " << std::setprecision(4) << result.linearMisclosure << " " << u
                << " | Prec: " << (result.isExactClosure ? "Exact" : ("1:" + std::to_string(static_cast<long long>(std::llround(result.relativePrecisionDenom)))))
                << " | Area: " << std::setprecision(3) << result.areaSqM << " m2 (" << std::setprecision(5) << result.areaHectares << " ha)";
            drawRect(margin, y - 34.0, usableW, 34.0, true);
            drawText(margin + 6.0, y - 11.0, sss.str(), 6.8, true);
            std::string noteLine = (result.roundingNote.empty()
                ? "Adjusted values computed from unrounded data; displayed components may not add exactly due to rounding."
                : result.roundingNote) +
                (result.levelClosureStatus.empty() ? "" : ("  |  " + result.levelClosureStatus));
            drawText(margin + 6.0, y - 24.0, noteLine, 6.4, false);
        }

        // Footer placeholder for total pages
        drawText(margin, footerY, project.formState.footerLeft, 7.5, false);
        drawText(margin + usableW * 0.45, footerY, "Page " + std::to_string(pageNum) + " of __TOTAL_PAGES__", 7.5, false);
        drawText(margin + usableW * 0.72, footerY, project.formState.footerRight, 7.5, false);

        pageStreams.push_back(ps.str());
    }

    std::string totalStr = std::to_string(pageStreams.size());
    for (auto& s : pageStreams) {
        size_t pos = 0;
        while ((pos = s.find("__TOTAL_PAGES__", pos)) != std::string::npos) {
            s.replace(pos, 15, totalStr);
            pos += totalStr.size();
        }
    }

    // Assemble PDF 1.4 document
    std::ostringstream pdf;
    std::vector<size_t> offsets(1, 0);
    auto beginObj = [&](int id) {
        offsets.resize(std::max<size_t>(offsets.size(), static_cast<size_t>(id) + 1));
        offsets[id] = static_cast<size_t>(pdf.tellp());
        pdf << id << " 0 obj\n";
    };

    pdf << "%PDF-1.4\n";
    // 1: Catalog, 2: Pages, 3: Font Helvetica, 4: Font Helvetica-Bold
    // Per page i (0..P-1): Page obj = 5 + 2*i, Content obj = 6 + 2*i
    const int P = static_cast<int>(pageStreams.size());
    beginObj(1);
    pdf << "<< /Type /Catalog /Pages 2 0 R >>\nendobj\n";

    beginObj(2);
    pdf << "<< /Type /Pages /Kids [";
    for (int i = 0; i < P; ++i) pdf << (5 + 2 * i) << " 0 R ";
    pdf << "] /Count " << P << " >>\nendobj\n";

    beginObj(3);
    pdf << "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>\nendobj\n";

    beginObj(4);
    pdf << "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>\nendobj\n";

    for (int i = 0; i < P; ++i) {
        int pageObj = 5 + 2 * i;
        int contObj = 6 + 2 * i;
        beginObj(pageObj);
        pdf << "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " << std::fixed << std::setprecision(2)
            << W << " " << H << "] /Resources << /Font << /F1 3 0 R /F2 4 0 R >> >> "
            << "/Contents " << contObj << " 0 R >>\nendobj\n";

        beginObj(contObj);
        pdf << "<< /Length " << pageStreams[i].size() << " >>\nstream\n"
            << pageStreams[i] << "endstream\nendobj\n";
    }

    size_t xrefPos = static_cast<size_t>(pdf.tellp());
    int totalObjs = 5 + 2 * P;
    pdf << "xref\n0 " << totalObjs << "\n0000000000 65535 f \n";
    for (int i = 1; i < totalObjs; ++i) {
        pdf << std::setw(10) << std::setfill('0') << offsets[i] << " 00000 n \n";
    }
    pdf << "trailer\n<< /Size " << totalObjs << " /Root 1 0 R >>\nstartxref\n" << xrefPos << "\n%%EOF\n";
    return pdf.str();
}

} // namespace traverse
