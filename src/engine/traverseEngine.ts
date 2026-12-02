import {
  AdjustmentMethod,
  AngleInputMode,
  AngleType,
  AppVersion,
  DistanceUnit,
  ObsDirection,
  SelfCheckItem,
  StationComputationResult,
  StationInputModel,
  TraverseComputationResult,
  TraverseProjectModel,
  TraverseType,
} from '../types/traverse';

const DEG_TO_RAD = Math.PI / 180.0;

export function normalizeBearing(deg: number): number {
  let r = deg % 360.0;
  if (r < 0.0) {
    r += 360.0;
  }
  if (r >= 360.0 || Math.abs(r - 360.0) < 1e-12) {
    r = 0.0;
  }
  return r;
}

export function shortestAngularDiff(a: number, b: number): number {
  let diff = normalizeBearing(a) - normalizeBearing(b);
  if (diff > 180.0) {
    diff -= 360.0;
  }
  if (diff < -180.0) {
    diff += 360.0;
  }
  return diff;
}

export function decomposeDms(
  decimalDeg: number,
  wrap360: boolean,
): { sign: number; d: number; m: number; s: number } {
  let sign = 1;
  let val = decimalDeg;
  if (wrap360) {
    val = normalizeBearing(val);
  } else if (val < 0.0) {
    sign = -1;
    val = -val;
  }

  let totalCentisec = Math.round(val * 360000.0);
  if (wrap360) {
    const FULL_CIRCLE_CS = 360 * 360000;
    totalCentisec = ((totalCentisec % FULL_CIRCLE_CS) + FULL_CIRCLE_CS) % FULL_CIRCLE_CS;
  }

  const d = Math.floor(totalCentisec / 360000);
  const rem = totalCentisec % 360000;
  const m = Math.floor(rem / 6000);
  const s = (rem % 6000) / 100.0;
  return { sign, d, m, s };
}

export function formatDms(
  decimalDeg: number,
  wrap360 = false,
  deflectionMode = false,
): string {
  const { sign, d, m, s } = decomposeDms(decimalDeg, wrap360);
  const mm = String(m).padStart(2, '0');
  const ss = s.toFixed(2).padStart(5, '0');
  if (deflectionMode) {
    const dirTag = sign >= 0 ? ' R' : ' L';
    return `${d}\u00B0 ${mm}' ${ss}"${dirTag}`;
  }
  if (wrap360) {
    return `${String(d).padStart(3, '0')}\u00B0 ${mm}' ${ss}"`;
  }
  const prefix = sign < 0 ? '-' : '';
  return `${prefix}${d}\u00B0 ${mm}' ${ss}"`;
}

export function formatDmsWhole(
  decimalDeg: number,
  wrap360 = false,
  deflectionMode = false,
): string {
  let sign = 1;
  let val = decimalDeg;
  if (wrap360) {
    val = normalizeBearing(val);
  } else if (val < 0.0) {
    sign = -1;
    val = -val;
  }
  let totalSec = Math.round(val * 3600.0);
  if (wrap360) {
    const FULL = 360 * 3600;
    totalSec = ((totalSec % FULL) + FULL) % FULL;
  }
  const d = Math.floor(totalSec / 3600);
  const rem = totalSec % 3600;
  const m = Math.floor(rem / 60);
  const s = rem % 60;
  const mm = String(m).padStart(2, '0');
  const ss = String(s).padStart(2, '0');
  if (deflectionMode) {
    const dirTag = sign >= 0 ? ' R' : ' L';
    return `${d}\u00B0 ${mm}' ${ss}"${dirTag}`;
  }
  if (wrap360) {
    return `${String(d).padStart(3, '0')}\u00B0 ${mm}' ${ss}"`;
  }
  const prefix = sign < 0 ? '-' : '';
  return `${prefix}${d}\u00B0 ${mm}' ${ss}"`;
}

export function formatQuadrantalBearing(wcbDeg: number): string {
  const b = normalizeBearing(wcbDeg);
  let ns = 'N';
  let ew = 'E';
  let ang = b;
  if (b < 90.0) {
    ns = 'N';
    ew = 'E';
    ang = b;
  } else if (b < 180.0) {
    ns = 'S';
    ew = 'E';
    ang = 180.0 - b;
  } else if (b < 270.0) {
    ns = 'S';
    ew = 'W';
    ang = b - 180.0;
  } else {
    ns = 'N';
    ew = 'W';
    ang = 360.0 - b;
  }
  const { d, m, s } = decomposeDms(ang, false);
  return `${ns} ${String(d).padStart(2, '0')}\u00B0 ${String(m).padStart(2, '0')}' ${s.toFixed(2).padStart(5, '0')}" ${ew}`;
}

export function parseFlexibleAngleText(raw: string): number {
  const s = raw.trim();
  if (!s) {
    throw new Error('Angle input is empty.');
  }
  const upper = s.toUpperCase();
  if (
    (upper.startsWith('N') || upper.startsWith('S')) &&
    (upper.endsWith('E') || upper.endsWith('W')) &&
    upper.length >= 3
  ) {
    const ns = upper[0];
    const ew = upper[upper.length - 1];
    const inner = s.slice(1, -1).trim();
    const innerDeg = Math.abs(parseNumericOrDms(inner));
    if (innerDeg > 90.0 + 1e-9) {
      throw new Error('Quadrantal bearing angle must be between 0° and 90°.');
    }
    let wcb = innerDeg;
    if (ns === 'S' && ew === 'E') wcb = 180.0 - innerDeg;
    else if (ns === 'S' && ew === 'W') wcb = 180.0 + innerDeg;
    else if (ns === 'N' && ew === 'W') wcb = 360.0 - innerDeg;
    return normalizeBearing(wcb);
  }
  return parseNumericOrDms(s);
}

