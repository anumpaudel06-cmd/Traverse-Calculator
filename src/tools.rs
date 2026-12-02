use eframe::egui;

use crate::engine::convert_bearing;
use crate::importer::ImportSession;
use crate::models::{
    AppVersion, EditableForm, EditableFormRow, HistoryEntry, PdfOptions, PdfOrientation,
    PdfPageSize, SelfCheckItem, SelfCheckStatus, TraverseProject, TraverseResult,
};

pub fn render_self_check_panel(
    ui: &mut egui::Ui,
    result: &Result<TraverseResult, String>,
    dark_mode: bool,
) {
    let card_bg = if dark_mode {
        egui::Color32::from_rgb(30, 35, 44)
    } else {
        egui::Color32::from_rgb(248, 250, 252)
    };

    egui::Frame::group(ui.style())
        .fill(card_bg)
        .inner_margin(egui::Margin::same(10.0))
        .show(ui, |ui| {
            ui.set_width(ui.available_width());
            ui.horizontal(|ui| {
                ui.strong("Global Accuracy & Self-Check Panel");
                if let Ok(res) = result {
                    let any_fail = res.self_checks.iter().any(|c| c.status == SelfCheckStatus::Fail);
                    let any_warn = res.self_checks.iter().any(|c| c.status == SelfCheckStatus::Warn);
                    let (badge, color) = if any_fail {
                        ("FAIL", egui::Color32::from_rgb(198, 40, 40))
                    } else if any_warn {
                        ("PASS WITH WARNINGS", egui::Color32::from_rgb(230, 81, 0))
                    } else {
                        ("ALL CHECKS PASS", egui::Color32::from_rgb(46, 125, 50))
                    };
                    ui.add_space(8.0);
                    egui::Frame::none()
                        .fill(color)
                        .rounding(4.0)
                        .inner_margin(egui::Margin::symmetric(8.0, 2.0))
                        .show(ui, |ui| {
                            ui.label(egui::RichText::new(badge).color(egui::Color32::WHITE).strong().size(11.5));
                        });
                }
            });
            ui.add_space(4.0);
            match result {
                Err(err) => {
                    check_row_ui(
                        ui,
                        &SelfCheckItem {
                            label: "Input / Computation Check".into(),
                            status: SelfCheckStatus::Fail,
                            detail: err.clone(),
                        },
                    );
                }
                Ok(res) => {
                    for item in &res.self_checks {
                        check_row_ui(ui, item);
                    }
                }
            }
        });
}

fn check_row_ui(ui: &mut egui::Ui, item: &SelfCheckItem) {
    let (badge, color) = match item.status {
        SelfCheckStatus::Pass => ("PASS", egui::Color32::from_rgb(46, 125, 50)),
        SelfCheckStatus::Warn => ("WARN", egui::Color32::from_rgb(230, 81, 0)),
        SelfCheckStatus::Fail => ("FAIL", egui::Color32::from_rgb(198, 40, 40)),
    };
    ui.horizontal_wrapped(|ui| {
        egui::Frame::none()
            .fill(color)
            .rounding(3.0)
            .inner_margin(egui::Margin::symmetric(6.0, 1.0))
            .show(ui, |ui| {
                ui.label(egui::RichText::new(badge).color(egui::Color32::WHITE).strong().size(10.5));
            });
        ui.strong(&item.label);
        ui.label("—");
        ui.label(&item.detail);
    });
}

pub enum FormAction {
    None,
    SyncFromCalc,
    AddRow,
    RemoveRow(usize),
    DownloadPdf,
    PrintPdf,
    ExportXlsx,
}

