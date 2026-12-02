use std::fs;
use std::path::PathBuf;
use std::time::Instant;

use eframe::egui;

use crate::engine::{compute_traverse_for_version, decompose_dms, parse_flexible_angle_text};
use crate::exporter::{build_csv_bytes, build_form_workbook_bytes, build_workbook_bytes};
use crate::importer::{
    build_template_xlsx_bytes, load_import_session_from_bytes, ImportSession,
};
use crate::models::{
    AdjustmentMethod, AngleInputMode, AngleType, AppVersion, DistanceUnit, EditableForm,
    HistoryEntry, ObsDirection, PersistedAppState, SecondsPrecision, StationInput,
    TraverseDirection, TraverseProject, TraverseResult, TraverseType,
};
use crate::pdf::{build_form_pdf_bytes, print_pdf_bytes};
use crate::persistence::{
    load_state, now_timestamp, resolve_storage_dir, save_state, unique_id, UndoRedoStack,
    UndoSnapshot,
};
use crate::plotter::{render_plot_tab, PlotState};
use crate::steps::render_steps_tab;
use crate::tools::{
    render_converter_tab, render_coords_tab, render_editable_form_tab, render_import_preview_window,
    render_projects_history_tab, render_self_check_panel, BearingConverterState, FormAction,
    HistoryProjectAction, HistoryTabState, ImportModalAction,
};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum ActiveTab {
    Observations = 0,
    Form = 1,
    Steps = 2,
    Plot = 3,
    Coordinates = 4,
    Converter = 5,
    HistoryProjects = 6,
}

impl ActiveTab {
    fn from_idx(i: usize) -> Self {
        match i {
            0 => Self::Observations,
            1 => Self::Form,
            2 => Self::Steps,
            3 => Self::Plot,
            4 => Self::Coordinates,
            5 => Self::Converter,
            6 => Self::HistoryProjects,
            _ => Self::Observations,
        }
    }
}

pub struct TraverseApp {
    storage_dir: PathBuf,
    state: PersistedAppState,
    result: Option<Result<TraverseResult, String>>,
    current_file: Option<PathBuf>,
    active_tab: ActiveTab,
    plot_state: PlotState,
    converter_state: BearingConverterState,
    history_tab_state: HistoryTabState,
    import_session: Option<ImportSession>,
    status_msg: Option<(String, bool)>,
    confirm_new_open: bool,
    undo_stack: UndoRedoStack,
    last_snapshot: Option<UndoSnapshot>,
    dirty_since: Option<Instant>,
    restore_scroll_pending: bool,
}

impl Default for TraverseApp {
    fn default() -> Self {
        Self::new(None)
    }
}

impl TraverseApp {
    pub fn new(android_dir: Option<PathBuf>) -> Self {
        let storage_dir = resolve_storage_dir(android_dir.as_ref());
        let state = load_state(&storage_dir);
        let active_tab = ActiveTab::from_idx(state.active_tab_idx);

        let mut app = Self {
            storage_dir,
            state,
            result: None,
            current_file: None,
            active_tab,
            plot_state: PlotState::default(),
            converter_state: BearingConverterState::default(),
            history_tab_state: HistoryTabState::default(),
            import_session: None,
            status_msg: None,
            confirm_new_open: false,
            undo_stack: UndoRedoStack::default(),
            last_snapshot: None,
            dirty_since: None,
            restore_scroll_pending: true,
        };
        app.recompute(false);
        app.last_snapshot = Some(app.current_snapshot());
        app
    }

    pub fn apply_theme(&self, ctx: &egui::Context) {
        if self.state.dark_mode {
            ctx.set_visuals(egui::Visuals::dark());
        } else {
            ctx.set_visuals(egui::Visuals::light());
        }
    }

    fn active_project_idx(&self) -> usize {
        self.state
            .projects
            .iter()
            .position(|p| p.id == self.state.active_project_id)
            .unwrap_or(0)
    }

    fn active_project(&self) -> &TraverseProject {
        let idx = self.active_project_idx();
        &self.state.projects[idx]
    }

    fn active_project_mut(&mut self) -> &mut TraverseProject {
        let idx = self.active_project_idx();
        &mut self.state.projects[idx]
    }

    fn active_form(&self) -> EditableForm {
        self.state
            .forms
            .get(&self.state.active_project_id)
            .cloned()
            .unwrap_or_default()
    }

    fn current_snapshot(&self) -> UndoSnapshot {
        UndoSnapshot {
            project: self.active_project().clone(),
            form: self.active_form(),
        }
    }

    fn push_undo_if_changed(&mut self) {
        let cur = self.current_snapshot();
        if let Some(prev) = &self.last_snapshot {
            if prev != &cur {
                self.undo_stack.record(prev.clone());
                self.last_snapshot = Some(cur);
                self.mark_dirty();
            }
        } else {
            self.last_snapshot = Some(cur);
        }
    }

    fn undo(&mut self) {
        let cur = self.current_snapshot();
        if let Some(prev) = self.undo_stack.undo(cur) {
            let pid = self.state.active_project_id.clone();
            *self.active_project_mut() = prev.project.clone();
            self.state.forms.insert(pid, prev.form.clone());
            self.last_snapshot = Some(prev);
            self.recompute(false);
            self.mark_dirty();
            self.set_status("Undid last change", false);
        }
    }

    fn redo(&mut self) {
        let cur = self.current_snapshot();
        if let Some(next) = self.undo_stack.redo(cur) {
            let pid = self.state.active_project_id.clone();
            *self.active_project_mut() = next.project.clone();
            self.state.forms.insert(pid, next.form.clone());
            self.last_snapshot = Some(next);
            self.recompute(false);
            self.mark_dirty();
            self.set_status("Redid change", false);
        }
    }

    fn mark_dirty(&mut self) {
        if self.dirty_since.is_none() {
            self.dirty_since = Some(Instant::now());
        }
    }

    fn persist_now(&mut self) {
        self.state.active_tab_idx = self.active_tab as usize;
        if let Err(e) = save_state(&self.storage_dir, &self.state) {
            self.set_status(format!("Auto-save warning: {e}"), true);
        } else {
            self.dirty_since = None;
        }
    }

    fn set_status(&mut self, msg: impl Into<String>, is_error: bool) {
        self.status_msg = Some((msg.into(), is_error));
    }

    fn recompute(&mut self, record_history: bool) {
        let proj = self.active_project().clone();
        let ver = self.state.selected_version;
        let res = compute_traverse_for_version(&proj, ver);
        if let Ok(r) = &res {
            let pid = proj.id.clone();
            let should_sync = self
                .state
                .forms
                .get(&pid)
                .map(|f| !f.user_edited || f.rows.is_empty())
                .unwrap_or(true);
            if should_sync {
                let form = EditableForm::from_calculation(&proj, r);
                self.state.forms.insert(pid, form);
            }
            if record_history {
                self.record_history_entry(&proj, r);
            }
        }
        self.result = Some(res);
        self.mark_dirty();
    }

