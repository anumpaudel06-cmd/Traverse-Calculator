#include "SpreadsheetService.h"
#include "../core/AngleUtils.h"
#include "../core/UnitConverter.h"
#include "../../third_party/miniz/miniz.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <map>
#include <sstream>

namespace traverse {

namespace {

std::string trimAscii(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string lowerAscii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string xmlEscape(const std::string& s) {
    std::string r;
    r.reserve(s.size());
    for (char c : s) {
        switch (c) {
            case '&': r += "&amp;"; break;
            case '<': r += "&lt;"; break;
            case '>': r += "&gt;"; break;
            case '"': r += "&quot;"; break;
            case '\'': r += "&apos;"; break;
            default: r.push_back(c); break;
        }
    }
    return r;
}

std::string xmlUnescape(const std::string& s) {
    std::string r;
    r.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '&') {
            if (s.compare(i, 5, "&amp;") == 0) { r += '&'; i += 4; }
            else if (s.compare(i, 4, "&lt;") == 0) { r += '<'; i += 3; }
            else if (s.compare(i, 4, "&gt;") == 0) { r += '>'; i += 3; }
            else if (s.compare(i, 6, "&quot;") == 0) { r += '"'; i += 5; }
            else if (s.compare(i, 6, "&apos;") == 0) { r += '\''; i += 5; }
            else r.push_back(s[i]);
        } else {
            r.push_back(s[i]);
        }
    }
    return r;
}

std::string colLetter(int idx) {
    std::string out;
    int n = idx;
    while (n >= 0) {
        out.insert(out.begin(), static_cast<char>('A' + (n % 26)));
        n = (n / 26) - 1;
    }
    return out;
}

int colRefToIndex(const std::string& ref) {
    int col = 0;
    for (char ch : ref) {
        if (std::isalpha(static_cast<unsigned char>(ch))) {
            col = col * 26 + (std::toupper(static_cast<unsigned char>(ch)) - 'A' + 1);
        } else {
            break;
        }
    }
    return std::max(0, col - 1);
}

std::string getAttr(const std::string& tagBody, const std::string& attr) {
    std::vector<std::string> patterns = { attr + "=\"", attr + "='", ":" + attr + "=\"" };
    for (const auto& pat : patterns) {
        size_t pos = tagBody.find(pat);
        if (pos != std::string::npos) {
            char q = pat.back();
            size_t start = pos + pat.size();
            size_t end = tagBody.find(q, start);
            if (end != std::string::npos) {
                return xmlUnescape(tagBody.substr(start, end - start));
            }
        }
    }
    return "";
}

std::string readZipMem(mz_zip_archive& zip, const std::string& name) {
    int idx = mz_zip_reader_locate_file(&zip, name.c_str(), nullptr, 0);
    if (idx < 0) return "";
    size_t sz = 0;
    void* ptr = mz_zip_reader_extract_to_heap(&zip, static_cast<mz_uint>(idx), &sz, 0);
    if (!ptr) return "";
    std::string out(static_cast<const char*>(ptr), sz);
    mz_free(ptr);
    return out;
}

bool writeZipMem(const std::vector<std::pair<std::string, std::string>>& entries,
                 std::string& outBytes, std::string& outErr) {
    mz_zip_archive zip{};
    if (!mz_zip_writer_init_heap(&zip, 0, 0)) {
        outErr = "Failed initializing XLSX writer.";
        return false;
    }
    for (const auto& e : entries) {
        if (!mz_zip_writer_add_mem(&zip, e.first.c_str(), e.second.data(), e.second.size(), MZ_DEFAULT_COMPRESSION)) {
            mz_zip_writer_end(&zip);
            outErr = "Failed adding XLSX entry: " + e.first;
            return false;
        }
    }
    void* buf = nullptr;
    size_t sz = 0;
    if (!mz_zip_writer_finalize_heap_archive(&zip, &buf, &sz)) {
        mz_zip_writer_end(&zip);
        outErr = "Failed finalizing XLSX archive.";
        return false;
    }
    outBytes.assign(static_cast<const char*>(buf), sz);
    mz_free(buf);
    mz_zip_writer_end(&zip);
    return true;
}

// Little-endian readers for BIFF8 XLS
uint16_t readU16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}
uint32_t readU32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

