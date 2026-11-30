import 'dart:convert';
import 'dart:ffi' as ffi;
import 'dart:io';

import 'package:ffi/ffi.dart';
import 'package:path/path.dart' as p;

import 'models.dart';

final class NativeStationInput extends ffi.Struct {
  @ffi.Double()
  external double angleSec;
  @ffi.Double()
  external double distance;
  @ffi.Double()
  external double elevation;
  @ffi.Int32()
  external int angleDeg;
  @ffi.Int32()
  external int angleMin;
  @ffi.Int32()
  external int deflectionDir;
  @ffi.Int32()
  external int hasElevation;
  @ffi.Int32()
  external int hasAngle;
  @ffi.Int32()
  external int hasDistance;
  @ffi.Array<ffi.Uint8>(64)
  external ffi.Array<ffi.Uint8> stationName;
  @ffi.Array<ffi.Uint8>(128)
  external ffi.Array<ffi.Uint8> remarks;
}

final class NativeTraverseConfig extends ffi.Struct {
  @ffi.Double()
  external double initBearingSec;
  @ffi.Double()
  external double initEasting;
  @ffi.Double()
  external double initNorthing;
  @ffi.Double()
  external double initElevation;
  @ffi.Double()
  external double maxAngularMisclosureSec;
  @ffi.Double()
  external double minRelativePrecision;
  @ffi.Int32()
  external int initBearingDeg;
  @ffi.Int32()
  external int initBearingMin;
  @ffi.Int32()
  external int angleType;
  @ffi.Int32()
  external int obsDirection;
  @ffi.Int32()
  external int traverseDirection;
  @ffi.Int32()
  external int adjustmentMethod;
  @ffi.Int32()
  external int decimalPlaces;
  @ffi.Int32()
  external int hasInitBearing;
  @ffi.Int32()
  external int hasInitEasting;
  @ffi.Int32()
  external int hasInitNorthing;
  @ffi.Int32()
  external int hasInitElevation;
  @ffi.Int32()
  external int stationCount;
}

final class NativeStationOutput extends ffi.Struct {
  @ffi.Double()
  external double obsAngleDeg;
  @ffi.Double()
  external double angleCorrectionDeg;
  @ffi.Double()
  external double corrAngleDeg;
  @ffi.Double()
  external double bearingDeg;
  @ffi.Double()
  external double distance;
  @ffi.Double()
  external double deltaERaw;
  @ffi.Double()
  external double deltaNRaw;
  @ffi.Double()
  external double corrERaw;
  @ffi.Double()
  external double corrNRaw;
  @ffi.Double()
  external double adjDeltaERaw;
  @ffi.Double()
  external double adjDeltaNRaw;
  @ffi.Double()
  external double roundingAdjE;
  @ffi.Double()
  external double roundingAdjN;
  @ffi.Double()
  external double dispAdjDeltaE;
  @ffi.Double()
  external double dispAdjDeltaN;
  @ffi.Double()
  external double eastingRaw;
  @ffi.Double()
  external double northingRaw;
  @ffi.Double()
  external double dispEasting;
  @ffi.Double()
  external double dispNorthing;
  @ffi.Double()
  external double nextEastingRaw;
  @ffi.Double()
  external double nextNorthingRaw;
  @ffi.Double()
  external double dispNextEasting;
  @ffi.Double()
  external double dispNextNorthing;
  @ffi.Double()
  external double elevation;
  @ffi.Double()
  external double areaTermEN;
  @ffi.Double()
  external double areaTermNE;
  @ffi.Int32()
  external int hasElevation;
  @ffi.Int32()
  external int corrAngleD;
  @ffi.Int32()
  external int corrAngleM;
  @ffi.Int32()
  external int bearingD;
  @ffi.Int32()
  external int bearingM;
  @ffi.Int32()
  external int deflectionSign;
  @ffi.Double()
  external double corrAngleS;
  @ffi.Double()
  external double bearingS;
  @ffi.Array<ffi.Uint8>(64)
  external ffi.Array<ffi.Uint8> stationName;
  @ffi.Array<ffi.Uint8>(128)
  external ffi.Array<ffi.Uint8> lineName;
  @ffi.Array<ffi.Uint8>(48)
  external ffi.Array<ffi.Uint8> corrAngleDms;
  @ffi.Array<ffi.Uint8>(48)
  external ffi.Array<ffi.Uint8> bearingDms;
  @ffi.Array<ffi.Uint8>(128)
  external ffi.Array<ffi.Uint8> remarks;
}

