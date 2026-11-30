import 'package:flutter/material.dart';

import 'ffi_bridge.dart';
import 'models.dart';

class StepByStepCalculationPage extends StatelessWidget {
  final TraverseComputationResult result;
  final TraverseFfiEngine engine;

  const StepByStepCalculationPage({
    super.key,
    required this.result,
    required this.engine,
  });

  String _f(double v, [int? decimals]) =>
      v.toStringAsFixed(decimals ?? result.decimalPlaces);

  String _fs(double v, [int? decimals]) {
    final d = decimals ?? result.decimalPlaces;
    return v >= 0 ? '+${v.toStringAsFixed(d)}' : v.toStringAsFixed(d);
  }

  String _dms(double deg, {bool wrap = false}) => engine.formatDms(
        deg,
        wrap360: wrap,
        deflection: !wrap && result.angleType == AngleType.deflection,
      );

  Widget _stepCard(int num, String title, List<String> lines) {
    return Card(
      margin: const EdgeInsets.only(bottom: 12),
      elevation: 1,
      child: Padding(
        padding: const EdgeInsets.all(14),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Text(
              '$num. $title',
              style: const TextStyle(
                fontSize: 15,
                fontWeight: FontWeight.bold,
                color: Color(0xFF0D47A1),
              ),
            ),
            const Divider(height: 14),
            ...lines.map(
              (l) => Padding(
                padding: const EdgeInsets.symmetric(vertical: 2),
                child: SelectableText(
                  l,
                  style: const TextStyle(
                    fontFamily: 'Consolas',
                    fontSize: 12.5,
                    height: 1.35,
                  ),
                ),
              ),
            ),
          ],
        ),
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    final stns = result.stations;
    final n = stns.length;
    final p = result.decimalPlaces;
    final isBowditch = result.adjustmentMethod == AdjustmentMethod.bowditch;

    final obsTerms = stns.map((s) => '${s.stationName}: ${_dms(s.obsAngleDeg)}').join(' + ');
    final step1 = [
      'Observed Angles: $obsTerms',
      'Σ Observed Angles = ${_dms(result.sumObsAnglesDeg)} (${_f(result.sumObsAnglesDeg, 6)}°)',
    ];

    final theoFormula = switch (result.angleType) {
      AngleType.interior => '(N - 2) × 180° = ($n - 2) × 180° = ${_f(result.theoreticalAngleSumDeg, 2)}°',
      AngleType.exterior => '(N + 2) × 180° = ($n + 2) × 180° = ${_f(result.theoreticalAngleSumDeg, 2)}°',
      AngleType.deflection => result.traverseDirection == TraverseDirection.clockwise
          ? '+360° 00\' 00.00" (Clockwise)'
          : '-360° 00\' 00.00" (Anticlockwise)',
    };
    final step2 = [
      'Theoretical Sum = $theoFormula',
      'Angular Misclosure (e_α) = ${_dms(result.sumObsAnglesDeg)} - ${_dms(result.theoreticalAngleSumDeg)}',
      'e_α = ${_dms(result.angularMisclosureDeg)} (${_fs(result.angularMisclosureSec, 2)}")',
    ];

    final step3 = [
      'c_α = -e_α / N = -(${_fs(result.angularMisclosureSec, 2)}") / $n = ${_fs(-result.angularMisclosureSec / n, 3)}" per station',
      'c_α (DMS) = ${_dms(result.angleCorrectionPerStnDeg)}',
    ];

    final step4 = [
      for (final s in stns)
        '${s.stationName.padRight(8)}: ${_dms(s.obsAngleDeg)} + (${_dms(s.angleCorrectionDeg)}) = ${s.corrAngleDms}',
      'Check Σ Corrected Angles = ${_dms(result.sumCorrAnglesDeg)} (Exact Theoretical = ${_dms(result.theoreticalAngleSumDeg)})',
    ];

    final step5 = [
      'Line ${stns.first.lineName}: β₁ = ${result.initBearingDms} (${_f(result.initBearingDeg, 6)}°)',
    ];

    final step6 = <String>[];
    for (int i = 1; i < n; i++) {
      final prev = stns[i - 1];
      final cur = stns[i];
      if (result.angleType == AngleType.deflection) {
        step6.add(
          'Line ${cur.lineName.padRight(10)}: ${prev.bearingDms} + (${cur.corrAngleDms}) → ${cur.bearingDms}',
        );
      } else {
        final op = result.obsDirection == ObsDirection.clockwise ? '+' : '-';
        step6.add(
          'Line ${cur.lineName.padRight(10)}: (${prev.bearingDms} + 180°) $op ${cur.corrAngleDms} → ${cur.bearingDms}',
        );
      }
    }
    step6.add(
      'Bearing Closure Check (${stns.first.lineName}): ${result.closingBearingDms} (Error = ${_f(result.bearingClosureErrDeg * 3600.0, 4)}")',
    );

    final step7 = [
      for (final s in stns)
        'Line ${s.lineName.padRight(10)}: ΔN = ${_f(s.distance)} × cos(${s.bearingDms}) = ${_fs(s.deltaNRaw, 6)} m (disp: ${_fs(s.deltaNRaw)} m)',
    ];

    final step8 = [
      for (final s in stns)
        'Line ${s.lineName.padRight(10)}: ΔE = ${_f(s.distance)} × sin(${s.bearingDms}) = ${_fs(s.deltaERaw, 6)} m (disp: ${_fs(s.deltaERaw)} m)',
    ];

    final step9 = [
      'ΣΔN = ${_fs(result.sumDeltaN, 6)} m  |  Σ|ΔN| = ${_f(result.sumAbsDeltaN, 6)} m',
    ];

    final step10 = [
      'ΣΔE = ${_fs(result.sumDeltaE, 6)} m  |  Σ|ΔE| = ${_f(result.sumAbsDeltaE, 6)} m',
      'Σd (Total Perimeter) = ${_f(result.totalDistance)} m',
    ];

    final step11 = [
      'e_L = √((ΣΔE)² + (ΣΔN)²) = √((${_fs(result.sumDeltaE, 6)})² + (${_fs(result.sumDeltaN, 6)})²) = ${_f(result.linearMisclosure, 6)} m',
    ];

    final step12 = [
      result.isExactClosure
          ? 'Relative Precision = Exact Closure (e_L = 0.000000 m)'
          : 'Relative Precision = 1 : (Σd / e_L) = 1 : (${_f(result.totalDistance)} / ${_f(result.linearMisclosure, 6)}) = 1 : ${result.relativePrecisionDenom.toStringAsFixed(0)}',
    ];

    final step13 = <String>[
      'Method: ${isBowditch ? "Bowditch (Compass) Rule" : "Transit Rule"}',
    ];
    for (final s in stns) {
      if (isBowditch) {
        step13.add(
          'Line ${s.lineName.padRight(8)}: '
          'C(ΔE) = -(${_fs(result.sumDeltaE, 6)}) × (${_f(s.distance)} / ${_f(result.totalDistance)}) = ${_fs(s.corrERaw, 6)} m | '
          'C(ΔN) = -(${_fs(result.sumDeltaN, 6)}) × (${_f(s.distance)} / ${_f(result.totalDistance)}) = ${_fs(s.corrNRaw, 6)} m',
        );
      } else {
        step13.add(
          'Line ${s.lineName.padRight(8)}: '
          'C(ΔE) = -(${_fs(result.sumDeltaE, 6)}) × (${_f(s.deltaERaw.abs(), 6)} / ${_f(result.sumAbsDeltaE, 6)}) = ${_fs(s.corrERaw, 6)} m | '
          'C(ΔN) = -(${_fs(result.sumDeltaN, 6)}) × (${_f(s.deltaNRaw.abs(), 6)} / ${_f(result.sumAbsDeltaN, 6)}) = ${_fs(s.corrNRaw, 6)} m',
        );
      }
    }
    step13.add(
      'Check: ΣC(ΔE) = ${_fs(result.sumCorrERaw, 6)} m  |  ΣC(ΔN) = ${_fs(result.sumCorrNRaw, 6)} m',
    );

    final step14 = [
      for (final s in stns)
        'Line ${s.lineName.padRight(8)}: '
        'Unrounded = ${_fs(s.deltaNRaw, 6)} + (${_fs(s.corrNRaw, 6)}) = ${_fs(s.adjDeltaNRaw, 6)} m | '
        'Round Bal. = ${_fs(s.roundingAdjN, p)} m → Displayed = ${_fs(s.dispAdjDeltaN, p)} m',
      'Σ Corrected ΔN (Unrounded) = ${_fs(result.sumAdjDeltaNRaw, 6)} m',
      'Σ Rounding Balance (ΔN)    = ${_fs(result.totalRoundingAdjN, p)} m',
      'Σ Corrected ΔN (Displayed) = ${_f(result.sumDispAdjDeltaN, p)} m  [EXACT CLOSURE]',
    ];

    final step15 = [
      for (final s in stns)
        'Line ${s.lineName.padRight(8)}: '
        'Unrounded = ${_fs(s.deltaERaw, 6)} + (${_fs(s.corrERaw, 6)}) = ${_fs(s.adjDeltaERaw, 6)} m | '
        'Round Bal. = ${_fs(s.roundingAdjE, p)} m → Displayed = ${_fs(s.dispAdjDeltaE, p)} m',
      'Σ Corrected ΔE (Unrounded) = ${_fs(result.sumAdjDeltaERaw, 6)} m',
      'Σ Rounding Balance (ΔE)    = ${_fs(result.totalRoundingAdjE, p)} m',
      'Σ Corrected ΔE (Displayed) = ${_f(result.sumDispAdjDeltaE, p)} m  [EXACT CLOSURE]',
    ];

    final step16 = <String>[
      'Start ${stns.first.stationName}: E = ${_f(stns.first.dispEasting)}, N = ${_f(stns.first.dispNorthing)}'
          '${stns.first.elevation != null ? ", Z = ${_f(stns.first.elevation!)}" : ""}',
    ];
    for (int i = 0; i < n; i++) {
      final cur = stns[i];
      final nextName = stns[(i + 1) % n].stationName;
      step16.add(
        '${cur.stationName} → ${nextName.padRight(6)}: '
        'E = ${_f(cur.dispEasting)} + (${_fs(cur.dispAdjDeltaE)}) = ${_f(cur.dispNextEasting)} | '
        'N = ${_f(cur.dispNorthing)} + (${_fs(cur.dispAdjDeltaN)}) = ${_f(cur.dispNextNorthing)}',
      );
    }

    final step17 = [
      'Initial ${stns.first.stationName} : E = ${_f(stns.first.dispEasting)} m, N = ${_f(stns.first.dispNorthing)} m',
      'Closing ${stns.first.stationName} : E = ${_f(result.dispClosingEasting)} m, N = ${_f(result.dispClosingNorthing)} m',
      'Closure Error : ΔE_close = ${_f(result.coordClosureErrE)} m, ΔN_close = ${_f(result.coordClosureErrN)} m',
      'Internal Raw Closure: E = ${_f(result.closingEastingRaw, 6)} m, N = ${_f(result.closingNorthingRaw, 6)} m',
    ];

    final step18 = <String>[
      for (int i = 0; i < n; i++)
        'Edge ${stns[i].lineName.padRight(8)}: '
        'E_${stns[i].stationName}×N_${stns[(i + 1) % n].stationName} = ${_f(stns[i].areaTermEN, 4)} | '
        'N_${stns[i].stationName}×E_${stns[(i + 1) % n].stationName} = ${_f(stns[i].areaTermNE, 4)} | '
        'Diff = ${_fs(stns[i].areaTermEN - stns[i].areaTermNE, 4)}',
      'Σ(E_i × N_{i+1}) = ${_f(result.sumAreaEN, 4)}',
      'Σ(N_i × E_{i+1}) = ${_f(result.sumAreaNE, 4)}',
      '2A_signed = ${_f(result.sumAreaEN, 4)} - ${_f(result.sumAreaNE, 4)} = ${_fs(result.signedDoubleArea, 4)} m²',
      'Area = 1/2 × |${_fs(result.signedDoubleArea, 4)}| = ${_f(result.areaSqM, 4)} m²',
      'Area (Hectares) = ${_f(result.areaSqM, 4)} / 10000 = ${_f(result.areaHectares, 6)} ha',
    ];

    return ListView(
      padding: const EdgeInsets.all(16),
      children: [
        _stepCard(1, 'Angular Sum', step1),
        _stepCard(2, 'Angular Misclosure', step2),
        _stepCard(3, 'Angular Correction', step3),
        _stepCard(4, 'Corrected Angles', step4),
        _stepCard(5, 'Initial Bearing', step5),
        _stepCard(6, 'Remaining Bearings & Bearing Closure Check', step6),
        _stepCard(7, 'Latitude (ΔN = d × cos β)', step7),
        _stepCard(8, 'Departure (ΔE = d × sin β)', step8),
        _stepCard(9, 'Total Latitude', step9),
        _stepCard(10, 'Total Departure & Total Distance', step10),
        _stepCard(11, 'Linear Misclosure', step11),
        _stepCard(12, 'Relative Precision', step12),
        _stepCard(13, 'Bowditch / Transit Corrections', step13),
        _stepCard(14, 'Adjusted Latitude & Controlled Rounding Balance', step14),
        _stepCard(15, 'Adjusted Departure & Controlled Rounding Balance', step15),
        _stepCard(16, 'Consecutive Coordinates', step16),
        _stepCard(17, 'Final Closure', step17),
        _stepCard(18, 'Area Calculation (Coordinate Method)', step18),
      ],
    );
  }
}