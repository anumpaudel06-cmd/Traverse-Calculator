#include "FormPdfExporter.h"
#include "../core/UnitConverter.h"

#include <QFile>
#include <QFont>
#include <QFontMetricsF>
#include <QPagedPaintDevice>
#include <QPainter>
#include <QPdfWriter>
#include <QRectF>

#include <algorithm>
#include <cmath>

namespace traverse {

bool FormPdfExporter::exportPdf(
    const QString& filePath,
    const SavedProject& project,
    const TraverseResult& result,
    const QStringList& headers,
    const QVector<QStringList>& rows,
    const PdfPrintOptions& options,
    QString& outError
) {
    QFile outFile(filePath);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        outError = "Failed to open PDF output file: " + filePath;
        return false;
    }
    QPdfWriter writer(&outFile);
    writer.setCreator("Traverse Calculator v3");
    writer.setTitle(project.formState.formTitle);
    writer.setResolution(150);

    QPageSize pageSize(options.useA3 ? QPageSize::A3 : QPageSize::A4);
    QPageLayout::Orientation orient = options.landscape
        ? QPageLayout::Landscape
        : QPageLayout::Portrait;
    writer.setPageLayout(QPageLayout(pageSize, orient, QMarginsF(10, 10, 10, 10), QPageLayout::Millimeter));

    renderToPagedDevice(&writer, project, result, headers, rows);
    outFile.close();
    if (outFile.size() <= 0) {
        outError = "Failed to generate PDF at: " + filePath;
        return false;
    }
    return true;
}