final class NativeSummaryOutput extends ffi.Struct {
  @ffi.Double()
  external double sumObsAnglesDeg;
  @ffi.Double()
  external double theoreticalAngleSumDeg;
  @ffi.Double()
  external double angularMisclosureDeg;
  @ffi.Double()
  external double angularMisclosureSec;
  @ffi.Double()
  external double angleCorrectionPerStnDeg;
  @ffi.Double()
  external double sumCorrAnglesDeg;
  @ffi.Double()
  external double initBearingDeg;
  @ffi.Double()
  external double closingBearingCheckDeg;
  @ffi.Double()
  external double bearingClosureErrDeg;
  @ffi.Double()
  external double totalDistance;
  @ffi.Double()
  external double sumDeltaE;
  @ffi.Double()
  external double sumDeltaN;
  @ffi.Double()
  external double sumAbsDeltaE;
  @ffi.Double()
  external double sumAbsDeltaN;
  @ffi.Double()
  external double sumCorrERaw;
  @ffi.Double()
  external double sumCorrNRaw;
  @ffi.Double()
  external double sumAdjDeltaERaw;
  @ffi.Double()
  external double sumAdjDeltaNRaw;
  @ffi.Double()
  external double sumDispAdjDeltaE;
  @ffi.Double()
  external double sumDispAdjDeltaN;
  @ffi.Double()
  external double totalRoundingAdjE;
  @ffi.Double()
  external double totalRoundingAdjN;
  @ffi.Double()
  external double linearMisclosure;
  @ffi.Double()
  external double relativePrecisionDenom;
  @ffi.Double()
  external double closingEastingRaw;
  @ffi.Double()
  external double closingNorthingRaw;
  @ffi.Double()
  external double dispClosingEasting;
  @ffi.Double()
  external double dispClosingNorthing;
  @ffi.Double()
  external double coordClosureErrE;
  @ffi.Double()
  external double coordClosureErrN;
  @ffi.Double()
  external double sumAreaEN;
  @ffi.Double()
  external double sumAreaNE;
  @ffi.Double()
  external double signedDoubleArea;
  @ffi.Double()
  external double areaSqM;
  @ffi.Double()
  external double areaHectares;
  @ffi.Int32()
  external int isValid;
  @ffi.Int32()
  external int errorCode;
  @ffi.Int32()
  external int warningCount;
  @ffi.Int32()
  external int isExactClosure;
  @ffi.Int32()
  external int detectedClockwise;
  @ffi.Int32()
  external int decimalPlaces;
  @ffi.Array<ffi.Uint8>(512)
  external ffi.Array<ffi.Uint8> errorMessage;
  @ffi.Array<ffi.Uint8>(512)
  external ffi.Array<ffi.Uint8> warningMessage;
  @ffi.Array<ffi.Uint8>(48)
  external ffi.Array<ffi.Uint8> initBearingDms;
  @ffi.Array<ffi.Uint8>(48)
  external ffi.Array<ffi.Uint8> closingBearingDms;
}

typedef _ComputeTraverseNative = ffi.Int32 Function(
  ffi.Pointer<NativeTraverseConfig>,
  ffi.Pointer<NativeStationInput>,
  ffi.Pointer<NativeStationOutput>,
  ffi.Pointer<NativeSummaryOutput>,
);

typedef _ComputeTraverseDart = int Function(
  ffi.Pointer<NativeTraverseConfig>,
  ffi.Pointer<NativeStationInput>,
  ffi.Pointer<NativeStationOutput>,
  ffi.Pointer<NativeSummaryOutput>,
);

typedef _FormatDmsNative = ffi.Void Function(
  ffi.Double,
  ffi.Int32,
  ffi.Int32,
  ffi.Pointer<ffi.Uint8>,
  ffi.Int32,
);

typedef _FormatDmsDart = void Function(
  double,
  int,
  int,
  ffi.Pointer<ffi.Uint8>,
  int,
);

