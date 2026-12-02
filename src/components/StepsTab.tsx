import React from 'react';
import { ScrollView, StyleSheet, Text, View } from 'react-native';
import { formatDms } from '../engine/traverseEngine';
import { TraverseComputationResult } from '../types/traverse';
import { Card, CardContent, CardHeader, CardTitle, Separator } from './ui/primitives';
import { ShadcnTheme } from './ui/theme';

export function StepsTab({
  theme,
  result,
}: {
  theme: ShadcnTheme;
  result: TraverseComputationResult;
}) {
  const stns = result.stations;
  const n = stns.length;
  const p = result.decimalPlaces;
  const u = result.distanceUnit;
  const isBowditch = result.adjustmentMethod === 'bowditch';
  const isDefl = result.angleType === 'deflection';
  const isAdv = result.versionUsed === 'advanced';

  const f = (v: number, dec = p) => v.toFixed(dec);
  const fs = (v: number, dec = p) => (v >= 0 ? `+${v.toFixed(dec)}` : v.toFixed(dec));
  const dms = (deg: number, wrap = false) => formatDms(deg, wrap, !wrap && isDefl);

  const step1 = [
    `Observed Angles: ${stns.map(s => `${s.stationName}: ${s.obsAngleDms}`).join(' + ')}`,
    `Σ Observed Angles = ${result.sumObsDms} (${f(result.sumObsAnglesDeg, 6)}°)`,
  ];

  const theoFormula =
    result.angleType === 'interior'
      ? `(N - 2) × 180° = (${n} - 2) × 180° = ${f(result.theoreticalAngleSumDeg, 2)}°`
      : result.angleType === 'exterior'
      ? `(N + 2) × 180° = (${n} + 2) × 180° = ${f(result.theoreticalAngleSumDeg, 2)}°`
      : result.angleType === 'deflection'
      ? result.traverseDirection === 'clockwise'
        ? '+360° 00\' 00.00" (Clockwise)'
        : '-360° 00\' 00.00" (Anticlockwise)'
      : 'Direct Bearing / Azimuth (no polygon sum constraint)';

  const step2 = isAdv
    ? [
        `Theoretical Sum = ${theoFormula}`,
        `Misclosure (Theoretical − Observed) = ${result.theoreticalSumDms} − ${result.sumObsDms} = ${result.misclosureDms} (${fs(result.theoreticalMinusObservedSec, 2)}")`,
        `Allowable Tolerance = ±${result.allowableMisclosureSec.toFixed(2)}" → ${result.angularPass ? 'PASS' : 'FAIL'}`,
      ]
    : [
        `Theoretical Sum = ${theoFormula}`,
        `Angular Misclosure (e_α) = ${dms(result.sumObsAnglesDeg)} - ${dms(result.theoreticalAngleSumDeg)}`,
        `e_α = ${dms(result.angularMisclosureDeg)} (${fs(result.angularMisclosureSec, 2)}")`,
      ];

  const step3 = isAdv
    ? [
        `(a) Exact equal correction = (${fs(result.theoreticalMinusObservedSec, 2)}") / ${n} = ${fs(result.exactCorrPerAngleSec, 3)}" per angle`,
        `(b) Whole-second distributed corrections = [${result.wholeCorrDistribution.map(w => (w >= 0 ? `+${w}"` : `${w}"`)).join(', ')}]`,
      ]
    : [
        `c_α = -e_α / N = -(${fs(result.angularMisclosureSec, 2)}") / ${n} = ${fs(-result.angularMisclosureSec / n, 3)}" per station`,
        `c_α (DMS) = ${dms(result.angleCorrectionPerStnDeg)}`,
      ];

  const step4 = [
    ...stns.map(s =>
      isAdv
        ? `${s.stationName.padEnd(6)}: Obs ${s.obsAngleDms} | Exact: ${s.corrAngleExactDms} (${fs(s.exactAngleCorrSec, 2)}") | Whole: ${s.corrAngleWholeDms} (${s.wholeAngleCorrSec >= 0 ? '+' : ''}${s.wholeAngleCorrSec}")`
        : `${s.stationName.padEnd(6)}: ${dms(s.obsAngleDeg)} + (${dms(s.angleCorrectionDeg)}) = ${s.corrAngleDms}`,
    ),
    isAdv
      ? `Sum (Exact) = ${result.sumCorrExactDms} | Sum (Whole-Second) = ${result.sumCorrWholeDms} | Theoretical = ${result.theoreticalSumDms}`
      : `Check Σ Corrected Angles = ${dms(result.sumCorrAnglesDeg)} (Exact Theoretical = ${dms(result.theoreticalAngleSumDeg)})`,
  ];

  const step5 = [`Line ${stns[0].lineName}: β₁ = ${result.initBearingDms} (${f(result.initBearingDeg, 6)}°)`];

  const step6: string[] = [];
  for (let i = 1; i < n; i++) {
    const prev = stns[i - 1];
    const cur = stns[i];
    if (result.angleType === 'bearing' || result.angleType === 'azimuth') {
      step6.push(`Line ${cur.lineName.padEnd(8)}: Direct Bearing → ${cur.bearingDms}`);
    } else if (isDefl) {
      step6.push(`Line ${cur.lineName.padEnd(8)}: ${prev.bearingDms} + (${cur.corrAngleDms}) → ${cur.bearingDms}`);
    } else {
      const op = result.obsDirection === 'clockwise' ? '+' : '-';
      step6.push(`Line ${cur.lineName.padEnd(8)}: (${prev.bearingDms} + 180°) ${op} ${cur.corrAngleDms} → ${cur.bearingDms}`);
    }
  }
  step6.push(
    `Bearing Closure Check (${stns[0].lineName}): ${result.closingBearingDms} (Error = ${f(result.bearingClosureErrDeg * 3600.0, 4)}")`,
  );

  const step7 = stns.map(
    s => `Line ${s.lineName.padEnd(8)}: ΔN = ${f(s.distance)} × cos(${s.bearingDms}) = ${fs(s.deltaNRaw, 6)} ${u} (disp: ${fs(s.deltaNRaw)} ${u})`,
  );
  const step8 = stns.map(
    s => `Line ${s.lineName.padEnd(8)}: ΔE = ${f(s.distance)} × sin(${s.bearingDms}) = ${fs(s.deltaERaw, 6)} ${u} (disp: ${fs(s.deltaERaw)} ${u})`,
  );
  const step9 = [`ΣΔN = ${fs(result.sumDeltaN, 6)} ${u}  |  Σ|ΔN| = ${f(result.sumAbsDeltaN, 6)} ${u}`];
  const step10 = [
    `ΣΔE = ${fs(result.sumDeltaE, 6)} ${u}  |  Σ|ΔE| = ${f(result.sumAbsDeltaE, 6)} ${u}`,
    `Σd (Total Perimeter) = ${f(result.totalDistance)} ${u}`,
  ];
  const step11 = [
    `e_L = √((ΣΔE)² + (ΣΔN)²) = √((${fs(result.sumDeltaE, 6)})² + (${fs(result.sumDeltaN, 6)})²) = ${f(result.linearMisclosure, 6)} ${u}`,
    `Closing Line: Distance = ${f(result.closingLineDistance, 4)} ${u} | Bearing = ${result.closingLineBearingDms}`,
  ];
  const step12 = [
    result.isExactClosure
      ? `Relative Precision = Exact Closure (e_L = 0.000000 ${u})`
      : result.relativePrecisionDenom > 0
      ? `Relative Precision = 1 : (Σd / e_L) = 1 : (${f(result.totalDistance)} / ${f(result.linearMisclosure, 6)}) = 1 : ${result.relativePrecisionDenom.toFixed(0)}`
      : 'Open Traverse (no loop precision ratio)',
  ];

  const step13 = [
    `Method: ${isBowditch ? 'Bowditch (Compass) Rule' : 'Transit Rule'}`,
    ...stns.map(s =>
      isBowditch
        ? `Line ${s.lineName.padEnd(8)}: C(ΔE) = -(${fs(result.sumDeltaE, 6)}) × (${f(s.distance)} / ${f(result.totalDistance)}) = ${fs(s.corrERaw, 6)} ${u} | C(ΔN) = -(${fs(result.sumDeltaN, 6)}) × (${f(s.distance)} / ${f(result.totalDistance)}) = ${fs(s.corrNRaw, 6)} ${u}`
        : `Line ${s.lineName.padEnd(8)}: C(ΔE) = -(${fs(result.sumDeltaE, 6)}) × (${f(Math.abs(s.deltaERaw), 6)} / ${f(result.sumAbsDeltaE, 6)}) = ${fs(s.corrERaw, 6)} ${u} | C(ΔN) = -(${fs(result.sumDeltaN, 6)}) × (${f(Math.abs(s.deltaNRaw), 6)} / ${f(result.sumAbsDeltaN, 6)}) = ${fs(s.corrNRaw, 6)} ${u}`,
    ),
    `Check: ΣC(ΔE) = ${fs(result.sumCorrERaw, 6)} ${u}  |  ΣC(ΔN) = ${fs(result.sumCorrNRaw, 6)} ${u}`,
  ];

  const step14 = [
    ...stns.map(
      s =>
        `Line ${s.lineName.padEnd(8)}: Unrounded = ${fs(s.deltaNRaw, 6)} + (${fs(s.corrNRaw, 6)}) = ${fs(s.adjDeltaNRaw, 6)} ${u} | Round Bal. = ${fs(s.roundingAdjN)} ${u} → Disp = ${fs(s.dispAdjDeltaN)} ${u}`,
    ),
    `Σ Corrected ΔN (Unrounded) = ${fs(result.sumAdjDeltaNRaw, 6)} ${u}`,
    `Σ Rounding Balance (ΔN)    = ${fs(result.totalRoundingAdjN)} ${u}`,
    `Σ Corrected ΔN (Displayed) = ${f(result.sumDispAdjDeltaN)} ${u}`,
  ];

  const step15 = [
    ...stns.map(
      s =>
        `Line ${s.lineName.padEnd(8)}: Unrounded = ${fs(s.deltaERaw, 6)} + (${fs(s.corrERaw, 6)}) = ${fs(s.adjDeltaERaw, 6)} ${u} | Round Bal. = ${fs(s.roundingAdjE)} ${u} → Disp = ${fs(s.dispAdjDeltaE)} ${u}`,
    ),
    `Σ Corrected ΔE (Unrounded) = ${fs(result.sumAdjDeltaERaw, 6)} ${u}`,
    `Σ Rounding Balance (ΔE)    = ${fs(result.totalRoundingAdjE)} ${u}`,
    `Σ Corrected ΔE (Displayed) = ${f(result.sumDispAdjDeltaE)} ${u}`,
  ];

  const step16 = [
    `Start ${stns[0].stationName}: E = ${f(stns[0].dispEasting)}, N = ${f(stns[0].dispNorthing)}${
      stns[0].elevation !== null ? `, Z = ${f(stns[0].elevation)}` : ''
    }`,
    ...stns.map((cur, i) => {
      const nextName = result.traverseType === 'closed_loop' ? stns[(i + 1) % n].stationName : `Pt${i + 2}`;
      return `${cur.stationName} → ${nextName.padEnd(6)}: E = ${f(cur.dispEasting)} + (${fs(cur.dispAdjDeltaE)}) = ${f(cur.dispNextEasting)} | N = ${f(cur.dispNorthing)} + (${fs(cur.dispAdjDeltaN)}) = ${f(cur.dispNextNorthing)}`;
    }),
  ];

  const step17 = [
    `Initial ${stns[0].stationName} : E = ${f(stns[0].dispEasting)} ${u}, N = ${f(stns[0].dispNorthing)} ${u}`,
    `Closing ${result.traverseType === 'closed_loop' ? stns[0].stationName : 'END'} : E = ${f(result.dispClosingEasting)} ${u}, N = ${f(result.dispClosingNorthing)} ${u}`,
    `Closure Error : ΔE_close = ${f(result.coordClosureErrE)} ${u}, ΔN_close = ${f(result.coordClosureErrN)} ${u}`,
    `Internal Raw Closure: E = ${f(result.closingEastingRaw, 6)} ${u}, N = ${f(result.closingNorthingRaw, 6)} ${u}`,
  ];

  const au = u === 'm' ? 'm²' : 'sq ft';
  const lau = u === 'm' ? 'ha' : 'acres';
  const div = u === 'm' ? 10000 : 43560;
  const step18 = [
    ...stns.map((s, i) => {
      const nxt = stns[(i + 1) % n].stationName;
      return `Edge ${s.lineName.padEnd(8)}: E_${s.stationName}×N_${nxt} = ${f(s.areaTermEN, 4)} | N_${s.stationName}×E_${nxt} = ${f(s.areaTermNE, 4)} | Diff = ${fs(s.areaTermEN - s.areaTermNE, 4)}`;
    }),
    `Σ(E_i × N_{i+1}) = ${f(result.sumAreaEN, 4)}`,
    `Σ(N_i × E_{i+1}) = ${f(result.sumAreaNE, 4)}`,
    `2A_signed = ${f(result.sumAreaEN, 4)} - ${f(result.sumAreaNE, 4)} = ${fs(result.signedDoubleArea, 4)} ${au}`,
    `Area = 1/2 × |${fs(result.signedDoubleArea, 4)}| = ${f(result.areaSqM, 4)} ${au}`,
    `Area (${lau}) = ${f(result.areaSqM, 4)} / ${div} = ${f(result.areaHectares, 6)} ${lau}`,
  ];

  const allSteps: Array<[number, string, string[]]> = [
    [1, 'Angular Sum', step1],
    [2, 'Angular Misclosure', step2],
    [3, 'Angular Correction', step3],
    [4, 'Corrected Angles', step4],
    [5, 'Initial Bearing', step5],
    [6, 'Remaining Bearings & Bearing Closure Check', step6],
    [7, 'Latitude (ΔN = d × cos β)', step7],
    [8, 'Departure (ΔE = d × sin β)', step8],
    [9, 'Total Latitude', step9],
    [10, 'Total Departure & Total Distance', step10],
    [11, 'Linear Misclosure & Closing Line', step11],
    [12, 'Relative Precision', step12],
    [13, 'Bowditch / Transit Corrections', step13],
    [14, 'Adjusted Latitude & Controlled Rounding Balance', step14],
    [15, 'Adjusted Departure & Controlled Rounding Balance', step15],
    [16, 'Consecutive Coordinates', step16],
    [17, 'Final Closure', step17],
    [18, 'Area Calculation (Coordinate Method)', step18],
  ];

  return (
    <ScrollView contentContainerStyle={styles.wrap}>
      {allSteps.map(([num, title, lines]) => (
        <Card key={num} theme={theme}>
          <CardHeader>
            <CardTitle theme={theme}>
              {num}. {title}
            </CardTitle>
          </CardHeader>
          <Separator theme={theme} />
          <CardContent>
            {lines.map((line, li) => (
              <Text key={li} selectable style={[styles.monoLine, { color: theme.foreground }]}>
                {line}
              </Text>
            ))}
          </CardContent>
        </Card>
      ))}
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  wrap: {
    padding: 12,
    paddingBottom: 24,
  },
  monoLine: {
    fontFamily: 'monospace',
    fontSize: 12.2,
    lineHeight: 18,
  },
});