std::string utf16LeToUtf8(const uint8_t* data, int codeUnits) {
    std::string out;
    for (int i = 0; i < codeUnits; ++i) {
        uint16_t cp = readU16(data + i * 2);
        if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    return out;
}

double decodeRk(uint32_t rk) {
    bool div100 = (rk & 0x01u) != 0;
    bool isInt = (rk & 0x02u) != 0;
    double val = 0.0;
    if (isInt) {
        val = static_cast<double>(static_cast<int32_t>(rk) >> 2);
    } else {
        uint64_t bits = static_cast<uint64_t>(rk & 0xFFFFFFFCu) << 32;
        std::memcpy(&val, &bits, sizeof(double));
    }
    if (div100) val /= 100.0;
    return val;
}

std::string extractOle2Workbook(const std::string& bytes) {
    if (bytes.size() < 512) return "";
    static const uint8_t sig[8] = {0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1};
    if (std::memcmp(bytes.data(), sig, 8) != 0) return "";

    const uint8_t* b = reinterpret_cast<const uint8_t*>(bytes.data());
    uint16_t secShift = readU16(b + 30);
    if (secShift < 7 || secShift > 16) return "";
    size_t secSize = size_t(1) << secShift;
    uint32_t dirFirstSec = readU32(b + 48);

    std::vector<uint32_t> fatSecs;
    for (int i = 0; i < 109; ++i) {
        uint32_t s = readU32(b + 76 + i * 4);
        if (s < 0xFFFFFFFCu) fatSecs.push_back(s);
    }

    auto readSec = [&](uint32_t secIdx) -> std::string {
        size_t off = 512 + static_cast<size_t>(secIdx) * secSize;
        if (off + secSize > bytes.size()) return "";
        return bytes.substr(off, secSize);
    };

    std::vector<uint32_t> fat;
    for (uint32_t fs : fatSecs) {
        std::string sb = readSec(fs);
        if (sb.empty()) break;
        const uint8_t* p = reinterpret_cast<const uint8_t*>(sb.data());
        for (size_t off = 0; off + 4 <= sb.size(); off += 4) {
            fat.push_back(readU32(p + off));
        }
    }

    auto readChain = [&](uint32_t start, uint32_t maxBytes) -> std::string {
        std::string out;
        uint32_t cur = start;
        int guard = 0;
        while (cur < 0xFFFFFFFCu && cur < fat.size() && guard < 100000) {
            out += readSec(cur);
            if (maxBytes > 0 && out.size() >= maxBytes) {
                out.resize(maxBytes);
                break;
            }
            cur = fat[cur];
            ++guard;
        }
        return out;
    };

    std::string dirBytes = readChain(dirFirstSec, 0);
    const uint8_t* dp = reinterpret_cast<const uint8_t*>(dirBytes.data());
    for (size_t off = 0; off + 128 <= dirBytes.size(); off += 128) {
        uint16_t nameLen = readU16(dp + off + 64);
        if (nameLen < 2 || nameLen > 64) continue;
        std::string name = lowerAscii(utf16LeToUtf8(dp + off, (nameLen / 2) - 1));
        if (name == "workbook" || name == "book") {
            uint32_t startSec = readU32(dp + off + 116);
            uint32_t streamSize = readU32(dp + off + 120);
            return readChain(startSec, streamSize);
        }
    }
    return "";
}

std::string readBiffString(const uint8_t* data, size_t size, size_t& pos, bool twoByteLen) {
    if (pos + (twoByteLen ? 2 : 1) + 1 > size) return "";
    int charCount = twoByteLen ? readU16(data + pos) : data[pos];
    pos += (twoByteLen ? 2 : 1);
    uint8_t flags = data[pos++];
    bool isUtf16 = (flags & 0x01) != 0;
    bool hasExt = (flags & 0x04) != 0;
    bool hasRich = (flags & 0x08) != 0;
    int richRuns = 0, extSize = 0;
    if (hasRich && pos + 2 <= size) { richRuns = readU16(data + pos); pos += 2; }
    if (hasExt && pos + 4 <= size) { extSize = static_cast<int>(readU32(data + pos)); pos += 4; }
    size_t byteLen = static_cast<size_t>(isUtf16 ? charCount * 2 : charCount);
    if (pos + byteLen > size) byteLen = (pos < size) ? (size - pos) : 0;

    std::string out;
    if (isUtf16) {
        out = utf16LeToUtf8(data + pos, static_cast<int>(byteLen / 2));
    } else {
        out.assign(reinterpret_cast<const char*>(data + pos), byteLen);
    }
    pos += byteLen + static_cast<size_t>(richRuns * 4 + extSize);
    return out;
}

WorkbookData parseBiff8(const std::string& wb) {
    WorkbookData res;
    if (wb.size() < 8) { res.errorMessage = "Empty BIFF8 stream."; return res; }
    const uint8_t* d = reinterpret_cast<const uint8_t*>(wb.data());
    const size_t sz = wb.size();

    struct BS { std::string name; uint32_t off; };
    std::vector<BS> sheets;
    std::vector<std::string> sst;

    size_t pos = 0;
    while (pos + 4 <= sz) {
        uint16_t id = readU16(d + pos);
        uint16_t len = readU16(d + pos + 2);
        pos += 4;
        if (pos + len > sz) break;
        if (id == 0x0085 && len >= 8) {
            uint32_t shOff = readU32(d + pos);
            size_t p = pos + 6;
            sheets.push_back({readBiffString(d, pos + len, p, false), shOff});
        } else if (id == 0x00FC && len >= 8) {
            std::string sstBuf(reinterpret_cast<const char*>(d + pos), len);
            size_t np = pos + len;
            while (np + 4 <= sz) {
                uint16_t nid = readU16(d + np);
                uint16_t nlen = readU16(d + np + 2);
                if (nid != 0x003C || np + 4 + nlen > sz) break;
                sstBuf.append(reinterpret_cast<const char*>(d + np + 4), nlen);
                np += 4 + nlen;
            }
            const uint8_t* sb = reinterpret_cast<const uint8_t*>(sstBuf.data());
            uint32_t uniqueCount = readU32(sb + 4);
            size_t sp = 8;
            for (uint32_t i = 0; i < uniqueCount && sp < sstBuf.size(); ++i) {
                sst.push_back(readBiffString(sb, sstBuf.size(), sp, true));
            }
            pos = np;
            continue;
        } else if (id == 0x000A) {
            pos += len;
            break;
        }
        pos += len;
    }

    for (const auto& bs : sheets) {
        if (bs.off >= sz) continue;
        SheetData sh;
        sh.name = bs.name.empty() ? ("Sheet" + std::to_string(res.sheets.size() + 1)) : bs.name;
        std::map<int, std::map<int, std::string>> grid;
        int maxR = -1, maxC = -1;
        auto setCell = [&](int r, int c, const std::string& v) {
            if (r < 0 || c < 0) return;
            grid[r][c] = v;
            maxR = std::max(maxR, r);
            maxC = std::max(maxC, c);
        };

        size_t p = bs.off;
        while (p + 4 <= sz) {
            uint16_t id = readU16(d + p);
            uint16_t len = readU16(d + p + 2);
            p += 4;
            if (p + len > sz) break;
            const uint8_t* rec = d + p;
            if (id == 0x000A) break;
            else if (id == 0x00FD && len >= 10) {
                int r = readU16(rec), c = readU16(rec + 2);
                uint32_t idx = readU32(rec + 6);
                if (idx < sst.size()) setCell(r, c, sst[idx]);
            } else if (id == 0x0204 && len >= 8) {
                int r = readU16(rec), c = readU16(rec + 2);
                size_t tp = p + 6;
                setCell(r, c, readBiffString(d, p + len, tp, true));
            } else if (id == 0x0203 && len >= 14) {
                int r = readU16(rec), c = readU16(rec + 2);
                double num = 0.0; std::memcpy(&num, rec + 6, sizeof(double));
                std::ostringstream oss; oss << std::setprecision(15) << num;
                setCell(r, c, oss.str());
            } else if (id == 0x027E && len >= 10) {
                int r = readU16(rec), c = readU16(rec + 2);
                std::ostringstream oss; oss << std::setprecision(15) << decodeRk(readU32(rec + 6));
                setCell(r, c, oss.str());
            } else if (id == 0x00BD && len >= 6) {
                int r = readU16(rec), cFirst = readU16(rec + 2), cLast = readU16(rec + len - 2);
                for (int c = cFirst, off = 4; c <= cLast && off + 6 <= len - 2; ++c, off += 6) {
                    std::ostringstream oss; oss << std::setprecision(15) << decodeRk(readU32(rec + off + 2));
                    setCell(r, c, oss.str());
                }
            }
            p += len;
        }
        for (int r = 0; r <= maxR; ++r) {
            std::vector<std::string> row;
            for (int c = 0; c <= maxC; ++c) row.push_back(grid[r][c]);
            sh.rows.push_back(std::move(row));
        }
        res.sheets.push_back(std::move(sh));
    }
    res.ok = !res.sheets.empty();
    if (!res.ok) res.errorMessage = "No worksheets found in XLS.";
    return res;
}

std::string fmtNumStr(double v, int dec) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(dec) << v;
    return oss.str();
}

} // namespace

