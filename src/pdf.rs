use std::fs;
#[cfg(not(target_os = "android"))]
use std::process::Command;

use crate::models::{EditableForm, PdfOptions, PdfOrientation, PdfPageSize, TraverseResult};

fn pdf_esc(s: &str) -> String {
    // Convert common Unicode survey symbols to ASCII/WinAnsi safe equivalents for PDF Helvetica
    let mapped = s
        .replace('Δ', "d")
        .replace('Σ', "Sum ")
        .replace('ß', "B")
        .replace('β', "B")
        .replace('α', "a")
        .replace('±', "+/-")
        .replace('√', "sqrt")
        .replace('²', "^2")
        .replace('³', "^3")
        .replace('…', "...")
        .replace('→', "->")
        .replace('≈', "~=")
        .replace('×', "x");

    let mut out = String::with_capacity(mapped.len());
    for ch in mapped.chars() {
        let code = ch as u32;
        if ch == '\\' || ch == '(' || ch == ')' {
            out.push('\\');
            out.push(ch);
        } else if ch == '°' || ch == '\u{00B0}' {
            out.push_str("\\260");
        } else if (0x20..=0x7E).contains(&code) {
            out.push(ch);
        } else {
            out.push('?');
        }
    }
    out
}

fn truncate_chars(s: &str, max_chars: usize) -> String {
    let count = s.chars().count();
    if count <= max_chars {
        s.to_string()
    } else if max_chars > 2 {
        let mut t: String = s.chars().take(max_chars - 2).collect();
        t.push_str("..");
        t
    } else {
        s.chars().take(max_chars).collect()
    }
}

