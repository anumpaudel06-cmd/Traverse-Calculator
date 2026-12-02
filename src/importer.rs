use std::io::{Cursor, Write};
use std::path::Path;

use calamine::{open_workbook_auto_from_rs, Data, Reader};
use zip::write::SimpleFileOptions;
use zip::{CompressionMethod, ZipWriter};

use crate::engine::{decompose_dms, parse_flexible_angle_text};
use crate::models::{AngleInputMode, StationInput};

#[derive(Debug, Clone, Default)]
pub struct ColumnMapping {
    pub has_header: bool,
    pub station_col: Option<usize>,
    pub angle_col: Option<usize>,
    pub deg_col: Option<usize>,
    pub min_col: Option<usize>,
    pub sec_col: Option<usize>,
    pub distance_col: Option<usize>,
    pub easting_col: Option<usize>,
    pub northing_col: Option<usize>,
    pub elevation_col: Option<usize>,
    pub remarks_col: Option<usize>,
}

#[derive(Debug, Clone)]
pub struct PreviewStationRow {
    pub source_row_num: usize,
    pub station_name: String,
    pub angle_raw: String,
    pub deg: String,
    pub min: String,
    pub sec: String,
    pub distance: String,
    pub easting: String,
    pub northing: String,
    pub elevation: String,
    pub remarks: String,
    pub include: bool,
    pub error: Option<String>,
}

#[derive(Debug, Clone)]
pub struct ImportSession {
    pub file_name: String,
    pub sheet_names: Vec<String>,
    pub selected_sheet: usize,
    pub all_sheets: Vec<Vec<Vec<String>>>,
    pub mapping: ColumnMapping,
    pub preview_rows: Vec<PreviewStationRow>,
    pub start_easting: String,
    pub start_northing: String,
    pub detected_decimal_mode: bool,
}

fn cell_to_string(cell: &Data) -> String {
    match cell {
        Data::Empty => String::new(),
        Data::String(s) => s.trim().to_string(),
        Data::Float(f) => {
            if (f - f.round()).abs() < 1e-10 {
                format!("{}", *f as i64)
            } else {
                format!("{f}")
            }
        }
        Data::Int(i) => i.to_string(),
        Data::Bool(b) => b.to_string(),
        Data::DateTime(dt) => format!("{dt}"),
        Data::DateTimeIso(s) | Data::DurationIso(s) => s.clone(),
        Data::Error(_) => String::new(),
    }
}

fn parse_csv_rows(raw: &str) -> Vec<Vec<String>> {
    let text = raw.strip_prefix('\u{FEFF}').unwrap_or(raw);
    let mut rows = Vec::new();
    for line in text.lines() {
        if line.trim().is_empty() {
            continue;
        }
        let mut cols = Vec::new();
        let mut cur = String::new();
        let mut in_quotes = false;
        let mut chars = line.chars().peekable();
        while let Some(c) = chars.next() {
            if c == '"' {
                if in_quotes && chars.peek() == Some(&'"') {
                    cur.push('"');
                    chars.next();
                } else {
                    in_quotes = !in_quotes;
                }
            } else if (c == ',' || c == '\t') && !in_quotes {
                cols.push(cur.trim().to_string());
                cur.clear();
            } else {
                cur.push(c);
            }
        }
        cols.push(cur.trim().to_string());
        if cols.iter().any(|c| !c.is_empty()) {
            rows.push(cols);
        }
    }
    rows
}

