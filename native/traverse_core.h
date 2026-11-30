#ifndef TRAVERSE_CORE_H
#define TRAVERSE_CORE_H

#include <cstdint>

#ifdef _WIN32
  #ifdef TRAVERSE_CORE_EXPORTS
    #define TRAVERSE_API __declspec(dllexport)
  #else
    #define TRAVERSE_API __declspec(dllimport)
  #endif
#else
  #define TRAVERSE_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

enum TraverseAngleType : int32_t {
    ANGLE_INTERIOR   = 0,
    ANGLE_EXTERIOR   = 1,
    ANGLE_DEFLECTION = 2
};

enum TraverseDirectionEnum : int32_t {
    DIR_CLOCKWISE     = 0,
    DIR_ANTICLOCKWISE = 1
};

enum TraverseAdjustmentMethod : int32_t {
    METHOD_BOWDITCH = 0,
    METHOD_TRANSIT  = 1
};

enum TraverseErrorCode : int32_t {
    ERR_NONE                        = 0,
    ERR_NULL_POINTER                = 1,
    ERR_INSUFFICIENT_STATIONS       = 2,
    ERR_MISSING_REQUIRED_FIELD      = 3,
    ERR_INVALID_DMS                 = 4,
    ERR_INVALID_DISTANCE            = 5,
    ERR_DUPLICATE_STATION           = 6,
    ERR_INVALID_ANGLE_CONVENTION    = 7,
    ERR_ANGULAR_MISCLOSURE          = 8,
    ERR_BEARING_CLOSURE             = 9,
    ERR_DIVISION_BY_ZERO            = 10,
    ERR_INVALID_ADJUSTMENT_COND     = 11,
    ERR_LINEAR_MISCLOSURE_EXCEEDED  = 12,
    ERR_COORDINATE_CLOSURE          = 13,
    ERR_TRAVERSE_DIRECTION_MISMATCH = 14,
    ERR_INVALID_PRECISION           = 15
};

typedef struct {
    double angle_sec;
    double distance;
    double elevation;
    int32_t angle_deg;
    int32_t angle_min;
    int32_t deflection_dir;
    int32_t has_elevation;
    int32_t has_angle;
    int32_t has_distance;
    char station_name[64];
    char remarks[128];
} TraverseStationInput;

typedef struct {
    double init_bearing_sec;
    double init_easting;
    double init_northing;
    double init_elevation;
    double max_angular_misclosure_sec;
    double min_relative_precision;
    int32_t init_bearing_deg;
    int32_t init_bearing_min;
    int32_t angle_type;
    int32_t obs_direction;
    int32_t traverse_direction;
    int32_t adjustment_method;
    int32_t decimal_places;
    int32_t has_init_bearing;
    int32_t has_init_easting;
    int32_t has_init_northing;
    int32_t has_init_elevation;
    int32_t station_count;
} TraverseConfig;

typedef struct {
    double obs_angle_deg;
    double angle_correction_deg;
    double corr_angle_deg;
    double bearing_deg;
    double distance;
    double delta_e_raw;
    double delta_n_raw;
    double corr_e_raw;
    double corr_n_raw;
    double adj_delta_e_raw;
    double adj_delta_n_raw;
    double rounding_adj_e;
    double rounding_adj_n;
    double disp_adj_delta_e;
    double disp_adj_delta_n;
    double easting_raw;
    double northing_raw;
    double disp_easting;
    double disp_northing;
    double next_easting_raw;
    double next_northing_raw;
    double disp_next_easting;
    double disp_next_northing;
    double elevation;
    double area_term_en;
    double area_term_ne;
    int32_t has_elevation;
    int32_t corr_angle_d;
    int32_t corr_angle_m;
    int32_t bearing_d;
    int32_t bearing_m;
    int32_t deflection_sign;
    double corr_angle_s;
    double bearing_s;
    char station_name[64];
    char line_name[128];
    char corr_angle_dms[48];
    char bearing_dms[48];
    char remarks[128];
} TraverseStationOutput;

typedef struct {
    double sum_obs_angles_deg;
    double theoretical_angle_sum_deg;
    double angular_misclosure_deg;
    double angular_misclosure_sec;
    double angle_correction_per_stn_deg;
    double sum_corr_angles_deg;
    double init_bearing_deg;
    double closing_bearing_check_deg;
    double bearing_closure_err_deg;
    double total_distance;
    double sum_delta_e;
    double sum_delta_n;
    double sum_abs_delta_e;
    double sum_abs_delta_n;
    double sum_corr_e_raw;
    double sum_corr_n_raw;
    double sum_adj_delta_e_raw;
    double sum_adj_delta_n_raw;
    double sum_disp_adj_delta_e;
    double sum_disp_adj_delta_n;
    double total_rounding_adj_e;
    double total_rounding_adj_n;
    double linear_misclosure;
    double relative_precision_denom;
    double closing_easting_raw;
    double closing_northing_raw;
    double disp_closing_easting;
    double disp_closing_northing;
    double coord_closure_err_e;
    double coord_closure_err_n;
    double sum_area_en;
    double sum_area_ne;
    double signed_double_area;
    double area_sq_m;
    double area_hectares;
    int32_t is_valid;
    int32_t error_code;
    int32_t warning_count;
    int32_t is_exact_closure;
    int32_t detected_clockwise;
    int32_t decimal_places;
    char error_message[512];
    char warning_message[512];
    char init_bearing_dms[48];
    char closing_bearing_dms[48];
} TraverseSummaryOutput;

TRAVERSE_API int32_t compute_traverse(
    const TraverseConfig* config,
    const TraverseStationInput* stations,
    TraverseStationOutput* out_stations,
    TraverseSummaryOutput* out_summary
);

TRAVERSE_API void format_dms_c(
    double decimal_degrees,
    int32_t wrap_360,
    int32_t deflection_mode,
    char* out_buffer,
    int32_t buffer_size
);

TRAVERSE_API double normalize_bearing_c(double degrees);

#ifdef __cplusplus
}
#endif

#endif