#ifndef TRAVERSE_TYPES_H
#define TRAVERSE_TYPES_H

#include <string>
#include <vector>

namespace traverse {

enum class EngineVersion {
    Legacy = 0,
    Advanced = 1
};

enum class TraverseType {
    ClosedLoop = 0,
    Link = 1,
    Open = 2
};

enum class AngleType {
    Interior = 0,
    Exterior = 1,
    Deflection = 2,
    Bearing = 3,
    Azimuth = 4
};

enum class AngleInputMode {
    DMS = 0,
    DecimalDegrees = 1
};

enum class AngularPrecisionMode {
    DecimalSeconds = 0,
    WholeSeconds = 1
};

enum class ObsDirection {
    Clockwise = 0,
    Anticlockwise = 1
};

enum class TraverseDirection {
    Clockwise = 0,
    Anticlockwise = 1
};

enum class AdjustmentMethod {
    Bowditch = 0,
    Transit = 1
};

enum class DistanceUnit {
    Meters = 0,
    Feet = 1
};

enum class CheckStatus {
    Pass = 0,
    Warning = 1,
    Fail = 2,
    Info = 3
};

struct StationInput {
    std::string pointId;
    std::string stationName;

    // Horizontal / Observed angle
    bool hasAngle = true;
    int angleDeg = 0;
    int angleMin = 0;
    double angleSec = 0.0;
    int deflectionDir = 1; // +1 Right, -1 Left
    double angleDecimalDeg = 0.0;
    std::string rawAngleText;

    // Known Bearing for this line/station (can be supplied on ANY station row!)
    bool hasBearing = false;
    int bearingDeg = 0;
    int bearingMin = 0;
    double bearingSec = 0.0;
    double bearingDecimalDeg = 0.0;
    std::string rawBearingText;

    // Distance & Elevation
    bool hasDistance = true;
    double distance = 0.0;
    bool hasElevation = false;
    double elevation = 0.0;
    std::string remarks;
};

struct TraverseProjectConfig {
    std::string id;
    std::string projectName = "Untitled Traverse";
    std::string location;
    std::string instrument;
    std::string surveyor;
    std::string computedBy;
    std::string checkedBy;
    std::string computationDate;

    EngineVersion engineVersion = EngineVersion::Advanced;
    TraverseType traverseType = TraverseType::ClosedLoop;
    AngleType angleType = AngleType::Interior;
    AngleInputMode angleInputMode = AngleInputMode::DMS;
    AngularPrecisionMode angularPrecisionMode = AngularPrecisionMode::DecimalSeconds;
    ObsDirection obsDirection = ObsDirection::Clockwise;
    TraverseDirection traverseDirection = TraverseDirection::Anticlockwise;
    AdjustmentMethod adjustmentMethod = AdjustmentMethod::Bowditch;
    DistanceUnit distanceUnit = DistanceUnit::Meters;
    int decimalPlaces = 3;

    // Legacy fallback initial bearing (used only if no station row specifies a bearing)
    bool hasInitBearing = false;
    int initBearingDeg = 0;
    int initBearingMin = 0;
    double initBearingSec = 0.0;
    double initBearingDecimalDeg = 0.0;

    double initEasting = 1000.0;
    double initNorthing = 1000.0;
    bool hasInitElevation = false;
    double initElevation = 0.0;

    // Link traverse known end station
    bool hasClosingCoords = false;
    double endEasting = 1000.0;
    double endNorthing = 1000.0;
    bool hasClosingBearing = false;
    int endBearingDeg = 0;
    int endBearingMin = 0;
    double endBearingSec = 0.0;
    double endBearingDecimalDeg = 0.0;

    // Tolerance & precision settings
    double maxAngularMisclosureSec = 300.0; // Legacy fixed max sec
    double angularConstantA = 15.0;         // Advanced: a * sqrt(n) arcsec (default 15"√n)
    double minRelativePrecision = 0.0;      // User fail limit 1 : N (0 = advisory; < 5000 always warns)
    double coordClosureTol = 0.001;         // Coordinate closure check tolerance (<= 0.001 m)
    double levelClosureConstM = 0.005;      // Level loop closure tolerance <= 0.005 * sqrt(km)
    bool hasClosingElevation = false;
    double endElevation = 0.0;
};

struct StationResult {
    int index = 0;
    std::string pointId;
    std::string stationName;
    std::string lineName;

    double obsAngleDeg = 0.0;
    std::string obsAngleDms;
    double angleCorrectionDeg = 0.0;
    double angleCorrectionSec = 0.0;
    std::string angleCorrectionText;
    double corrAngleDeg = 0.0;
    std::string corrAngleDms;

    bool isReferenceBearing = false;
    double bearingDeg = 0.0;
    std::string bearingDms;
    double backBearingDeg = 0.0;
    std::string backBearingDms;
    std::string quadrantBearing;
    bool hasKnownBearingCheck = false;
    double knownBearingInputDeg = 0.0;
    double bearingCheckDiffSec = 0.0;

    double distance = 0.0;

    double deltaERaw = 0.0;
    double deltaNRaw = 0.0;
    double corrERaw = 0.0;
    double corrNRaw = 0.0;
    double adjDeltaERaw = 0.0;
    double adjDeltaNRaw = 0.0;
    double roundingAdjE = 0.0;
    double roundingAdjN = 0.0;
    double dispAdjDeltaE = 0.0;
    double dispAdjDeltaN = 0.0;