class TraverseFfiEngine {
  late final ffi.DynamicLibrary _lib;
  late final _ComputeTraverseDart _computeTraverse;
  late final _FormatDmsDart _formatDms;

  TraverseFfiEngine() {
    _lib = _openLibrary();
    _computeTraverse = _lib
        .lookup<ffi.NativeFunction<_ComputeTraverseNative>>('compute_traverse')
        .asFunction<_ComputeTraverseDart>();
    _formatDms = _lib
        .lookup<ffi.NativeFunction<_FormatDmsNative>>('format_dms_c')
        .asFunction<_FormatDmsDart>();
  }

  static ffi.DynamicLibrary _openLibrary() {
    if (Platform.isWindows) {
      final exeDir = p.dirname(Platform.resolvedExecutable);
      final localDll = p.join(exeDir, 'traverse_core.dll');
      if (File(localDll).existsSync()) {
        return ffi.DynamicLibrary.open(localDll);
      }
      return ffi.DynamicLibrary.open('traverse_core.dll');
    } else if (Platform.isAndroid || Platform.isLinux) {
      return ffi.DynamicLibrary.open('libtraverse_core.so');
    } else {
      return ffi.DynamicLibrary.open('libtraverse_core.dylib');
    }
  }

  static void _writeUtf8(ffi.Array<ffi.Uint8> dst, int capacity, String value) {
    final bytes = utf8.encode(value);
    final limit = bytes.length < capacity - 1 ? bytes.length : capacity - 1;
    for (int i = 0; i < limit; i++) {
      dst[i] = bytes[i];
    }
    for (int i = limit; i < capacity; i++) {
      dst[i] = 0;
    }
  }

  static String _readUtf8(ffi.Array<ffi.Uint8> src, int capacity) {
    final bytes = <int>[];
    for (int i = 0; i < capacity; i++) {
      final b = src[i];
      if (b == 0) break;
      bytes.add(b);
    }
    return utf8.decode(bytes, allowMalformed: true);
  }

  String formatDms(double decimalDegrees,
      {bool wrap360 = false, bool deflection = false}) {
    final buf = calloc<ffi.Uint8>(64);
    try {
      _formatDms(decimalDegrees, wrap360 ? 1 : 0, deflection ? 1 : 0, buf, 64);
      final bytes = <int>[];
      for (int i = 0; i < 64; i++) {
        if (buf[i] == 0) break;
        bytes.add(buf[i]);
      }
      return utf8.decode(bytes, allowMalformed: true);
    } finally {
      calloc.free(buf);
    }
  }

