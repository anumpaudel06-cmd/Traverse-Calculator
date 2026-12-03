#include "LegacyAdapter.h"
#include "AngleUtils.h"
#include "UnitConverter.h"
#include "../../native/traverse_core.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <set>
#include <sstream>

namespace traverse {

namespace {
std::string fmtNum(double v, int dec) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(dec) << v;
    return oss.str();
}
std::string fmtSigned(double v, int dec) {
    std::ostringstream oss;
    if (v >= 0.0) oss << "+";
    oss << std::fixed << std::setprecision(dec) << v;
    return oss.str();
}
void copyCStr(char* dst, size_t cap, const std::string& src) {
    if (!dst || cap == 0) return;
    std::strncpy(dst, src.c_str(), cap - 1);
    dst[cap - 1] = '\0';
}

double resolveStationBearingDeg(const StationInput& st, AngleInputMode mode, bool& ok) {
    ok = false;
    if (!st.hasBearing) return 0.0;
    if (!st.rawBearingText.empty()) {
        ParsedAngle pa = parseAngleString(st.rawBearingText);
        if (pa.valid) {
            ok = true;
            return normalizeBearing(pa.decimalDeg);
        }
    }
    if (mode == AngleInputMode::DecimalDegrees) {
        if (!std::isfinite(st.bearingDecimalDeg)) return 0.0;
        ok = true;
        return normalizeBearing(st.bearingDecimalDeg);
    }
    if (st.bearingDeg < 0 || st.bearingDeg >= 360 || st.bearingMin < 0 || st.bearingMin >= 60 ||
        !std::isfinite(st.bearingSec) || st.bearingSec < 0.0 || st.bearingSec >= 60.0) {
        return 0.0;
    }
    ok = true;
    return normalizeBearing(dmsToDecimal(st.bearingDeg, st.bearingMin, st.bearingSec, 1));
}

double prevBearingFromAngle(double nextBearing, double angleDeg,
                            AngleType angleType, ObsDirection obsDir) {
    if (angleType == AngleType::Deflection) {
        return normalizeBearing(nextBearing - angleDeg);
    }
    if (obsDir == ObsDirection::Clockwise) {
        return normalizeBearing(nextBearing - 180.0 - angleDeg);
    }
    return normalizeBearing(nextBearing - 180.0 + angleDeg);
}
} // namespace