pub fn load_import_session_from_bytes(file_name: &str, bytes: &[u8]) -> Result<ImportSession, String> {
    let ext = Path::new(file_name)
        .extension()
        .and_then(|e| e.to_str())
        .unwrap_or("")
        .to_ascii_lowercase();

    let (sheet_names, all_sheets) = if ext == "csv" || ext == "tsv" || ext == "txt" {
        let text = String::from_utf8_lossy(bytes);
        let rows = parse_csv_rows(&text);
        if rows.is_empty() {
            return Err("CSV file contains no readable rows.".into());
        }
        (vec!["CSV".to_string()], vec![rows])
    } else {
        let cursor = Cursor::new(bytes.to_vec());
        let mut wb = open_workbook_auto_from_rs(cursor)
            .map_err(|e| format!("Unable to open spreadsheet '{file_name}': {e}"))?;
        let names = wb.sheet_names();
        if names.is_empty() {
            return Err("Workbook has no sheets.".into());
        }
        let mut sheets = Vec::with_capacity(names.len());
        for name in &names {
            let mut rows = Vec::new();
            if let Ok(range) = wb.worksheet_range(name) {
                for r in range.rows() {
                    let row_vec: Vec<String> = r.iter().map(cell_to_string).collect();
                    if row_vec.iter().any(|c| !c.is_empty()) {
                        rows.push(row_vec);
                    }
                }
            }
            sheets.push(rows);
        }
        (names, sheets)
    };

    let selected_sheet = all_sheets
        .iter()
        .position(|rows| !rows.is_empty())
        .unwrap_or(0);

    let mut session = ImportSession {
        file_name: file_name.to_string(),
        sheet_names,
        selected_sheet,
        all_sheets,
        mapping: ColumnMapping::default(),
        preview_rows: Vec::new(),
        start_easting: String::new(),
        start_northing: String::new(),
        detected_decimal_mode: false,
    };
    session.auto_detect_mapping();
    session.rebuild_preview();
    Ok(session)
}

impl ImportSession {
    pub fn current_sheet_rows(&self) -> &[Vec<String>] {
        self.all_sheets
            .get(self.selected_sheet)
            .map(|v| v.as_slice())
            .unwrap_or(&[])
    }

    pub fn max_cols(&self) -> usize {
        self.current_sheet_rows()
            .iter()
            .map(|r| r.len())
            .max()
            .unwrap_or(0)
    }

    pub fn auto_detect_mapping(&mut self) {
        let rows = self.current_sheet_rows();
        let mut map = ColumnMapping {
            has_header: false,
            ..Default::default()
        };

        if let Some(first) = rows.first() {
            let lowered: Vec<String> = first.iter().map(|s| s.to_ascii_lowercase()).collect();
            let looks_like_header = lowered.iter().any(|h| {
                h.contains("station")
                    || h.contains("stn")
                    || h.contains("point")
                    || h.contains("angle")
                    || h.contains("dist")
                    || h.contains("bearing")
                    || h.contains("easting")
                    || h.contains("northing")
                    || h.contains("deg")
            });
            map.has_header = looks_like_header;

            if looks_like_header {
                for (idx, h) in lowered.iter().enumerate() {
                    if map.station_col.is_none()
                        && (h == "station" || h == "stn" || h.contains("station") || h.contains("point"))
                    {
                        map.station_col = Some(idx);
                    } else if map.deg_col.is_none() && (h == "deg" || h.contains("degree")) {
                        map.deg_col = Some(idx);
                    } else if map.min_col.is_none() && (h == "min" || h.contains("minute")) {
                        map.min_col = Some(idx);
                    } else if map.sec_col.is_none() && (h == "sec" || h.contains("second")) {
                        map.sec_col = Some(idx);
                    } else if map.angle_col.is_none()
                        && (h.contains("angle")
                            || h.contains("bearing")
                            || h.contains("azimuth")
                            || h.contains("dms"))
                    {
                        map.angle_col = Some(idx);
                    } else if map.distance_col.is_none()
                        && (h.contains("dist") || h.contains("length") || h == "d")
                    {
                        map.distance_col = Some(idx);
                    } else if map.easting_col.is_none() && (h.contains("east") || h == "e" || h == "x") {
                        map.easting_col = Some(idx);
                    } else if map.northing_col.is_none() && (h.contains("north") || h == "n" || h == "y") {
                        map.northing_col = Some(idx);
                    } else if map.elevation_col.is_none() && (h.contains("elev") || h == "z" || h.contains("rl")) {
                        map.elevation_col = Some(idx);
                    } else if map.remarks_col.is_none() && (h.contains("remark") || h.contains("note")) {
                        map.remarks_col = Some(idx);
                    }
                }
            } else {
                let cols = self.max_cols();
                if cols >= 1 {
                    map.station_col = Some(0);
                }
                if cols >= 2 {
                    map.angle_col = Some(1);
                }
                if cols >= 3 {
                    map.distance_col = Some(2);
                }
                if cols >= 4 {
                    map.remarks_col = Some(3);
                }
            }
        }

        self.mapping = map;
    }

