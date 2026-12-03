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

    // Whole-second deterministic remainder distribution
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

    // DMS mode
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

double resolveConfigBearing(int deg, int min, double sec, double decDeg,
                            AngleInputMode mode, bool& ok, std::string& err) {
    ok = false;
    if (mode == AngleInputMode::DecimalDegrees) {
        if (!std::isfinite(decDeg)) {
            err = "Invalid decimal bearing/azimuth.";
            return 0.0;
        }
        ok = true;
        return normalizeBearing(decDeg);
    }
    if (deg < 0 || deg >= 360 || min < 0 || min >= 60 ||
        !std::isfinite(sec) || sec < 0.0 || sec >= 60.0) {
        err = "Bearing DMS out of range (Deg 0-359, Min 0-59, Sec 0-<60).";
        return 0.0;
    }
    ok = true;
    return normalizeBearing(dmsToDecimal(deg, min, sec, 1));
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

    const int n = static_cast<int>(stations.size());
    const int minStations = isClosed ? 3 : (isLink ? 2 : 1);
    if (n < minStations) {
        out.isValid = false;
        out.errorCode = 2;
        out.errorMessage = isClosed
            ? "A closed-loop traverse requires at least 3 stations."
            : (isLink ? "A link traverse requires at least 2 legs/stations."
                      : "An open traverse requires at least 1 leg/station.");
        out.selfChecks.push_back({
            "input_valid", "Invalid Input Detection", CheckStatus::Fail,
            std::to_string(n) + " stations", ">= " + std::to_string(minStations) + " stations",
            out.errorMessage, "Add more stations to complete the traverse."
        });
        return out;
    }

    if (!std::isfinite(config.initEasting) || !std::isfinite(config.initNorthing)) {
        out.isValid = false;
        out.errorCode = 3;
        out.errorMessage = "Initial Easting and Northing must be valid numbers.";
        out.selfChecks.push_back({
            "input_valid", "Invalid Input Detection", CheckStatus::Fail,
            "Invalid starting coordinates", "Finite Easting & Northing",
            out.errorMessage, "Enter valid numeric starting Easting and Northing."
        });
        return out;
    }

    if (isLink && (!std::isfinite(config.endEasting) || !std::isfinite(config.endNorthing))) {
        out.isValid = false;
        out.errorCode = 3;
        out.errorMessage = "Link traverse requires valid known Closing Easting and Closing Northing.";
        out.selfChecks.push_back({
            "input_valid", "Invalid Input Detection", CheckStatus::Fail,
            "Invalid closing coordinates", "Finite Closing Easting & Northing",
            out.errorMessage, "Enter the known control coordinates for the end station."
        });
        return out;
    }

    double initBearing = 0.0;
    if (!isDirectBearing) {
        if (!config.hasInitBearing) {
            out.isValid = false;
            out.errorCode = 3;
            out.errorMessage = "Missing initial bearing/azimuth for the first line.";
            return out;
        }
        bool bOk = false;
        std::string bErr;
        initBearing = resolveConfigBearing(
            config.initBearingDeg, config.initBearingMin, config.initBearingSec,
            config.initBearingDecimalDeg, config.angleInputMode, bOk, bErr
        );
        if (!bOk) {
            out.isValid = false;
            out.errorCode = 4;
            out.errorMessage = "Initial bearing error: " + bErr;
            out.selfChecks.push_back({
                "input_valid", "Invalid Input Detection", CheckStatus::Fail,
                "Invalid initial bearing", "0-359° 0-59' 0-<60\"",
                out.errorMessage, "Correct the initial bearing degrees, minutes, or seconds."
            });
            return out;
        }
    }

    double endBearing = 0.0;
    if (isLink && !isDirectBearing && config.hasClosingBearing) {
        bool ebOk = false;
        std::string ebErr;
        endBearing = resolveConfigBearing(
            config.endBearingDeg, config.endBearingMin, config.endBearingSec,
            config.endBearingDecimalDeg, config.angleInputMode, ebOk, ebErr
        );
        if (!ebOk) {
            out.isValid = false;
            out.errorCode = 4;
            out.errorMessage = "Closing bearing error: " + ebErr;
            return out;
        }
    }

    // Validate all stations
    std::vector<std::string> stnNames(n);
    std::set<std::string> seenNames;
    std::vector<double> obsAngles(n, 0.0);
    std::vector<double> distances(n, 0.0);
    std::vector<std::string> inputIssues;

    for (int i = 0; i < n; ++i) {
        const auto& st = stations[i];
        std::string name = trimStr(st.stationName);
        if (name.empty()) {
            out.isValid = false;
            out.errorCode = 3;
            out.errorMessage = "Missing station name at row " + std::to_string(i + 1) + ".";
            out.selfChecks.push_back({
                "input_valid", "Invalid Input Detection", CheckStatus::Fail,
                "Blank station at row " + std::to_string(i + 1), "Unique non-empty station names",
                out.errorMessage, "Enter a station name (e.g., A, B, STN-1) for every row."
            });
            return out;
        }
        std::string key = toLowerStr(name);
        if (!seenNames.insert(key).second) {
            out.isValid = false;
            out.errorCode = 6;
            out.errorMessage = "Duplicate station name detected: '" + name + "'.";
            out.selfChecks.push_back({
                "input_valid", "Invalid Input Detection", CheckStatus::Fail,
                "Duplicate '" + name + "'", "Unique station names",
                out.errorMessage, "Rename the duplicate station so each station is uniquely identified."
            });
            return out;
        }
        stnNames[i] = name;

        if (!st.hasDistance || !std::isfinite(st.distance) || st.distance <= 0.0) {
            out.isValid = false;
            out.errorCode = 5;
            out.errorMessage = "Invalid distance at station '" + name + "': must be > 0 " + unitSym + ".";
            out.selfChecks.push_back({
                "input_valid", "Invalid Input Detection", CheckStatus::Fail,
                "Invalid distance at " + name, "> 0 " + unitSym,
                out.errorMessage, "Enter a strictly positive horizontal distance."
            });
            return out;
        }
        distances[i] = st.distance;

        // In Link / Open traverse with Interior/Exterior/Deflection, row 0 uses initBearing so angle at row 0 is optional
        bool needAngle = isClosed || isDirectBearing || (i > 0);
        if (needAngle) {
            bool aOk = false;
            std::string aErr;
            obsAngles[i] = resolveInputAngle(st, config, aOk, aErr);
            if (!aOk) {
                out.isValid = false;
                out.errorCode = 4;
                out.errorMessage = "Station '" + name + "': " + aErr;
                out.selfChecks.push_back({
                    "input_valid", "Invalid Input Detection", CheckStatus::Fail,
                    "Invalid angle at " + name, "Valid angle",
                    out.errorMessage, "Check Degrees (0-359), Minutes (0-59), Seconds (0-<60)."
                });
                return out;
            }
        } else if (st.hasAngle) {
            bool aOk = false;
            std::string aErr;
            double v = resolveInputAngle(st, config, aOk, aErr);
            if (aOk) obsAngles[i] = v;
        }
    }

    if (isDirectBearing) {
        initBearing = obsAngles[0];
    }

    // Convention sanity check (advisory / self-check)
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
        const double aConst = (config.angularConstantA > 0.0) ? config.angularConstantA : 60.0;
        angTolSec = aConst * std::sqrt(static_cast<double>(n));
        angPass = (std::abs(angMisclosureSec) <= angTolSec + 1e-9);

        std::vector<size_t> active(n);
        std::iota(active.begin(), active.end(), 0);
        distributeAngleCorrections(-angMisclosureDeg, active, config.angularPrecisionMode,
                                   angleCorrDeg, angleCorrSec, angleCorrText);
        for (int i = 0; i < n; ++i) {
            corrAngles[i] = obsAngles[i] + angleCorrDeg[i];
        }
    } else if (isLink && !isDirectBearing && config.hasClosingBearing && n >= 2) {
        angCheckApplicable = true;
        // Compute unadjusted bearings through legs 1..n-1
        double b = initBearing;
        for (int i = 1; i < n; ++i) {
            b = nextBearingFromAngle(b, obsAngles[i], config.angleType, config.obsDirection);
        }
        angMisclosureDeg = shortestAngularDiff(b, endBearing);
        angMisclosureSec = angMisclosureDeg * 3600.0;
        totalCorrSec = -angMisclosureSec;
        const double aConst = (config.angularConstantA > 0.0) ? config.angularConstantA : 60.0;
        angTolSec = aConst * std::sqrt(static_cast<double>(n - 1));
        angPass = (std::abs(angMisclosureSec) <= angTolSec + 1e-9);

        // Adjust angles 1..n-1; note sign depends on obsDirection
        double totalAngleDelta = -angMisclosureDeg;
        if (config.angleType != AngleType::Deflection && config.obsDirection == ObsDirection::Anticlockwise) {
            totalAngleDelta = -totalAngleDelta;
        }
        std::vector<size_t> active;
        for (int i = 1; i < n; ++i) active.push_back(static_cast<size_t>(i));
        distributeAngleCorrections(totalAngleDelta, active, config.angularPrecisionMode,
                                   angleCorrDeg, angleCorrSec, angleCorrText);
        for (int i = 1; i < n; ++i) {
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

    // Bearings computation
    std::vector<double> bearings(n, 0.0);
    if (isDirectBearing) {
        for (int i = 0; i < n; ++i) {
            bearings[i] = normalizeBearing(corrAngles[i]);
        }
    } else {
        bearings[0] = initBearing;
        for (int i = 1; i < n; ++i) {
            bearings[i] = nextBearingFromAngle(bearings[i - 1], corrAngles[i],
                                                 config.angleType, config.obsDirection);
        }
    }

    double closingBearingCheck = initBearing;
    double bearingClosureErr = 0.0;
    if (isClosed && !isDirectBearing) {
        closingBearingCheck = nextBearingFromAngle(bearings[n - 1], corrAngles[0],
                                                   config.angleType, config.obsDirection);
        bearingClosureErr = shortestAngularDiff(closingBearingCheck, initBearing);
    } else if (isLink && !isDirectBearing && config.hasClosingBearing) {
        closingBearingCheck = bearings[n - 1];
        bearingClosureErr = shortestAngularDiff(closingBearingCheck, endBearing);
    } else {
        closingBearingCheck = bearings[n - 1];
    }

    out.initBearingDeg = initBearing;
    out.initBearingDms = formatDms(initBearing, true, false, wholeSec);
    out.closingBearingCheckDeg = closingBearingCheck;
    out.closingBearingDms = formatDms(closingBearingCheck, true, false, wholeSec);
    out.bearingClosureErrDeg = bearingClosureErr;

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

    // Linear misclosure against target coordinates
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

    // Adjustment (Bowditch or Transit) for ClosedLoop and Link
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
                // Fallback safely to Bowditch weights while flagging the issue in SelfCheck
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

    // Shoelace area (for Closed-loop)
    double sumEN = 0.0, sumNE = 0.0;
    std::vector<double> termEN(n, 0.0), termNE(n, 0.0);
    if (isClosed) {
        for (int i = 0; i < n; ++i) {
            int next = (i + 1) % n;
            termEN[i] = eRaw[i] * nRaw[next];
            termNE[i] = nRaw[i] * eRaw[next];
            sumEN += termEN[i];
            sumNE += termNE[i];
        }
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
    out.detectedClockwise = detectedCW;

    bool polyOrientMismatch = false;
    if (isClosed && areaSqUnits > 1e-6 && !isDirectBearing) {
        bool expectedCW = (config.traverseDirection == TraverseDirection::Clockwise);
        if (detectedCW != expectedCW) {
            polyOrientMismatch = true;
        }
    }

    // Populate station results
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
        sr.obsAngleDms = (isDirectBearing)
            ? formatDms(obsAngles[i], true, false, wholeSec)
            : formatDms(obsAngles[i], false, isDefl, wholeSec);
        sr.angleCorrectionDeg = angleCorrDeg[i];
        sr.angleCorrectionSec = angleCorrSec[i];
        sr.angleCorrectionText = angleCorrText[i];
        sr.corrAngleDeg = corrAngles[i];
        sr.corrAngleDms = isDirectBearing
            ? formatDms(corrAngles[i], true, false, wholeSec)
            : formatDms(corrAngles[i], false, isDefl, wholeSec);

        sr.bearingDeg = bearings[i];
        sr.bearingDms = formatDms(bearings[i], true, false, wholeSec);
        sr.quadrantBearing = formatQuadrantBearing(bearings[i], wholeSec);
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
        sr.remarks = trimStr(stations[i].remarks);
    }

    // Populate Global Self-Check Panel (all 9 required checks!)
    // 1. Angular misclosure vs tolerance
    if (angCheckApplicable) {
        std::string expl = angPass
            ? "Observed angular misclosure is within allowable limit a*sqrt(n)."
            : "Observed angular misclosure exceeds allowable limit a*sqrt(n).";
        std::string sugg = angPass ? "" :
            "Re-check entered angle DMS values, verify whether angles are Interior vs Exterior, or inspect field book readings.";
        if (isClosed && config.angleType == AngleType::Interior &&
            std::abs(sumObs - static_cast<double>(n + 2) * 180.0) < 5.0) {
            sugg = "Observed sum is close to (n+2)*180° — check if your angles are actually Exterior angles!";
        } else if (isClosed && config.angleType == AngleType::Exterior &&
                   std::abs(sumObs - static_cast<double>(n - 2) * 180.0) < 5.0) {
            sugg = "Observed sum is close to (n-2)*180° — check if your angles are actually Interior angles!";
        }
        out.selfChecks.push_back({
            "ang_tol", "1. Angular Misclosure vs Tolerance",
            angPass ? CheckStatus::Pass : CheckStatus::Fail,
            fmtSigned(angMisclosureSec, 2) + "\" (corr " + fmtSigned(totalCorrSec, 2) + "\")",
            "+/- " + fmtNum(angTolSec, 2) + "\" (a=" + fmtNum(config.angularConstantA, 1) + "\")",
            expl, sugg
        });
    } else {
        out.selfChecks.push_back({
            "ang_tol", "1. Angular Misclosure vs Tolerance", CheckStatus::Info,
            "N/A", "N/A",
            isOpen ? "Open traverse has no angular closure condition."
                   : (isDirectBearing ? "Direct bearings/azimuths used; no horizontal angle closure."
                                      : "Link traverse has no closing bearing specified."),
            ""
        });
    }

    // 2. Exact adjusted angular sum
    if (angCheckApplicable) {
        double sumErrDeg = std::abs(sumCorrAngles - theoreticalSum);
        bool sumExact = (sumErrDeg < 1e-8);
        out.selfChecks.push_back({
            "ang_sum", "2. Exact Adjusted Angular Sum",
            sumExact ? CheckStatus::Pass : CheckStatus::Fail,
            out.sumCorrAnglesDms, out.theoreticalAngleSumDms,
            sumExact ? "Adjusted angles sum exactly to theoretical sum."
                     : "Adjusted angular sum differs from theoretical sum.",
            sumExact ? "" : "Check angular precision mode or input values."
        });
    } else {
        out.selfChecks.push_back({
            "ang_sum", "2. Exact Adjusted Angular Sum", CheckStatus::Info,
            "N/A", "N/A", "No angular sum adjustment required for this traverse mode.", ""
        });
    }

    // 3. Linear misclosure & precision ratio
    if (!isOpen) {
        bool precLimitSet = (config.minRelativePrecision > 0.0);
        bool precOk = exactClosure || !precLimitSet || (relPrecDenom >= config.minRelativePrecision);
        bool advWarn = !exactClosure && precOk && relPrecDenom < 2000.0;
        CheckStatus st = !precOk ? CheckStatus::Fail : (advWarn ? CheckStatus::Warning : CheckStatus::Pass);
        std::string meas = exactClosure
            ? ("Exact (0 " + unitSym + ")")
            : ("1 : " + fmtNum(relPrecDenom, 0) + " (e_L = " + fmtNum(linearMisclosure, 4) + " " + unitSym + ")");
        std::string lim = precLimitSet
            ? ("1 : " + fmtNum(config.minRelativePrecision, 0))
            : "1 : 2000 advisory";
        std::string expl = !precOk
            ? "Linear precision ratio is below the configured minimum limit."
            : (advWarn ? "Precision passes configured limit but is below 1:2000 tertiary surveying standard."
                       : "Linear misclosure and relative precision pass quality threshold.");
        std::string sugg = (st == CheckStatus::Pass) ? ""
            : "Verify measured distances, check for gross angle/bearing errors, or verify Clockwise vs Anticlockwise convention.";
        out.selfChecks.push_back({
            "lin_prec", "3. Linear Misclosure & Precision Ratio", st, meas, lim, expl, sugg
        });
    } else {
        out.selfChecks.push_back({
            "lin_prec", "3. Linear Misclosure & Precision Ratio", CheckStatus::Info,
            "Open (chord " + fmtNum(out.closingLineDistance, out.decimalPlaces) + " " + unitSym + ")",
            "N/A", "Open traverse does not close onto a target coordinate.", ""
        });
    }

    // 4. Sum of adjusted latitudes
    if (!isOpen) {
        double expectedDN = targetEndN - config.initNorthing;
        double errDN = std::abs(out.sumDispAdjDeltaN - expectedDN);
        bool dnOk = errDN <= std::max(1e-7, config.coordClosureTol);
        out.selfChecks.push_back({
            "sum_dn", "4. Sum of Adjusted Latitudes (\xCE\xA3\xCE\x94N)",
            dnOk ? CheckStatus::Pass : CheckStatus::Fail,
            fmtNum(out.sumDispAdjDeltaN, out.decimalPlaces) + " " + unitSym,
            fmtNum(expectedDN, out.decimalPlaces) + " " + unitSym,
            dnOk ? "Displayed adjusted latitudes sum exactly to expected Northing closure."
                 : "Residual latitude discrepancy detected.",
            dnOk ? "" : "Verify target coordinates and precision settings."
        });
    } else {
        out.selfChecks.push_back({
            "sum_dn", "4. Sum of Adjusted Latitudes (\xCE\xA3\xCE\x94N)", CheckStatus::Info,
            fmtSigned(out.sumDispAdjDeltaN, out.decimalPlaces) + " " + unitSym,
            "Unadjusted", "Open traverse reports cumulative unadjusted latitude.", ""
        });
    }

    // 5. Sum of adjusted departures
    if (!isOpen) {
        double expectedDE = targetEndE - config.initEasting;
        double errDE = std::abs(out.sumDispAdjDeltaE - expectedDE);
        bool deOk = errDE <= std::max(1e-7, config.coordClosureTol);
        out.selfChecks.push_back({
            "sum_de", "5. Sum of Adjusted Departures (\xCE\xA3\xCE\x94" "E)",
            deOk ? CheckStatus::Pass : CheckStatus::Fail,
            fmtNum(out.sumDispAdjDeltaE, out.decimalPlaces) + " " + unitSym,
            fmtNum(expectedDE, out.decimalPlaces) + " " + unitSym,
            deOk ? "Displayed adjusted departures sum exactly to expected Easting closure."
                 : "Residual departure discrepancy detected.",
            deOk ? "" : "Verify target coordinates and precision settings."
        });
    } else {
        out.selfChecks.push_back({
            "sum_de", "5. Sum of Adjusted Departures (\xCE\xA3\xCE\x94" "E)", CheckStatus::Info,
            fmtSigned(out.sumDispAdjDeltaE, out.decimalPlaces) + " " + unitSym,
            "Unadjusted", "Open traverse reports cumulative unadjusted departure.", ""
        });
    }

    // 6. Coordinate closure
    if (!isOpen) {
        double errE = std::abs(out.coordClosureErrE);
        double errN = std::abs(out.coordClosureErrN);
        bool cOk = (errE <= std::max(1e-7, config.coordClosureTol) &&
                    errN <= std::max(1e-7, config.coordClosureTol));
        out.selfChecks.push_back({
            "coord_close", "6. Coordinate Closure",
            cOk ? CheckStatus::Pass : CheckStatus::Fail,
            "dE=" + fmtSigned(out.coordClosureErrE, out.decimalPlaces) + ", dN=" + fmtSigned(out.coordClosureErrN, out.decimalPlaces),
            "0.000, 0.000",
            cOk ? "Computed closing coordinates match target control coordinates."
                : "Closing coordinates differ from target coordinates.",
            cOk ? "" : "Inspect adjustment weights and closing coordinate targets."
        });
    } else {
        out.selfChecks.push_back({
            "coord_close", "6. Coordinate Closure", CheckStatus::Info,
            "End (" + fmtNum(out.dispClosingEasting, out.decimalPlaces) + ", " + fmtNum(out.dispClosingNorthing, out.decimalPlaces) + ")",
            "Open endpoint", "Open traverse terminates at computed endpoint without forced closure.", ""
        });
    }

    // 7. Area calculation
    if (isClosed) {
        CheckStatus aSt = (areaSqUnits <= 1e-6) ? CheckStatus::Warning
                         : (polyOrientMismatch ? CheckStatus::Warning : CheckStatus::Pass);
        std::string aExpl = (areaSqUnits <= 1e-6)
            ? "Computed area is near zero (degenerate or collinear traverse)."
            : (polyOrientMismatch
                ? "Area computed, but polygon orientation (" + std::string(detectedCW ? "Clockwise" : "Anticlockwise") +
                  ") differs from selected Traverse Direction."
                : "Shoelace polygon area computed cleanly (" + std::string(detectedCW ? "Clockwise" : "Anticlockwise") + ").");
        std::string aSugg = polyOrientMismatch
            ? "Check Traverse Direction (Clockwise vs Anticlockwise) or Observation Direction (Left vs Right)."
            : "";
        out.selfChecks.push_back({
            "area_calc", "7. Area Calculation (Shoelace)", aSt,
            fmtNum(areaSqUnits, 3) + " " + areaSym + " (" + fmtNum(areaHa, 5) + " ha)",
            "> 0 " + areaSym, aExpl, aSugg
        });
    } else {
        out.selfChecks.push_back({
            "area_calc", "7. Area Calculation (Shoelace)", CheckStatus::Info,
            "N/A", "Closed-Loop only", "Area calculation applies only to closed-loop polygons.", ""
        });
    }

    // 8. Invalid input / convention detection
    {
        CheckStatus inSt = (conventionMismatch || transitZeroDenom) ? CheckStatus::Warning : CheckStatus::Pass;
        std::string inMeas = transitZeroDenom ? "Transit denom = 0" : (conventionMismatch ? "Convention mismatch" : "All inputs valid");
        std::string inExpl = transitZeroDenom
            ? "Sum of |delta E| or |delta N| was zero so Transit Rule could not divide; fell back to Bowditch weights."
            : (conventionMismatch ? conventionNote : "All station names, angles, bearings, and distances are valid.");
        std::string inSugg = transitZeroDenom ? "Select Bowditch (Compass) Rule."
            : (conventionMismatch ? "Swap Observation Direction or Traverse Direction to match field procedure." : "");
        out.selfChecks.push_back({
            "input_valid", "8. Invalid Input & Convention Check", inSt,
            inMeas, "Valid inputs & consistent conventions", inExpl, inSugg
        });
    }

    // 9. Rounding consistency
    {
        bool rOk = isOpen || (std::abs(out.coordClosureErrE) < 1e-9 && std::abs(out.coordClosureErrN) < 1e-9);
        out.selfChecks.push_back({
            "round_cons", "9. Rounding Consistency",
            rOk ? CheckStatus::Pass : CheckStatus::Warning,
            "dE bal=" + fmtSigned(out.totalRoundingAdjE, out.decimalPlaces) + ", dN bal=" + fmtSigned(out.totalRoundingAdjN, out.decimalPlaces),
            "Exact displayed closure",
            isOpen ? "Display values rounded cleanly from full-precision internal values."
                   : "Controlled rounding balanced displayed coordinates without altering raw precision.",
            ""
        });
    }

    // Aggregate warning banner
    std::vector<std::string> warns;
    for (const auto& c : out.selfChecks) {
        if (c.status == CheckStatus::Fail || c.status == CheckStatus::Warning) {
            warns.push_back(c.title + ": " + c.explanation);
        }
    }
    if (!warns.empty()) {
        out.warningMessage = warns.front();
        if (warns.size() > 1) {
            out.warningMessage += " (+" + std::to_string(warns.size() - 1) + " more in Self-Check Panel)";
        }
    }

    out.isValid = true;
    out.errorCode = 0;
    return out;
}

} // namespace traverse