WorkbookData SpreadsheetService::readFromBytes(const std::string& filename, const std::string& bytes) {
    std::string lower = lowerAscii(filename);
    if (lower.size() >= 5 && lower.substr(lower.size() - 5) == ".xlsx") return readXlsxBytes(bytes);
    if (lower.size() >= 4 && lower.substr(lower.size() - 4) == ".xls") return readXlsBytes(filename, bytes);
    return readCsvBytes(filename, bytes);
}

WorkbookData SpreadsheetService::readCsvBytes(const std::string& sheetName, const std::string& rawBytes) {
    WorkbookData wb;
    std::string text = rawBytes;
    if (text.size() >= 3 && static_cast<uint8_t>(text[0]) == 0xEF &&
        static_cast<uint8_t>(text[1]) == 0xBB && static_cast<uint8_t>(text[2]) == 0xBF) {
        text.erase(0, 3);
    }

    std::vector<std::string> lines;
    std::istringstream iss(text);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    if (lines.empty()) {
        wb.errorMessage = "CSV file is empty.";
        return wb;
    }

    int commas = 0, semis = 0, tabs = 0;
    for (size_t i = 0; i < std::min<size_t>(10, lines.size()); ++i) {
        commas += static_cast<int>(std::count(lines[i].begin(), lines[i].end(), ','));
        semis += static_cast<int>(std::count(lines[i].begin(), lines[i].end(), ';'));
        tabs += static_cast<int>(std::count(lines[i].begin(), lines[i].end(), '\t'));
    }
    char delim = (tabs >= commas && tabs >= semis && tabs > 0) ? '\t' : (semis > commas ? ';' : ',');

    SheetData sh;
    sh.name = sheetName.empty() ? "Sheet1" : sheetName;
    for (const auto& l : lines) {
        std::vector<std::string> cells;
        std::string cur;
        bool inQ = false;
        for (size_t i = 0; i < l.size(); ++i) {
            char c = l[i];
            if (inQ) {
                if (c == '"') {
                    if (i + 1 < l.size() && l[i + 1] == '"') { cur.push_back('"'); ++i; }
                    else inQ = false;
                } else cur.push_back(c);
            } else {
                if (c == '"') inQ = true;
                else if (c == delim) { cells.push_back(trimAscii(cur)); cur.clear(); }
                else cur.push_back(c);
            }
        }
        cells.push_back(trimAscii(cur));
        sh.rows.push_back(std::move(cells));
    }
    wb.sheets.push_back(std::move(sh));
    wb.ok = true;
    return wb;
}

