#define TRAVERSE_CORE_EXPORTS
#include "traverse_core.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <numeric>
#include <set>
#include <sstream>
#include <string>
#include <vector>

static_assert(sizeof(TraverseStationInput)  == 240,  "TraverseStationInput ABI size mismatch");
static_assert(sizeof(TraverseConfig)        == 96,   "TraverseConfig ABI size mismatch");
static_assert(sizeof(TraverseStationOutput) == 664,  "TraverseStationOutput ABI size mismatch");
static_assert(sizeof(TraverseSummaryOutput) == 1424, "TraverseSummaryOutput ABI size mismatch");

namespace {

constexpr double PI = 3.141592653589793238462643383279502884;
constexpr double DEG_TO_RAD = PI / 180.0;

void copy_str(char* dst, size_t dst_size, const std::string& src) {
    if (!dst || dst_size == 0) return;
    std::strncpy(dst, src.c_str(), dst_size - 1);
    dst[dst_size - 1] = '\0';
}

std::string trim_string(const char* s, size_t max_len) {
    if (!s) return "";
    size_t len = 0;
    while (len < max_len && s[len] != '\0') ++len;
    std::string raw(s, len);
    size_t start = 0;
    while (start < raw.size() && std::isspace(static_cast<unsigned char>(raw[start]))) ++start;
    size_t end = raw.size();
    while (end > start && std::isspace(static_cast<unsigned char>(raw[end - 1]))) --end;
    return raw.substr(start, end - start);
}

std::string to_lower_ascii(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

double normalize_bearing(double deg) {
    double r = std::fmod(deg, 360.0);
    if (r < 0.0) r += 360.0;
    if (r >= 360.0 || std::abs(r - 360.0) < 1e-12) r = 0.0;
    return r;
}

double shortest_angular_diff(double a, double b) {
    double diff = normalize_bearing(a) - normalize_bearing(b);
    if (diff > 180.0) diff -= 360.0;
    if (diff < -180.0) diff += 360.0;
    return diff;
}

void decompose_dms(double decimal_deg, bool wrap_360,
                   int32_t& out_sign, int32_t& out_d, int32_t& out_m, double& out_s) {
    out_sign = 1;
    double val = decimal_deg;
    if (wrap_360) {
        val = normalize_bearing(val);
    } else if (val < 0.0) {
        out_sign = -1;
        val = -val;
    }

    long long total_centisec = std::llround(val * 360000.0);
    if (wrap_360) {
        constexpr long long FULL_CIRCLE_CS = 360LL * 360000LL;
        total_centisec = ((total_centisec % FULL_CIRCLE_CS) + FULL_CIRCLE_CS) % FULL_CIRCLE_CS;
    }

    out_d = static_cast<int32_t>(total_centisec / 360000LL);
    long long rem = total_centisec % 360000LL;
    out_m = static_cast<int32_t>(rem / 6000LL);
    out_s = static_cast<double>(rem % 6000LL) / 100.0;
}

std::string format_dms(double decimal_deg, bool wrap_360, bool deflection_mode) {
    int32_t sign = 1, d = 0, m = 0;
    double s = 0.0;
    decompose_dms(decimal_deg, wrap_360, sign, d, m, s);

    char buf[64];
    if (deflection_mode) {
        const char* dir_tag = (sign >= 0) ? " R" : " L";
        std::snprintf(buf, sizeof(buf), "%d\xC2\xB0 %02d' %05.2f\"%s", d, m, s, dir_tag);
    } else if (wrap_360) {
        std::snprintf(buf, sizeof(buf), "%03d\xC2\xB0 %02d' %05.2f\"", d, m, s);
    } else {
        const char* prefix = (sign < 0) ? "-" : "";
        std::snprintf(buf, sizeof(buf), "%s%d\xC2\xB0 %02d' %05.2f\"", prefix, d, m, s);
    }
    return std::string(buf);
}

int32_t fail_with(TraverseSummaryOutput* summary, int32_t code, const std::string& msg) {
    if (summary) {
        summary->is_valid = 0;
        summary->error_code = code;
        copy_str(summary->error_message, sizeof(summary->error_message), msg);
    }
    return code;
}

void controlled_balance_rounding(
    const std::vector<double>& raw_values,
    const std::vector<double>& distances,
    int32_t decimals,
    std::vector<double>& out_disp,
    std::vector<double>& out_rounding_adj,
    std::vector<long long>& out_ticks
) {
    const size_t n = raw_values.size();
    const double scale = std::pow(10.0, static_cast<double>(decimals));
    const double unit  = 1.0 / scale;

    out_disp.resize(n);
    out_rounding_adj.assign(n, 0.0);
    out_ticks.resize(n);

    std::vector<double> scaled(n);
    long long sum_ticks = 0;
    for (size_t i = 0; i < n; ++i) {
        scaled[i] = raw_values[i] * scale;
        out_ticks[i] = std::llround(scaled[i]);
        sum_ticks += out_ticks[i];
    }

    if (sum_ticks != 0) {
        std::vector<size_t> order(n);
        std::iota(order.begin(), order.end(), 0);

        const int step = (sum_ticks > 0) ? -1 : 1;
        long long remaining = std::llabs(sum_ticks);

        while (remaining > 0) {
            std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
                double res_a = static_cast<double>(out_ticks[a]) - scaled[a];
                double res_b = static_cast<double>(out_ticks[b]) - scaled[b];
                if (step < 0) {
                    if (std::abs(res_a - res_b) > 1e-12) return res_a > res_b;
                } else {
                    if (std::abs(res_a - res_b) > 1e-12) return res_a < res_b;
                }
                return distances[a] > distances[b];
            });

            size_t batch = static_cast<size_t>(std::min<long long>(remaining, static_cast<long long>(n)));
            for (size_t k = 0; k < batch; ++k) {
                size_t idx = order[k];
                out_ticks[idx] += step;
                out_rounding_adj[idx] += static_cast<double>(step) * unit;
                --remaining;
            }
        }
    }

