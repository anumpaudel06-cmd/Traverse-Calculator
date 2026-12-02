use eframe::egui;

use crate::models::{TraverseResult, TraverseType};

pub struct PlotState {
    pub zoom: f32,
    pub pan: egui::Vec2,
}

impl Default for PlotState {
    fn default() -> Self {
        Self {
            zoom: 1.0,
            pan: egui::Vec2::ZERO,
        }
    }
}

pub fn render_plot_tab(
    ui: &mut egui::Ui,
    result: &TraverseResult,
    state: &mut PlotState,
    dark_mode: bool,
) {
    let p = result.decimal_places;
    let u = result.distance_unit.abbr();
    let au = result.distance_unit.area_unit();
    let lau = result.distance_unit.large_area_unit();

    let bar_bg = if dark_mode {
        egui::Color32::from_rgb(30, 35, 44)
    } else {
        egui::Color32::from_rgb(241, 245, 249)
    };
    let canvas_bg = if dark_mode {
        egui::Color32::from_rgb(18, 22, 28)
    } else {
        egui::Color32::WHITE
    };
    let grid_col = if dark_mode {
        egui::Color32::from_rgb(45, 55, 72)
    } else {
        egui::Color32::from_rgb(226, 232, 240)
    };
    let line_col = if dark_mode {
        egui::Color32::from_rgb(100, 181, 246)
    } else {
        egui::Color32::from_rgb(13, 71, 161)
    };
    let leg_text_col = if dark_mode {
        egui::Color32::from_rgb(203, 213, 225)
    } else {
        egui::Color32::from_rgb(30, 41, 59)
    };
    let stn_text_col = if dark_mode {
        egui::Color32::from_rgb(252, 165, 165)
    } else {
        egui::Color32::from_rgb(183, 28, 28)
    };
    let axis_text_col = if dark_mode {
        egui::Color32::LIGHT_GRAY
    } else {
        egui::Color32::DARK_GRAY
    };

    egui::Frame::none()
        .fill(bar_bg)
        .inner_margin(egui::Margin::symmetric(12.0, 6.0))
        .show(ui, |ui| {
            ui.horizontal_wrapped(|ui| {
                let title_str = if result.traverse_type == TraverseType::ClosedLoop {
                    format!(
                        "Adjusted Closed Traverse Plot  |  Perimeter: {:.p$} {u}  |  Area: {:.3} {au} ({:.4} {lau})  |  Direction: {}",
                        result.total_distance,
                        result.area_sq_m,
                        result.area_hectares,
                        if result.detected_clockwise { "Clockwise" } else { "Anticlockwise" }
                    )
                } else {
                    format!(
                        "{} Traverse Plot  |  Total Distance: {:.p$} {u}  |  Closing Line: {:.4} {u} @ {}",
                        if result.traverse_type == TraverseType::Link { "Link" } else { "Open" },
                        result.total_distance,
                        result.closing_line_distance,
                        result.closing_line_bearing_dms
                    )
                };
                ui.label(egui::RichText::new(title_str).strong().size(13.0));
                ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                    if ui.button("Reset View").clicked() {
                        state.zoom = 1.0;
                        state.pan = egui::Vec2::ZERO;
                    }
                    ui.label(
                        egui::RichText::new("Scroll to zoom • Drag to pan")
                            .size(11.5)
                            .color(egui::Color32::GRAY),
                    );
                });
            });
        });

    let stns = &result.stations;
    if stns.is_empty() {
        return;
    }

    let avail = ui.available_size();
    let (rect, response) = ui.allocate_exact_size(avail, egui::Sense::drag());

    if response.dragged() {
        state.pan += response.drag_delta();
    }
    if response.hovered() {
        let scroll = ui.input(|i| i.raw_scroll_delta.y);
        if scroll.abs() > 0.0 {
            let factor = (1.0 + scroll * 0.0015).clamp(0.5, 2.0);
            state.zoom = (state.zoom * factor).clamp(0.4, 12.0);
        }
    }

    let painter = ui.painter_at(rect);
    painter.rect_filled(rect, 0.0, canvas_bg);

    let is_closed = result.traverse_type == TraverseType::ClosedLoop;
    let mut min_e = stns[0].easting_raw;
    let mut max_e = stns[0].easting_raw;
    let mut min_n = stns[0].northing_raw;
    let mut max_n = stns[0].northing_raw;
    for s in stns {
        min_e = min_e.min(s.easting_raw).min(s.next_easting_raw);
        max_e = max_e.max(s.easting_raw).max(s.next_easting_raw);
        min_n = min_n.min(s.northing_raw).min(s.next_northing_raw);
        max_n = max_n.max(s.northing_raw).max(s.next_northing_raw);
    }

    let span_e = (max_e - min_e).max(1.0);
    let span_n = (max_n - min_n).max(1.0);
    let margin = 75.0f32;
    let draw_w = (rect.width() - margin * 2.0).max(80.0);
    let draw_h = (rect.height() - margin * 2.0).max(80.0);
    let base_scale = (draw_w as f64 / span_e).min(draw_h as f64 / span_n) * state.zoom as f64;

    let offset_x = rect.left() + margin + (draw_w - (span_e * base_scale) as f32) / 2.0 + state.pan.x;
    let offset_y = rect.bottom() - margin - (draw_h - (span_n * base_scale) as f32) / 2.0 + state.pan.y;

    let to_screen = |e: f64, n: f64| -> egui::Pos2 {
        let x = offset_x + ((e - min_e) * base_scale) as f32;
        let y = offset_y - ((n - min_n) * base_scale) as f32;
        egui::pos2(x, y)
    };

    let grid_stroke = egui::Stroke::new(1.0_f32, grid_col);
    let grid_steps = 6;
    for i in 0..=grid_steps {
        let t = i as f64 / grid_steps as f64;
        let e_val = min_e + span_e * t;
        let n_val = min_n + span_n * t;
        let px = to_screen(e_val, min_n).x;
        let py = to_screen(min_e, n_val).y;

        if px >= rect.left() + 35.0 && px <= rect.right() - 20.0 {
            painter.line_segment(
                [egui::pos2(px, rect.top() + 25.0), egui::pos2(px, rect.bottom() - 28.0)],
                grid_stroke,
            );
            painter.text(
                egui::pos2(px, rect.bottom() - 14.0),
                egui::Align2::CENTER_CENTER,
                format!("E {e_val:.1}"),
                egui::FontId::proportional(10.0),
                axis_text_col,
            );
        }
        if py >= rect.top() + 25.0 && py <= rect.bottom() - 28.0 {
            painter.line_segment(
                [egui::pos2(rect.left() + 45.0, py), egui::pos2(rect.right() - 20.0, py)],
                grid_stroke,
            );
            painter.text(
                egui::pos2(rect.left() + 4.0, py),
                egui::Align2::LEFT_CENTER,
                format!("N {n_val:.1}"),
                egui::FontId::proportional(10.0),
                axis_text_col,
            );
        }
    }

    let pts: Vec<egui::Pos2> = stns
        .iter()
        .map(|s| to_screen(s.easting_raw, s.northing_raw))
        .collect();

    if is_closed && pts.len() >= 3 {
        painter.add(egui::Shape::convex_polygon(
            pts.clone(),
            egui::Color32::from_rgba_unmultiplied(25, 118, 210, 26),
            egui::Stroke::NONE,
        ));
    }

    let line_stroke = egui::Stroke::new(2.2_f32, line_col);
    for (i, s) in stns.iter().enumerate() {
        let p1 = pts[i];
        let p2 = if is_closed {
            pts[(i + 1) % stns.len()]
        } else {
            to_screen(s.next_easting_raw, s.next_northing_raw)
        };
        painter.line_segment([p1, p2], line_stroke);

        let mid = egui::pos2((p1.x + p2.x) * 0.5, (p1.y + p2.y) * 0.5);
        let angle = (p2.y - p1.y).atan2(p2.x - p1.x);
        let arrow_len = 9.0f32;
        for delta in [-0.45f32, 0.45f32] {
            let tip = egui::pos2(
                mid.x - arrow_len * (angle + delta).cos(),
                mid.y - arrow_len * (angle + delta).sin(),
            );
            painter.line_segment([mid, tip], line_stroke);
        }

        painter.text(
            egui::pos2(mid.x + 6.0, mid.y - 12.0),
            egui::Align2::LEFT_CENTER,
            format!("{}\n{:.p$} {u}", s.bearing_dms, s.distance),
            egui::FontId::proportional(10.5),
            leg_text_col,
        );
    }

    for (i, s) in stns.iter().enumerate() {
        let pt = pts[i];
        painter.circle_filled(pt, 6.0, egui::Color32::from_rgb(211, 47, 47));
        painter.circle_stroke(pt, 6.0, egui::Stroke::new(2.0_f32, egui::Color32::WHITE));
        painter.text(
            egui::pos2(pt.x + 9.0, pt.y - 14.0),
            egui::Align2::LEFT_CENTER,
            format!(
                "{} ({:.p$}, {:.p$})",
                s.station_name, s.disp_easting, s.disp_northing
            ),
            egui::FontId::proportional(11.5),
            stn_text_col,
        );
    }

    if !is_closed {
        if let Some(last) = stns.last() {
            let end_pt = to_screen(last.next_easting_raw, last.next_northing_raw);
            painter.circle_filled(end_pt, 6.0, egui::Color32::from_rgb(46, 125, 50));
            painter.circle_stroke(end_pt, 6.0, egui::Stroke::new(2.0_f32, egui::Color32::WHITE));
            painter.text(
                egui::pos2(end_pt.x + 9.0, end_pt.y - 14.0),
                egui::Align2::LEFT_CENTER,
                format!(
                    "END ({:.p$}, {:.p$})",
                    result.disp_closing_easting, result.disp_closing_northing
                ),
                egui::FontId::proportional(11.5),
                egui::Color32::from_rgb(46, 125, 50),
            );
        }
    }

    let na = egui::pos2(rect.right() - 40.0, rect.top() + 56.0);
    let na_stroke = egui::Stroke::new(2.0_f32, if dark_mode { egui::Color32::WHITE } else { egui::Color32::from_rgb(15, 23, 42) });
    painter.line_segment([egui::pos2(na.x, na.y + 20.0), egui::pos2(na.x, na.y - 18.0)], na_stroke);
    painter.line_segment([egui::pos2(na.x, na.y - 18.0), egui::pos2(na.x - 7.0, na.y - 5.0)], na_stroke);
    painter.line_segment([egui::pos2(na.x, na.y - 18.0), egui::pos2(na.x + 7.0, na.y - 5.0)], na_stroke);
    painter.text(
        egui::pos2(na.x, na.y - 28.0),
        egui::Align2::CENTER_CENTER,
        "N",
        egui::FontId::proportional(14.0),
        if dark_mode { egui::Color32::WHITE } else { egui::Color32::BLACK },
    );
}