WorkbookData SpreadsheetService::readXlsxBytes(const std::string& bytes) {
    WorkbookData wb;
    mz_zip_archive zip{};
    if (!mz_zip_reader_init_mem(&zip, bytes.data(), bytes.size(), 0)) {
        wb.errorMessage = "Invalid or corrupted XLSX archive.";
        return wb;
    }

    // 1. SharedStrings
    std::vector<std::string> sharedStrings;
    {
        std::string ss = readZipMem(zip, "xl/sharedStrings.xml");
        size_t pos = 0;
        while ((pos = ss.find("<si", pos)) != std::string::npos) {
            size_t endSi = ss.find("</si>", pos);
            if (endSi == std::string::npos) break;
            std::string siBlock = ss.substr(pos, endSi - pos);
            std::string full;
            size_t tp = 0;
            while ((tp = siBlock.find("<t", tp)) != std::string::npos) {
                size_t gt = siBlock.find('>', tp);
                if (gt == std::string::npos) break;
                size_t closeT = siBlock.find("</t>", gt);
                if (closeT == std::string::npos) break;
                full += xmlUnescape(siBlock.substr(gt + 1, closeT - gt - 1));
                tp = closeT + 4;
            }
            sharedStrings.push_back(full);
            pos = endSi + 5;
        }
    }

    // 2. Relationships
    std::map<std::string, std::string> rels;
    {
        std::string rXml = readZipMem(zip, "xl/_rels/workbook.xml.rels");
        size_t pos = 0;
        while ((pos = rXml.find("<Relationship", pos)) != std::string::npos) {
            size_t gt = rXml.find('>', pos);
            if (gt == std::string::npos) break;
            std::string tag = rXml.substr(pos, gt - pos);
            std::string id = getAttr(tag, "Id");
            std::string target = getAttr(tag, "Target");
            if (!target.empty()) {
                if (target.front() == '/') target = target.substr(1);
                else if (target.compare(0, 3, "xl/") != 0) target = "xl/" + target;
                rels[id] = target;
            }
            pos = gt + 1;
        }
    }

    // 3. Sheet definitions
    std::vector<std::pair<std::string, std::string>> defs;
    {
        std::string wbXml = readZipMem(zip, "xl/workbook.xml");
        size_t pos = 0;
        while ((pos = wbXml.find("<sheet ", pos)) != std::string::npos) {
            size_t gt = wbXml.find('>', pos);
            if (gt == std::string::npos) break;
            std::string tag = wbXml.substr(pos, gt - pos);
            std::string name = getAttr(tag, "name");
            std::string rid = getAttr(tag, "r:id");
            if (rid.empty()) rid = getAttr(tag, "id");
            std::string target = rels.count(rid) ? rels[rid] : ("xl/worksheets/sheet" + std::to_string(defs.size() + 1) + ".xml");
            defs.push_back({name, target});
            pos = gt + 1;
        }
    }
    if (defs.empty()) defs.push_back({"Sheet1", "xl/worksheets/sheet1.xml"});

    // 4. Parse sheets
    for (const auto& def : defs) {
        std::string xml = readZipMem(zip, def.second);
        if (xml.empty()) continue;

        SheetData sh;
        sh.name = def.first;
        std::map<int, std::map<int, std::string>> grid;
        int maxR = -1, maxC = -1;

        size_t rPos = 0;
        int autoRow = -1;
        while ((rPos = xml.find("<row", rPos)) != std::string::npos) {
            size_t rGt = xml.find('>', rPos);
            if (rGt == std::string::npos) break;
            std::string rTag = xml.substr(rPos, rGt - rPos);
            std::string rAttr = getAttr(rTag, "r");
            int curRow = rAttr.empty() ? (autoRow + 1) : (std::atoi(rAttr.c_str()) - 1);
            autoRow = curRow;

            size_t rEnd = xml.find("</row>", rGt);
            if (rEnd == std::string::npos) break;
            std::string rowBlock = xml.substr(rGt + 1, rEnd - rGt - 1);

            size_t cPos = 0;
            int autoCol = -1;
            while ((cPos = rowBlock.find("<c", cPos)) != std::string::npos) {
                if (cPos + 2 < rowBlock.size() && !std::isspace(static_cast<unsigned char>(rowBlock[cPos + 2])) && rowBlock[cPos + 2] != '>') {
                    cPos += 2; continue;
                }
                size_t cGt = rowBlock.find('>', cPos);
                if (cGt == std::string::npos) break;
                std::string cTag = rowBlock.substr(cPos, cGt - cPos);
                std::string cRef = getAttr(cTag, "r");
                std::string cType = getAttr(cTag, "t");
                int curCol = cRef.empty() ? (autoCol + 1) : colRefToIndex(cRef);
                autoCol = curCol;

                if (cTag.back() == '/') { cPos = cGt + 1; continue; }
                size_t cEnd = rowBlock.find("</c>", cGt);
                if (cEnd == std::string::npos) break;
                std::string cBlock = rowBlock.substr(cGt + 1, cEnd - cGt - 1);

                std::string val;
                if (cType == "inlineStr") {
                    size_t tPos = cBlock.find("<t");
                    if (tPos != std::string::npos) {
                        size_t tGt = cBlock.find('>', tPos);
                        size_t tEnd = cBlock.find("</t>", tGt);
                        if (tGt != std::string::npos && tEnd != std::string::npos) {
                            val = xmlUnescape(cBlock.substr(tGt + 1, tEnd - tGt - 1));
                        }
                    }
                } else {
                    size_t vPos = cBlock.find("<v>");
                    size_t vEnd = cBlock.find("</v>");
                    if (vPos != std::string::npos && vEnd != std::string::npos && vEnd > vPos + 3) {
                        val = xmlUnescape(cBlock.substr(vPos + 3, vEnd - vPos - 3));
                        if (cType == "s") {
                            int idx = std::atoi(val.c_str());
                            if (idx >= 0 && idx < static_cast<int>(sharedStrings.size())) val = sharedStrings[idx];
                        } else if (cType == "b") {
                            val = (val == "1") ? "TRUE" : "FALSE";
                        }
                    }
                }
                if (curRow >= 0 && curCol >= 0) {
                    grid[curRow][curCol] = trimAscii(val);
                    maxR = std::max(maxR, curRow);
                    maxC = std::max(maxC, curCol);
                }
                cPos = cEnd + 4;
            }
            rPos = rEnd + 6;
        }

        for (int r = 0; r <= maxR; ++r) {
            std::vector<std::string> row;
            for (int c = 0; c <= maxC; ++c) row.push_back(grid[r][c]);
            sh.rows.push_back(std::move(row));
        }
        wb.sheets.push_back(std::move(sh));
    }

    mz_zip_reader_end(&zip);
    wb.ok = !wb.sheets.empty();
    if (!wb.ok) wb.errorMessage = "No worksheets found in XLSX.";
    return wb;
}