function parseNumericOrDms(raw: string): number {
  const s = raw.trim();
  if (/^[+-]?(\d+(\.\d*)?|\.\d+)$/.test(s)) {
    const num = Number(s);
    if (Number.isFinite(num)) {
      return num;
    }
  }
  let sign = 1.0;
  let work = s;
  if (work.startsWith('-')) {
    sign = -1.0;
    work = work.slice(1).trim();
  } else if (work.startsWith('+')) {
    work = work.slice(1).trim();
  }
  const up = work.toUpperCase();
  if (up.endsWith('L')) {
    sign = -1.0;
    work = work.slice(0, -1).trim();
  } else if (up.endsWith('R')) {
    sign = 1.0;
    work = work.slice(0, -1).trim();
  }

  const cleaned = work.replace(/[°ºdD'’mM"”sS:,]/g, ' ');
  const parts = cleaned.split(/\s+/).filter(Boolean);
  if (parts.length === 0 || parts.length > 3) {
    throw new Error(`Could not parse angle '${raw}'. Use DMS (e.g. 97°39'25") or decimal degrees.`);
  }
  const d = Number(parts[0]);
  const m = parts.length >= 2 ? Number(parts[1]) : 0;
  const sec = parts.length === 3 ? Number(parts[2]) : 0;
  if (
    !Number.isFinite(d) ||
    !Number.isFinite(m) ||
    !Number.isFinite(sec) ||
    m < 0 ||
    m >= 60 ||
    sec < 0 ||
    sec >= 60
  ) {
    throw new Error(`Minutes (0-59) or seconds (0-<60) out of range in '${raw}'.`);
  }
  const mag = Math.abs(d) + m / 60.0 + sec / 3600.0;
  return (d < 0 ? -1.0 : sign) * mag;
}

export interface BearingConversionResult {
  wcbDeg: number;
  wcbDms: string;
  azimuthDms: string;
  quadrantal: string;
  decimalDeg: number;
  backBearingDms: string;
}

export function convertBearing(input: string): BearingConversionResult {
  const deg = parseFlexibleAngleText(input);
  const wcb = normalizeBearing(deg);
  return {
    wcbDeg: wcb,
    wcbDms: formatDms(wcb, true, false),
    azimuthDms: formatDms(wcb, true, false),
    quadrantal: formatQuadrantalBearing(wcb),
    decimalDeg: wcb,
    backBearingDms: formatDms(normalizeBearing(wcb + 180.0), true, false),
  };
}

export function distributeWholeSeconds(totalWholeSec: number, n: number): number[] {
  if (n <= 0) return [];
  const sign = totalWholeSec < 0 ? -1 : 1;
  const absTotal = Math.abs(Math.round(totalWholeSec));
  const base = Math.floor(absTotal / n);
  const rem = absTotal % n;
  return Array.from({ length: n }, (_, i) => sign * (base + (i < rem ? 1 : 0)));
}

function controlledBalanceRounding(
  rawValues: number[],
  distances: number[],
  decimals: number,
): { disp: number[]; roundingAdj: number[]; ticks: number[] } {
  const n = rawValues.length;
  const scale = Math.pow(10, decimals);
  const unit = 1.0 / scale;

  const disp = new Array<number>(n);
  const roundingAdj = new Array<number>(n).fill(0);
  const ticks = new Array<number>(n);
  const scaled = new Array<number>(n);

  let sumTicks = 0;
  for (let i = 0; i < n; i++) {
    scaled[i] = rawValues[i] * scale;
    ticks[i] = Math.round(scaled[i]);
    sumTicks += ticks[i];
  }

  if (sumTicks !== 0) {
    const order = Array.from({ length: n }, (_, i) => i);
    const step = sumTicks > 0 ? -1 : 1;
    let remaining = Math.abs(sumTicks);

    while (remaining > 0) {
      order.sort((a, b) => {
        const resA = ticks[a] - scaled[a];
        const resB = ticks[b] - scaled[b];
        if (Math.abs(resA - resB) > 1e-12) {
          return step < 0 ? resB - resA : resA - resB;
        }
        return distances[b] - distances[a];
      });

      const batch = Math.min(remaining, n);
      for (let k = 0; k < batch; k++) {
        const idx = order[k];
        ticks[idx] += step;
        roundingAdj[idx] += step * unit;
        remaining--;
      }
    }
  }

  for (let i = 0; i < n; i++) {
    disp[i] = ticks[i] / scale;
    if (Math.abs(disp[i]) < 0.5 * unit) disp[i] = 0.0;
    if (Math.abs(roundingAdj[i]) < 0.5 * unit) roundingAdj[i] = 0.0;
  }

  return { disp, roundingAdj, ticks };
}

function nextBearingFromAngle(
  prevBearing: number,
  angleDeg: number,
  angleType: AngleType,
  obsDirection: ObsDirection,
): number {
  if (angleType === 'deflection') {
    return normalizeBearing(prevBearing + angleDeg);
  }
  const backBearing = prevBearing + 180.0;
  if (obsDirection === 'clockwise') {
    return normalizeBearing(backBearing + angleDeg);
  }
  return normalizeBearing(backBearing - angleDeg);
}

function makeErrorResult(message: string, project: TraverseProjectModel, version: AppVersion): TraverseComputationResult {
  return {
    isValid: false,
    errorMessage: message,
    warningMessage: '',
    versionUsed: version,
    traverseType: project.traverseType,
    distanceUnit: project.distanceUnit,
    secondsPrecision: project.secondsPrecision,
    decimalPlaces: project.decimalPlaces,
    adjustmentMethod: project.adjustmentMethod,
    angleType: project.angleType,
    obsDirection: project.obsDirection,
    traverseDirection: project.traverseDirection,
    sumObsAnglesDeg: 0,
    sumObsDms: '',
    theoreticalAngleSumDeg: 0,
    theoreticalSumDms: '',
    angularMisclosureDeg: 0,
    angularMisclosureSec: 0,
    theoreticalMinusObservedDeg: 0,
    theoreticalMinusObservedSec: 0,
    misclosureDms: '',
    angleCorrectionPerStnDeg: 0,
    exactCorrPerAngleSec: 0,
    wholeCorrDistribution: [],
    sumCorrAnglesDeg: 0,
    sumCorrExactDms: '',
    sumCorrWholeDms: '',
    allowableMisclosureSec: 0,
    angularPass: false,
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
    closingLineDistance: 0,
    closingLineBearingDeg: 0,
    closingLineBearingDms: '',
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
    selfChecks: [{ label: 'Input Validation', status: 'fail', detail: message }],
    stations: [],
  };
}

export function computeTraverseForVersion(
  project: TraverseProjectModel,
  version: AppVersion,
): TraverseComputationResult {
  return version === 'classic'
    ? computeTraverseLegacy(project)
    : computeTraverseAdvanced(project);
}

/** Exact 1:1 port of commit 7831ffc C++17 traverse_core.cpp */
export function computeTraverseLegacy(project: TraverseProjectModel): TraverseComputationResult {
  const n = project.stations.length;
  if (n < 3) {
    return makeErrorResult('A closed traverse requires at least 3 stations.', project, 'classic');
  }
  if (project.decimalPlaces < 3 || project.decimalPlaces > 6) {
    return makeErrorResult('Display precision must be between 3 and 6 decimal places.', project, 'classic');
  }
  if (project.angleType === 'bearing' || project.angleType === 'azimuth') {
    return makeErrorResult(
      'Classic (7831ffc) mode supports Interior, Exterior, or Deflection angles. Switch to New / Advanced version for Bearing/Azimuth.',
      project,
      'classic',
    );
  }

  const parseIntStrict = (v: string): number | null => {
    const t = v.trim();
    if (!/^[+-]?\d+$/.test(t)) return null;
    return parseInt(t, 10);
  };
  const parseFloatStrict = (v: string): number | null => {
    const t = v.trim();
    if (!t) return null;
    const nVal = Number(t);
    return Number.isFinite(nVal) ? nVal : null;
  };

  const initBDeg = parseIntStrict(project.initBearingDeg);
  const initBMin = parseIntStrict(project.initBearingMin);
  const initBSec = parseFloatStrict(project.initBearingSec);
  if (initBDeg === null || initBMin === null || initBSec === null) {
    return makeErrorResult(
      'Initial Bearing Degrees, Minutes, and Seconds are required and must be valid numbers.',
      project,
      'classic',
    );
  }
  if (initBDeg < 0 || initBDeg >= 360 || initBMin < 0 || initBMin >= 60 || initBSec < 0 || initBSec >= 60) {
    return makeErrorResult(
      'Invalid initial bearing DMS (Degrees 0-359, Minutes 0-59, Seconds 0-<60).',
      project,
      'classic',
    );
  }

  const initEasting = parseFloatStrict(project.initEasting);
  const initNorthing = parseFloatStrict(project.initNorthing);
  if (initEasting === null || initNorthing === null) {
    return makeErrorResult('Initial Easting and Initial Northing are required numeric values.', project, 'classic');
  }

  let initElevation: number | null = null;
  if (project.initElevation.trim()) {
    initElevation = parseFloatStrict(project.initElevation);
    if (initElevation === null) {
      return makeErrorResult('Initial Elevation must be a valid number or left blank.', project, 'classic');
    }
  }

  const maxAllowSec = parseFloatStrict(project.maxAngularMisclosureSec) ?? 300.0;
  const minRelPrec = parseFloatStrict(project.minRelativePrecision) ?? 0.0;

  if (project.angleType === 'interior') {
    if (project.traverseDirection === 'clockwise' && project.obsDirection === 'clockwise') {
      return makeErrorResult(
        'Incorrect angle convention / traverse direction: For a Clockwise closed traverse, Interior angles are measured Anticlockwise from backsight to foresight (angles to the left). Change Observation Direction to Anticlockwise, or select Exterior angles / Anticlockwise traverse.',
        project,
        'classic',
      );
    }
    if (project.traverseDirection === 'anticlockwise' && project.obsDirection === 'anticlockwise') {
      return makeErrorResult(
        'Incorrect angle convention / traverse direction: For an Anticlockwise closed traverse, Interior angles are measured Clockwise from backsight to foresight (angles to the right). Change Observation Direction to Clockwise, or select Exterior angles / Clockwise traverse.',
        project,
        'classic',
      );
    }
  } else if (project.angleType === 'exterior') {
    if (project.traverseDirection === 'clockwise' && project.obsDirection === 'anticlockwise') {
      return makeErrorResult(
        'Incorrect angle convention / traverse direction: For a Clockwise closed traverse, Exterior angles are measured Clockwise from backsight to foresight (angles to the right).',
        project,
        'classic',
      );
    }
    if (project.traverseDirection === 'anticlockwise' && project.obsDirection === 'clockwise') {
      return makeErrorResult(
        'Incorrect angle convention / traverse direction: For an Anticlockwise closed traverse, Exterior angles are measured Anticlockwise from backsight to foresight (angles to the left).',
        project,
        'classic',
      );
    }
  }

  const stnNames: string[] = [];
  const seenNames = new Set<string>();
  const obsAngles: number[] = [];
  const distances: number[] = [];
  const elevations: Array<number | null> = [];
  const remarksList: string[] = [];

  for (let i = 0; i < n; i++) {
    const st = project.stations[i];
    const name = st.stationName.trim();
    if (!name) {
      return makeErrorResult(`Missing station name at row ${i + 1}.`, project, 'classic');
    }
    const key = name.toLowerCase();
    if (seenNames.has(key)) {
      return makeErrorResult(`Duplicate station name detected: '${name}'.`, project, 'classic');
    }
    seenNames.add(key);
    stnNames.push(name);

    const d = parseIntStrict(st.angleDeg);
    const m = parseIntStrict(st.angleMin);
    const sec = parseFloatStrict(st.angleSec);
    if (d === null || m === null || sec === null) {
      return makeErrorResult(
        `Missing or invalid non-numeric DMS entry at station row ${i + 1} (${name}).`,
        project,
        'classic',
      );
    }
    if (m < 0 || m >= 60 || sec < 0 || sec >= 60) {
      return makeErrorResult(
        `Invalid DMS minutes/seconds at station '${name}' (Minutes 0-59, Seconds 0-<60).`,
        project,
        'classic',
      );
    }

    if (project.angleType === 'deflection') {
      if (d < 0 || d >= 180) {
        return makeErrorResult(
          `Invalid deflection angle degrees at station '${name}' (must be 0 to 179).`,
          project,
          'classic',
        );
      }
      const mag = d + m / 60.0 + sec / 3600.0;
      obsAngles.push(st.deflectionDir >= 0 ? mag : -mag);
    } else {
      if (d < 0 || d >= 360) {
        return makeErrorResult(
          `Invalid horizontal angle degrees at station '${name}' (must be 0 to 359).`,
          project,
          'classic',
        );
      }
      const mag = d + m / 60.0 + sec / 3600.0;
      if (mag <= 0 || mag >= 360) {
        return makeErrorResult(
          `Horizontal angle at station '${name}' must be strictly between 0 deg and 360 deg.`,
          project,
          'classic',
        );
      }
      obsAngles.push(mag);
    }

    const dist = parseFloatStrict(st.distance);
    if (dist === null || dist <= 0) {
      return makeErrorResult(
        `Invalid or missing distance at station '${name}': distance must be strictly positive (> 0 m).`,
        project,
        'classic',
      );
    }
    distances.push(dist);

    if (st.elevation.trim()) {
      const el = parseFloatStrict(st.elevation);
      if (el === null) {
        return makeErrorResult(`Invalid non-numeric elevation at station row ${i + 1} (${name}).`, project, 'classic');
      }
      elevations.push(el);
    } else {
      elevations.push(null);
    }
    remarksList.push(st.remarks.trim());
  }

  const sumObs = obsAngles.reduce((acc, v) => acc + v, 0);
  const theoreticalSum =
    project.angleType === 'interior'
      ? (n - 2) * 180.0
      : project.angleType === 'exterior'
      ? (n + 2) * 180.0
      : project.traverseDirection === 'clockwise'
      ? 360.0
      : -360.0;

  const angularMisclosureDeg = sumObs - theoreticalSum;
  const angularMisclosureSec = angularMisclosureDeg * 3600.0;

  if (Math.abs(angularMisclosureSec) > maxAllowSec) {
    let msg = `Angular misclosure (${formatDms(angularMisclosureDeg, false, false)} = ${
      Math.round(angularMisclosureSec * 100) / 100
    }") exceeds allowable tolerance (${maxAllowSec}"). `;
    if (project.angleType === 'interior' && Math.abs(sumObs - (n + 2) * 180.0) < 5.0) {
      msg += 'Hint: Observed sum matches Exterior angles ((N+2)*180 deg).';
    } else if (project.angleType === 'exterior' && Math.abs(sumObs - (n - 2) * 180.0) < 5.0) {
      msg += 'Hint: Observed sum matches Interior angles ((N-2)*180 deg).';
    } else if (project.angleType === 'deflection' && Math.abs(sumObs + theoreticalSum) < 5.0) {
      msg += 'Hint: Observed deflection sum has opposite sign to selected traverse direction.';
    }
    return makeErrorResult(msg, project, 'classic');
  }

  const angleCorrPerStn = -angularMisclosureDeg / n;
  const corrAngles = obsAngles.map(a => a + angleCorrPerStn);
  const sumCorrAngles = corrAngles.reduce((acc, v) => acc + v, 0);

  const initBearing = normalizeBearing(initBDeg + initBMin / 60.0 + initBSec / 3600.0);
  const bearings = new Array<number>(n);
  bearings[0] = initBearing;
  for (let i = 1; i < n; i++) {
    bearings[i] = nextBearingFromAngle(bearings[i - 1], corrAngles[i], project.angleType, project.obsDirection);
  }
  const closingBearingCheck = nextBearingFromAngle(
    bearings[n - 1],
    corrAngles[0],
    project.angleType,
    project.obsDirection,
  );
  const bearingClosureErr = shortestAngularDiff(closingBearingCheck, initBearing);
  if (Math.abs(bearingClosureErr) > 1e-7) {
    return makeErrorResult(
      `Bearing closure check failed! Closing bearing computed as ${formatDms(closingBearingCheck, true, false)} vs Initial bearing ${formatDms(initBearing, true, false)} (error = ${bearingClosureErr} deg). Check angle convention.`,
      project,
      'classic',
    );
  }

  const deltaE: number[] = [];
  const deltaN: number[] = [];
  let totalDist = 0;
  let sumDe = 0;
  let sumDn = 0;
  let sumAbsDe = 0;
  let sumAbsDn = 0;
  for (let i = 0; i < n; i++) {
    const rad = bearings[i] * DEG_TO_RAD;
    const de = distances[i] * Math.sin(rad);
    const dn = distances[i] * Math.cos(rad);
    deltaE.push(de);
    deltaN.push(dn);
    totalDist += distances[i];
    sumDe += de;
    sumDn += dn;
    sumAbsDe += Math.abs(de);
    sumAbsDn += Math.abs(dn);
  }

  const linearMisclosure = Math.hypot(sumDe, sumDn);
  const exactClosure = linearMisclosure < 1e-12;
  const relPrecDenom = exactClosure ? 0 : totalDist / linearMisclosure;

  if (minRelPrec > 0 && !exactClosure && relPrecDenom < minRelPrec) {
    return makeErrorResult(
      `Linear misclosure (${linearMisclosure.toFixed(4)} m) fails minimum relative precision (1:${relPrecDenom.toFixed(0)} < 1:${minRelPrec.toFixed(0)}).`,
      project,
      'classic',
    );
  }

  const corrE = new Array<number>(n).fill(0);
  const corrN = new Array<number>(n).fill(0);
  if (project.adjustmentMethod === 'bowditch') {
    for (let i = 0; i < n; i++) {
      corrE[i] = -sumDe * (distances[i] / totalDist);
      corrN[i] = -sumDn * (distances[i] / totalDist);
    }
  } else {
    if (sumAbsDe <= 1e-12 || sumAbsDn <= 1e-12) {
      return makeErrorResult(
        'Transit Rule cannot be applied: sum of absolute departures or sum of absolute latitudes is zero (division by zero). Use Bowditch Rule.',
        project,
        'classic',
      );
    }
    for (let i = 0; i < n; i++) {
      corrE[i] = -sumDe * (Math.abs(deltaE[i]) / sumAbsDe);
      corrN[i] = -sumDn * (Math.abs(deltaN[i]) / sumAbsDn);
    }
  }

  const adjDeRaw = deltaE.map((de, i) => de + corrE[i]);
  const adjDnRaw = deltaN.map((dn, i) => dn + corrN[i]);
  const sumCorrE = corrE.reduce((a, b) => a + b, 0);
  const sumCorrN = corrN.reduce((a, b) => a + b, 0);
  const sumAdjDeRaw = adjDeRaw.reduce((a, b) => a + b, 0);
  const sumAdjDnRaw = adjDnRaw.reduce((a, b) => a + b, 0);

  const { disp: dispAdjDe, roundingAdj: roundAdjE, ticks: ticksDe } = controlledBalanceRounding(
    adjDeRaw,
    distances,
    project.decimalPlaces,
  );
  const { disp: dispAdjDn, roundingAdj: roundAdjN, ticks: ticksDn } = controlledBalanceRounding(
    adjDnRaw,
    distances,
    project.decimalPlaces,
  );

  const scale = Math.pow(10, project.decimalPlaces);
  const sumTicksE = ticksDe.reduce((a, b) => a + b, 0);
  const sumTicksN = ticksDn.reduce((a, b) => a + b, 0);
  const totalRoundE = roundAdjE.reduce((a, b) => a + b, 0);
  const totalRoundN = roundAdjN.reduce((a, b) => a + b, 0);

  const eRaw = new Array<number>(n + 1);
  const nRaw = new Array<number>(n + 1);
  const eTicks = new Array<number>(n + 1);
  const nTicks = new Array<number>(n + 1);
  const eDisp = new Array<number>(n + 1);
  const nDisp = new Array<number>(n + 1);

  eRaw[0] = initEasting;
  nRaw[0] = initNorthing;
  eTicks[0] = Math.round(initEasting * scale);
  nTicks[0] = Math.round(initNorthing * scale);
  eDisp[0] = eTicks[0] / scale;
  nDisp[0] = nTicks[0] / scale;

  for (let i = 0; i < n; i++) {
    eRaw[i + 1] = eRaw[i] + adjDeRaw[i];
    nRaw[i + 1] = nRaw[i] + adjDnRaw[i];
    eTicks[i + 1] = eTicks[i] + ticksDe[i];
    nTicks[i + 1] = nTicks[i] + ticksDn[i];
    eDisp[i + 1] = eTicks[i + 1] / scale;
    nDisp[i + 1] = nTicks[i + 1] / scale;
  }

  if (eTicks[n] !== eTicks[0] || nTicks[n] !== nTicks[0]) {
    return makeErrorResult('Coordinate closure verification failed at displayed precision.', project, 'classic');
  }

  let sumEn = 0;
  let sumNe = 0;
  const areaTerms: Array<[number, number]> = [];
  for (let i = 0; i < n; i++) {
    const next = (i + 1) % n;
    const ten = eRaw[i] * nRaw[next];
    const tne = nRaw[i] * eRaw[next];
    sumEn += ten;
    sumNe += tne;
    areaTerms.push([ten, tne]);
  }

  const signedDoubleArea = sumEn - sumNe;
  const areaSqM = 0.5 * Math.abs(signedDoubleArea);
  const areaHa = areaSqM / 10000.0;
  const detectedClockwise = signedDoubleArea < 0.0;

  if (areaSqM > 1e-6) {
    const expectedCw = project.traverseDirection === 'clockwise';
    if (detectedClockwise !== expectedCw) {
      return makeErrorResult(
        'Computed traverse polygon orientation contradicts selected traverse direction (Check clockwise/anticlockwise station ordering or angle convention).',
        project,
        'classic',
      );
    }
  }

  const isDefl = project.angleType === 'deflection';
  const exactCorrSec = angleCorrPerStn * 3600.0;
  const wholeDist = distributeWholeSeconds(Math.round(exactCorrSec * n), n);

  const stations: StationComputationResult[] = Array.from({ length: n }, (_, i) => {
    const next = (i + 1) % n;
    const elev = i === 0 && elevations[0] === null ? initElevation : elevations[i];
    return {
      index: i,
      stationName: stnNames[i],
      lineName: `${stnNames[i]}-${stnNames[next]}`,
      obsAngleDeg: obsAngles[i],
      obsAngleDms: formatDms(obsAngles[i], false, isDefl),
      angleCorrectionDeg: angleCorrPerStn,
      exactAngleCorrSec: exactCorrSec,
      wholeAngleCorrSec: wholeDist[i],
      corrAngleDeg: corrAngles[i],
      corrAngleDms: formatDms(corrAngles[i], false, isDefl),
      corrAngleExactDms: formatDms(corrAngles[i], false, isDefl),
      corrAngleWholeDms: formatDmsWhole(obsAngles[i] + wholeDist[i] / 3600.0, false, isDefl),
      bearingDeg: bearings[i],
      bearingDms: formatDms(bearings[i], true, false),
      distance: distances[i],
      deltaERaw: deltaE[i],
      deltaNRaw: deltaN[i],
      corrERaw: corrE[i],
      corrNRaw: corrN[i],
      adjDeltaERaw: adjDeRaw[i],
      adjDeltaNRaw: adjDnRaw[i],
      roundingAdjE: roundAdjE[i],
      roundingAdjN: roundAdjN[i],
      dispAdjDeltaE: dispAdjDe[i],
      dispAdjDeltaN: dispAdjDn[i],
      eastingRaw: eRaw[i],
      northingRaw: nRaw[i],
      dispEasting: eDisp[i],
      dispNorthing: nDisp[i],
      nextEastingRaw: eRaw[i + 1],
      nextNorthingRaw: nRaw[i + 1],
      dispNextEasting: eDisp[i + 1],
      dispNextNorthing: nDisp[i + 1],
      elevation: elev,
      areaTermEN: areaTerms[i][0],
      areaTermNE: areaTerms[i][1],
      remarks: remarksList[i],
    };
  });

  const warningMessage =
    !exactClosure && relPrecDenom < 2000.0
      ? `Advisory: Relative precision is 1:${relPrecDenom.toFixed(0)} (below 1:2000 tertiary traverse standard).`
      : '';

  const theoMinusObsDeg = theoreticalSum - sumObs;
  const theoMinusObsSec = theoMinusObsDeg * 3600.0;
  const closingLineBearingDeg = exactClosure ? 0 : normalizeBearing((Math.atan2(-sumDe, -sumDn) * 180) / Math.PI);

  return {
    isValid: true,
    errorMessage: '',
    warningMessage,
    versionUsed: 'classic',
    traverseType: 'closed_loop',
    distanceUnit: 'm',
    secondsPrecision: 'decimal',
    decimalPlaces: project.decimalPlaces,
    adjustmentMethod: project.adjustmentMethod,
    angleType: project.angleType,
    obsDirection: project.obsDirection,
    traverseDirection: project.traverseDirection,
    sumObsAnglesDeg: sumObs,
    sumObsDms: formatDms(sumObs, false, isDefl),
    theoreticalAngleSumDeg: theoreticalSum,
    theoreticalSumDms: formatDms(theoreticalSum, false, isDefl),
    angularMisclosureDeg,
    angularMisclosureSec,
    theoreticalMinusObservedDeg: theoMinusObsDeg,
    theoreticalMinusObservedSec: theoMinusObsSec,
    misclosureDms: formatDms(theoMinusObsDeg, false, false),
    angleCorrectionPerStnDeg: angleCorrPerStn,
    exactCorrPerAngleSec: exactCorrSec,
    wholeCorrDistribution: wholeDist,
    sumCorrAnglesDeg: sumCorrAngles,
    sumCorrExactDms: formatDms(sumCorrAngles, false, isDefl),
    sumCorrWholeDms: formatDmsWhole(sumCorrAngles, false, isDefl),
    allowableMisclosureSec: maxAllowSec,
    angularPass: Math.abs(angularMisclosureSec) <= maxAllowSec,
    initBearingDeg: initBearing,
    initBearingDms: formatDms(initBearing, true, false),
    closingBearingCheckDeg: closingBearingCheck,
    closingBearingDms: formatDms(closingBearingCheck, true, false),
    bearingClosureErrDeg: bearingClosureErr,
    totalDistance: totalDist,
    sumDeltaE: sumDe,
    sumDeltaN: sumDn,
    sumAbsDeltaE: sumAbsDe,
    sumAbsDeltaN: sumAbsDn,
    sumCorrERaw: sumCorrE,
    sumCorrNRaw: sumCorrN,
    sumAdjDeltaERaw: sumAdjDeRaw,
    sumAdjDeltaNRaw: sumAdjDnRaw,
    sumDispAdjDeltaE: sumTicksE / scale,
    sumDispAdjDeltaN: sumTicksN / scale,
    totalRoundingAdjE: totalRoundE,
    totalRoundingAdjN: totalRoundN,
    linearMisclosure,
    closingLineDistance: linearMisclosure,
    closingLineBearingDeg,
    closingLineBearingDms: formatDms(closingLineBearingDeg, true, false),
    isExactClosure: exactClosure,
    relativePrecisionDenom: relPrecDenom,
    closingEastingRaw: eRaw[n],
    closingNorthingRaw: nRaw[n],
    dispClosingEasting: eDisp[n],
    dispClosingNorthing: nDisp[n],
    coordClosureErrE: eDisp[n] - eDisp[0],
    coordClosureErrN: nDisp[n] - nDisp[0],
    sumAreaEN: sumEn,
    sumAreaNE: sumNe,
    signedDoubleArea,
    areaSqM,
    areaHectares: areaHa,
    detectedClockwise,
    selfChecks: buildSelfChecks(
      Math.abs(angularMisclosureSec) <= maxAllowSec,
      theoMinusObsSec,
      maxAllowSec,
      (sumCorrAngles - theoreticalSum) * 3600.0,
      linearMisclosure,
      exactClosure,
      relPrecDenom,
      2000.0,
      sumAdjDnRaw,
      sumAdjDeRaw,
      areaSqM,
      'closed_loop',
      'm',
      [],
    ),
    stations,
  };
}

function parseStationAngleAdvanced(
  st: StationInputModel,
  mode: AngleInputMode,
  angleType: AngleType,
  rowIdx: number,
  name: string,
): number {
  let rawVal: number;
  if (mode === 'decimal') {
    if (st.angleDecimal.trim()) {
      rawVal = parseFlexibleAngleText(st.angleDecimal);
    } else if (st.angleDeg.trim()) {
      rawVal = parseDmsTriplet(st, angleType, rowIdx, name);
    } else {
      throw new Error(`Missing angle at row ${rowIdx + 1} ('${name}'). Enter decimal degrees or switch to DMS.`);
    }
  } else {
    const dTrim = st.angleDeg.trim();
    if (/[°'"]|\s|^[NSns]/.test(dTrim)) {
      rawVal = parseFlexibleAngleText(dTrim);
    } else if (dTrim || st.angleMin.trim() || st.angleSec.trim()) {
      rawVal = parseDmsTriplet(st, angleType, rowIdx, name);
    } else if (st.angleDecimal.trim()) {
      rawVal = parseFlexibleAngleText(st.angleDecimal);
    } else {
      throw new Error(`Missing angle at row ${rowIdx + 1} ('${name}'). Enter Degrees, Minutes, Seconds.`);
    }
  }

  if (angleType === 'deflection') {
    if (Math.abs(rawVal) >= 180.0) {
      throw new Error(`Deflection angle at station '${name}' must have magnitude < 180°.`);
    }
    if (mode === 'decimal' && rawVal < 0) return rawVal;
    return st.deflectionDir < 0 && rawVal > 0 ? -rawVal : rawVal;
  }
  if (angleType === 'bearing' || angleType === 'azimuth') {
    return normalizeBearing(rawVal);
  }
  if (rawVal <= 0 || rawVal >= 360.0) {
    throw new Error(`Horizontal angle at station '${name}' (${rawVal.toFixed(4)}°) must be strictly between 0° and 360°.`);
  }
  return rawVal;
}

function parseDmsTriplet(
  st: StationInputModel,
  angleType: AngleType,
  rowIdx: number,
  name: string,
): number {
  const dStr = st.angleDeg.trim();
  const mStr = st.angleMin.trim();
  const sStr = st.angleSec.trim();
  if (!dStr) throw new Error(`Missing degrees at row ${rowIdx + 1} ('${name}').`);
  const d = parseInt(dStr, 10);
  const m = mStr ? parseInt(mStr, 10) : 0;
  const s = sStr ? Number(sStr) : 0;
  if (!Number.isInteger(d) || Number.isNaN(m) || !Number.isFinite(s)) {
    throw new Error(`Non-numeric DMS entry at row ${rowIdx + 1} ('${name}').`);
  }
  if (m < 0 || m >= 60 || s < 0 || s >= 60) {
    throw new Error(`Minutes (0-59) or seconds (0-<60) out of range at '${name}'.`);
  }
  if (angleType === 'deflection') {
    if (d < 0 || d >= 180) throw new Error(`Deflection degrees at '${name}' must be 0 to 179.`);
    const mag = d + m / 60.0 + s / 3600.0;
    return st.deflectionDir >= 0 ? mag : -mag;
  }
  if (d < 0 || d >= 360) throw new Error(`Degrees at '${name}' must be 0 to 359.`);
  return d + m / 60.0 + s / 3600.0;
}

function parseOptionalBearing(
  deg: string,
  min: string,
  sec: string,
  dec: string,
  mode: AngleInputMode,
  label: string,
): number | null {
  if (mode === 'decimal' && dec.trim()) {
    return normalizeBearing(parseFlexibleAngleText(dec));
  }
  if (!deg.trim() && !min.trim() && !sec.trim()) {
    return dec.trim() ? normalizeBearing(parseFlexibleAngleText(dec)) : null;
  }
  if (/[°'"]|\s|^[NSns]/.test(deg.trim())) {
    return normalizeBearing(parseFlexibleAngleText(deg));
  }
  const d = Number(deg.trim());
  const m = min.trim() ? Number(min.trim()) : 0;
  const s = sec.trim() ? Number(sec.trim()) : 0;
  if (!Number.isFinite(d) || !Number.isFinite(m) || !Number.isFinite(s) || d < 0 || d >= 360 || m < 0 || m >= 60 || s < 0 || s >= 60) {
    throw new Error(`${label} DMS out of range (Deg 0-359, Min 0-59, Sec 0-<60).`);
  }
  return normalizeBearing(d + m / 60.0 + s / 3600.0);
}

function buildSelfChecks(
  angularPass: boolean,
  misclosureSec: number,
  allowableSec: number,
  adjustedSumDiffSec: number,
  linearMisclosure: number,
  exactClosure: boolean,
  relPrecDenom: number,
  minPrecWarn: number,
  sumAdjLat: number,
  sumAdjDep: number,
  areaSq: number,
  traverseType: TraverseType,
  unit: DistanceUnit,
  extraWarnings: SelfCheckItem[],
): SelfCheckItem[] {
  const areaUnit = unit === 'm' ? 'm²' : 'sq ft';
  const largeUnit = unit === 'm' ? 'ha' : 'acres';
  const div = unit === 'm' ? 10000.0 : 43560.0;
  const checks: SelfCheckItem[] = [
    { label: 'Input Validation', status: 'pass', detail: 'All station names, angles, and distances are valid.' },
  ];

  if (traverseType === 'open') {
    checks.push({
      label: 'Angular Misclosure',
      status: 'pass',
      detail: 'Open traverse — no closed angular loop constraint.',
    });
  } else {
    checks.push({
      label: 'Angular Misclosure vs Tolerance',
      status: angularPass ? 'pass' : 'fail',
      detail: `Misclosure = ${misclosureSec >= 0 ? '+' : ''}${misclosureSec.toFixed(2)}" vs Allowable = ±${allowableSec.toFixed(2)}"`,
    });
    checks.push({
      label: 'Adjusted Angle Sum Check',
      status: Math.abs(adjustedSumDiffSec) < 1e-4 ? 'pass' : 'fail',
      detail: `Sum residual = ${adjustedSumDiffSec.toFixed(6)}"`,
    });
  }

  checks.push({
    label: 'Linear Misclosure & Precision Ratio',
    status:
      traverseType === 'open' || exactClosure || relPrecDenom >= Math.max(1, minPrecWarn)
        ? 'pass'
        : 'warn',
    detail:
      traverseType === 'open'
        ? `Open-end closing line = ${linearMisclosure.toFixed(4)} ${unit}`
        : exactClosure
        ? `Linear misclosure = 0.0000 ${unit} (Exact closure)`
        : `Linear misclosure = ${linearMisclosure.toFixed(4)} ${unit} | Precision = 1 : ${relPrecDenom.toFixed(0)}`,
  });

  if (traverseType === 'closed_loop') {
    checks.push({
      label: 'Adjusted ΣΔN ≈ 0 & ΣΔE ≈ 0',
      status: Math.abs(sumAdjLat) < 1e-6 && Math.abs(sumAdjDep) < 1e-6 ? 'pass' : 'fail',
      detail: `ΣAdj ΔN = ${sumAdjLat.toFixed(8)} | ΣAdj ΔE = ${sumAdjDep.toFixed(8)}`,
    });
    checks.push({
      label: 'Area Calculation (Shoelace)',
      status: areaSq > 0 ? 'pass' : 'warn',
      detail: `${areaSq.toFixed(3)} ${areaUnit} (${(areaSq / div).toFixed(5)} ${largeUnit})`,
    });
  }

  return [...checks, ...extraWarnings];
}

/** Upgraded Advanced engine (Closed Loop, Link, Open; Exact + Whole-Second distribution; Self-checks) */
export function computeTraverseAdvanced(project: TraverseProjectModel): TraverseComputationResult {
  try {
    const n = project.stations.length;
    const minStns = project.traverseType === 'closed_loop' ? 3 : 1;
    if (n < minStns) {
      return makeErrorResult(
        `A ${project.traverseType === 'closed_loop' ? 'Closed Loop' : project.traverseType} traverse requires at least ${minStns} station(s).`,
        project,
        'advanced',
      );
    }

    const initEasting = project.initEasting.trim() ? Number(project.initEasting.trim()) : 0.0;
    const initNorthing = project.initNorthing.trim() ? Number(project.initNorthing.trim()) : 0.0;
    if (!Number.isFinite(initEasting) || !Number.isFinite(initNorthing)) {
      return makeErrorResult('Initial Easting and Northing must be valid numbers (or blank for 0.000).', project, 'advanced');
    }
    const initElevation = project.initElevation.trim() ? Number(project.initElevation.trim()) : null;
    if (initElevation !== null && !Number.isFinite(initElevation)) {
      return makeErrorResult('Initial Elevation must be a valid number or blank.', project, 'advanced');
    }

    const initBearingOpt = parseOptionalBearing(
      project.initBearingDeg,
      project.initBearingMin,
      project.initBearingSec,
      project.initBearingDecimal,
      project.angleInputMode,
      'Initial Bearing',
    );
    const endBearingOpt =
      project.traverseType === 'link' && project.hasClosingBearing
        ? parseOptionalBearing(
            project.endBearingDeg,
            project.endBearingMin,
            project.endBearingSec,
            project.endBearingDecimal,
            project.angleInputMode,
            'Closing Bearing',
          )
        : null;

    let endCoords: [number, number] | null = null;
    if (project.traverseType === 'link' && project.hasClosingCoords) {
      const ee = Number(project.endEasting.trim());
      const en = Number(project.endNorthing.trim());
      if (!project.endEasting.trim() || !project.endNorthing.trim() || !Number.isFinite(ee) || !Number.isFinite(en)) {
        return makeErrorResult('Closing Easting and Northing must be valid numbers for a Link traverse.', project, 'advanced');
      }
      endCoords = [ee, en];
    }

    const tolA = Number(project.toleranceConstantA.trim());
    const safeTolA = Number.isFinite(tolA) && tolA > 0 ? tolA : 60.0;
    const allowableSec = safeTolA * Math.sqrt(n);
    const minPrecRaw = Number(project.minRelativePrecision.trim());
    const minRelPrec = Number.isFinite(minPrecRaw) && minPrecRaw > 0 ? minPrecRaw : 2000.0;

    const stnNames: string[] = [];
    const seen = new Set<string>();
    const obsAngles: number[] = [];
    const distances: number[] = [];
    const elevations: Array<number | null> = [];
    const remarksList: string[] = [];

    for (let i = 0; i < n; i++) {
      const st = project.stations[i];
      const name = st.stationName.trim();
      if (!name) {
        return makeErrorResult(`Missing station name at row ${i + 1}.`, project, 'advanced');
      }
      if (seen.has(name.toLowerCase())) {
        return makeErrorResult(`Duplicate station name '${name}' at row ${i + 1}.`, project, 'advanced');
      }
      seen.add(name.toLowerCase());
      stnNames.push(name);

      obsAngles.push(parseStationAngleAdvanced(st, project.angleInputMode, project.angleType, i, name));

      const dist = Number(st.distance.trim());
      if (!st.distance.trim() || !Number.isFinite(dist) || dist <= 0) {
        return makeErrorResult(`Distance at station '${name}' must be > 0 ${project.distanceUnit}.`, project, 'advanced');
      }
      distances.push(dist);

      if (st.elevation.trim()) {
        const z = Number(st.elevation.trim());
        if (!Number.isFinite(z)) return makeErrorResult(`Invalid elevation at '${name}'.`, project, 'advanced');
        elevations.push(z);
      } else {
        elevations.push(null);
      }
      remarksList.push(st.remarks.trim());
    }

    const isDefl = project.angleType === 'deflection';
    const isDirectBearing = project.angleType === 'bearing' || project.angleType === 'azimuth';
    const initBearing = initBearingOpt ?? (isDirectBearing ? obsAngles[0] : 0.0);
    const sumObs = obsAngles.reduce((a, b) => a + b, 0);

    let theoreticalSum = sumObs;
    let theoMinusObsDeg = 0;
    let hasAngleAdjustment = false;

    if (project.traverseType === 'closed_loop' && !isDirectBearing) {
      theoreticalSum =
        project.angleType === 'interior'
          ? (n - 2) * 180.0
          : project.angleType === 'exterior'
          ? (n + 2) * 180.0
          : project.traverseDirection === 'clockwise'
          ? 360.0
          : -360.0;
      theoMinusObsDeg = theoreticalSum - sumObs;
      hasAngleAdjustment = true;
    } else if (project.traverseType === 'link' && !isDirectBearing && endBearingOpt !== null) {
      let b = initBearing;
      for (const ang of obsAngles) {
        b = nextBearingFromAngle(b, ang, project.angleType, project.obsDirection);
      }
      const diff = shortestAngularDiff(endBearingOpt, b);
      theoreticalSum = sumObs + diff;
      theoMinusObsDeg = diff;
      hasAngleAdjustment = true;
    }

    const theoMinusObsSec = theoMinusObsDeg * 3600.0;
    const obsMinusTheoDeg = -theoMinusObsDeg;
    const obsMinusTheoSec = -theoMinusObsSec;
    const exactCorrPerAngleSec = hasAngleAdjustment ? theoMinusObsSec / n : 0.0;
    const exactCorrDeg = exactCorrPerAngleSec / 3600.0;
    const wholeDist = hasAngleAdjustment
      ? distributeWholeSeconds(Math.round(theoMinusObsSec), n)
      : new Array<number>(n).fill(0);

    const exactCorrAngles = obsAngles.map(a => a + exactCorrDeg);
    const wholeCorrAngles = obsAngles.map((a, i) => a + wholeDist[i] / 3600.0);
    const activeCorrAngles = project.secondsPrecision === 'whole' ? wholeCorrAngles : exactCorrAngles;

    const sumCorrExact = exactCorrAngles.reduce((a, b) => a + b, 0);
    const sumCorrWhole = wholeCorrAngles.reduce((a, b) => a + b, 0);
    const sumCorrActive = activeCorrAngles.reduce((a, b) => a + b, 0);

    const angularPass = hasAngleAdjustment ? Math.abs(theoMinusObsSec) <= allowableSec + 1e-9 : true;
    const extraWarnings: SelfCheckItem[] = [];
    const warningMsgs: string[] = [];

    if (hasAngleAdjustment && !angularPass) {
      warningMsgs.push(
        `Angular misclosure (${theoMinusObsSec >= 0 ? '+' : ''}${theoMinusObsSec.toFixed(2)}") exceeds tolerance (±${allowableSec.toFixed(2)}").`,
      );
    }

    const bearings = new Array<number>(n);
    if (isDirectBearing) {
      for (let i = 0; i < n; i++) bearings[i] = activeCorrAngles[i];
    } else if (project.traverseType === 'closed_loop') {
      bearings[0] = initBearing;
      for (let i = 1; i < n; i++) {
        bearings[i] = nextBearingFromAngle(bearings[i - 1], activeCorrAngles[i], project.angleType, project.obsDirection);
      }
    } else {
      let prev = initBearing;
      for (let i = 0; i < n; i++) {
        if (i === 0 && project.traverseType === 'open' && initBearingOpt !== null) {
          bearings[0] = initBearing;
        } else {
          prev = nextBearingFromAngle(prev, activeCorrAngles[i], project.angleType, project.obsDirection);
          bearings[i] = prev;
        }
      }
    }

    const closingBearingCheck =
      isDirectBearing || project.traverseType === 'open'
        ? bearings[n - 1]
        : project.traverseType === 'closed_loop'
        ? nextBearingFromAngle(bearings[n - 1], activeCorrAngles[0], project.angleType, project.obsDirection)
        : bearings[n - 1];

    const bearingClosureErr =
      project.traverseType === 'closed_loop' && !isDirectBearing
        ? shortestAngularDiff(closingBearingCheck, initBearing)
        : project.traverseType === 'link' && !isDirectBearing && endBearingOpt !== null
        ? shortestAngularDiff(closingBearingCheck, endBearingOpt)
        : 0.0;

    if (project.traverseType === 'closed_loop' && Math.abs(bearingClosureErr) > 1e-4) {
      extraWarnings.push({
        label: 'Bearing Closure Check',
        status: 'fail',
        detail: `Closing bearing ${formatDms(closingBearingCheck, true, false)} != Initial ${formatDms(initBearing, true, false)} — check Angle Obs (CW/CCW).`,
      });
    }

    const deltaE: number[] = [];
    const deltaN: number[] = [];
    let totalDist = 0;
    let sumDe = 0;
    let sumDn = 0;
    let sumAbsDe = 0;
    let sumAbsDn = 0;
    for (let i = 0; i < n; i++) {
      const rad = bearings[i] * DEG_TO_RAD;
      const de = distances[i] * Math.sin(rad);
      const dn = distances[i] * Math.cos(rad);
      deltaE.push(de);
      deltaN.push(dn);
      totalDist += distances[i];
      sumDe += de;
      sumDn += dn;
      sumAbsDe += Math.abs(de);
      sumAbsDn += Math.abs(dn);
    }

    let errE = 0;
    let errN = 0;
    let applyCoordAdj = false;
    if (project.traverseType === 'closed_loop') {
      errE = sumDe;
      errN = sumDn;
      applyCoordAdj = true;
    } else if (project.traverseType === 'link' && endCoords !== null) {
      errE = sumDe - (endCoords[0] - initEasting);
      errN = sumDn - (endCoords[1] - initNorthing);
      applyCoordAdj = true;
    }

    const linearMisclosure = project.traverseType === 'open' ? Math.hypot(sumDe, sumDn) : Math.hypot(errE, errN);
    const exactClosure = linearMisclosure < 1e-12;
    const relPrecDenom = exactClosure || !applyCoordAdj ? 0 : totalDist / linearMisclosure;
    const closingLineBearingDeg =
      project.traverseType === 'open'
        ? linearMisclosure < 1e-12
          ? 0
          : normalizeBearing((Math.atan2(sumDe, sumDn) * 180) / Math.PI)
        : exactClosure
        ? 0
        : normalizeBearing((Math.atan2(-errE, -errN) * 180) / Math.PI);

    const corrE = new Array<number>(n).fill(0);
    const corrN = new Array<number>(n).fill(0);
    if (applyCoordAdj) {
      if (project.adjustmentMethod === 'bowditch' || sumAbsDe <= 1e-12 || sumAbsDn <= 1e-12) {
        if (project.adjustmentMethod === 'transit' && (sumAbsDe <= 1e-12 || sumAbsDn <= 1e-12)) {
          extraWarnings.push({
            label: 'Transit Fallback',
            status: 'warn',
            detail: 'Σ|ΔE| or Σ|ΔN| is zero; used Bowditch proportions.',
          });
        }
        for (let i = 0; i < n; i++) {
          corrE[i] = -errE * (distances[i] / totalDist);
          corrN[i] = -errN * (distances[i] / totalDist);
        }
      } else {
        for (let i = 0; i < n; i++) {
          corrE[i] = -errE * (Math.abs(deltaE[i]) / sumAbsDe);
          corrN[i] = -errN * (Math.abs(deltaN[i]) / sumAbsDn);
        }
      }
    }

    const adjDeRaw = deltaE.map((de, i) => de + corrE[i]);
    const adjDnRaw = deltaN.map((dn, i) => dn + corrN[i]);
    const sumCorrE = corrE.reduce((a, b) => a + b, 0);
    const sumCorrN = corrN.reduce((a, b) => a + b, 0);
    const sumAdjDeRaw = adjDeRaw.reduce((a, b) => a + b, 0);
    const sumAdjDnRaw = adjDnRaw.reduce((a, b) => a + b, 0);

    const scale = Math.pow(10, project.decimalPlaces);
    const { disp: dispAdjDe, roundingAdj: roundAdjE, ticks: ticksDe } =
      project.traverseType === 'closed_loop'
        ? controlledBalanceRounding(adjDeRaw, distances, project.decimalPlaces)
        : {
            disp: adjDeRaw.map(v => Math.round(v * scale) / scale),
            roundingAdj: new Array<number>(n).fill(0),
            ticks: adjDeRaw.map(v => Math.round(v * scale)),
          };
    const { disp: dispAdjDn, roundingAdj: roundAdjN, ticks: ticksDn } =
      project.traverseType === 'closed_loop'
        ? controlledBalanceRounding(adjDnRaw, distances, project.decimalPlaces)
        : {
            disp: adjDnRaw.map(v => Math.round(v * scale) / scale),
            roundingAdj: new Array<number>(n).fill(0),
            ticks: adjDnRaw.map(v => Math.round(v * scale)),
          };

    const eRaw = new Array<number>(n + 1);
    const nRaw = new Array<number>(n + 1);
    const eDisp = new Array<number>(n + 1);
    const nDisp = new Array<number>(n + 1);

    eRaw[0] = initEasting;
    nRaw[0] = initNorthing;
    let eT = Math.round(initEasting * scale);
    let nT = Math.round(initNorthing * scale);
    eDisp[0] = eT / scale;
    nDisp[0] = nT / scale;

    for (let i = 0; i < n; i++) {
      eRaw[i + 1] = eRaw[i] + adjDeRaw[i];
      nRaw[i + 1] = nRaw[i] + adjDnRaw[i];
      if (project.traverseType === 'closed_loop') {
        eT += ticksDe[i];
        nT += ticksDn[i];
        eDisp[i + 1] = eT / scale;
        nDisp[i + 1] = nT / scale;
      } else {
        eDisp[i + 1] = Math.round(eRaw[i + 1] * scale) / scale;
        nDisp[i + 1] = Math.round(nRaw[i + 1] * scale) / scale;
      }
    }

    let sumEn = 0;
    let sumNe = 0;
    const areaTerms: Array<[number, number]> = [];
    if (project.traverseType === 'closed_loop' && n >= 3) {
      for (let i = 0; i < n; i++) {
        const next = (i + 1) % n;
        const ten = eRaw[i] * nRaw[next];
        const tne = nRaw[i] * eRaw[next];
        sumEn += ten;
        sumNe += tne;
        areaTerms.push([ten, tne]);
      }
    } else {
      for (let i = 0; i < n; i++) areaTerms.push([0, 0]);
    }
    const signedDoubleArea = sumEn - sumNe;
    const areaSqM = 0.5 * Math.abs(signedDoubleArea);
    const div = project.distanceUnit === 'm' ? 10000.0 : 43560.0;
    const areaHa = areaSqM / div;
    const detectedClockwise = signedDoubleArea < 0.0;

    if (applyCoordAdj && !exactClosure && relPrecDenom < minRelPrec) {
      warningMsgs.push(`Precision 1:${relPrecDenom.toFixed(0)} is below target 1:${minRelPrec.toFixed(0)}.`);
    }

    const wholeFmt = project.secondsPrecision === 'whole';
    const stations: StationComputationResult[] = Array.from({ length: n }, (_, i) => {
      const next = (i + 1) % n;
      const lineName =
        project.traverseType === 'closed_loop'
          ? `${stnNames[i]}-${stnNames[next]}`
          : `${stnNames[i]}-Leg${i + 1}`;
      const elev = i === 0 && elevations[0] === null ? initElevation : elevations[i];
      const obsDms = wholeFmt
        ? formatDmsWhole(obsAngles[i], isDirectBearing, isDefl)
        : formatDms(obsAngles[i], isDirectBearing, isDefl);
      const exactDms = formatDms(exactCorrAngles[i], isDirectBearing, isDefl);
      const wholeDms = formatDmsWhole(wholeCorrAngles[i], isDirectBearing, isDefl);

      return {
        index: i,
        stationName: stnNames[i],
        lineName,
        obsAngleDeg: obsAngles[i],
        obsAngleDms: obsDms,
        angleCorrectionDeg: activeCorrAngles[i] - obsAngles[i],
        exactAngleCorrSec: exactCorrPerAngleSec,
        wholeAngleCorrSec: wholeDist[i],
        corrAngleDeg: activeCorrAngles[i],
        corrAngleDms: wholeFmt ? wholeDms : exactDms,
        corrAngleExactDms: exactDms,
        corrAngleWholeDms: wholeDms,
        bearingDeg: bearings[i],
        bearingDms: formatDms(bearings[i], true, false),
        distance: distances[i],
        deltaERaw: deltaE[i],
        deltaNRaw: deltaN[i],
        corrERaw: corrE[i],
        corrNRaw: corrN[i],
        adjDeltaERaw: adjDeRaw[i],
        adjDeltaNRaw: adjDnRaw[i],
        roundingAdjE: roundAdjE[i],
        roundingAdjN: roundAdjN[i],
        dispAdjDeltaE: dispAdjDe[i],
        dispAdjDeltaN: dispAdjDn[i],
        eastingRaw: eRaw[i],
        northingRaw: nRaw[i],
        dispEasting: eDisp[i],
        dispNorthing: nDisp[i],
        nextEastingRaw: eRaw[i + 1],
        nextNorthingRaw: nRaw[i + 1],
        dispNextEasting: eDisp[i + 1],
        dispNextNorthing: nDisp[i + 1],
        elevation: elev,
        areaTermEN: areaTerms[i][0],
        areaTermNE: areaTerms[i][1],
        remarks: remarksList[i],
      };
    });

    const sumTicksE = ticksDe.reduce((a, b) => a + b, 0);
    const sumTicksN = ticksDn.reduce((a, b) => a + b, 0);
    const totalRoundE = roundAdjE.reduce((a, b) => a + b, 0);
    const totalRoundN = roundAdjN.reduce((a, b) => a + b, 0);

    return {
      isValid: true,
      errorMessage: '',
      warningMessage: warningMsgs.join(' '),
      versionUsed: 'advanced',
      traverseType: project.traverseType,
      distanceUnit: project.distanceUnit,
      secondsPrecision: project.secondsPrecision,
      decimalPlaces: project.decimalPlaces,
      adjustmentMethod: project.adjustmentMethod,
      angleType: project.angleType,
      obsDirection: project.obsDirection,
      traverseDirection: project.traverseDirection,
      sumObsAnglesDeg: sumObs,
      sumObsDms: wholeFmt ? formatDmsWhole(sumObs, false, isDefl) : formatDms(sumObs, false, isDefl),
      theoreticalAngleSumDeg: theoreticalSum,
      theoreticalSumDms: wholeFmt ? formatDmsWhole(theoreticalSum, false, isDefl) : formatDms(theoreticalSum, false, isDefl),
      angularMisclosureDeg: obsMinusTheoDeg,
      angularMisclosureSec: obsMinusTheoSec,
      theoreticalMinusObservedDeg: theoMinusObsDeg,
      theoreticalMinusObservedSec: theoMinusObsSec,
      misclosureDms: wholeFmt ? formatDmsWhole(theoMinusObsDeg, false, false) : formatDms(theoMinusObsDeg, false, false),
      angleCorrectionPerStnDeg: exactCorrDeg,
      exactCorrPerAngleSec,
      wholeCorrDistribution: wholeDist,
      sumCorrAnglesDeg: sumCorrActive,
      sumCorrExactDms: formatDms(sumCorrExact, false, isDefl),
      sumCorrWholeDms: formatDmsWhole(sumCorrWhole, false, isDefl),
      allowableMisclosureSec: allowableSec,
      angularPass,
      initBearingDeg: initBearing,
      initBearingDms: formatDms(initBearing, true, false),
      closingBearingCheckDeg: closingBearingCheck,
      closingBearingDms: formatDms(closingBearingCheck, true, false),
      bearingClosureErrDeg: bearingClosureErr,
      totalDistance: totalDist,
      sumDeltaE: sumDe,
      sumDeltaN: sumDn,
      sumAbsDeltaE: sumAbsDe,
      sumAbsDeltaN: sumAbsDn,
      sumCorrERaw: sumCorrE,
      sumCorrNRaw: sumCorrN,
      sumAdjDeltaERaw: sumAdjDeRaw,
      sumAdjDeltaNRaw: sumAdjDnRaw,
      sumDispAdjDeltaE: sumTicksE / scale,
      sumDispAdjDeltaN: sumTicksN / scale,
      totalRoundingAdjE: totalRoundE,
      totalRoundingAdjN: totalRoundN,
      linearMisclosure,
      closingLineDistance: linearMisclosure,
      closingLineBearingDeg,
      closingLineBearingDms: formatDms(closingLineBearingDeg, true, false),
      isExactClosure: exactClosure,
      relativePrecisionDenom: relPrecDenom,
      closingEastingRaw: eRaw[n],
      closingNorthingRaw: nRaw[n],
      dispClosingEasting: eDisp[n],
      dispClosingNorthing: nDisp[n],
      coordClosureErrE: eDisp[n] - eDisp[0],
      coordClosureErrN: nDisp[n] - nDisp[0],
      sumAreaEN: sumEn,
      sumAreaNE: sumNe,
      signedDoubleArea,
      areaSqM,
      areaHectares: areaHa,
      detectedClockwise,
      selfChecks: buildSelfChecks(
        angularPass,
        theoMinusObsSec,
        allowableSec,
        (sumCorrActive - theoreticalSum) * 3600.0,
        linearMisclosure,
        exactClosure,
        relPrecDenom,
        minRelPrec,
        sumAdjDnRaw,
        sumAdjDeRaw,
        areaSqM,
        project.traverseType,
        project.distanceUnit,
        extraWarnings,
      ),
      stations,
    };
  } catch (err: any) {
    return makeErrorResult(err?.message || 'Unexpected computation error.', project, 'advanced');
  }
}