pub fn render_editable_form_tab(
    ui: &mut egui::Ui,
    form: &mut EditableForm,
    pdf_opts: &mut PdfOptions,
    has_calc: bool,
    dark_mode: bool,
) -> FormAction {
    let mut action = FormAction::None;
    let card_bg = if dark_mode {
        egui::Color32::from_rgb(28, 32, 40)
    } else {
        egui::Color32::WHITE
    };

    ui.horizontal_wrapped(|ui| {
        ui.checkbox(&mut form.locked, "Lock Cells");
        if ui
            .add_enabled(has_calc, egui::Button::new("↻ Sync Form from Calculation"))
            .clicked()
        {
            action = FormAction::SyncFromCalc;
        }
        if ui
            .add_enabled(!form.locked, egui::Button::new("+ Add Form Row"))
            .clicked()
        {
            action = FormAction::AddRow;
        }
        ui.separator();
        ui.label("PDF:");
        egui::ComboBox::from_id_salt("pdf_size")
            .selected_text(match pdf_opts.page_size {
                PdfPageSize::A4 => "A4",
                PdfPageSize::A3 => "A3",
            })
            .width(55.0)
            .show_ui(ui, |ui| {
                ui.selectable_value(&mut pdf_opts.page_size, PdfPageSize::A4, "A4");
                ui.selectable_value(&mut pdf_opts.page_size, PdfPageSize::A3, "A3");
            });
        egui::ComboBox::from_id_salt("pdf_orient")
            .selected_text(match pdf_opts.orientation {
                PdfOrientation::Portrait => "Portrait",
                PdfOrientation::Landscape => "Landscape",
            })
            .width(85.0)
            .show_ui(ui, |ui| {
                ui.selectable_value(&mut pdf_opts.orientation, PdfOrientation::Landscape, "Landscape");
                ui.selectable_value(&mut pdf_opts.orientation, PdfOrientation::Portrait, "Portrait");
            });

        if ui
            .add(
                egui::Button::new(egui::RichText::new("Download PDF").color(egui::Color32::WHITE))
                    .fill(egui::Color32::from_rgb(183, 28, 28)),
            )
            .clicked()
        {
            action = FormAction::DownloadPdf;
        }
        if ui.button("Print").clicked() {
            action = FormAction::PrintPdf;
        }
        if ui
            .add(
                egui::Button::new(egui::RichText::new("Export Form (.xlsx)").color(egui::Color32::WHITE))
                    .fill(egui::Color32::from_rgb(46, 125, 50)),
            )
            .clicked()
        {
            action = FormAction::ExportXlsx;
        }
    });
    ui.add_space(6.0);

    egui::ScrollArea::both().show(ui, |ui| {
        egui::Frame::group(ui.style())
            .fill(card_bg)
            .inner_margin(egui::Margin::same(14.0))
            .show(ui, |ui| {
                let locked = form.locked;
                let mut edited = false;

                ui.horizontal_wrapped(|ui| {
                    ui.label("Title:");
                    edited |= ui
                        .add_enabled(!locked, egui::TextEdit::singleline(&mut form.form_title).desired_width(220.0))
                        .changed();
                    ui.label("Subtitle:");
                    edited |= ui
                        .add_enabled(!locked, egui::TextEdit::singleline(&mut form.subtitle).desired_width(260.0))
                        .changed();
                });
                ui.add_space(4.0);
                egui::Grid::new("form_meta_grid")
                    .num_columns(6)
                    .spacing([8.0, 6.0])
                    .show(ui, |ui| {
                        ui.label("Project:");
                        edited |= ui.add_enabled(!locked, egui::TextEdit::singleline(&mut form.project_name).desired_width(170.0)).changed();
                        ui.label("Location:");
                        edited |= ui.add_enabled(!locked, egui::TextEdit::singleline(&mut form.location).desired_width(160.0)).changed();
                        ui.label("Date:");
                        edited |= ui.add_enabled(!locked, egui::TextEdit::singleline(&mut form.date).desired_width(110.0)).changed();
                        ui.end_row();

                        ui.label("Surveyor:");
                        edited |= ui.add_enabled(!locked, egui::TextEdit::singleline(&mut form.surveyor).desired_width(170.0)).changed();
                        ui.label("Instrument:");
                        edited |= ui.add_enabled(!locked, egui::TextEdit::singleline(&mut form.instrument).desired_width(160.0)).changed();
                        ui.label("Checked By:");
                        edited |= ui.add_enabled(!locked, egui::TextEdit::singleline(&mut form.checked_by).desired_width(110.0)).changed();
                        ui.end_row();
                    });

                ui.add_space(10.0);

                let headers = [
                    ("S.N", 36.0),
                    ("Station", 62.0),
                    ("Observed Angle", 105.0),
                    ("Correction", 72.0),
                    ("Adjusted Angle", 105.0),
                    ("Line", 70.0),
                    ("Bearing", 105.0),
                    ("Distance", 72.0),
                    ("Lat (ΔN)", 78.0),
                    ("Dep (ΔE)", 78.0),
                    ("Corr Lat", 72.0),
                    ("Corr Dep", 72.0),
                    ("Adj Lat", 78.0),
                    ("Adj Dep", 78.0),
                    ("Easting", 88.0),
                    ("Northing", 88.0),
                    ("Elevation", 72.0),
                    ("Remarks", 110.0),
                ];

                let can_remove = !locked && form.rows.len() > 1;
                let mut remove_idx = None;

                egui::Grid::new("editable_form_grid")
                    .striped(true)
                    .spacing([6.0, 4.0])
                    .show(ui, |ui| {
                        for (h, _) in headers {
                            ui.strong(h);
                        }
                        ui.strong("");
                        ui.end_row();

                        for (ri, r) in form.rows.iter_mut().enumerate() {
                            let mut cell = |val: &mut String, w: f32| {
                                edited |= ui
                                    .add_enabled(!locked, egui::TextEdit::singleline(val).desired_width(w))
                                    .changed();
                            };
                            cell(&mut r.sn, headers[0].1);
                            cell(&mut r.station, headers[1].1);
                            cell(&mut r.observed_angle, headers[2].1);
                            cell(&mut r.correction, headers[3].1);
                            cell(&mut r.adjusted_angle, headers[4].1);
                            cell(&mut r.line, headers[5].1);
                            cell(&mut r.bearing, headers[6].1);
                            cell(&mut r.distance, headers[7].1);
                            cell(&mut r.lat, headers[8].1);
                            cell(&mut r.dep, headers[9].1);
                            cell(&mut r.corr_lat, headers[10].1);
                            cell(&mut r.corr_dep, headers[11].1);
                            cell(&mut r.adj_lat, headers[12].1);
                            cell(&mut r.adj_dep, headers[13].1);
                            cell(&mut r.easting, headers[14].1);
                            cell(&mut r.northing, headers[15].1);
                            cell(&mut r.elevation, headers[16].1);
                            cell(&mut r.remarks, headers[17].1);
                            if ui.add_enabled(can_remove, egui::Button::new("🗑")).clicked() {
                                remove_idx = Some(ri);
                            }
                            ui.end_row();
                        }
                    });

                if let Some(ri) = remove_idx {
                    action = FormAction::RemoveRow(ri);
                }

                ui.add_space(10.0);
                ui.horizontal_wrapped(|ui| {
                    ui.label("Footer Left:");
                    edited |= ui
                        .add_enabled(!locked, egui::TextEdit::singleline(&mut form.footer_left).desired_width(240.0))
                        .changed();
                    ui.label("Footer Right:");
                    edited |= ui
                        .add_enabled(!locked, egui::TextEdit::singleline(&mut form.footer_right).desired_width(240.0))
                        .changed();
                });

                if edited {
                    form.user_edited = true;
                }
            });
    });

    if matches!(action, FormAction::AddRow) {
        form.rows.push(EditableFormRow {
            sn: (form.rows.len() + 1).to_string(),
            ..Default::default()
        });
        form.user_edited = true;
        return FormAction::None;
    }
    if let FormAction::RemoveRow(idx) = action {
        if idx < form.rows.len() && form.rows.len() > 1 {
            form.rows.remove(idx);
            form.user_edited = true;
        }
        return FormAction::None;
    }

    action
}

