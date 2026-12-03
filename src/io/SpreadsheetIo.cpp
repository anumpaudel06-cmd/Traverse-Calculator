#include "SpreadsheetIo.h"
#include "../core/AngleUtils.h"
#include "../core/UnitConverter.h"
#include "../../third_party/miniz/miniz.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextStream>
#include <QXmlStreamReader>
#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace traverse {

namespace {

QString xmlEsc(const QString& s) {
    QString r = s;
    r.replace('&', "&amp;");
    r.replace('<', "&lt;");
    r.replace('>', "&gt;");
    r.replace('"', "&quot;");
    r.replace('\'', "&apos;");
    return r;
}

QString colLetter(int idx) {
    QString out;
    int n = idx;
    while (n >= 0) {
        out.prepend(QChar('A' + (n % 26)));
        n = (n / 26) - 1;
    }
    return out;
}

int colRefToIndex(const QString& ref) {
    int col = 0;
    for (QChar ch : ref) {
        if (ch.isLetter()) {
            col = col * 26 + (ch.toUpper().unicode() - 'A' + 1);
        } else {
            break;
        }
    }
    return std::max(0, col - 1);
}

QStringList parseDelimitedLine(const QString& line, QChar delim) {
    QStringList cells;
    QString cur;
    bool inQuotes = false;
    for (int i = 0; i < line.size(); ++i) {
        QChar c = line[i];
        if (inQuotes) {
            if (c == '"') {
                if (i + 1 < line.size() && line[i + 1] == '"') {
                    cur.append('"');
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                cur.append(c);
            }
        } else {
            if (c == '"') {
                inQuotes = true;
            } else if (c == delim) {
                cells.append(cur.trimmed());
                cur.clear();
            } else {
                cur.append(c);
            }
        }
    }
    cells.append(cur.trimmed());
    return cells;
}

QChar detectDelimiter(const QStringList& sampleLines) {
    int commas = 0, semis = 0, tabs = 0;
    for (const QString& l : sampleLines) {
        commas += l.count(',');
        semis += l.count(';');
        tabs += l.count('\t');
    }
    if (tabs >= commas && tabs >= semis && tabs > 0) return '\t';
    if (semis > commas) return ';';
    return ',';
}

QByteArray readZipEntry(mz_zip_archive& zip, const QString& entryName) {
    QByteArray utf8 = entryName.toUtf8();
    int idx = mz_zip_reader_locate_file(&zip, utf8.constData(), nullptr, 0);
    if (idx < 0) return {};
    size_t sz = 0;
    void* ptr = mz_zip_reader_extract_to_heap(&zip, static_cast<mz_uint>(idx), &sz, 0);
    if (!ptr) return {};
    QByteArray out(static_cast<const char*>(ptr), static_cast<int>(sz));
    mz_free(ptr);
    return out;
}

bool writeZipXlsx(const QString& filePath, const QVector<QPair<QString, QByteArray>>& entries, QString& outError) {
    mz_zip_archive zip{};
    if (!mz_zip_writer_init_heap(&zip, 0, 0)) {
        outError = "Failed to initialize in-memory XLSX writer.";
        return false;
    }

    for (const auto& e : entries) {
        QByteArray nameUtf8 = e.first.toUtf8();
        if (!mz_zip_writer_add_mem(&zip, nameUtf8.constData(),
                                   e.second.constData(), static_cast<size_t>(e.second.size()),
                                   MZ_DEFAULT_COMPRESSION)) {
            mz_zip_writer_end(&zip);
            outError = "Failed writing XLSX entry: " + e.first;
            return false;
        }
    }

    void* heapBuf = nullptr;
    size_t heapSize = 0;
    if (!mz_zip_writer_finalize_heap_archive(&zip, &heapBuf, &heapSize)) {
        mz_zip_writer_end(&zip);
        outError = "Failed finalizing XLSX archive.";
        return false;
    }
    QByteArray outBytes(static_cast<const char*>(heapBuf), static_cast<int>(heapSize));
    mz_free(heapBuf);
    mz_zip_writer_end(&zip);

    if (filePath.startsWith("content://")) {
        QFile f(filePath);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            outError = "Failed opening destination URI for writing: " + filePath;
            return false;
        }
        if (f.write(outBytes) != outBytes.size()) {
            outError = "Failed writing XLSX bytes to URI: " + filePath;
            return false;
        }
        f.close();
        return true;
    }

    QSaveFile sf(filePath);
    if (!sf.open(QIODevice::WriteOnly)) {
        outError = "Failed opening XLSX file for writing: " + filePath;
        return false;
    }
    if (sf.write(outBytes) != outBytes.size() || !sf.commit()) {
        outError = "Failed committing XLSX file: " + filePath;
        return false;
    }
    return true;
}

// ---------------- Minimal OLE2 + BIFF8 .xls Reader ----------------
double decodeRk(quint32 rk) {
    bool div100 = (rk & 0x01) != 0;
    bool isInt = (rk & 0x02) != 0;
    double val = 0.0;
    if (isInt) {
        qint32 iv = static_cast<qint32>(rk) >> 2;
        val = static_cast<double>(iv);
    } else {
        quint64 bits = static_cast<quint64>(rk & 0xFFFFFFFCu) << 32;
        double d = 0.0;
        std::memcpy(&d, &bits, sizeof(double));
        val = d;
    }
    if (div100) val /= 100.0;
    return val;
}

QByteArray extractOle2WorkbookStream(const QByteArray& fileBytes) {
    if (fileBytes.size() < 512) return {};
    static const unsigned char oleSig[8] = {0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1};
    if (std::memcmp(fileBytes.constData(), oleSig, 8) != 0) return {};

    auto u16 = [&](int off) -> quint16 {
        if (off + 2 > fileBytes.size()) return 0;
        return qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(fileBytes.constData() + off));
    };
    auto u32 = [&](int off) -> quint32 {
        if (off + 4 > fileBytes.size()) return 0;
        return qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(fileBytes.constData() + off));
    };

    quint16 secShift = u16(30);
    if (secShift < 7 || secShift > 16) return {};
    int secSize = 1 << secShift;
    quint32 dirFirstSec = u32(48);

    // Build FAT table from DIFAT (first 109 entries at offset 76)
    QVector<quint32> fatSecs;
    for (int i = 0; i < 109; ++i) {
        quint32 s = u32(76 + i * 4);
        if (s < 0xFFFFFFFCu) fatSecs.append(s);
    }

    auto readSec = [&](quint32 secIdx) -> QByteArray {
        qint64 off = 512LL + static_cast<qint64>(secIdx) * secSize;
        if (off < 0 || off + secSize > fileBytes.size()) return {};
        return fileBytes.mid(static_cast<int>(off), secSize);
    };

    QVector<quint32> fat;
    for (quint32 fs : fatSecs) {
        QByteArray b = readSec(fs);
        if (b.isEmpty()) break;
        for (int off = 0; off + 4 <= b.size(); off += 4) {
            fat.append(qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(b.constData() + off)));
        }
    }

    auto readChain = [&](quint32 startSec, quint32 maxBytes) -> QByteArray {
        QByteArray out;
        quint32 cur = startSec;
        int guard = 0;
        while (cur < 0xFFFFFFFCu && cur < static_cast<quint32>(fat.size()) && guard < 100000) {
            out.append(readSec(cur));
            if (maxBytes > 0 && static_cast<quint32>(out.size()) >= maxBytes) {
                out.truncate(static_cast<int>(maxBytes));
                break;
            }
            cur = fat[static_cast<int>(cur)];
            ++guard;
        }
        return out;
    };

    QByteArray dirBytes = readChain(dirFirstSec, 0);
    for (int off = 0; off + 128 <= dirBytes.size(); off += 128) {
        quint16 nameLen = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(dirBytes.constData() + off + 64));
        if (nameLen < 2 || nameLen > 64) continue;
        QString name = QString::fromUtf16(
            reinterpret_cast<const char16_t*>(dirBytes.constData() + off),
            (nameLen / 2) - 1
        );
        if (name.compare("Workbook", Qt::CaseInsensitive) == 0 ||
            name.compare("Book", Qt::CaseInsensitive) == 0) {
            quint32 startSec = qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(dirBytes.constData() + off + 116));
            quint32 streamSize = qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(dirBytes.constData() + off + 120));
            return readChain(startSec, streamSize);
        }
    }
    return {};
}

