import 'dart:convert';
import 'dart:math' as math;

import 'package:archive/archive.dart';

import 'models.dart';

class CtevtExcelExporter {
  static const List<String> _cols = [
    'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M'
  ];

  static String _xmlEsc(String s) {
    return s
        .replaceAll('&', '&amp;')
        .replaceAll('<', '&lt;')
        .replaceAll('>', '&gt;')
        .replaceAll('"', '&quot;')
        .replaceAll("'", '&apos;');
  }

  static List<int> buildWorkbookBytes({
    required TraverseProjectModel project,
    required TraverseComputationResult result,
  }) {
    final n = result.stations.length;
    final p = result.decimalPlaces;
    final int usedRows = n + 1;
    final int tableRowCount = math.max(8, usedRows);
    final int lastDataRow = 13 + tableRowCount;
    final int footerRow = lastDataRow + 4;

    final String computedByText = project.computedBy.trim().isEmpty
        ? 'Computed By:\u2026..................................................'
        : 'Computed By: ${project.computedBy.trim()}';
    final String dateText = project.computationDate.trim().isEmpty
        ? 'Date:\u2026................................'
        : 'Date: ${project.computationDate.trim()}';
    final String checkedByText = project.checkedBy.trim().isEmpty
        ? 'Checked By: '
        : 'Checked By: ${project.checkedBy.trim()}';

    final String zeros = '0' * p;
    final String plainFmt = '0.$zeros';
    final String signedFmt = '+0.$zeros;-0.$zeros;0.$zeros';

    final List<double> colWidths = [
      6.0, 11.0, 16.0, 10.0, 16.0, 13.0, 13.0, 14.5, 13.0, 14.5, 14.0, 14.0, 13.0
    ];

    void expandWidth(int colIdx, String text, {double factor = 1.15}) {
      for (final line in text.split('\n')) {
        final needed = line.length * factor + 3.2;
        if (needed > colWidths[colIdx]) {
          colWidths[colIdx] = needed;
        }
      }
    }

    String fmtPlain(double v) => v.toStringAsFixed(p);
    String fmtSigned(double v) =>
        v >= 0 ? '+${v.toStringAsFixed(p)}' : v.toStringAsFixed(p);

    for (int i = 0; i < n; i++) {
      final st = result.stations[i];
      expandWidth(0, '${i + 1}');
      expandWidth(1, st.stationName);
      expandWidth(2, st.corrAngleDms, factor: 1.12);
      expandWidth(3, st.lineName);
      expandWidth(4, st.bearingDms, factor: 1.12);
      expandWidth(5, fmtPlain(st.distance));
      expandWidth(6, fmtSigned(st.deltaERaw));
      expandWidth(7, fmtSigned(st.dispAdjDeltaE));
      expandWidth(8, fmtSigned(st.deltaNRaw));
      expandWidth(9, fmtSigned(st.dispAdjDeltaN));
      expandWidth(10, fmtPlain(st.dispEasting));
      expandWidth(11, fmtPlain(st.dispNorthing));
      if (st.elevation != null) {
        expandWidth(12, fmtPlain(st.elevation!));
      }
    }
    expandWidth(0, '$usedRows');
    expandWidth(1, result.stations.first.stationName);
    expandWidth(10, fmtPlain(result.dispClosingEasting));
    expandWidth(11, fmtPlain(result.dispClosingNorthing));
    if (result.stations.first.elevation != null) {
      expandWidth(12, fmtPlain(result.stations.first.elevation!));
    }

    String strCell(String ref, String value, int styleId) {
      return '<c r="$ref" s="$styleId" t="inlineStr">'
          '<is><t xml:space="preserve">${_xmlEsc(value)}</t></is></c>';
    }

    String numCell(String ref, double value, int styleId) {
      final clean = (value.abs() < 1e-12) ? 0.0 : value;
      return '<c r="$ref" s="$styleId"><v>$clean</v></c>';
    }

    String intCell(String ref, int value, int styleId) {
      return '<c r="$ref" s="$styleId"><v>$value</v></c>';
    }

    String emptyCell(String ref, int styleId) {
      return '<c r="$ref" s="$styleId"/>';
    }

    double calcDataRowHeight(List<String> values) {
      int maxLines = 1;
      for (int c = 0; c < values.length && c < colWidths.length; c++) {
        final v = values[c];
        if (v.isEmpty) continue;
        final usable = math.max(4.0, colWidths[c] - 2.5);
        int lines = 0;
        for (final seg in v.split('\n')) {
          lines += math.max(1, (seg.length / usable).ceil());
        }
        if (lines > maxLines) maxLines = lines;
      }
      return math.max(20.0, maxLines * 15.5 + 5.0);
    }

    final sheetRows = StringBuffer();

    sheetRows.writeln(
      '<row r="1" ht="18" customHeight="1">'
      '${strCell("L1", "For Academic Purpose Only", 1)}'
      '${emptyCell("M1", 1)}'
      '</row>',
    );
    sheetRows.writeln('<row r="2" ht="10" customHeight="1"/>');
    sheetRows.writeln(
      '<row r="3" ht="22" customHeight="1">'
      '${strCell("A3", "Council for Technical Education and Vocational Training (CTEVT)", 2)}'
      '</row>',
    );
    sheetRows.writeln(
      '<row r="4" ht="18" customHeight="1">'
      '${strCell("A4", "NARAYANI POLYTECHNIC INSTITUTE", 3)}'
      '</row>',
    );
    sheetRows.writeln('<row r="5" ht="14" customHeight="1"/>');
    sheetRows.writeln(
      '<row r="6" ht="19" customHeight="1">'
      '${strCell("A6", "Bharatpur-10,Chitwan", 4)}'
      '</row>',
    );
    sheetRows.writeln(
      '<row r="7" ht="21" customHeight="1">'
      '${strCell("A7", " Traverse Computation Form", 5)}'
      '</row>',
    );
    sheetRows.writeln(
      '<row r="8" ht="20" customHeight="1">'
      '${strCell("A8", computedByText, 6)}'
      '${strCell("L8", dateText, 6)}'
      '</row>',
    );
    sheetRows.writeln('<row r="9" ht="10" customHeight="1"/>');

    sheetRows.writeln(
      '<row r="10" ht="20" customHeight="1">'
      '${strCell("A10", "S.N", 7)}'
      '${strCell("B10", "STATION", 7)}'
      '${strCell("C10", "CORRECTED\nANGLES \n(DMS)", 7)}'
      '${strCell("D10", "LINE", 7)}'
      '${strCell("E10", "BEARING\n(ß)\n(DMS)", 7)}'
      '${strCell("F10", "DISTANCE\n(d) IN \nMETER", 7)}'
      '${strCell("G10", "DIFFERENCE", 7)}'
      '${emptyCell("H10", 7)}'
      '${emptyCell("I10", 7)}'
      '${emptyCell("J10", 7)}'
      '${strCell("K10", "Corrected\nCo-ordinates", 7)}'
      '${emptyCell("L10", 7)}'
      '${strCell("M10", "Elevation\n(z)", 7)}'
      '</row>',
    );

    sheetRows.writeln(
      '<row r="11" ht="20" customHeight="1">'
      '${emptyCell("A11", 7)}'
      '${emptyCell("B11", 7)}'
      '${emptyCell("C11", 7)}'
      '${emptyCell("D11", 7)}'
      '${emptyCell("E11", 7)}'
      '${emptyCell("F11", 7)}'
      '${strCell("G11", "EASTING", 7)}'
      '${emptyCell("H11", 7)}'
      '${strCell("I11", "NORTHING", 7)}'
      '${emptyCell("J11", 7)}'
      '${emptyCell("K11", 7)}'
      '${emptyCell("L11", 7)}'
      '${emptyCell("M11", 7)}'
      '</row>',
    );

    sheetRows.writeln(
      '<row r="12" ht="20" customHeight="1">'
      '${emptyCell("A12", 7)}'
      '${emptyCell("B12", 7)}'
      '${emptyCell("C12", 7)}'
      '${emptyCell("D12", 7)}'
      '${emptyCell("E12", 7)}'
      '${emptyCell("F12", 7)}'
      '${strCell("G12", "ΔE=dSinß\n(m)", 7)}'
      '${strCell("H12", "Corrected ΔE\n(m)", 7)}'
      '${strCell("I12", "ΔN=dCosß\n(m)", 7)}'
      '${strCell("J12", "Corrected ΔN\n(m)", 7)}'
      '${strCell("K12", "Easting", 7)}'
      '${strCell("L12", "Northing", 7)}'
      '${emptyCell("M12", 7)}'
      '</row>',
    );

    sheetRows.writeln(
      '<row r="13" ht="18" customHeight="1">'
      '${_cols.map((c) => emptyCell("${c}13", 7)).join()}'
      '</row>',
    );

    for (int rIdx = 0; rIdx < tableRowCount; rIdx++) {
      final int excelRow = 14 + rIdx;
      final int sn = rIdx + 1;

      if (rIdx < n) {
        final st = result.stations[rIdx];
        final ht = calcDataRowHeight([
          '$sn',
          st.stationName,
          st.corrAngleDms,
          st.lineName,
          st.bearingDms,
          fmtPlain(st.distance),
          fmtSigned(st.deltaERaw),
          fmtSigned(st.dispAdjDeltaE),
          fmtSigned(st.deltaNRaw),
          fmtSigned(st.dispAdjDeltaN),
          fmtPlain(st.dispEasting),
          fmtPlain(st.dispNorthing),
          st.elevation != null ? fmtPlain(st.elevation!) : '',
        ]);

        sheetRows.writeln(
          '<row r="$excelRow" ht="${ht.toStringAsFixed(1)}" customHeight="1">'
          '${intCell("A$excelRow", sn, 8)}'
          '${strCell("B$excelRow", st.stationName, 8)}'
          '${strCell("C$excelRow", st.corrAngleDms, 8)}'
          '${strCell("D$excelRow", st.lineName, 8)}'
          '${strCell("E$excelRow", st.bearingDms, 8)}'
          '${numCell("F$excelRow", st.distance, 9)}'
          '${numCell("G$excelRow", st.deltaERaw, 10)}'
          '${numCell("H$excelRow", st.dispAdjDeltaE, 10)}'
          '${numCell("I$excelRow", st.deltaNRaw, 10)}'
          '${numCell("J$excelRow", st.dispAdjDeltaN, 10)}'
          '${numCell("K$excelRow", st.dispEasting, 9)}'
          '${numCell("L$excelRow", st.dispNorthing, 9)}'
          '${st.elevation != null ? numCell("M$excelRow", st.elevation!, 9) : emptyCell("M$excelRow", 8)}'
          '</row>',
        );
      } else if (rIdx == n) {
        final first = result.stations.first;
        final ht = calcDataRowHeight([
          '$sn',
          first.stationName,
          '', '', '', '', '', '', '', '',
          fmtPlain(result.dispClosingEasting),
          fmtPlain(result.dispClosingNorthing),
          first.elevation != null ? fmtPlain(first.elevation!) : '',
        ]);

        sheetRows.writeln(
          '<row r="$excelRow" ht="${ht.toStringAsFixed(1)}" customHeight="1">'
          '${intCell("A$excelRow", sn, 8)}'
          '${strCell("B$excelRow", first.stationName, 8)}'
          '${emptyCell("C$excelRow", 8)}'
          '${emptyCell("D$excelRow", 8)}'
          '${emptyCell("E$excelRow", 8)}'
          '${emptyCell("F$excelRow", 9)}'
          '${emptyCell("G$excelRow", 10)}'
          '${emptyCell("H$excelRow", 10)}'
          '${emptyCell("I$excelRow", 10)}'
          '${emptyCell("J$excelRow", 10)}'
          '${numCell("K$excelRow", result.dispClosingEasting, 9)}'
          '${numCell("L$excelRow", result.dispClosingNorthing, 9)}'
          '${first.elevation != null ? numCell("M$excelRow", first.elevation!, 9) : emptyCell("M$excelRow", 8)}'
          '</row>',
        );
      } else {
        sheetRows.writeln(
          '<row r="$excelRow" ht="20" customHeight="1">'
          '${intCell("A$excelRow", sn, 8)}'
          '${_cols.skip(1).map((c) => emptyCell("$c$excelRow", 8)).join()}'
          '</row>',
        );
      }
    }

    for (int r = lastDataRow + 1; r < footerRow; r++) {
      sheetRows.writeln('<row r="$r" ht="15" customHeight="1"/>');
    }

    sheetRows.writeln(
      '<row r="$footerRow" ht="20" customHeight="1">'
      '${strCell("A$footerRow", checkedByText, 6)}'
      '${strCell("L$footerRow", "Signature:", 6)}'
      '${emptyCell("M$footerRow", 6)}'
      '</row>',
    );

    final merges = <String>[
      'L1:M1', 'A3:M3', 'A4:M5', 'A6:M6', 'A7:M7', 'A8:D8', 'L8:M8',
      'A10:A13', 'B10:B13', 'C10:C13', 'D10:D13', 'E10:E13', 'F10:F13',
      'G10:J10', 'K10:L11', 'M10:M13', 'G11:H11', 'I11:J11',
      'G12:G13', 'H12:H13', 'I12:I13', 'J12:J13', 'K12:K13', 'L12:L13',
      'L$footerRow:M$footerRow',
    ];

    final colsXml = StringBuffer('<cols>');
    for (int i = 0; i < colWidths.length; i++) {
      colsXml.write(
        '<col min="${i + 1}" max="${i + 1}" '
        'width="${colWidths[i].toStringAsFixed(2)}" customWidth="1"/>',
      );
    }
    colsXml.write('</cols>');

    final mergesXml = StringBuffer('<mergeCells count="${merges.length}">');
    for (final m in merges) {
      mergesXml.write('<mergeCell ref="$m"/>');
    }
    mergesXml.write('</mergeCells>');

    final sheet1Xml = '''<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"
           xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">
  <sheetPr>
    <pageSetUpPr fitToPage="1"/>
  </sheetPr>
  <dimension ref="A1:M$footerRow"/>
  <sheetViews>
    <sheetView tabSelected="1" workbookViewId="0"/>
  </sheetViews>
  <sheetFormatPr defaultRowHeight="18"/>
  $colsXml
  <sheetData>
$sheetRows
  </sheetData>
  $mergesXml
  <pageMargins left="0.35" right="0.35" top="0.45" bottom="0.45" header="0.2" footer="0.2"/>
  <pageSetup paperSize="9" orientation="landscape" fitToWidth="1" fitToHeight="0"/>
</worksheet>''';

    final stylesXml = '''<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<styleSheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">
  <numFmts count="2">
    <numFmt numFmtId="164" formatCode="${_xmlEsc(plainFmt)}"/>
    <numFmt numFmtId="165" formatCode="${_xmlEsc(signedFmt)}"/>
  </numFmts>
  <fonts count="6">
    <font><sz val="10"/><name val="Times New Roman"/></font>
    <font><i/><sz val="9"/><name val="Times New Roman"/></font>
    <font><b/><sz val="12"/><name val="Times New Roman"/></font>
    <font><b/><sz val="15"/><name val="Times New Roman"/></font>
    <font><b/><sz val="11"/><name val="Times New Roman"/></font>
    <font><b/><sz val="10"/><name val="Times New Roman"/></font>
  </fonts>
  <fills count="3">
    <fill><patternFill patternType="none"/></fill>
    <fill><patternFill patternType="gray125"/></fill>
    <fill><patternFill patternType="solid"><fgColor rgb="FFF2F2F2"/><bgColor indexed="64"/></patternFill></fill>
  </fills>
  <borders count="2">
    <border><left/><right/><top/><bottom/><diagonal/></border>
    <border>
      <left style="thin"><color auto="1"/></left>
      <right style="thin"><color auto="1"/></right>
      <top style="thin"><color auto="1"/></top>
      <bottom style="thin"><color auto="1"/></bottom>
      <diagonal/>
    </border>
  </borders>
  <cellStyleXfs count="1">
    <xf numFmtId="0" fontId="0" fillId="0" borderId="0"/>
  </cellStyleXfs>
  <cellXfs count="11">
    <xf numFmtId="0" fontId="0" fillId="0" borderId="0" xfId="0"/>
    <xf numFmtId="0" fontId="1" fillId="0" borderId="0" xfId="0" applyFont="1" applyAlignment="1">
      <alignment horizontal="right" vertical="center" wrapText="1"/>
    </xf>
    <xf numFmtId="0" fontId="2" fillId="0" borderId="0" xfId="0" applyFont="1" applyAlignment="1">
      <alignment horizontal="center" vertical="center" wrapText="1"/>
    </xf>
    <xf numFmtId="0" fontId="3" fillId="0" borderId="0" xfId="0" applyFont="1" applyAlignment="1">
      <alignment horizontal="center" vertical="center" wrapText="1"/>
    </xf>
    <xf numFmtId="0" fontId="4" fillId="0" borderId="0" xfId="0" applyFont="1" applyAlignment="1">
      <alignment horizontal="center" vertical="center" wrapText="1"/>
    </xf>
    <xf numFmtId="0" fontId="2" fillId="0" borderId="0" xfId="0" applyFont="1" applyAlignment="1">
      <alignment horizontal="center" vertical="center" wrapText="1"/>
    </xf>
    <xf numFmtId="0" fontId="5" fillId="0" borderId="0" xfId="0" applyFont="1" applyAlignment="1">
      <alignment horizontal="left" vertical="center"/>
    </xf>
    <xf numFmtId="0" fontId="5" fillId="2" borderId="1" xfId="0" applyFont="1" applyFill="1" applyBorder="1" applyAlignment="1">
      <alignment horizontal="center" vertical="center" wrapText="1"/>
    </xf>
    <xf numFmtId="0" fontId="0" fillId="0" borderId="1" xfId="0" applyFont="1" applyBorder="1" applyAlignment="1">
      <alignment horizontal="center" vertical="center" wrapText="1"/>
    </xf>
    <xf numFmtId="164" fontId="0" fillId="0" borderId="1" xfId="0" applyNumberFormat="1" applyFont="1" applyBorder="1" applyAlignment="1">
      <alignment horizontal="right" vertical="center"/>
    </xf>
    <xf numFmtId="165" fontId="0" fillId="0" borderId="1" xfId="0" applyNumberFormat="1" applyFont="1" applyBorder="1" applyAlignment="1">
      <alignment horizontal="right" vertical="center"/>
    </xf>
  </cellXfs>
</styleSheet>''';

    const workbookXml = '''<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"
          xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">
  <sheets>
    <sheet name="Sheet1" sheetId="1" r:id="rId1"/>
  </sheets>
  <definedNames>
    <definedName name="_xlnm.Print_Titles" localSheetId="0">Sheet1!\$10:\$13</definedName>
  </definedNames>
</workbook>''';

    const workbookRelsXml = '''<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
  <Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/>
  <Relationship Id="rId2" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles" Target="styles.xml"/>
</Relationships>''';

    const rootRelsXml = '''<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
  <Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="xl/workbook.xml"/>
</Relationships>''';

    const contentTypesXml = '''<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
  <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
  <Default Extension="xml" ContentType="application/xml"/>
  <Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/>
  <Override PartName="/xl/worksheets/sheet1.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>
  <Override PartName="/xl/styles.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml"/>
</Types>''';

    final archive = Archive();
    void addXml(String path, String xml) {
      final bytes = utf8.encode(xml);
      archive.addFile(ArchiveFile(path, bytes.length, bytes));
    }

    addXml('[Content_Types].xml', contentTypesXml);
    addXml('_rels/.rels', rootRelsXml);
    addXml('xl/workbook.xml', workbookXml);
    addXml('xl/_rels/workbook.xml.rels', workbookRelsXml);
    addXml('xl/styles.xml', stylesXml);
    addXml('xl/worksheets/sheet1.xml', sheet1Xml);

    return ZipEncoder().encode(archive)!;
  }