pub fn render_coords_tab(ui: &mut egui::Ui, res: &TraverseResult) -> Option<String> {
    let p = res.decimal_places;
    let u = res.distance_unit.abbr();
    let mut copied_msg = None;

    ui.horizontal_wrapped(|ui| {
        ui.heading(format!("Adjusted Coordinate List ({u})"));
        ui.add_space(12.0);
        if ui.button("📋 Copy CSV to Clipboard").clicked() {
            let mut txt = format!("Station,Easting ({u}),Northing ({u}),Elevation ({u}),Remarks\n");
            for s in &res.stations {
                txt.push_str(&format!(
                    "{},{:.p$},{:.p$},{},{}\n",
                    s.station_name,
                    s.disp_easting,
                    s.disp_northing,
                    s.elevation.map(|z| format!("{z:.p$}")).unwrap_or_default(),
                    s.remarks
                ));
            }
            ui.ctx().copy_text(txt);
            copied_msg = Some("Coordinates copied to clipboard (CSV).".to_string());
        }
        if ui.button("📋 Copy Tab-Separated").clicked() {
            let mut txt = format!("Station\tEasting({u})\tNorthing({u})\tElevation({u})\n");
            for s in &res.stations {
                txt.push_str(&format!(
                    "{}\t{:.p$}\t{:.p$}\t{}\n",
                    s.station_name,
                    s.disp_easting,
                    s.disp_northing,
                    s.elevation.map(|z| format!("{z:.p$}")).unwrap_or_default()
                ));
            }
            ui.ctx().copy_text(txt);
            copied_msg = Some("Coordinates copied to clipboard (TSV).".to_string());
        }
    });
    ui.add_space(8.0);

    egui::ScrollArea::both().show(ui, |ui| {
        egui::Grid::new("coord_list_table")
            .striped(true)
            .spacing([18.0, 6.0])
            .show(ui, |ui| {
                ui.strong("S.N");
                ui.strong("Station");
                ui.strong(format!("Easting ({u})"));
                ui.strong(format!("Northing ({u})"));
                ui.strong(format!("Elevation ({u})"));
                ui.strong("Remarks");
                ui.end_row();

                for s in &res.stations {
                    ui.label(format!("{}", s.index + 1));
                    ui.label(&s.station_name);
                    ui.monospace(format!("{:.p$}", s.disp_easting));
                    ui.monospace(format!("{:.p$}", s.disp_northing));
                    ui.monospace(s.elevation.map(|z| format!("{z:.p$}")).unwrap_or_default());
                    ui.label(&s.remarks);
                    ui.end_row();
                }

                ui.label(format!("{}", res.stations.len() + 1));
                ui.label(if res.traverse_type == crate::models::TraverseType::ClosedLoop {
                    format!("{} (Close)", res.stations[0].station_name)
                } else {
                    "Terminal".to_string()
                });
                ui.monospace(format!("{:.p$}", res.disp_closing_easting));
                ui.monospace(format!("{:.p$}", res.disp_closing_northing));
                ui.monospace(
                    res.stations[0]
                        .elevation
                        .map(|z| format!("{z:.p$}"))
                        .unwrap_or_default(),
                );
                ui.label("");
                ui.end_row();
            });
    });

    copied_msg
}