QString readBiffString(const QByteArray& data, int& pos, bool twoByteLen) {
    if (pos + (twoByteLen ? 2 : 1) + 1 > data.size()) return {};
    int charCount = twoByteLen
        ? qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(data.constData() + pos))
        : static_cast<unsigned char>(data[pos]);
    pos += (twoByteLen ? 2 : 1);
    unsigned char flags = static_cast<unsigned char>(data[pos++]);
    bool isUtf16 = (flags & 0x01) != 0;
    bool hasExt = (flags & 0x04) != 0;
    bool hasRich = (flags & 0x08) != 0;
    int richRuns = 0;
    int extSize = 0;
    if (hasRich && pos + 2 <= data.size()) {
        richRuns = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(data.constData() + pos));
        pos += 2;
    }
    if (hasExt && pos + 4 <= data.size()) {
        extSize = static_cast<int>(qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(data.constData() + pos)));
        pos += 4;
    }

    int byteLen = isUtf16 ? charCount * 2 : charCount;
    if (pos + byteLen > data.size()) byteLen = std::max<int>(0, static_cast<int>(data.size()) - pos);
    QString result;
    if (isUtf16) {
        result = QString::fromUtf16(reinterpret_cast<const char16_t*>(data.constData() + pos), byteLen / 2);
    } else {
        result = QString::fromLatin1(data.constData() + pos, byteLen);
    }
    pos += byteLen + richRuns * 4 + extSize;
    return result;
}