pub fn build_form_pdf_bytes(
    form: &EditableForm,
    result: Option<&TraverseResult>,
    opts: &PdfOptions,
) -> Vec<u8> {
    let (base_w, base_h) = match opts.page_size {
        PdfPageSize::A4 => (595.28_f64, 841.89_f64),
        PdfPageSize::A3 => (841.89_f64, 1190.55_f64),
    };
    let (page_w, page_h) = match opts.orientation {
        PdfOrientation::Portrait => (base_w, base_h),
        PdfOrientation::Landscape => (base_h, base_w),
    };

    let margin = 24.0_f64;
    let usable_w = page_w - margin * 2.0;

    // 14 standard survey form columns scaled proportionally to usable_w
    let raw_weights = [
        3.2, 6.0, 9.2, 5.5, 9.2, 9.2, 6.8, 6.5, 6.5, 6.2, 6.2, 6.8, 6.8, 7.6, 7.6, 8.5,
    ];
    let headers = [
        "S.N", "Stn", "Obs Ang", "Corr", "Adj Ang", "Bearing", "Dist", "Lat", "Dep", "cLat",
        "cDep", "AdjLat", "AdjDep", "Easting", "Northing", "Remarks",
    ];
    let weight_sum: f64 = raw_weights.iter().sum();
    let col_widths: Vec<f64> = raw_weights
        .iter()
        .map(|w| usable_w * w / weight_sum)
        .collect();

    let font_size = if opts.page_size == PdfPageSize::A3 {
        8.2
    } else if opts.orientation == PdfOrientation::Landscape {
        6.8
    } else {
        5.2
    };

    let row_h = if opts.page_size == PdfPageSize::A3 {
        18.0
    } else {
        15.0
    };
    let header_block_h = 84.0;
    let table_header_h = 20.0;
    let footer_block_h = 68.0;
    let body_top = page_h - margin - header_block_h;
    let body_bottom = margin + footer_block_h;
    let rows_per_page = ((body_top - table_header_h - body_bottom) / row_h)
        .floor()
        .max(5.0) as usize;

    let total_rows = form.rows.len().max(1);
    let page_count = (total_rows + rows_per_page - 1) / rows_per_page;

    let mut page_streams: Vec<String> = Vec::with_capacity(page_count);
    for page_idx in 0..page_count {
        let mut s = String::new();
        let title_y = page_h - margin - 14.0;

        // Title & Metadata Header
        s.push_str(&format!(
            "BT /F2 13 Tf {margin:.2} {title_y:.2} Td ({}) Tj ET\n",
            pdf_esc(&form.form_title)
        ));
        if !form.subtitle.trim().is_empty() {
            s.push_str(&format!(
                "BT /F1 8.5 Tf {margin:.2} {:.2} Td ({}) Tj ET\n",
                title_y - 14.0,
                pdf_esc(&form.subtitle)
            ));
        }

        let page_tag = format!("Page {} / {}", page_idx + 1, page_count);
        s.push_str(&format!(
            "BT /F1 8 Tf {:.2} {title_y:.2} Td ({}) Tj ET\n",
            page_w - margin - 65.0,
            pdf_esc(&page_tag)
        ));

        let meta_y1 = title_y - 30.0;
        let meta_y2 = title_y - 43.0;
        let meta_y3 = title_y - 56.0;
        s.push_str(&format!(
            "BT /F1 8 Tf {margin:.2} {meta_y1:.2} Td (Project: {}    |    Location: {}) Tj ET\n",
            pdf_esc(&form.project_name),
            pdf_esc(&form.location)
        ));
        s.push_str(&format!(
            "BT /F1 8 Tf {margin:.2} {meta_y2:.2} Td (Surveyor: {}    |    Instrument: {}    |    Date: {}) Tj ET\n",
            pdf_esc(&form.surveyor),
            pdf_esc(&form.instrument),
            pdf_esc(&form.date)
        ));

        if let Some(res) = result {
            let p = res.decimal_places;
            let unit = res.distance_unit.abbr();
            let prec_txt = if res.is_exact_closure {
                "Exact".to_string()
            } else if res.relative_precision_denom > 0.0 {
                format!("1:{:.0}", res.relative_precision_denom)
            } else {
                "N/A".to_string()
            };
            s.push_str(&format!(
                "BT /F1 7.8 Tf {margin:.2} {meta_y3:.2} Td (Total Dist: {:.p$} {unit} | Ang Misc: {:+.2}\" | Lin Misc: {:.4} {unit} | Precision: {prec_txt} | Area: {:.3} {}) Tj ET\n",
                res.total_distance,
                res.theoretical_minus_observed_sec,
                res.linear_misclosure,
                res.area_sq_m,
                res.distance_unit.area_unit(),
            ));
        }

        // Table Header Box
        let th_bottom = body_top - table_header_h;
        s.push_str("0.92 0.94 0.97 rg\n");
        s.push_str(&format!(
            "{margin:.2} {th_bottom:.2} {usable_w:.2} {table_header_h:.2} re f\n"
        ));
        s.push_str("0 0 0 rg 0.5 w\n");
        s.push_str(&format!(
            "{margin:.2} {th_bottom:.2} {usable_w:.2} {table_header_h:.2} re S\n"
        ));

        let mut x = margin;
        for (ci, h) in headers.iter().enumerate() {
            let cw = col_widths[ci];
            s.push_str(&format!(
                "{x:.2} {th_bottom:.2} m {x:.2} {body_top:.2} l S\n"
            ));
            let text_y = th_bottom + (table_header_h - font_size) * 0.5 + 1.0;
            s.push_str(&format!(
                "BT /F2 {font_size:.1} Tf {:.2} {text_y:.2} Td ({}) Tj ET\n",
                x + 2.0,
                pdf_esc(h)
            ));
            x += cw;
        }

        // Table Data Rows
        let start_row = page_idx * rows_per_page;
        let end_row = ((page_idx + 1) * rows_per_page).min(form.rows.len());
        let mut cur_top = th_bottom;

        for row in &form.rows[start_row..end_row] {
            let cur_bottom = cur_top - row_h;
            s.push_str("0.4 w 0.2 0.2 0.2 RG\n");
            s.push_str(&format!(
                "{margin:.2} {cur_bottom:.2} {usable_w:.2} {row_h:.2} re S\n"
            ));
            let vals = [
                &row.sn,
                &row.station,
                &row.observed_angle,
                &row.correction,
                &row.adjusted_angle,
                &row.bearing,
                &row.distance,
                &row.lat,
                &row.dep,
                &row.corr_lat,
                &row.corr_dep,
                &row.adj_lat,
                &row.adj_dep,
                &row.easting,
                &row.northing,
                &row.remarks,
            ];
            let mut cx = margin;
            for (ci, val) in vals.iter().enumerate() {
                let cw = col_widths[ci];
                s.push_str(&format!(
                    "{cx:.2} {cur_bottom:.2} m {cx:.2} {cur_top:.2} l S\n"
                ));
                let max_chars = ((cw - 3.0) / (font_size * 0.52)).floor().max(3.0) as usize;
                let text = truncate_chars(val, max_chars);
                let text_y = cur_bottom + (row_h - font_size) * 0.5 + 1.0;
                s.push_str("0 0 0 rg\n");
                s.push_str(&format!(
                    "BT /F1 {font_size:.1} Tf {:.2} {text_y:.2} Td ({}) Tj ET\n",
                    cx + 2.0,
                    pdf_esc(&text)
                ));
                cx += cw;
            }
            cur_top = cur_bottom;
        }

        // Footer
        let foot_y = margin + 22.0;
        s.push_str(&format!(
            "BT /F2 8.5 Tf {margin:.2} {foot_y:.2} Td ({}) Tj ET\n",
            pdf_esc(&form.footer_left)
        ));
        s.push_str(&format!(
            "BT /F2 8.5 Tf {:.2} {foot_y:.2} Td ({}) Tj ET\n",
            page_w - margin - 140.0,
            pdf_esc(&form.footer_right)
        ));

        page_streams.push(s);
    }

    // Assemble PDF objects:
    // 1: Catalog, 2: Pages, 3: Font F1 (Helvetica), 4: Font F2 (Helvetica-Bold),
    // then for each page i: (5 + 2*i) = Page, (6 + 2*i) = Contents
    let mut objects: Vec<String> = Vec::new();
    objects.push("<< /Type /Catalog /Pages 2 0 R >>".to_string());

    let kids: Vec<String> = (0..page_count).map(|i| format!("{} 0 R", 5 + 2 * i)).collect();
    objects.push(format!(
        "<< /Type /Pages /Kids [{}] /Count {} >>",
        kids.join(" "),
        page_count
    ));
    objects.push("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>".to_string());
    objects.push("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>".to_string());

    for (i, stream) in page_streams.iter().enumerate() {
        let content_obj_num = 6 + 2 * i;
        objects.push(format!(
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 {page_w:.2} {page_h:.2}] /Resources << /Font << /F1 3 0 R /F2 4 0 R >> >> /Contents {content_obj_num} 0 R >>"
        ));
        objects.push(format!(
            "<< /Length {} >>\nstream\n{stream}endstream",
            stream.len()
        ));
    }

    let mut pdf = Vec::new();
    pdf.extend_from_slice(b"%PDF-1.4\n%\xE2\xE3\xCF\xD3\n");
    let mut offsets = Vec::with_capacity(objects.len() + 1);
    offsets.push(0usize);

    for (idx, body) in objects.iter().enumerate() {
        offsets.push(pdf.len());
        let obj_str = format!("{} 0 obj\n{body}\nendobj\n", idx + 1);
        pdf.extend_from_slice(obj_str.as_bytes());
    }

    let xref_offset = pdf.len();
    pdf.extend_from_slice(format!("xref\n0 {}\n", objects.len() + 1).as_bytes());
    pdf.extend_from_slice(b"0000000000 65535 f \n");
    for off in offsets.iter().skip(1) {
        pdf.extend_from_slice(format!("{off:010} 00000 n \n").as_bytes());
    }
    pdf.extend_from_slice(
        format!(
            "trailer\n<< /Size {} /Root 1 0 R >>\nstartxref\n{xref_offset}\n%%EOF\n",
            objects.len() + 1
        )
        .as_bytes(),
    );

    pdf
}