    pub fn rebuild_preview(&mut self) {
        let rows = self.current_sheet_rows().to_vec();
        let start_idx = if self.mapping.has_header && !rows.is_empty() {
            1
        } else {
            0
        };
        let get = |r: &[String], col: Option<usize>| -> String {
            col.and_then(|c| r.get(c))
                .map(|s| s.trim().to_string())
                .unwrap_or_default()
        };

        let mut preview = Vec::new();
        let mut any_decimal_only = false;
        self.start_easting.clear();
        self.start_northing.clear();

        for (offset, r) in rows.iter().enumerate().skip(start_idx) {
            if r.iter().all(|c| c.trim().is_empty()) {
                continue;
            }
            let station_name = get(r, self.mapping.station_col);
            let angle_raw = get(r, self.mapping.angle_col);
            let mut deg = get(r, self.mapping.deg_col);
            let mut min = get(r, self.mapping.min_col);
            let mut sec = get(r, self.mapping.sec_col);
            let distance = get(r, self.mapping.distance_col);
            let easting = get(r, self.mapping.easting_col);
            let northing = get(r, self.mapping.northing_col);
            let elevation = get(r, self.mapping.elevation_col);
            let remarks = get(r, self.mapping.remarks_col);

            if self.start_easting.is_empty() && !easting.is_empty() {
                self.start_easting = easting.clone();
            }
            if self.start_northing.is_empty() && !northing.is_empty() {
                self.start_northing = northing.clone();
            }

            if !angle_raw.is_empty() && deg.is_empty() {
                if let Ok(parsed) = parse_flexible_angle_text(&angle_raw) {
                    if angle_raw.parse::<f64>().is_ok() {
                        any_decimal_only = true;
                    }
                    let (_, d, m, s) = decompose_dms(parsed.abs(), false);
                    deg = if parsed < 0.0 {
                        format!("-{d}")
                    } else {
                        d.to_string()
                    };
                    min = m.to_string();
                    sec = format!("{s:.2}");
                }
            }

            let mut row = PreviewStationRow {
                source_row_num: offset + 1,
                station_name,
                angle_raw,
                deg,
                min,
                sec,
                distance,
                easting,
                northing,
                elevation,
                remarks,
                include: true,
                error: None,
            };
            Self::validate_preview_row(&mut row);
            if row.error.is_some() {
                row.include = false;
            }
            preview.push(row);
        }

        self.detected_decimal_mode = any_decimal_only;
        self.preview_rows = preview;
    }

    pub fn validate_preview_row(row: &mut PreviewStationRow) {
        let mut errs = Vec::new();
        if row.station_name.trim().is_empty() {
            errs.push("Missing station name");
        }

        let angle_ok = if !row.angle_raw.trim().is_empty() {
            parse_flexible_angle_text(&row.angle_raw).is_ok()
        } else if !row.deg.trim().is_empty() {
            let d_ok = row.deg.trim().parse::<i32>().is_ok();
            let m_ok = row.min.trim().is_empty() || row.min.trim().parse::<i32>().map(|m| (0..60).contains(&m)).unwrap_or(false);
            let s_ok = row.sec.trim().is_empty() || row.sec.trim().parse::<f64>().map(|s| s.is_finite() && (0.0..60.0).contains(&s)).unwrap_or(false);
            d_ok && m_ok && s_ok
        } else {
            false
        };
        if !angle_ok {
            errs.push("Invalid or missing angle");
        }

        let dist_ok = row
            .distance
            .trim()
            .parse::<f64>()
            .map(|d| d.is_finite() && d > 0.0)
            .unwrap_or(false);
        if !dist_ok {
            errs.push("Distance must be > 0");
        }

        row.error = if errs.is_empty() {
            None
        } else {
            Some(errs.join("; "))
        };
    }