SpreadsheetWorkbook parseBiff8Workbook(const QByteArray& wb) {
    SpreadsheetWorkbook res;
    if (wb.size() < 8) {
        res.errorMessage = "Empty BIFF8 workbook stream.";
        return res;
    }

    struct BoundSheet { QString name; quint32 offset; };
    QVector<BoundSheet> sheets;
    QStringList sst;

    int pos = 0;
    while (pos + 4 <= wb.size()) {
        quint16 recId = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(wb.constData() + pos));
        quint16 recLen = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(wb.constData() + pos + 2));
        pos += 4;
        if (pos + recLen > wb.size()) break;

        if (recId == 0x0085 && recLen >= 8) { // BOUNDSHEET
            quint32 shOff = qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(wb.constData() + pos));
            int p = pos + 6;
            QString name = readBiffString(wb, p, false);
            sheets.append({name, shOff});
        } else if (recId == 0x00FC && recLen >= 8) { // SST
            QByteArray sstBuf = wb.mid(pos, recLen);
            int nextPos = pos + recLen;
            while (nextPos + 4 <= wb.size()) {
                quint16 nId = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(wb.constData() + nextPos));
                quint16 nLen = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(wb.constData() + nextPos + 2));
                if (nId != 0x003C || nextPos + 4 + nLen > wb.size()) break; // CONTINUE
                sstBuf.append(wb.mid(nextPos + 4, nLen));
                nextPos += 4 + nLen;
            }
            quint32 uniqueCount = qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(sstBuf.constData() + 4));
            int sp = 8;
            for (quint32 i = 0; i < uniqueCount && sp < sstBuf.size(); ++i) {
                sst.append(readBiffString(sstBuf, sp, true));
            }
            pos = nextPos;
            continue;
        } else if (recId == 0x000A) { // EOF of globals
            pos += recLen;
            break;
        }
        pos += recLen;
    }

    for (const auto& bs : sheets) {
        if (static_cast<int>(bs.offset) >= wb.size()) continue;
        SpreadsheetSheet sh;
        sh.name = bs.name.isEmpty() ? QString("Sheet%1").arg(res.sheets.size() + 1) : bs.name;

        QMap<int, QMap<int, QString>> grid;
        int maxRow = -1, maxCol = -1;
        auto setCell = [&](int r, int c, const QString& v) {
            if (r < 0 || c < 0) return;
            grid[r][c] = v;
            maxRow = std::max(maxRow, r);
            maxCol = std::max(maxCol, c);
        };

        int p = static_cast<int>(bs.offset);
        while (p + 4 <= wb.size()) {
            quint16 recId = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(wb.constData() + p));
            quint16 recLen = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(wb.constData() + p + 2));
            p += 4;
            if (p + recLen > wb.size()) break;
            const uchar* d = reinterpret_cast<const uchar*>(wb.constData() + p);

            if (recId == 0x000A) { // EOF
                break;
            } else if (recId == 0x00FD && recLen >= 10) { // LABELSST
                int r = qFromLittleEndian<quint16>(d);
                int c = qFromLittleEndian<quint16>(d + 2);
                int idx = static_cast<int>(qFromLittleEndian<quint32>(d + 6));
                if (idx >= 0 && idx < sst.size()) setCell(r, c, sst[idx]);
            } else if (recId == 0x0204 && recLen >= 8) { // LABEL
                int r = qFromLittleEndian<quint16>(d);
                int c = qFromLittleEndian<quint16>(d + 2);
                int tp = p + 6;
                setCell(r, c, readBiffString(wb, tp, true));
            } else if (recId == 0x0203 && recLen >= 14) { // NUMBER
                int r = qFromLittleEndian<quint16>(d);
                int c = qFromLittleEndian<quint16>(d + 2);
                double num = 0.0;
                std::memcpy(&num, d + 6, sizeof(double));
                setCell(r, c, QString::number(num, 'g', 15));
            } else if (recId == 0x027E && recLen >= 10) { // RK
                int r = qFromLittleEndian<quint16>(d);
                int c = qFromLittleEndian<quint16>(d + 2);
                quint32 rk = qFromLittleEndian<quint32>(d + 6);
                setCell(r, c, QString::number(decodeRk(rk), 'g', 15));
            } else if (recId == 0x00BD && recLen >= 6) { // MULRK
                int r = qFromLittleEndian<quint16>(d);
                int cFirst = qFromLittleEndian<quint16>(d + 2);
                int cLast = qFromLittleEndian<quint16>(d + recLen - 2);
                for (int c = cFirst, off = 4; c <= cLast && off + 6 <= recLen - 2; ++c, off += 6) {
                    quint32 rk = qFromLittleEndian<quint32>(d + off + 2);
                    setCell(r, c, QString::number(decodeRk(rk), 'g', 15));
                }
            } else if (recId == 0x0006 && recLen >= 22) { // FORMULA cached value
                int r = qFromLittleEndian<quint16>(d);
                int c = qFromLittleEndian<quint16>(d + 2);
                if (d[12] != 0xFF || d[13] != 0xFF) {
                    double num = 0.0;
                    std::memcpy(&num, d + 6, sizeof(double));
                    setCell(r, c, QString::number(num, 'g', 15));
                }
            }
            p += recLen;
        }

        for (int r = 0; r <= maxRow; ++r) {
            QStringList row;
            for (int c = 0; c <= maxCol; ++c) {
                row.append(grid[r].value(c));
            }
            sh.rows.append(row);
        }
        res.sheets.append(sh);
    }

    res.ok = !res.sheets.isEmpty();
    if (!res.ok) res.errorMessage = "No readable worksheets found inside XLS file.";
    return res;
}

SpreadsheetWorkbook parseSpreadsheetMlXml(const QByteArray& bytes) {
    SpreadsheetWorkbook wb;
    QXmlStreamReader xml(bytes);
    SpreadsheetSheet curSheet;
    QStringList curRow;
    bool inSheet = false, inRow = false, inData = false;
    QString curCellText;
    int colIdx = 0;

    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            QString name = xml.name().toString();
            if (name == "Worksheet") {
                inSheet = true;
                curSheet = SpreadsheetSheet{};
                curSheet.name = xml.attributes().value("ss:Name").toString();
                if (curSheet.name.isEmpty()) curSheet.name = xml.attributes().value("Name").toString();
                if (curSheet.name.isEmpty()) curSheet.name = QString("Sheet%1").arg(wb.sheets.size() + 1);
            } else if (inSheet && name == "Row") {
                inRow = true;
                curRow.clear();
                colIdx = 0;
            } else if (inRow && name == "Cell") {
                QString idxAttr = xml.attributes().value("ss:Index").toString();
                if (idxAttr.isEmpty()) idxAttr = xml.attributes().value("Index").toString();
                if (!idxAttr.isEmpty()) {
                    int target = idxAttr.toInt() - 1;
                    while (curRow.size() < target) curRow.append(QString());
                    colIdx = target;
                }
            } else if (inRow && name == "Data") {
                inData = true;
                curCellText.clear();
            }
        } else if (xml.isCharacters() && inData) {
            curCellText.append(xml.text().toString());
        } else if (xml.isEndElement()) {
            QString name = xml.name().toString();
            if (name == "Data") {
                inData = false;
                while (curRow.size() <= colIdx) curRow.append(QString());
                curRow[colIdx] = curCellText.trimmed();
                ++colIdx;
            } else if (name == "Row" && inRow) {
                inRow = false;
                curSheet.rows.append(curRow);
            } else if (name == "Worksheet" && inSheet) {
                inSheet = false;
                wb.sheets.append(curSheet);
            }
        }
    }
    wb.ok = !wb.sheets.isEmpty();
    return wb;
}

} // namespace

SpreadsheetWorkbook SpreadsheetIo::readFile(const QString& filePath) {
    QString ext = QFileInfo(filePath).suffix().toLower();
    if (ext == "xlsx") return readXlsx(filePath);
    if (ext == "xls") return readXls(filePath);
    return readCsv(filePath);
}

