use std::fs;
use std::path::PathBuf;

use eframe::egui;

use crate::engine::compute_traverse;
use crate::exporter::{build_csv_bytes, build_workbook_bytes};
use crate::models::{
    AdjustmentMethod, AngleType, ObsDirection, StationInput, TraverseDirection, TraverseProject,
    TraverseResult,
};
use crate::plotter::{render_plot_tab, PlotState};
use crate::steps::render_steps_tab;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum ActiveTab {
    Observations,
    CtevtForm,
    Steps,
    Plot,
}

pub struct TraverseApp {
    project: TraverseProject,
    result: Option<Result<TraverseResult, String>>,
    current_file: Option<PathBuf>,
    active_tab: ActiveTab,
    plot_state: PlotState,
    status_msg: Option<(String, bool)>,
}

impl Default for TraverseApp {
    fn default() -> Self {
        let project = TraverseProject::create_sample();
        let result = Some(compute_traverse(&project));
        Self {
            project,
            result,
            current_file: None,
            active_tab: ActiveTab::Observations,
            plot_state: PlotState::default(),
            status_msg: None,
        }
    }
}

impl TraverseApp {
    fn recompute(&mut self) {
        self.result = Some(compute_traverse(&self.project));
    }

    fn set_status(&mut self, msg: impl Into<String>, is_error: bool) {
        self.status_msg = Some((msg.into(), is_error));
    }

    fn new_blank(&mut self) {
        self.project = TraverseProject::default();
        self.result = None;
        self.current_file = None;
        self.status_msg = None;
    }

    fn load_sample(&mut self) {
        self.project = TraverseProject::create_sample();
        self.current_file = None;
        self.recompute();
        self.set_status("Loaded CTEVT sample traverse", false);
    }

    #[cfg(not(target_os = "android"))]
    fn open_project(&mut self) {
        let Some(path) = rfd::FileDialog::new()
            .set_title("Open Traverse Project")
            .add_filter("Traverse Project", &["json", "travproj"])
            .pick_file()
        else {
            return;
        };
        match fs::read_to_string(&path)
            .map_err(|e| e.to_string())
            .and_then(|raw| serde_json::from_str::<TraverseProject>(&raw).map_err(|e| e.to_string()))
        {
            Ok(loaded) => {
                self.project = loaded;
                self.current_file = Some(path);
                self.recompute();
                self.set_status("Project loaded", false);
            }
            Err(e) => self.set_status(format!("Failed to load project: {e}"), true),
        }
    }

    #[cfg(target_os = "android")]
    fn open_project(&mut self) {
        let path = PathBuf::from("/storage/emulated/0/Download/traverse_project.json");
        match fs::read_to_string(&path)
            .map_err(|e| e.to_string())
            .and_then(|raw| serde_json::from_str::<TraverseProject>(&raw).map_err(|e| e.to_string()))
        {
            Ok(loaded) => {
                self.project = loaded;
                self.current_file = Some(path);
                self.recompute();
                self.set_status("Loaded /storage/emulated/0/Download/traverse_project.json", false);
            }
            Err(e) => self.set_status(format!("Failed to open Download/traverse_project.json: {e}"), true),
        }
    }

    #[cfg(not(target_os = "android"))]
    fn save_project(&mut self) {
        let Ok(json) = serde_json::to_string_pretty(&self.project) else {
            self.set_status("Failed to serialize project", true);
            return;
        };
        let path = if let Some(p) = &self.current_file {
            p.clone()
        } else if let Some(p) = rfd::FileDialog::new()
            .set_title("Save Traverse Project")
            .set_file_name("traverse_project.json")
            .add_filter("Traverse Project", &["json", "travproj"])
            .save_file()
        {
            p
        } else {
            return;
        };

        match fs::write(&path, json.as_bytes()) {
            Ok(_) => {
                let display = path.display().to_string();
                self.current_file = Some(path);
                self.set_status(format!("Project saved to {display}"), false);
            }
            Err(e) => self.set_status(format!("Failed to save project: {e}"), true),
        }
    }