pub struct BearingConverterState {
    pub input: String,
}

impl Default for BearingConverterState {
    fn default() -> Self {
        Self {
            input: "N 72°15'20\" E".to_string(),
        }
    }
}

pub fn render_converter_tab(ui: &mut egui::Ui, state: &mut BearingConverterState) {
    ui.heading("Bearing & Angle Converter");
    ui.label("Enter DMS (97°39'25\"), Decimal Degrees (72.255556), Azimuth/WCB (245 12 30), or Quadrantal Bearing (N 72°15'20\" E / S45°30'W).");
    ui.add_space(8.0);
    ui.horizontal(|ui| {
        ui.label("Input:");
        ui.add(egui::TextEdit::singleline(&mut state.input).desired_width(240.0));
        if ui.button("Sample: 245°18'45\"").clicked() {
            state.input = "245°18'45\"".to_string();
        }
        if ui.button("Sample: S 35°10'00\" W").clicked() {
            state.input = "S 35°10'00\" W".to_string();
        }
    });
    ui.add_space(10.0);

    match convert_bearing(&state.input) {
        Ok(c) => {
            egui::Grid::new("bearing_conv_out")
                .striped(true)
                .spacing([16.0, 8.0])
                .show(ui, |ui| {
                    ui.strong("Whole-Circle Bearing (DMS):");
                    ui.monospace(&c.wcb_dms);
                    if ui.small_button("Copy").clicked() {
                        ui.ctx().copy_text(c.wcb_dms.clone());
                    }
                    ui.end_row();

                    ui.strong("Azimuth (DMS):");
                    ui.monospace(&c.azimuth_dms);
                    if ui.small_button("Copy").clicked() {
                        ui.ctx().copy_text(c.azimuth_dms.clone());
                    }
                    ui.end_row();

                    ui.strong("Quadrantal Bearing (RB):");
                    ui.monospace(&c.quadrantal);
                    if ui.small_button("Copy").clicked() {
                        ui.ctx().copy_text(c.quadrantal.clone());
                    }
                    ui.end_row();

                    ui.strong("Decimal Degrees:");
                    let dec = format!("{:.8}°", c.decimal_deg);
                    ui.monospace(&dec);
                    if ui.small_button("Copy").clicked() {
                        ui.ctx().copy_text(format!("{:.8}", c.decimal_deg));
                    }
                    ui.end_row();

                    ui.strong("Back Bearing (DMS):");
                    let bb = crate::engine::format_dms((c.wcb_deg + 180.0) % 360.0, true, false);
                    ui.monospace(&bb);
                    if ui.small_button("Copy").clicked() {
                        ui.ctx().copy_text(bb);
                    }
                    ui.end_row();
                });
        }
        Err(e) => {
            ui.colored_label(egui::Color32::from_rgb(198, 40, 40), e);
        }
    }
}