SpreadsheetWorkbook SpreadsheetIo::readCsv(const QString& filePath) {
    SpreadsheetWorkbook wb;
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        wb.errorMessage = "Could not open file: " + filePath;
        return wb;
    }

    QTextStream ts(&f);
    QStringList lines;
    while (!ts.atEnd()) {
        QString l = ts.readLine();
        if (!l.isEmpty() && l.startsWith(QChar(0xFEFF))) l.remove(0, 1);
        lines.append(l);
    }
    f.close();

    if (lines.isEmpty()) {
        wb.errorMessage = "CSV file is empty.";
        return wb;
    }

    QChar delim = detectDelimiter(lines.mid(0, 10));
    SpreadsheetSheet sh;
    sh.name = QFileInfo(filePath).baseName();
    for (const QString& l : lines) {
        sh.rows.append(parseDelimitedLine(l, delim));
    }
    wb.sheets.append(sh);
    wb.ok = true;
    return wb;
}

SpreadsheetWorkbook SpreadsheetIo::readXlsx(const QString& filePath) {
    SpreadsheetWorkbook wb;
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        wb.errorMessage = "Failed to open XLSX file: " + filePath;
        return wb;
    }
    QByteArray zipBytes = f.readAll();
    f.close();

    mz_zip_archive zip{};
    if (!mz_zip_reader_init_mem(&zip, zipBytes.constData(), static_cast<size_t>(zipBytes.size()), 0)) {
        wb.errorMessage = "Failed to open XLSX archive (file may be corrupted or not an .xlsx file).";
        return wb;
    }

    // 1. Shared Strings
    QStringList sharedStrings;
    {
        QByteArray ssBytes = readZipEntry(zip, "xl/sharedStrings.xml");
        if (!ssBytes.isEmpty()) {
            QXmlStreamReader xml(ssBytes);
            bool inSi = false, inT = false;
            QString cur;
            while (!xml.atEnd()) {
                xml.readNext();
                if (xml.isStartElement()) {
                    if (xml.name() == QString("si")) { inSi = true; cur.clear(); }
                    else if (inSi && xml.name() == QString("t")) { inT = true; }
                } else if (xml.isCharacters() && inT) {
                    cur.append(xml.text().toString());
                } else if (xml.isEndElement()) {
                    if (xml.name() == QString("t")) inT = false;
                    else if (xml.name() == QString("si")) { inSi = false; sharedStrings.append(cur); }
                }
            }
        }
    }

    // 2. Relationships (xl/_rels/workbook.xml.rels)
    QMap<QString, QString> relTargets;
    {
        QByteArray relBytes = readZipEntry(zip, "xl/_rels/workbook.xml.rels");
        QXmlStreamReader xml(relBytes);
        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isStartElement() && xml.name() == QString("Relationship")) {
                QString id = xml.attributes().value("Id").toString();
                QString target = xml.attributes().value("Target").toString();
                if (!target.startsWith('/')) {
                    if (!target.startsWith("xl/")) target = "xl/" + target;
                } else {
                    target = target.mid(1);
                }
                relTargets[id] = target;
            }
        }
    }

    // 3. Workbook sheets
    QVector<QPair<QString, QString>> sheetDefs;
    {
        QByteArray wbBytes = readZipEntry(zip, "xl/workbook.xml");
        QXmlStreamReader xml(wbBytes);
        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isStartElement() && xml.name() == QString("sheet")) {
                QString name = xml.attributes().value("name").toString();
                QString rid = xml.attributes().value("r:id").toString();
                if (rid.isEmpty()) rid = xml.attributes().value("http://schemas.openxmlformats.org/officeDocument/2006/relationships", "id").toString();
                QString target = relTargets.value(rid);
                if (target.isEmpty()) target = QString("xl/worksheets/sheet%1.xml").arg(sheetDefs.size() + 1);
                sheetDefs.append({name, target});
            }
        }
    }
    if (sheetDefs.isEmpty()) {
        sheetDefs.append(QPair<QString, QString>{"Sheet1", "xl/worksheets/sheet1.xml"});
    }

    // 4. Parse each worksheet
    for (const auto& def : sheetDefs) {
        QByteArray shBytes = readZipEntry(zip, def.second);
        if (shBytes.isEmpty()) continue;

        SpreadsheetSheet sh;
        sh.name = def.first;

        QMap<int, QMap<int, QString>> grid;
        int maxRow = -1, maxCol = -1;

        QXmlStreamReader xml(shBytes);
        int curRow = -1, curCol = -1;
        QString cellType;
        bool inV = false, inT = false;
        QString valBuf;

        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isStartElement()) {
                QString tag = xml.name().toString();
                if (tag == "row") {
                    int r = xml.attributes().value("r").toInt();
                    curRow = (r > 0) ? (r - 1) : (curRow + 1);
                    curCol = -1;
                } else if (tag == "c") {
                    QString ref = xml.attributes().value("r").toString();
                    curCol = ref.isEmpty() ? (curCol + 1) : colRefToIndex(ref);
                    cellType = xml.attributes().value("t").toString();
                    valBuf.clear();
                } else if (tag == "v") {
                    inV = true;
                    valBuf.clear();
                } else if (tag == "t") {
                    inT = true;
                }
            } else if (xml.isCharacters() && (inV || inT)) {
                valBuf.append(xml.text().toString());
            } else if (xml.isEndElement()) {
                QString tag = xml.name().toString();
                if (tag == "v") inV = false;
                else if (tag == "t") inT = false;
                else if (tag == "c") {
                    QString finalVal = valBuf.trimmed();
                    if (cellType == "s") {
                        bool ok = false;
                        int ssIdx = finalVal.toInt(&ok);
                        if (ok && ssIdx >= 0 && ssIdx < sharedStrings.size()) {
                            finalVal = sharedStrings[ssIdx];
                        }
                    } else if (cellType == "b") {
                        finalVal = (finalVal == "1") ? "TRUE" : "FALSE";
                    }
                    if (curRow >= 0 && curCol >= 0) {
                        grid[curRow][curCol] = finalVal;
                        maxRow = std::max(maxRow, curRow);
                        maxCol = std::max(maxCol, curCol);
                    }
                }
            }
        }

        for (int r = 0; r <= maxRow; ++r) {
            QStringList row;
            for (int c = 0; c <= maxCol; ++c) {
                row.append(grid[r].value(c));
            }
            sh.rows.append(row);
        }
        wb.sheets.append(sh);
    }

    mz_zip_reader_end(&zip);
    wb.ok = !wb.sheets.isEmpty();
    if (!wb.ok) wb.errorMessage = "No worksheets found inside XLSX file.";
    return wb;
}

