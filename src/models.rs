use serde::{Deserialize, Serialize};

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
#[repr(i32)]
pub enum AngleType {
    Interior = 0,
    Exterior = 1,
    Deflection = 2,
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

#[derive(Debug, Clone, Serialize, Deserialize)]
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
            deflection_dir: 1,
            distance: String::new(),
            elevation: String::new(),
            remarks: String::new(),
        }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct TraverseProject {
    #[serde(default = "default_project_name")]
    pub project_name: String,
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
    pub init_easting: String,
    #[serde(default)]
    pub init_northing: String,
    #[serde(default)]
    pub init_elevation: String,
    #[serde(default = "default_max_ang")]
    pub max_angular_misclosure_sec: String,
    #[serde(default = "default_min_prec")]
    pub min_relative_precision: String,
    pub angle_type: AngleType,
    pub obs_direction: ObsDirection,
    pub traverse_direction: TraverseDirection,
    pub adjustment_method: AdjustmentMethod,
    #[serde(default = "default_decimals")]
    pub decimal_places: usize,
    #[serde(default)]
    pub stations: Vec<StationInput>,
}

fn default_project_name() -> String {
    "Untitled Closed Traverse".to_string()
}
fn default_max_ang() -> String {
    "300".to_string()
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
            project_name: default_project_name(),
            computed_by: String::new(),
            checked_by: String::new(),
            computation_date: String::new(),
            init_bearing_deg: String::new(),
            init_bearing_min: String::new(),
            init_bearing_sec: String::new(),
            init_easting: String::new(),
            init_northing: String::new(),
            init_elevation: String::new(),
            max_angular_misclosure_sec: default_max_ang(),
            min_relative_precision: default_min_prec(),
            angle_type: AngleType::Interior,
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
            project_name: "CTEVT Campus Closed Traverse (Sample)".to_string(),
            computed_by: String::new(),
            checked_by: String::new(),
            computation_date: String::new(),
            init_bearing_deg: "72".to_string(),
            init_bearing_min: "15".to_string(),
            init_bearing_sec: "20".to_string(),
            init_easting: "1000.000".to_string(),
            init_northing: "1000.000".to_string(),
            init_elevation: "256.450".to_string(),
            max_angular_misclosure_sec: "300".to_string(),
            min_relative_precision: "1000".to_string(),
            angle_type: AngleType::Interior,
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
                    deflection_dir: 1,
                    distance: "108.165".into(),
                    elevation: "256.100".into(),
                    remarks: String::new(),
                },
            ],
        }
    }
}

#[derive(Debug, Clone)]
pub struct StationResult {
    pub index: usize,
    pub station_name: String,
    pub line_name: String,
    pub obs_angle_deg: f64,
    pub angle_correction_deg: f64,
    pub corr_angle_deg: f64,
    pub corr_angle_dms: String,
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
    pub warning_message: String,
    pub decimal_places: usize,
    pub adjustment_method: AdjustmentMethod,
    pub angle_type: AngleType,
    pub obs_direction: ObsDirection,
    pub traverse_direction: TraverseDirection,

    pub sum_obs_angles_deg: f64,
    pub theoretical_angle_sum_deg: f64,
    pub angular_misclosure_deg: f64,
    pub angular_misclosure_sec: f64,
    pub angle_correction_per_stn_deg: f64,
    pub sum_corr_angles_deg: f64,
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

    pub stations: Vec<StationResult>,
}