pub enum HistoryProjectAction {
    None,
    SwitchProject(usize),
    NewProject,
    DuplicateProject(usize),
    DeleteProject(usize),
    SaveHistorySnapshot,
    OpenHistory(usize),
    DuplicateHistory(usize),
    DeleteHistory(usize),
    BackupJson,
    RestoreJson,
}

pub struct HistoryTabState {
    pub search_query: String,
    pub rename_project_buf: String,
    pub rename_history_idx: Option<usize>,
    pub rename_history_buf: String,
    pub compare_a: Option<usize>,
    pub compare_b: Option<usize>,
}

impl Default for HistoryTabState {
    fn default() -> Self {
        Self {
            search_query: String::new(),
            rename_project_buf: String::new(),
            rename_history_idx: None,
            rename_history_buf: String::new(),
            compare_a: None,
            compare_b: None,
        }
    }
}

pub fn render_projects_history_tab(
    ui: &mut egui::Ui,
    projects: &mut [TraverseProject],
    active_id: &str,
    history: &mut [HistoryEntry],
    state: &mut HistoryTabState,
) -> HistoryProjectAction {
    let mut action = HistoryProjectAction::None;

    egui::ScrollArea::vertical().show(ui, |ui| {
        ui.horizontal_wrapped(|ui| {
            ui.heading("Projects / Workspaces");
            ui.add_space(8.0);
            if ui.button("+ New Project").clicked() {
                action = HistoryProjectAction::NewProject;
            }
            if ui.button("💾 Backup All (JSON)").clicked() {
                action = HistoryProjectAction::BackupJson;
            }
            if ui.button("📂 Restore Backup (JSON)").clicked() {
                action = HistoryProjectAction::RestoreJson;
            }
        });
        ui.add_space(6.0);

        let proj_count = projects.len();
        for (idx, p) in projects.iter_mut().enumerate() {
            let is_active = p.id == active_id;
            ui.horizontal_wrapped(|ui| {
                if ui.selectable_label(is_active, if is_active { "● Active" } else { "Open" }).clicked() && !is_active {
                    action = HistoryProjectAction::SwitchProject(idx);
                }
                ui.add(egui::TextEdit::singleline(&mut p.project_name).desired_width(240.0));
                ui.label(format!("({} stns)", p.stations.len()));
                if ui.small_button("Duplicate").clicked() {
                    action = HistoryProjectAction::DuplicateProject(idx);
                }
                if ui.add_enabled(proj_count > 1, egui::Button::new("Delete").small()).clicked() {
                    action = HistoryProjectAction::DeleteProject(idx);
                }
            });
        }

        ui.add_space(12.0);
        ui.separator();
        ui.add_space(8.0);

        ui.horizontal_wrapped(|ui| {
            ui.heading("Calculation History");
            ui.add_space(8.0);
            if ui.button("📌 Save Snapshot to History").clicked() {
                action = HistoryProjectAction::SaveHistorySnapshot;
            }
            ui.add_space(12.0);
            ui.label("Search:");
            ui.add(egui::TextEdit::singleline(&mut state.search_query).desired_width(200.0));
        });
        ui.add_space(6.0);

        let q = state.search_query.trim().to_ascii_lowercase();
        let mut filtered_indices: Vec<usize> = history
            .iter()
            .enumerate()
            .filter(|(_, h)| {
                q.is_empty()
                    || h.project_name.to_ascii_lowercase().contains(&q)
                    || h.summary.to_ascii_lowercase().contains(&q)
                    || h.timestamp.to_ascii_lowercase().contains(&q)
            })
            .map(|(i, _)| i)
            .collect();
        filtered_indices.reverse();

        if filtered_indices.is_empty() {
            ui.label("No matching history entries yet. Computations and snapshots are saved automatically.");
        } else {
            for &idx in &filtered_indices {
                let is_renaming = state.rename_history_idx == Some(idx);
                let entry_ver = match history[idx].version {
                    AppVersion::Legacy => "Legacy",
                    AppVersion::New => "New",
                };
                ui.group(|ui| {
                    ui.horizontal_wrapped(|ui| {
                        ui.monospace(&history[idx].timestamp);
                        ui.label(format!("[{entry_ver}]"));
                        if is_renaming {
                            ui.add(egui::TextEdit::singleline(&mut state.rename_history_buf).desired_width(180.0));
                            if ui.small_button("Save Name").clicked() {
                                history[idx].project_name = state.rename_history_buf.clone();
                                state.rename_history_idx = None;
                            }
                            if ui.small_button("Cancel").clicked() {
                                state.rename_history_idx = None;
                            }
                        } else {
                            ui.strong(&history[idx].project_name);
                        }
                    });
                    ui.label(&history[idx].summary);
                    ui.horizontal_wrapped(|ui| {
                        if ui.small_button("Open").clicked() {
                            action = HistoryProjectAction::OpenHistory(idx);
                        }
                        if ui.small_button("Duplicate").clicked() {
                            action = HistoryProjectAction::DuplicateHistory(idx);
                        }
                        if ui.small_button("Rename").clicked() {
                            state.rename_history_idx = Some(idx);
                            state.rename_history_buf = history[idx].project_name.clone();
                        }
                        if ui.small_button("Delete").clicked() {
                            action = HistoryProjectAction::DeleteHistory(idx);
                        }
                        let sel_a = state.compare_a == Some(idx);
                        if ui.selectable_label(sel_a, "Compare A").clicked() {
                            state.compare_a = Some(idx);
                        }
                        let sel_b = state.compare_b == Some(idx);
                        if ui.selectable_label(sel_b, "Compare B").clicked() {
                            state.compare_b = Some(idx);
                        }
                    });
                });
            }
        }

        if let (Some(ia), Some(ib)) = (state.compare_a, state.compare_b) {
            if let (Some(a), Some(b)) = (history.get(ia), history.get(ib)) {
                ui.add_space(12.0);
                ui.heading("Side-by-Side Comparison");
                egui::Grid::new("compare_history_grid")
                    .striped(true)
                    .spacing([18.0, 6.0])
                    .show(ui, |ui| {
                        ui.strong("Metric");
                        ui.strong(format!("A: {} ({})", a.project_name, a.timestamp));
                        ui.strong(format!("B: {} ({})", b.project_name, b.timestamp));
                        ui.strong("Difference (B - A)");
                        ui.end_row();

                        let rows = [
                            ("Stations", a.project.stations.len() as f64, b.project.stations.len() as f64, 0),
                            ("Angular Misclosure (\")", a.angular_misclosure_sec, b.angular_misclosure_sec, 2),
                            ("Total Distance", a.total_distance, b.total_distance, 3),
                            ("Linear Misclosure", a.linear_misclosure, b.linear_misclosure, 4),
                            ("Precision Denom (1:X)", a.relative_precision_denom, b.relative_precision_denom, 0),
                            ("Area", a.area_sq_units, b.area_sq_units, 3),
                        ];
                        for (label, va, vb, dec) in rows {
                            ui.strong(label);
                            ui.monospace(format!("{va:.dec$}"));
                            ui.monospace(format!("{vb:.dec$}"));
                            ui.monospace(format!("{:+.dec$}", vb - va));
                            ui.end_row();
                        }
                    });
            }
        }
    });

    action
}

