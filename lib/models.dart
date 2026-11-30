import 'dart:convert';

enum AngleType { interior, exterior, deflection }
enum ObsDirection { clockwise, anticlockwise }
enum TraverseDirection { clockwise, anticlockwise }
enum AdjustmentMethod { bowditch, transit }

class StationInputModel {
  String stationName;
  String angleDeg;
  String angleMin;
  String angleSec;
  int deflectionDir;
  String distance;
  String elevation;
  String remarks;

  StationInputModel({
    this.stationName = '',
    this.angleDeg = '',
    this.angleMin = '',
    this.angleSec = '',
    this.deflectionDir = 1,
    this.distance = '',
    this.elevation = '',
    this.remarks = '',
  });

  Map<String, dynamic> toJson() => {
        'stationName': stationName,
        'angleDeg': angleDeg,
        'angleMin': angleMin,
        'angleSec': angleSec,
        'deflectionDir': deflectionDir,
        'distance': distance,
        'elevation': elevation,
        'remarks': remarks,
      };

  factory StationInputModel.fromJson(Map<String, dynamic> j) =>
      StationInputModel(
        stationName: j['stationName'] as String? ?? '',
        angleDeg: j['angleDeg'] as String? ?? '',
        angleMin: j['angleMin'] as String? ?? '',
        angleSec: j['angleSec'] as String? ?? '',
        deflectionDir: j['deflectionDir'] as int? ?? 1,
        distance: j['distance'] as String? ?? '',
        elevation: j['elevation'] as String? ?? '',
        remarks: j['remarks'] as String? ?? '',
      );
}

class TraverseProjectModel {
  String projectName;
  String computedBy;
  String checkedBy;
  String computationDate;
  String initBearingDeg;
  String initBearingMin;
  String initBearingSec;
  String initEasting;
  String initNorthing;
  String initElevation;
  String maxAngularMisclosureSec;
  String minRelativePrecision;
  AngleType angleType;
  ObsDirection obsDirection;
  TraverseDirection traverseDirection;
  AdjustmentMethod adjustmentMethod;
  int decimalPlaces;
  List<StationInputModel> stations;

  TraverseProjectModel({
    this.projectName = 'Untitled Closed Traverse',
    this.computedBy = '',
    this.checkedBy = '',
    this.computationDate = '',
    this.initBearingDeg = '',
    this.initBearingMin = '',
    this.initBearingSec = '',
    this.initEasting = '',
    this.initNorthing = '',
    this.initElevation = '',
    this.maxAngularMisclosureSec = '300',
    this.minRelativePrecision = '0',
    this.angleType = AngleType.interior,
    this.obsDirection = ObsDirection.clockwise,
    this.traverseDirection = TraverseDirection.anticlockwise,
    this.adjustmentMethod = AdjustmentMethod.bowditch,
    this.decimalPlaces = 3,
    List<StationInputModel>? stations,
  }) : stations = stations ??
            [
              StationInputModel(),
              StationInputModel(),
              StationInputModel(),
              StationInputModel(),
            ];

  String toPrettyJson() => const JsonEncoder.withIndent('  ').convert({
        'projectName': projectName,
        'computedBy': computedBy,
        'checkedBy': checkedBy,
        'computationDate': computationDate,
        'initBearingDeg': initBearingDeg,
        'initBearingMin': initBearingMin,
        'initBearingSec': initBearingSec,
        'initEasting': initEasting,
        'initNorthing': initNorthing,
        'initElevation': initElevation,
        'maxAngularMisclosureSec': maxAngularMisclosureSec,
        'minRelativePrecision': minRelativePrecision,
        'angleType': angleType.index,
        'obsDirection': obsDirection.index,
        'traverseDirection': traverseDirection.index,
        'adjustmentMethod': adjustmentMethod.index,
        'decimalPlaces': decimalPlaces,
        'stations': stations.map((e) => e.toJson()).toList(),
      });

  factory TraverseProjectModel.fromJsonString(String raw) {
    final map = jsonDecode(raw) as Map<String, dynamic>;
    return TraverseProjectModel(
      projectName: map['projectName'] as String? ?? 'Loaded Traverse',
      computedBy: map['computedBy'] as String? ?? '',
      checkedBy: map['checkedBy'] as String? ?? '',
      computationDate: map['computationDate'] as String? ?? '',
      initBearingDeg: map['initBearingDeg'] as String? ?? '',
      initBearingMin: map['initBearingMin'] as String? ?? '',
      initBearingSec: map['initBearingSec'] as String? ?? '',
      initEasting: map['initEasting'] as String? ?? '',
      initNorthing: map['initNorthing'] as String? ?? '',
      initElevation: map['initElevation'] as String? ?? '',
      maxAngularMisclosureSec: map['maxAngularMisclosureSec'] as String? ?? '300',
      minRelativePrecision: map['minRelativePrecision'] as String? ?? '0',
      angleType: AngleType.values[(map['angleType'] as int? ?? 0).clamp(0, 2)],
      obsDirection:
          ObsDirection.values[(map['obsDirection'] as int? ?? 0).clamp(0, 1)],
      traverseDirection: TraverseDirection
          .values[(map['traverseDirection'] as int? ?? 1).clamp(0, 1)],
      adjustmentMethod: AdjustmentMethod
          .values[(map['adjustmentMethod'] as int? ?? 0).clamp(0, 1)],
      decimalPlaces: (map['decimalPlaces'] as int? ?? 3).clamp(3, 6),
      stations: (map['stations'] as List<dynamic>? ?? [])
          .map((e) => StationInputModel.fromJson(e as Map<String, dynamic>))
          .toList(),
    );
  }