    pub fn to_station_inputs(&self, only_valid: bool) -> (Vec<StationInput>, AngleInputMode) {
        let mut out = Vec::new();
        for row in &self.preview_rows {
            if only_valid && (!row.include || row.error.is_some()) {
                continue;
            }
            if !row.include {
                continue;
            }
            let (deg, min, sec, dec, refl_dir) = if !row.angle_raw.trim().is_empty() {
                match parse_flexible_angle_text(&row.angle_raw) {
                    Ok(val) => {
                        let (_, d, m, s) = decompose_dms(val.abs(), false);
                        (
                            d.to_string(),
                            m.to_string(),
                            format!("{s:.2}"),
                            format!("{val:.6}"),
                            if val < 0.0 { -1 } else { 1 },
                        )
                    }
                    Err(_) => (
                        row.deg.clone(),
                        row.min.clone(),
                        row.sec.clone(),
                        row.angle_raw.clone(),
                        1,
                    ),
                }
            } else {
                let d: i32 = row.deg.trim().parse().unwrap_or(0);
                let m: i32 = row.min.trim().parse().unwrap_or(0);
                let s: f64 = row.sec.trim().parse().unwrap_or(0.0);
                let dec_val = d.abs() as f64 + m as f64 / 60.0 + s / 3600.0;
                let signed_dec = if d < 0 { -dec_val } else { dec_val };
                (
                    d.abs().to_string(),
                    m.to_string(),
                    if row.sec.trim().is_empty() {
                        "0".to_string()
                    } else {
                        row.sec.trim().to_string()
                    },
                    format!("{signed_dec:.6}"),
                    if d < 0 { -1 } else { 1 },
                )
            };

            out.push(StationInput {
                station_name: row.station_name.trim().to_string(),
                angle_deg: deg,
                angle_min: min,
                angle_sec: sec,
                angle_decimal: dec,
                deflection_dir: refl_dir,
                distance: row.distance.trim().to_string(),
                elevation: row.elevation.trim().to_string(),
                remarks: row.remarks.trim().to_string(),
            });
        }
        let mode = if self.detected_decimal_mode {
            AngleInputMode::DecimalDegrees
        } else {
            AngleInputMode::Dms
        };
        (out, mode)
    }
}