    fn record_history_entry(&mut self, proj: &TraverseProject, res: &TraverseResult) {
        let form = self.active_form();
        let u = res.distance_unit.abbr();
        let prec = if res.is_exact_closure {
            "Exact".to_string()
        } else if res.relative_precision_denom > 0.0 {
            format!("1:{:.0}", res.relative_precision_denom)
        } else {
            "N/A".to_string()
        };
        let summary = format!(
            "{} | {} stns | Dist: {:.3} {u} | Ang Misc: {:+.2}\" | Lin Misc: {:.4} {u} | Prec: {prec} | Area: {:.3} {}",
            match res.traverse_type {
                TraverseType::ClosedLoop => "Closed",
                TraverseType::Link => "Link",
                TraverseType::Open => "Open",
            },
            res.stations.len(),
            res.total_distance,
            res.theoretical_minus_observed_sec,
            res.linear_misclosure,
            res.area_sq_m,
            res.distance_unit.area_unit(),
        );

        // Avoid duplicate consecutive identical history entries
        if let Some(last) = self.state.history.last() {
            if last.project == *proj && last.version == self.state.selected_version {
                return;
            }
        }

        self.state.history.push(HistoryEntry {
            id: unique_id("hist"),
            timestamp: now_timestamp(),
            project_name: proj.project_name.clone(),
            summary,
            version: self.state.selected_version,
            project: proj.clone(),
            form,
            total_distance: res.total_distance,
            linear_misclosure: res.linear_misclosure,
            relative_precision_denom: res.relative_precision_denom,
            angular_misclosure_sec: res.theoretical_minus_observed_sec,
            area_sq_units: res.area_sq_m,
        });
        if self.state.history.len() > 200 {
            self.state.history.remove(0);
        }
    }

    fn reset_active_to_blank(&mut self) {
        self.push_undo_if_changed();
        let pid = self.state.active_project_id.clone();
        let mut blank = TraverseProject::default();
        blank.id = pid.clone();
        *self.active_project_mut() = blank;
        self.state.forms.remove(&pid);
        self.result = None;
        self.current_file = None;
        self.last_snapshot = Some(self.current_snapshot());
        self.persist_now();
        self.set_status("Started new blank traverse project", false);
    }

    fn load_sample(&mut self) {
        self.push_undo_if_changed();
        let pid = self.state.active_project_id.clone();
        let mut sample = TraverseProject::create_sample();
        sample.id = pid.clone();
        *self.active_project_mut() = sample;
        self.state.forms.remove(&pid);
        self.current_file = None;
        self.recompute(true);
        self.last_snapshot = Some(self.current_snapshot());
        self.persist_now();
        self.set_status("Loaded sample closed traverse", false);
    }

    fn load_section11_test_data(&mut self) {
        self.push_undo_if_changed();
        let pid = self.state.active_project_id.clone();
        let mut proj = TraverseProject::default();
        proj.id = pid.clone();
        proj.project_name = "5-Sided Polygon Angle Adjustment Test".into();
        proj.traverse_type = TraverseType::ClosedLoop;
        proj.angle_type = AngleType::Interior;
        proj.angle_input_mode = AngleInputMode::Dms;
        proj.obs_direction = ObsDirection::Clockwise;
        proj.traverse_direction = TraverseDirection::Anticlockwise;
        proj.seconds_precision = SecondsPrecision::WholeSeconds;
        proj.tolerance_constant_a = "60".into();
        proj.init_bearing_deg = "45".into();
        proj.init_bearing_min = "00".into();
        proj.init_bearing_sec = "00".into();
        proj.init_bearing_decimal = "45.000000".into();
        proj.init_easting = "1000.000".into();
        proj.init_northing = "1000.000".into();
        proj.stations = vec![
            StationInput { station_name: "A".into(), angle_deg: "97".into(), angle_min: "39".into(), angle_sec: "25".into(), angle_decimal: "97.656944".into(), distance: "100.000".into(), ..Default::default() },
            StationInput { station_name: "B".into(), angle_deg: "112".into(), angle_min: "06".into(), angle_sec: "40".into(), angle_decimal: "112.111111".into(), distance: "100.000".into(), ..Default::default() },
            StationInput { station_name: "C".into(), angle_deg: "125".into(), angle_min: "58".into(), angle_sec: "56".into(), angle_decimal: "125.982222".into(), distance: "100.000".into(), ..Default::default() },
            StationInput { station_name: "D".into(), angle_deg: "105".into(), angle_min: "40".into(), angle_sec: "06".into(), angle_decimal: "105.668333".into(), distance: "100.000".into(), ..Default::default() },
            StationInput { station_name: "E".into(), angle_deg: "98".into(), angle_min: "34".into(), angle_sec: "14".into(), angle_decimal: "98.570556".into(), distance: "100.000".into(), ..Default::default() },
        ];
        *self.active_project_mut() = proj;
        self.state.forms.remove(&pid);
        self.state.selected_version = AppVersion::New;
        self.recompute(true);
        self.last_snapshot = Some(self.current_snapshot());
        self.persist_now();
        self.set_status("Loaded Section 11 5-sided test angles (Misclosure +39\", Equal Corr +7.8\")", false);
    }

    fn toggle_angle_input_mode(&mut self, new_mode: AngleInputMode) {
        let cur_mode = self.active_project().angle_input_mode;
        if cur_mode == new_mode {
            return;
        }
        self.push_undo_if_changed();
        let proj = self.active_project_mut();
        for st in &mut proj.stations {
            if new_mode == AngleInputMode::DecimalDegrees {
                if st.angle_decimal.trim().is_empty() && !st.angle_deg.trim().is_empty() {
                    let d: f64 = st.angle_deg.trim().parse().unwrap_or(0.0);
                    let m: f64 = st.angle_min.trim().parse().unwrap_or(0.0);
                    let s: f64 = st.angle_sec.trim().parse().unwrap_or(0.0);
                    let dec = d.abs() + m / 60.0 + s / 3600.0;
                    let signed = if st.deflection_dir < 0 || d < 0.0 { -dec } else { dec };
                    st.angle_decimal = format!("{signed:.6}");
                }
            } else if !st.angle_decimal.trim().is_empty() {
                if let Ok(val) = parse_flexible_angle_text(&st.angle_decimal) {
                    let (_, d, m, s) = decompose_dms(val.abs(), false);
                    st.angle_deg = d.to_string();
                    st.angle_min = m.to_string();
                    st.angle_sec = format!("{s:.2}");
                    if val < 0.0 {
                        st.deflection_dir = -1;
                    }
                }
            }
        }
        if new_mode == AngleInputMode::DecimalDegrees {
            if proj.init_bearing_decimal.trim().is_empty() && !proj.init_bearing_deg.trim().is_empty() {
                let d: f64 = proj.init_bearing_deg.trim().parse().unwrap_or(0.0);
                let m: f64 = proj.init_bearing_min.trim().parse().unwrap_or(0.0);
                let s: f64 = proj.init_bearing_sec.trim().parse().unwrap_or(0.0);
                proj.init_bearing_decimal = format!("{:.6}", d + m / 60.0 + s / 3600.0);
            }
        } else if !proj.init_bearing_decimal.trim().is_empty() {
            if let Ok(val) = parse_flexible_angle_text(&proj.init_bearing_decimal) {
                let (_, d, m, s) = decompose_dms(val, true);
                proj.init_bearing_deg = d.to_string();
                proj.init_bearing_min = m.to_string();
                proj.init_bearing_sec = format!("{s:.2}");
            }
        }
        proj.angle_input_mode = new_mode;
        self.recompute(false);
    }

    fn save_file_bytes(&mut self, default_name: &str, filter_name: &str, exts: &[&str], bytes: &[u8]) -> Result<String, String> {
        #[cfg(target_os = "android")]
        {
            let _ = (filter_name, exts);
            let path = PathBuf::from("/storage/emulated/0/Download").join(default_name);
            fs::write(&path, bytes).map_err(|e| e.to_string())?;
            return Ok(path.display().to_string());
        }

        #[cfg(not(target_os = "android"))]
        {
            let Some(path) = rfd::FileDialog::new()
                .set_file_name(default_name)
                .add_filter(filter_name, exts)
                .save_file()
            else {
                return Err("Cancelled".into());
            };
            fs::write(&path, bytes).map_err(|e| e.to_string())?;
            Ok(path.display().to_string())
        }
    }