    for (size_t i = 0; i < n; ++i) {
        out_disp[i] = static_cast<double>(out_ticks[i]) / scale;
        if (std::abs(out_disp[i]) < 0.5 * unit) out_disp[i] = 0.0;
        if (std::abs(out_rounding_adj[i]) < 0.5 * unit) out_rounding_adj[i] = 0.0;
    }
}

double next_bearing_from_angle(double prev_bearing, double angle_deg,
                               int32_t angle_type, int32_t obs_direction) {
    if (angle_type == ANGLE_DEFLECTION) {
        return normalize_bearing(prev_bearing + angle_deg);
    }
    double back_bearing = prev_bearing + 180.0;
    if (obs_direction == DIR_CLOCKWISE) {
        return normalize_bearing(back_bearing + angle_deg);
    }
    return normalize_bearing(back_bearing - angle_deg);
}

} // namespace

extern "C" {

TRAVERSE_API double normalize_bearing_c(double degrees) {
    return normalize_bearing(degrees);
}

TRAVERSE_API void format_dms_c(
    double decimal_degrees,
    int32_t wrap_360,
    int32_t deflection_mode,
    char* out_buffer,
    int32_t buffer_size
) {
    if (!out_buffer || buffer_size <= 0) return;
    std::string s = format_dms(decimal_degrees, wrap_360 != 0, deflection_mode != 0);
    copy_str(out_buffer, static_cast<size_t>(buffer_size), s);
}

TRAVERSE_API int32_t compute_traverse(
    const TraverseConfig* config,
    const TraverseStationInput* stations,
    TraverseStationOutput* out_stations,
    TraverseSummaryOutput* out_summary
) {
    if (!out_summary) return ERR_NULL_POINTER;
    std::memset(out_summary, 0, sizeof(TraverseSummaryOutput));

    if (!config || !stations || !out_stations) {
        return fail_with(out_summary, ERR_NULL_POINTER,
                         "Internal error: null buffer passed to computation engine.");
    }

    const int32_t N = config->station_count;
    if (N < 3) {
        return fail_with(out_summary, ERR_INSUFFICIENT_STATIONS,
                         "A closed traverse requires at least 3 stations.");
    }

    if (config->decimal_places < 3 || config->decimal_places > 6) {
        return fail_with(out_summary, ERR_INVALID_PRECISION,
                         "Display precision must be between 3 and 6 decimal places.");
    }
    out_summary->decimal_places = config->decimal_places;

    if (!config->has_init_bearing) {
        return fail_with(out_summary, ERR_MISSING_REQUIRED_FIELD,
                         "Missing required initial bearing.");
    }
    if (!config->has_init_easting || !std::isfinite(config->init_easting)) {
        return fail_with(out_summary, ERR_MISSING_REQUIRED_FIELD,
                         "Missing or invalid initial Easting.");
    }
    if (!config->has_init_northing || !std::isfinite(config->init_northing)) {
        return fail_with(out_summary, ERR_MISSING_REQUIRED_FIELD,
                         "Missing or invalid initial Northing.");
    }
    if (config->has_init_elevation && !std::isfinite(config->init_elevation)) {
        return fail_with(out_summary, ERR_MISSING_REQUIRED_FIELD,
                         "Invalid initial Elevation value.");
    }

    if (config->init_bearing_deg < 0 || config->init_bearing_deg >= 360 ||
        config->init_bearing_min < 0 || config->init_bearing_min >= 60 ||
        !std::isfinite(config->init_bearing_sec) ||
        config->init_bearing_sec < 0.0 || config->init_bearing_sec >= 60.0) {
        return fail_with(out_summary, ERR_INVALID_DMS,
                         "Invalid initial bearing DMS (Degrees 0-359, Minutes 0-59, Seconds 0-<60).");
    }

    if (config->angle_type < ANGLE_INTERIOR || config->angle_type > ANGLE_DEFLECTION) {
        return fail_with(out_summary, ERR_INVALID_ANGLE_CONVENTION, "Invalid angle type selected.");
    }
    if (config->obs_direction != DIR_CLOCKWISE && config->obs_direction != DIR_ANTICLOCKWISE) {
        return fail_with(out_summary, ERR_INVALID_ANGLE_CONVENTION, "Invalid observation direction.");
    }
    if (config->traverse_direction != DIR_CLOCKWISE && config->traverse_direction != DIR_ANTICLOCKWISE) {
        return fail_with(out_summary, ERR_INVALID_ANGLE_CONVENTION, "Invalid traverse direction.");
    }
    if (config->adjustment_method != METHOD_BOWDITCH && config->adjustment_method != METHOD_TRANSIT) {
        return fail_with(out_summary, ERR_INVALID_ADJUSTMENT_COND, "Invalid adjustment method.");
    }

    if (config->angle_type == ANGLE_INTERIOR) {
        if (config->traverse_direction == DIR_CLOCKWISE && config->obs_direction == DIR_CLOCKWISE) {
            return fail_with(
                out_summary, ERR_INVALID_ANGLE_CONVENTION,
                "Incorrect angle convention / traverse direction: For a Clockwise closed traverse, "
                "Interior angles are measured Anticlockwise from backsight to foresight (angles to the left). "
                "Change Observation Direction to Anticlockwise, or select Exterior angles / Anticlockwise traverse."
            );
        }
        if (config->traverse_direction == DIR_ANTICLOCKWISE && config->obs_direction == DIR_ANTICLOCKWISE) {
            return fail_with(
                out_summary, ERR_INVALID_ANGLE_CONVENTION,
                "Incorrect angle convention / traverse direction: For an Anticlockwise closed traverse, "
                "Interior angles are measured Clockwise from backsight to foresight (angles to the right). "
                "Change Observation Direction to Clockwise, or select Exterior angles / Clockwise traverse."
            );
        }
    } else if (config->angle_type == ANGLE_EXTERIOR) {
        if (config->traverse_direction == DIR_CLOCKWISE && config->obs_direction == DIR_ANTICLOCKWISE) {
            return fail_with(
                out_summary, ERR_INVALID_ANGLE_CONVENTION,
                "Incorrect angle convention / traverse direction: For a Clockwise closed traverse, "
                "Exterior angles are measured Clockwise from backsight to foresight (angles to the right)."
            );
        }
        if (config->traverse_direction == DIR_ANTICLOCKWISE && config->obs_direction == DIR_CLOCKWISE) {
            return fail_with(
                out_summary, ERR_INVALID_ANGLE_CONVENTION,
                "Incorrect angle convention / traverse direction: For an Anticlockwise closed traverse, "
                "Exterior angles are measured Anticlockwise from backsight to foresight (angles to the left)."
            );
        }
    }

    std::vector<std::string> stn_names(N);
    std::set<std::string> seen_names;
    std::vector<double> obs_angles(N);
    std::vector<double> distances(N);

    for (int32_t i = 0; i < N; ++i) {
        std::memset(&out_stations[i], 0, sizeof(TraverseStationOutput));
        const auto& st = stations[i];

        std::string name = trim_string(st.station_name, sizeof(st.station_name));
        if (name.empty()) {
            return fail_with(out_summary, ERR_MISSING_REQUIRED_FIELD,
                             "Missing station name at row " + std::to_string(i + 1) + ".");
        }
        std::string key = to_lower_ascii(name);
        if (!seen_names.insert(key).second) {
            return fail_with(out_summary, ERR_DUPLICATE_STATION,
                             "Duplicate station name detected: '" + name + "'.");
        }
        stn_names[i] = name;

        if (!st.has_angle) {
            return fail_with(out_summary, ERR_MISSING_REQUIRED_FIELD,
                             "Missing horizontal angle observation at station '" + name + "'.");
        }
        if (!st.has_distance) {
            return fail_with(out_summary, ERR_MISSING_REQUIRED_FIELD,
                             "Missing distance observation from station '" + name + "'.");
        }
        if (!std::isfinite(st.distance) || st.distance <= 0.0) {
            return fail_with(out_summary, ERR_INVALID_DISTANCE,
                             "Invalid distance at station '" + name +
                             "': distance must be strictly positive (> 0 m).");
        }
        if (st.has_elevation && !std::isfinite(st.elevation)) {
            return fail_with(out_summary, ERR_MISSING_REQUIRED_FIELD,
                             "Invalid elevation number at station '" + name + "'.");
        }

        if (st.angle_min < 0 || st.angle_min >= 60 ||
            !std::isfinite(st.angle_sec) || st.angle_sec < 0.0 || st.angle_sec >= 60.0) {
            return fail_with(out_summary, ERR_INVALID_DMS,
                             "Invalid DMS minutes/seconds at station '" + name +
                             "' (Minutes 0-59, Seconds 0-<60).");
        }

        if (config->angle_type == ANGLE_DEFLECTION) {
            if (st.angle_deg < 0 || st.angle_deg >= 180) {
                return fail_with(out_summary, ERR_INVALID_DMS,
                                 "Invalid deflection angle degrees at station '" + name +
                                 "' (must be 0 to 179).");
            }
            if (st.deflection_dir != 1 && st.deflection_dir != -1) {
                return fail_with(out_summary, ERR_INVALID_ANGLE_CONVENTION,
                                 "Invalid deflection direction at station '" + name +
                                 "' (must be Right/+1 or Left/-1).");
            }
            double mag = static_cast<double>(st.angle_deg)
                       + static_cast<double>(st.angle_min) / 60.0
                       + st.angle_sec / 3600.0;
            obs_angles[i] = (st.deflection_dir >= 0 ? mag : -mag);
        } else {
            if (st.angle_deg < 0 || st.angle_deg >= 360) {
                return fail_with(out_summary, ERR_INVALID_DMS,
                                 "Invalid horizontal angle degrees at station '" + name +
                                 "' (must be 0 to 359).");
            }
            double mag = static_cast<double>(st.angle_deg)
                       + static_cast<double>(st.angle_min) / 60.0
                       + st.angle_sec / 3600.0;
            if (mag <= 0.0 || mag >= 360.0) {
                return fail_with(out_summary, ERR_INVALID_DMS,
                                 "Horizontal angle at station '" + name +
                                 "' must be strictly between 0 deg and 360 deg.");
            }
            obs_angles[i] = mag;
        }
        distances[i] = st.distance;
    }

    double sum_obs = 0.0;
    for (double a : obs_angles) sum_obs += a;

    double theoretical_sum = 0.0;
    if (config->angle_type == ANGLE_INTERIOR) {
        theoretical_sum = static_cast<double>(N - 2) * 180.0;
    } else if (config->angle_type == ANGLE_EXTERIOR) {
        theoretical_sum = static_cast<double>(N + 2) * 180.0;
    } else {
        theoretical_sum = (config->traverse_direction == DIR_CLOCKWISE) ? 360.0 : -360.0;
    }

    double angular_misclosure_deg = sum_obs - theoretical_sum;
    double angular_misclosure_sec = angular_misclosure_deg * 3600.0;
    double max_allow_sec = (config->max_angular_misclosure_sec > 0.0)
                         ? config->max_angular_misclosure_sec
                         : 300.0;

    if (std::abs(angular_misclosure_sec) > max_allow_sec) {
        std::ostringstream oss;
        oss << "Angular misclosure (" << format_dms(angular_misclosure_deg, false, false)
            << " = " << std::llround(angular_misclosure_sec * 100.0) / 100.0
            << "\") exceeds allowable tolerance (" << max_allow_sec << "\"). ";
        if (config->angle_type == ANGLE_INTERIOR &&
            std::abs(sum_obs - static_cast<double>(N + 2) * 180.0) < 5.0) {
            oss << "Hint: Observed sum matches Exterior angles ((N+2)*180 deg).";
        } else if (config->angle_type == ANGLE_EXTERIOR &&
                   std::abs(sum_obs - static_cast<double>(N - 2) * 180.0) < 5.0) {
            oss << "Hint: Observed sum matches Interior angles ((N-2)*180 deg).";
        } else if (config->angle_type == ANGLE_DEFLECTION &&
                   std::abs(sum_obs + theoretical_sum) < 5.0) {
            oss << "Hint: Observed deflection sum has opposite sign to selected traverse direction.";
        }
        return fail_with(out_summary, ERR_ANGULAR_MISCLOSURE, oss.str());
    }

    double angle_corr_per_stn = -angular_misclosure_deg / static_cast<double>(N);
    std::vector<double> corr_angles(N);
    double sum_corr_angles = 0.0;
    for (int32_t i = 0; i < N; ++i) {
        corr_angles[i] = obs_angles[i] + angle_corr_per_stn;
        sum_corr_angles += corr_angles[i];
    }

    double init_bearing = normalize_bearing(
        static_cast<double>(config->init_bearing_deg)
        + static_cast<double>(config->init_bearing_min) / 60.0
        + config->init_bearing_sec / 3600.0
    );

    std::vector<double> bearings(N);
    bearings[0] = init_bearing;
    for (int32_t i = 1; i < N; ++i) {
        bearings[i] = next_bearing_from_angle(
            bearings[i - 1], corr_angles[i], config->angle_type, config->obs_direction
        );
    }

    double closing_bearing_check = next_bearing_from_angle(
        bearings[N - 1], corr_angles[0], config->angle_type, config->obs_direction
    );
    double bearing_closure_err = shortest_angular_diff(closing_bearing_check, init_bearing);
    if (std::abs(bearing_closure_err) > 1e-7) {
        std::ostringstream oss;
        oss << "Bearing closure check failed! Closing bearing computed as "
            << format_dms(closing_bearing_check, true, false)
            << " vs Initial bearing " << format_dms(init_bearing, true, false)
            << " (error = " << bearing_closure_err << " deg). Check angle convention.";
        return fail_with(out_summary, ERR_BEARING_CLOSURE, oss.str());
    }

    std::vector<double> delta_e(N), delta_n(N);
    double total_dist = 0.0;
    double sum_de = 0.0, sum_dn = 0.0;
    double sum_abs_de = 0.0, sum_abs_dn = 0.0;

    for (int32_t i = 0; i < N; ++i) {
        double rad = bearings[i] * DEG_TO_RAD;
        delta_e[i] = distances[i] * std::sin(rad);
        delta_n[i] = distances[i] * std::cos(rad);
        total_dist += distances[i];
        sum_de += delta_e[i];
        sum_dn += delta_n[i];
        sum_abs_de += std::abs(delta_e[i]);
        sum_abs_dn += std::abs(delta_n[i]);
    }

    if (total_dist <= 0.0 || !std::isfinite(total_dist)) {
        return fail_with(out_summary, ERR_DIVISION_BY_ZERO,
                         "Total traverse distance must be greater than zero.");
    }

    double linear_misclosure = std::hypot(sum_de, sum_dn);
    bool exact_closure = (linear_misclosure < 1e-12);
    double rel_prec_denom = exact_closure ? 0.0 : (total_dist / linear_misclosure);

    if (config->min_relative_precision > 0.0 && !exact_closure &&
        rel_prec_denom < config->min_relative_precision) {
        char msg[384];
        std::snprintf(
            msg, sizeof(msg),
            "Linear misclosure (%.4f m) fails minimum relative precision (1:%.0f < 1:%.0f).",
            linear_misclosure, rel_prec_denom, config->min_relative_precision
        );
        return fail_with(out_summary, ERR_LINEAR_MISCLOSURE_EXCEEDED, msg);
    }

    std::vector<double> corr_e(N, 0.0), corr_n(N, 0.0);
    std::vector<double> adj_de_raw(N), adj_dn_raw(N);

    if (config->adjustment_method == METHOD_BOWDITCH) {
        for (int32_t i = 0; i < N; ++i) {
            corr_e[i] = -sum_de * (distances[i] / total_dist);
            corr_n[i] = -sum_dn * (distances[i] / total_dist);
        }
    } else {
        if ((std::abs(sum_de) > 1e-15 && sum_abs_de <= 1e-12) ||
            (std::abs(sum_dn) > 1e-15 && sum_abs_dn <= 1e-12) ||
            sum_abs_de <= 1e-12 || sum_abs_dn <= 1e-12) {
            return fail_with(
                out_summary, ERR_INVALID_ADJUSTMENT_COND,
                "Transit Rule cannot be applied: sum of absolute departures or "
                "sum of absolute latitudes is zero (division by zero). Use Bowditch Rule."
            );
        }
        for (int32_t i = 0; i < N; ++i) {
            corr_e[i] = -sum_de * (std::abs(delta_e[i]) / sum_abs_de);
            corr_n[i] = -sum_dn * (std::abs(delta_n[i]) / sum_abs_dn);
        }
    }

    double sum_corr_e = 0.0, sum_corr_n = 0.0;
    double sum_adj_de_raw = 0.0, sum_adj_dn_raw = 0.0;
    for (int32_t i = 0; i < N; ++i) {
        adj_de_raw[i] = delta_e[i] + corr_e[i];
        adj_dn_raw[i] = delta_n[i] + corr_n[i];
        sum_corr_e += corr_e[i];
        sum_corr_n += corr_n[i];
        sum_adj_de_raw += adj_de_raw[i];
        sum_adj_dn_raw += adj_dn_raw[i];
    }

    std::vector<double> disp_adj_de, disp_adj_dn;
    std::vector<double> round_adj_e, round_adj_n;
    std::vector<long long> ticks_de, ticks_dn;

    controlled_balance_rounding(adj_de_raw, distances, config->decimal_places,
                                disp_adj_de, round_adj_e, ticks_de);
    controlled_balance_rounding(adj_dn_raw, distances, config->decimal_places,
                                disp_adj_dn, round_adj_n, ticks_dn);

    const double scale = std::pow(10.0, static_cast<double>(config->decimal_places));
    long long sum_ticks_e = 0, sum_ticks_n = 0;
    double total_round_e = 0.0, total_round_n = 0.0;
    for (int32_t i = 0; i < N; ++i) {
        sum_ticks_e += ticks_de[i];
        sum_ticks_n += ticks_dn[i];
        total_round_e += round_adj_e[i];
        total_round_n += round_adj_n[i];
    }

    std::vector<double> e_raw(N + 1), n_raw(N + 1);
    std::vector<long long> e_ticks(N + 1), n_ticks(N + 1);
    std::vector<double> e_disp(N + 1), n_disp(N + 1);

    e_raw[0] = config->init_easting;
    n_raw[0] = config->init_northing;
    e_ticks[0] = std::llround(config->init_easting * scale);
    n_ticks[0] = std::llround(config->init_northing * scale);
    e_disp[0] = static_cast<double>(e_ticks[0]) / scale;
    n_disp[0] = static_cast<double>(n_ticks[0]) / scale;

    for (int32_t i = 0; i < N; ++i) {
        e_raw[i + 1] = e_raw[i] + adj_de_raw[i];
        n_raw[i + 1] = n_raw[i] + adj_dn_raw[i];
        e_ticks[i + 1] = e_ticks[i] + ticks_de[i];
        n_ticks[i + 1] = n_ticks[i] + ticks_dn[i];
        e_disp[i + 1] = static_cast<double>(e_ticks[i + 1]) / scale;
        n_disp[i + 1] = static_cast<double>(n_ticks[i + 1]) / scale;
    }

    if (e_ticks[N] != e_ticks[0] || n_ticks[N] != n_ticks[0]) {
        return fail_with(out_summary, ERR_COORDINATE_CLOSURE,
                         "Coordinate closure verification failed at displayed precision.");
    }

    double sum_en = 0.0, sum_ne = 0.0;
    for (int32_t i = 0; i < N; ++i) {
        int32_t next = (i + 1) % N;
        double term_en = e_raw[i] * n_raw[next];
        double term_ne = n_raw[i] * e_raw[next];
        sum_en += term_en;
        sum_ne += term_ne;
        out_stations[i].area_term_en = term_en;
        out_stations[i].area_term_ne = term_ne;
    }

    double signed_double_area = sum_en - sum_ne;
    double area_sq_m = 0.5 * std::abs(signed_double_area);
    double area_ha   = area_sq_m / 10000.0;

    int32_t detected_cw = (signed_double_area < 0.0) ? 1 : 0;
    if (area_sq_m > 1e-6) {
        bool expected_cw = (config->traverse_direction == DIR_CLOCKWISE);
        if ((detected_cw == 1) != expected_cw) {
            return fail_with(
                out_summary, ERR_TRAVERSE_DIRECTION_MISMATCH,
                "Computed traverse polygon orientation contradicts selected traverse direction "
                "(Check clockwise/anticlockwise station ordering or angle convention)."
            );
        }
    }

    const bool is_deflection = (config->angle_type == ANGLE_DEFLECTION);
    for (int32_t i = 0; i < N; ++i) {
        auto& o = out_stations[i];
        int32_t next = (i + 1) % N;

        o.obs_angle_deg        = obs_angles[i];
        o.angle_correction_deg = angle_corr_per_stn;
        o.corr_angle_deg       = corr_angles[i];
        o.bearing_deg          = bearings[i];
        o.distance             = distances[i];
        o.delta_e_raw          = delta_e[i];
        o.delta_n_raw          = delta_n[i];
        o.corr_e_raw           = corr_e[i];
        o.corr_n_raw           = corr_n[i];
        o.adj_delta_e_raw      = adj_de_raw[i];
        o.adj_delta_n_raw      = adj_dn_raw[i];
        o.rounding_adj_e       = round_adj_e[i];
        o.rounding_adj_n       = round_adj_n[i];
        o.disp_adj_delta_e     = disp_adj_de[i];
        o.disp_adj_delta_n     = disp_adj_dn[i];
        o.easting_raw          = e_raw[i];
        o.northing_raw         = n_raw[i];
        o.disp_easting         = e_disp[i];
        o.disp_northing        = n_disp[i];
        o.next_easting_raw     = e_raw[i + 1];
        o.next_northing_raw    = n_raw[i + 1];
        o.disp_next_easting    = e_disp[i + 1];
        o.disp_next_northing   = n_disp[i + 1];

        if (i == 0 && !stations[0].has_elevation && config->has_init_elevation) {
            o.has_elevation = 1;
            o.elevation     = config->init_elevation;
        } else {
            o.has_elevation = stations[i].has_elevation ? 1 : 0;
            o.elevation     = stations[i].has_elevation ? stations[i].elevation : 0.0;
        }

        int32_t a_sign = 1, b_sign = 1;
        decompose_dms(corr_angles[i], false, a_sign, o.corr_angle_d, o.corr_angle_m, o.corr_angle_s);
        o.deflection_sign = a_sign;
        decompose_dms(bearings[i], true, b_sign, o.bearing_d, o.bearing_m, o.bearing_s);

        std::string line = stn_names[i] + "-" + stn_names[next];
        copy_str(o.station_name, sizeof(o.station_name), stn_names[i]);
        copy_str(o.line_name, sizeof(o.line_name), line);
        copy_str(o.corr_angle_dms, sizeof(o.corr_angle_dms),
                 format_dms(corr_angles[i], false, is_deflection));
        copy_str(o.bearing_dms, sizeof(o.bearing_dms),
                 format_dms(bearings[i], true, false));
        copy_str(o.remarks, sizeof(o.remarks),
                 trim_string(stations[i].remarks, sizeof(stations[i].remarks)));
    }

    out_summary->sum_obs_angles_deg           = sum_obs;
    out_summary->theoretical_angle_sum_deg    = theoretical_sum;
    out_summary->angular_misclosure_deg       = angular_misclosure_deg;
    out_summary->angular_misclosure_sec       = angular_misclosure_sec;
    out_summary->angle_correction_per_stn_deg = angle_corr_per_stn;
    out_summary->sum_corr_angles_deg          = sum_corr_angles;
    out_summary->init_bearing_deg             = init_bearing;
    out_summary->closing_bearing_check_deg    = closing_bearing_check;
    out_summary->bearing_closure_err_deg      = bearing_closure_err;
    out_summary->total_distance               = total_dist;
    out_summary->sum_delta_e                  = sum_de;
    out_summary->sum_delta_n                  = sum_dn;
    out_summary->sum_abs_delta_e              = sum_abs_de;
    out_summary->sum_abs_delta_n              = sum_abs_dn;
    out_summary->sum_corr_e_raw               = sum_corr_e;
    out_summary->sum_corr_n_raw               = sum_corr_n;
    out_summary->sum_adj_delta_e_raw          = sum_adj_de_raw;
    out_summary->sum_adj_delta_n_raw          = sum_adj_dn_raw;
    out_summary->sum_disp_adj_delta_e         = static_cast<double>(sum_ticks_e) / scale;
    out_summary->sum_disp_adj_delta_n         = static_cast<double>(sum_ticks_n) / scale;
    out_summary->total_rounding_adj_e         = total_round_e;
    out_summary->total_rounding_adj_n         = total_round_n;
    out_summary->linear_misclosure            = linear_misclosure;
    out_summary->relative_precision_denom     = rel_prec_denom;
    out_summary->closing_easting_raw          = e_raw[N];
    out_summary->closing_northing_raw         = n_raw[N];
    out_summary->disp_closing_easting         = e_disp[N];
    out_summary->disp_closing_northing        = n_disp[N];
    out_summary->coord_closure_err_e          = e_disp[N] - e_disp[0];
    out_summary->coord_closure_err_n          = n_disp[N] - n_disp[0];
    out_summary->sum_area_en                  = sum_en;
    out_summary->sum_area_ne                  = sum_ne;
    out_summary->signed_double_area           = signed_double_area;
    out_summary->area_sq_m                    = area_sq_m;
    out_summary->area_hectares                = area_ha;
    out_summary->is_valid                     = 1;
    out_summary->error_code                   = ERR_NONE;
    out_summary->is_exact_closure             = exact_closure ? 1 : 0;
    out_summary->detected_clockwise           = detected_cw;

    copy_str(out_summary->init_bearing_dms, sizeof(out_summary->init_bearing_dms),
             format_dms(init_bearing, true, false));
    copy_str(out_summary->closing_bearing_dms, sizeof(out_summary->closing_bearing_dms),
             format_dms(closing_bearing_check, true, false));

    if (!exact_closure && rel_prec_denom < 2000.0) {
        out_summary->warning_count = 1;
        char wbuf[256];
        std::snprintf(wbuf, sizeof(wbuf),
                      "Advisory: Relative precision is 1:%.0f (below 1:2000 tertiary traverse standard).",
                      rel_prec_denom);
        copy_str(out_summary->warning_message, sizeof(out_summary->warning_message), wbuf);
    }

    return ERR_NONE;
}

}