WorkbookData SpreadsheetService::readXlsBytes(const std::string& sheetName, const std::string& bytes) {
    std::string wbStream = extractOle2Workbook(bytes);
    if (!wbStream.empty()) {
        WorkbookData biff = parseBiff8(wbStream);
        if (biff.ok) return biff;
    }
    if (bytes.find('\0') == std::string::npos) {
        return readCsvBytes(sheetName, bytes);
    }
    WorkbookData fail;
    fail.errorMessage = "Could not parse XLS file (supported: BIFF8 binary .xls or delimited text .xls).";
    return fail;
}

int SpreadsheetService::detectHeaderRow(const SheetData& sheet) {
    for (int r = 0; r < std::min<int>(15, static_cast<int>(sheet.rows.size())); ++r) {
        int hits = 0;
        for (const auto& cell : sheet.rows[r]) {
            std::string h = lowerAscii(trimAscii(cell));
            if (h.find("station") != std::string::npos || h.find("stn") != std::string::npos ||
                h.find("angle") != std::string::npos || h.find("dist") != std::string::npos ||
                h.find("deg") != std::string::npos || h.find("bearing") != std::string::npos ||
                h.find("point") != std::string::npos || h.find("elev") != std::string::npos) {
                ++hits;
            }
        }
        if (hits >= 2) return r;
    }
    return 0;
}

std::vector<ImportRole> SpreadsheetService::autoDetectColumns(const SheetData& sheet, int headerRow) {
    size_t maxCols = 0;
    for (const auto& r : sheet.rows) maxCols = std::max(maxCols, r.size());
    std::vector<ImportRole> roles(maxCols, ImportRole::Ignore);
    if (headerRow < 0 || headerRow >= static_cast<int>(sheet.rows.size())) return roles;

    const auto& hdr = sheet.rows[headerRow];
    for (size_t c = 0; c < hdr.size(); ++c) {
        std::string h = lowerAscii(trimAscii(hdr[c]));
        if (h.empty() || h == "s.n" || h == "sn" || h == "no" || h == "#") continue;
        if (h.find("point") != std::string::npos && h.find("id") != std::string::npos) roles[c] = ImportRole::PointId;
        else if (h.find("station") != std::string::npos || h == "stn" || h == "name") roles[c] = ImportRole::StationName;
        else if (h.find("bearing") != std::string::npos || h.find("azim") != std::string::npos) roles[c] = ImportRole::BearingFull;
        else if (h.find("deg") != std::string::npos || h == "d") roles[c] = ImportRole::AngleDeg;
        else if (h.find("min") != std::string::npos || h == "m") roles[c] = ImportRole::AngleMin;
        else if (h.find("sec") != std::string::npos || h == "s") roles[c] = ImportRole::AngleSec;
        else if (h.find("defl") != std::string::npos || h.find("dir") != std::string::npos || h == "r/l") roles[c] = ImportRole::DeflectionDir;
        else if ((h.find("angle") != std::string::npos || h.find("obs") != std::string::npos) &&
                 h.find("corr") == std::string::npos && h.find("adj") == std::string::npos) roles[c] = ImportRole::AngleFull;
        else if (h.find("dist") != std::string::npos || h.find("length") != std::string::npos) roles[c] = ImportRole::Distance;
        else if (h.find("elev") != std::string::npos || h == "z" || h == "rl") roles[c] = ImportRole::Elevation;
        else if (h.find("remark") != std::string::npos || h.find("note") != std::string::npos) roles[c] = ImportRole::Remarks;
    }
    return roles;
}