  TraverseComputationResult compute(TraverseProjectModel project) {
    final n = project.stations.length;
    if (n < 3) {
      return TraverseComputationResult.error(
        'A closed traverse requires at least 3 stations.',
        project,
      );
    }

    final initBDeg = int.tryParse(project.initBearingDeg.trim());
    final initBMin = int.tryParse(project.initBearingMin.trim());
    final initBSec = double.tryParse(project.initBearingSec.trim());
    final hasInitBearing =
        initBDeg != null && initBMin != null && initBSec != null;

    if (!hasInitBearing) {
      return TraverseComputationResult.error(
        'Initial Bearing Degrees, Minutes, and Seconds are required and must be valid numbers.',
        project,
      );
    }

    final initE = double.tryParse(project.initEasting.trim());
    final initN = double.tryParse(project.initNorthing.trim());
    if (initE == null || initN == null) {
      return TraverseComputationResult.error(
        'Initial Easting and Initial Northing are required numeric values.',
        project,
      );
    }

    double? initZ;
    if (project.initElevation.trim().isNotEmpty) {
      initZ = double.tryParse(project.initElevation.trim());
      if (initZ == null) {
        return TraverseComputationResult.error(
          'Initial Elevation must be a valid number or left blank.',
          project,
        );
      }
    }

    final maxAngSec =
        double.tryParse(project.maxAngularMisclosureSec.trim()) ?? 300.0;
    final minRelPrec =
        double.tryParse(project.minRelativePrecision.trim()) ?? 0.0;

    final cfgPtr = calloc<NativeTraverseConfig>();
    final inPtr = calloc<NativeStationInput>(n);
    final outStnPtr = calloc<NativeStationOutput>(n);
    final outSumPtr = calloc<NativeSummaryOutput>();

    try {
      final cfg = cfgPtr.ref;
      cfg.initBearingDeg = initBDeg;
      cfg.initBearingMin = initBMin;
      cfg.initBearingSec = initBSec;
      cfg.initEasting = initE;
      cfg.initNorthing = initN;
      cfg.initElevation = initZ ?? 0.0;
      cfg.maxAngularMisclosureSec = maxAngSec;
      cfg.minRelativePrecision = minRelPrec;
      cfg.angleType = project.angleType.index;
      cfg.obsDirection = project.obsDirection.index;
      cfg.traverseDirection = project.traverseDirection.index;
      cfg.adjustmentMethod = project.adjustmentMethod.index;
      cfg.decimalPlaces = project.decimalPlaces;
      cfg.hasInitBearing = 1;
      cfg.hasInitEasting = 1;
      cfg.hasInitNorthing = 1;
      cfg.hasInitElevation = initZ != null ? 1 : 0;
      cfg.stationCount = n;

      for (int i = 0; i < n; i++) {
        final s = project.stations[i];
        final row = inPtr[i];
        _writeUtf8(row.stationName, 64, s.stationName.trim());
        _writeUtf8(row.remarks, 128, s.remarks.trim());

        final dStr = s.angleDeg.trim();
        final mStr = s.angleMin.trim();
        final secStr = s.angleSec.trim();
        if (dStr.isEmpty || mStr.isEmpty || secStr.isEmpty) {
          row.hasAngle = 0;
        } else {
          final d = int.tryParse(dStr);
          final m = int.tryParse(mStr);
          final sec = double.tryParse(secStr);
          if (d == null || m == null || sec == null) {
            return TraverseComputationResult.error(
              'Invalid non-numeric DMS entry at station row ${i + 1} (${s.stationName}).',
              project,
            );
          }
          row.hasAngle = 1;
          row.angleDeg = d;
          row.angleMin = m;
          row.angleSec = sec;
        }
        row.deflectionDir = s.deflectionDir;

        final distStr = s.distance.trim();
        if (distStr.isEmpty) {
          row.hasDistance = 0;
        } else {
          final dist = double.tryParse(distStr);
          if (dist == null) {
            return TraverseComputationResult.error(
              'Invalid non-numeric distance at station row ${i + 1} (${s.stationName}).',
              project,
            );
          }
          row.hasDistance = 1;
          row.distance = dist;
        }

        final elevStr = s.elevation.trim();
        if (elevStr.isEmpty) {
          row.hasElevation = 0;
          row.elevation = 0.0;
        } else {
          final elev = double.tryParse(elevStr);
          if (elev == null) {
            return TraverseComputationResult.error(
              'Invalid non-numeric elevation at station row ${i + 1} (${s.stationName}).',
              project,
            );
          }
          row.hasElevation = 1;
          row.elevation = elev;
        }
      }

      _computeTraverse(cfgPtr, inPtr, outStnPtr, outSumPtr);

      final sum = outSumPtr.ref;
      if (sum.isValid == 0) {
        return TraverseComputationResult.error(
          _readUtf8(sum.errorMessage, 512),
          project,
        );
      }

      final stationResults = <StationComputationResult>[];
      for (int i = 0; i < n; i++) {
        final o = outStnPtr[i];
        stationResults.add(
          StationComputationResult(
            index: i,
            stationName: _readUtf8(o.stationName, 64),
            lineName: _readUtf8(o.lineName, 128),
            obsAngleDeg: o.obsAngleDeg,
            angleCorrectionDeg: o.angleCorrectionDeg,
            corrAngleDeg: o.corrAngleDeg,
            corrAngleDms: _readUtf8(o.corrAngleDms, 48),
            bearingDeg: o.bearingDeg,
            bearingDms: _readUtf8(o.bearingDms, 48),
            distance: o.distance,
            deltaERaw: o.deltaERaw,
            deltaNRaw: o.deltaNRaw,
            corrERaw: o.corrERaw,
            corrNRaw: o.corrNRaw,
            adjDeltaERaw: o.adjDeltaERaw,
            adjDeltaNRaw: o.adjDeltaNRaw,
            roundingAdjE: o.roundingAdjE,
            roundingAdjN: o.roundingAdjN,
            dispAdjDeltaE: o.dispAdjDeltaE,
            dispAdjDeltaN: o.dispAdjDeltaN,
            eastingRaw: o.eastingRaw,
            northingRaw: o.northingRaw,
            dispEasting: o.dispEasting,
            dispNorthing: o.dispNorthing,
            nextEastingRaw: o.nextEastingRaw,
            nextNorthingRaw: o.nextNorthingRaw,
            dispNextEasting: o.dispNextEasting,
            dispNextNorthing: o.dispNextNorthing,
            elevation: o.hasElevation == 1 ? o.elevation : null,
            areaTermEN: o.areaTermEN,
            areaTermNE: o.areaTermNE,
            remarks: _readUtf8(o.remarks, 128),
          ),
        );
      }

      return TraverseComputationResult(
        isValid: true,
        errorCode: sum.errorCode,
        errorMessage: '',
        warningMessage: sum.warningCount > 0
            ? _readUtf8(sum.warningMessage, 512)
            : '',
        decimalPlaces: sum.decimalPlaces,
        adjustmentMethod: project.adjustmentMethod,
        angleType: project.angleType,
        obsDirection: project.obsDirection,
        traverseDirection: project.traverseDirection,
        sumObsAnglesDeg: sum.sumObsAnglesDeg,
        theoreticalAngleSumDeg: sum.theoreticalAngleSumDeg,
        angularMisclosureDeg: sum.angularMisclosureDeg,
        angularMisclosureSec: sum.angularMisclosureSec,
        angleCorrectionPerStnDeg: sum.angleCorrectionPerStnDeg,
        sumCorrAnglesDeg: sum.sumCorrAnglesDeg,
        initBearingDeg: sum.initBearingDeg,
        initBearingDms: _readUtf8(sum.initBearingDms, 48),
        closingBearingCheckDeg: sum.closingBearingCheckDeg,
        closingBearingDms: _readUtf8(sum.closingBearingDms, 48),
        bearingClosureErrDeg: sum.bearingClosureErrDeg,
        totalDistance: sum.totalDistance,
        sumDeltaE: sum.sumDeltaE,
        sumDeltaN: sum.sumDeltaN,
        sumAbsDeltaE: sum.sumAbsDeltaE,
        sumAbsDeltaN: sum.sumAbsDeltaN,
        sumCorrERaw: sum.sumCorrERaw,
        sumCorrNRaw: sum.sumCorrNRaw,
        sumAdjDeltaERaw: sum.sumAdjDeltaERaw,
        sumAdjDeltaNRaw: sum.sumAdjDeltaNRaw,
        sumDispAdjDeltaE: sum.sumDispAdjDeltaE,
        sumDispAdjDeltaN: sum.sumDispAdjDeltaN,
        totalRoundingAdjE: sum.totalRoundingAdjE,
        totalRoundingAdjN: sum.totalRoundingAdjN,
        linearMisclosure: sum.linearMisclosure,
        isExactClosure: sum.isExactClosure == 1,
        relativePrecisionDenom: sum.relativePrecisionDenom,
        closingEastingRaw: sum.closingEastingRaw,
        closingNorthingRaw: sum.closingNorthingRaw,
        dispClosingEasting: sum.dispClosingEasting,
        dispClosingNorthing: sum.dispClosingNorthing,
        coordClosureErrE: sum.coordClosureErrE,
        coordClosureErrN: sum.coordClosureErrN,
        sumAreaEN: sum.sumAreaEN,
        sumAreaNE: sum.sumAreaNE,
        signedDoubleArea: sum.signedDoubleArea,
        areaSqM: sum.areaSqM,
        areaHectares: sum.areaHectares,
        detectedClockwise: sum.detectedClockwise == 1,
        stations: stationResults,
      );
    } finally {
      calloc.free(cfgPtr);
      calloc.free(inPtr);
      calloc.free(outStnPtr);
      calloc.free(outSumPtr);
    }
  }
}