  static TraverseProjectModel createSample() {
    return TraverseProjectModel(
      projectName: 'CTEVT Campus Closed Traverse (Sample)',
      computedBy: '',
      checkedBy: '',
      computationDate: '',
      initBearingDeg: '72',
      initBearingMin: '15',
      initBearingSec: '20',
      initEasting: '1000.000',
      initNorthing: '1000.000',
      initElevation: '256.450',
      maxAngularMisclosureSec: '300',
      minRelativePrecision: '1000',
      angleType: AngleType.interior,
      obsDirection: ObsDirection.clockwise,
      traverseDirection: TraverseDirection.anticlockwise,
      adjustmentMethod: AdjustmentMethod.bowditch,
      decimalPlaces: 3,
      stations: [
        StationInputModel(
          stationName: 'A',
          angleDeg: '108',
          angleMin: '24',
          angleSec: '15',
          distance: '120.000',
          elevation: '256.450',
          remarks: 'BM-1',
        ),
        StationInputModel(
          stationName: 'B',
          angleDeg: '104',
          angleMin: '18',
          angleSec: '35',
          distance: '100.000',
          elevation: '257.120',
          remarks: '',
        ),
        StationInputModel(
          stationName: 'C',
          angleDeg: '112',
          angleMin: '42',
          angleSec: '10',
          distance: '115.000',
          elevation: '',
          remarks: 'No level obs',
        ),
        StationInputModel(
          stationName: 'D',
          angleDeg: '106',
          angleMin: '51',
          angleSec: '25',
          distance: '107.730',
          elevation: '255.890',
          remarks: '',
        ),
        StationInputModel(
          stationName: 'E',
          angleDeg: '107',
          angleMin: '43',
          angleSec: '50',
          distance: '108.165',
          elevation: '256.100',
          remarks: '',
        ),
      ],
    );
  }
}

class StationComputationResult {
  final int index;
  final String stationName;
  final String lineName;
  final double obsAngleDeg;
  final double angleCorrectionDeg;
  final double corrAngleDeg;
  final String corrAngleDms;
  final double bearingDeg;
  final String bearingDms;
  final double distance;
  final double deltaERaw;
  final double deltaNRaw;
  final double corrERaw;
  final double corrNRaw;
  final double adjDeltaERaw;
  final double adjDeltaNRaw;
  final double roundingAdjE;
  final double roundingAdjN;
  final double dispAdjDeltaE;
  final double dispAdjDeltaN;
  final double eastingRaw;
  final double northingRaw;
  final double dispEasting;
  final double dispNorthing;
  final double nextEastingRaw;
  final double nextNorthingRaw;
  final double dispNextEasting;
  final double dispNextNorthing;
  final double? elevation;
  final double areaTermEN;
  final double areaTermNE;
  final String remarks;

  const StationComputationResult({
    required this.index,
    required this.stationName,
    required this.lineName,
    required this.obsAngleDeg,
    required this.angleCorrectionDeg,
    required this.corrAngleDeg,
    required this.corrAngleDms,
    required this.bearingDeg,
    required this.bearingDms,
    required this.distance,
    required this.deltaERaw,
    required this.deltaNRaw,
    required this.corrERaw,
    required this.corrNRaw,
    required this.adjDeltaERaw,
    required this.adjDeltaNRaw,
    required this.roundingAdjE,
    required this.roundingAdjN,
    required this.dispAdjDeltaE,
    required this.dispAdjDeltaN,
    required this.eastingRaw,
    required this.northingRaw,
    required this.dispEasting,
    required this.dispNorthing,
    required this.nextEastingRaw,
    required this.nextNorthingRaw,
    required this.dispNextEasting,
    required this.dispNextNorthing,
    required this.elevation,
    required this.areaTermEN,
    required this.areaTermNE,
    required this.remarks,
  });
}

class TraverseComputationResult {
  final bool isValid;
  final int errorCode;
  final String errorMessage;
  final String warningMessage;
  final int decimalPlaces;
  final AdjustmentMethod adjustmentMethod;
  final AngleType angleType;
  final ObsDirection obsDirection;
  final TraverseDirection traverseDirection;