std::vector<ParsedImportRow> SpreadsheetService::parseRows(
    const SheetData& sheet,
    int startDataRow,
    const std::vector<ImportRole>& mapping,
    AngleType angleType
) {
    std::vector<ParsedImportRow> out;
    for (int r = std::max(0, startDataRow); r < static_cast<int>(sheet.rows.size()); ++r) {
        const auto& row = sheet.rows[r];
        bool blank = true;
        for (const auto& cell : row) {
            if (!trimAscii(cell).empty()) { blank = false; break; }
        }
        if (blank) continue;

        ParsedImportRow pr;
        pr.sourceRowIndex = r + 1;
        std::string fullAng, degS, minS, secS, dirS, brgS, distS, elevS;

        for (size_t c = 0; c < row.size() && c < mapping.size(); ++c) {
            std::string val = trimAscii(row[c]);
            switch (mapping[c]) {
                case ImportRole::Ignore: break;
                case ImportRole::PointId: pr.station.pointId = val; break;
                case ImportRole::StationName: pr.station.stationName = val; break;
                case ImportRole::AngleFull: fullAng = val; break;
                case ImportRole::AngleDeg: degS = val; break;
                case ImportRole::AngleMin: minS = val; break;
                case ImportRole::AngleSec: secS = val; break;
                case ImportRole::DeflectionDir: dirS = val; break;
                case ImportRole::BearingFull: brgS = val; break;
                case ImportRole::Distance: distS = val; break;
                case ImportRole::Elevation: elevS = val; break;
                case ImportRole::Remarks: pr.station.remarks = val; break;
            }
        }

        std::vector<std::string> errs;
        if (pr.station.stationName.empty()) errs.push_back("Missing station name");

        if (!fullAng.empty()) {
            pr.station.rawAngleText = fullAng;
            ParsedAngle pa = parseAngleString(fullAng);
            if (!pa.valid) errs.push_back(pa.errorMessage);
            else {
                pr.station.hasAngle = true;
                pr.station.angleDeg = pa.deg;
                pr.station.angleMin = pa.min;
                pr.station.angleSec = pa.sec;
                pr.station.angleDecimalDeg = pa.decimalDeg;
                pr.station.deflectionDir = pa.hasDeflectionDir ? pa.deflectionDir : (pa.decimalDeg < 0 ? -1 : 1);
            }
        } else if (!degS.empty() || !minS.empty() || !secS.empty()) {
            try {
                int d = std::stoi(degS);
                int m = minS.empty() ? 0 : std::stoi(minS);
                double s = secS.empty() ? 0.0 : std::stod(secS);
                if (d < 0 || d >= 360 || m < 0 || m >= 60 || s < 0.0 || s >= 60.0) {
                    errs.push_back("Invalid D/M/S range");
                } else {
                    pr.station.hasAngle = true;
                    pr.station.angleDeg = d;
                    pr.station.angleMin = m;
                    pr.station.angleSec = s;
                    int defl = 1;
                    if (!dirS.empty()) {
                        std::string du = lowerAscii(dirS);
                        if (du.front() == 'l' || du.front() == '-') defl = -1;
                    }
                    pr.station.deflectionDir = defl;
                    pr.station.angleDecimalDeg = dmsToDecimal(d, m, s, angleType == AngleType::Deflection ? defl : 1);
                }
            } catch (...) { errs.push_back("Invalid numeric D/M/S"); }
        } else {
            pr.station.hasAngle = false;
            errs.push_back("Missing angle");
        }

        if (!brgS.empty()) {
            ParsedAngle pb = parseAngleString(brgS);
            if (!pb.valid) errs.push_back("Invalid bearing: " + pb.errorMessage);
            else {
                pr.station.hasBearing = true;
                pr.station.bearingDeg = pb.deg;
                pr.station.bearingMin = pb.min;
                pr.station.bearingSec = pb.sec;
                pr.station.bearingDecimalDeg = normalizeBearing(pb.decimalDeg);
                pr.station.rawBearingText = brgS;
            }
        }

        if (distS.empty()) {
            errs.push_back("Missing distance");
        } else {
            try {
                double d = std::stod(distS);
                if (!std::isfinite(d) || d <= 0.0) errs.push_back("Distance must be > 0");
                else { pr.station.hasDistance = true; pr.station.distance = d; }
            } catch (...) { errs.push_back("Invalid distance"); }
        }

        if (!elevS.empty()) {
            try {
                double z = std::stod(elevS);
                if (!std::isfinite(z)) errs.push_back("Invalid elevation");
                else { pr.station.hasElevation = true; pr.station.elevation = z; }
            } catch (...) { errs.push_back("Invalid elevation"); }
        }

        pr.valid = errs.empty();
        for (size_t i = 0; i < errs.size(); ++i) {
            if (i > 0) pr.errorReason += "; ";
            pr.errorReason += errs[i];
        }
        out.push_back(std::move(pr));
    }
    return out;
}

namespace {
bool buildSimpleXlsx(const std::string& sheetName,
                     const std::vector<std::vector<std::string>>& rows,
                     const std::vector<double>& widths,
                     int headerRowsCount,
                     std::string& outBytes,
                     std::string& outErr) {
    std::ostringstream sXml;
    sXml << "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
         << "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">\n";
    if (!widths.empty()) {
        sXml << "<cols>";
        for (size_t i = 0; i < widths.size(); ++i) {
            sXml << "<col min=\"" << (i + 1) << "\" max=\"" << (i + 1) << "\" width=\"" << widths[i] << "\" customWidth=\"1\"/>";
        }
        sXml << "</cols>\n";
    }
    sXml << "<sheetData>\n";
    for (size_t r = 0; r < rows.size(); ++r) {
        size_t er = r + 1;
        sXml << "<row r=\"" << er << "\">";
        for (size_t c = 0; c < rows[r].size(); ++c) {
            std::string ref = colLetter(static_cast<int>(c)) + std::to_string(er);
            int style = (static_cast<int>(r) < headerRowsCount) ? 1 : 2;
            sXml << "<c r=\"" << ref << "\" s=\"" << style << "\" t=\"inlineStr\"><is><t xml:space=\"preserve\">"
                 << xmlEscape(rows[r][c]) << "</t></is></c>";
        }
        sXml << "</row>\n";
    }
    sXml << "</sheetData>\n<pageSetup paperSize=\"9\" orientation=\"landscape\" fitToWidth=\"1\" fitToHeight=\"0\"/>\n</worksheet>";

    const std::string stylesXml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
        "<fonts count=\"2\"><font><sz val=\"10\"/><name val=\"Calibri\"/></font>"
        "<font><b/><sz val=\"10\"/><name val=\"Calibri\"/></font></fonts>"
        "<fills count=\"3\"><fill><patternFill patternType=\"none\"/></fill>"
        "<fill><patternFill patternType=\"gray125\"/></fill>"
        "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FFE8EEF7\"/><bgColor indexed=\"64\"/></patternFill></fill></fills>"
        "<borders count=\"2\"><border><left/><right/><top/><bottom/><diagonal/></border>"
        "<border><left style=\"thin\"/><right style=\"thin\"/><top style=\"thin\"/><bottom style=\"thin\"/></border></borders>"
        "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
        "<cellXfs count=\"3\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/>"
        "<xf numFmtId=\"0\" fontId=\"1\" fillId=\"2\" borderId=\"1\" xfId=\"0\" applyFont=\"1\" applyFill=\"1\" applyBorder=\"1\" applyAlignment=\"1\"><alignment horizontal=\"center\" vertical=\"center\" wrapText=\"1\"/></xf>"
        "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"1\" xfId=\"0\" applyBorder=\"1\" applyAlignment=\"1\"><alignment vertical=\"center\" wrapText=\"1\"/></xf>"
        "</cellXfs></styleSheet>";

    std::string wbXml = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
        "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
        "<sheets><sheet name=\"" + xmlEscape(sheetName) + "\" sheetId=\"1\" r:id=\"rId1\"/></sheets></workbook>";

    const std::string wbRels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet1.xml\"/>"
        "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
        "</Relationships>";

    const std::string rootRels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/>"
        "</Relationships>";

    const std::string contentTypes =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
        "<Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>"
        "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>"
        "</Types>";

    return writeZipMem({
        {"[Content_Types].xml", contentTypes},
        {"_rels/.rels", rootRels},
        {"xl/workbook.xml", wbXml},
        {"xl/_rels/workbook.xml.rels", wbRels},
        {"xl/styles.xml", stylesXml},
        {"xl/worksheets/sheet1.xml", sXml.str()}
    }, outBytes, outErr);
}
} // namespace