    #[cfg(target_os = "android")]
    fn save_project(&mut self) {
        let Ok(json) = serde_json::to_string_pretty(&self.project) else {
            self.set_status("Failed to serialize project", true);
            return;
        };
        let path = PathBuf::from("/storage/emulated/0/Download/traverse_project.json");
        match fs::write(&path, json.as_bytes()) {
            Ok(_) => self.set_status("Project saved to Download/traverse_project.json", false),
            Err(e) => self.set_status(format!("Failed to save project: {e}"), true),
        }
    }

    #[cfg(not(target_os = "android"))]
    fn export_excel(&mut self) {
        self.recompute();
        let Some(Ok(res)) = &self.result else {
            self.set_status("Cannot export Excel: resolve validation errors first.", true);
            return;
        };
        let bytes = match build_workbook_bytes(&self.project, res) {
            Ok(b) => b,
            Err(e) => {
                self.set_status(format!("Excel export failed: {e}"), true);
                return;
            }
        };
        let Some(path) = rfd::FileDialog::new()
            .set_title("Export CTEVT Traverse Computation Form (.xlsx)")
            .set_file_name("CTEVT_Traverse_Computation_Form.xlsx")
            .add_filter("Excel Workbook", &["xlsx"])
            .save_file()
        else {
            return;
        };
        match fs::write(&path, bytes) {
            Ok(_) => self.set_status(
                format!("CTEVT Excel Form exported to {}", path.display()),
                false,
            ),
            Err(e) => self.set_status(format!("Excel export failed: {e}"), true),
        }
    }

    #[cfg(target_os = "android")]
    fn export_excel(&mut self) {
        self.recompute();
        let Some(Ok(res)) = &self.result else {
            self.set_status("Cannot export Excel: resolve validation errors first.", true);
            return;
        };
        let bytes = match build_workbook_bytes(&self.project, res) {
            Ok(b) => b,
            Err(e) => {
                self.set_status(format!("Excel export failed: {e}"), true);
                return;
            }
        };
        let path = PathBuf::from("/storage/emulated/0/Download/CTEVT_Traverse_Computation_Form.xlsx");
        match fs::write(&path, bytes) {
            Ok(_) => self.set_status("Exported to Download/CTEVT_Traverse_Computation_Form.xlsx", false),
            Err(e) => self.set_status(format!("Excel export failed: {e}"), true),
        }
    }

    #[cfg(not(target_os = "android"))]
    fn export_csv(&mut self) {
        self.recompute();
        let Some(Ok(res)) = &self.result else {
            self.set_status("Cannot export CSV: resolve validation errors first.", true);
            return;
        };
        let bytes = build_csv_bytes(res);
        let Some(path) = rfd::FileDialog::new()
            .set_title("Export Traverse Table (.csv)")
            .set_file_name("Traverse_Computation.csv")
            .add_filter("CSV", &["csv"])
            .save_file()
        else {
            return;
        };
        match fs::write(&path, bytes) {
            Ok(_) => self.set_status(format!("CSV exported to {}", path.display()), false),
            Err(e) => self.set_status(format!("CSV export failed: {e}"), true),
        }
    }

    #[cfg(target_os = "android")]
    fn export_csv(&mut self) {
        self.recompute();
        let Some(Ok(res)) = &self.result else {
            self.set_status("Cannot export CSV: resolve validation errors first.", true);
            return;
        };
        let bytes = build_csv_bytes(res);
        let path = PathBuf::from("/storage/emulated/0/Download/Traverse_Computation.csv");
        match fs::write(&path, bytes) {
            Ok(_) => self.set_status("CSV exported to Download/Traverse_Computation.csv", false),
            Err(e) => self.set_status(format!("CSV export failed: {e}"), true),
        }
    }