void FormPdfExporter::renderToPagedDevice(
    QPagedPaintDevice* device,
    const SavedProject& project,
    const TraverseResult& result,
    const QStringList& headers,
    const QVector<QStringList>& rows
) {
    if (!device) return;
    QPainter painter(device);
    if (!painter.isActive()) return;

    const QRectF pageRect = painter.viewport();
    const double W = pageRect.width();
    const double H = pageRect.height();
    const double margin = 12.0;
    const double usableW = std::max(100.0, W - 2.0 * margin);

    const int colCount = headers.size();
    if (colCount <= 0) {
        painter.end();
        return;
    }

    // Proportional weights for standard Form columns
    QVector<double> weights(colCount, 1.0);
    for (int c = 0; c < colCount; ++c) {
        QString h = headers[c].toLower();
        if (h.contains("s.n")) weights[c] = 0.55;
        else if (h.contains("station")) weights[c] = 0.9;
        else if (h.contains("line")) weights[c] = 0.9;
        else if (h.contains("angle") || h.contains("bearing")) weights[c] = 1.35;
        else if (h.contains("remark")) weights[c] = 1.25;
        else weights[c] = 1.05;
    }
    double sumW = 0.0;
    for (double w : weights) sumW += w;
    QVector<double> colWidths(colCount);
    for (int c = 0; c < colCount; ++c) {
        colWidths[c] = usableW * (weights[c] / sumW);
    }

    QFont titleFont("Sans Serif", 11, QFont::Bold);
    QFont subFont("Sans Serif", 9, QFont::Bold);
    QFont metaFont("Sans Serif", 8);
    QFont hdrFont("Sans Serif", 7, QFont::Bold);
    QFont cellFont("Sans Serif", 7);

    auto measureRowHeight = [&](const QStringList& cells, const QFont& font, double minH) -> double {
        QFontMetricsF fm(font);
        double maxH = minH;
        for (int c = 0; c < colCount && c < cells.size(); ++c) {
            QRectF br = fm.boundingRect(QRectF(0, 0, std::max(10.0, colWidths[c] - 8.0), 1000.0),
                                        Qt::TextWordWrap | Qt::AlignCenter, cells[c]);
            maxH = std::max(maxH, br.height() + 10.0);
        }
        return maxH;
    };

    const double tableHeaderH = measureRowHeight(headers, hdrFont, 34.0);
    const double footerReserve = 55.0;

    auto drawHeaderBlock = [&](double& y, int pageNum) {
        painter.setPen(Qt::black);
        if (pageNum == 1) {
            painter.setFont(QFont("Sans Serif", 7, QFont::StyleItalic));
            painter.drawText(QRectF(margin, y, usableW, 16), Qt::AlignRight | Qt::AlignVCenter,
                             project.formState.topRightNote);
            y += 16;

            painter.setFont(titleFont);
            painter.drawText(QRectF(margin, y, usableW, 22), Qt::AlignCenter, project.formState.headerOrg);
            y += 20;

            painter.setFont(subFont);
            painter.drawText(QRectF(margin, y, usableW, 18), Qt::AlignCenter, project.formState.headerSub);
            y += 18;

            painter.setFont(subFont);
            painter.drawText(QRectF(margin, y, usableW, 18), Qt::AlignCenter, project.formState.formTitle);
            y += 22;

            painter.setFont(metaFont);
            QString leftMeta = QString("Project: %1   |   Location: %2   |   Instrument: %3")
                .arg(QString::fromStdString(project.config.projectName),
                     QString::fromStdString(project.config.location),
                     QString::fromStdString(project.config.instrument));
            QString rightMeta = QString("Surveyor: %1   |   Date: %2")
                .arg(QString::fromStdString(project.config.surveyor),
                     QString::fromStdString(project.config.computationDate));
            painter.drawText(QRectF(margin, y, usableW * 0.62, 18), Qt::AlignLeft | Qt::AlignVCenter, leftMeta);
            painter.drawText(QRectF(margin + usableW * 0.62, y, usableW * 0.38, 18), Qt::AlignRight | Qt::AlignVCenter, rightMeta);
            y += 22;
        } else {
            painter.setFont(subFont);
            painter.drawText(QRectF(margin, y, usableW, 20), Qt::AlignLeft | Qt::AlignVCenter,
                             project.formState.formTitle + " — " + QString::fromStdString(project.config.projectName) + " (cont.)");
            y += 24;
        }

        // Draw table column headers
        double x = margin;
        painter.setFont(hdrFont);
        for (int c = 0; c < colCount; ++c) {
            QRectF cellRect(x, y, colWidths[c], tableHeaderH);
            painter.fillRect(cellRect, QColor(232, 238, 247));
            painter.setPen(QPen(Qt::black, 0.8));
            painter.drawRect(cellRect);
            painter.drawText(cellRect.adjusted(3, 2, -3, -2),
                             Qt::AlignCenter | Qt::TextWordWrap, headers[c]);
            x += colWidths[c];
        }
        y += tableHeaderH;
    };

    auto drawFooter = [&](int pageNum, int totalPages) {
        double fy = H - footerReserve + 12.0;
        painter.setPen(Qt::black);
        painter.setFont(metaFont);
        painter.drawText(QRectF(margin, fy, usableW * 0.4, 20), Qt::AlignLeft | Qt::AlignVCenter,
                         project.formState.footerLeft);
        painter.drawText(QRectF(margin + usableW * 0.4, fy, usableW * 0.3, 20), Qt::AlignCenter | Qt::AlignVCenter,
                         QString("Page %1 of %2").arg(pageNum).arg(totalPages));
        painter.drawText(QRectF(margin + usableW * 0.7, fy, usableW * 0.3, 20), Qt::AlignRight | Qt::AlignVCenter,
                         project.formState.footerRight);
    };

    // First pass: calculate total pages
    QVector<double> rowHeights;
    rowHeights.reserve(rows.size());
    for (const QStringList& r : rows) {
        rowHeights.append(measureRowHeight(r, cellFont, 22.0));
    }

    int totalPages = 1;
    {
        double y = margin + 116.0 + tableHeaderH;
        for (int r = 0; r < rows.size(); ++r) {
            if (y + rowHeights[r] > H - footerReserve) {
                ++totalPages;
                y = margin + 24.0 + tableHeaderH;
            }
            y += rowHeights[r];
        }
        if (result.isValid && y + 48.0 > H - footerReserve) {
            ++totalPages;
        }
    }

    // Second pass: draw
    int pageNum = 1;
    double y = margin;
    drawHeaderBlock(y, pageNum);

    painter.setFont(cellFont);
    for (int r = 0; r < rows.size(); ++r) {
        double rh = rowHeights[r];
        if (y + rh > H - footerReserve) {
            drawFooter(pageNum, totalPages);
            device->newPage();
            ++pageNum;
            y = margin;
            drawHeaderBlock(y, pageNum);
            painter.setFont(cellFont);
        }
        double x = margin;
        const QStringList& cols = rows[r];
        for (int c = 0; c < colCount; ++c) {
            QRectF cellRect(x, y, colWidths[c], rh);
            painter.setPen(QPen(QColor(80, 80, 80), 0.6));
            painter.drawRect(cellRect);
            QString txt = (c < cols.size()) ? cols[c] : QString();
            painter.setPen(Qt::black);
            painter.drawText(cellRect.adjusted(3, 2, -3, -2),
                             Qt::AlignCenter | Qt::TextWordWrap, txt);
            x += colWidths[c];
        }
        y += rh;
    }

    // Summary strip after table
    if (result.isValid) {
        if (y + 44.0 > H - footerReserve) {
            drawFooter(pageNum, totalPages);
            device->newPage();
            ++pageNum;
            y = margin + 10.0;
        }
        y += 10.0;
        QString u = UnitConverter::unitSymbol(result.distanceUnit);
        QString sumLine = QString("Summary: Perimeter = %1 %2  |  Angular Misclosure = %3\"  |  "
                                  "Linear Misclosure = %4 %2  |  Precision = %5  |  "
                                  "Closing Line = %6 (%7 %2)  |  Area = %8 m\xC2\xB2 (%9 ha)")
            .arg(result.totalDistance, 0, 'f', result.decimalPlaces)
            .arg(u)
            .arg(result.angularMisclosureSec, 0, 'f', 2)
            .arg(result.linearMisclosure, 0, 'f', 4)
            .arg(result.isExactClosure ? QString("Exact") : QString("1:%1").arg(qRound(result.relativePrecisionDenom)))
            .arg(QString::fromStdString(result.closingLineBearingDms))
            .arg(result.closingLineDistance, 0, 'f', 4)
            .arg(result.areaSqM, 0, 'f', 3)
            .arg(result.areaHectares, 0, 'f', 5);
        painter.setFont(metaFont);
        painter.drawRect(QRectF(margin, y, usableW, 30.0));
        painter.drawText(QRectF(margin + 6, y + 2, usableW - 12, 26.0),
                         Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, sumLine);
    }

    drawFooter(pageNum, totalPages);
    painter.end();
}

} // namespace traverse