bool SpreadsheetService::buildTemplateXlsx(std::string& outBytes, std::string& outErr) {
    std::vector<std::vector<std::string>> rows = {
        {"Point ID", "Station", "Angle (DMS or DD)", "Bearing (Any Station, Opt.)", "Distance", "Elevation (Opt.)", "Remarks"},
        {"P1", "A", "97° 39' 25\"", "45° 00' 00\"", "100.000", "256.450", "BM-1"},
        {"P2", "B", "112° 06' 40\"", "", "100.000", "", ""},
        {"P3", "C", "125° 58' 56\"", "", "100.000", "", ""},
        {"P4", "D", "105° 40' 06\"", "", "100.000", "", ""},
        {"P5", "E", "98° 34' 14\"", "", "100.000", "", ""}
    };
    return buildSimpleXlsx("Traverse_Template", rows, {10, 12, 20, 24, 14, 16, 20}, 1, outBytes, outErr);
}

bool SpreadsheetService::buildResultsXlsx(const SavedProjectData& project, const TraverseResult& r,
                                           std::string& outBytes, std::string& outErr) {
    if (!r.isValid || !r.validationPassed) {
        outErr = "VALIDATION FAILED: " + (r.hardErrors.empty() ? r.errorMessage : r.hardErrors.front());
        return false;
    }
    int p = r.decimalPlaces;
    std::string u = UnitConverter::unitSymbol(r.distanceUnit);
    auto fmtSignedStr = [](double v, int dec) {
        std::ostringstream o;
        if (v >= 0.0) o << "+";
        o << std::fixed << std::setprecision(dec) << v;
        return o.str();
    };
    std::vector<std::vector<std::string>> rows;
    rows.push_back({"Project", project.config.projectName, "Location", project.config.location, "Date", project.config.computationDate});
    rows.push_back({"Surveyor", project.config.surveyor, "Instrument", project.config.instrument, "Status", r.validationStatus});
    rows.push_back({});
    rows.push_back({
        "S.N", "Station", "Observed Angle", "Ang. Corr.", "Corrected Angle",
        "Line", "Fore Bearing", "Distance (" + u + ")",
        "Lat dN (" + u + ")", "Corr dN", "Adj dN (" + u + ")",
        "Dep dE (" + u + ")", "Corr dE", "Adj dE (" + u + ")",
        "Easting (" + u + ")", "Northing (" + u + ")", "Elev (" + u + ")", "Remarks"
    });
    for (const auto& s : r.stations) {
        rows.push_back({
            std::to_string(s.index + 1), s.stationName, s.obsAngleDms, s.angleCorrectionText, s.corrAngleDms,
            s.lineName, s.bearingDms, fmtNumStr(s.distance, p),
            fmtSignedStr(s.deltaNRaw, p), fmtSignedStr(s.corrNRaw, p), fmtSignedStr(s.dispAdjDeltaN, p),
            fmtSignedStr(s.deltaERaw, p), fmtSignedStr(s.corrERaw, p), fmtSignedStr(s.dispAdjDeltaE, p),
            fmtNumStr(s.dispEasting, p), fmtNumStr(s.dispNorthing, p),
            s.hasElevation ? fmtNumStr(s.elevation, p) : "N/A", s.remarks
        });
    }
    if (!r.stations.empty()) {
        const auto& first = r.stations.front();
        bool closed = (r.traverseType == TraverseType::ClosedLoop);
        std::string closeElev = closed
            ? (first.hasElevation ? fmtNumStr(first.elevation, p) : "N/A")
            : "N/A";
        rows.push_back({
            std::to_string(r.stations.size() + 1),
            closed ? first.stationName : (r.traverseType == TraverseType::Link ? "END" : "FINAL"),
            "", "", "", "", "", "", "", "", "", "", "", "",
            fmtNumStr(r.dispClosingEasting, p), fmtNumStr(r.dispClosingNorthing, p),
            closeElev, closed ? "Closing" : "End"
        });
    }
    rows.push_back({});
    rows.push_back({"Note", r.roundingNote.empty() ? "Adjusted values computed from unrounded data; displayed components may not add exactly due to rounding." : r.roundingNote});
    rows.push_back({"Level Closure", r.levelClosureStatus});
    for (const auto& w : r.warnings) {
        rows.push_back({"Warning", w});
    }
    return buildSimpleXlsx("Results", rows, std::vector<double>(18, 14.0), 4, outBytes, outErr);
}