SpreadsheetWorkbook SpreadsheetIo::readXls(const QString& filePath) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        SpreadsheetWorkbook wb;
        wb.errorMessage = "Failed to open XLS file: " + filePath;
        return wb;
    }
    QByteArray bytes = f.readAll();
    f.close();

    // Try OLE2 / BIFF8 binary XLS
    QByteArray wbStream = extractOle2WorkbookStream(bytes);
    if (!wbStream.isEmpty()) {
        SpreadsheetWorkbook biff = parseBiff8Workbook(wbStream);
        if (biff.ok) return biff;
    }

    // Fallback 1: SpreadsheetML 2003 XML
    if (bytes.contains("<Workbook") && bytes.contains("<Worksheet")) {
        SpreadsheetWorkbook xmlWb = parseSpreadsheetMlXml(bytes);
        if (xmlWb.ok) return xmlWb;
    }

    // Fallback 2: Tab/comma delimited text saved with .xls extension
    if (!bytes.contains('\0')) {
        return readCsv(filePath);
    }

    SpreadsheetWorkbook fail;
    fail.errorMessage = "Could not parse XLS file (supported: BIFF8 binary .xls, XML Spreadsheet 2003, or delimited text .xls).";
    return fail;
}

int SpreadsheetIo::detectHeaderRowIndex(const SpreadsheetSheet& sheet) {
    for (int r = 0; r < std::min<int>(15, sheet.rows.size()); ++r) {
        int textHits = 0;
        for (const QString& c : sheet.rows[r]) {
            QString l = c.trimmed().toLower();
            if (l.contains("station") || l.contains("stn") || l.contains("angle") ||
                l.contains("dist") || l.contains("deg") || l.contains("point") ||
                l.contains("bearing") || l.contains("azimuth") || l.contains("elev") ||
                l.contains("remark")) {
                ++textHits;
            }
        }
        if (textHits >= 2) return r;
    }
    return 0;
}

QVector<ImportColumnRole> SpreadsheetIo::autoDetectColumns(const SpreadsheetSheet& sheet, int headerRowIndex) {
    int maxCols = 0;
    for (const auto& r : sheet.rows) maxCols = std::max<int>(maxCols, r.size());
    QVector<ImportColumnRole> roles(maxCols, ImportColumnRole::Ignore);
    if (headerRowIndex < 0 || headerRowIndex >= sheet.rows.size()) return roles;

    const QStringList& hdr = sheet.rows[headerRowIndex];
    for (int c = 0; c < hdr.size(); ++c) {
        QString h = hdr[c].trimmed().toLower();
        h.replace('\n', ' ');
        if (h.isEmpty()) continue;
        if (h == "s.n" || h == "sn" || h == "sl" || h == "no" || h == "#") {
            roles[c] = ImportColumnRole::Ignore;
        } else if (h.contains("point") && h.contains("id")) {
            roles[c] = ImportColumnRole::PointId;
        } else if (h.contains("station") || h == "stn" || h == "name" || h == "pt") {
            roles[c] = ImportColumnRole::StationName;
        } else if (h.contains("deg") || h == "d") {
            roles[c] = ImportColumnRole::AngleDeg;
        } else if (h.contains("min") || h == "m") {
            roles[c] = ImportColumnRole::AngleMin;
        } else if (h.contains("sec") || h == "s") {
            roles[c] = ImportColumnRole::AngleSec;
        } else if (h.contains("defl") || h.contains("dir") || h == "r/l") {
            roles[c] = ImportColumnRole::DeflectionDir;
        } else if ((h.contains("angle") || h.contains("bearing") || h.contains("azim") || h.contains("obs")) &&
                   !h.contains("corr") && !h.contains("adj")) {
            roles[c] = ImportColumnRole::AngleFull;
        } else if (h.contains("dist") || h.contains("length") || h == "d (m)") {
            roles[c] = ImportColumnRole::Distance;
        } else if (h.contains("elev") || h == "rl" || h == "z") {
            roles[c] = ImportColumnRole::Elevation;
        } else if (h.contains("remark") || h.contains("note") || h.contains("desc")) {
            roles[c] = ImportColumnRole::Remarks;
        }
    }
    return roles;
}

