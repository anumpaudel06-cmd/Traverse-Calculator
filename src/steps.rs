use eframe::egui;

use crate::engine::format_dms;
use crate::models::{AdjustmentMethod, AngleType, ObsDirection, TraverseDirection, TraverseResult};

fn fs(v: f64, decimals: usize) -> String {
    if v >= 0.0 {
        format!("+{v:.decimals$}")
    } else {
        format!("{v:.decimals$}")
    }
}

fn step_card(ui: &mut egui::Ui, num: usize, title: &str, lines: &[String]) {
    egui::Frame::group(ui.style())
        .fill(egui::Color32::WHITE)
        .inner_margin(egui::Margin::same(12.0))
        .show(ui, |ui| {
            ui.set_width(ui.available_width());
            ui.label(
                egui::RichText::new(format!("{num}. {title}"))
                    .strong()
                    .size(15.0)
                    .color(egui::Color32::from_rgb(13, 71, 161)),
            );
            ui.separator();
            for l in lines {
                ui.add(
                    egui::Label::new(
                        egui::RichText::new(l)
                            .monospace()
                            .size(12.5),
                    )
                    .selectable(true),
                );
            }
        });
    ui.add_space(8.0);
}

pub fn render_steps_tab(ui: &mut egui::Ui, result: &TraverseResult) {
    let stns = &result.stations;
    let n = stns.len();
    let p = result.decimal_places;
    let is_bowditch = result.adjustment_method == AdjustmentMethod::Bowditch;
    let is_defl = result.angle_type == AngleType::Deflection;

    let dms = |deg: f64, wrap: bool| format_dms(deg, wrap, !wrap && is_defl);

    let obs_terms: String = stns
        .iter()
        .map(|s| format!("{}: {}", s.station_name, dms(s.obs_angle_deg, false)))
        .collect::<Vec<_>>()
        .join(" + ");
    let step1 = vec![
        format!("Observed Angles: {obs_terms}"),
        format!(
            "Σ Observed Angles = {} ({:.6}°)",
            dms(result.sum_obs_angles_deg, false),
            result.sum_obs_angles_deg
        ),
    ];

    let theo_formula = match result.angle_type {
        AngleType::Interior => format!(
            "(N - 2) × 180° = ({n} - 2) × 180° = {:.2}°",
            result.theoretical_angle_sum_deg
        ),
        AngleType::Exterior => format!(
            "(N + 2) × 180° = ({n} + 2) × 180° = {:.2}°",
            result.theoretical_angle_sum_deg
        ),
        AngleType::Deflection => {
            if result.traverse_direction == TraverseDirection::Clockwise {
                "+360° 00' 00.00\" (Clockwise)".to_string()
            } else {
                "-360° 00' 00.00\" (Anticlockwise)".to_string()
            }
        }
    };
    let step2 = vec![
        format!("Theoretical Sum = {theo_formula}"),
        format!(
            "Angular Misclosure (e_α) = {} - {}",
            dms(result.sum_obs_angles_deg, false),
            dms(result.theoretical_angle_sum_deg, false)
        ),
        format!(
            "e_α = {} ({}\")",
            dms(result.angular_misclosure_deg, false),
            fs(result.angular_misclosure_sec, 2)
        ),
    ];

    let step3 = vec![
        format!(
            "c_α = -e_α / N = -({}\") / {n} = {}\" per station",
            fs(result.angular_misclosure_sec, 2),
            fs(-result.angular_misclosure_sec / n as f64, 3)
        ),
        format!("c_α (DMS) = {}", dms(result.angle_correction_per_stn_deg, false)),
    ];

    let mut step4: Vec<String> = stns
        .iter()
        .map(|s| {
            format!(
                "{:<8}: {} + ({}) = {}",
                s.station_name,
                dms(s.obs_angle_deg, false),
                dms(s.angle_correction_deg, false),
                s.corr_angle_dms
            )
        })
        .collect();
    step4.push(format!(
        "Check Σ Corrected Angles = {} (Exact Theoretical = {})",
        dms(result.sum_corr_angles_deg, false),
        dms(result.theoretical_angle_sum_deg, false)
    ));

    let step5 = vec![format!(
        "Line {}: β₁ = {} ({:.6}°)",
        stns[0].line_name, result.init_bearing_dms, result.init_bearing_deg
    )];

    let mut step6 = Vec::new();
    for i in 1..n {
        let prev = &stns[i - 1];
        let cur = &stns[i];
        if result.angle_type == AngleType::Deflection {
            step6.push(format!(
                "Line {:<10}: {} + ({}) → {}",
                cur.line_name, prev.bearing_dms, cur.corr_angle_dms, cur.bearing_dms
            ));
        } else {
            let op = if result.obs_direction == ObsDirection::Clockwise {
                "+"
            } else {
                "-"
            };
            step6.push(format!(
                "Line {:<10}: ({} + 180°) {op} {} → {}",
                cur.line_name, prev.bearing_dms, cur.corr_angle_dms, cur.bearing_dms
            ));
        }
    }
    step6.push(format!(
        "Bearing Closure Check ({}): {} (Error = {:.4}\")",
        stns[0].line_name,
        result.closing_bearing_dms,
        result.bearing_closure_err_deg * 3600.0
    ));

    let step7: Vec<String> = stns
        .iter()
        .map(|s| {
            format!(
                "Line {:<10}: ΔN = {:.p$} × cos({}) = {} m (disp: {} m)",
                s.line_name,
                s.distance,
                s.bearing_dms,
                fs(s.delta_n_raw, 6),
                fs(s.delta_n_raw, p)
            )
        })
        .collect();

    let step8: Vec<String> = stns
        .iter()
        .map(|s| {
            format!(
                "Line {:<10}: ΔE = {:.p$} × sin({}) = {} m (disp: {} m)",
                s.line_name,
                s.distance,
                s.bearing_dms,
                fs(s.delta_e_raw, 6),
                fs(s.delta_e_raw, p)
            )
        })
        .collect();

    let step9 = vec![format!(
        "ΣΔN = {} m  |  Σ|ΔN| = {:.6} m",
        fs(result.sum_delta_n, 6),
        result.sum_abs_delta_n
    )];

    let step10 = vec![
        format!(
            "ΣΔE = {} m  |  Σ|ΔE| = {:.6} m",
            fs(result.sum_delta_e, 6),
            result.sum_abs_delta_e
        ),
        format!("Σd (Total Perimeter) = {:.p$} m", result.total_distance),
    ];

    let step11 = vec![format!(
        "e_L = √((ΣΔE)² + (ΣΔN)²) = √(({})² + ({})²) = {:.6} m",
        fs(result.sum_delta_e, 6),
        fs(result.sum_delta_n, 6),
        result.linear_misclosure
    )];

    let step12 = vec![if result.is_exact_closure {
        "Relative Precision = Exact Closure (e_L = 0.000000 m)".to_string()
    } else {
        format!(
            "Relative Precision = 1 : (Σd / e_L) = 1 : ({:.p$} / {:.6}) = 1 : {:.0}",
            result.total_distance, result.linear_misclosure, result.relative_precision_denom
        )
    }];

    let mut step13 = vec![format!(
        "Method: {}",
        if is_bowditch {
            "Bowditch (Compass) Rule"
        } else {
            "Transit Rule"
        }
    )];
    for s in stns {
        if is_bowditch {
            step13.push(format!(
                "Line {:<8}: C(ΔE) = -({}) × ({:.p$} / {:.p$}) = {} m | C(ΔN) = -({}) × ({:.p$} / {:.p$}) = {} m",
                s.line_name,
                fs(result.sum_delta_e, 6),
                s.distance,
                result.total_distance,
                fs(s.corr_e_raw, 6),
                fs(result.sum_delta_n, 6),
                s.distance,
                result.total_distance,
                fs(s.corr_n_raw, 6)
            ));
        } else {
            step13.push(format!(
                "Line {:<8}: C(ΔE) = -({}) × ({:.6} / {:.6}) = {} m | C(ΔN) = -({}) × ({:.6} / {:.6}) = {} m",
                s.line_name,
                fs(result.sum_delta_e, 6),
                s.delta_e_raw.abs(),
                result.sum_abs_delta_e,
                fs(s.corr_e_raw, 6),
                fs(result.sum_delta_n, 6),
                s.delta_n_raw.abs(),
                result.sum_abs_delta_n,
                fs(s.corr_n_raw, 6)
            ));
        }
    }
    step13.push(format!(
        "Check: ΣC(ΔE) = {} m  |  ΣC(ΔN) = {} m",
        fs(result.sum_corr_e_raw, 6),
        fs(result.sum_corr_n_raw, 6)
    ));

    let mut step14: Vec<String> = stns
        .iter()
        .map(|s| {
            format!(
                "Line {:<8}: Unrounded = {} + ({}) = {} m | Round Bal. = {} m → Displayed = {} m",
                s.line_name,
                fs(s.delta_n_raw, 6),
                fs(s.corr_n_raw, 6),
                fs(s.adj_delta_n_raw, 6),
                fs(s.rounding_adj_n, p),
                fs(s.disp_adj_delta_n, p)
            )
        })
        .collect();
    step14.push(format!(
        "Σ Corrected ΔN (Unrounded) = {} m",
        fs(result.sum_adj_delta_n_raw, 6)
    ));
    step14.push(format!(
        "Σ Rounding Balance (ΔN)    = {} m",
        fs(result.total_rounding_adj_n, p)
    ));
    step14.push(format!(
        "Σ Corrected ΔN (Displayed) = {:.p$} m  [EXACT CLOSURE]",
        result.sum_disp_adj_delta_n
    ));

    let mut step15: Vec<String> = stns
        .iter()
        .map(|s| {
            format!(
                "Line {:<8}: Unrounded = {} + ({}) = {} m | Round Bal. = {} m → Displayed = {} m",
                s.line_name,
                fs(s.delta_e_raw, 6),
                fs(s.corr_e_raw, 6),
                fs(s.adj_delta_e_raw, 6),
                fs(s.rounding_adj_e, p),
                fs(s.disp_adj_delta_e, p)
            )
        })
        .collect();
    step15.push(format!(
        "Σ Corrected ΔE (Unrounded) = {} m",
        fs(result.sum_adj_delta_e_raw, 6)
    ));
    step15.push(format!(
        "Σ Rounding Balance (ΔE)    = {} m",
        fs(result.total_rounding_adj_e, p)
    ));
    step15.push(format!(
        "Σ Corrected ΔE (Displayed) = {:.p$} m  [EXACT CLOSURE]",
        result.sum_disp_adj_delta_e
    ));

    let mut step16 = vec![format!(
        "Start {}: E = {:.p$}, N = {:.p$}{}",
        stns[0].station_name,
        stns[0].disp_easting,
        stns[0].disp_northing,
        stns[0]
            .elevation
            .map(|z| format!(", Z = {z:.p$}"))
            .unwrap_or_default()
    )];
    for i in 0..n {
        let cur = &stns[i];
        let next_name = &stns[(i + 1) % n].station_name;
        step16.push(format!(
            "{} → {:<6}: E = {:.p$} + ({}) = {:.p$} | N = {:.p$} + ({}) = {:.p$}",
            cur.station_name,
            next_name,
            cur.disp_easting,
            fs(cur.disp_adj_delta_e, p),
            cur.disp_next_easting,
            cur.disp_northing,
            fs(cur.disp_adj_delta_n, p),
            cur.disp_next_northing
        ));
    }

    let step17 = vec![
        format!(
            "Initial {} : E = {:.p$} m, N = {:.p$} m",
            stns[0].station_name, stns[0].disp_easting, stns[0].disp_northing
        ),
        format!(
            "Closing {} : E = {:.p$} m, N = {:.p$} m",
            stns[0].station_name, result.disp_closing_easting, result.disp_closing_northing
        ),
        format!(
            "Closure Error : ΔE_close = {:.p$} m, ΔN_close = {:.p$} m",
            result.coord_closure_err_e, result.coord_closure_err_n
        ),
        format!(
            "Internal Raw Closure: E = {:.6} m, N = {:.6} m",
            result.closing_easting_raw, result.closing_northing_raw
        ),
    ];

    let mut step18: Vec<String> = (0..n)
        .map(|i| {
            let next_name = &stns[(i + 1) % n].station_name;
            format!(
                "Edge {:<8}: E_{}×N_{next_name} = {:.4} | N_{}×E_{next_name} = {:.4} | Diff = {}",
                stns[i].line_name,
                stns[i].station_name,
                stns[i].area_term_en,
                stns[i].station_name,
                stns[i].area_term_ne,
                fs(stns[i].area_term_en - stns[i].area_term_ne, 4)
            )
        })
        .collect();
    step18.push(format!("Σ(E_i × N_{{i+1}}) = {:.4}", result.sum_area_en));
    step18.push(format!("Σ(N_i × E_{{i+1}}) = {:.4}", result.sum_area_ne));
    step18.push(format!(
        "2A_signed = {:.4} - {:.4} = {} m²",
        result.sum_area_en,
        result.sum_area_ne,
        fs(result.signed_double_area, 4)
    ));
    step18.push(format!(
        "Area = 1/2 × |{}| = {:.4} m²",
        fs(result.signed_double_area, 4),
        result.area_sq_m
    ));
    step18.push(format!(
        "Area (Hectares) = {:.4} / 10000 = {:.6} ha",
        result.area_sq_m, result.area_hectares
    ));

    egui::ScrollArea::vertical().show(ui, |ui| {
        step_card(ui, 1, "Angular Sum", &step1);
        step_card(ui, 2, "Angular Misclosure", &step2);
        step_card(ui, 3, "Angular Correction", &step3);
        step_card(ui, 4, "Corrected Angles", &step4);
        step_card(ui, 5, "Initial Bearing", &step5);
        step_card(ui, 6, "Remaining Bearings & Bearing Closure Check", &step6);
        step_card(ui, 7, "Latitude (ΔN = d × cos β)", &step7);
        step_card(ui, 8, "Departure (ΔE = d × sin β)", &step8);
        step_card(ui, 9, "Total Latitude", &step9);
        step_card(ui, 10, "Total Departure & Total Distance", &step10);
        step_card(ui, 11, "Linear Misclosure", &step11);
        step_card(ui, 12, "Relative Precision", &step12);
        step_card(ui, 13, "Bowditch / Transit Corrections", &step13);
        step_card(ui, 14, "Adjusted Latitude & Controlled Rounding Balance", &step14);
        step_card(ui, 15, "Adjusted Departure & Controlled Rounding Balance", &step15);
        step_card(ui, 16, "Consecutive Coordinates", &step16);
        step_card(ui, 17, "Final Closure", &step17);
        step_card(ui, 18, "Area Calculation (Coordinate Method)", &step18);
    });
}