    fn pick_file_bytes(&self, title: &str, filter_name: &str, exts: &[&str], android_fallback: &str) -> Result<(String, Vec<u8>), String> {
        #[cfg(target_os = "android")]
        {
            let _ = (title, filter_name, exts);
            let path = PathBuf::from("/storage/emulated/0/Download").join(android_fallback);
            let bytes = fs::read(&path).map_err(|e| format!("Place file at {} ({e})", path.display()))?;
            return Ok((android_fallback.to_string(), bytes));
        }

        #[cfg(not(target_os = "android"))]
        {
            let _ = android_fallback;
            let Some(path) = rfd::FileDialog::new()
                .set_title(title)
                .add_filter(filter_name, exts)
                .pick_file()
            else {
                return Err("Cancelled".into());
            };
            let name = path
                .file_name()
                .and_then(|n| n.to_str())
                .unwrap_or("import.xlsx")
                .to_string();
            let bytes = fs::read(&path).map_err(|e| e.to_string())?;
            Ok((name, bytes))
        }
    }

    fn open_project(&mut self) {
        match self.pick_file_bytes(
            "Open Traverse Project",
            "Traverse Project",
            &["json", "travproj"],
            "traverse_project.json",
        ) {
            Ok((_name, bytes)) => match serde_json::from_slice::<TraverseProject>(&bytes) {
                Ok(mut loaded) => {
                    self.push_undo_if_changed();
                    let pid = self.state.active_project_id.clone();
                    loaded.id = pid.clone();
                    *self.active_project_mut() = loaded;
                    self.state.forms.remove(&pid);
                    self.recompute(true);
                    self.persist_now();
                    self.set_status("Project loaded", false);
                }
                Err(e) => self.set_status(format!("Invalid project JSON: {e}"), true),
            },
            Err(e) if e != "Cancelled" => self.set_status(e, true),
            _ => {}
        }
    }

    fn save_project(&mut self) {
        let Ok(json) = serde_json::to_string_pretty(self.active_project()) else {
            self.set_status("Failed to serialize project", true);
            return;
        };
        #[cfg(not(target_os = "android"))]
        if let Some(p) = &self.current_file {
            match fs::write(p, json.as_bytes()) {
                Ok(_) => {
                    self.set_status(format!("Project saved to {}", p.display()), false);
                    return;
                }
                Err(e) => {
                    self.set_status(format!("Save failed: {e}"), true);
                    return;
                }
            }
        }
        match self.save_file_bytes("traverse_project.json", "Traverse Project", &["json", "travproj"], json.as_bytes()) {
            Ok(p) => {
                self.current_file = Some(PathBuf::from(&p));
                self.set_status(format!("Project saved to {p}"), false);
            }
            Err(e) if e != "Cancelled" => self.set_status(format!("Save failed: {e}"), true),
            _ => {}
        }
    }

    fn import_spreadsheet(&mut self) {
        match self.pick_file_bytes(
            "Import Traverse Data (.xlsx, .xls, .csv)",
            "Spreadsheets",
            &["xlsx", "xls", "ods", "csv", "tsv"],
            "traverse_import.xlsx",
        ) {
            Ok((name, bytes)) => match load_import_session_from_bytes(&name, &bytes) {
                Ok(session) => {
                    self.import_session = Some(session);
                }
                Err(e) => self.set_status(e, true),
            },
            Err(e) if e != "Cancelled" => self.set_status(e, true),
            _ => {}
        }
    }

    fn download_template_xlsx(&mut self) {
        match build_template_xlsx_bytes() {
            Ok(bytes) => match self.save_file_bytes(
                "Traverse_Import_Template.xlsx",
                "Excel Workbook",
                &["xlsx"],
                &bytes,
            ) {
                Ok(p) => self.set_status(format!("Template saved to {p}"), false),
                Err(e) if e != "Cancelled" => self.set_status(format!("Template export failed: {e}"), true),
                _ => {}
            },
            Err(e) => self.set_status(format!("Template build failed: {e}"), true),
        }
    }

    fn export_form_excel(&mut self) {
        self.recompute(false);
        let form = self.active_form();
        let bytes = if form.user_edited || !form.rows.is_empty() {
            let res_ref = self.result.as_ref().and_then(|r| r.as_ref().ok());
            build_form_workbook_bytes(&form, res_ref)
        } else if let Some(Ok(res)) = &self.result {
            build_workbook_bytes(self.active_project(), res)
        } else {
            self.set_status("Cannot export Form (.xlsx): compute a valid traverse first.", true);
            return;
        };

        match bytes {
            Ok(b) => match self.save_file_bytes(
                "Traverse_Computation_Form.xlsx",
                "Excel Workbook",
                &["xlsx"],
                &b,
            ) {
                Ok(p) => self.set_status(format!("Form exported to {p}"), false),
                Err(e) if e != "Cancelled" => self.set_status(format!("Excel export failed: {e}"), true),
                _ => {}
            },
            Err(e) => self.set_status(format!("Excel export failed: {e}"), true),
        }
    }

    fn download_form_pdf(&mut self) {
        self.recompute(false);
        let form = self.active_form();
        if form.rows.is_empty() {
            self.set_status("Compute a valid traverse or add rows to Form before exporting PDF.", true);
            return;
        }
        let res_ref = self.result.as_ref().and_then(|r| r.as_ref().ok());
        let pdf_bytes = build_form_pdf_bytes(&form, res_ref, &self.state.pdf_options);
        match self.save_file_bytes(
            "Traverse_Computation_Form.pdf",
            "PDF Document",
            &["pdf"],
            &pdf_bytes,
        ) {
            Ok(p) => self.set_status(format!("Form PDF downloaded to {p}"), false),
            Err(e) if e != "Cancelled" => self.set_status(format!("PDF export failed: {e}"), true),
            _ => {}
        }
    }

    fn print_form_pdf(&mut self) {
        self.recompute(false);
        let form = self.active_form();
        if form.rows.is_empty() {
            self.set_status("Compute a valid traverse or add rows to Form before printing.", true);
            return;
        }
        let res_ref = self.result.as_ref().and_then(|r| r.as_ref().ok());
        let pdf_bytes = build_form_pdf_bytes(&form, res_ref, &self.state.pdf_options);
        match print_pdf_bytes(&pdf_bytes) {
            Ok(msg) => self.set_status(msg, false),
            Err(e) => self.set_status(e, true),
        }
    }

    fn export_csv(&mut self) {
        self.recompute(false);
        let Some(Ok(res)) = &self.result else {
            self.set_status("Cannot export CSV: resolve validation errors first.", true);
            return;
        };
        let bytes = build_csv_bytes(res);
        match self.save_file_bytes("Traverse_Computation.csv", "CSV", &["csv"], &bytes) {
            Ok(p) => self.set_status(format!("CSV exported to {p}"), false),
            Err(e) if e != "Cancelled" => self.set_status(format!("CSV export failed: {e}"), true),
            _ => {}
        }
    }

    fn backup_workspace_json(&mut self) {
        let Ok(json) = serde_json::to_string_pretty(&self.state) else {
            self.set_status("Backup serialization failed", true);
            return;
        };
        match self.save_file_bytes(
            "Traverse_Workspace_Backup.json",
            "JSON Backup",
            &["json"],
            json.as_bytes(),
        ) {
            Ok(p) => self.set_status(format!("Workspace backed up to {p}"), false),
            Err(e) if e != "Cancelled" => self.set_status(format!("Backup failed: {e}"), true),
            _ => {}
        }
    }