    fn render_observations_tab(&mut self, ui: &mut egui::Ui) {
        egui::ScrollArea::vertical().show(ui, |ui| {
            egui::Frame::group(ui.style())
                .fill(egui::Color32::WHITE)
                .inner_margin(egui::Margin::same(12.0))
                .show(ui, |ui| {
                    ui.set_width(ui.available_width());
                    ui.heading("Initial Parameters, Conventions & Form Metadata");
                    ui.add_space(8.0);

                    egui::Grid::new("init_params_grid")
                        .num_columns(6)
                        .spacing([10.0, 8.0])
                        .show(ui, |ui| {
                            ui.label("Computed By:");
                            ui.add(egui::TextEdit::singleline(&mut self.project.computed_by).desired_width(150.0));
                            ui.label("Checked By:");
                            ui.add(egui::TextEdit::singleline(&mut self.project.checked_by).desired_width(150.0));
                            ui.label("Date:");
                            ui.add(egui::TextEdit::singleline(&mut self.project.computation_date).desired_width(120.0));
                            ui.end_row();

                            ui.label("Init Bearing Deg (°):");
                            ui.add(egui::TextEdit::singleline(&mut self.project.init_bearing_deg).desired_width(80.0));
                            ui.label("Init Bearing Min ('):");
                            ui.add(egui::TextEdit::singleline(&mut self.project.init_bearing_min).desired_width(80.0));
                            ui.label("Init Bearing Sec (\"):");
                            ui.add(egui::TextEdit::singleline(&mut self.project.init_bearing_sec).desired_width(80.0));
                            ui.end_row();

                            ui.label("Initial Easting (m):");
                            ui.add(egui::TextEdit::singleline(&mut self.project.init_easting).desired_width(110.0));
                            ui.label("Initial Northing (m):");
                            ui.add(egui::TextEdit::singleline(&mut self.project.init_northing).desired_width(110.0));
                            ui.label("Initial Elevation (Opt.):");
                            ui.add(egui::TextEdit::singleline(&mut self.project.init_elevation).desired_width(110.0));
                            ui.end_row();
                        });

                    ui.add_space(10.0);
                    ui.horizontal_wrapped(|ui| {
                        ui.label("Angle Type:");
                        egui::ComboBox::from_id_salt("angle_type")
                            .selected_text(match self.project.angle_type {
                                AngleType::Interior => "Interior Angles",
                                AngleType::Exterior => "Exterior Angles",
                                AngleType::Deflection => "Deflection Angles",
                            })
                            .show_ui(ui, |ui| {
                                ui.selectable_value(&mut self.project.angle_type, AngleType::Interior, "Interior Angles");
                                ui.selectable_value(&mut self.project.angle_type, AngleType::Exterior, "Exterior Angles");
                                ui.selectable_value(&mut self.project.angle_type, AngleType::Deflection, "Deflection Angles");
                            });

                        ui.label("Angle Obs:");
                        egui::ComboBox::from_id_salt("obs_dir")
                            .selected_text(match self.project.obs_direction {
                                ObsDirection::Clockwise => "Clockwise (Right)",
                                ObsDirection::Anticlockwise => "Anticlockwise (Left)",
                            })
                            .show_ui(ui, |ui| {
                                ui.selectable_value(&mut self.project.obs_direction, ObsDirection::Clockwise, "Clockwise (Right)");
                                ui.selectable_value(&mut self.project.obs_direction, ObsDirection::Anticlockwise, "Anticlockwise (Left)");
                            });

                        ui.label("Traverse Dir:");
                        egui::ComboBox::from_id_salt("trav_dir")
                            .selected_text(match self.project.traverse_direction {
                                TraverseDirection::Clockwise => "Clockwise Traverse",
                                TraverseDirection::Anticlockwise => "Anticlockwise Traverse",
                            })
                            .show_ui(ui, |ui| {
                                ui.selectable_value(&mut self.project.traverse_direction, TraverseDirection::Clockwise, "Clockwise Traverse");
                                ui.selectable_value(&mut self.project.traverse_direction, TraverseDirection::Anticlockwise, "Anticlockwise Traverse");
                            });

                        ui.label("Rule:");
                        egui::ComboBox::from_id_salt("adj_method")
                            .selected_text(match self.project.adjustment_method {
                                AdjustmentMethod::Bowditch => "Bowditch Rule",
                                AdjustmentMethod::Transit => "Transit Rule",
                            })
                            .show_ui(ui, |ui| {
                                ui.selectable_value(&mut self.project.adjustment_method, AdjustmentMethod::Bowditch, "Bowditch Rule");
                                ui.selectable_value(&mut self.project.adjustment_method, AdjustmentMethod::Transit, "Transit Rule");
                            });

                        ui.label("Decimals:");
                        egui::ComboBox::from_id_salt("decimals")
                            .selected_text(format!("{} Decimals", self.project.decimal_places))
                            .show_ui(ui, |ui| {
                                for d in 3..=6 {
                                    ui.selectable_value(&mut self.project.decimal_places, d, format!("{d} Decimals"));
                                }
                            });

                        ui.label("Max Ang. Err (\"):");
                        ui.add(egui::TextEdit::singleline(&mut self.project.max_angular_misclosure_sec).desired_width(60.0));

                        ui.label("Min Prec (1:X):");
                        ui.add(egui::TextEdit::singleline(&mut self.project.min_relative_precision).desired_width(65.0));
                    });
                });

            ui.add_space(10.0);

            egui::Frame::group(ui.style())
                .fill(egui::Color32::WHITE)
                .inner_margin(egui::Margin::same(12.0))
                .show(ui, |ui| {
                    ui.set_width(ui.available_width());
                    ui.horizontal_wrapped(|ui| {
                        ui.heading("Station Observations (Degrees, Minutes, Seconds)");
                        ui.add_space(12.0);
                        if ui.button("+ Add Station").clicked() {
                            self.project.stations.push(StationInput::default());
                        }
                        if ui
                            .add(
                                egui::Button::new(
                                    egui::RichText::new("▶ Compute Traverse").color(egui::Color32::WHITE),
                                )
                                .fill(egui::Color32::from_rgb(13, 71, 161)),
                            )
                            .clicked()
                        {
                            self.recompute();
                        }
                        if ui
                            .add(
                                egui::Button::new(
                                    egui::RichText::new("Export CTEVT Excel").color(egui::Color32::WHITE),
                                )
                                .fill(egui::Color32::from_rgb(46, 125, 50)),
                            )
                            .clicked()
                        {
                            self.export_excel();
                        }
                    });

                    ui.add_space(8.0);
                    let is_deflection = self.project.angle_type == AngleType::Deflection;
                    let mut remove_idx: Option<usize> = None;
                    let can_remove = self.project.stations.len() > 3;

                    egui::ScrollArea::horizontal().show(ui, |ui| {
                        egui::Grid::new("stations_table")
                            .striped(true)
                            .spacing([8.0, 6.0])
                            .show(ui, |ui| {
                                ui.strong("S.N");
                                ui.strong("Station");
                                ui.strong("Deg (°)");
                                ui.strong("Min (')");
                                ui.strong("Sec (\")");
                                if is_deflection {
                                    ui.strong("Dir (R/L)");
                                }
                                ui.strong("Distance (m)");
                                ui.strong("Elevation (Opt.)");
                                ui.strong("Remarks (Opt.)");
                                ui.strong("");
                                ui.end_row();

                                for (i, st) in self.project.stations.iter_mut().enumerate() {
                                    ui.label(format!("{}", i + 1));
                                    ui.add(egui::TextEdit::singleline(&mut st.station_name).desired_width(70.0));
                                    ui.add(egui::TextEdit::singleline(&mut st.angle_deg).desired_width(55.0));
                                    ui.add(egui::TextEdit::singleline(&mut st.angle_min).desired_width(50.0));
                                    ui.add(egui::TextEdit::singleline(&mut st.angle_sec).desired_width(65.0));
                                    if is_deflection {
                                        egui::ComboBox::from_id_salt(format!("defl_{i}"))
                                            .selected_text(if st.deflection_dir >= 0 { "R (+)" } else { "L (-)" })
                                            .width(60.0)
                                            .show_ui(ui, |ui| {
                                                ui.selectable_value(&mut st.deflection_dir, 1, "R (+)");
                                                ui.selectable_value(&mut st.deflection_dir, -1, "L (-)");
                                            });
                                    }
                                    ui.add(egui::TextEdit::singleline(&mut st.distance).desired_width(85.0));
                                    ui.add(egui::TextEdit::singleline(&mut st.elevation).desired_width(85.0));
                                    ui.add(egui::TextEdit::singleline(&mut st.remarks).desired_width(130.0));
                                    if ui.add_enabled(can_remove, egui::Button::new("🗑")).clicked() {
                                        remove_idx = Some(i);
                                    }
                                    ui.end_row();
                                }
                            });
                    });

                    if let Some(idx) = remove_idx {
                        self.project.stations.remove(idx);
                    }
                });

            if let Some(Ok(res)) = &self.result {
                ui.add_space(10.0);
                let p = res.decimal_places;
                egui::Frame::group(ui.style())
                    .fill(egui::Color32::from_rgb(232, 245, 233))
                    .inner_margin(egui::Margin::same(12.0))
                    .show(ui, |ui| {
                        ui.set_width(ui.available_width());
                        ui.horizontal_wrapped(|ui| {
                            let metrics = [
                                ("Angular Misclosure", format!("{:.2}\"", res.angular_misclosure_sec)),
                                ("Total Distance", format!("{:.p$} m", res.total_distance)),
                                ("Linear Misclosure", format!("{:.4} m", res.linear_misclosure)),
                                (
                                    "Relative Precision",
                                    if res.is_exact_closure {
                                        "Exact".to_string()
                                    } else {
                                        format!("1 : {:.0}", res.relative_precision_denom)
                                    },
                                ),
                                ("Σ Corrected ΔE", format!("{:.p$} m", res.sum_disp_adj_delta_e)),
                                ("Σ Corrected ΔN", format!("{:.p$} m", res.sum_disp_adj_delta_n)),
                                ("Area (m²)", format!("{:.3} m²", res.area_sq_m)),
                                ("Area (ha)", format!("{:.5} ha", res.area_hectares)),
                            ];
                            for (label, val) in metrics {
                                ui.vertical(|ui| {
                                    ui.label(egui::RichText::new(label).size(11.0).color(egui::Color32::DARK_GRAY));
                                    ui.label(egui::RichText::new(val).strong().size(13.5));
                                });
                                ui.add_space(16.0);
                            }
                        });
                    });
            }
        });
    }

