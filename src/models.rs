use std::collections::HashMap;

use serde::{Deserialize, Serialize};

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
pub enum AppVersion {
    Legacy,
    New,
}

impl Default for AppVersion {
    fn default() -> Self {
        Self::New
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
pub enum TraverseType {
    ClosedLoop,
    Link,
    Open,
}

impl Default for TraverseType {
    fn default() -> Self {
        Self::ClosedLoop
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
#[repr(i32)]
pub enum AngleType {
    Interior = 0,
    Exterior = 1,
    Deflection = 2,
    Bearing = 3,
    Azimuth = 4,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
pub enum AngleInputMode {
    Dms,
    DecimalDegrees,
}

impl Default for AngleInputMode {
    fn default() -> Self {
        Self::Dms
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
pub enum DistanceUnit {
    Meters,
    Feet,
}

impl Default for DistanceUnit {
    fn default() -> Self {
        Self::Meters
    }
}

impl DistanceUnit {
    pub fn abbr(self) -> &'static str {
        match self {
            Self::Meters => "m",
            Self::Feet => "ft",
        }
    }

    pub fn area_unit(self) -> &'static str {
        match self {
            Self::Meters => "m²",
            Self::Feet => "sq ft",
        }
    }

    pub fn large_area_unit(self) -> &'static str {
        match self {
            Self::Meters => "ha",
            Self::Feet => "acres",
        }
    }

    pub fn large_area_divisor(self) -> f64 {
        match self {
            Self::Meters => 10_000.0,
            Self::Feet => 43_560.0,
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
pub enum SecondsPrecision {
    WholeSeconds,
    DecimalSeconds,
}

impl Default for SecondsPrecision {
    fn default() -> Self {
        Self::DecimalSeconds
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
#[repr(i32)]
pub enum ObsDirection {
    Clockwise = 0,
    Anticlockwise = 1,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
#[repr(i32)]
pub enum TraverseDirection {
    Clockwise = 0,
    Anticlockwise = 1,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
#[repr(i32)]
pub enum AdjustmentMethod {
    Bowditch = 0,
    Transit = 1,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct StationInput {
    #[serde(default)]
    pub station_name: String,
    #[serde(default)]
    pub angle_deg: String,
    #[serde(default)]
    pub angle_min: String,
    #[serde(default)]
    pub angle_sec: String,
    #[serde(default)]
    pub angle_decimal: String,
    #[serde(default = "default_deflection_dir")]
    pub deflection_dir: i32,
    #[serde(default)]
    pub distance: String,
    #[serde(default)]
    pub elevation: String,
    #[serde(default)]
    pub remarks: String,
}

fn default_deflection_dir() -> i32 {
    1
}

impl Default for StationInput {
    fn default() -> Self {
        Self {
            station_name: String::new(),
            angle_deg: String::new(),
            angle_min: String::new(),
            angle_sec: String::new(),
            angle_decimal: String::new(),
            deflection_dir: 1,
            distance: String::new(),
            elevation: String::new(),
            remarks: String::new(),
        }
    }
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct TraverseProject {
    #[serde(default = "default_project_id")]
    pub id: String,
    #[serde(default = "default_project_name")]
    pub project_name: String,
    #[serde(default)]
    pub location: String,
    #[serde(default)]
    pub instrument: String,
    #[serde(default)]
    pub computed_by: String,
    #[serde(default)]
    pub checked_by: String,
    #[serde(default)]
    pub computation_date: String,
    #[serde(default)]
    pub init_bearing_deg: String,
    #[serde(default)]
    pub init_bearing_min: String,
    #[serde(default)]
    pub init_bearing_sec: String,
    #[serde(default)]
    pub init_bearing_decimal: String,
    #[serde(default)]
    pub init_easting: String,
    #[serde(default)]
    pub init_northing: String,
    #[serde(default)]
    pub init_elevation: String,
    #[serde(default)]
    pub has_closing_bearing: bool,
    #[serde(default)]
    pub end_bearing_deg: String,
    #[serde(default)]
    pub end_bearing_min: String,
    #[serde(default)]
    pub end_bearing_sec: String,
    #[serde(default)]
    pub end_bearing_decimal: String,
    #[serde(default)]
    pub has_closing_coords: bool,
    #[serde(default)]
    pub end_easting: String,
    #[serde(default)]
    pub end_northing: String,
    #[serde(default = "default_max_ang")]
    pub max_angular_misclosure_sec: String,
    #[serde(default = "default_tolerance_a")]
    pub tolerance_constant_a: String,
    #[serde(default = "default_min_prec")]
    pub min_relative_precision: String,
    #[serde(default)]
    pub traverse_type: TraverseType,
    pub angle_type: AngleType,
    #[serde(default)]
    pub angle_input_mode: AngleInputMode,
    #[serde(default)]
    pub distance_unit: DistanceUnit,
    #[serde(default)]
    pub seconds_precision: SecondsPrecision,
    pub obs_direction: ObsDirection,
    pub traverse_direction: TraverseDirection,
    pub adjustment_method: AdjustmentMethod,
    #[serde(default = "default_decimals")]
    pub decimal_places: usize,
    #[serde(default)]
    pub stations: Vec<StationInput>,
}

fn default_project_id() -> String {
    "default-project".to_string()
}
fn default_project_name() -> String {
    "Untitled Traverse".to_string()
}
fn default_max_ang() -> String {
    "300".to_string()
}
fn default_tolerance_a() -> String {
    "60".to_string()
}
fn default_min_prec() -> String {
    "0".to_string()
}
fn default_decimals() -> usize {
    3
}

impl Default for TraverseProject {
    fn default() -> Self {
        Self {
            id: default_project_id(),
            project_name: default_project_name(),
            location: String::new(),
            instrument: String::new(),
            computed_by: String::new(),
            checked_by: String::new(),
            computation_date: String::new(),
            init_bearing_deg: String::new(),
            init_bearing_min: String::new(),
            init_bearing_sec: String::new(),
            init_bearing_decimal: String::new(),
            init_easting: String::new(),
            init_northing: String::new(),
            init_elevation: String::new(),
            has_closing_bearing: false,
            end_bearing_deg: String::new(),
            end_bearing_min: String::new(),
            end_bearing_sec: String::new(),
            end_bearing_decimal: String::new(),
            has_closing_coords: false,
            end_easting: String::new(),
            end_northing: String::new(),
            max_angular_misclosure_sec: default_max_ang(),
            tolerance_constant_a: default_tolerance_a(),
            min_relative_precision: default_min_prec(),
            traverse_type: TraverseType::ClosedLoop,
            angle_type: AngleType::Interior,
            angle_input_mode: AngleInputMode::Dms,
            distance_unit: DistanceUnit::Meters,
            seconds_precision: SecondsPrecision::DecimalSeconds,
            obs_direction: ObsDirection::Clockwise,
            traverse_direction: TraverseDirection::Anticlockwise,
            adjustment_method: AdjustmentMethod::Bowditch,
            decimal_places: 3,
            stations: vec![StationInput::default(); 4],
        }
    }
}

impl TraverseProject {
    pub fn create_sample() -> Self {
        Self {
            id: "sample-traverse".to_string(),
            project_name: "Campus Closed Traverse (Sample)".to_string(),
            location: "Bharatpur-10, Chitwan".to_string(),
            instrument: "Total Station (2\")".to_string(),
            computed_by: String::new(),
            checked_by: String::new(),
            computation_date: String::new(),
            init_bearing_deg: "72".to_string(),
            init_bearing_min: "15".to_string(),
            init_bearing_sec: "20".to_string(),
            init_bearing_decimal: "72.255556".to_string(),
            init_easting: "1000.000".to_string(),
            init_northing: "1000.000".to_string(),
            init_elevation: "256.450".to_string(),
            has_closing_bearing: false,
            end_bearing_deg: String::new(),
            end_bearing_min: String::new(),
            end_bearing_sec: String::new(),
            end_bearing_decimal: String::new(),
            has_closing_coords: false,
            end_easting: String::new(),
            end_northing: String::new(),
            max_angular_misclosure_sec: "300".to_string(),
            tolerance_constant_a: "60".to_string(),
            min_relative_precision: "1000".to_string(),
            traverse_type: TraverseType::ClosedLoop,
            angle_type: AngleType::Interior,
            angle_input_mode: AngleInputMode::Dms,
            distance_unit: DistanceUnit::Meters,
            seconds_precision: SecondsPrecision::DecimalSeconds,
            obs_direction: ObsDirection::Clockwise,
            traverse_direction: TraverseDirection::Anticlockwise,
            adjustment_method: AdjustmentMethod::Bowditch,
            decimal_places: 3,
            stations: vec![
                StationInput {
                    station_name: "A".into(),
                    angle_deg: "108".into(),
                    angle_min: "24".into(),
                    angle_sec: "15".into(),
                    angle_decimal: "108.404167".into(),
                    deflection_dir: 1,
                    distance: "120.000".into(),
                    elevation: "256.450".into(),
                    remarks: "BM-1".into(),
                },
                StationInput {
                    station_name: "B".into(),
                    angle_deg: "104".into(),
                    angle_min: "18".into(),
                    angle_sec: "35".into(),
                    angle_decimal: "104.309722".into(),
                    deflection_dir: 1,
                    distance: "100.000".into(),
                    elevation: "257.120".into(),
                    remarks: String::new(),
                },
                StationInput {
                    station_name: "C".into(),
                    angle_deg: "112".into(),
                    angle_min: "42".into(),
                    angle_sec: "10".into(),
                    angle_decimal: "112.702778".into(),
                    deflection_dir: 1,
                    distance: "115.000".into(),
                    elevation: String::new(),
                    remarks: "No level obs".into(),
                },
                StationInput {
                    station_name: "D".into(),
                    angle_deg: "106".into(),
                    angle_min: "51".into(),
                    angle_sec: "25".into(),
                    angle_decimal: "106.856944".into(),
                    deflection_dir: 1,
                    distance: "107.730".into(),
                    elevation: "255.890".into(),
                    remarks: String::new(),
                },
                StationInput {
                    station_name: "E".into(),
                    angle_deg: "107".into(),
                    angle_min: "43".into(),
                    angle_sec: "50".into(),
                    angle_decimal: "107.730556".into(),
                    deflection_dir: 1,
                    distance: "108.165".into(),
                    elevation: "256.100".into(),
                    remarks: String::new(),
                },
            ],
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
pub enum SelfCheckStatus {
    Pass,
    Warn,
    Fail,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct SelfCheckItem {
    pub label: String,
    pub status: SelfCheckStatus,
    pub detail: String,
}

#[derive(Debug, Clone)]
pub struct StationResult {
    pub index: usize,
    pub station_name: String,
    pub line_name: String,
    pub obs_angle_deg: f64,
    pub obs_angle_dms: String,
    pub angle_correction_deg: f64,
    pub exact_angle_corr_sec: f64,
    pub whole_angle_corr_sec: i64,
    pub corr_angle_deg: f64,
    pub corr_angle_dms: String,
    pub corr_angle_exact_dms: String,
    pub corr_angle_whole_dms: String,
    pub bearing_deg: f64,
    pub bearing_dms: String,
    pub distance: f64,
    pub delta_e_raw: f64,
    pub delta_n_raw: f64,
    pub corr_e_raw: f64,
    pub corr_n_raw: f64,
    pub adj_delta_e_raw: f64,
    pub adj_delta_n_raw: f64,
    pub rounding_adj_e: f64,
    pub rounding_adj_n: f64,
    pub disp_adj_delta_e: f64,
    pub disp_adj_delta_n: f64,
    pub easting_raw: f64,
    pub northing_raw: f64,
    pub disp_easting: f64,
    pub disp_northing: f64,
    pub next_easting_raw: f64,
    pub next_northing_raw: f64,
    pub disp_next_easting: f64,
    pub disp_next_northing: f64,
    pub elevation: Option<f64>,
    pub area_term_en: f64,
    pub area_term_ne: f64,
    pub remarks: String,
}

#[derive(Debug, Clone)]
pub struct TraverseResult {
    pub version_used: AppVersion,
    pub traverse_type: TraverseType,
    pub distance_unit: DistanceUnit,
    pub seconds_precision: SecondsPrecision,
    pub warning_message: String,
    pub decimal_places: usize,
    pub adjustment_method: AdjustmentMethod,
    pub angle_type: AngleType,
    pub obs_direction: ObsDirection,
    pub traverse_direction: TraverseDirection,

    pub sum_obs_angles_deg: f64,
    pub sum_obs_dms: String,
    pub theoretical_angle_sum_deg: f64,
    pub theoretical_sum_dms: String,
    pub angular_misclosure_deg: f64,
    pub angular_misclosure_sec: f64,
    pub theoretical_minus_observed_deg: f64,
    pub theoretical_minus_observed_sec: f64,
    pub misclosure_dms: String,
    pub angle_correction_per_stn_deg: f64,
    pub exact_corr_per_angle_sec: f64,
    pub whole_corr_distribution: Vec<i64>,
    pub sum_corr_angles_deg: f64,
    pub sum_corr_exact_dms: String,
    pub sum_corr_whole_dms: String,
    pub allowable_misclosure_sec: f64,
    pub angular_pass: bool,
    pub init_bearing_deg: f64,
    pub init_bearing_dms: String,
    pub closing_bearing_check_deg: f64,
    pub closing_bearing_dms: String,
    pub bearing_closure_err_deg: f64,
    pub total_distance: f64,
    pub sum_delta_e: f64,
    pub sum_delta_n: f64,
    pub sum_abs_delta_e: f64,
    pub sum_abs_delta_n: f64,
    pub sum_corr_e_raw: f64,
    pub sum_corr_n_raw: f64,
    pub sum_adj_delta_e_raw: f64,
    pub sum_adj_delta_n_raw: f64,
    pub sum_disp_adj_delta_e: f64,
    pub sum_disp_adj_delta_n: f64,
    pub total_rounding_adj_e: f64,
    pub total_rounding_adj_n: f64,
    pub linear_misclosure: f64,
    pub closing_line_distance: f64,
    pub closing_line_bearing_deg: f64,
    pub closing_line_bearing_dms: String,
    pub is_exact_closure: bool,
    pub relative_precision_denom: f64,
    pub closing_easting_raw: f64,
    pub closing_northing_raw: f64,
    pub disp_closing_easting: f64,
    pub disp_closing_northing: f64,
    pub coord_closure_err_e: f64,
    pub coord_closure_err_n: f64,
    pub sum_area_en: f64,
    pub sum_area_ne: f64,
    pub signed_double_area: f64,
    pub area_sq_m: f64,
    pub area_hectares: f64,
    pub detected_clockwise: bool,
    pub self_checks: Vec<SelfCheckItem>,

    pub stations: Vec<StationResult>,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct EditableFormRow {
    pub sn: String,
    pub station: String,
    pub observed_angle: String,
    pub correction: String,
    pub adjusted_angle: String,
    pub line: String,
    pub bearing: String,
    pub distance: String,
    pub lat: String,
    pub dep: String,
    pub corr_lat: String,
    pub corr_dep: String,
    pub adj_lat: String,
    pub adj_dep: String,
    pub easting: String,
    pub northing: String,
    pub elevation: String,
    pub remarks: String,
}

impl Default for EditableFormRow {
    fn default() -> Self {
        Self {
            sn: String::new(),
            station: String::new(),
            observed_angle: String::new(),
            correction: String::new(),
            adjusted_angle: String::new(),
            line: String::new(),
            bearing: String::new(),
            distance: String::new(),
            lat: String::new(),
            dep: String::new(),
            corr_lat: String::new(),
            corr_dep: String::new(),
            adj_lat: String::new(),
            adj_dep: String::new(),
            easting: String::new(),
            northing: String::new(),
            elevation: String::new(),
            remarks: String::new(),
        }
    }
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct EditableForm {
    pub form_title: String,
    pub subtitle: String,
    pub project_name: String,
    pub location: String,
    pub date: String,
    pub surveyor: String,
    pub checked_by: String,
    pub instrument: String,
    pub footer_left: String,
    pub footer_right: String,
    pub locked: bool,
    pub user_edited: bool,
    pub rows: Vec<EditableFormRow>,
}

impl Default for EditableForm {
    fn default() -> Self {
        Self {
            form_title: "Traverse Computation Form".to_string(),
            subtitle: "Standard Survey Traverse Sheet".to_string(),
            project_name: String::new(),
            location: String::new(),
            date: String::new(),
            surveyor: String::new(),
            checked_by: String::new(),
            instrument: String::new(),
            footer_left: "Checked By:".to_string(),
            footer_right: "Signature:".to_string(),
            locked: false,
            user_edited: false,
            rows: Vec::new(),
        }
    }
}

impl EditableForm {
    pub fn from_calculation(project: &TraverseProject, res: &TraverseResult) -> Self {
        let p = res.decimal_places;
        let fmt_signed = |v: f64| {
            if v >= 0.0 {
                format!("+{v:.p$}")
            } else {
                format!("{v:.p$}")
            }
        };

        let mut rows = Vec::with_capacity(res.stations.len() + 1);
        for s in &res.stations {
            let corr_str = match res.seconds_precision {
                SecondsPrecision::WholeSeconds if res.version_used == AppVersion::New => {
                    let w = s.whole_angle_corr_sec;
                    if w >= 0 {
                        format!("+{w}\"")
                    } else {
                        format!("{w}\"")
                    }
                }
                _ => {
                    let c = s.exact_angle_corr_sec;
                    if c >= 0.0 {
                        format!("+{c:.2}\"")
                    } else {
                        format!("{c:.2}\"")
                    }
                }
            };
            rows.push(EditableFormRow {
                sn: (s.index + 1).to_string(),
                station: s.station_name.clone(),
                observed_angle: s.obs_angle_dms.clone(),
                correction: corr_str,
                adjusted_angle: s.corr_angle_dms.clone(),
                line: s.line_name.clone(),
                bearing: s.bearing_dms.clone(),
                distance: format!("{:.p$}", s.distance),
                lat: fmt_signed(s.delta_n_raw),
                dep: fmt_signed(s.delta_e_raw),
                corr_lat: fmt_signed(s.corr_n_raw),
                corr_dep: fmt_signed(s.corr_e_raw),
                adj_lat: fmt_signed(s.disp_adj_delta_n),
                adj_dep: fmt_signed(s.disp_adj_delta_e),
                easting: format!("{:.p$}", s.disp_easting),
                northing: format!("{:.p$}", s.disp_northing),
                elevation: s.elevation.map(|z| format!("{z:.p$}")).unwrap_or_default(),
                remarks: s.remarks.clone(),
            });
        }

        if let Some(first) = res.stations.first() {
            let closing_stn = if res.traverse_type == TraverseType::ClosedLoop {
                first.station_name.clone()
            } else {
                "END".to_string()
            };
            rows.push(EditableFormRow {
                sn: (res.stations.len() + 1).to_string(),
                station: closing_stn,
                easting: format!("{:.p$}", res.disp_closing_easting),
                northing: format!("{:.p$}", res.disp_closing_northing),
                elevation: first.elevation.map(|z| format!("{z:.p$}")).unwrap_or_default(),
                remarks: if res.traverse_type == TraverseType::ClosedLoop {
                    "Closing Station".to_string()
                } else {
                    "Terminal Station".to_string()
                },
                ..Default::default()
            });
        }

        Self {
            form_title: "Traverse Computation Form".to_string(),
            subtitle: format!(
                "{} | {} | Units: {}",
                match res.traverse_type {
                    TraverseType::ClosedLoop => "Closed Loop Traverse",
                    TraverseType::Link => "Link Traverse",
                    TraverseType::Open => "Open Traverse",
                },
                match res.adjustment_method {
                    AdjustmentMethod::Bowditch => "Bowditch Rule",
                    AdjustmentMethod::Transit => "Transit Rule",
                },
                res.distance_unit.abbr()
            ),
            project_name: project.project_name.clone(),
            location: project.location.clone(),
            date: project.computation_date.clone(),
            surveyor: project.computed_by.clone(),
            checked_by: project.checked_by.clone(),
            instrument: project.instrument.clone(),
            footer_left: if project.checked_by.trim().is_empty() {
                "Checked By:".to_string()
            } else {
                format!("Checked By: {}", project.checked_by.trim())
            },
            footer_right: "Signature:".to_string(),
            locked: false,
            user_edited: false,
            rows,
        }
    }
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct HistoryEntry {
    pub id: String,
    pub timestamp: String,
    pub project_name: String,
    pub summary: String,
    pub version: AppVersion,
    pub project: TraverseProject,
    pub form: EditableForm,
    pub total_distance: f64,
    pub linear_misclosure: f64,
    pub relative_precision_denom: f64,
    pub angular_misclosure_sec: f64,
    pub area_sq_units: f64,
}

impl Default for HistoryEntry {
    fn default() -> Self {
        Self {
            id: String::new(),
            timestamp: String::new(),
            project_name: String::new(),
            summary: String::new(),
            version: AppVersion::New,
            project: TraverseProject::default(),
            form: EditableForm::default(),
            total_distance: 0.0,
            linear_misclosure: 0.0,
            relative_precision_denom: 0.0,
            angular_misclosure_sec: 0.0,
            area_sq_units: 0.0,
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
pub enum PdfPageSize {
    A4,
    A3,
}

impl Default for PdfPageSize {
    fn default() -> Self {
        Self::A4
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
pub enum PdfOrientation {
    Portrait,
    Landscape,
}

impl Default for PdfOrientation {
    fn default() -> Self {
        Self::Landscape
    }
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct PdfOptions {
    pub page_size: PdfPageSize,
    pub orientation: PdfOrientation,
}

impl Default for PdfOptions {
    fn default() -> Self {
        Self {
            page_size: PdfPageSize::A4,
            orientation: PdfOrientation::Landscape,
        }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(default)]
pub struct PersistedAppState {
    pub active_project_id: String,
    pub projects: Vec<TraverseProject>,
    pub forms: HashMap<String, EditableForm>,
    pub history: Vec<HistoryEntry>,
    pub selected_version: AppVersion,
    pub dark_mode: bool,
    pub live_recalc: bool,
    pub active_tab_idx: usize,
    pub scroll_offset_y: f32,
    pub pdf_options: PdfOptions,
    pub min_precision_limit: String,
}

impl Default for PersistedAppState {
    fn default() -> Self {
        let sample = TraverseProject::create_sample();
        let active_project_id = sample.id.clone();
        Self {
            active_project_id,
            projects: vec![sample],
            forms: HashMap::new(),
            history: Vec::new(),
            selected_version: AppVersion::New,
            dark_mode: false,
            live_recalc: true,
            active_tab_idx: 0,
            scroll_offset_y: 0.0,
            pdf_options: PdfOptions::default(),
            min_precision_limit: "2000".to_string(),
        }
    }
}