TraverseResult LegacyAdapter::compute(
    const TraverseProjectConfig& config,
    const std::vector<StationInput>& stations
) {
    TraverseResult out;
    out.hasComputation = true;
    out.engineVersion = EngineVersion::Legacy;
    out.traverseType = TraverseType::ClosedLoop;
    out.angleType = config.angleType;
    out.angularPrecisionMode = AngularPrecisionMode::DecimalSeconds;
    out.obsDirection = config.obsDirection;
    out.traverseDirection = config.traverseDirection;
    out.adjustmentMethod = config.adjustmentMethod;
    out.distanceUnit = DistanceUnit::Meters;
    out.decimalPlaces = std::clamp(config.decimalPlaces, 3, 6);

    auto failLegacy = [&](int32_t code, const std::string& id, const std::string& title,
                          const std::string& meas, const std::string& expected,
                          const std::string& msg, const std::string& fix) -> TraverseResult {
        out.isValid = false;
        out.validationPassed = false;
        out.validationStatus = "FAIL";
        out.errorCode = code;
        out.errorMessage = msg;
        out.hardErrors.push_back(msg);
        if (!fix.empty()) out.hardErrorFixes.push_back(fix);
        out.selfChecks.push_back({id, title, CheckStatus::Fail, meas, expected, msg, fix});
        return out;
    };

    if (config.traverseType != TraverseType::ClosedLoop) {
        return failLegacy(
            ERR_INVALID_ANGLE_CONVENTION, "legacy_type", "Traverse Type (Legacy Mode)",
            config.traverseType == TraverseType::Link ? "Link" : "Open",
            "Closed-Loop",
            "Legacy / Classic mode supports Closed-Loop traverses only. Switch to Advanced Version for Link or Open traverses.",
            "Switch to Advanced Version or select Closed-Loop."
        );
    }

    if (config.angleType != AngleType::Interior &&
        config.angleType != AngleType::Exterior &&
        config.angleType != AngleType::Deflection) {
        return failLegacy(
            ERR_INVALID_ANGLE_CONVENTION, "legacy_angle_type", "Angle Type (Legacy Mode)",
            "Bearing/Azimuth", "Interior/Exterior/Deflection",
            "Legacy / Classic mode supports Interior, Exterior, and Deflection angles only. Switch to Advanced Version for Direct Bearings/Azimuths.",
            "Switch to Advanced Version or change Angle Type."
        );
    }

    const int n = static_cast<int>(stations.size());
    if (n < 3) {
        return failLegacy(
            ERR_INSUFFICIENT_STATIONS, "input_check", "Input Validation",
            std::to_string(n) + " stations", ">= 3 stations",
            "A closed traverse requires at least 3 stations.",
            "Add at least 3 stations."
        );
    }

    if (!std::isfinite(config.maxAngularMisclosureSec) || config.maxAngularMisclosureSec <= 0.0) {
        return failLegacy(
            ERR_INVALID_PRECISION, "legacy_ang_tol", "Legacy Maximum Angular Error",
            "Invalid", "> 0 arcseconds",
            "Legacy maximum angular error must be greater than 0 arcseconds.",
            "Enter a positive maximum angular error (e.g. 300)."
        );
    }
    if (!std::isfinite(config.coordClosureTol) || config.coordClosureTol <= 0.0) {
        return failLegacy(
            ERR_INVALID_PRECISION, "coord_tol", "Coordinate Closure Tolerance",
            "Invalid", "> 0 m",
            "Coordinate closure tolerance must be greater than 0 metres.",
            "Enter a positive tolerance (e.g. 0.001)."
        );
    }
    if (!std::isfinite(config.levelClosureConstM) || config.levelClosureConstM <= 0.0) {
        return failLegacy(
            ERR_INVALID_PRECISION, "level_tol", "Levelling Tolerance Constant",
            "Invalid", "> 0 m/sqrt(km)",
            "Levelling tolerance constant must be greater than 0 m/sqrt(km).",
            "Enter a positive constant (e.g. 0.005)."
        );
    }

    // Check duplicate non-empty Point IDs and validate DMS ranges early
    {
        std::set<std::string> seenIds;
        for (int i = 0; i < n; ++i) {
            std::string pid = stations[i].pointId;
            while (!pid.empty() && std::isspace(static_cast<unsigned char>(pid.front()))) pid.erase(pid.begin());
            while (!pid.empty() && std::isspace(static_cast<unsigned char>(pid.back()))) pid.pop_back();
            if (!pid.empty()) {
                std::string low = pid;
                for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                if (!seenIds.insert(low).second) {
                    return failLegacy(
                        ERR_DUPLICATE_STATION, "dup_id", "Duplicate Point / Station ID",
                        pid, "Unique IDs",
                        "Duplicate Point / Station ID detected: '" + pid + "'.",
                        "Ensure each station row has a unique Point ID."
                    );
                }
            }
            if (config.angleInputMode == AngleInputMode::DMS) {
                if (stations[i].angleMin < 0 || stations[i].angleMin >= 60 ||
                    !std::isfinite(stations[i].angleSec) || stations[i].angleSec < 0.0 || stations[i].angleSec >= 60.0) {
                    return failLegacy(
                        ERR_INVALID_DMS, "dms_valid", "DMS Validation",
                        "Out of range", "Min 0-59, Sec 0-<60",
                        "Invalid DMS minutes/seconds at station '" + stations[i].stationName + "' (Minutes 0-59, Seconds 0-<60).",
                        "Correct minutes (0-59) and seconds (0-59.99)."
                    );
                }
            }
        }
    }

    // Find reference bearing from ANY station in the table (fallback to config.initBearing)
    int refIdx = -1;
    double refBearingDeg = 0.0;
    for (int i = 0; i < n; ++i) {
        if (stations[i].hasBearing) {
            bool okB = false;
            double b = resolveStationBearingDeg(stations[i], config.angleInputMode, okB);
            if (!okB) {
                return failLegacy(
                    ERR_INVALID_DMS, "brg_valid", "Bearing Validation",
                    "Invalid bearing", "Valid DMS/DD/QB",
                    "Invalid bearing entered at station '" + stations[i].stationName + "'.",
                    "Check bearing degrees (0-359), minutes (0-59), and seconds (0-59.99)."
                );
            }
            refIdx = i;
            refBearingDeg = b;
            break;
        }
    }

    if (refIdx < 0 && config.hasInitBearing) {
        refIdx = 0;
        if (config.angleInputMode == AngleInputMode::DecimalDegrees) {
            refBearingDeg = normalizeBearing(config.initBearingDecimalDeg);
        } else {
            refBearingDeg = normalizeBearing(dmsToDecimal(config.initBearingDeg, config.initBearingMin, config.initBearingSec, 1));
        }
    }

    if (refIdx < 0) {
        return failLegacy(
            ERR_MISSING_REQUIRED_FIELD, "brg_ref", "Reference Bearing Check",
            "No bearing supplied", ">= 1 station bearing",
            "Enter a known Bearing in the station table for at least one station.",
            "Enter a known bearing on any station row in the table."
        );
    }

    out.referenceBearingIndex = refIdx;
    out.referenceStationName = stations[refIdx].stationName;

    // Resolve angles to compute corrected angles so we can back-propagate refIdx -> 0 if refIdx > 0
    std::vector<double> obsAngles(n, 0.0);
    for (int i = 0; i < n; ++i) {
        const auto& st = stations[i];
        if (config.angleInputMode == AngleInputMode::DecimalDegrees) {
            obsAngles[i] = st.angleDecimalDeg;
        } else {
            double mag = dmsToDecimal(st.angleDeg, st.angleMin, st.angleSec, 1);
            obsAngles[i] = (config.angleType == AngleType::Deflection)
                ? (st.deflectionDir >= 0 ? mag : -mag)
                : mag;
        }
    }
    double sumObs = 0.0;
    for (double a : obsAngles) sumObs += a;
    double theo = (config.angleType == AngleType::Interior)
        ? (n - 2) * 180.0
        : (config.angleType == AngleType::Exterior ? (n + 2) * 180.0
                                                   : (config.traverseDirection == TraverseDirection::Clockwise ? 360.0 : -360.0));
    double corrPerStn = (theo - sumObs) / static_cast<double>(n);

    double initB0 = refBearingDeg;
    for (int i = refIdx; i > 0; --i) {
        initB0 = prevBearingFromAngle(initB0, obsAngles[i] + corrPerStn, config.angleType, config.obsDirection);
    }

    TraverseConfig nativeCfg{};
    std::memset(&nativeCfg, 0, sizeof(nativeCfg));

    {
        int sign = 1, d = 0, m = 0;
        double s = 0.0;
        decomposeDms(initB0, true, false, sign, d, m, s);
        nativeCfg.init_bearing_deg = d;
        nativeCfg.init_bearing_min = m;
        nativeCfg.init_bearing_sec = s;
    }

    nativeCfg.has_init_bearing = 1;
    nativeCfg.has_init_easting = 1;
    nativeCfg.init_easting = config.initEasting;
    nativeCfg.has_init_northing = 1;
    nativeCfg.init_northing = config.initNorthing;
    nativeCfg.has_init_elevation = config.hasInitElevation ? 1 : 0;
    nativeCfg.init_elevation = config.initElevation;
    nativeCfg.max_angular_misclosure_sec = config.maxAngularMisclosureSec > 0.0 ? config.maxAngularMisclosureSec : 300.0;
    nativeCfg.min_relative_precision = config.minRelativePrecision;
    nativeCfg.angle_type = static_cast<int32_t>(config.angleType);
    nativeCfg.obs_direction = (config.obsDirection == ObsDirection::Clockwise) ? DIR_CLOCKWISE : DIR_ANTICLOCKWISE;
    nativeCfg.traverse_direction = (config.traverseDirection == TraverseDirection::Clockwise) ? DIR_CLOCKWISE : DIR_ANTICLOCKWISE;
    nativeCfg.adjustment_method = (config.adjustmentMethod == AdjustmentMethod::Bowditch) ? METHOD_BOWDITCH : METHOD_TRANSIT;
    nativeCfg.decimal_places = out.decimalPlaces;
    nativeCfg.station_count = n;

    std::vector<TraverseStationInput> nativeIn(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        std::memset(&nativeIn[i], 0, sizeof(TraverseStationInput));
        const auto& st = stations[i];
        copyCStr(nativeIn[i].station_name, sizeof(nativeIn[i].station_name), st.stationName);
        copyCStr(nativeIn[i].remarks, sizeof(nativeIn[i].remarks), st.remarks);

        if (config.angleInputMode == AngleInputMode::DecimalDegrees) {
            int sign = 1, d = 0, m = 0;
            double s = 0.0;
            decomposeDms(st.angleDecimalDeg, false, false, sign, d, m, s);
            nativeIn[i].angle_deg = d;
            nativeIn[i].angle_min = m;
            nativeIn[i].angle_sec = s;
            nativeIn[i].deflection_dir = (st.angleDecimalDeg < 0.0) ? -1 : 1;
        } else {
            nativeIn[i].angle_deg = st.angleDeg;
            nativeIn[i].angle_min = st.angleMin;
            nativeIn[i].angle_sec = st.angleSec;
            nativeIn[i].deflection_dir = (st.deflectionDir >= 0) ? 1 : -1;
        }
        nativeIn[i].has_angle = st.hasAngle ? 1 : 0;
        nativeIn[i].has_distance = st.hasDistance ? 1 : 0;
        nativeIn[i].distance = st.distance;
        nativeIn[i].has_elevation = st.hasElevation ? 1 : 0;
        nativeIn[i].elevation = st.elevation;
    }

    std::vector<TraverseStationOutput> nativeOut(static_cast<size_t>(n));
    TraverseSummaryOutput nativeSum{};
    int32_t rc = compute_traverse(&nativeCfg, nativeIn.data(), nativeOut.data(), &nativeSum);

    out.errorCode = nativeSum.error_code;
    out.errorMessage = nativeSum.error_message;
    out.warningMessage = nativeSum.warning_message;
    out.isValid = (rc == ERR_NONE && nativeSum.is_valid == 1);

    if (!out.isValid) {
        out.validationPassed = false;
        out.validationStatus = "FAIL";
        out.hardErrors.push_back(out.errorMessage);
        out.hardErrorFixes.push_back("Review the error message and input values, or switch to Advanced Version for full diagnostics.");
        out.selfChecks.push_back({
            "legacy_validation", "Legacy Engine Validation", CheckStatus::Fail,
            "Error " + std::to_string(out.errorCode), "Valid closed traverse",
            out.errorMessage,
            "Review the error message and input values, or switch to Advanced Version for full diagnostics."
        });
        return out;
    }

    const bool isDefl = (config.angleType == AngleType::Deflection);
    out.sumObsAnglesDeg = nativeSum.sum_obs_angles_deg;
    out.sumObsAnglesDms = formatDms(nativeSum.sum_obs_angles_deg, false, isDefl, false);
    out.theoreticalAngleSumDeg = nativeSum.theoretical_angle_sum_deg;
    out.theoreticalAngleSumDms = formatDms(nativeSum.theoretical_angle_sum_deg, false, isDefl, false);
    out.angularMisclosureDeg = nativeSum.angular_misclosure_deg;
    out.angularMisclosureSec = nativeSum.angular_misclosure_sec;
    out.totalAngleCorrectionSec = -nativeSum.angular_misclosure_sec;
    out.angularToleranceSec = nativeCfg.max_angular_misclosure_sec;
    out.angleCorrectionPerStnDeg = nativeSum.angle_correction_per_stn_deg;
    out.sumCorrAnglesDeg = nativeSum.sum_corr_angles_deg;
    out.sumCorrAnglesDms = formatDms(nativeSum.sum_corr_angles_deg, false, isDefl, false);

    out.initBearingDeg = nativeSum.init_bearing_deg;
    out.initBearingDms = nativeSum.init_bearing_dms;
    out.closingBearingCheckDeg = nativeSum.closing_bearing_check_deg;
    out.closingBearingDms = nativeSum.closing_bearing_dms;
    out.bearingClosureErrDeg = nativeSum.bearing_closure_err_deg;

    out.totalDistance = nativeSum.total_distance;
    out.sumDeltaE = nativeSum.sum_delta_e;
    out.sumDeltaN = nativeSum.sum_delta_n;
    out.sumAbsDeltaE = nativeSum.sum_abs_delta_e;
    out.sumAbsDeltaN = nativeSum.sum_abs_delta_n;
    out.sumCorrERaw = nativeSum.sum_corr_e_raw;
    out.sumCorrNRaw = nativeSum.sum_corr_n_raw;
    out.sumAdjDeltaERaw = nativeSum.sum_adj_delta_e_raw;
    out.sumAdjDeltaNRaw = nativeSum.sum_adj_delta_n_raw;
    out.sumDispAdjDeltaE = nativeSum.sum_disp_adj_delta_e;
    out.sumDispAdjDeltaN = nativeSum.sum_disp_adj_delta_n;
    out.totalRoundingAdjE = nativeSum.total_rounding_adj_e;
    out.totalRoundingAdjN = nativeSum.total_rounding_adj_n;

    out.linearMisclosure = nativeSum.linear_misclosure;
    out.isExactClosure = (nativeSum.is_exact_closure == 1);
    out.relativePrecisionDenom = nativeSum.relative_precision_denom;
    out.roundedLinearMisclosure = std::round(out.linearMisclosure * 10000.0) / 10000.0;
    out.roundedRelPrecisionDenom = (out.isExactClosure || out.roundedLinearMisclosure <= 1e-12)
        ? 0.0 : (out.totalDistance / out.roundedLinearMisclosure);
    out.closingLineDistance = nativeSum.linear_misclosure;
    out.closingLineBearingDeg = out.isExactClosure ? 0.0 : normalizeBearing(radToDeg(std::atan2(-nativeSum.sum_delta_e, -nativeSum.sum_delta_n)));
    out.closingLineBearingDms = out.isExactClosure ? "Exact (0.000)" : formatDms(out.closingLineBearingDeg, true, false, false);

    out.closingEastingRaw = nativeSum.closing_easting_raw;
    out.closingNorthingRaw = nativeSum.closing_northing_raw;
    out.dispClosingEasting = nativeSum.disp_closing_easting;
    out.dispClosingNorthing = nativeSum.disp_closing_northing;
    out.targetClosingEasting = config.initEasting;
    out.targetClosingNorthing = config.initNorthing;
    out.coordClosureErrE = nativeSum.coord_closure_err_e;
    out.coordClosureErrN = nativeSum.coord_closure_err_n;

    out.sumAreaEN = nativeSum.sum_area_en;
    out.sumAreaNE = nativeSum.sum_area_ne;
    out.signedDoubleArea = nativeSum.signed_double_area;
    out.areaSqM = nativeSum.area_sq_m;
    out.areaSqUnits = nativeSum.area_sq_m;
    out.areaHectares = nativeSum.area_hectares;
    out.detectedClockwise = (nativeSum.detected_clockwise == 1);

    out.stations.resize(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        const auto& ns = nativeOut[i];
        auto& sr = out.stations[i];
        sr.index = i;
        sr.pointId = stations[i].pointId;
        sr.stationName = ns.station_name;
        sr.lineName = ns.line_name;
        sr.obsAngleDeg = ns.obs_angle_deg;
        sr.obsAngleDms = formatDms(ns.obs_angle_deg, false, isDefl, false);
        sr.angleCorrectionDeg = ns.angle_correction_deg;
        sr.angleCorrectionSec = ns.angle_correction_deg * 3600.0;
        sr.angleCorrectionText = fmtSigned(sr.angleCorrectionSec, 3) + "\"";
        sr.corrAngleDeg = ns.corr_angle_deg;
        sr.corrAngleDms = ns.corr_angle_dms;

        sr.isReferenceBearing = (i == refIdx);
        sr.bearingDeg = ns.bearing_deg;
        sr.bearingDms = ns.bearing_dms;
        sr.backBearingDeg = normalizeBearing(ns.bearing_deg + 180.0);
        sr.backBearingDms = formatDms(sr.backBearingDeg, true, false, false);
        sr.quadrantBearing = formatQuadrantBearing(ns.bearing_deg, false);

        sr.distance = ns.distance;
        sr.deltaERaw = ns.delta_e_raw;
        sr.deltaNRaw = ns.delta_n_raw;
        sr.corrERaw = ns.corr_e_raw;
        sr.corrNRaw = ns.corr_n_raw;
        sr.adjDeltaERaw = ns.adj_delta_e_raw;
        sr.adjDeltaNRaw = ns.adj_delta_n_raw;
        sr.roundingAdjE = ns.rounding_adj_e;
        sr.roundingAdjN = ns.rounding_adj_n;
        sr.dispAdjDeltaE = ns.disp_adj_delta_e;
        sr.dispAdjDeltaN = ns.disp_adj_delta_n;
        sr.eastingRaw = ns.easting_raw;
        sr.northingRaw = ns.northing_raw;
        sr.dispEasting = ns.disp_easting;
        sr.dispNorthing = ns.disp_northing;
        sr.nextEastingRaw = ns.next_easting_raw;
        sr.nextNorthingRaw = ns.next_northing_raw;
        sr.dispNextEasting = ns.disp_next_easting;
        sr.dispNextNorthing = ns.disp_next_northing;
        sr.hasElevation = (ns.has_elevation == 1);
        sr.elevation = ns.elevation;
        sr.areaTermEN = ns.area_term_en;
        sr.areaTermNE = ns.area_term_ne;
        sr.remarks = ns.remarks;
    }

    // DMD cross-check
    double dmd = out.stations[0].adjDeltaERaw;
    double dmdSum = dmd * out.stations[0].adjDeltaNRaw;
    out.stations[0].dmdValue = dmd;
    for (int i = 1; i < n; ++i) {
        dmd = dmd + out.stations[i - 1].adjDeltaERaw + out.stations[i].adjDeltaERaw;
        out.stations[i].dmdValue = dmd;
        dmdSum += dmd * out.stations[i].adjDeltaNRaw;
    }
    out.dmdAreaSqUnits = 0.5 * std::abs(dmdSum);
    out.dmdAreaSqM = out.dmdAreaSqUnits;

    // Detect displayed component rounding differences & missing elevations
    const double scale = std::pow(10.0, static_cast<double>(out.decimalPlaces));
    const double unitTol = 0.5 / scale;
    auto roundDec = [&](double val) { return std::round(val * scale) / scale; };
    std::vector<std::string> missingElev;
    for (int i = 0; i < n; ++i) {
        auto& sr = out.stations[i];
        if (!stations[i].hasElevation) missingElev.push_back(sr.stationName);
        if (std::abs((roundDec(sr.deltaNRaw) + roundDec(sr.corrNRaw)) - sr.dispAdjDeltaN) > unitTol) {
            sr.latRoundingMismatch = true;
            out.roundingMismatchLines.push_back(sr.lineName + " (Lat dN)");
        }
        if (std::abs((roundDec(sr.deltaERaw) + roundDec(sr.corrERaw)) - sr.dispAdjDeltaE) > unitTol) {
            sr.depRoundingMismatch = true;
            out.roundingMismatchLines.push_back(sr.lineName + " (Dep dE)");
        }
    }
    out.roundingNote = "Adjusted values computed from unrounded data; displayed components may not add exactly due to rounding.";

    // Self-check diagnostics
    out.selfChecks.push_back({
        "ang_tol", "Angular Misclosure vs Tolerance", CheckStatus::Pass,
        fmtSigned(out.angularMisclosureSec, 2) + "\"",
        "<= " + fmtNum(out.angularToleranceSec, 1) + "\"",
        "Observed sum is within Legacy tolerance.", ""
    });
    out.selfChecks.push_back({
        "ang_sum", "Adjusted Angular Sum",
        std::abs(out.sumCorrAnglesDeg - out.theoreticalAngleSumDeg) < 1e-8 ? CheckStatus::Pass : CheckStatus::Fail,
        out.sumCorrAnglesDms, out.theoreticalAngleSumDms,
        "Sum of corrected angles equals theoretical sum.", ""
    });
    out.selfChecks.push_back({
        "brg_close", "Bearing Propagation & Loop Closure",
        std::abs(out.bearingClosureErrDeg * 3600.0) < 1e-3 ? CheckStatus::Pass : CheckStatus::Fail,
        "Err = " + fmtNum(out.bearingClosureErrDeg * 3600.0, 4) + "\" (ref: " + out.referenceStationName + ")",
        "0.0000\"",
        "All bearings propagated from reference station " + out.referenceStationName + " and closed back cleanly.", ""
    });
    bool precOk = out.isExactClosure || (config.minRelativePrecision <= 0.0) || (out.relativePrecisionDenom >= config.minRelativePrecision);
    bool tertiaryWarn = !out.isExactClosure && precOk && out.relativePrecisionDenom < 5000.0;
    out.selfChecks.push_back({
        "lin_prec", "Linear Misclosure & Precision Ratio",
        !precOk ? CheckStatus::Fail : (tertiaryWarn ? CheckStatus::Warning : CheckStatus::Pass),
        out.isExactClosure ? "Exact (0 m)" : ("1 : " + fmtNum(out.relativePrecisionDenom, 0) + " (" + fmtNum(out.linearMisclosure, 4) + " m)"),
        config.minRelativePrecision > 0 ? ("1 : " + fmtNum(config.minRelativePrecision, 0) + " (warn < 1:5000)") : "Warn if worse than 1 : 5000",
        tertiaryWarn ? "Relative precision is worse than 1:5000 surveying warning threshold." : "Linear precision satisfies threshold.",
        tertiaryWarn ? "Verify tape/EDM distances and station centering." : ""
    });
    if (!out.roundingMismatchLines.empty()) {
        std::string lines;
        for (size_t k = 0; k < out.roundingMismatchLines.size(); ++k) {
            if (k > 0) lines += ", ";
            lines += out.roundingMismatchLines[k];
        }
        out.selfChecks.push_back({
            "round_cons", "Controlled Rounding & Component Consistency", CheckStatus::Warning,
            "Differs by 0.001 on: " + lines, "Unrounded balance",
            out.roundingNote + " (" + lines + ")", ""
        });
    }
    double cTolM = (config.coordClosureTol > 0.0) ? config.coordClosureTol : 0.001;
    bool cCloseOk = (std::abs(out.coordClosureErrE) <= cTolM + 1e-9 && std::abs(out.coordClosureErrN) <= cTolM + 1e-9);
    out.selfChecks.push_back({
        "coord_close", "Coordinate Closure",
        cCloseOk ? CheckStatus::Pass : CheckStatus::Fail,
        "dE=" + fmtNum(out.coordClosureErrE, out.decimalPlaces) + ", dN=" + fmtNum(out.coordClosureErrN, out.decimalPlaces),
        "<= +/- " + fmtNum(cTolM, 3) + " m",
        cCloseOk ? "Closing coordinates match starting station coordinates." : "Closing coordinates exceed closure tolerance.", ""
    });
    out.selfChecks.push_back({
        "area_dmd", "Area Cross-Check (Shoelace vs DMD)",
        std::abs(out.areaSqM - out.dmdAreaSqM) < 1e-4 ? CheckStatus::Pass : CheckStatus::Warning,
        "Shoelace=" + fmtNum(out.areaSqM, 3) + " m2 | DMD=" + fmtNum(out.dmdAreaSqM, 3) + " m2",
        "Exact match", "Coordinate Shoelace area matches Double Meridian Distance (DMD) area.", ""
    });

    double lvlConstM = (config.levelClosureConstM > 0.0) ? config.levelClosureConstM : 0.005;
    double lvlTolM = lvlConstM * std::sqrt(std::max(1e-9, out.totalDistance / 1000.0));
    out.levelTolerance = lvlTolM;
    if (!missingElev.empty()) {
        std::string missStr;
        for (size_t k = 0; k < missingElev.size(); ++k) {
            if (k > 0) missStr += ", ";
            missStr += missingElev[k];
        }
        out.missingElevationStations = missStr;
        out.levelClosureChecked = false;
        out.levelClosurePass = false;
        out.levelClosureStatus = "Level closure: NOT CHECKED — missing elevation at station " + missStr;
        out.selfChecks.push_back({
            "level_closure", "Level Closure Verification (0.005*sqrt(km))", CheckStatus::Warning,
            "NOT CHECKED (missing: " + missStr + ")", "<= +/- " + fmtNum(lvlTolM, 4) + " m",
            "No level observation at " + missStr + "; level closure not checked.", ""
        });
    } else if (!config.hasInitElevation) {
        out.levelClosureChecked = false;
        out.levelClosurePass = false;
        out.levelClosureStatus = "Level closure: NOT CHECKED — Initial Elevation benchmark not provided";
        out.selfChecks.push_back({
            "level_closure", "Level Closure Verification (" + fmtNum(lvlConstM, 3) + "*sqrt(km))", CheckStatus::Warning,
            "NOT CHECKED (no benchmark elevation)", "<= +/- " + fmtNum(lvlTolM, 4) + " m",
            "All stations have elevations, but Initial Elevation was not supplied for loop closure comparison.",
            "Enter Initial Elevation (Opt.) to enable level closure checking."
        });
    } else {
        double lvlErr = out.stations[0].elevation - config.initElevation;
        out.levelClosureChecked = true;
        out.levelMisclosure = lvlErr;
        out.levelClosurePass = (std::abs(lvlErr) <= lvlTolM + 1e-9);
        out.levelClosureStatus = std::string("Level closure: ") + (out.levelClosurePass ? "PASS" : "FAIL") +
            " (" + fmtSigned(lvlErr, out.decimalPlaces) + " m vs +/- " + fmtNum(lvlTolM, 4) + " m)";
        out.selfChecks.push_back({
            "level_closure", "Level Closure Verification (" + fmtNum(lvlConstM, 3) + "*sqrt(km))",
            out.levelClosurePass ? CheckStatus::Pass : CheckStatus::Fail,
            fmtSigned(lvlErr, out.decimalPlaces) + " m", "<= +/- " + fmtNum(lvlTolM, 4) + " m",
            out.levelClosurePass ? "Level closure within " + fmtNum(lvlConstM, 3) + "*sqrt(km) limit." : "Level closure exceeds " + fmtNum(lvlConstM, 3) + "*sqrt(km) limit.", ""
        });
    }

    for (const auto& c : out.selfChecks) {
        if (c.status == CheckStatus::Fail) {
            out.hardErrors.push_back(c.title + ": " + c.explanation);
            if (!c.suggestion.empty()) out.hardErrorFixes.push_back(c.suggestion);
        } else if (c.status == CheckStatus::Warning) {
            out.warnings.push_back(c.explanation);
        }
    }
    if (!out.hardErrors.empty()) {
        out.validationStatus = "FAIL";
        out.validationPassed = false;
    } else if (!out.warnings.empty()) {
        out.validationStatus = "PASS WITH WARNINGS";
        out.validationPassed = true;
        if (out.warningMessage.empty()) out.warningMessage = out.warnings.front();
    } else {
        out.validationStatus = "PASS";
        out.validationPassed = true;
    }

    return out;
}

} // namespace traverse