  final double sumObsAnglesDeg;
  final double theoreticalAngleSumDeg;
  final double angularMisclosureDeg;
  final double angularMisclosureSec;
  final double angleCorrectionPerStnDeg;
  final double sumCorrAnglesDeg;
  final double initBearingDeg;
  final String initBearingDms;
  final double closingBearingCheckDeg;
  final String closingBearingDms;
  final double bearingClosureErrDeg;
  final double totalDistance;
  final double sumDeltaE;
  final double sumDeltaN;
  final double sumAbsDeltaE;
  final double sumAbsDeltaN;
  final double sumCorrERaw;
  final double sumCorrNRaw;
  final double sumAdjDeltaERaw;
  final double sumAdjDeltaNRaw;
  final double sumDispAdjDeltaE;
  final double sumDispAdjDeltaN;
  final double totalRoundingAdjE;
  final double totalRoundingAdjN;
  final double linearMisclosure;
  final bool isExactClosure;
  final double relativePrecisionDenom;
  final double closingEastingRaw;
  final double closingNorthingRaw;
  final double dispClosingEasting;
  final double dispClosingNorthing;
  final double coordClosureErrE;
  final double coordClosureErrN;
  final double sumAreaEN;
  final double sumAreaNE;
  final double signedDoubleArea;
  final double areaSqM;
  final double areaHectares;
  final bool detectedClockwise;

  final List<StationComputationResult> stations;

  const TraverseComputationResult({
    required this.isValid,
    required this.errorCode,
    required this.errorMessage,
    required this.warningMessage,
    required this.decimalPlaces,
    required this.adjustmentMethod,
    required this.angleType,
    required this.obsDirection,
    required this.traverseDirection,
    required this.sumObsAnglesDeg,
    required this.theoreticalAngleSumDeg,
    required this.angularMisclosureDeg,
    required this.angularMisclosureSec,
    required this.angleCorrectionPerStnDeg,
    required this.sumCorrAnglesDeg,
    required this.initBearingDeg,
    required this.initBearingDms,
    required this.closingBearingCheckDeg,
    required this.closingBearingDms,
    required this.bearingClosureErrDeg,
    required this.totalDistance,
    required this.sumDeltaE,
    required this.sumDeltaN,
    required this.sumAbsDeltaE,
    required this.sumAbsDeltaN,
    required this.sumCorrERaw,
    required this.sumCorrNRaw,
    required this.sumAdjDeltaERaw,
    required this.sumAdjDeltaNRaw,
    required this.sumDispAdjDeltaE,
    required this.sumDispAdjDeltaN,
    required this.totalRoundingAdjE,
    required this.totalRoundingAdjN,
    required this.linearMisclosure,
    required this.isExactClosure,
    required this.relativePrecisionDenom,
    required this.closingEastingRaw,
    required this.closingNorthingRaw,
    required this.dispClosingEasting,
    required this.dispClosingNorthing,
    required this.coordClosureErrE,
    required this.coordClosureErrN,
    required this.sumAreaEN,
    required this.sumAreaNE,
    required this.signedDoubleArea,
    required this.areaSqM,
    required this.areaHectares,
    required this.detectedClockwise,
    required this.stations,
  });

  factory TraverseComputationResult.error(
    String message,
    TraverseProjectModel project,
  ) {
    return TraverseComputationResult(
      isValid: false,
      errorCode: -1,
      errorMessage: message,
      warningMessage: '',
      decimalPlaces: project.decimalPlaces,
      adjustmentMethod: project.adjustmentMethod,
      angleType: project.angleType,
      obsDirection: project.obsDirection,
      traverseDirection: project.traverseDirection,
      sumObsAnglesDeg: 0,
      theoreticalAngleSumDeg: 0,
      angularMisclosureDeg: 0,
      angularMisclosureSec: 0,
      angleCorrectionPerStnDeg: 0,
      sumCorrAnglesDeg: 0,
      initBearingDeg: 0,
      initBearingDms: '',
      closingBearingCheckDeg: 0,
      closingBearingDms: '',
      bearingClosureErrDeg: 0,
      totalDistance: 0,
      sumDeltaE: 0,
      sumDeltaN: 0,
      sumAbsDeltaE: 0,
      sumAbsDeltaN: 0,
      sumCorrERaw: 0,
      sumCorrNRaw: 0,
      sumAdjDeltaERaw: 0,
      sumAdjDeltaNRaw: 0,
      sumDispAdjDeltaE: 0,
      sumDispAdjDeltaN: 0,
      totalRoundingAdjE: 0,
      totalRoundingAdjN: 0,
      linearMisclosure: 0,
      isExactClosure: false,
      relativePrecisionDenom: 0,
      closingEastingRaw: 0,
      closingNorthingRaw: 0,
      dispClosingEasting: 0,
      dispClosingNorthing: 0,
      coordClosureErrE: 0,
      coordClosureErrN: 0,
      sumAreaEN: 0,
      sumAreaNE: 0,
      signedDoubleArea: 0,
      areaSqM: 0,
      areaHectares: 0,
      detectedClockwise: false,
      stations: const [],
    );
  }
}