bool SpreadsheetService::buildFormXlsx(const SavedProjectData& project, const TraverseResult& r,
                                        const std::vector<std::string>& headers,
                                        const std::vector<std::vector<std::string>>& tableRows,
                                        std::string& outBytes, std::string& outErr) {
    if (!r.isValid || !r.validationPassed) {
        outErr = "VALIDATION FAILED: " + (r.hardErrors.empty() ? r.errorMessage : r.hardErrors.front());
        return false;
    }
    const size_t colCnt = headers.size();
    std::vector<std::vector<std::string>> rows;
    rows.push_back({project.formState.headerOrg});
    rows.push_back({project.formState.headerSub});
    rows.push_back({project.formState.formTitle});
    rows.push_back({"Project: " + project.config.projectName, "Location: " + project.config.location,
                    "Date: " + project.config.computationDate, "Surveyor: " + project.config.surveyor});
    rows.push_back({});
    rows.push_back(headers);
    for (auto tr : tableRows) {
        tr.resize(colCnt, "");
        rows.push_back(std::move(tr));
    }
    rows.push_back({});
    rows.push_back({project.formState.footerLeft, "", "", "", project.formState.footerRight, "",
                    "Area: " + fmtNumStr(r.areaSqM, 3) + " m2 (" + fmtNumStr(r.areaHectares, 5) + " ha)"});
    rows.push_back({"Note:", r.roundingNote.empty() ? "Adjusted values computed from unrounded data; displayed components may not add exactly due to rounding." : r.roundingNote});
    if (!r.levelClosureStatus.empty()) rows.push_back({"Level:", r.levelClosureStatus});
    return buildSimpleXlsx("Form", rows, std::vector<double>(colCnt, 14.0), 6, outBytes, outErr);
}

std::string SpreadsheetService::buildCsvBytes(const TraverseResult& r) {
    if (!r.isValid || !r.validationPassed) return "";
    int p = r.decimalPlaces;
    std::string u = UnitConverter::unitSymbol(r.distanceUnit);
    auto fmtSignedStr = [](double v, int dec) {
        std::ostringstream o;
        if (v >= 0.0) o << "+";
        o << std::fixed << std::setprecision(dec) << v;
        return o.str();
    };
    auto csvEsc = [](const std::string& v) -> std::string {
        if (v.find(',') != std::string::npos || v.find('"') != std::string::npos || v.find('\n') != std::string::npos) {
            std::string q = "\"";
            for (char c : v) q += (c == '"') ? "\"\"" : std::string(1, c);
            return q + "\"";
        }
        return v;
    };
    std::ostringstream oss;
    oss << "\xEF\xBB\xBF"
        << "S.N,Station,Observed Angle,Ang. Corr.,Corrected Angle,Line,Fore Bearing,Distance (" << u << "),"
        << "Lat dN (" << u << "),Corr dN,Adj dN (" << u << "),Dep dE (" << u << "),Corr dE,Adj dE (" << u << "),"
        << "Easting (" << u << "),Northing (" << u << "),Elev (" << u << "),Remarks\n";
    for (const auto& s : r.stations) {
        std::vector<std::string> cols = {
            std::to_string(s.index + 1), s.stationName, s.obsAngleDms, s.angleCorrectionText, s.corrAngleDms,
            s.lineName, s.bearingDms, fmtNumStr(s.distance, p),
            fmtSignedStr(s.deltaNRaw, p), fmtSignedStr(s.corrNRaw, p), fmtSignedStr(s.dispAdjDeltaN, p),
            fmtSignedStr(s.deltaERaw, p), fmtSignedStr(s.corrERaw, p), fmtSignedStr(s.dispAdjDeltaE, p),
            fmtNumStr(s.dispEasting, p), fmtNumStr(s.dispNorthing, p),
            s.hasElevation ? fmtNumStr(s.elevation, p) : "N/A", s.remarks
        };
        for (size_t i = 0; i < cols.size(); ++i) {
            if (i > 0) oss << ',';
            oss << csvEsc(cols[i]);
        }
        oss << '\n';
    }
    if (!r.stations.empty()) {
        const auto& first = r.stations.front();
        bool closed = (r.traverseType == TraverseType::ClosedLoop);
        std::vector<std::string> closeCols = {
            std::to_string(r.stations.size() + 1),
            closed ? first.stationName : (r.traverseType == TraverseType::Link ? "END" : "FINAL"),
            "", "", "", "", "", "", "", "", "", "", "", "",
            fmtNumStr(r.dispClosingEasting, p), fmtNumStr(r.dispClosingNorthing, p),
            closed ? (first.hasElevation ? fmtNumStr(first.elevation, p) : "N/A") : "N/A",
            closed ? "Closing" : "End"
        };
        for (size_t i = 0; i < closeCols.size(); ++i) {
            if (i > 0) oss << ',';
            oss << csvEsc(closeCols[i]);
        }
        oss << '\n';
    }
    return oss.str();
}

std::string SpreadsheetService::base64Encode(const std::string& in) {
    static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    int val = 0, valb = -6;
    for (uint8_t c : in) {
        val = (val << 8) + c;
        valb += 8;
        while (valb >= 0) {
            out.push_back(tbl[(val >> valb) & 0x3F]);
            valb -= 6;
        }
    }
    if (valb > -6) out.push_back(tbl[((val << 8) >> (valb + 8)) & 0x3F]);
    while (out.size() % 4) out.push_back('=');
    return out;
}

std::string SpreadsheetService::base64Decode(const std::string& in) {
    static const int T[256] = {
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,62,-1,-1,-1,63,52,53,54,55,56,57,58,59,60,61,-1,-1,-1,-1,-1,-1,
        -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,-1,-1,-1,-1,-1,
        -1,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1
    };
    std::string out;
    int val = 0, valb = -8;
    for (uint8_t c : in) {
        if (T[c] == -1) continue;
        val = (val << 6) + T[c];
        valb += 6;
        if (valb >= 0) {
            out.push_back(static_cast<char>((val >> valb) & 0xFF));
            valb -= 8;
        }
    }
    return out;
}

} // namespace traverse