pub fn build_template_xlsx_bytes() -> Result<Vec<u8>, String> {
    let sheet1_xml = r#"<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">
  <sheetData>
    <row r="1">
      <c r="A1" t="inlineStr"><is><t>Station</t></is></c>
      <c r="B1" t="inlineStr"><is><t>Angle (DMS or Decimal)</t></is></c>
      <c r="C1" t="inlineStr"><is><t>Distance</t></is></c>
      <c r="D1" t="inlineStr"><is><t>Easting</t></is></c>
      <c r="E1" t="inlineStr"><is><t>Northing</t></is></c>
      <c r="F1" t="inlineStr"><is><t>Elevation</t></is></c>
      <c r="G1" t="inlineStr"><is><t>Remarks</t></is></c>
    </row>
    <row r="2">
      <c r="A2" t="inlineStr"><is><t>A</t></is></c>
      <c r="B2" t="inlineStr"><is><t>97°39'25"</t></is></c>
      <c r="C2"><v>120.000</v></c>
      <c r="D2"><v>1000.000</v></c>
      <c r="E2"><v>1000.000</v></c>
      <c r="F2"><v>256.450</v></c>
      <c r="G2" t="inlineStr"><is><t>BM-1</t></is></c>
    </row>
    <row r="3">
      <c r="A3" t="inlineStr"><is><t>B</t></is></c>
      <c r="B3" t="inlineStr"><is><t>112°06'40"</t></is></c>
      <c r="C3"><v>100.000</v></c>
      <c r="D3" t="inlineStr"><is><t></t></is></c>
      <c r="E3" t="inlineStr"><is><t></t></is></c>
      <c r="F3"><v>257.120</v></c>
      <c r="G3" t="inlineStr"><is><t></t></is></c>
    </row>
    <row r="4">
      <c r="A4" t="inlineStr"><is><t>C</t></is></c>
      <c r="B4" t="inlineStr"><is><t>125°58'56"</t></is></c>
      <c r="C4"><v>115.000</v></c>
      <c r="D4" t="inlineStr"><is><t></t></is></c>
      <c r="E4" t="inlineStr"><is><t></t></is></c>
      <c r="F4" t="inlineStr"><is><t></t></is></c>
      <c r="G4" t="inlineStr"><is><t></t></is></c>
    </row>
    <row r="5">
      <c r="A5" t="inlineStr"><is><t>D</t></is></c>
      <c r="B5" t="inlineStr"><is><t>105°40'06"</t></is></c>
      <c r="C5"><v>107.730</v></c>
      <c r="D5" t="inlineStr"><is><t></t></is></c>
      <c r="E5" t="inlineStr"><is><t></t></is></c>
      <c r="F5"><v>255.890</v></c>
      <c r="G5" t="inlineStr"><is><t></t></is></c>
    </row>
    <row r="6">
      <c r="A6" t="inlineStr"><is><t>E</t></is></c>
      <c r="B6" t="inlineStr"><is><t>98°34'14"</t></is></c>
      <c r="C6"><v>108.165</v></c>
      <c r="D6" t="inlineStr"><is><t></t></is></c>
      <c r="E6" t="inlineStr"><is><t></t></is></c>
      <c r="F6"><v>256.100</v></c>
      <c r="G6" t="inlineStr"><is><t></t></is></c>
    </row>
  </sheetData>
</worksheet>"#;

    const WORKBOOK_XML: &str = r#"<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"
          xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">
  <sheets><sheet name="Traverse_Template" sheetId="1" r:id="rId1"/></sheets>
</workbook>"#;
    const WORKBOOK_RELS_XML: &str = r#"<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
  <Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/>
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
            ("xl/worksheets/sheet1.xml", sheet1_xml),
        ] {
            zip.start_file(path, opts).map_err(|e| e.to_string())?;
            zip.write_all(content.as_bytes()).map_err(|e| e.to_string())?;
        }
        zip.finish().map_err(|e| e.to_string())?;
    }
    Ok(buf.into_inner())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn template_round_trips_through_importer() {
        let bytes = build_template_xlsx_bytes().unwrap();
        let session = load_import_session_from_bytes("template.xlsx", &bytes).unwrap();
        assert_eq!(session.preview_rows.len(), 5);
        assert!(session.preview_rows.iter().all(|r| r.error.is_none()));
        let (stations, _) = session.to_station_inputs(true);
        assert_eq!(stations.len(), 5);
        assert_eq!(stations[0].station_name, "A");
        assert_eq!(stations[0].angle_deg, "97");
        assert_eq!(stations[0].angle_min, "39");
    }

    #[test]
    fn csv_import_handles_invalid_and_blank_rows() {
        let csv = "Station,Angle,Distance,Remarks\n\nA,\"97°39'25\"\"\",120.5,OK\nB,bad_angle,-5,Broken\nC,125.5,110,Dec\n";
        let session = load_import_session_from_bytes("data.csv", csv.as_bytes()).unwrap();
        assert_eq!(session.preview_rows.len(), 3);
        assert!(session.preview_rows[0].error.is_none());
        assert!(session.preview_rows[1].error.is_some());
        assert!(session.preview_rows[2].error.is_none());
        let (valid_only, _) = session.to_station_inputs(true);
        assert_eq!(valid_only.len(), 2);
    }
}