  static String _csvEsc(String v) {
    if (v.contains(',') || v.contains('"') || v.contains('\n')) {
      return '"${v.replaceAll('"', '""')}"';
    }
    return v;
  }

  static List<int> buildCsvBytes(TraverseComputationResult result) {
    final p = result.decimalPlaces;
    final sb = StringBuffer();
    sb.writeln(
      'S.N,STATION,CORRECTED ANGLES (DMS),LINE,BEARING (DMS),DISTANCE (m),'
      'Delta E (m),Corrected Delta E (m),Delta N (m),Corrected Delta N (m),'
      'Easting (m),Northing (m),Elevation (z)',
    );

    for (int i = 0; i < result.stations.length; i++) {
      final st = result.stations[i];
      final row = [
        '${i + 1}',
        st.stationName,
        st.corrAngleDms,
        st.lineName,
        st.bearingDms,
        st.distance.toStringAsFixed(p),
        st.deltaERaw.toStringAsFixed(p),
        st.dispAdjDeltaE.toStringAsFixed(p),
        st.deltaNRaw.toStringAsFixed(p),
        st.dispAdjDeltaN.toStringAsFixed(p),
        st.dispEasting.toStringAsFixed(p),
        st.dispNorthing.toStringAsFixed(p),
        st.elevation != null ? st.elevation!.toStringAsFixed(p) : '',
      ];
      sb.writeln(row.map(_csvEsc).join(','));
    }

    final first = result.stations.first;
    final closeRow = [
      '${result.stations.length + 1}',
      first.stationName,
      '', '', '', '', '', '', '', '',
      result.dispClosingEasting.toStringAsFixed(p),
      result.dispClosingNorthing.toStringAsFixed(p),
      first.elevation != null ? first.elevation!.toStringAsFixed(p) : '',
    ];
    sb.writeln(closeRow.map(_csvEsc).join(','));

    return [0xEF, 0xBB, 0xBF, ...utf8.encode(sb.toString())];
  }
}