    fn render_ctevt_form_tab(&self, ui: &mut egui::Ui, res: &TraverseResult) {
        let p = res.decimal_places;
        let fmt_signed = |v: f64| {
            if v >= 0.0 {
                format!("+{v:.p$}")
            } else {
                format!("{v:.p$}")
            }
        };

        egui::ScrollArea::both().show(ui, |ui| {
            egui::Frame::group(ui.style())
                .fill(egui::Color32::WHITE)
                .inner_margin(egui::Margin::same(16.0))
                .show(ui, |ui| {
                    ui.with_layout(egui::Layout::right_to_left(egui::Align::TOP), |ui| {
                        ui.label(egui::RichText::new("For Academic Purpose Only").italics().size(11.0));
                    });
                    ui.vertical_centered(|ui| {
                        ui.label(egui::RichText::new("Council for Technical Education and Vocational Training (CTEVT)").strong().size(15.0));
                        ui.label(egui::RichText::new("NARAYANI POLYTECHNIC INSTITUTE").strong().size(18.0));
                        ui.label(egui::RichText::new("Bharatpur-10,Chitwan").strong().size(13.0));
                        ui.label(egui::RichText::new("Traverse Computation Form").strong().size(14.0));
                    });
                    ui.add_space(8.0);
                    ui.horizontal(|ui| {
                        let comp = if self.project.computed_by.trim().is_empty() {
                            "Computed By:..................................................".to_string()
                        } else {
                            format!("Computed By: {}", self.project.computed_by.trim())
                        };
                        let dt = if self.project.computation_date.trim().is_empty() {
                            "Date:................................".to_string()
                        } else {
                            format!("Date: {}", self.project.computation_date.trim())
                        };
                        ui.label(egui::RichText::new(comp).strong());
                        ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                            ui.label(egui::RichText::new(dt).strong());
                        });
                    });
                    ui.add_space(10.0);

                    egui::Grid::new("ctevt_form_table")
                        .striped(true)
                        .spacing([12.0, 6.0])
                        .show(ui, |ui| {
                            for h in [
                                "S.N",
                                "STATION",
                                "CORRECTED\nANGLES (DMS)",
                                "LINE",
                                "BEARING (ß)\n(DMS)",
                                "DISTANCE (d)\nIN METER",
                                "ΔE=dSinß\n(m)",
                                "Corrected ΔE\n(m)",
                                "ΔN=dCosß\n(m)",
                                "Corrected ΔN\n(m)",
                                "Easting",
                                "Northing",
                                "Elevation\n(z)",
                            ] {
                                ui.strong(h);
                            }
                            ui.end_row();

                            for s in &res.stations {
                                ui.label(format!("{}", s.index + 1));
                                ui.label(&s.station_name);
                                ui.label(&s.corr_angle_dms);
                                ui.label(&s.line_name);
                                ui.label(&s.bearing_dms);
                                ui.label(format!("{:.p$}", s.distance));
                                ui.label(fmt_signed(s.delta_e_raw));
                                ui.label(fmt_signed(s.disp_adj_delta_e));
                                ui.label(fmt_signed(s.delta_n_raw));
                                ui.label(fmt_signed(s.disp_adj_delta_n));
                                ui.label(format!("{:.p$}", s.disp_easting));
                                ui.label(format!("{:.p$}", s.disp_northing));
                                ui.label(s.elevation.map(|z| format!("{z:.p$}")).unwrap_or_default());
                                ui.end_row();
                            }

                            let first = &res.stations[0];
                            ui.label(format!("{}", res.stations.len() + 1));
                            ui.label(&first.station_name);
                            for _ in 0..8 {
                                ui.label("");
                            }
                            ui.label(format!("{:.p$}", res.disp_closing_easting));
                            ui.label(format!("{:.p$}", res.disp_closing_northing));
                            ui.label(first.elevation.map(|z| format!("{z:.p$}")).unwrap_or_default());
                            ui.end_row();
                        });

                    ui.add_space(16.0);
                    ui.horizontal(|ui| {
                        let chk = if self.project.checked_by.trim().is_empty() {
                            "Checked By: ".to_string()
                        } else {
                            format!("Checked By: {}", self.project.checked_by.trim())
                        };
                        ui.label(egui::RichText::new(chk).strong());
                        ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                            ui.label(egui::RichText::new("Signature:").strong());
                        });
                    });
                });
        });
    }
}