QVector<ImportedRowStatus> SpreadsheetIo::parseSheetRows(
    const SpreadsheetSheet& sheet,
    int startDataRow,
    const QVector<ImportColumnRole>& mapping,
    AngleType angleType,
    AngleInputMode inputMode
) {
    QVector<ImportedRowStatus> out;
    for (int r = std::max(0, startDataRow); r < sheet.rows.size(); ++r) {
        const QStringList& row = sheet.rows[r];
        bool allEmpty = true;
        for (const QString& cell : row) {
            if (!cell.trimmed().isEmpty()) { allEmpty = false; break; }
        }
        if (allEmpty) continue; // Ignore blank rows gracefully

        ImportedRowStatus status;
        status.sourceRowIndex = r + 1;
        QString fullAngleStr, degStr, minStr, secStr, dirStr, distStr, elevStr;

        for (int c = 0; c < row.size() && c < mapping.size(); ++c) {
            QString val = row[c].trimmed();
            switch (mapping[c]) {
                case ImportColumnRole::Ignore: break;
                case ImportColumnRole::PointId: status.station.pointId = val.toStdString(); break;
                case ImportColumnRole::StationName: status.station.stationName = val.toStdString(); break;
                case ImportColumnRole::AngleFull: fullAngleStr = val; break;
                case ImportColumnRole::AngleDeg: degStr = val; break;
                case ImportColumnRole::AngleMin: minStr = val; break;
                case ImportColumnRole::AngleSec: secStr = val; break;
                case ImportColumnRole::DeflectionDir: dirStr = val; break;
                case ImportColumnRole::Distance: distStr = val; break;
                case ImportColumnRole::Elevation: elevStr = val; break;
                case ImportColumnRole::Remarks: status.station.remarks = val.toStdString(); break;
            }
        }

        QStringList errs;
        if (status.station.stationName.empty()) {
            errs << "Missing station name";
        }

        // Parse angle
        if (!fullAngleStr.isEmpty()) {
            status.station.rawAngleText = fullAngleStr.toStdString();
            ParsedAngle pa = parseAngleString(fullAngleStr.toStdString());
            if (!pa.valid) {
                errs << QString::fromStdString(pa.errorMessage);
            } else {
                status.station.hasAngle = true;
                status.station.angleDeg = pa.deg;
                status.station.angleMin = pa.min;
                status.station.angleSec = pa.sec;
                status.station.angleDecimalDeg = pa.decimalDeg;
                status.station.deflectionDir = pa.hasDeflectionDir ? pa.deflectionDir : (pa.decimalDeg < 0 ? -1 : 1);
            }
        } else if (!degStr.isEmpty() || !minStr.isEmpty() || !secStr.isEmpty()) {
            bool okD = false, okM = true, okS = true;
            int d = degStr.toInt(&okD);
            int m = minStr.isEmpty() ? 0 : minStr.toInt(&okM);
            double s = secStr.isEmpty() ? 0.0 : secStr.toDouble(&okS);
            if (!okD || !okM || !okS || d < 0 || d >= 360 || m < 0 || m >= 60 || s < 0.0 || s >= 60.0) {
                errs << "Invalid D/M/S values";
            } else {
                status.station.hasAngle = true;
                status.station.angleDeg = d;
                status.station.angleMin = m;
                status.station.angleSec = s;
                int defl = 1;
                if (!dirStr.isEmpty()) {
                    QString du = dirStr.trimmed().toUpper();
                    if (du.startsWith('L') || du.startsWith('-')) defl = -1;
                }
                status.station.deflectionDir = defl;
                status.station.angleDecimalDeg = dmsToDecimal(d, m, s, (angleType == AngleType::Deflection) ? defl : 1);
            }
        } else {
            status.station.hasAngle = false;
            if (angleType != AngleType::Bearing && angleType != AngleType::Azimuth) {
                // Allow missing angle only if explicitly unchecked; warn here
                errs << "Missing angle";
            } else {
                errs << "Missing bearing/azimuth";
            }
        }
        (void)inputMode;

        // Parse distance
        if (distStr.isEmpty()) {
            errs << "Missing distance";
        } else {
            bool okDist = false;
            double dist = distStr.toDouble(&okDist);
            if (!okDist || !std::isfinite(dist) || dist <= 0.0) {
                errs << "Distance must be > 0";
            } else {
                status.station.hasDistance = true;
                status.station.distance = dist;
            }
        }

        // Parse optional elevation
        if (!elevStr.isEmpty()) {
            bool okElev = false;
            double z = elevStr.toDouble(&okElev);
            if (!okElev || !std::isfinite(z)) {
                errs << "Invalid elevation";
            } else {
                status.station.hasElevation = true;
                status.station.elevation = z;
            }
        }

        status.valid = errs.isEmpty();
        status.errorReason = errs.join("; ");
        out.append(status);
    }
    return out;
}

QString SpreadsheetIo::roleDisplayName(ImportColumnRole role) {
    switch (role) {
        case ImportColumnRole::Ignore: return "(Ignore)";
        case ImportColumnRole::PointId: return "Point ID";
        case ImportColumnRole::StationName: return "Station Name";
        case ImportColumnRole::AngleFull: return "Angle / Bearing (DMS or DD)";
        case ImportColumnRole::AngleDeg: return "Angle Deg (°)";
        case ImportColumnRole::AngleMin: return "Angle Min (')";
        case ImportColumnRole::AngleSec: return "Angle Sec (\")";
        case ImportColumnRole::DeflectionDir: return "Deflection Dir (R/L)";
        case ImportColumnRole::Distance: return "Distance";
        case ImportColumnRole::Elevation: return "Elevation (Opt.)";
        case ImportColumnRole::Remarks: return "Remarks (Opt.)";
    }
    return "(Ignore)";
}

