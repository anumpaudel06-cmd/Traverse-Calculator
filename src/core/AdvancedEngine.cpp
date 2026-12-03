#include "AdvancedEngine.h"
#include "AngleUtils.h"
#include "UnitConverter.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <numeric>
#include <set>
#include <sstream>

namespace traverse {

namespace {

std::string trimStr(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

std::string toLowerStr(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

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

double nextBearingFromAngle(double prevBearing, double angleDeg,
                            AngleType angleType, ObsDirection obsDir) {
    if (angleType == AngleType::Deflection) {
        return normalizeBearing(prevBearing + angleDeg);
    }
    double backBearing = prevBearing + 180.0;
    if (obsDir == ObsDirection::Clockwise) {
        return normalizeBearing(backBearing + angleDeg);
    }
    return normalizeBearing(backBearing - angleDeg);
}

double prevBearingFromAngle(double nextBearing, double angleAtNextStationDeg,
                            AngleType angleType, ObsDirection obsDir) {
    if (angleType == AngleType::Deflection) {
        return normalizeBearing(nextBearing - angleAtNextStationDeg);
    }
    if (obsDir == ObsDirection::Clockwise) {
        return normalizeBearing(nextBearing - 180.0 - angleAtNextStationDeg);
    }
    return normalizeBearing(nextBearing - 180.0 + angleAtNextStationDeg);
}

void controlledBalanceRoundingTarget(
    const std::vector<double>& rawValues,
    const std::vector<double>& distances,
    int decimals,
    long long targetTicks,
    std::vector<double>& outDisp,
    std::vector<double>& outRoundAdj,
    std::vector<long long>& outTicks
) {
    const size_t n = rawValues.size();
    const double scale = std::pow(10.0, static_cast<double>(decimals));
    const double unit = 1.0 / scale;

    outDisp.resize(n);
    outRoundAdj.assign(n, 0.0);
    outTicks.resize(n);

    std::vector<double> scaled(n);
    long long sumTicks = 0;
    for (size_t i = 0; i < n; ++i) {
        scaled[i] = rawValues[i] * scale;
        outTicks[i] = std::llround(scaled[i]);
        sumTicks += outTicks[i];
    }

    long long diff = sumTicks - targetTicks;
    if (diff != 0 && n > 0) {
        std::vector<size_t> order(n);
        std::iota(order.begin(), order.end(), 0);
        const int step = (diff > 0) ? -1 : 1;
        long long remaining = std::llabs(diff);

        while (remaining > 0) {
            std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
                double resA = static_cast<double>(outTicks[a]) - scaled[a];
                double resB = static_cast<double>(outTicks[b]) - scaled[b];
                if (step < 0) {
                    if (std::abs(resA - resB) > 1e-12) return resA > resB;
                } else {
                    if (std::abs(resA - resB) > 1e-12) return resA < resB;
                }
                return distances[a] > distances[b];
            });

            size_t batch = static_cast<size_t>(std::min<long long>(remaining, static_cast<long long>(n)));
            for (size_t k = 0; k < batch; ++k) {
                size_t idx = order[k];
                outTicks[idx] += step;
                outRoundAdj[idx] += static_cast<double>(step) * unit;
                --remaining;
            }
        }
    }

    for (size_t i = 0; i < n; ++i) {
        outDisp[i] = static_cast<double>(outTicks[i]) / scale;
        if (std::abs(outDisp[i]) < 0.5 * unit) outDisp[i] = 0.0;
        if (std::abs(outRoundAdj[i]) < 0.5 * unit) outRoundAdj[i] = 0.0;
    }
}

void distributeAngleCorrections(
    double totalCorrectionDeg,
    const std::vector<size_t>& activeIndices,
    AngularPrecisionMode precMode,
    std::vector<double>& outCorrDeg,
    std::vector<double>& outCorrSec,
    std::vector<std::string>& outCorrText
) {
    const size_t k = activeIndices.size();
    if (k == 0) return;

    const double totalCorrSec = totalCorrectionDeg * 3600.0;

    if (precMode == AngularPrecisionMode::DecimalSeconds) {
        const double eachDeg = totalCorrectionDeg / static_cast<double>(k);
        const double eachSec = totalCorrSec / static_cast<double>(k);
        for (size_t idx : activeIndices) {
            outCorrDeg[idx] = eachDeg;
            outCorrSec[idx] = eachSec;
            outCorrText[idx] = fmtSigned(eachSec, 2) + "\"";
        }
        return;
    }

    long long totalIntSec = std::llround(totalCorrSec);
    double subSecResidue = totalCorrSec - static_cast<double>(totalIntSec);
    long long q = totalIntSec / static_cast<long long>(k);
    long long rem = totalIntSec - q * static_cast<long long>(k);
    long long absRem = std::llabs(rem);
    int remStep = (rem >= 0) ? 1 : -1;

    for (size_t pos = 0; pos < k; ++pos) {
        size_t idx = activeIndices[pos];
        long long secInt = q + (static_cast<long long>(pos) < absRem ? remStep : 0);
        double secVal = static_cast<double>(secInt);
        if (pos == k - 1 && std::abs(subSecResidue) > 1e-7) {
            secVal += subSecResidue;
        }
        outCorrSec[idx] = secVal;
        outCorrDeg[idx] = secVal / 3600.0;
        if (std::abs(secVal - std::llround(secVal)) < 1e-6) {
            long long rounded = std::llround(secVal);
            outCorrText[idx] = (rounded >= 0 ? "+" : "") + std::to_string(rounded) + "\"";
        } else {
            outCorrText[idx] = fmtSigned(secVal, 2) + "\"";
        }
    }
}

double resolveInputAngle(const StationInput& st, const TraverseProjectConfig& cfg,
                         bool& ok, std::string& err) {
    ok = false;
    if (!st.hasAngle) {
        err = "Missing angle observation.";
        return 0.0;
    }
    if (!st.rawAngleText.empty() && (cfg.angleType == AngleType::Bearing || cfg.angleType == AngleType::Azimuth)) {
        ParsedAngle pa = parseAngleString(st.rawAngleText);
        if (!pa.valid) {
            err = pa.errorMessage;
            return 0.0;
        }
        ok = true;
        return normalizeBearing(pa.decimalDeg);
    }
    if (cfg.angleInputMode == AngleInputMode::DecimalDegrees) {
        if (!std::isfinite(st.angleDecimalDeg)) {
            err = "Invalid decimal-degree angle.";
            return 0.0;
        }
        if (cfg.angleType == AngleType::Deflection) {
            if (std::abs(st.angleDecimalDeg) >= 180.0) {
                err = "Deflection angle must be between -180 and +180 degrees.";
                return 0.0;
            }
            ok = true;
            return st.angleDecimalDeg;
        } else if (cfg.angleType == AngleType::Bearing || cfg.angleType == AngleType::Azimuth) {
            ok = true;
            return normalizeBearing(st.angleDecimalDeg);
        } else {
            if (st.angleDecimalDeg <= 0.0 || st.angleDecimalDeg >= 360.0) {
                err = "Horizontal angle must be strictly between 0° and 360°.";
                return 0.0;
            }
            ok = true;
            return st.angleDecimalDeg;
        }
    }

    if (st.angleMin < 0 || st.angleMin >= 60 ||
        !std::isfinite(st.angleSec) || st.angleSec < 0.0 || st.angleSec >= 60.0) {
        err = "DMS minutes must be 0-59 and seconds 0-<60.";
        return 0.0;
    }

    if (cfg.angleType == AngleType::Deflection) {
        if (st.angleDeg < 0 || st.angleDeg >= 180) {
            err = "Deflection angle degrees must be 0-179.";
            return 0.0;
        }
        double mag = dmsToDecimal(st.angleDeg, st.angleMin, st.angleSec, 1);
        ok = true;
        return (st.deflectionDir >= 0) ? mag : -mag;
    }

    if (st.angleDeg < 0 || st.angleDeg >= 360) {
        err = "Angle degrees must be 0-359.";
        return 0.0;
    }
    double mag = dmsToDecimal(st.angleDeg, st.angleMin, st.angleSec, 1);
    if (cfg.angleType == AngleType::Interior || cfg.angleType == AngleType::Exterior) {
        if (mag <= 0.0 || mag >= 360.0) {
            err = "Horizontal angle must be strictly between 0° and 360°.";
            return 0.0;
        }
    }
    ok = true;
    return mag;
}

double resolveStationBearing(const StationInput& st, AngleInputMode mode, bool& ok, std::string& err) {
    ok = false;
    if (!st.hasBearing) return 0.0;
    if (!st.rawBearingText.empty()) {
        ParsedAngle pa = parseAngleString(st.rawBearingText);
        if (!pa.valid) {
            err = pa.errorMessage;
            return 0.0;
        }
        ok = true;
        return normalizeBearing(pa.decimalDeg);
    }
    if (mode == AngleInputMode::DecimalDegrees) {
        if (!std::isfinite(st.bearingDecimalDeg)) {
            err = "Invalid decimal bearing.";
            return 0.0;
        }
        ok = true;
        return normalizeBearing(st.bearingDecimalDeg);
    }
    if (st.bearingDeg < 0 || st.bearingDeg >= 360 ||
        st.bearingMin < 0 || st.bearingMin >= 60 ||
        !std::isfinite(st.bearingSec) || st.bearingSec < 0.0 || st.bearingSec >= 60.0) {
        err = "Bearing DMS out of range (Deg 0-359, Min 0-59, Sec 0-<60).";
        return 0.0;
    }
    ok = true;
    return normalizeBearing(dmsToDecimal(st.bearingDeg, st.bearingMin, st.bearingSec, 1));
}

bool segmentsIntersect(double ax, double ay, double bx, double by,
                       double cx, double cy, double dx, double dy) {
    auto orient = [](double px, double py, double qx, double qy, double rx, double ry) {
        return (qx - px) * (ry - py) - (qy - py) * (rx - px);
    };
    double o1 = orient(ax, ay, bx, by, cx, cy);
    double o2 = orient(ax, ay, bx, by, dx, dy);
    double o3 = orient(cx, cy, dx, dy, ax, ay);
    double o4 = orient(cx, cy, dx, dy, bx, by);
    return (o1 * o2 < -1e-9) && (o3 * o4 < -1e-9);
}

} // namespace

TraverseResult AdvancedEngine::compute(
    const TraverseProjectConfig& config,
    const std::vector<StationInput>& stations
) {
    TraverseResult out;
    out.hasComputation = true;
    out.engineVersion = EngineVersion::Advanced;
    out.traverseType = config.traverseType;
    out.angleType = config.angleType;
    out.angularPrecisionMode = config.angularPrecisionMode;
    out.obsDirection = config.obsDirection;
    out.traverseDirection = config.traverseDirection;
    out.adjustmentMethod = config.adjustmentMethod;
    out.distanceUnit = config.distanceUnit;
    out.decimalPlaces = std::clamp(config.decimalPlaces, 3, 8);

    const std::string unitSym = UnitConverter::unitSymbol(config.distanceUnit);
    const std::string areaSym = UnitConverter::areaUnitSymbol(config.distanceUnit);
    const bool wholeSec = (config.angularPrecisionMode == AngularPrecisionMode::WholeSeconds);
    const bool isDefl = (config.angleType == AngleType::Deflection);
    const bool isDirectBearing = (config.angleType == AngleType::Bearing || config.angleType == AngleType::Azimuth);
    const bool isClosed = (config.traverseType == TraverseType::ClosedLoop);
    const bool isLink = (config.traverseType == TraverseType::Link);
    const bool isOpen = (config.traverseType == TraverseType::Open);

    auto failEarly = [&](int code, const std::string& msg, const std::string& fix) -> TraverseResult {
        out.isValid = false;
        out.validationPassed = false;
        out.validationStatus = "FAIL";
        out.errorCode = code;
        out.errorMessage = msg;
        out.hardErrors.push_back(msg);
        if (!fix.empty()) out.hardErrorFixes.push_back(fix);
        return out;
    };

    const int n = static_cast<int>(stations.size());
    const int minStations = isClosed ? 3 : (isLink ? 2 : 1);
    if (n < minStations) {
        std::string msg = isClosed
            ? "A closed-loop traverse requires at least 3 stations."
            : (isLink ? "A link traverse requires at least 2 legs/stations."
                      : "An open traverse requires at least 1 leg/station.");
        out.selfChecks.push_back({
            "input_valid", "1. Input & Geometry Validation", CheckStatus::Fail,
            std::to_string(n) + " stations", ">= " + std::to_string(minStations) + " stations",
            msg, "Add more stations to complete the traverse."
        });
        return failEarly(2, msg, "Add more stations so station count >= " + std::to_string(minStations) + ".");
    }

    // 1. Validate config parameters (never silently assume invalid tolerances or NaN/Inf)
    if (!std::isfinite(config.initEasting) || !std::isfinite(config.initNorthing)) {
        return failEarly(3, "Initial Easting and Northing must be valid numbers.",
                         "Enter valid finite numbers for Initial Easting and Initial Northing.");
    }
    if (config.hasInitElevation && !std::isfinite(config.initElevation)) {
        return failEarly(3, "Initial Elevation must be a valid number.",
                         "Enter a valid finite number for Initial Elevation or leave it blank.");
    }
    if (isLink && (!std::isfinite(config.endEasting) || !std::isfinite(config.endNorthing))) {
        return failEarly(3, "Link traverse requires valid known Closing Easting and Closing Northing.",
                         "Enter valid Closing End Easting and Northing.");
    }
    if (isLink && config.hasClosingElevation && !std::isfinite(config.endElevation)) {
        return failEarly(3, "Closing Elevation must be a valid number.",
                         "Enter a valid finite number for Closing Elevation or leave it blank.");
    }
    if (!std::isfinite(config.angularConstantA) || config.angularConstantA <= 0.0) {
        return failEarly(15, "Angular tolerance constant (a) must be greater than 0 arcseconds.",
                         "Enter a positive angular tolerance constant (e.g. 15).");
    }
    if (!std::isfinite(config.minRelativePrecision) || config.minRelativePrecision < 0.0) {
        return failEarly(15, "Minimum required precision (1:N) must be 0 (advisory) or a positive number.",
                         "Enter 0 for advisory-only or a positive denominator such as 5000.");
    }
    if (!std::isfinite(config.coordClosureTol) || config.coordClosureTol <= 0.0) {
        return failEarly(15, "Coordinate closure tolerance must be greater than 0 metres.",
                         "Enter a positive coordinate closure tolerance (e.g. 0.001).");
    }
    if (!std::isfinite(config.levelClosureConstM) || config.levelClosureConstM <= 0.0) {
        return failEarly(15, "Levelling tolerance constant must be greater than 0 m/sqrt(km).",
                         "Enter a positive levelling tolerance constant (e.g. 0.005).");
    }

    // Validate stations & resolve any per-station known bearings
    std::vector<std::string> stnNames(n);
    std::set<std::string> seenNames;
    std::set<std::string> seenPointIds;
    std::vector<double> obsAngles(n, 0.0);
    std::vector<double> distances(n, 0.0);
    std::vector<bool> hasKnownBrg(n, false);
    std::vector<double> knownBrgDeg(n, 0.0);
    std::vector<int> knownBrgIndices;

    for (int i = 0; i < n; ++i) {
        const auto& st = stations[i];
        std::string pid = trimStr(st.pointId);
        if (!pid.empty()) {
            std::string pidKey = toLowerStr(pid);
            if (!seenPointIds.insert(pidKey).second) {
                return failEarly(6, "Duplicate Point / Station ID detected: '" + pid + "'.",
                                 "Ensure each station row has a unique Point ID.");
            }
        }
        std::string name = trimStr(st.stationName);
        if (name.empty()) {
            return failEarly(3, "Missing station name at row " + std::to_string(i + 1) + ".",
                             "Fill in the Station name on row " + std::to_string(i + 1) + ".");
        }
        std::string key = toLowerStr(name);
        if (!seenNames.insert(key).second) {
            return failEarly(6, "Duplicate station name detected: '" + name + "'.",
                             "Use unique station names per setup row (closed loop automatically closes back to the first station).");
        }
        stnNames[i] = name;

        if (!st.hasDistance || !std::isfinite(st.distance) || st.distance <= 0.0) {
            return failEarly(5, "Invalid distance at station '" + name + "': must be > 0 " + unitSym + ".",
                             "Enter a positive distance (> 0) for station '" + name + "'.");
        }
        if (st.hasElevation && !std::isfinite(st.elevation)) {
            return failEarly(3, "Invalid elevation at station '" + name + "': must be a valid number.",
                             "Enter a finite elevation value or leave it blank.");
        }
        distances[i] = st.distance;

        if (st.hasBearing) {
            bool bOk = false;
            std::string bErr;
            double b = resolveStationBearing(st, config.angleInputMode, bOk, bErr);
            if (!bOk) {
                return failEarly(4, "Bearing error at station '" + name + "': " + bErr,
                                 "Correct the bearing DMS/DD format at station '" + name + "'.");
            }
            hasKnownBrg[i] = true;
            knownBrgDeg[i] = b;
            knownBrgIndices.push_back(i);
        }

        bool needAngle = isClosed || isDirectBearing || (i > 0);
        if (needAngle) {
            bool aOk = false;
            std::string aErr;
            obsAngles[i] = resolveInputAngle(st, config, aOk, aErr);
            if (!aOk) {
                return failEarly(4, "Station '" + name + "': " + aErr,
                                 "Enter a valid angle observation for station '" + name + "'.");
            }
        } else if (st.hasAngle) {
            bool aOk = false;
            std::string aErr;
            double v = resolveInputAngle(st, config, aOk, aErr);
            if (aOk) obsAngles[i] = v;
        }
    }

    // Legacy fallback: if no row had a bearing in the table, check config.hasInitBearing
    if (!isDirectBearing && knownBrgIndices.empty() && config.hasInitBearing) {
        double fallbackB = (config.angleInputMode == AngleInputMode::DecimalDegrees)
            ? normalizeBearing(config.initBearingDecimalDeg)
            : normalizeBearing(dmsToDecimal(config.initBearingDeg, config.initBearingMin, config.initBearingSec, 1));
        hasKnownBrg[0] = true;
        knownBrgDeg[0] = fallbackB;
        knownBrgIndices.push_back(0);
    }

    if (!isDirectBearing && knownBrgIndices.empty()) {
        std::string msg = "Enter at least one known Bearing in the station table (for any station row) so the remaining bearings can be calculated.";
        out.selfChecks.push_back({
            "brg_ref", "Reference Bearing Check", CheckStatus::Fail,
            "No bearing supplied", ">= 1 station bearing in table",
            msg, "Enter the known bearing of any line/station in the Bearing column of the table."
        });
        return failEarly(3, msg, "Enter at least one known bearing in the station table.");
    }

    int refIdx = isDirectBearing ? 0 : knownBrgIndices.front();
    out.referenceBearingIndex = refIdx;
    out.referenceStationName = stnNames[refIdx];

    // Convention sanity check
    bool conventionMismatch = false;
    std::string conventionNote;
    if (isClosed && config.angleType == AngleType::Interior) {
        if (config.traverseDirection == TraverseDirection::Clockwise && config.obsDirection == ObsDirection::Clockwise) {
            conventionMismatch = true;
            conventionNote = "For a Clockwise closed traverse, interior angles are normally observed Anticlockwise (angles to the left).";
        } else if (config.traverseDirection == TraverseDirection::Anticlockwise && config.obsDirection == ObsDirection::Anticlockwise) {
            conventionMismatch = true;
            conventionNote = "For an Anticlockwise closed traverse, interior angles are normally observed Clockwise (angles to the right).";
        }
    } else if (isClosed && config.angleType == AngleType::Exterior) {
        if (config.traverseDirection == TraverseDirection::Clockwise && config.obsDirection == ObsDirection::Anticlockwise) {
            conventionMismatch = true;
            conventionNote = "For a Clockwise closed traverse, exterior angles are normally observed Clockwise (angles to the right).";
        } else if (config.traverseDirection == TraverseDirection::Anticlockwise && config.obsDirection == ObsDirection::Clockwise) {
            conventionMismatch = true;
            conventionNote = "For an Anticlockwise closed traverse, exterior angles are normally observed Anticlockwise (angles to the left).";
        }
    }

    // Angular sum and adjustment
    double sumObs = 0.0;
    for (double a : obsAngles) sumObs += a;
    out.sumObsAnglesDeg = sumObs;
    out.sumObsAnglesDms = formatDms(sumObs, false, isDefl, wholeSec);

    std::vector<double> corrAngles = obsAngles;
    std::vector<double> angleCorrDeg(n, 0.0);
    std::vector<double> angleCorrSec(n, 0.0);
    std::vector<std::string> angleCorrText(n, "0\"");

    bool angCheckApplicable = false;
    bool angPass = true;
    double theoreticalSum = 0.0;
    double angMisclosureDeg = 0.0;
    double angMisclosureSec = 0.0;
    double totalCorrSec = 0.0;
    double angTolSec = 0.0;

    if (isClosed && !isDirectBearing) {
        angCheckApplicable = true;
        if (config.angleType == AngleType::Interior) {
            theoreticalSum = static_cast<double>(n - 2) * 180.0;
        } else if (config.angleType == AngleType::Exterior) {
            theoreticalSum = static_cast<double>(n + 2) * 180.0;
        } else {
            theoreticalSum = (config.traverseDirection == TraverseDirection::Clockwise) ? 360.0 : -360.0;
        }
        angMisclosureDeg = sumObs - theoreticalSum;
        angMisclosureSec = angMisclosureDeg * 3600.0;
        totalCorrSec = -angMisclosureSec;
        const double aConst = (config.angularConstantA > 0.0) ? config.angularConstantA : 15.0;
        angTolSec = aConst * std::sqrt(static_cast<double>(n));
        angPass = (std::abs(angMisclosureSec) <= angTolSec + 1e-9);

        std::vector<size_t> active(n);
        std::iota(active.begin(), active.end(), 0);
        distributeAngleCorrections(-angMisclosureDeg, active, config.angularPrecisionMode,
                                   angleCorrDeg, angleCorrSec, angleCorrText);
        for (int i = 0; i < n; ++i) {
            corrAngles[i] = obsAngles[i] + angleCorrDeg[i];
        }
    } else if (isLink && !isDirectBearing && knownBrgIndices.size() >= 2) {
        // Link traverse with two known bearings in the table (k1 < k2): adjust intermediate angles!
        int k1 = knownBrgIndices.front();
        int k2 = knownBrgIndices.back();
        angCheckApplicable = true;
        double b = knownBrgDeg[k1];
        for (int i = k1 + 1; i <= k2; ++i) {
            b = nextBearingFromAngle(b, obsAngles[i], config.angleType, config.obsDirection);
        }
        angMisclosureDeg = shortestAngularDiff(b, knownBrgDeg[k2]);
        angMisclosureSec = angMisclosureDeg * 3600.0;
        totalCorrSec = -angMisclosureSec;
        int spanCount = std::max(1, k2 - k1);
        const double aConst = (config.angularConstantA > 0.0) ? config.angularConstantA : 15.0;
        angTolSec = aConst * std::sqrt(static_cast<double>(spanCount));
        angPass = (std::abs(angMisclosureSec) <= angTolSec + 1e-9);

        double totalAngleDelta = -angMisclosureDeg;
        if (config.angleType != AngleType::Deflection && config.obsDirection == ObsDirection::Anticlockwise) {
            totalAngleDelta = -totalAngleDelta;
        }
        std::vector<size_t> active;
        for (int i = k1 + 1; i <= k2; ++i) active.push_back(static_cast<size_t>(i));
        distributeAngleCorrections(totalAngleDelta, active, config.angularPrecisionMode,
                                   angleCorrDeg, angleCorrSec, angleCorrText);
        for (int i = k1 + 1; i <= k2; ++i) {
            corrAngles[i] = obsAngles[i] + angleCorrDeg[i];
        }
        theoreticalSum = sumObs - angMisclosureDeg;
    }

    double sumCorrAngles = 0.0;
    for (double ca : corrAngles) sumCorrAngles += ca;

    out.theoreticalAngleSumDeg = theoreticalSum;
    out.theoreticalAngleSumDms = formatDms(theoreticalSum, false, isDefl, wholeSec);
    out.angularMisclosureDeg = angMisclosureDeg;
    out.angularMisclosureSec = angMisclosureSec;
    out.totalAngleCorrectionSec = totalCorrSec;
    out.angularToleranceSec = angTolSec;
    out.angleCorrectionPerStnDeg = (n > 0) ? (-angMisclosureDeg / static_cast<double>(n)) : 0.0;
    out.sumCorrAnglesDeg = sumCorrAngles;
    out.sumCorrAnglesDms = formatDms(sumCorrAngles, false, isDefl, wholeSec);

    // Calculate Bearings of ALL stations from ANY reference station refIdx (both forward & backward)
    std::vector<double> bearings(n, 0.0);
    double maxConsistencySec = 0.0;
    double maxForeBackErrSec = 0.0;

    if (isDirectBearing) {
        for (int i = 0; i < n; ++i) {
            bearings[i] = normalizeBearing(corrAngles[i]);
        }
    } else {
        std::vector<double> fwd(n, 0.0), bwd(n, 0.0);
        fwd[refIdx] = knownBrgDeg[refIdx];
        bwd[refIdx] = knownBrgDeg[refIdx];

        if (isClosed) {
            for (int step = 1; step < n; ++step) {
                int prev = (refIdx + step - 1) % n;
                int cur = (refIdx + step) % n;
                fwd[cur] = nextBearingFromAngle(fwd[prev], corrAngles[cur], config.angleType, config.obsDirection);
            }
            for (int step = 1; step < n; ++step) {
                int next = (refIdx - step + 1 + n) % n;
                int cur = (refIdx - step + n) % n;
                bwd[cur] = prevBearingFromAngle(bwd[next], corrAngles[next], config.angleType, config.obsDirection);
            }
            for (int i = 0; i < n; ++i) {
                double diffSec = std::abs(shortestAngularDiff(fwd[i], bwd[i])) * 3600.0;
                maxConsistencySec = std::max(maxConsistencySec, diffSec);
            }
        } else {
            // Link / Open: propagate forward refIdx -> n-1 and backward refIdx -> 0
            for (int i = refIdx + 1; i < n; ++i) {
                fwd[i] = nextBearingFromAngle(fwd[i - 1], corrAngles[i], config.angleType, config.obsDirection);
            }
            for (int i = refIdx - 1; i >= 0; --i) {
                fwd[i] = prevBearingFromAngle(fwd[i + 1], corrAngles[i + 1], config.angleType, config.obsDirection);
            }
        }
        bearings = fwd;
    }

    for (int i = 0; i < n; ++i) {
        double bb = normalizeBearing(bearings[i] + 180.0);
        double fbDiff = std::abs(std::abs(bb - bearings[i]) - 180.0) * 3600.0;
        maxForeBackErrSec = std::max(maxForeBackErrSec, fbDiff);
    }

    double closingBearingCheck = bearings[refIdx];
    double bearingClosureErr = 0.0;
    if (isClosed && !isDirectBearing) {
        int prevToRef = (refIdx - 1 + n) % n;
        closingBearingCheck = nextBearingFromAngle(bearings[prevToRef], corrAngles[refIdx],
                                                   config.angleType, config.obsDirection);
        bearingClosureErr = shortestAngularDiff(closingBearingCheck, bearings[refIdx]);
    } else if (isLink && !isDirectBearing && knownBrgIndices.size() >= 2) {
        int lastKnown = knownBrgIndices.back();
        closingBearingCheck = bearings[lastKnown];
        bearingClosureErr = shortestAngularDiff(closingBearingCheck, knownBrgDeg[lastKnown]);
    } else {
        closingBearingCheck = bearings[n - 1];
    }

    out.initBearingDeg = bearings[0];
    out.initBearingDms = formatDms(bearings[0], true, false, wholeSec);
    out.closingBearingCheckDeg = closingBearingCheck;
    out.closingBearingDms = formatDms(closingBearingCheck, true, false, wholeSec);
    out.bearingClosureErrDeg = bearingClosureErr;
    out.maxBearingConsistencyDiffSec = maxConsistencySec;
    out.maxForeBackErrSec = maxForeBackErrSec;

    // Latitudes & Departures
    std::vector<double> deltaE(n, 0.0), deltaN(n, 0.0);
    double totalDist = 0.0;
    double sumDE = 0.0, sumDN = 0.0;
    double sumAbsDE = 0.0, sumAbsDN = 0.0;

    for (int i = 0; i < n; ++i) {
        double rad = degToRad(bearings[i]);
        deltaE[i] = distances[i] * std::sin(rad);
        deltaN[i] = distances[i] * std::cos(rad);
        totalDist += distances[i];
        sumDE += deltaE[i];
        sumDN += deltaN[i];
        sumAbsDE += std::abs(deltaE[i]);
        sumAbsDN += std::abs(deltaN[i]);
    }

    out.totalDistance = totalDist;
    out.sumDeltaE = sumDE;
    out.sumDeltaN = sumDN;
    out.sumAbsDeltaE = sumAbsDE;
    out.sumAbsDeltaN = sumAbsDN;

    if (!std::isfinite(totalDist) || totalDist <= 0.0) {
        return failEarly(10, "Invalid or zero traverse perimeter: total distance must be greater than 0.",
                         "Check that all leg distances are positive numbers.");
    }

    double targetEndE = config.initEasting;
    double targetEndN = config.initNorthing;
    if (isLink) {
        targetEndE = config.endEasting;
        targetEndN = config.endNorthing;
    } else if (isOpen) {
        targetEndE = config.initEasting + sumDE;
        targetEndN = config.initNorthing + sumDN;
    }

    double misclosureE = isOpen ? 0.0 : ((config.initEasting + sumDE) - targetEndE);
    double misclosureN = isOpen ? 0.0 : ((config.initNorthing + sumDN) - targetEndN);
    double linearMisclosure = isOpen ? 0.0 : std::hypot(misclosureE, misclosureN);
    bool exactClosure = (!isOpen && linearMisclosure < 1e-12);
    double relPrecDenom = (exactClosure || isOpen || linearMisclosure <= 1e-12) ? 0.0 : (totalDist / linearMisclosure);

    out.linearMisclosure = linearMisclosure;
    out.isExactClosure = exactClosure;
    out.relativePrecisionDenom = relPrecDenom;
    out.roundedLinearMisclosure = std::round(linearMisclosure * 10000.0) / 10000.0;
    out.roundedRelPrecisionDenom = (exactClosure || isOpen || out.roundedLinearMisclosure <= 1e-12)
        ? 0.0
        : (totalDist / out.roundedLinearMisclosure);
    out.targetClosingEasting = targetEndE;
    out.targetClosingNorthing = targetEndN;

    if (isOpen) {
        double chordE = -sumDE;
        double chordN = -sumDN;
        out.closingLineDistance = std::hypot(chordE, chordN);
        out.closingLineBearingDeg = (out.closingLineDistance < 1e-12) ? 0.0 : normalizeBearing(radToDeg(std::atan2(chordE, chordN)));
        out.closingLineBearingDms = (out.closingLineDistance < 1e-12) ? "0° 00' 00\"" : formatDms(out.closingLineBearingDeg, true, false, wholeSec);
    } else {
        out.closingLineDistance = linearMisclosure;
        out.closingLineBearingDeg = exactClosure ? 0.0 : normalizeBearing(radToDeg(std::atan2(-misclosureE, -misclosureN)));
        out.closingLineBearingDms = exactClosure ? "Exact (0.000)" : formatDms(out.closingLineBearingDeg, true, false, wholeSec);
    }

    // Adjustment (Bowditch or Transit)
    std::vector<double> corrE(n, 0.0), corrN(n, 0.0);
    bool transitZeroDenom = false;
    if (!isOpen) {
        if (config.adjustmentMethod == AdjustmentMethod::Bowditch) {
            for (int i = 0; i < n; ++i) {
                corrE[i] = -misclosureE * (distances[i] / totalDist);
                corrN[i] = -misclosureN * (distances[i] / totalDist);
            }
        } else {
            if (sumAbsDE <= 1e-12 || sumAbsDN <= 1e-12) {
                transitZeroDenom = true;
                for (int i = 0; i < n; ++i) {
                    corrE[i] = -misclosureE * (distances[i] / totalDist);
                    corrN[i] = -misclosureN * (distances[i] / totalDist);
                }
            } else {
                for (int i = 0; i < n; ++i) {
                    corrE[i] = -misclosureE * (std::abs(deltaE[i]) / sumAbsDE);
                    corrN[i] = -misclosureN * (std::abs(deltaN[i]) / sumAbsDN);
                }
            }
        }
    }

    std::vector<double> adjDERaw(n, 0.0), adjDNRaw(n, 0.0);
    double sumCorrE = 0.0, sumCorrN = 0.0;
    double sumAdjDERaw = 0.0, sumAdjDNRaw = 0.0;
    for (int i = 0; i < n; ++i) {
        adjDERaw[i] = deltaE[i] + corrE[i];
        adjDNRaw[i] = deltaN[i] + corrN[i];
        sumCorrE += corrE[i];
        sumCorrN += corrN[i];
        sumAdjDERaw += adjDERaw[i];
        sumAdjDNRaw += adjDNRaw[i];
    }
    out.sumCorrERaw = sumCorrE;
    out.sumCorrNRaw = sumCorrN;
    out.sumAdjDeltaERaw = sumAdjDERaw;
    out.sumAdjDeltaNRaw = sumAdjDNRaw;

    const double scale = std::pow(10.0, static_cast<double>(out.decimalPlaces));
    long long startTicksE = std::llround(config.initEasting * scale);
    long long startTicksN = std::llround(config.initNorthing * scale);

    std::vector<double> dispAdjDE, dispAdjDN, roundAdjE, roundAdjN;
    std::vector<long long> ticksDE, ticksDN;

    if (isOpen) {
        dispAdjDE.resize(n);
        dispAdjDN.resize(n);
        roundAdjE.assign(n, 0.0);
        roundAdjN.assign(n, 0.0);
        ticksDE.resize(n);
        ticksDN.resize(n);
        for (int i = 0; i < n; ++i) {
            ticksDE[i] = std::llround(adjDERaw[i] * scale);
            ticksDN[i] = std::llround(adjDNRaw[i] * scale);
            dispAdjDE[i] = static_cast<double>(ticksDE[i]) / scale;
            dispAdjDN[i] = static_cast<double>(ticksDN[i]) / scale;
            roundAdjE[i] = dispAdjDE[i] - adjDERaw[i];
            roundAdjN[i] = dispAdjDN[i] - adjDNRaw[i];
        }
    } else {
        long long endTicksE = std::llround(targetEndE * scale);
        long long endTicksN = std::llround(targetEndN * scale);
        controlledBalanceRoundingTarget(adjDERaw, distances, out.decimalPlaces, endTicksE - startTicksE,
                                        dispAdjDE, roundAdjE, ticksDE);
        controlledBalanceRoundingTarget(adjDNRaw, distances, out.decimalPlaces, endTicksN - startTicksN,
                                        dispAdjDN, roundAdjN, ticksDN);
    }

    long long sumTicksE = 0, sumTicksN = 0;
    double totalRoundE = 0.0, totalRoundN = 0.0;
    for (int i = 0; i < n; ++i) {
        sumTicksE += ticksDE[i];
        sumTicksN += ticksDN[i];
        totalRoundE += roundAdjE[i];
        totalRoundN += roundAdjN[i];
    }
    out.sumDispAdjDeltaE = static_cast<double>(sumTicksE) / scale;
    out.sumDispAdjDeltaN = static_cast<double>(sumTicksN) / scale;
    out.totalRoundingAdjE = totalRoundE;
    out.totalRoundingAdjN = totalRoundN;

    std::vector<double> eRaw(n + 1), nRaw(n + 1);
    std::vector<long long> eTicks(n + 1), nTicks(n + 1);
    std::vector<double> eDisp(n + 1), nDisp(n + 1);

    eRaw[0] = config.initEasting;
    nRaw[0] = config.initNorthing;
    eTicks[0] = startTicksE;
    nTicks[0] = startTicksN;
    eDisp[0] = static_cast<double>(eTicks[0]) / scale;
    nDisp[0] = static_cast<double>(nTicks[0]) / scale;

    for (int i = 0; i < n; ++i) {
        eRaw[i + 1] = eRaw[i] + adjDERaw[i];
        nRaw[i + 1] = nRaw[i] + adjDNRaw[i];
        eTicks[i + 1] = eTicks[i] + ticksDE[i];
        nTicks[i + 1] = nTicks[i] + ticksDN[i];
        eDisp[i + 1] = static_cast<double>(eTicks[i + 1]) / scale;
        nDisp[i + 1] = static_cast<double>(nTicks[i + 1]) / scale;
    }

    out.closingEastingRaw = eRaw[n];
    out.closingNorthingRaw = nRaw[n];
    out.dispClosingEasting = eDisp[n];
    out.dispClosingNorthing = nDisp[n];
    out.coordClosureErrE = isOpen ? 0.0 : (eDisp[n] - static_cast<double>(std::llround(targetEndE * scale)) / scale);
    out.coordClosureErrN = isOpen ? 0.0 : (nDisp[n] - static_cast<double>(std::llround(targetEndN * scale)) / scale);

    // Shoelace Area + DMD Cross-Check + Self-Intersection Check
    double sumEN = 0.0, sumNE = 0.0;
    std::vector<double> termEN(n, 0.0), termNE(n, 0.0), dmdVals(n, 0.0);
    double dmdAreaSqUnits = 0.0;
    if (isClosed) {
        for (int i = 0; i < n; ++i) {
            int next = (i + 1) % n;
            termEN[i] = eRaw[i] * nRaw[next];
            termNE[i] = nRaw[i] * eRaw[next];
            sumEN += termEN[i];
            sumNE += termNE[i];
        }
        double dmd = adjDERaw[0];
        dmdVals[0] = dmd;
        double dmdSum = dmd * adjDNRaw[0];
        for (int i = 1; i < n; ++i) {
            dmd = dmd + adjDERaw[i - 1] + adjDERaw[i];
            dmdVals[i] = dmd;
            dmdSum += dmd * adjDNRaw[i];
        }
        dmdAreaSqUnits = 0.5 * std::abs(dmdSum);
    }

    double signedDoubleArea = sumEN - sumNE;
    double areaSqUnits = 0.5 * std::abs(signedDoubleArea);
    double areaSqM = UnitConverter::convertArea(areaSqUnits, config.distanceUnit, DistanceUnit::Meters);
    double areaHa = areaSqM / 10000.0;
    bool detectedCW = (signedDoubleArea < 0.0);

    out.sumAreaEN = sumEN;
    out.sumAreaNE = sumNE;
    out.signedDoubleArea = signedDoubleArea;
    out.areaSqUnits = areaSqUnits;
    out.areaSqM = areaSqM;
    out.areaHectares = areaHa;
    out.dmdAreaSqUnits = dmdAreaSqUnits;
    out.dmdAreaSqM = UnitConverter::convertArea(dmdAreaSqUnits, config.distanceUnit, DistanceUnit::Meters);
    out.detectedClockwise = detectedCW;

    if (n >= 4) {
        for (int i = 0; i < n; ++i) {
            for (int j = i + 2; j < n; ++j) {
                if (isClosed && i == 0 && j == n - 1) continue;
                if (segmentsIntersect(eRaw[i], nRaw[i], eRaw[i + 1], nRaw[i + 1],
                                      eRaw[j], nRaw[j], eRaw[j + 1], nRaw[j + 1])) {
                    out.hasSelfIntersection = true;
                    out.selfIntersectionInfo = "Lines " + stnNames[i] + "-" + stnNames[(i + 1) % n] +
                        " and " + stnNames[j] + "-" + stnNames[(j + 1) % n] + " cross each other.";
                    break;
                }
            }
            if (out.hasSelfIntersection) break;
        }
    }

    bool polyOrientMismatch = false;
    if (isClosed && areaSqUnits > 1e-6 && !isDirectBearing) {
        bool expectedCW = (config.traverseDirection == TraverseDirection::Clockwise);
        if (detectedCW != expectedCW) polyOrientMismatch = true;
    }

    // Populate Station Results + check extra known bearings
    double maxExtraKnownBrgDiffSec = 0.0;
    std::string extraBrgMismatchDesc;
    out.stations.resize(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        auto& sr = out.stations[i];
        sr.index = i;
        sr.pointId = stations[i].pointId;
        sr.stationName = stnNames[i];
        if (isClosed) {
            sr.lineName = stnNames[i] + "-" + stnNames[(i + 1) % n];
        } else if (i + 1 < n) {
            sr.lineName = stnNames[i] + "-" + stnNames[i + 1];
        } else {
            sr.lineName = stnNames[i] + (isLink ? "-END" : "-NEXT");
        }

        sr.obsAngleDeg = obsAngles[i];
        sr.obsAngleDms = isDirectBearing
            ? formatDms(obsAngles[i], true, false, wholeSec)
            : formatDms(obsAngles[i], false, isDefl, wholeSec);
        sr.angleCorrectionDeg = angleCorrDeg[i];
        sr.angleCorrectionSec = angleCorrSec[i];
        sr.angleCorrectionText = angleCorrText[i];
        sr.corrAngleDeg = corrAngles[i];
        sr.corrAngleDms = isDirectBearing
            ? formatDms(corrAngles[i], true, false, wholeSec)
            : formatDms(corrAngles[i], false, isDefl, wholeSec);

        sr.isReferenceBearing = (!isDirectBearing && i == refIdx) || isDirectBearing;
        sr.bearingDeg = bearings[i];
        sr.bearingDms = formatDms(bearings[i], true, false, wholeSec);
        sr.backBearingDeg = normalizeBearing(bearings[i] + 180.0);
        sr.backBearingDms = formatDms(sr.backBearingDeg, true, false, wholeSec);
        sr.quadrantBearing = formatQuadrantBearing(bearings[i], wholeSec);

        if (!isDirectBearing && hasKnownBrg[i] && i != refIdx) {
            sr.hasKnownBearingCheck = true;
            sr.knownBearingInputDeg = knownBrgDeg[i];
            sr.bearingCheckDiffSec = shortestAngularDiff(bearings[i], knownBrgDeg[i]) * 3600.0;
            if (std::abs(sr.bearingCheckDiffSec) > maxExtraKnownBrgDiffSec) {
                maxExtraKnownBrgDiffSec = std::abs(sr.bearingCheckDiffSec);
                extraBrgMismatchDesc = "Station " + stnNames[i] + " diff = " + fmtSigned(sr.bearingCheckDiffSec, 2) + "\"";
            }
        }

        sr.distance = distances[i];
        sr.deltaERaw = deltaE[i];
        sr.deltaNRaw = deltaN[i];
        sr.corrERaw = corrE[i];
        sr.corrNRaw = corrN[i];
        sr.adjDeltaERaw = adjDERaw[i];
        sr.adjDeltaNRaw = adjDNRaw[i];
        sr.roundingAdjE = roundAdjE[i];
        sr.roundingAdjN = roundAdjN[i];
        sr.dispAdjDeltaE = dispAdjDE[i];
        sr.dispAdjDeltaN = dispAdjDN[i];

        auto roundDec = [&](double val) { return std::round(val * scale) / scale; };
        double unitTol = 0.5 / scale;
        if (std::abs((roundDec(deltaN[i]) + roundDec(corrN[i])) - dispAdjDN[i]) > unitTol) {
            sr.latRoundingMismatch = true;
            out.roundingMismatchLines.push_back(sr.lineName + " (Lat dN)");
        }
        if (std::abs((roundDec(deltaE[i]) + roundDec(corrE[i])) - dispAdjDE[i]) > unitTol) {
            sr.depRoundingMismatch = true;
            out.roundingMismatchLines.push_back(sr.lineName + " (Dep dE)");
        }

        sr.eastingRaw = eRaw[i];
        sr.northingRaw = nRaw[i];
        sr.dispEasting = eDisp[i];
        sr.dispNorthing = nDisp[i];
        sr.nextEastingRaw = eRaw[i + 1];
        sr.nextNorthingRaw = nRaw[i + 1];
        sr.dispNextEasting = eDisp[i + 1];
        sr.dispNextNorthing = nDisp[i + 1];

        if (i == 0 && !stations[0].hasElevation && config.hasInitElevation) {
            sr.hasElevation = true;
            sr.elevation = config.initElevation;
        } else {
            sr.hasElevation = stations[i].hasElevation;
            sr.elevation = stations[i].hasElevation ? stations[i].elevation : 0.0;
        }
        sr.areaTermEN = termEN[i];
        sr.areaTermNE = termNE[i];
        sr.dmdValue = dmdVals[i];
        sr.remarks = trimStr(stations[i].remarks);
    }

    // ==================== 15 COMPREHENSIVE TRAVERSE CHECKS ====================
    // 1. Input & Geometry Check
    out.selfChecks.push_back({
        "input_valid", "1. Input & Geometry Validation", CheckStatus::Pass,
        std::to_string(n) + " unique stations", ">= " + std::to_string(minStations) + " stations, distances > 0",
        "All station names, angles, reference bearing, and positive distances are valid.", ""
    });

    // 2. Angle Convention & Polygon Direction Check
    out.selfChecks.push_back({
        "convention", "2. Angle Convention & Orientation Check",
        (conventionMismatch || polyOrientMismatch) ? CheckStatus::Warning : CheckStatus::Pass,
        conventionMismatch ? "Convention mismatch" : (polyOrientMismatch ? "Orientation differs" : "Consistent"),
        "Matched CW/CCW & Obs Dir",
        conventionMismatch ? conventionNote
            : (polyOrientMismatch ? "Polygon area winding contradicts selected Traverse Direction."
                                  : "Observation direction and traverse winding direction are consistent."),
        (conventionMismatch || polyOrientMismatch)
            ? "Check Observation Direction (Left/Right) vs Traverse Direction (Clockwise/Anticlockwise)." : ""
    });

    // 3. Observed vs Theoretical Angular Sum
    if (angCheckApplicable) {
        std::string hint;
        if (isClosed && config.angleType == AngleType::Interior &&
            std::abs(sumObs - static_cast<double>(n + 2) * 180.0) < 5.0) {
            hint = "Observed sum matches (n+2)*180° — check if your angles are Exterior angles!";
        } else if (isClosed && config.angleType == AngleType::Exterior &&
                   std::abs(sumObs - static_cast<double>(n - 2) * 180.0) < 5.0) {
            hint = "Observed sum matches (n-2)*180° — check if your angles are Interior angles!";
        }
        out.selfChecks.push_back({
            "ang_sum_obs", "3. Observed vs Theoretical Angular Sum",
            angPass ? CheckStatus::Pass : CheckStatus::Warning,
            out.sumObsAnglesDms, out.theoreticalAngleSumDms,
            "Observed sum compared against theoretical geometric sum.", hint
        });
    } else {
        out.selfChecks.push_back({
            "ang_sum_obs", "3. Observed vs Theoretical Angular Sum", CheckStatus::Info,
            "N/A", "N/A",
            isOpen ? "Open traverse has no closed angular sum rule." : "Direct bearings/single-reference link traverse.", ""
        });
    }

    // 4. Angular Misclosure vs Tolerance (a * sqrt(n))
    if (angCheckApplicable) {
        out.selfChecks.push_back({
            "ang_tol", "4. Angular Misclosure vs Tolerance (a*sqrt(n))",
            angPass ? CheckStatus::Pass : CheckStatus::Fail,
            fmtSigned(angMisclosureSec, 2) + "\" (corr " + fmtSigned(totalCorrSec, 2) + "\")",
            "+/- " + fmtNum(angTolSec, 2) + "\" (a=" + fmtNum(config.angularConstantA, 1) + "\")",
            angPass ? "Angular misclosure is within allowable tolerance."
                    : "Angular misclosure exceeds allowable tolerance a*sqrt(n).",
            angPass ? "" : "Verify field readings or check Interior vs Exterior angle convention."
        });
    } else {
        out.selfChecks.push_back({
            "ang_tol", "4. Angular Misclosure vs Tolerance (a*sqrt(n))", CheckStatus::Info,
            "N/A", "N/A", "Not applicable for current mode.", ""
        });
    }

    // 5. Adjusted Angular Sum Exactness
    if (angCheckApplicable) {
        bool sumExact = std::abs(sumCorrAngles - theoreticalSum) < 1e-8;
        out.selfChecks.push_back({
            "ang_sum_adj", "5. Adjusted Angular Sum Exactness",
            sumExact ? CheckStatus::Pass : CheckStatus::Fail,
            out.sumCorrAnglesDms, out.theoreticalAngleSumDms,
            sumExact ? "Corrected angles sum exactly to theoretical sum."
                     : "Adjusted angular sum differs from theoretical sum.",
            sumExact ? "" : "Check angular precision mode or input values."
        });
    } else {
        out.selfChecks.push_back({
            "ang_sum_adj", "5. Adjusted Angular Sum Exactness", CheckStatus::Info,
            "N/A", "N/A", "No angular sum adjustment required.", ""
        });
    }

    // 6. Bearing Calculation: Reference & All-Station Propagation
    out.selfChecks.push_back({
        "brg_prop", "6. Bearing Propagation (All Stations)",
        maxConsistencySec < 1e-3 ? CheckStatus::Pass : CheckStatus::Fail,
        "Ref: " + stnNames[refIdx] + " (" + formatDms(bearings[refIdx], true, false, wholeSec) + "), Fwd/Bwd diff=" + fmtNum(maxConsistencySec, 4) + "\"",
        "Fwd == Bwd (< 0.001\")",
        "Calculated bearings of all " + std::to_string(n) + " lines forward & backward from station " + stnNames[refIdx] + ".",
        maxConsistencySec < 1e-3 ? "" : "Check angular closure and observation direction."
    });

    // 7. Bearing Calculation: Fore vs Back Bearing Check (180 deg)
    out.selfChecks.push_back({
        "brg_fb", "7. Fore vs Back Bearing Check (|FB - BB| = 180°)",
        maxForeBackErrSec < 1e-4 ? CheckStatus::Pass : CheckStatus::Fail,
        "Max err = " + fmtNum(maxForeBackErrSec, 5) + "\"", "0.00000\"",
        "Every line's Back Bearing equals Fore Bearing +/- 180°.", ""
    });

    // 8. Bearing Loop Closure & Multi-Station Bearing Check
    {
        double loopErrSec = std::abs(bearingClosureErr) * 3600.0;
        bool extraOk = (maxExtraKnownBrgDiffSec <= std::max(1.0, angTolSec));
        bool loopOk = (!isClosed || isDirectBearing || loopErrSec < 1e-3);
        CheckStatus bst = (loopOk && extraOk) ? CheckStatus::Pass : CheckStatus::Fail;
        std::string meas = isClosed && !isDirectBearing
            ? ("Loop err = " + fmtNum(loopErrSec, 4) + "\"")
            : "Propagated";
        if (!extraBrgMismatchDesc.empty()) meas += " | " + extraBrgMismatchDesc;
        out.selfChecks.push_back({
            "brg_close", "8. Bearing Closure & Extra Known-Bearing Check", bst,
            meas, "Loop err < 0.001\" & extra bearings match",
            (loopOk && extraOk) ? "Bearing loop closes cleanly and matches any extra entered bearings."
                                : "Bearing closure or extra known station bearing differs from calculated bearing.",
            (loopOk && extraOk) ? "" : "Verify the reference bearing and observed angles."
        });
    }

    // 9. Raw Latitude & Departure Sum Check
    out.selfChecks.push_back({
        "raw_lat_dep", "9. Raw Latitude & Departure Sums", CheckStatus::Info,
        "Sum dN=" + fmtSigned(sumDN, out.decimalPlaces) + " " + unitSym + ", Sum dE=" + fmtSigned(sumDE, out.decimalPlaces) + " " + unitSym,
        "0 before adjustment",
        "Unadjusted departures and latitudes computed from distance and bearing.", ""
    });

    // 10. Linear Misclosure & Relative Precision Ratio
    if (!isOpen) {
        bool precLimitSet = (config.minRelativePrecision > 0.0);
        bool precOk = exactClosure || !precLimitSet || (relPrecDenom >= config.minRelativePrecision);
        bool advWarn = !exactClosure && precOk && relPrecDenom < 5000.0;
        CheckStatus st = !precOk ? CheckStatus::Fail : (advWarn ? CheckStatus::Warning : CheckStatus::Pass);
        std::string orderNote = exactClosure ? "Exact" : (relPrecDenom >= 10000 ? "1st Order" : (relPrecDenom >= 5000 ? "2nd Order" : (relPrecDenom >= 2000 ? "3rd Order" : "Below 1:2000")));
        std::string measStr = exactClosure
            ? ("Exact (0 " + unitSym + ")")
            : ("1 : " + fmtNum(relPrecDenom, 0) + " (" + orderNote + ", e_L=" + fmtNum(linearMisclosure, 4) + " " + unitSym + ")");
        if (!exactClosure && out.roundedRelPrecisionDenom > 0.0 &&
            std::llround(out.roundedRelPrecisionDenom) != std::llround(relPrecDenom)) {
            measStr += " [1:" + fmtNum(out.roundedRelPrecisionDenom, 0) + " at 4-dec e_L]";
        }
        out.selfChecks.push_back({
            "lin_prec", "10. Linear Misclosure & Relative Precision", st,
            measStr,
            precLimitSet ? ("1 : " + fmtNum(config.minRelativePrecision, 0) + " (warn < 1:5000)") : "Warn if worse than 1 : 5000",
            !precOk ? "Relative precision fails configured minimum limit."
                    : (advWarn ? "Precision is worse than 1:5000 surveying warning threshold." : "Linear precision passes quality threshold."),
            (st == CheckStatus::Pass) ? "" : "Check distance measurements and angle/bearing conventions."
        });
    } else {
        out.selfChecks.push_back({
            "lin_prec", "10. Linear Misclosure & Relative Precision", CheckStatus::Info,
            "Open chord = " + fmtNum(out.closingLineDistance, out.decimalPlaces) + " " + unitSym,
            "N/A", "Open traverse does not close.", ""
        });
    }

    // 11. Bowditch / Transit Correction Balance Check
    if (!isOpen) {
        bool corrBalOk = (!transitZeroDenom) &&
            (std::abs(sumCorrE + misclosureE) < 1e-7) &&
            (std::abs(sumCorrN + misclosureN) < 1e-7);
        out.selfChecks.push_back({
            "corr_bal", "11. Linear Correction Balance Check",
            corrBalOk ? CheckStatus::Pass : CheckStatus::Warning,
            "Sum C(dE)=" + fmtSigned(sumCorrE, out.decimalPlaces) + ", Sum C(dN)=" + fmtSigned(sumCorrN, out.decimalPlaces),
            "C_E=-e_E, C_N=-e_N",
            transitZeroDenom ? "Transit denominator was zero; safely fell back to Bowditch weights."
                             : "Linear corrections exactly cancel coordinate misclosure.",
            transitZeroDenom ? "Use Bowditch Rule for this geometry." : ""
        });
    } else {
        out.selfChecks.push_back({
            "corr_bal", "11. Linear Correction Balance Check", CheckStatus::Info,
            "Unadjusted (Open)", "N/A", "No adjustment applied to open traverse.", ""
        });
    }

    // 12. Sum of Adjusted Latitudes & Departures
    if (!isOpen) {
        double expDN = targetEndN - config.initNorthing;
        double expDE = targetEndE - config.initEasting;
        bool ldOk = (std::abs(out.sumDispAdjDeltaN - expDN) <= std::max(1e-7, config.coordClosureTol)) &&
                    (std::abs(out.sumDispAdjDeltaE - expDE) <= std::max(1e-7, config.coordClosureTol));
        out.selfChecks.push_back({
            "adj_lat_dep", "12. Sum of Adjusted Latitudes & Departures",
            ldOk ? CheckStatus::Pass : CheckStatus::Fail,
            "Sum dN=" + fmtNum(out.sumDispAdjDeltaN, out.decimalPlaces) + ", Sum dE=" + fmtNum(out.sumDispAdjDeltaE, out.decimalPlaces),
            "Target dN=" + fmtNum(expDN, out.decimalPlaces) + ", dE=" + fmtNum(expDE, out.decimalPlaces),
            ldOk ? "Displayed adjusted latitudes and departures sum exactly to closure target."
                 : "Adjusted latitude/departure sum differs from target.", ""
        });
    } else {
        out.selfChecks.push_back({
            "adj_lat_dep", "12. Sum of Adjusted Latitudes & Departures", CheckStatus::Info,
            "dN=" + fmtSigned(out.sumDispAdjDeltaN, out.decimalPlaces) + ", dE=" + fmtSigned(out.sumDispAdjDeltaE, out.decimalPlaces),
            "Unadjusted", "Cumulative open traverse deltas.", ""
        });
    }

    // 13. Rounding Consistency Check
    {
        bool closeZero = isOpen || (std::abs(out.coordClosureErrE) < 1e-9 && std::abs(out.coordClosureErrN) < 1e-9);
        bool hasCompDiff = !out.roundingMismatchLines.empty();
        out.roundingNote = "Adjusted values computed from unrounded data; displayed components may not add exactly due to rounding.";
        CheckStatus rStatus = !closeZero ? CheckStatus::Fail : (hasCompDiff ? CheckStatus::Warning : CheckStatus::Pass);
        std::string rExpl = closeZero
            ? (hasCompDiff
                ? (out.roundingNote + " Differing by 1 unit of last decimal on: " + [&]() {
                      std::string s;
                      for (size_t k = 0; k < out.roundingMismatchLines.size(); ++k) {
                          if (k > 0) s += ", ";
                          s += out.roundingMismatchLines[k];
                      }
                      return s;
                  }() + ".")
                : "Controlled rounding preserved exact closure at display precision.")
            : "Displayed rounding left non-zero coordinate closure residual.";
        out.selfChecks.push_back({
            "round_cons", "13. Controlled Rounding & Component Consistency",
            rStatus,
            "dE bal=" + fmtSigned(out.totalRoundingAdjE, out.decimalPlaces) + ", dN bal=" + fmtSigned(out.totalRoundingAdjN, out.decimalPlaces),
            "Zero closure drift (unrounded base)",
            rExpl,
            hasCompDiff ? "This is expected when adjusting unrounded values; no manual change needed." : ""
        });
    }

    // 14. Coordinate Closure Check (<= 0.001 m default)
    if (!isOpen) {
        double cTolM = (config.coordClosureTol > 0.0) ? config.coordClosureTol : 0.001;
        double cTolUnits = UnitConverter::convertDistance(cTolM, DistanceUnit::Meters, config.distanceUnit);
        double rawErrE = eRaw[n] - targetEndE;
        double rawErrN = nRaw[n] - targetEndN;
        bool cOk = (std::abs(out.coordClosureErrE) <= cTolUnits + 1e-9) &&
                   (std::abs(out.coordClosureErrN) <= cTolUnits + 1e-9) &&
                   (std::abs(rawErrE) <= cTolUnits + 1e-9) &&
                   (std::abs(rawErrN) <= cTolUnits + 1e-9);
        out.selfChecks.push_back({
            "coord_close", "14. Coordinate Closure Verification",
            cOk ? CheckStatus::Pass : CheckStatus::Fail,
            "Residual dE=" + fmtSigned(out.coordClosureErrE, out.decimalPlaces) + ", dN=" + fmtSigned(out.coordClosureErrN, out.decimalPlaces),
            "<= +/- " + fmtNum(cTolUnits, 3) + " " + unitSym,
            cOk ? "Closing coordinates match target control coordinates within " + fmtNum(cTolUnits, 3) + " " + unitSym + "."
                : "Closing coordinates exceed closure tolerance.",
            cOk ? "" : "Recompute from unrounded values and verify control coordinates."
        });
    } else {
        out.selfChecks.push_back({
            "coord_close", "14. Coordinate Closure Verification", CheckStatus::Info,
            "End (" + fmtNum(out.dispClosingEasting, out.decimalPlaces) + ", " + fmtNum(out.dispClosingNorthing, out.decimalPlaces) + ")",
            "Open endpoint", "Open traverse terminates at computed endpoint.", ""
        });
    }

    // 15. Area Cross-Check (Shoelace vs DMD) & Self-Intersection Check
    if (isClosed) {
        double areaDiff = std::abs(areaSqUnits - dmdAreaSqUnits);
        bool areaOk = (areaSqUnits > 1e-6) && (areaDiff < 1e-4) && (!out.hasSelfIntersection);
        CheckStatus ast = out.hasSelfIntersection ? CheckStatus::Fail
                         : (areaOk ? CheckStatus::Pass : CheckStatus::Warning);
        std::string meas = "Shoelace=" + fmtNum(areaSqUnits, 3) + " | DMD=" + fmtNum(dmdAreaSqUnits, 3) + " " + areaSym;
        if (out.hasSelfIntersection) meas += " (CROSSING LINES!)";
        out.selfChecks.push_back({
            "area_dmd_geom", "15. Area Cross-Check (Shoelace vs DMD) & Self-Intersection", ast,
            meas, "Shoelace == DMD & no crossing legs",
            out.hasSelfIntersection
                ? ("Polygon edges cross over each other: " + out.selfIntersectionInfo)
                : ("Shoelace and DMD area methods agree (diff=" + fmtNum(areaDiff, 6) + " " + areaSym + ")."),
            out.hasSelfIntersection ? "Check station sequence order or verify angles/bearings for a swapped station." : ""
        });
    } else {
        out.selfChecks.push_back({
            "area_dmd_geom", "15. Area Cross-Check (Shoelace vs DMD) & Self-Intersection",
            out.hasSelfIntersection ? CheckStatus::Warning : CheckStatus::Info,
            out.hasSelfIntersection ? "Crossing legs detected" : "N/A (Closed-Loop only)",
            "Closed-Loop polygon",
            out.hasSelfIntersection ? out.selfIntersectionInfo : "Area cross-check applies to closed-loop polygons.",
            out.hasSelfIntersection ? "Verify station sequence and bearings." : ""
        });
    }

    // 16. Level Closure Verification (<= 0.005 * sqrt(km) m; never invent missing elevations)
    {
        std::vector<std::string> missingElev;
        for (int i = 0; i < n; ++i) {
            if (!stations[i].hasElevation) missingElev.push_back(stnNames[i]);
        }
        double totalKm = std::max(1e-9, UnitConverter::convertDistance(totalDist, config.distanceUnit, DistanceUnit::Meters) / 1000.0);
        double lvlConstM = config.levelClosureConstM;
        double lvlTolM = lvlConstM * std::sqrt(totalKm);
        double lvlTolUnits = UnitConverter::convertDistance(lvlTolM, DistanceUnit::Meters, config.distanceUnit);
        out.levelTolerance = lvlTolUnits;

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
                "level_closure", "16. Level Closure Verification (" + fmtNum(lvlConstM, 3) + "*sqrt(km))", CheckStatus::Warning,
                "NOT CHECKED (missing: " + missStr + ")",
                "<= +/- " + fmtNum(lvlTolUnits, 4) + " " + unitSym,
                "No level observation at " + missStr + "; level closure not checked. Missing cells marked N/A.",
                "Record field level observation at station " + missStr + " if vertical closure check is required."
            });
        } else if (isOpen || (isClosed && !config.hasInitElevation) || (isLink && !config.hasClosingElevation)) {
            out.levelClosureChecked = false;
            out.levelClosurePass = false;
            out.levelClosureStatus = isOpen
                ? "Level closure: NOT CHECKED (Open traverse)"
                : "Level closure: NOT CHECKED — missing benchmark/closing elevation";
            out.selfChecks.push_back({
                "level_closure", "16. Level Closure Verification (" + fmtNum(lvlConstM, 3) + "*sqrt(km))", CheckStatus::Warning,
                "NOT CHECKED (no benchmark elevation)",
                "<= +/- " + fmtNum(lvlTolUnits, 4) + " " + unitSym,
                "All stations have elevations, but no starting/closing benchmark elevation was supplied for closure comparison.",
                isOpen ? "" : "Enter Initial Elevation (Closed-Loop) or Closing Elevation (Link) to check level closure."
            });
        } else {
            double lvlErr = isClosed
                ? (out.stations[0].elevation - config.initElevation)
                : (out.stations.back().elevation - config.endElevation);
            out.levelClosureChecked = true;
            out.levelMisclosure = lvlErr;
            out.levelClosurePass = (std::abs(lvlErr) <= lvlTolUnits + 1e-9);
            out.levelClosureStatus = std::string("Level closure: ") + (out.levelClosurePass ? "PASS" : "FAIL") +
                " (" + fmtSigned(lvlErr, out.decimalPlaces) + " " + unitSym + " vs +/- " + fmtNum(lvlTolUnits, 4) + " " + unitSym + ")";
            out.selfChecks.push_back({
                "level_closure", "16. Level Closure Verification (" + fmtNum(lvlConstM, 3) + "*sqrt(km))",
                out.levelClosurePass ? CheckStatus::Pass : CheckStatus::Fail,
                fmtSigned(lvlErr, out.decimalPlaces) + " " + unitSym,
                "<= +/- " + fmtNum(lvlTolUnits, 4) + " " + unitSym,
                out.levelClosurePass ? "All station elevations are present and level closure is within allowable limit."
                                     : "Level loop closure exceeds allowable " + fmtNum(lvlConstM, 3) + "*sqrt(km) tolerance.",
                out.levelClosurePass ? "" : "Verify benchmark and leveling foresight/backsight bookings."
            });
        }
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
        out.warningMessage = out.hardErrors.front();
        if (out.hardErrors.size() > 1) {
            out.warningMessage += " (+" + std::to_string(out.hardErrors.size() - 1) + " more failures)";
        }
    } else if (!out.warnings.empty()) {
        out.validationStatus = "PASS WITH WARNINGS";
        out.validationPassed = true;
        out.warningMessage = out.warnings.front();
        if (out.warnings.size() > 1) {
            out.warningMessage += " (+" + std::to_string(out.warnings.size() - 1) + " more warnings)";
        }
    } else {
        out.validationStatus = "PASS";
        out.validationPassed = true;
    }

    out.isValid = true;
    out.errorCode = 0;
    return out;
}

} // namespace traverse
