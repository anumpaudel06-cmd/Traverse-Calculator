#include "TraverseEngine.h"
#include "LegacyAdapter.h"
#include "AdvancedEngine.h"

namespace traverse {

TraverseResult TraverseEngine::compute(
    const TraverseProjectConfig& config,
    const std::vector<StationInput>& stations
) {
    if (config.engineVersion == EngineVersion::Legacy) {
        return LegacyAdapter::compute(config, stations);
    }
    return AdvancedEngine::compute(config, stations);
}

TraverseProjectConfig TraverseEngine::createSampleProject() {
    TraverseProjectConfig cfg;
    cfg.id = "sample-traverse";
    cfg.projectName = "Campus Closed Traverse (Sample)";
    cfg.location = "Bharatpur";
    cfg.instrument = "Total Station";
    cfg.surveyor = "";
    cfg.computedBy = "";
    cfg.checkedBy = "";
    cfg.computationDate = "";
    cfg.engineVersion = EngineVersion::Advanced;
    cfg.traverseType = TraverseType::ClosedLoop;
    cfg.angleType = AngleType::Interior;
    cfg.angleInputMode = AngleInputMode::DMS;
    cfg.angularPrecisionMode = AngularPrecisionMode::DecimalSeconds;
    cfg.obsDirection = ObsDirection::Clockwise;
    cfg.traverseDirection = TraverseDirection::Anticlockwise;
    cfg.adjustmentMethod = AdjustmentMethod::Bowditch;
    cfg.distanceUnit = DistanceUnit::Meters;
    cfg.decimalPlaces = 3;
    cfg.hasInitBearing = true;
    cfg.initBearingDeg = 72;
    cfg.initBearingMin = 15;
    cfg.initBearingSec = 20.0;
    cfg.initBearingDecimalDeg = 72.0 + 15.0 / 60.0 + 20.0 / 3600.0;
    cfg.initEasting = 1000.0;
    cfg.initNorthing = 1000.0;
    cfg.hasInitElevation = true;
    cfg.initElevation = 256.450;
    cfg.maxAngularMisclosureSec = 300.0;
    cfg.angularConstantA = 15.0;
    cfg.minRelativePrecision = 0.0;
    cfg.coordClosureTol = 0.001;
    cfg.levelClosureConstM = 0.005;
    return cfg;
}

std::vector<StationInput> TraverseEngine::createSampleStations() {
    auto mk = [](const char* pid, const char* name, int d, int m, double s,
                 double dist, bool hasZ, double z, const char* rem,
                 bool hasB = false, int bd = 0, int bm = 0, double bs = 0.0) {
        StationInput st;
        st.pointId = pid;
        st.stationName = name;
        st.hasAngle = true;
        st.angleDeg = d;
        st.angleMin = m;
        st.angleSec = s;
        st.angleDecimalDeg = d + m / 60.0 + s / 3600.0;
        st.hasBearing = hasB;
        st.bearingDeg = bd;
        st.bearingMin = bm;
        st.bearingSec = bs;
        st.bearingDecimalDeg = hasB ? (bd + bm / 60.0 + bs / 3600.0) : 0.0;
        st.rawBearingText = hasB ? (std::to_string(bd) + "° " + std::to_string(bm) + "' " + std::to_string(static_cast<int>(bs)) + "\"") : "";
        st.hasDistance = true;
        st.distance = dist;
        st.hasElevation = hasZ;
        st.elevation = z;
        st.remarks = rem;
        return st;
    };
    return {
        mk("P1", "A", 108, 24, 15.0, 120.000, true, 256.450, "BM-1", true, 72, 15, 20.0),
        mk("P2", "B", 104, 18, 35.0, 100.000, true, 257.120, ""),
        mk("P3", "C", 112, 42, 10.0, 115.000, false, 0.0, "No level obs"),
        mk("P4", "D", 106, 51, 25.0, 107.730, true, 255.890, ""),
        mk("P5", "E", 107, 43, 50.0, 108.165, true, 256.100, "")
    };
}

TraverseProjectConfig TraverseEngine::createMandatoryTestProject(std::vector<StationInput>& outStations) {
    TraverseProjectConfig cfg;
    cfg.id = "mandatory-test";
    cfg.projectName = "Mandatory 5-Station Angular Test";
    cfg.engineVersion = EngineVersion::Advanced;
    cfg.traverseType = TraverseType::ClosedLoop;
    cfg.angleType = AngleType::Interior;
    cfg.angleInputMode = AngleInputMode::DMS;
    cfg.angularPrecisionMode = AngularPrecisionMode::WholeSeconds;
    cfg.obsDirection = ObsDirection::Clockwise;
    cfg.traverseDirection = TraverseDirection::Anticlockwise;
    cfg.adjustmentMethod = AdjustmentMethod::Bowditch;
    cfg.distanceUnit = DistanceUnit::Meters;
    cfg.decimalPlaces = 3;
    cfg.hasInitBearing = true;
    cfg.initBearingDeg = 45;
    cfg.initBearingMin = 0;
    cfg.initBearingSec = 0.0;
    cfg.initBearingDecimalDeg = 45.0;
    cfg.initEasting = 1000.0;
    cfg.initNorthing = 1000.0;
    cfg.angularConstantA = 60.0;
    cfg.minRelativePrecision = 0.0;

    auto mk = [](const char* pid, const char* name, int d, int m, double s, double dist, bool hasB = false) {
        StationInput st;
        st.pointId = pid;
        st.stationName = name;
        st.hasAngle = true;
        st.angleDeg = d;
        st.angleMin = m;
        st.angleSec = s;
        st.angleDecimalDeg = d + m / 60.0 + s / 3600.0;
        st.hasBearing = hasB;
        st.bearingDeg = hasB ? 45 : 0;
        st.bearingMin = 0;
        st.bearingSec = 0.0;
        st.bearingDecimalDeg = hasB ? 45.0 : 0.0;
        st.rawBearingText = hasB ? "45° 00' 00\"" : "";
        st.hasDistance = true;
        st.distance = dist;
        return st;
    };

    outStations = {
        mk("P1", "A", 97, 39, 25.0, 100.0, true),
        mk("P2", "B", 112, 6, 40.0, 100.0),
        mk("P3", "C", 125, 58, 56.0, 100.0),
        mk("P4", "D", 105, 40, 6.0, 100.0),
        mk("P5", "E", 98, 34, 14.0, 100.0)
    };
    return cfg;
}

} // namespace traverse