impl eframe::App for TraverseApp {
    fn update(&mut self, ctx: &egui::Context, _frame: &mut eframe::Frame) {
        egui::TopBottomPanel::top("top_bar").show(ctx, |ui| {
            ui.add_space(4.0);
            ui.horizontal_wrapped(|ui| {
                ui.label(
                    egui::RichText::new("CTEVT Traverse Computation (Rust)")
                        .strong()
                        .size(16.0)
                        .color(egui::Color32::from_rgb(13, 71, 161)),
                );
                ui.separator();
                if ui.button("New").clicked() {
                    self.new_blank();
                }
                if ui.button("Open").clicked() {
                    self.open_project();
                }
                if ui.button("Save").clicked() {
                    self.save_project();
                }
                if ui.button("Sample").clicked() {
                    self.load_sample();
                }
                if ui.button("Export Excel (.xlsx)").clicked() {
                    self.export_excel();
                }
                if ui.button("Export CSV").clicked() {
                    self.export_csv();
                }
            });
            ui.separator();
            ui.horizontal(|ui| {
                ui.selectable_value(&mut self.active_tab, ActiveTab::Observations, "1. Observations");
                ui.selectable_value(&mut self.active_tab, ActiveTab::CtevtForm, "2. CTEVT Form");
                ui.selectable_value(&mut self.active_tab, ActiveTab::Steps, "3. 18 Steps");
                ui.selectable_value(&mut self.active_tab, ActiveTab::Plot, "4. Plot");
            });
            ui.add_space(2.0);
        });

        egui::CentralPanel::default().show(ctx, |ui| {
            let mut clear_status = false;
            if let Some((msg, is_err)) = &self.status_msg {
                let bg = if *is_err {
                    egui::Color32::from_rgb(183, 28, 28)
                } else {
                    egui::Color32::from_rgb(46, 125, 50)
                };
                egui::Frame::none()
                    .fill(bg)
                    .inner_margin(egui::Margin::symmetric(10.0, 5.0))
                    .show(ui, |ui| {
                        ui.horizontal(|ui| {
                            ui.label(egui::RichText::new(msg).color(egui::Color32::WHITE));
                            ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                                if ui.small_button("✕").clicked() {
                                    clear_status = true;
                                }
                            });
                        });
                    });
            }
            if clear_status {
                self.status_msg = None;
            }

            if let Some(Err(err)) = &self.result {
                egui::Frame::none()
                    .fill(egui::Color32::from_rgb(198, 40, 40))
                    .inner_margin(egui::Margin::symmetric(10.0, 6.0))
                    .show(ui, |ui| {
                        ui.set_width(ui.available_width());
                        ui.label(
                            egui::RichText::new(format!("Validation Error: {err}"))
                                .color(egui::Color32::WHITE)
                                .strong(),
                        );
                    });
            } else if let Some(Ok(res)) = &self.result {
                if !res.warning_message.is_empty() {
                    egui::Frame::none()
                        .fill(egui::Color32::from_rgb(230, 81, 0))
                        .inner_margin(egui::Margin::symmetric(10.0, 6.0))
                        .show(ui, |ui| {
                            ui.set_width(ui.available_width());
                            ui.label(
                                egui::RichText::new(&res.warning_message)
                                    .color(egui::Color32::WHITE)
                                    .strong(),
                            );
                        });
                }
            }

            ui.add_space(6.0);

            match self.active_tab {
                ActiveTab::Observations => self.render_observations_tab(ui),
                ActiveTab::CtevtForm => {
                    if let Some(Ok(res)) = &self.result {
                        self.render_ctevt_form_tab(ui, res);
                    } else {
                        ui.centered_and_justified(|ui| {
                            ui.label("Compute a valid traverse to inspect the CTEVT Form.");
                        });
                    }
                }
                ActiveTab::Steps => {
                    if let Some(Ok(res)) = &self.result {
                        render_steps_tab(ui, res);
                    } else {
                        ui.centered_and_justified(|ui| {
                            ui.label("Compute a valid traverse to view the 18 numerical steps.");
                        });
                    }
                }
                ActiveTab::Plot => {
                    if let Some(Ok(res)) = &self.result {
                        render_plot_tab(ui, res, &mut self.plot_state);
                    } else {
                        ui.centered_and_justified(|ui| {
                            ui.label("Compute a valid traverse to view the adjusted plot.");
                        });
                    }
                }
            }
        });
    }
}