pub fn print_pdf_bytes(bytes: &[u8]) -> Result<String, String> {
    #[cfg(target_os = "android")]
    {
        let path = std::path::PathBuf::from("/storage/emulated/0/Download/Traverse_Computation_Form_Print.pdf");
        fs::write(&path, bytes).map_err(|e| format!("Failed to write PDF for printing: {e}"))?;
        return Ok(format!(
            "Saved print-ready PDF to {}. Open it in your PDF viewer to print.",
            path.display()
        ));
    }

    #[cfg(not(target_os = "android"))]
    {
        let temp_path = std::env::temp_dir().join("traverse_computation_form_print.pdf");
        fs::write(&temp_path, bytes).map_err(|e| format!("Failed to write temp PDF: {e}"))?;

        #[cfg(target_os = "linux")]
        {
            if let Ok(out) = Command::new("lp").arg(&temp_path).output() {
                if out.status.success() {
                    return Ok("Sent Form PDF to default printer via lp.".into());
                }
            }
            if Command::new("xdg-open").arg(&temp_path).spawn().is_ok() {
                return Ok(format!(
                    "Opened Form PDF ({}) in viewer for printing.",
                    temp_path.display()
                ));
            }
        }

        #[cfg(target_os = "windows")]
        {
            if Command::new("cmd")
                .args(["/C", "start", "", &temp_path.to_string_lossy()])
                .spawn()
                .is_ok()
            {
                return Ok(format!(
                    "Opened Form PDF ({}) in default viewer for printing.",
                    temp_path.display()
                ));
            }
        }

        #[cfg(target_os = "macos")]
        {
            if let Ok(out) = Command::new("lpr").arg(&temp_path).output() {
                if out.status.success() {
                    return Ok("Sent Form PDF to default printer.".into());
                }
            }
            if Command::new("open").arg(&temp_path).spawn().is_ok() {
                return Ok(format!(
                    "Opened Form PDF ({}) in Preview for printing.",
                    temp_path.display()
                ));
            }
        }

        Ok(format!(
            "Print-ready PDF saved at {}. Open it to print.",
            temp_path.display()
        ))
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::engine::compute_traverse_advanced;
    use crate::models::TraverseProject;

    #[test]
    fn generates_valid_pdf_a4_and_a3() {
        let proj = TraverseProject::create_sample();
        let res = compute_traverse_advanced(&proj).unwrap();
        let form = EditableForm::from_calculation(&proj, &res);

        let a4_pdf = build_form_pdf_bytes(&form, Some(&res), &PdfOptions::default());
        assert!(a4_pdf.starts_with(b"%PDF-1.4"));
        assert!(a4_pdf.ends_with(b"%%EOF\n"));

        let a3_pdf = build_form_pdf_bytes(
            &form,
            Some(&res),
            &PdfOptions {
                page_size: PdfPageSize::A3,
                orientation: PdfOrientation::Portrait,
            },
        );
        assert!(a3_pdf.starts_with(b"%PDF-1.4"));
        assert!(a3_pdf.len() > 500);
    }
}