    fn restore_workspace_json(&mut self) {
        match self.pick_file_bytes(
            "Restore Workspace Backup (.json)",
            "JSON Backup",
            &["json"],
            "Traverse_Workspace_Backup.json",
        ) {
            Ok((_name, bytes)) => match serde_json::from_slice::<PersistedAppState>(&bytes) {
                Ok(mut loaded) => {
                    if loaded.projects.is_empty() {
                        self.set_status("Backup contains no projects.", true);
                        return;
                    }
                    if !loaded
                        .projects
                        .iter()
                        .any(|p| p.id == loaded.active_project_id)
                    {
                        loaded.active_project_id = loaded.projects[0].id.clone();
                    }
                    self.state = loaded;
                    self.active_tab = ActiveTab::from_idx(self.state.active_tab_idx);
                    self.recompute(false);
                    self.persist_now();
                    self.set_status("Workspace backup restored!", false);
                }
                Err(e) => self.set_status(format!("Invalid backup JSON: {e}"), true),
            },
            Err(e) if e != "Cancelled" => self.set_status(e, true),
            _ => {}
        }
    }

    fn render_observations_tab(&mut self, ui: &mut egui::Ui) {
        let dark = self.state.dark_mode;
        let card_bg = if dark {
            egui::Color32::from_rgb(28, 32, 40)
        } else {
            egui::Color32::WHITE
        };
        let is_new = self.state.selected_version == AppVersion::New;
        let mut any_input_changed = false;
        let mut pending_angle_mode_switch: Option<AngleInputMode> = None;

        let mut scroll_area = egui::ScrollArea::vertical().id_salt("obs_scroll");
        if self.restore_scroll_pending && self.active_tab == ActiveTab::Observations {
            scroll_area = scroll_area.vertical_scroll_offset(self.state.scroll_offset_y);
            self.restore_scroll_pending = false;
        }
        let scroll_out = scroll_area.show(ui, |ui| {
            // Parameter Card
            egui::Frame::group(ui.style())
                .fill(card_bg)
                .inner_margin(egui::Margin::same(12.0))
                .show(ui, |ui| {
                    ui.set_width(ui.available_width());
                    ui.horizontal_wrapped(|ui| {
                        ui.heading("Project Parameters & Traverse Settings");
                        ui.add_space(12.0);
                        ui.label("Project:");
                        any_input_changed |= ui
                            .add(egui::TextEdit::singleline(&mut self.active_project_mut().project_name).desired_width(210.0))
                            .changed();
                    });
                    ui.add_space(6.0);

                    let proj = self.active_project_mut();
                    egui::Grid::new("init_params_grid")
                        .num_columns(6)
                        .spacing([10.0, 8.0])
                        .show(ui, |ui| {
                            ui.label("Computed By:");
                            any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.computed_by).desired_width(130.0)).changed();
                            ui.label("Checked By:");
                            any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.checked_by).desired_width(130.0)).changed();
                            ui.label("Date:");
                            any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.computation_date).desired_width(110.0)).changed();
                            ui.end_row();

                            if is_new {
                                ui.label("Location:");
                                any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.location).desired_width(130.0)).changed();
                                ui.label("Instrument:");
                                any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.instrument).desired_width(130.0)).changed();
                                ui.label("Units:");
                                egui::ComboBox::from_id_salt("dist_unit_combo")
                                    .selected_text(match proj.distance_unit {
                                        DistanceUnit::Meters => "Meters (m)",
                                        DistanceUnit::Feet => "Feet (ft)",
                                    })
                                    .show_ui(ui, |ui| {
                                        any_input_changed |= ui.selectable_value(&mut proj.distance_unit, DistanceUnit::Meters, "Meters (m)").changed();
                                        any_input_changed |= ui.selectable_value(&mut proj.distance_unit, DistanceUnit::Feet, "Feet (ft)").changed();
                                    });
                                ui.end_row();
                            }

                            if proj.angle_input_mode == AngleInputMode::DecimalDegrees && is_new {
                                ui.label("Start Bearing (Dec °):");
                                any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.init_bearing_decimal).desired_width(110.0)).changed();
                                ui.label("");
                                ui.label("");
                                ui.label("");
                                ui.label("");
                                ui.end_row();
                            } else {
                                ui.label("Init Bearing Deg (°):");
                                any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.init_bearing_deg).desired_width(80.0)).changed();
                                ui.label("Init Bearing Min ('):");
                                any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.init_bearing_min).desired_width(80.0)).changed();
                                ui.label("Init Bearing Sec (\"):");
                                any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.init_bearing_sec).desired_width(80.0)).changed();
                                ui.end_row();
                            }

                            let u = proj.distance_unit.abbr();
                            ui.label(format!("Start Easting ({u}):"));
                            any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.init_easting).desired_width(105.0)).changed();
                            ui.label(format!("Start Northing ({u}):"));
                            any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.init_northing).desired_width(105.0)).changed();
                            ui.label(format!("Start Elev ({u}, Opt.):"));
                            any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.init_elevation).desired_width(105.0)).changed();
                            ui.end_row();

                            if is_new && proj.traverse_type == TraverseType::Link {
                                any_input_changed |= ui.checkbox(&mut proj.has_closing_coords, "Known End Coords").changed();
                                ui.add_enabled_ui(proj.has_closing_coords, |ui| {
                                    any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.end_easting).hint_text("End E").desired_width(95.0)).changed();
                                    any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.end_northing).hint_text("End N").desired_width(95.0)).changed();
                                });
                                any_input_changed |= ui.checkbox(&mut proj.has_closing_bearing, "Known End Bearing").changed();
                                ui.add_enabled_ui(proj.has_closing_bearing, |ui| {
                                    if proj.angle_input_mode == AngleInputMode::DecimalDegrees {
                                        any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.end_bearing_decimal).hint_text("Deg").desired_width(85.0)).changed();
                                    } else {
                                        ui.horizontal(|ui| {
                                            any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.end_bearing_deg).hint_text("D").desired_width(36.0)).changed();
                                            any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.end_bearing_min).hint_text("M").desired_width(32.0)).changed();
                                            any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.end_bearing_sec).hint_text("S").desired_width(42.0)).changed();
                                        });
                                    }
                                });
                                ui.label("");
                                ui.end_row();
                            }
                        });

                    ui.add_space(8.0);
                    let mut cur_angle_mode = self.active_project().angle_input_mode;
                    let proj = self.active_project_mut();
                    ui.horizontal_wrapped(|ui| {
                        if is_new {
                            ui.label("Traverse Type:");
                            egui::ComboBox::from_id_salt("trav_type")
                                .selected_text(match proj.traverse_type {
                                    TraverseType::ClosedLoop => "Closed Loop",
                                    TraverseType::Link => "Link Traverse",
                                    TraverseType::Open => "Open Traverse",
                                })
                                .show_ui(ui, |ui| {
                                    any_input_changed |= ui.selectable_value(&mut proj.traverse_type, TraverseType::ClosedLoop, "Closed Loop").changed();
                                    any_input_changed |= ui.selectable_value(&mut proj.traverse_type, TraverseType::Link, "Link Traverse").changed();
                                    any_input_changed |= ui.selectable_value(&mut proj.traverse_type, TraverseType::Open, "Open Traverse").changed();
                                });
                        }

                        ui.label("Angle Type:");
                        egui::ComboBox::from_id_salt("angle_type")
                            .selected_text(match proj.angle_type {
                                AngleType::Interior => "Interior Angles",
                                AngleType::Exterior => "Exterior Angles",
                                AngleType::Deflection => "Deflection Angles",
                                AngleType::Bearing => "Bearing",
                                AngleType::Azimuth => "Azimuth",
                            })
                            .show_ui(ui, |ui| {
                                any_input_changed |= ui.selectable_value(&mut proj.angle_type, AngleType::Interior, "Interior Angles").changed();
                                any_input_changed |= ui.selectable_value(&mut proj.angle_type, AngleType::Exterior, "Exterior Angles").changed();
                                any_input_changed |= ui.selectable_value(&mut proj.angle_type, AngleType::Deflection, "Deflection Angles").changed();
                                if is_new {
                                    any_input_changed |= ui.selectable_value(&mut proj.angle_type, AngleType::Bearing, "Bearing").changed();
                                    any_input_changed |= ui.selectable_value(&mut proj.angle_type, AngleType::Azimuth, "Azimuth").changed();
                                }
                            });

                        if is_new {
                            ui.label("Angle Format:");
                            egui::ComboBox::from_id_salt("ang_fmt_mode")
                                .selected_text(match cur_angle_mode {
                                    AngleInputMode::Dms => "DMS (D° M' S\")",
                                    AngleInputMode::DecimalDegrees => "Decimal Degrees",
                                })
                                .show_ui(ui, |ui| {
                                    if ui.selectable_value(&mut cur_angle_mode, AngleInputMode::Dms, "DMS (D° M' S\")").changed() {
                                        pending_angle_mode_switch = Some(AngleInputMode::Dms);
                                    }
                                    if ui.selectable_value(&mut cur_angle_mode, AngleInputMode::DecimalDegrees, "Decimal Degrees").changed() {
                                        pending_angle_mode_switch = Some(AngleInputMode::DecimalDegrees);
                                    }
                                });

                            ui.label("Seconds:");
                            egui::ComboBox::from_id_salt("sec_prec")
                                .selected_text(match proj.seconds_precision {
                                    SecondsPrecision::WholeSeconds => "Whole Seconds",
                                    SecondsPrecision::DecimalSeconds => "Decimal Seconds",
                                })
                                .show_ui(ui, |ui| {
                                    any_input_changed |= ui.selectable_value(&mut proj.seconds_precision, SecondsPrecision::WholeSeconds, "Whole Seconds").changed();
                                    any_input_changed |= ui.selectable_value(&mut proj.seconds_precision, SecondsPrecision::DecimalSeconds, "Decimal Seconds").changed();
                                });
                        }

                        ui.label("Angle Obs:");
                        egui::ComboBox::from_id_salt("obs_dir")
                            .selected_text(match proj.obs_direction {
                                ObsDirection::Clockwise => "Clockwise (Right)",
                                ObsDirection::Anticlockwise => "Anticlockwise (Left)",
                            })
                            .show_ui(ui, |ui| {
                                any_input_changed |= ui.selectable_value(&mut proj.obs_direction, ObsDirection::Clockwise, "Clockwise (Right)").changed();
                                any_input_changed |= ui.selectable_value(&mut proj.obs_direction, ObsDirection::Anticlockwise, "Anticlockwise (Left)").changed();
                            });

                        ui.label("Traverse Dir:");
                        egui::ComboBox::from_id_salt("trav_dir")
                            .selected_text(match proj.traverse_direction {
                                TraverseDirection::Clockwise => "Clockwise Traverse",
                                TraverseDirection::Anticlockwise => "Anticlockwise Traverse",
                            })
                            .show_ui(ui, |ui| {
                                any_input_changed |= ui.selectable_value(&mut proj.traverse_direction, TraverseDirection::Clockwise, "Clockwise Traverse").changed();
                                any_input_changed |= ui.selectable_value(&mut proj.traverse_direction, TraverseDirection::Anticlockwise, "Anticlockwise Traverse").changed();
                            });

                        ui.label("Rule:");
                        egui::ComboBox::from_id_salt("adj_method")
                            .selected_text(match proj.adjustment_method {
                                AdjustmentMethod::Bowditch => "Bowditch (Compass)",
                                AdjustmentMethod::Transit => "Transit Rule",
                            })
                            .show_ui(ui, |ui| {
                                any_input_changed |= ui.selectable_value(&mut proj.adjustment_method, AdjustmentMethod::Bowditch, "Bowditch (Compass)").changed();
                                any_input_changed |= ui.selectable_value(&mut proj.adjustment_method, AdjustmentMethod::Transit, "Transit Rule").changed();
                            });

                        ui.label("Decimals:");
                        egui::ComboBox::from_id_salt("decimals")
                            .selected_text(format!("{} Decimals", proj.decimal_places))
                            .show_ui(ui, |ui| {
                                for d in 3..=6 {
                                    any_input_changed |= ui.selectable_value(&mut proj.decimal_places, d, format!("{d} Decimals")).changed();
                                }
                            });

                        if is_new {
                            ui.label("Tol Const a (\"):");
                            any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.tolerance_constant_a).desired_width(50.0)).changed();
                        } else {
                            ui.label("Max Ang. Err (\"):");
                            any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.max_angular_misclosure_sec).desired_width(55.0)).changed();
                        }

                        ui.label("Min Prec (1:X):");
                        any_input_changed |= ui.add(egui::TextEdit::singleline(&mut proj.min_relative_precision).desired_width(60.0)).changed();
                    });
                });

            ui.add_space(10.0);

            // Stations Table Card
            egui::Frame::group(ui.style())
                .fill(card_bg)
                .inner_margin(egui::Margin::same(12.0))
                .show(ui, |ui| {
                    ui.set_width(ui.available_width());
                    let mut do_compute = false;
                    let mut do_export_form = false;
                    ui.horizontal_wrapped(|ui| {
                        ui.heading("Station Observations");
                        ui.add_space(8.0);
                        if ui.button("+ Add Station").clicked() {
                            self.push_undo_if_changed();
                            self.active_project_mut().stations.push(StationInput::default());
                            any_input_changed = true;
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
                            do_compute = true;
                        }
                        if ui
                            .add(
                                egui::Button::new(
                                    egui::RichText::new("Export Form (.xlsx)").color(egui::Color32::WHITE),
                                )
                                .fill(egui::Color32::from_rgb(46, 125, 50)),
                            )
                            .clicked()
                        {
                            do_export_form = true;
                        }
                    });

                    ui.add_space(8.0);
                    let proj = self.active_project_mut();
                    let is_deflection = proj.angle_type == AngleType::Deflection;
                    let use_decimal = is_new && proj.angle_input_mode == AngleInputMode::DecimalDegrees;
                    let unit_abbr = proj.distance_unit.abbr();
                    let min_rows = if !is_new || proj.traverse_type == TraverseType::ClosedLoop { 3 } else { 1 };
                    let can_remove = proj.stations.len() > min_rows;
                    let mut remove_idx: Option<usize> = None;

                    egui::ScrollArea::horizontal().show(ui, |ui| {
                        egui::Grid::new("stations_table")
                            .striped(true)
                            .spacing([8.0, 6.0])
                            .show(ui, |ui| {
                                ui.strong("S.N");
                                ui.strong("Station");
                                if use_decimal {
                                    ui.strong("Angle (Dec °)");
                                } else {
                                    ui.strong("Deg (°)");
                                    ui.strong("Min (')");
                                    ui.strong("Sec (\")");
                                }
                                if is_deflection {
                                    ui.strong("Dir (R/L)");
                                }
                                ui.strong(format!("Distance ({unit_abbr})"));
                                ui.strong(format!("Elev ({unit_abbr}, Opt.)"));
                                ui.strong("Remarks (Opt.)");
                                ui.strong("");
                                ui.end_row();

                                for (i, st) in proj.stations.iter_mut().enumerate() {
                                    ui.label(format!("{}", i + 1));
                                    any_input_changed |= ui.add(egui::TextEdit::singleline(&mut st.station_name).desired_width(68.0)).changed();
                                    if use_decimal {
                                        any_input_changed |= ui.add(egui::TextEdit::singleline(&mut st.angle_decimal).desired_width(110.0)).changed();
                                    } else {
                                        any_input_changed |= ui.add(egui::TextEdit::singleline(&mut st.angle_deg).desired_width(55.0)).changed();
                                        any_input_changed |= ui.add(egui::TextEdit::singleline(&mut st.angle_min).desired_width(48.0)).changed();
                                        any_input_changed |= ui.add(egui::TextEdit::singleline(&mut st.angle_sec).desired_width(64.0)).changed();
                                    }
                                    if is_deflection {
                                        egui::ComboBox::from_id_salt(format!("defl_{i}"))
                                            .selected_text(if st.deflection_dir >= 0 { "R (+)" } else { "L (-)" })
                                            .width(60.0)
                                            .show_ui(ui, |ui| {
                                                any_input_changed |= ui.selectable_value(&mut st.deflection_dir, 1, "R (+)").changed();
                                                any_input_changed |= ui.selectable_value(&mut st.deflection_dir, -1, "L (-)").changed();
                                            });
                                    }
                                    any_input_changed |= ui.add(egui::TextEdit::singleline(&mut st.distance).desired_width(84.0)).changed();
                                    any_input_changed |= ui.add(egui::TextEdit::singleline(&mut st.elevation).desired_width(84.0)).changed();
                                    any_input_changed |= ui.add(egui::TextEdit::singleline(&mut st.remarks).desired_width(125.0)).changed();
                                    if ui.add_enabled(can_remove, egui::Button::new("🗑")).clicked() {
                                        remove_idx = Some(i);
                                    }
                                    ui.end_row();
                                }
                            });
                    });

                    if let Some(idx) = remove_idx {
                        self.push_undo_if_changed();
                        self.active_project_mut().stations.remove(idx);
                        any_input_changed = true;
                    }
                    if do_compute {
                        self.recompute(true);
                        self.persist_now();
                    }
                    if do_export_form {
                        self.export_form_excel();
                    }
                });

            // New Mode Angle Adjustment Panel + Quick Summary + Global Self-Check Panel
            if let Some(Ok(res)) = &self.result {
                if is_new {
                    ui.add_space(10.0);
                    self.render_angle_adjustment_card(ui, res, dark);
                }

                ui.add_space(10.0);
                let p = res.decimal_places;
                let u = res.distance_unit.abbr();
                let sum_bg = if dark {
                    egui::Color32::from_rgb(27, 48, 36)
                } else {
                    egui::Color32::from_rgb(232, 245, 233)
                };
                egui::Frame::group(ui.style())
                    .fill(sum_bg)
                    .inner_margin(egui::Margin::same(12.0))
                    .show(ui, |ui| {
                        ui.set_width(ui.available_width());
                        ui.horizontal_wrapped(|ui| {
                            let metrics = [
                                ("Misclosure (Theory−Obs)", format!("{} ({:+.2}\")", res.misclosure_dms, res.theoretical_minus_observed_sec)),
                                ("Total Distance", format!("{:.p$} {u}", res.total_distance)),
                                ("Linear Misclosure", format!("{:.4} {u}", res.linear_misclosure)),
                                ("Closing Line", format!("{:.4} {u} @ {}", res.closing_line_distance, res.closing_line_bearing_dms)),
                                (
                                    "Precision Ratio",
                                    if res.is_exact_closure {
                                        "Exact".to_string()
                                    } else if res.relative_precision_denom > 0.0 {
                                        format!("1 : {:.0}", res.relative_precision_denom)
                                    } else {
                                        "N/A".to_string()
                                    },
                                ),
                                ("Σ Adj ΔE", format!("{:.p$} {u}", res.sum_disp_adj_delta_e)),
                                ("Σ Adj ΔN", format!("{:.p$} {u}", res.sum_disp_adj_delta_n)),
                                (
                                    &format!("Area ({})", res.distance_unit.area_unit()),
                                    format!("{:.3} ({:.5} {})", res.area_sq_m, res.area_hectares, res.distance_unit.large_area_unit()),
                                ),
                            ];
                            for (label, val) in metrics {
                                ui.vertical(|ui| {
                                    ui.label(egui::RichText::new(label).size(11.0).color(egui::Color32::GRAY));
                                    ui.label(egui::RichText::new(val).strong().size(13.0));
                                });
                                ui.add_space(14.0);
                            }
                        });
                    });
            }

            if is_new {
                if let Some(res) = &self.result {
                    ui.add_space(10.0);
                    render_self_check_panel(ui, res, dark);
                }
            }
        });

        self.state.scroll_offset_y = scroll_out.state.offset.y;

        if let Some(mode) = pending_angle_mode_switch {
            self.toggle_angle_input_mode(mode);
        } else if any_input_changed {
            self.push_undo_if_changed();
            if self.state.live_recalc {
                self.recompute(false);
            }
        }
    }

    fn render_angle_adjustment_card(&self, ui: &mut egui::Ui, res: &TraverseResult, dark: bool) {
        let card_bg = if dark {
            egui::Color32::from_rgb(26, 36, 48)
        } else {
            egui::Color32::from_rgb(240, 247, 255)
        };
        egui::Frame::group(ui.style())
            .fill(card_bg)
            .inner_margin(egui::Margin::same(12.0))
            .show(ui, |ui| {
                ui.set_width(ui.available_width());
                ui.horizontal_wrapped(|ui| {
                    ui.strong("Angle Adjustment Engine (Exact & Whole-Second Distribution)");
                    ui.add_space(8.0);
                    let (badge, col) = if res.angular_pass {
                        ("PASS", egui::Color32::from_rgb(46, 125, 50))
                    } else {
                        ("FAIL", egui::Color32::from_rgb(198, 40, 40))
                    };
                    egui::Frame::none()
                        .fill(col)
                        .rounding(4.0)
                        .inner_margin(egui::Margin::symmetric(8.0, 2.0))
                        .show(ui, |ui| {
                            ui.label(egui::RichText::new(badge).color(egui::Color32::WHITE).strong().size(11.5));
                        });
                    ui.label(format!("Tolerance: ±{:.2}\"", res.allowable_misclosure_sec));
                });
                ui.add_space(6.0);

                ui.horizontal_wrapped(|ui| {
                    ui.monospace(format!("Observed Sum: {}", res.sum_obs_dms));
                    ui.label("|");
                    ui.monospace(format!("Theoretical Sum: {}", res.theoretical_sum_dms));
                    ui.label("|");
                    ui.monospace(format!(
                        "Misclosure (Theory − Obs): {} ({:+.2}\")",
                        res.misclosure_dms, res.theoretical_minus_observed_sec
                    ));
                    ui.label("|");
                    ui.monospace(format!(
                        "(a) Exact Equal Corr: {:+.3}\" each",
                        res.exact_corr_per_angle_sec
                    ));
                });
                ui.add_space(4.0);
                ui.monospace(format!(
                    "(b) Sum Exact Adjusted = {}   |   Sum Whole-Second Adjusted = {}",
                    res.sum_corr_exact_dms, res.sum_corr_whole_dms
                ));
                ui.add_space(6.0);

                egui::ScrollArea::horizontal().show(ui, |ui| {
                    egui::Grid::new("angle_adj_mini_grid")
                        .striped(true)
                        .spacing([14.0, 4.0])
                        .show(ui, |ui| {
                            ui.strong("Station");
                            ui.strong("Observed");
                            ui.strong("(a) Exact Corr");
                            ui.strong("(a) Exact Adjusted");
                            ui.strong("(b) Whole Corr");
                            ui.strong("(b) Whole Adjusted");
                            ui.end_row();
                            for s in &res.stations {
                                ui.label(&s.station_name);
                                ui.monospace(&s.obs_angle_dms);
                                ui.monospace(format!("{:+.2}\"", s.exact_angle_corr_sec));
                                ui.monospace(&s.corr_angle_exact_dms);
                                ui.monospace(format!("{:+}\"", s.whole_angle_corr_sec));
                                ui.monospace(&s.corr_angle_whole_dms);
                                ui.end_row();
                            }
                        });
                });
            });
    }

    fn handle_shortcuts(&mut self, ctx: &egui::Context) {
        let (undo, redo, save, compute, new_proj, open_proj, print_pdf) = ctx.input(|i| {
            let cmd = i.modifiers.command || i.modifiers.ctrl;
            let shift = i.modifiers.shift;
            (
                cmd && !shift && i.key_pressed(egui::Key::Z),
                cmd && (i.key_pressed(egui::Key::Y) || (shift && i.key_pressed(egui::Key::Z))),
                cmd && i.key_pressed(egui::Key::S),
                cmd && i.key_pressed(egui::Key::Enter),
                cmd && i.key_pressed(egui::Key::N),
                cmd && i.key_pressed(egui::Key::O),
                cmd && i.key_pressed(egui::Key::P),
            )
        });
        if undo {
            self.undo();
        }
        if redo {
            self.redo();
        }
        if save {
            self.save_project();
        }
        if compute {
            self.recompute(true);
            self.persist_now();
        }
        if new_proj {
            self.confirm_new_open = true;
        }
        if open_proj {
            self.open_project();
        }
        if print_pdf {
            self.download_form_pdf();
        }
    }
}