namespace {
QVector<QPair<QString, QByteArray>> buildSimpleXlsxEntries(
    const QString& sheetName,
    const QVector<QStringList>& rows,
    const QVector<double>& colWidths,
    int headerRowsCount,
    const QStringList& merges = {}
) {
    QString sheetXml;
    sheetXml += "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";
    sheetXml += "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">\n";

    if (!colWidths.isEmpty()) {
        sheetXml += "<cols>";
        for (int i = 0; i < colWidths.size(); ++i) {
            sheetXml += QString("<col min=\"%1\" max=\"%1\" width=\"%2\" customWidth=\"1\"/>")
                .arg(i + 1).arg(colWidths[i], 0, 'f', 2);
        }
        sheetXml += "</cols>\n";
    }

    sheetXml += "<sheetData>\n";
    for (int r = 0; r < rows.size(); ++r) {
        int excelRow = r + 1;
        sheetXml += QString("<row r=\"%1\">").arg(excelRow);
        const QStringList& cols = rows[r];
        for (int c = 0; c < cols.size(); ++c) {
            QString ref = colLetter(c) + QString::number(excelRow);
            QString val = cols[c];
            int style = (r < headerRowsCount) ? 1 : 2;
            bool okNum = false;
            double num = val.toDouble(&okNum);
            if (okNum && !val.isEmpty() && !val.contains('\xC2') && !val.contains('\'') &&
                !val.contains('"') && !val.startsWith("0") && val.trimmed() == val) {
                sheetXml += QString("<c r=\"%1\" s=\"%2\"><v>%3</v></c>")
                    .arg(ref).arg(style).arg(num, 0, 'g', 15);
            } else {
                sheetXml += QString("<c r=\"%1\" s=\"%2\" t=\"inlineStr\"><is><t xml:space=\"preserve\">%3</t></is></c>")
                    .arg(ref).arg(style).arg(xmlEsc(val));
            }
        }
        sheetXml += "</row>\n";
    }
    sheetXml += "</sheetData>\n";

    if (!merges.isEmpty()) {
        sheetXml += QString("<mergeCells count=\"%1\">").arg(merges.size());
        for (const QString& m : merges) sheetXml += QString("<mergeCell ref=\"%1\"/>").arg(m);
        sheetXml += "</mergeCells>\n";
    }
    sheetXml += "<pageSetup paperSize=\"9\" orientation=\"landscape\" fitToWidth=\"1\" fitToHeight=\"0\"/>\n";
    sheetXml += "</worksheet>";

    const QString stylesXml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
        "<fonts count=\"2\">"
        "<font><sz val=\"10\"/><name val=\"Calibri\"/></font>"
        "<font><b/><sz val=\"10\"/><name val=\"Calibri\"/></font>"
        "</fonts>"
        "<fills count=\"3\">"
        "<fill><patternFill patternType=\"none\"/></fill>"
        "<fill><patternFill patternType=\"gray125\"/></fill>"
        "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FFE8EEF7\"/><bgColor indexed=\"64\"/></patternFill></fill>"
        "</fills>"
        "<borders count=\"2\">"
        "<border><left/><right/><top/><bottom/><diagonal/></border>"
        "<border><left style=\"thin\"/><right style=\"thin\"/><top style=\"thin\"/><bottom style=\"thin\"/></border>"
        "</borders>"
        "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
        "<cellXfs count=\"3\">"
        "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/>"
        "<xf numFmtId=\"0\" fontId=\"1\" fillId=\"2\" borderId=\"1\" xfId=\"0\" applyFont=\"1\" applyFill=\"1\" applyBorder=\"1\" applyAlignment=\"1\"><alignment horizontal=\"center\" vertical=\"center\" wrapText=\"1\"/></xf>"
        "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"1\" xfId=\"0\" applyBorder=\"1\" applyAlignment=\"1\"><alignment vertical=\"center\" wrapText=\"1\"/></xf>"
        "</cellXfs>"
        "</styleSheet>";

    const QString workbookXml = QString(
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
        "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
        "<sheets><sheet name=\"%1\" sheetId=\"1\" r:id=\"rId1\"/></sheets></workbook>").arg(xmlEsc(sheetName));

    const char* wbRels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet1.xml\"/>"
        "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
        "</Relationships>";

    const char* rootRels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/>"
        "</Relationships>";

    const char* contentTypes =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
        "<Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>"
        "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>"
        "</Types>";

    return {
        {"[Content_Types].xml", QByteArray(contentTypes)},
        {"_rels/.rels", QByteArray(rootRels)},
        {"xl/workbook.xml", workbookXml.toUtf8()},
        {"xl/_rels/workbook.xml.rels", QByteArray(wbRels)},
        {"xl/styles.xml", stylesXml.toUtf8()},
        {"xl/worksheets/sheet1.xml", sheetXml.toUtf8()}
    };
}
} // namespace

bool SpreadsheetIo::exportTemplateXlsx(const QString& filePath, QString& outError) {
    QVector<QStringList> rows = {
        {"Point ID", "Station", "Angle (DMS or DD)", "Deg", "Min", "Sec", "Distance (m/ft)", "Elevation (Opt)", "Remarks"},
        {"P1", "A", "97\xC2\xB0 39' 25\"", "97", "39", "25", "100.000", "256.450", "BM-1"},
        {"P2", "B", "112\xC2\xB0 06' 40\"", "112", "6", "40", "100.000", "", ""},
        {"P3", "C", "125\xC2\xB0 58' 56\"", "125", "58", "56", "100.000", "", ""},
        {"P4", "D", "105\xC2\xB0 40' 06\"", "105", "40", "6", "100.000", "", ""},
        {"P5", "E", "98\xC2\xB0 34' 14\"", "98", "34", "14", "100.000", "", ""}
    };
    auto entries = buildSimpleXlsxEntries("Traverse_Template", rows, {11, 12, 20, 8, 8, 10, 16, 16, 22}, 1);
    return writeZipXlsx(filePath, entries, outError);
}

bool SpreadsheetIo::exportResultsXlsx(
    const QString& filePath,
    const SavedProject& project,
    const TraverseResult& result,
    QString& outError
) {
    if (!result.isValid) {
        outError = "Cannot export results: compute a valid traverse first.";
        return false;
    }
    const int p = result.decimalPlaces;
    const QString u = UnitConverter::unitSymbol(result.distanceUnit);
    QVector<QStringList> rows;
    rows << QStringList{"Project", QString::fromStdString(project.config.projectName),
                        "Location", QString::fromStdString(project.config.location),
                        "Date", QString::fromStdString(project.config.computationDate)};
    rows << QStringList{"Surveyor", QString::fromStdString(project.config.surveyor),
                        "Instrument", QString::fromStdString(project.config.instrument),
                        "Engine", result.engineVersion == EngineVersion::Legacy ? "Legacy" : "Advanced"};
    rows << QStringList{};
    rows << QStringList{
        "S.N", "Point ID", "Station", "Observed Angle", "Ang Corr", "Corrected Angle",
        "Line", "Bearing (WCB)", "Quad Bearing", QString("Distance (%1)").arg(u),
        QString("Lat dN (%1)").arg(u), QString("Dep dE (%1)").arg(u),
        QString("Corr dN (%1)").arg(u), QString("Corr dE (%1)").arg(u),
        QString("Adj dN (%1)").arg(u), QString("Adj dE (%1)").arg(u),
        QString("Easting (%1)").arg(u), QString("Northing (%1)").arg(u),
        QString("Elevation (%1)").arg(u), "Remarks"
    };
    for (const auto& s : result.stations) {
        rows << QStringList{
            QString::number(s.index + 1),
            QString::fromStdString(s.pointId),
            QString::fromStdString(s.stationName),
            QString::fromStdString(s.obsAngleDms),
            QString::fromStdString(s.angleCorrectionText),
            QString::fromStdString(s.corrAngleDms),
            QString::fromStdString(s.lineName),
            QString::fromStdString(s.bearingDms),
            QString::fromStdString(s.quadrantBearing),
            QString::number(s.distance, 'f', p),
            QString::number(s.deltaNRaw, 'f', p),
            QString::number(s.deltaERaw, 'f', p),
            QString::number(s.corrNRaw, 'f', p),
            QString::number(s.corrERaw, 'f', p),
            QString::number(s.dispAdjDeltaN, 'f', p),
            QString::number(s.dispAdjDeltaE, 'f', p),
            QString::number(s.dispEasting, 'f', p),
            QString::number(s.dispNorthing, 'f', p),
            s.hasElevation ? QString::number(s.elevation, 'f', p) : "",
            QString::fromStdString(s.remarks)
        };
    }
    rows << QStringList{};
    rows << QStringList{"Total Distance", QString::number(result.totalDistance, 'f', p) + " " + u,
                        "Linear Misclosure", QString::number(result.linearMisclosure, 'f', 4) + " " + u,
                        "Relative Precision", result.isExactClosure ? "Exact" : QString("1:%1").arg(qRound(result.relativePrecisionDenom)),
                        "Area", QString::number(result.areaSqM, 'f', 3) + " m2"};

    QVector<double> widths(20, 14.0);
    widths[0] = 6.0; widths[2] = 12.0; widths[3] = 16.0; widths[5] = 16.0; widths[7] = 16.0; widths[19] = 18.0;
    auto entries = buildSimpleXlsxEntries("Results", rows, widths, 4);
    return writeZipXlsx(filePath, entries, outError);
}