pub enum ImportModalAction {
    None,
    Cancel,
    ImportValidOnly,
    ImportAll,
}

pub fn render_import_preview_window(
    ctx: &egui::Context,
    session: &mut ImportSession,
) -> ImportModalAction {
    let mut action = ImportModalAction::None;

    egui::Window::new(format!("Import Preview & Column Mapping — {}", session.file_name))
        .resizable(true)
        .default_width(880.0)
        .default_height(560.0)
        .show(ctx, |ui| {
            let mut needs_rebuild = false;

            ui.horizontal_wrapped(|ui| {
                ui.label("Sheet:");
                let cur_name = session
                    .sheet_names
                    .get(session.selected_sheet)
                    .cloned()
                    .unwrap_or_default();
                egui::ComboBox::from_id_salt("import_sheet_sel")
                    .selected_text(cur_name)
                    .show_ui(ui, |ui| {
                        for (si, name) in session.sheet_names.iter().enumerate() {
                            if ui.selectable_value(&mut session.selected_sheet, si, name).changed() {
                                needs_rebuild = true;
                            }
                        }
                    });
                if ui
                    .checkbox(&mut session.mapping.has_header, "First Row is Header")
                    .changed()
                {
                    needs_rebuild = true;
                }
            });

            if needs_rebuild {
                session.auto_detect_mapping();
                session.rebuild_preview();
            }

            let max_cols = session.max_cols();
            let header_labels: Vec<String> = if let Some(first) = session.current_sheet_rows().first() {
                (0..max_cols)
                    .map(|c| {
                        let sample = first.get(c).map(|s| s.as_str()).unwrap_or("");
                        format!("Col {} ({})", c + 1, sample)
                    })
                    .collect()
            } else {
                Vec::new()
            };

            let mut map_changed = false;
            let col_combo = |ui: &mut egui::Ui, id: &str, label: &str, val: &mut Option<usize>| -> bool {
                let mut changed = false;
                ui.label(label);
                let sel_text = val
                    .and_then(|c| header_labels.get(c))
                    .cloned()
                    .unwrap_or_else(|| "(None)".into());
                egui::ComboBox::from_id_salt(id)
                    .selected_text(sel_text)
                    .width(120.0)
                    .show_ui(ui, |ui| {
                        changed |= ui.selectable_value(val, None, "(None)").changed();
                        for (ci, lbl) in header_labels.iter().enumerate() {
                            changed |= ui.selectable_value(val, Some(ci), lbl).changed();
                        }
                    });
                changed
            };

            ui.horizontal_wrapped(|ui| {
                map_changed |= col_combo(ui, "mc_stn", "Station:", &mut session.mapping.station_col);
                map_changed |= col_combo(ui, "mc_ang", "Angle:", &mut session.mapping.angle_col);
                map_changed |= col_combo(ui, "mc_deg", "Deg:", &mut session.mapping.deg_col);
                map_changed |= col_combo(ui, "mc_min", "Min:", &mut session.mapping.min_col);
                map_changed |= col_combo(ui, "mc_sec", "Sec:", &mut session.mapping.sec_col);
                map_changed |= col_combo(ui, "mc_dst", "Distance:", &mut session.mapping.distance_col);
                map_changed |= col_combo(ui, "mc_e", "Easting:", &mut session.mapping.easting_col);
                map_changed |= col_combo(ui, "mc_n", "Northing:", &mut session.mapping.northing_col);
                map_changed |= col_combo(ui, "mc_el", "Elev:", &mut session.mapping.elevation_col);
                map_changed |= col_combo(ui, "mc_rm", "Remarks:", &mut session.mapping.remarks_col);
            });
            if map_changed {
                session.rebuild_preview();
            }

            let valid_count = session.preview_rows.iter().filter(|r| r.error.is_none() && r.include).count();
            let err_count = session.preview_rows.iter().filter(|r| r.error.is_some()).count();
            ui.add_space(6.0);
            ui.label(format!(
                "Rows detected: {} | Valid selected: {} | Flagged invalid: {} (edit cells inline below to fix)",
                session.preview_rows.len(),
                valid_count,
                err_count
            ));
            ui.add_space(6.0);

            egui::ScrollArea::both().max_height(330.0).show(ui, |ui| {
                egui::Grid::new("import_preview_grid")
                    .striped(true)
                    .spacing([6.0, 4.0])
                    .show(ui, |ui| {
                        ui.strong("Use");
                        ui.strong("Row");
                        ui.strong("Station");
                        ui.strong("Angle Text");
                        ui.strong("Deg");
                        ui.strong("Min");
                        ui.strong("Sec");
                        ui.strong("Distance");
                        ui.strong("Remarks");
                        ui.strong("Status");
                        ui.end_row();

                        for row in &mut session.preview_rows {
                            ui.checkbox(&mut row.include, "");
                            ui.label(format!("{}", row.source_row_num));
                            let mut changed = false;
                            changed |= ui.add(egui::TextEdit::singleline(&mut row.station_name).desired_width(65.0)).changed();
                            changed |= ui.add(egui::TextEdit::singleline(&mut row.angle_raw).desired_width(95.0)).changed();
                            changed |= ui.add(egui::TextEdit::singleline(&mut row.deg).desired_width(45.0)).changed();
                            changed |= ui.add(egui::TextEdit::singleline(&mut row.min).desired_width(40.0)).changed();
                            changed |= ui.add(egui::TextEdit::singleline(&mut row.sec).desired_width(50.0)).changed();
                            changed |= ui.add(egui::TextEdit::singleline(&mut row.distance).desired_width(70.0)).changed();
                            changed |= ui.add(egui::TextEdit::singleline(&mut row.remarks).desired_width(90.0)).changed();
                            if changed {
                                ImportSession::validate_preview_row(row);
                                if row.error.is_none() {
                                    row.include = true;
                                }
                            }
                            if let Some(err) = &row.error {
                                ui.colored_label(egui::Color32::from_rgb(198, 40, 40), err);
                            } else {
                                ui.colored_label(egui::Color32::from_rgb(46, 125, 50), "OK");
                            }
                            ui.end_row();
                        }
                    });
            });

            ui.add_space(8.0);
            ui.horizontal(|ui| {
                if ui
                    .add_enabled(valid_count > 0, egui::Button::new("Import Valid Rows & Compute"))
                    .clicked()
                {
                    action = ImportModalAction::ImportValidOnly;
                }
                if ui.button("Import All Checked (Including Flagged)").clicked() {
                    action = ImportModalAction::ImportAll;
                }
                if ui.button("Cancel").clicked() {
                    action = ImportModalAction::Cancel;
                }
            });
        });

    action
}