impl eframe::App for TraverseApp {
    fn on_exit(&mut self, _gl: Option<&eframe::glow::Context>) {
        self.persist_now();
    }

    fn update(&mut self, ctx: &egui::Context, _frame: &mut eframe::Frame) {
        self.handle_shortcuts(ctx);

        // Continuous debounced auto-save
        if let Some(t) = self.dirty_since {
            if t.elapsed().as_secs_f32() >= 0.7 {
                self.persist_now();
            }
        }

        // Confirmation dialog before clearing ("New")
        if self.confirm_new_open {
            egui::Window::new("Confirm New Blank Traverse")
                .collapsible(false)
                .resizable(false)
                .show(ctx, |ui| {
                    ui.label("Clear the current project inputs and start a new blank traverse?");
                    ui.label("Your previous calculations remain available in History if saved.");
                    ui.add_space(8.0);
                    ui.horizontal(|ui| {
                        if ui.button("Yes, Clear & Start New").clicked() {
                            self.confirm_new_open = false;
                            self.reset_active_to_blank();
                        }
                        if ui.button("Cancel").clicked() {
                            self.confirm_new_open = false;
                        }
                    });
                });
        }

        // Import mapping/preview modal
        if let Some(mut session) = self.import_session.take() {
            match render_import_preview_window(ctx, &mut session) {
                ImportModalAction::Cancel => {
                    self.set_status("Import cancelled", false);
                }
                ImportModalAction::ImportValidOnly => {
                    let (stations, mode) = session.to_station_inputs(true);
                    if stations.is_empty() {
                        self.set_status("No valid rows selected to import.", true);
                        self.import_session = Some(session);
                    } else {
                        self.push_undo_if_changed();
                        let pid = self.state.active_project_id.clone();
                        let proj = self.active_project_mut();
                        proj.stations = stations;
                        proj.angle_input_mode = mode;
                        if !session.start_easting.is_empty() {
                            proj.init_easting = session.start_easting;
                        }
                        if !session.start_northing.is_empty() {
                            proj.init_northing = session.start_northing;
                        }
                        self.state.forms.remove(&pid);
                        self.state.selected_version = AppVersion::New;
                        self.recompute(true);
                        self.persist_now();
                        self.set_status(
                            format!("Imported {} valid stations and computed!", self.active_project().stations.len()),
                            false,
                        );
                    }
                }
                ImportModalAction::ImportAll => {
                    let (stations, mode) = session.to_station_inputs(false);
                    self.push_undo_if_changed();
                    let pid = self.state.active_project_id.clone();
                    let proj = self.active_project_mut();
                    proj.stations = stations;
                    proj.angle_input_mode = mode;
                    if !session.start_easting.is_empty() {
                        proj.init_easting = session.start_easting;
                    }
                    if !session.start_northing.is_empty() {
                        proj.init_northing = session.start_northing;
                    }
                    self.state.forms.remove(&pid);
                    self.state.selected_version = AppVersion::New;
                    self.recompute(true);
                    self.persist_now();
                    self.set_status("Imported selected rows", false);
                }
                ImportModalAction::None => {
                    self.import_session = Some(session);
                }
            }
        }

        egui::TopBottomPanel::top("top_bar").show(ctx, |ui| {
            ui.add_space(4.0);
            ui.horizontal_wrapped(|ui| {
                ui.label(
                    egui::RichText::new("Traverse Calculator")
                        .strong()
                        .size(16.0)
                        .color(if self.state.dark_mode {
                            egui::Color32::from_rgb(100, 181, 246)
                        } else {
                            egui::Color32::from_rgb(13, 71, 161)
                        }),
                );

                // Active Version Selector & Badge
                let ver_col = if self.state.selected_version == AppVersion::New {
                    egui::Color32::from_rgb(46, 125, 50)
                } else {
                    egui::Color32::from_rgb(106, 27, 154)
                };
                egui::Frame::none()
                    .fill(ver_col)
                    .rounding(4.0)
                    .inner_margin(egui::Margin::symmetric(6.0, 2.0))
                    .show(ui, |ui| {
                        ui.label(
                            egui::RichText::new(match self.state.selected_version {
                                AppVersion::New => "ACTIVE: New / Advanced",
                                AppVersion::Legacy => "ACTIVE: Legacy / Classic",
                            })
                            .color(egui::Color32::WHITE)
                            .strong()
                            .size(11.0),
                        );
                    });

                let mut sel_ver = self.state.selected_version;
                egui::ComboBox::from_id_salt("version_selector")
                    .selected_text(match sel_ver {
                        AppVersion::New => "New / Advanced version",
                        AppVersion::Legacy => "Legacy / Classic version",
                    })
                    .show_ui(ui, |ui| {
                        ui.selectable_value(&mut sel_ver, AppVersion::New, "New / Advanced version");
                        ui.selectable_value(&mut sel_ver, AppVersion::Legacy, "Legacy / Classic version");
                    });
                if sel_ver != self.state.selected_version {
                    self.state.selected_version = sel_ver;
                    self.recompute(false);
                    self.persist_now();
                }

                ui.separator();
                if ui.button("New").on_hover_text("Ctrl+N").clicked() {
                    self.confirm_new_open = true;
                }
                if ui.button("Open").on_hover_text("Ctrl+O").clicked() {
                    self.open_project();
                }
                if ui.button("Save").on_hover_text("Ctrl+S").clicked() {
                    self.save_project();
                }
                if ui
                    .add_enabled(self.undo_stack.can_undo(), egui::Button::new("↶ Undo"))
                    .on_hover_text("Ctrl+Z")
                    .clicked()
                {
                    self.undo();
                }
                if ui
                    .add_enabled(self.undo_stack.can_redo(), egui::Button::new("↷ Redo"))
                    .on_hover_text("Ctrl+Y")
                    .clicked()
                {
                    self.redo();
                }
                if ui.button("Import XLSX/CSV").clicked() {
                    self.import_spreadsheet();
                }
                if ui.button("Template (.xlsx)").clicked() {
                    self.download_template_xlsx();
                }
                if ui.button("Export Form (.xlsx)").clicked() {
                    self.export_form_excel();
                }
                if ui.button("Download PDF").on_hover_text("Ctrl+P").clicked() {
                    self.download_form_pdf();
                }
                if ui.button("CSV").clicked() {
                    self.export_csv();
                }
                if ui.button("Sample").clicked() {
                    self.load_sample();
                }
                if ui.button("5-Sided Test").clicked() {
                    self.load_section11_test_data();
                }
                if ui.checkbox(&mut self.state.live_recalc, "Live").changed() {
                    self.mark_dirty();
                }
                let theme_lbl = if self.state.dark_mode { "☀ Light" } else { "🌙 Dark" };
                if ui.button(theme_lbl).clicked() {
                    self.state.dark_mode = !self.state.dark_mode;
                    self.apply_theme(ctx);
                    self.persist_now();
                }
            });

            ui.separator();
            egui::ScrollArea::horizontal().id_salt("tab_bar_scroll").show(ui, |ui| {
                ui.horizontal(|ui| {
                    let prev = self.active_tab;
                    ui.selectable_value(&mut self.active_tab, ActiveTab::Observations, "1. Observations");
                    ui.selectable_value(&mut self.active_tab, ActiveTab::Form, "2. Form");
                    ui.selectable_value(&mut self.active_tab, ActiveTab::Steps, "3. 18 Steps");
                    ui.selectable_value(&mut self.active_tab, ActiveTab::Plot, "4. Plot");
                    ui.selectable_value(&mut self.active_tab, ActiveTab::Coordinates, "5. Coordinates");
                    ui.selectable_value(&mut self.active_tab, ActiveTab::Converter, "6. Converter");
                    ui.selectable_value(
                        &mut self.active_tab,
                        ActiveTab::HistoryProjects,
                        format!("7. Projects & History ({})", self.state.history.len()),
                    );
                    if self.active_tab != prev {
                        self.mark_dirty();
                    }
                });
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
                ActiveTab::Form => {
                    let pid = self.state.active_project_id.clone();
                    let mut form = self
                        .state
                        .forms
                        .get(&pid)
                        .cloned()
                        .unwrap_or_default();
                    let has_calc = matches!(self.result, Some(Ok(_)));
                    let mut pdf_opts = self.state.pdf_options.clone();
                    let action = render_editable_form_tab(
                        ui,
                        &mut form,
                        &mut pdf_opts,
                        has_calc,
                        self.state.dark_mode,
                    );
                    if pdf_opts != self.state.pdf_options {
                        self.state.pdf_options = pdf_opts;
                        self.mark_dirty();
                    }
                    let form_changed = self.state.forms.get(&pid) != Some(&form);
                    if form_changed {
                        self.state.forms.insert(pid.clone(), form);
                        self.push_undo_if_changed();
                    }

                    match action {
                        FormAction::SyncFromCalc => {
                            if let Some(Ok(res)) = self.result.clone() {
                                self.push_undo_if_changed();
                                let synced = EditableForm::from_calculation(self.active_project(), &res);
                                self.state.forms.insert(pid, synced);
                                self.persist_now();
                                self.set_status("Form synchronized from latest calculation.", false);
                            }
                        }
                        FormAction::DownloadPdf => self.download_form_pdf(),
                        FormAction::PrintPdf => self.print_form_pdf(),
                        FormAction::ExportXlsx => self.export_form_excel(),
                        _ => {}
                    }
                }
                ActiveTab::Steps => {
                    if let Some(Ok(res)) = &self.result {
                        render_steps_tab(ui, res, self.state.dark_mode);
                    } else {
                        ui.centered_and_justified(|ui| {
                            ui.label("Compute a valid traverse to view the 18 numerical steps.");
                        });
                    }
                }
                ActiveTab::Plot => {
                    if let Some(Ok(res)) = &self.result {
                        render_plot_tab(ui, res, &mut self.plot_state, self.state.dark_mode);
                    } else {
                        ui.centered_and_justified(|ui| {
                            ui.label("Compute a valid traverse to view the traverse plot.");
                        });
                    }
                }
                ActiveTab::Coordinates => {
                    if let Some(Ok(res)) = &self.result {
                        if let Some(msg) = render_coords_tab(ui, res) {
                            self.set_status(msg, false);
                        }
                    } else {
                        ui.centered_and_justified(|ui| {
                            ui.label("Compute a valid traverse to view the coordinate list.");
                        });
                    }
                }
                ActiveTab::Converter => {
                    render_converter_tab(ui, &mut self.converter_state);
                }
                ActiveTab::HistoryProjects => {
                    let active_id = self.state.active_project_id.clone();
                    let action = render_projects_history_tab(
                        ui,
                        &mut self.state.projects,
                        &active_id,
                        &mut self.state.history,
                        &mut self.history_tab_state,
                    );
                    match action {
                        HistoryProjectAction::SwitchProject(idx) => {
                            if let Some(p) = self.state.projects.get(idx) {
                                self.state.active_project_id = p.id.clone();
                                self.recompute(false);
                                self.last_snapshot = Some(self.current_snapshot());
                                self.persist_now();
                            }
                        }
                        HistoryProjectAction::NewProject => {
                            let mut np = TraverseProject::default();
                            np.id = unique_id("proj");
                            np.project_name = format!("Traverse {}", self.state.projects.len() + 1);
                            self.state.active_project_id = np.id.clone();
                            self.state.projects.push(np);
                            self.result = None;
                            self.active_tab = ActiveTab::Observations;
                            self.persist_now();
                        }
                        HistoryProjectAction::DuplicateProject(idx) => {
                            if let Some(src) = self.state.projects.get(idx).cloned() {
                                let mut dup = src;
                                dup.id = unique_id("proj");
                                dup.project_name = format!("{} (Copy)", dup.project_name);
                                self.state.active_project_id = dup.id.clone();
                                self.state.projects.push(dup);
                                self.recompute(false);
                                self.persist_now();
                            }
                        }
                        HistoryProjectAction::DeleteProject(idx) => {
                            if self.state.projects.len() > 1 && idx < self.state.projects.len() {
                                let removed = self.state.projects.remove(idx);
                                self.state.forms.remove(&removed.id);
                                if self.state.active_project_id == removed.id {
                                    self.state.active_project_id = self.state.projects[0].id.clone();
                                    self.recompute(false);
                                }
                                self.persist_now();
                            }
                        }
                        HistoryProjectAction::SaveHistorySnapshot => {
                            let proj = self.active_project().clone();
                            if let Some(Ok(res)) = &self.result {
                                let res_clone = res.clone();
                                self.record_history_entry(&proj, &res_clone);
                                self.persist_now();
                                self.set_status("Saved snapshot to History", false);
                            } else {
                                self.set_status("Compute a valid traverse before saving snapshot.", true);
                            }
                        }
                        HistoryProjectAction::OpenHistory(idx) => {
                            if let Some(entry) = self.state.history.get(idx).cloned() {
                                self.push_undo_if_changed();
                                let pid = self.state.active_project_id.clone();
                                let mut proj = entry.project;
                                proj.id = pid.clone();
                                *self.active_project_mut() = proj;
                                self.state.forms.insert(pid, entry.form);
                                self.state.selected_version = entry.version;
                                self.active_tab = ActiveTab::Observations;
                                self.recompute(false);
                                self.persist_now();
                                self.set_status(format!("Restored '{}'", entry.project_name), false);
                            }
                        }
                        HistoryProjectAction::DuplicateHistory(idx) => {
                            if let Some(mut entry) = self.state.history.get(idx).cloned() {
                                entry.id = unique_id("hist");
                                entry.timestamp = now_timestamp();
                                entry.project_name = format!("{} (Copy)", entry.project_name);
                                self.state.history.push(entry);
                                self.persist_now();
                            }
                        }
                        HistoryProjectAction::DeleteHistory(idx) => {
                            if idx < self.state.history.len() {
                                self.state.history.remove(idx);
                                self.persist_now();
                            }
                        }
                        HistoryProjectAction::BackupJson => self.backup_workspace_json(),
                        HistoryProjectAction::RestoreJson => self.restore_workspace_json(),
                        HistoryProjectAction::None => {}
                    }
                }
            }
        });
    }
}