bool SpreadsheetIo::exportFormXlsx(
    const QString& filePath,
    const SavedProject& project,
    const TraverseResult& result,
    const QVector<QStringList>& formTableRows,
    QString& outError
) {
    QVector<QStringList> rows;
    rows << QStringList{project.formState.headerOrg};
    rows << QStringList{project.formState.headerSub};
    rows << QStringList{project.formState.formTitle};
    rows << QStringList{
        "Project: " + QString::fromStdString(project.config.projectName),
        "Location: " + QString::fromStdString(project.config.location),
        "Date: " + QString::fromStdString(project.config.computationDate),
        "Surveyor: " + QString::fromStdString(project.config.surveyor),
        "Instrument: " + QString::fromStdString(project.config.instrument)
    };
    rows << QStringList{};
    for (const QStringList& r : formTableRows) rows.append(r);
    rows << QStringList{};
    rows << QStringList{
        project.formState.footerLeft, "", "", "", "",
        project.formState.footerRight, "", "",
        result.isValid ? QString("Area: %1 m2 (%2 ha)").arg(result.areaSqM, 0, 'f', 3).arg(result.areaHectares, 0, 'f', 5) : ""
    };

    QVector<double> widths(17, 14.0);
    widths[0] = 6.0; widths[1] = 11.0;
    auto entries = buildSimpleXlsxEntries("Form", rows, widths, 6);
    return writeZipXlsx(filePath, entries, outError);
}

bool SpreadsheetIo::exportCsv(
    const QString& filePath,
    const TraverseResult& result,
    QString& outError
) {
    if (!result.isValid) {
        outError = "Cannot export CSV: compute a valid traverse first.";
        return false;
    }
    auto csvEsc = [](const QString& v) {
        if (v.contains(',') || v.contains('"') || v.contains('\n')) {
            QString r = v;
            r.replace('"', "\"\"");
            return "\"" + r + "\"";
        }
        return v;
    };

    const int p = result.decimalPlaces;
    const QString u = UnitConverter::unitSymbol(result.distanceUnit);
    QString out;
    out += QString("S.N,Point ID,Station,Observed Angle,Angle Corr,Corrected Angle,Line,Bearing (DMS),"
                   "Distance (%1),Lat dN (%1),Dep dE (%1),Corr dN (%1),Corr dE (%1),"
                   "Adj dN (%1),Adj dE (%1),Easting (%1),Northing (%1),Elevation (%1),Remarks\n").arg(u);

    for (const auto& s : result.stations) {
        QStringList cols{
            QString::number(s.index + 1),
            QString::fromStdString(s.pointId),
            QString::fromStdString(s.stationName),
            QString::fromStdString(s.obsAngleDms),
            QString::fromStdString(s.angleCorrectionText),
            QString::fromStdString(s.corrAngleDms),
            QString::fromStdString(s.lineName),
            QString::fromStdString(s.bearingDms),
            QString::number(s.distance, 'f', p),
            QString::number(s.deltaNRaw, 'f', p),
            QString::number(s.deltaERaw, 'f', p),
            QString::number(s.corrNRaw, 'f', p),
            QString::number(s.corrERaw, 'f', p),
            QString::number(s.dispAdjDeltaN, 'f', p),
            QString::number(s.dispAdjDeltaE, 'f', p),
            QString::number(s.dispEasting, 'f', p),
            QString::number(s.dispNorthing, 'f', p),
            s.hasElevation ? QString::number(s.elevation, 'f', p) : "",
            QString::fromStdString(s.remarks)
        };
        for (QString& c : cols) c = csvEsc(c);
        out += cols.join(',') + "\n";
    }

    static const unsigned char bom[3] = {0xEF, 0xBB, 0xBF};
    QByteArray payload(reinterpret_cast<const char*>(bom), 3);
    payload.append(out.toUtf8());

    if (filePath.startsWith("content://")) {
        QFile f(filePath);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(payload) != payload.size()) {
            outError = "Failed writing CSV to URI: " + filePath;
            return false;
        }
        f.close();
        return true;
    }

    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        outError = "Failed to open CSV file for writing: " + filePath;
        return false;
    }
    file.write(payload);
    if (!file.commit()) {
        outError = "Failed committing CSV file: " + filePath;
        return false;
    }
    return true;
}

} // namespace traverse