    double eastingRaw = 0.0;
    double northingRaw = 0.0;
    double dispEasting = 0.0;
    double dispNorthing = 0.0;
    double nextEastingRaw = 0.0;
    double nextNorthingRaw = 0.0;
    double dispNextEasting = 0.0;
    double dispNextNorthing = 0.0;

    bool hasElevation = false;
    double elevation = 0.0;

    double areaTermEN = 0.0;
    double areaTermNE = 0.0;
    double dmdValue = 0.0;
    bool latRoundingMismatch = false;
    bool depRoundingMismatch = false;
    std::string remarks;
};

struct SelfCheckItem {
    std::string id;
    std::string title;
    CheckStatus status = CheckStatus::Info;
    std::string measuredValue;
    std::string limitOrExpected;
    std::string explanation;
    std::string suggestion;
};

struct TraverseResult {
    bool isValid = false;
    bool hasComputation = false;
    int errorCode = 0;
    std::string errorMessage;
    std::string warningMessage;

    EngineVersion engineVersion = EngineVersion::Advanced;
    TraverseType traverseType = TraverseType::ClosedLoop;
    AngleType angleType = AngleType::Interior;
    AngularPrecisionMode angularPrecisionMode = AngularPrecisionMode::DecimalSeconds;
    ObsDirection obsDirection = ObsDirection::Clockwise;
    TraverseDirection traverseDirection = TraverseDirection::Anticlockwise;
    AdjustmentMethod adjustmentMethod = AdjustmentMethod::Bowditch;
    DistanceUnit distanceUnit = DistanceUnit::Meters;
    int decimalPlaces = 3;

    int referenceBearingIndex = 0;
    std::string referenceStationName;

    double sumObsAnglesDeg = 0.0;
    std::string sumObsAnglesDms;
    double theoreticalAngleSumDeg = 0.0;
    std::string theoreticalAngleSumDms;
    double angularMisclosureDeg = 0.0;     // obs - theo
    double angularMisclosureSec = 0.0;     // obs - theo in arcsec
    double totalAngleCorrectionSec = 0.0;  // theo - obs in arcsec
    double angularToleranceSec = 0.0;      // a * sqrt(n)
    double angleCorrectionPerStnDeg = 0.0;
    double sumCorrAnglesDeg = 0.0;
    std::string sumCorrAnglesDms;

    double initBearingDeg = 0.0;
    std::string initBearingDms;
    double closingBearingCheckDeg = 0.0;
    std::string closingBearingDms;
    double bearingClosureErrDeg = 0.0;
    double maxBearingConsistencyDiffSec = 0.0;
    double maxForeBackErrSec = 0.0;

    double totalDistance = 0.0;
    double sumDeltaE = 0.0;
    double sumDeltaN = 0.0;
    double sumAbsDeltaE = 0.0;
    double sumAbsDeltaN = 0.0;
    double sumCorrERaw = 0.0;
    double sumCorrNRaw = 0.0;
    double sumAdjDeltaERaw = 0.0;
    double sumAdjDeltaNRaw = 0.0;
    double sumDispAdjDeltaE = 0.0;
    double sumDispAdjDeltaN = 0.0;
    double totalRoundingAdjE = 0.0;
    double totalRoundingAdjN = 0.0;

    double linearMisclosure = 0.0;
    double closingLineBearingDeg = 0.0;
    std::string closingLineBearingDms;
    double closingLineDistance = 0.0;
    bool isExactClosure = false;
    double relativePrecisionDenom = 0.0;

    double closingEastingRaw = 0.0;
    double closingNorthingRaw = 0.0;
    double dispClosingEasting = 0.0;
    double dispClosingNorthing = 0.0;
    double targetClosingEasting = 0.0;
    double targetClosingNorthing = 0.0;
    double coordClosureErrE = 0.0;
    double coordClosureErrN = 0.0;

    double sumAreaEN = 0.0;
    double sumAreaNE = 0.0;
    double signedDoubleArea = 0.0;
    double areaSqM = 0.0;
    double areaHectares = 0.0;
    double areaSqUnits = 0.0;
    double dmdAreaSqUnits = 0.0;
    double dmdAreaSqM = 0.0;
    bool detectedClockwise = false;
    bool hasSelfIntersection = false;
    std::string selfIntersectionInfo;

    // Deterministic validation pipeline status & level closure
    std::string validationStatus = "FAIL"; // "PASS", "PASS WITH WARNINGS", "FAIL"
    bool validationPassed = false;
    std::vector<std::string> hardErrors;
    std::vector<std::string> hardErrorFixes;
    std::vector<std::string> warnings;
    std::vector<std::string> roundingMismatchLines;
    std::string roundingNote;
    bool levelClosureChecked = false;
    bool levelClosurePass = false;
    double levelMisclosure = 0.0;
    double levelTolerance = 0.0;
    std::string levelClosureStatus;
    std::string missingElevationStations;
    double roundedLinearMisclosure = 0.0;
    double roundedRelPrecisionDenom = 0.0;

    std::vector<StationResult> stations;
    std::vector<SelfCheckItem> selfChecks;
};

} // namespace traverse

#endif // TRAVERSE_TYPES_H
