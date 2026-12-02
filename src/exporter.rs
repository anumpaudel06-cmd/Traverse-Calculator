use std::io::{Cursor, Write};

use zip::write::SimpleFileOptions;
use zip::{CompressionMethod, ZipWriter};

use crate::models::{EditableForm, TraverseProject, TraverseResult};

const COLS: [&str; 13] = [
    "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M",
];

fn xml_esc(s: &str) -> String {
    s.replace('&', "&amp;")
        .replace('<', "&lt;")
        .replace('>', "&gt;")
        .replace('"', "&quot;")
        .replace('\'', "&apos;")
}

fn str_cell(cell_ref: &str, value: &str, style_id: usize) -> String {
    format!(
        r#"<c r="{cell_ref}" s="{style_id}" t="inlineStr"><is><t xml:space="preserve">{}</t></is></c>"#,
        xml_esc(value)
    )
}

fn num_cell(cell_ref: &str, value: f64, style_id: usize) -> String {
    let clean = if value.abs() < 1e-12 { 0.0 } else { value };
    format!(r#"<c r="{cell_ref}" s="{style_id}"><v>{clean}</v></c>"#)
}

fn int_cell(cell_ref: &str, value: usize, style_id: usize) -> String {
    format!(r#"<c r="{cell_ref}" s="{style_id}"><v>{value}</v></c>"#)
}

fn empty_cell(cell_ref: &str, style_id: usize) -> String {
    format!(r#"<c r="{cell_ref}" s="{style_id}"/>"#)
}

pub fn build_workbook_bytes(
    project: &TraverseProject,
    result: &TraverseResult,
) -> Result<Vec<u8>, String> {
    let n = result.stations.len();
    let p = result.decimal_places;
    let used_rows = n + 1;
    let table_row_count = used_rows.max(8);
    let last_data_row = 13 + table_row_count;
    let footer_row = last_data_row + 4;

    let computed_by_text = if project.computed_by.trim().is_empty() {
        "Computed By:\u{2026}..................................................".to_string()
    } else {
        format!("Computed By: {}", project.computed_by.trim())
    };
    let date_text = if project.computation_date.trim().is_empty() {
        "Date:\u{2026}................................".to_string()
    } else {
        format!("Date: {}", project.computation_date.trim())
    };
    let checked_by_text = if project.checked_by.trim().is_empty() {
        "Checked By: ".to_string()
    } else {
        format!("Checked By: {}", project.checked_by.trim())
    };

    let zeros = "0".repeat(p);
    let plain_fmt = format!("0.{zeros}");
    let signed_fmt = format!("+0.{zeros};-0.{zeros};0.{zeros}");

    let mut col_widths = [
        6.0, 11.0, 16.0, 10.0, 16.0, 13.0, 13.0, 14.5, 13.0, 14.5, 14.0, 14.0, 13.0,
    ];

    let mut expand_width = |col_idx: usize, text: &str, factor: f64| {
        for line in text.split('\n') {
            let needed = line.chars().count() as f64 * factor + 3.2;
            if needed > col_widths[col_idx] {
                col_widths[col_idx] = needed;
            }
        }
    };

    let fmt_plain = |v: f64| format!("{v:.p$}");
    let fmt_signed = |v: f64| {
        if v >= 0.0 {
            format!("+{v:.p$}")
        } else {
            format!("{v:.p$}")
        }
    };

    for (i, st) in result.stations.iter().enumerate() {
        expand_width(0, &(i + 1).to_string(), 1.15);
        expand_width(1, &st.station_name, 1.15);
        expand_width(2, &st.corr_angle_dms, 1.12);
        expand_width(3, &st.line_name, 1.15);
        expand_width(4, &st.bearing_dms, 1.12);
        expand_width(5, &fmt_plain(st.distance), 1.15);
        expand_width(6, &fmt_signed(st.delta_e_raw), 1.15);
        expand_width(7, &fmt_signed(st.disp_adj_delta_e), 1.15);
        expand_width(8, &fmt_signed(st.delta_n_raw), 1.15);
        expand_width(9, &fmt_signed(st.disp_adj_delta_n), 1.15);
        expand_width(10, &fmt_plain(st.disp_easting), 1.15);
        expand_width(11, &fmt_plain(st.disp_northing), 1.15);
        if let Some(elev) = st.elevation {
            expand_width(12, &fmt_plain(elev), 1.15);
        }
    }
    expand_width(0, &used_rows.to_string(), 1.15);
    expand_width(1, &result.stations[0].station_name, 1.15);
    expand_width(10, &fmt_plain(result.disp_closing_easting), 1.15);
    expand_width(11, &fmt_plain(result.disp_closing_northing), 1.15);
    if let Some(elev) = result.stations[0].elevation {
        expand_width(12, &fmt_plain(elev), 1.15);
    }

    let calc_data_row_height = |values: &[&str]| -> f64 {
        let mut max_lines = 1usize;
        for (c, v) in values.iter().enumerate().take(col_widths.len()) {
            if v.is_empty() {
                continue;
            }
            let usable = (col_widths[c] - 2.5).max(4.0);
            let mut lines = 0usize;
            for seg in v.split('\n') {
                lines += ((seg.chars().count() as f64 / usable).ceil() as usize).max(1);
            }
            if lines > max_lines {
                max_lines = lines;
            }
        }
        (max_lines as f64 * 15.5 + 5.0).max(20.0)
    };

    let mut sheet_rows = String::new();
    sheet_rows.push_str(&format!(
        "<row r=\"1\" ht=\"18\" customHeight=\"1\">{}{}</row>\n",
        str_cell("L1", "Survey Computation Record", 1),
        empty_cell("M1", 1)
    ));
    sheet_rows.push_str("<row r=\"2\" ht=\"10\" customHeight=\"1\"/>\n");
    sheet_rows.push_str(&format!(
        "<row r=\"3\" ht=\"22\" customHeight=\"1\">{}</row>\n",
        str_cell("A3", "Traverse Computation Form", 2)
    ));
    sheet_rows.push_str(&format!(
        "<row r=\"4\" ht=\"18\" customHeight=\"1\">{}</row>\n",
        str_cell("A4", &project.project_name, 3)
    ));
    sheet_rows.push_str("<row r=\"5\" ht=\"14\" customHeight=\"1\"/>\n");
    sheet_rows.push_str(&format!(
        "<row r=\"6\" ht=\"19\" customHeight=\"1\">{}</row>\n",
        str_cell("A6", &project.location, 4)
    ));
    sheet_rows.push_str(&format!(
        "<row r=\"7\" ht=\"21\" customHeight=\"1\">{}</row>\n",
        str_cell("A7", "Form", 5)
    ));
    sheet_rows.push_str(&format!(
        "<row r=\"8\" ht=\"20\" customHeight=\"1\">{}{}</row>\n",
        str_cell("A8", &computed_by_text, 6),
        str_cell("L8", &date_text, 6)
    ));
    sheet_rows.push_str("<row r=\"9\" ht=\"10\" customHeight=\"1\"/>\n");

    sheet_rows.push_str(&format!(
        "<row r=\"10\" ht=\"20\" customHeight=\"1\">{}{}{}{}{}{}{}{}{}{}{}{}{}</row>\n",
        str_cell("A10", "S.N", 7),
        str_cell("B10", "STATION", 7),
        str_cell("C10", "CORRECTED\nANGLES \n(DMS)", 7),
        str_cell("D10", "LINE", 7),
        str_cell("E10", "BEARING\n(ß)\n(DMS)", 7),
        str_cell("F10", "DISTANCE\n(d) IN \nMETER", 7),
        str_cell("G10", "DIFFERENCE", 7),
        empty_cell("H10", 7),
        empty_cell("I10", 7),
        empty_cell("J10", 7),
        str_cell("K10", "Corrected\nCo-ordinates", 7),
        empty_cell("L10", 7),
        str_cell("M10", "Elevation\n(z)", 7),
    ));

    sheet_rows.push_str(&format!(
        "<row r=\"11\" ht=\"20\" customHeight=\"1\">{}{}{}{}{}{}{}{}{}{}{}{}{}</row>\n",
        empty_cell("A11", 7),
        empty_cell("B11", 7),
        empty_cell("C11", 7),
        empty_cell("D11", 7),
        empty_cell("E11", 7),
        empty_cell("F11", 7),
        str_cell("G11", "EASTING", 7),
        empty_cell("H11", 7),
        str_cell("I11", "NORTHING", 7),
        empty_cell("J11", 7),
        empty_cell("K11", 7),
        empty_cell("L11", 7),
        empty_cell("M11", 7),
    ));

    sheet_rows.push_str(&format!(
        "<row r=\"12\" ht=\"20\" customHeight=\"1\">{}{}{}{}{}{}{}{}{}{}{}{}{}</row>\n",
        empty_cell("A12", 7),
        empty_cell("B12", 7),
        empty_cell("C12", 7),
        empty_cell("D12", 7),
        empty_cell("E12", 7),
        empty_cell("F12", 7),
        str_cell("G12", "ΔE=dSinß\n(m)", 7),
        str_cell("H12", "Corrected ΔE\n(m)", 7),
        str_cell("I12", "ΔN=dCosß\n(m)", 7),
        str_cell("J12", "Corrected ΔN\n(m)", 7),
        str_cell("K12", "Easting", 7),
        str_cell("L12", "Northing", 7),
        empty_cell("M12", 7),
    ));

    let row13_cells: String = COLS.iter().map(|c| empty_cell(&format!("{c}13"), 7)).collect();
    sheet_rows.push_str(&format!(
        "<row r=\"13\" ht=\"18\" customHeight=\"1\">{row13_cells}</row>\n"
    ));

    for r_idx in 0..table_row_count {
        let excel_row = 14 + r_idx;
        let sn = r_idx + 1;

        if r_idx < n {
            let st = &result.stations[r_idx];
            let sn_s = sn.to_string();
            let d_s = fmt_plain(st.distance);
            let de_s = fmt_signed(st.delta_e_raw);
            let ade_s = fmt_signed(st.disp_adj_delta_e);
            let dn_s = fmt_signed(st.delta_n_raw);
            let adn_s = fmt_signed(st.disp_adj_delta_n);
            let e_s = fmt_plain(st.disp_easting);
            let n_s = fmt_plain(st.disp_northing);
            let z_s = st.elevation.map(fmt_plain).unwrap_or_default();

            let ht = calc_data_row_height(&[
                &sn_s,
                &st.station_name,
                &st.corr_angle_dms,
                &st.line_name,
                &st.bearing_dms,
                &d_s,
                &de_s,
                &ade_s,
                &dn_s,
                &adn_s,
                &e_s,
                &n_s,
                &z_s,
            ]);

            let elev_xml = match st.elevation {
                Some(z) => num_cell(&format!("M{excel_row}"), z, 9),
                None => empty_cell(&format!("M{excel_row}"), 8),
            };

            sheet_rows.push_str(&format!(
                "<row r=\"{excel_row}\" ht=\"{ht:.1}\" customHeight=\"1\">{}{}{}{}{}{}{}{}{}{}{}{}{}</row>\n",
                int_cell(&format!("A{excel_row}"), sn, 8),
                str_cell(&format!("B{excel_row}"), &st.station_name, 8),
                str_cell(&format!("C{excel_row}"), &st.corr_angle_dms, 8),
                str_cell(&format!("D{excel_row}"), &st.line_name, 8),
                str_cell(&format!("E{excel_row}"), &st.bearing_dms, 8),
                num_cell(&format!("F{excel_row}"), st.distance, 9),
                num_cell(&format!("G{excel_row}"), st.delta_e_raw, 10),
                num_cell(&format!("H{excel_row}"), st.disp_adj_delta_e, 10),
                num_cell(&format!("I{excel_row}"), st.delta_n_raw, 10),
                num_cell(&format!("J{excel_row}"), st.disp_adj_delta_n, 10),
                num_cell(&format!("K{excel_row}"), st.disp_easting, 9),
                num_cell(&format!("L{excel_row}"), st.disp_northing, 9),
                elev_xml
            ));
        } else if r_idx == n {
            let first = &result.stations[0];
            let sn_s = sn.to_string();
            let ce_s = fmt_plain(result.disp_closing_easting);
            let cn_s = fmt_plain(result.disp_closing_northing);
            let z_s = first.elevation.map(fmt_plain).unwrap_or_default();

            let ht = calc_data_row_height(&[
                &sn_s,
                &first.station_name,
                "",
                "",
                "",
                "",
                "",
                "",
                "",
                "",
                &ce_s,
                &cn_s,
                &z_s,
            ]);

            let elev_xml = match first.elevation {
                Some(z) => num_cell(&format!("M{excel_row}"), z, 9),
                None => empty_cell(&format!("M{excel_row}"), 8),
            };

            sheet_rows.push_str(&format!(
                "<row r=\"{excel_row}\" ht=\"{ht:.1}\" customHeight=\"1\">{}{}{}{}{}{}{}{}{}{}{}{}{}</row>\n",
                int_cell(&format!("A{excel_row}"), sn, 8),
                str_cell(&format!("B{excel_row}"), &first.station_name, 8),
                empty_cell(&format!("C{excel_row}"), 8),
                empty_cell(&format!("D{excel_row}"), 8),
                empty_cell(&format!("E{excel_row}"), 8),
                empty_cell(&format!("F{excel_row}"), 9),
                empty_cell(&format!("G{excel_row}"), 10),
                empty_cell(&format!("H{excel_row}"), 10),
                empty_cell(&format!("I{excel_row}"), 10),
                empty_cell(&format!("J{excel_row}"), 10),
                num_cell(&format!("K{excel_row}"), result.disp_closing_easting, 9),
                num_cell(&format!("L{excel_row}"), result.disp_closing_northing, 9),
                elev_xml
            ));
        } else {
            let empties: String = COLS[1..]
                .iter()
                .map(|c| empty_cell(&format!("{c}{excel_row}"), 8))
                .collect();
            sheet_rows.push_str(&format!(
                "<row r=\"{excel_row}\" ht=\"20\" customHeight=\"1\">{}{empties}</row>\n",
                int_cell(&format!("A{excel_row}"), sn, 8)
            ));
        }
    }

    for r in (last_data_row + 1)..footer_row {
        sheet_rows.push_str(&format!("<row r=\"{r}\" ht=\"15\" customHeight=\"1\"/>\n"));
    }

    sheet_rows.push_str(&format!(
        "<row r=\"{footer_row}\" ht=\"20\" customHeight=\"1\">{}{}{}</row>\n",
        str_cell(&format!("A{footer_row}"), &checked_by_text, 6),
        str_cell(&format!("L{footer_row}"), "Signature:", 6),
        empty_cell(&format!("M{footer_row}"), 6),
    ));

    let footer_merge = format!("L{footer_row}:M{footer_row}");
    let merges = [
        "L1:M1",
        "A3:M3",
        "A4:M5",
        "A6:M6",
        "A7:M7",
        "A8:D8",
        "L8:M8",
        "A10:A13",
        "B10:B13",
        "C10:C13",
        "D10:D13",
        "E10:E13",
        "F10:F13",
        "G10:J10",
        "K10:L11",
        "M10:M13",
        "G11:H11",
        "I11:J11",
        "G12:G13",
        "H12:H13",
        "I12:I13",
        "J12:J13",
        "K12:K13",
        "L12:L13",
        &footer_merge,
    ];

    let mut cols_xml = String::from("<cols>");
    for (i, w) in col_widths.iter().enumerate() {
        cols_xml.push_str(&format!(
            r#"<col min="{}" max="{}" width="{:.2}" customWidth="1"/>"#,
            i + 1,
            i + 1,
            w
        ));
    }
    cols_xml.push_str("</cols>");

    let mut merges_xml = format!(r#"<mergeCells count="{}">"#, merges.len());
    for m in merges {
        merges_xml.push_str(&format!(r#"<mergeCell ref="{m}"/>"#));
    }
    merges_xml.push_str("</mergeCells>");

    let sheet1_xml = format!(
        r#"<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"
           xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">
  <sheetPr>
    <pageSetUpPr fitToPage="1"/>
  </sheetPr>
  <dimension ref="A1:M{footer_row}"/>
  <sheetViews>
    <sheetView tabSelected="1" workbookViewId="0"/>
  </sheetViews>
  <sheetFormatPr defaultRowHeight="18"/>
  {cols_xml}
  <sheetData>
{sheet_rows}
  </sheetData>
  {merges_xml}
  <pageMargins left="0.35" right="0.35" top="0.45" bottom="0.45" header="0.2" footer="0.2"/>
  <pageSetup paperSize="9" orientation="landscape" fitToWidth="1" fitToHeight="0"/>
</worksheet>"#
    );

    let styles_xml = format!(
        r#"<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<styleSheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">
  <numFmts count="2">
    <numFmt numFmtId="164" formatCode="{}"/>
    <numFmt numFmtId="165" formatCode="{}"/>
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
</styleSheet>"#,
        xml_esc(&plain_fmt),
        xml_esc(&signed_fmt)
    );

    const WORKBOOK_XML: &str = r#"<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"
          xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">
  <sheets>
    <sheet name="Sheet1" sheetId="1" r:id="rId1"/>
  </sheets>
  <definedNames>
    <definedName name="_xlnm.Print_Titles" localSheetId="0">Sheet1!$10:$13</definedName>
  </definedNames>
</workbook>"#;

    const WORKBOOK_RELS_XML: &str = r#"<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
  <Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/>
  <Relationship Id="rId2" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles" Target="styles.xml"/>
</Relationships>"#;

    const ROOT_RELS_XML: &str = r#"<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
  <Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="xl/workbook.xml"/>
</Relationships>"#;

    const CONTENT_TYPES_XML: &str = r#"<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
  <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
  <Default Extension="xml" ContentType="application/xml"/>
  <Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/>
  <Override PartName="/xl/worksheets/sheet1.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>
  <Override PartName="/xl/styles.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml"/>
</Types>"#;

    let mut buf = Cursor::new(Vec::new());
    {
        let mut zip = ZipWriter::new(&mut buf);
        let opts = SimpleFileOptions::default().compression_method(CompressionMethod::Deflated);

        for (path, content) in [
            ("[Content_Types].xml", CONTENT_TYPES_XML),
            ("_rels/.rels", ROOT_RELS_XML),
            ("xl/workbook.xml", WORKBOOK_XML),
            ("xl/_rels/workbook.xml.rels", WORKBOOK_RELS_XML),
            ("xl/styles.xml", styles_xml.as_str()),
            ("xl/worksheets/sheet1.xml", sheet1_xml.as_str()),
        ] {
            zip.start_file(path, opts).map_err(|e| e.to_string())?;
            zip.write_all(content.as_bytes()).map_err(|e| e.to_string())?;
        }
        zip.finish().map_err(|e| e.to_string())?;
    }

    Ok(buf.into_inner())
}

pub fn build_form_workbook_bytes(
    form: &EditableForm,
    result: Option<&TraverseResult>,
) -> Result<Vec<u8>, String> {
    let mut sheet_rows = String::new();
    sheet_rows.push_str(&format!(
        "<row r=\"1\" ht=\"22\" customHeight=\"1\">{}</row>\n",
        str_cell("A1", &form.form_title, 2)
    ));
    sheet_rows.push_str(&format!(
        "<row r=\"2\" ht=\"18\" customHeight=\"1\">{}</row>\n",
        str_cell("A2", &form.subtitle, 3)
    ));
    sheet_rows.push_str(&format!(
        "<row r=\"3\" ht=\"18\" customHeight=\"1\">{}{}{}{}</row>\n",
        str_cell("A3", &format!("Project: {}", form.project_name), 4),
        str_cell("F3", &format!("Location: {}", form.location), 4),
        str_cell("K3", &format!("Instrument: {}", form.instrument), 4),
        str_cell("O3", &format!("Date: {}", form.date), 4)
    ));
    sheet_rows.push_str(&format!(
        "<row r=\"4\" ht=\"18\" customHeight=\"1\">{}{}</row>\n",
        str_cell("A4", &format!("Surveyor: {}", form.surveyor), 4),
        str_cell("K4", &format!("Checked By: {}", form.checked_by), 4)
    ));

    let headers = [
        "S.N", "Station", "Observed Angle", "Correction", "Adjusted Angle", "Line", "Bearing",
        "Distance", "Latitude (ΔN)", "Departure (ΔE)", "Corr Lat", "Corr Dep", "Adj Lat",
        "Adj Dep", "Easting", "Northing", "Elevation", "Remarks",
    ];
    let col_letters = [
        "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R",
    ];

    let mut hdr_xml = String::from("<row r=\"6\" ht=\"24\" customHeight=\"1\">");
    for (ci, h) in headers.iter().enumerate() {
        hdr_xml.push_str(&str_cell(&format!("{}6", col_letters[ci]), h, 5));
    }
    hdr_xml.push_str("</row>\n");
    sheet_rows.push_str(&hdr_xml);

    for (ri, r) in form.rows.iter().enumerate() {
        let row_num = 7 + ri;
        let vals = [
            &r.sn, &r.station, &r.observed_angle, &r.correction, &r.adjusted_angle, &r.line,
            &r.bearing, &r.distance, &r.lat, &r.dep, &r.corr_lat, &r.corr_dep, &r.adj_lat,
            &r.adj_dep, &r.easting, &r.northing, &r.elevation, &r.remarks,
        ];
        let mut rxml = format!("<row r=\"{row_num}\" ht=\"19\" customHeight=\"1\">");
        for (ci, v) in vals.iter().enumerate() {
            rxml.push_str(&str_cell(&format!("{}{}", col_letters[ci], row_num), v, 6));
        }
        rxml.push_str("</row>\n");
        sheet_rows.push_str(&rxml);
    }

    let foot_row = 8 + form.rows.len();
    sheet_rows.push_str(&format!(
        "<row r=\"{foot_row}\" ht=\"20\" customHeight=\"1\">{}{}</row>\n",
        str_cell(&format!("A{foot_row}"), &form.footer_left, 4),
        str_cell(&format!("N{foot_row}"), &form.footer_right, 4)
    ));

    let sheet1_xml = format!(
        r#"<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">
  <sheetData>
{sheet_rows}
  </sheetData>
  <mergeCells count="2">
    <mergeCell ref="A1:R1"/>
    <mergeCell ref="A2:R2"/>
  </mergeCells>
  <pageSetup paperSize="9" orientation="landscape" fitToWidth="1" fitToHeight="0"/>
</worksheet>"#
    );

    let mut summary_rows = String::from(
        "<row r=\"1\"><c r=\"A1\" s=\"2\" t=\"inlineStr\"><is><t>Computation Summary &amp; Self-Checks</t></is></c></row>\n",
    );
    if let Some(res) = result {
        let u = res.distance_unit.abbr();
        let metrics = [
            ("Observed Angle Sum", res.sum_obs_dms.clone()),
            ("Theoretical Sum", res.theoretical_sum_dms.clone()),
            ("Misclosure (Theory - Obs)", format!("{} ({:+.2}\")", res.misclosure_dms, res.theoretical_minus_observed_sec)),
            ("Exact Equal Correction", format!("{:+.3}\" per angle", res.exact_corr_per_angle_sec)),
            ("Total Distance", format!("{:.4} {u}", res.total_distance)),
            ("Linear Misclosure", format!("{:.4} {u}", res.linear_misclosure)),
            ("Precision Ratio", if res.is_exact_closure { "Exact".into() } else if res.relative_precision_denom > 0.0 { format!("1:{:.0}", res.relative_precision_denom) } else { "N/A".into() }),
            ("Area", format!("{:.4} {} ({:.6} {})", res.area_sq_m, res.distance_unit.area_unit(), res.area_hectares, res.distance_unit.large_area_unit())),
        ];
        for (idx, (k, v)) in metrics.iter().enumerate() {
            let rn = idx + 3;
            summary_rows.push_str(&format!(
                "<row r=\"{rn}\">{}{}</row>\n",
                str_cell(&format!("A{rn}"), k, 5),
                str_cell(&format!("B{rn}"), v, 6)
            ));
        }
        let check_start = 13;
        for (idx, chk) in res.self_checks.iter().enumerate() {
            let rn = check_start + idx;
            let st_txt = match chk.status {
                crate::models::SelfCheckStatus::Pass => "PASS",
                crate::models::SelfCheckStatus::Warn => "WARN",
                crate::models::SelfCheckStatus::Fail => "FAIL",
            };
            summary_rows.push_str(&format!(
                "<row r=\"{rn}\">{}{}{}</row>\n",
                str_cell(&format!("A{rn}"), &chk.label, 6),
                str_cell(&format!("B{rn}"), st_txt, 5),
                str_cell(&format!("C{rn}"), &chk.detail, 6)
            ));
        }
    }
    let sheet2_xml = format!(
        r#"<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">
  <sheetData>{summary_rows}</sheetData>
</worksheet>"#
    );

    const STYLES_XML: &str = r#"<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<styleSheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">
  <fonts count="4">
    <font><sz val="10"/><name val="Arial"/></font>
    <font><b/><sz val="14"/><name val="Arial"/></font>
    <font><i/><sz val="10"/><name val="Arial"/></font>
    <font><b/><sz val="10"/><name val="Arial"/></font>
  </fonts>
  <fills count="3">
    <fill><patternFill patternType="none"/></fill>
    <fill><patternFill patternType="gray125"/></fill>
    <fill><patternFill patternType="solid"><fgColor rgb="FFE8EEF5"/><bgColor indexed="64"/></patternFill></fill>
  </fills>
  <borders count="2">
    <border><left/><right/><top/><bottom/><diagonal/></border>
    <border>
      <left style="thin"><color auto="1"/></left><right style="thin"><color auto="1"/></right>
      <top style="thin"><color auto="1"/></top><bottom style="thin"><color auto="1"/></bottom>
      <diagonal/>
    </border>
  </borders>
  <cellStyleXfs count="1"><xf numFmtId="0" fontId="0" fillId="0" borderId="0"/></cellStyleXfs>
  <cellXfs count="7">
    <xf numFmtId="0" fontId="0" fillId="0" borderId="0" xfId="0"/>
    <xf numFmtId="0" fontId="0" fillId="0" borderId="0" xfId="0"/>
    <xf numFmtId="0" fontId="1" fillId="0" borderId="0" xfId="0" applyFont="1" applyAlignment="1"><alignment horizontal="center" vertical="center"/></xf>
    <xf numFmtId="0" fontId="2" fillId="0" borderId="0" xfId="0" applyFont="1" applyAlignment="1"><alignment horizontal="center" vertical="center"/></xf>
    <xf numFmtId="0" fontId="3" fillId="0" borderId="0" xfId="0" applyFont="1" applyAlignment="1"><alignment horizontal="left" vertical="center"/></xf>
    <xf numFmtId="0" fontId="3" fillId="2" borderId="1" xfId="0" applyFont="1" applyFill="1" applyBorder="1" applyAlignment="1"><alignment horizontal="center" vertical="center" wrapText="1"/></xf>
    <xf numFmtId="0" fontId="0" fillId="0" borderId="1" xfId="0" applyFont="1" applyBorder="1" applyAlignment="1"><alignment horizontal="center" vertical="center"/></xf>
  </cellXfs>
</styleSheet>"#;

    const WORKBOOK_XML: &str = r#"<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"
          xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">
  <sheets>
    <sheet name="Form" sheetId="1" r:id="rId1"/>
    <sheet name="Summary" sheetId="2" r:id="rId2"/>
  </sheets>
</workbook>"#;
    const WORKBOOK_RELS_XML: &str = r#"<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
  <Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/>
  <Relationship Id="rId2" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet2.xml"/>
  <Relationship Id="rId3" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles" Target="styles.xml"/>
</Relationships>"#;
    const ROOT_RELS_XML: &str = r#"<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
  <Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="xl/workbook.xml"/>
</Relationships>"#;
    const CONTENT_TYPES_XML: &str = r#"<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
  <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
  <Default Extension="xml" ContentType="application/xml"/>
  <Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/>
  <Override PartName="/xl/worksheets/sheet1.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>
  <Override PartName="/xl/worksheets/sheet2.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>
  <Override PartName="/xl/styles.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml"/>
</Types>"#;

    let mut buf = Cursor::new(Vec::new());
    {
        let mut zip = ZipWriter::new(&mut buf);
        let opts = SimpleFileOptions::default().compression_method(CompressionMethod::Deflated);
        for (path, content) in [
            ("[Content_Types].xml", CONTENT_TYPES_XML),
            ("_rels/.rels", ROOT_RELS_XML),
            ("xl/workbook.xml", WORKBOOK_XML),
            ("xl/_rels/workbook.xml.rels", WORKBOOK_RELS_XML),
            ("xl/styles.xml", STYLES_XML),
            ("xl/worksheets/sheet1.xml", sheet1_xml.as_str()),
            ("xl/worksheets/sheet2.xml", sheet2_xml.as_str()),
        ] {
            zip.start_file(path, opts).map_err(|e| e.to_string())?;
            zip.write_all(content.as_bytes()).map_err(|e| e.to_string())?;
        }
        zip.finish().map_err(|e| e.to_string())?;
    }
    Ok(buf.into_inner())
}

fn csv_esc(v: &str) -> String {
    if v.contains(',') || v.contains('"') || v.contains('\n') {
        format!("\"{}\"", v.replace('"', "\"\""))
    } else {
        v.to_string()
    }
}

pub fn build_csv_bytes(result: &TraverseResult) -> Vec<u8> {
    let p = result.decimal_places;
    let u = result.distance_unit.abbr();
    let mut sb = format!(
        "S.N,STATION,OBSERVED ANGLE,CORRECTION,CORRECTED ANGLES (DMS),LINE,BEARING (DMS),DISTANCE ({u}),\
        Delta E ({u}),Corrected Delta E ({u}),Delta N ({u}),Corrected Delta N ({u}),\
        Easting ({u}),Northing ({u}),Elevation (z),Remarks\n",
    );

    for (i, st) in result.stations.iter().enumerate() {
        let row = [
            (i + 1).to_string(),
            st.station_name.clone(),
            st.obs_angle_dms.clone(),
            format!("{:+.2}\"", st.exact_angle_corr_sec),
            st.corr_angle_dms.clone(),
            st.line_name.clone(),
            st.bearing_dms.clone(),
            format!("{:.p$}", st.distance),
            format!("{:.p$}", st.delta_e_raw),
            format!("{:.p$}", st.disp_adj_delta_e),
            format!("{:.p$}", st.delta_n_raw),
            format!("{:.p$}", st.disp_adj_delta_n),
            format!("{:.p$}", st.disp_easting),
            format!("{:.p$}", st.disp_northing),
            st.elevation.map(|z| format!("{z:.p$}")).unwrap_or_default(),
            st.remarks.clone(),
        ];
        sb.push_str(&row.iter().map(|s| csv_esc(s)).collect::<Vec<_>>().join(","));
        sb.push('\n');
    }

    let first = &result.stations[0];
    let close_row = [
        (result.stations.len() + 1).to_string(),
        first.station_name.clone(),
        String::new(),
        String::new(),
        String::new(),
        String::new(),
        String::new(),
        String::new(),
        String::new(),
        String::new(),
        String::new(),
        String::new(),
        format!("{:.p$}", result.disp_closing_easting),
        format!("{:.p$}", result.disp_closing_northing),
        first.elevation.map(|z| format!("{z:.p$}")).unwrap_or_default(),
        String::new(),
    ];
    sb.push_str(&close_row.iter().map(|s| csv_esc(s)).collect::<Vec<_>>().join(","));
    sb.push('\n');

    let mut out = vec![0xEF, 0xBB, 0xBF];
    out.extend_from_slice(sb.as_bytes());
    out
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::engine::compute_traverse;

    #[test]
    fn builds_valid_xlsx_and_csv() {
        let proj = TraverseProject::create_sample();
        let res = compute_traverse(&proj).unwrap();
        let xlsx = build_workbook_bytes(&proj, &res).unwrap();
        assert!(xlsx.starts_with(b"PK"));
        let form = EditableForm::from_calculation(&proj, &res);
        let form_xlsx = build_form_workbook_bytes(&form, Some(&res)).unwrap();
        assert!(form_xlsx.starts_with(b"PK"));
        let csv = build_csv_bytes(&res);
        assert!(csv.starts_with(&[0xEF, 0xBB, 0xBF]));
    }
}
