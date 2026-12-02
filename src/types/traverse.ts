export type AppVersion = 'classic' | 'advanced';
export type TraverseType = 'closed_loop' | 'link' | 'open';
export type AngleType = 'interior' | 'exterior' | 'deflection' | 'bearing' | 'azimuth';
export type AngleInputMode = 'dms' | 'decimal';
export type DistanceUnit = 'm' | 'ft';
export type SecondsPrecision = 'whole' | 'decimal';
export type ObsDirection = 'clockwise' | 'anticlockwise';
export type TraverseDirection = 'clockwise' | 'anticlockwise';
export type AdjustmentMethod = 'bowditch' | 'transit';
export type SelfCheckStatus = 'pass' | 'warn' | 'fail';

export interface StationInputModel {
  stationName: string;
  angleDeg: string;
  angleMin: string;
  angleSec: string;
  angleDecimal: string;
  deflectionDir: number; // +1 for Right, -1 for Left
  distance: string;
  elevation: string;
  remarks: string;
}

export interface TraverseProjectModel {
  id: string;
  projectName: string;
  location: string;
  instrument: string;
  computedBy: string;
  checkedBy: string;
  computationDate: string;
  initBearingDeg: string;
  initBearingMin: string;
  initBearingSec: string;
  initBearingDecimal: string;
  initEasting: string;
  initNorthing: string;
  initElevation: string;
  hasClosingBearing: boolean;
  endBearingDeg: string;
  endBearingMin: string;
  endBearingSec: string;
  endBearingDecimal: string;
  hasClosingCoords: boolean;
  endEasting: string;
  endNorthing: string;
  maxAngularMisclosureSec: string;
  toleranceConstantA: string;
  minRelativePrecision: string;
  traverseType: TraverseType;
  angleType: AngleType;
  angleInputMode: AngleInputMode;
  distanceUnit: DistanceUnit;
  secondsPrecision: SecondsPrecision;
  obsDirection: ObsDirection;
  traverseDirection: TraverseDirection;
  adjustmentMethod: AdjustmentMethod;
  decimalPlaces: number;
  stations: StationInputModel[];
}

export interface SelfCheckItem {
  label: string;
  status: SelfCheckStatus;
  detail: string;
}

export interface StationComputationResult {
  index: number;
  stationName: string;
  lineName: string;
  obsAngleDeg: number;
  obsAngleDms: string;
  angleCorrectionDeg: number;
  exactAngleCorrSec: number;
  wholeAngleCorrSec: number;
  corrAngleDeg: number;
  corrAngleDms: string;
  corrAngleExactDms: string;
  corrAngleWholeDms: string;
  bearingDeg: number;
  bearingDms: string;
  distance: number;
  deltaERaw: number;
  deltaNRaw: number;
  corrERaw: number;
  corrNRaw: number;
  adjDeltaERaw: number;
  adjDeltaNRaw: number;
  roundingAdjE: number;
  roundingAdjN: number;
  dispAdjDeltaE: number;
  dispAdjDeltaN: number;
  eastingRaw: number;
  northingRaw: number;
  dispEasting: number;
  dispNorthing: number;
  nextEastingRaw: number;
  nextNorthingRaw: number;
  dispNextEasting: number;
  dispNextNorthing: number;
  elevation: number | null;
  areaTermEN: number;
  areaTermNE: number;
  remarks: string;
}

export interface TraverseComputationResult {
  isValid: boolean;
  errorMessage: string;
  warningMessage: string;
  versionUsed: AppVersion;
  traverseType: TraverseType;
  distanceUnit: DistanceUnit;
  secondsPrecision: SecondsPrecision;
  decimalPlaces: number;
  adjustmentMethod: AdjustmentMethod;
  angleType: AngleType;
  obsDirection: ObsDirection;
  traverseDirection: TraverseDirection;

  sumObsAnglesDeg: number;
  sumObsDms: string;
  theoreticalAngleSumDeg: number;
  theoreticalSumDms: string;
  angularMisclosureDeg: number;
  angularMisclosureSec: number;
  theoreticalMinusObservedDeg: number;
  theoreticalMinusObservedSec: number;
  misclosureDms: string;
  angleCorrectionPerStnDeg: number;
  exactCorrPerAngleSec: number;
  wholeCorrDistribution: number[];
  sumCorrAnglesDeg: number;
  sumCorrExactDms: string;
  sumCorrWholeDms: string;
  allowableMisclosureSec: number;
  angularPass: boolean;
  initBearingDeg: number;
  initBearingDms: string;
  closingBearingCheckDeg: number;
  closingBearingDms: string;
  bearingClosureErrDeg: number;
  totalDistance: number;
  sumDeltaE: number;
  sumDeltaN: number;
  sumAbsDeltaE: number;
  sumAbsDeltaN: number;
  sumCorrERaw: number;
  sumCorrNRaw: number;
  sumAdjDeltaERaw: number;
  sumAdjDeltaNRaw: number;
  sumDispAdjDeltaE: number;
  sumDispAdjDeltaN: number;
  totalRoundingAdjE: number;
  totalRoundingAdjN: number;
  linearMisclosure: number;
  closingLineDistance: number;
  closingLineBearingDeg: number;
  closingLineBearingDms: string;
  isExactClosure: boolean;
  relativePrecisionDenom: number;
  closingEastingRaw: number;
  closingNorthingRaw: number;
  dispClosingEasting: number;
  dispClosingNorthing: number;
  coordClosureErrE: number;
  coordClosureErrN: number;
  sumAreaEN: number;
  sumAreaNE: number;
  signedDoubleArea: number;
  areaSqM: number;
  areaHectares: number;
  detectedClockwise: boolean;
  selfChecks: SelfCheckItem[];

  stations: StationComputationResult[];
}

export interface EditableFormRow {
  sn: string;
  station: string;
  observedAngle: string;
  correction: string;
  adjustedAngle: string;
  line: string;
  bearing: string;
  distance: string;
  lat: string;
  dep: string;
  corrLat: string;
  corrDep: string;
  adjLat: string;
  adjDep: string;
  easting: string;
  northing: string;
  elevation: string;
  remarks: string;
}

export interface EditableForm {
  topNote: string;
  organization: string;
  institution: string;
  location: string;
  formTitle: string;
  subtitle: string;
  projectName: string;
  date: string;
  surveyor: string;
  checkedBy: string;
  instrument: string;
  footerLeft: string;
  footerRight: string;
  locked: boolean;
  userEdited: boolean;
  rows: EditableFormRow[];
}

export interface HistoryEntry {
  id: string;
  timestamp: string;
  projectName: string;
  summary: string;
  version: AppVersion;
  project: TraverseProjectModel;
  form: EditableForm;
  totalDistance: number;
  linearMisclosure: number;
  relativePrecisionDenom: number;
  angularMisclosureSec: number;
  areaSqUnits: number;
}

export type PdfPageSize = 'A4' | 'A3';
export type PdfOrientation = 'portrait' | 'landscape';

export interface PdfOptions {
  pageSize: PdfPageSize;
  orientation: PdfOrientation;
}

export interface PersistedAppState {
  activeProjectId: string;
  projects: TraverseProjectModel[];
  forms: Record<string, EditableForm>;
  history: HistoryEntry[];
  selectedVersion: AppVersion;
  darkMode: boolean;
  liveRecalc: boolean;
  activeTabIdx: number;
  scrollOffsetY: number;
  pdfOptions: PdfOptions;
}

export function createBlankStation(): StationInputModel {
  return {
    stationName: '',
    angleDeg: '',
    angleMin: '',
    angleSec: '',
    angleDecimal: '',
    deflectionDir: 1,
    distance: '',
    elevation: '',
    remarks: '',
  };
}

export function createBlankProject(id = 'default-project'): TraverseProjectModel {
  return {
    id,
    projectName: 'Untitled Closed Traverse',
    location: '',
    instrument: '',
    computedBy: '',
    checkedBy: '',
    computationDate: '',
    initBearingDeg: '',
    initBearingMin: '',
    initBearingSec: '',
    initBearingDecimal: '',
    initEasting: '',
    initNorthing: '',
    initElevation: '',
    hasClosingBearing: false,
    endBearingDeg: '',
    endBearingMin: '',
    endBearingSec: '',
    endBearingDecimal: '',
    hasClosingCoords: false,
    endEasting: '',
    endNorthing: '',
    maxAngularMisclosureSec: '300',
    toleranceConstantA: '60',
    minRelativePrecision: '0',
    traverseType: 'closed_loop',
    angleType: 'interior',
    angleInputMode: 'dms',
    distanceUnit: 'm',
    secondsPrecision: 'decimal',
    obsDirection: 'clockwise',
    traverseDirection: 'anticlockwise',
    adjustmentMethod: 'bowditch',
    decimalPlaces: 3,
    stations: [
      createBlankStation(),
      createBlankStation(),
      createBlankStation(),
      createBlankStation(),
    ],
  };
}

/** Exact sample traverse from commit 7831ffc */
export function createSampleProject(id = 'sample-traverse'): TraverseProjectModel {
  return {
    id,
    projectName: 'CTEVT Campus Closed Traverse (Sample)',
    location: 'Bharatpur-10, Chitwan',
    instrument: 'Total Station (2")',
    computedBy: '',
    checkedBy: '',
    computationDate: '',
    initBearingDeg: '72',
    initBearingMin: '15',
    initBearingSec: '20',
    initBearingDecimal: '72.255556',
    initEasting: '1000.000',
    initNorthing: '1000.000',
    initElevation: '256.450',
    hasClosingBearing: false,
    endBearingDeg: '',
    endBearingMin: '',
    endBearingSec: '',
    endBearingDecimal: '',
    hasClosingCoords: false,
    endEasting: '',
    endNorthing: '',
    maxAngularMisclosureSec: '300',
    toleranceConstantA: '60',
    minRelativePrecision: '1000',
    traverseType: 'closed_loop',
    angleType: 'interior',
    angleInputMode: 'dms',
    distanceUnit: 'm',
    secondsPrecision: 'decimal',
    obsDirection: 'clockwise',
    traverseDirection: 'anticlockwise',
    adjustmentMethod: 'bowditch',
    decimalPlaces: 3,
    stations: [
      {
        stationName: 'A',
        angleDeg: '108',
        angleMin: '24',
        angleSec: '15',
        angleDecimal: '108.404167',
        deflectionDir: 1,
        distance: '120.000',
        elevation: '256.450',
        remarks: 'BM-1',
      },
      {
        stationName: 'B',
        angleDeg: '104',
        angleMin: '18',
        angleSec: '35',
        angleDecimal: '104.309722',
        deflectionDir: 1,
        distance: '100.000',
        elevation: '257.120',
        remarks: '',
      },
      {
        stationName: 'C',
        angleDeg: '112',
        angleMin: '42',
        angleSec: '10',
        angleDecimal: '112.702778',
        deflectionDir: 1,
        distance: '115.000',
        elevation: '',
        remarks: 'No level obs',
      },
      {
        stationName: 'D',
        angleDeg: '106',
        angleMin: '51',
        angleSec: '25',
        angleDecimal: '106.856944',
        deflectionDir: 1,
        distance: '107.730',
        elevation: '255.890',
        remarks: '',
      },
      {
        stationName: 'E',
        angleDeg: '107',
        angleMin: '43',
        angleSec: '50',
        angleDecimal: '107.730556',
        deflectionDir: 1,
        distance: '108.165',
        elevation: '256.100',
        remarks: '',
      },
    ],
  };
}

export function createSection11TestProject(id = 'test-5sided'): TraverseProjectModel {
  return {
    ...createBlankProject(id),
    projectName: '5-Sided Polygon Angle Adjustment Test',
    initBearingDeg: '45',
    initBearingMin: '00',
    initBearingSec: '00',
    initBearingDecimal: '45.000000',
    initEasting: '1000.000',
    initNorthing: '1000.000',
    secondsPrecision: 'whole',
    toleranceConstantA: '60',
    stations: [
      { ...createBlankStation(), stationName: 'A', angleDeg: '97', angleMin: '39', angleSec: '25', angleDecimal: '97.656944', distance: '100.000' },
      { ...createBlankStation(), stationName: 'B', angleDeg: '112', angleMin: '06', angleSec: '40', angleDecimal: '112.111111', distance: '100.000' },
      { ...createBlankStation(), stationName: 'C', angleDeg: '125', angleMin: '58', angleSec: '56', angleDecimal: '125.982222', distance: '100.000' },
      { ...createBlankStation(), stationName: 'D', angleDeg: '105', angleMin: '40', angleSec: '06', angleDecimal: '105.668333', distance: '100.000' },
      { ...createBlankStation(), stationName: 'E', angleDeg: '98', angleMin: '34', angleSec: '14', angleDecimal: '98.570556', distance: '100.000' },
    ],
  };
}

export function buildEditableFormFromCalculation(
  project: TraverseProjectModel,
  res: TraverseComputationResult,
): EditableForm {
  const p = res.decimalPlaces;
  const fmtSigned = (v: number) => (v >= 0 ? `+${v.toFixed(p)}` : v.toFixed(p));
  const rows: EditableFormRow[] = res.stations.map(s => {
    const corrStr =
      res.secondsPrecision === 'whole' && res.versionUsed === 'advanced'
        ? `${s.wholeAngleCorrSec >= 0 ? '+' : ''}${s.wholeAngleCorrSec}"`
        : `${s.exactAngleCorrSec >= 0 ? '+' : ''}${s.exactAngleCorrSec.toFixed(2)}"`;
    return {
      sn: String(s.index + 1),
      station: s.stationName,
      observedAngle: s.obsAngleDms,
      correction: corrStr,
      adjustedAngle: s.corrAngleDms,
      line: s.lineName,
      bearing: s.bearingDms,
      distance: s.distance.toFixed(p),
      lat: fmtSigned(s.deltaNRaw),
      dep: fmtSigned(s.deltaERaw),
      corrLat: fmtSigned(s.corrNRaw),
      corrDep: fmtSigned(s.corrERaw),
      adjLat: fmtSigned(s.dispAdjDeltaN),
      adjDep: fmtSigned(s.dispAdjDeltaE),
      easting: s.dispEasting.toFixed(p),
      northing: s.dispNorthing.toFixed(p),
      elevation: s.elevation !== null ? s.elevation.toFixed(p) : '',
      remarks: s.remarks,
    };
  });

  if (res.stations.length > 0) {
    const first = res.stations[0];
    rows.push({
      sn: String(res.stations.length + 1),
      station: res.traverseType === 'closed_loop' ? first.stationName : 'END',
      observedAngle: '',
      correction: '',
      adjustedAngle: '',
      line: '',
      bearing: '',
      distance: '',
      lat: '',
      dep: '',
      corrLat: '',
      corrDep: '',
      adjLat: '',
      adjDep: '',
      easting: res.dispClosingEasting.toFixed(p),
      northing: res.dispClosingNorthing.toFixed(p),
      elevation: first.elevation !== null ? first.elevation.toFixed(p) : '',
      remarks: res.traverseType === 'closed_loop' ? 'Closing Station' : 'Terminal Station',
    });
  }

  return {
    topNote: 'For Academic & Survey Computation Purpose',
    organization: 'Council for Technical Education and Vocational Training (CTEVT)',
    institution: 'NARAYANI POLYTECHNIC INSTITUTE',
    location: project.location || 'Bharatpur-10, Chitwan',
    formTitle: 'Traverse Computation Form',
    subtitle: `${
      res.traverseType === 'closed_loop'
        ? 'Closed Loop'
        : res.traverseType === 'link'
        ? 'Link Traverse'
        : 'Open Traverse'
    } | ${res.adjustmentMethod === 'bowditch' ? 'Bowditch Rule' : 'Transit Rule'} | Unit: ${res.distanceUnit}`,
    projectName: project.projectName,
    date: project.computationDate,
    surveyor: project.computedBy,
    checkedBy: project.checkedBy,
    instrument: project.instrument,
    footerLeft: project.checkedBy.trim() ? `Checked By: ${project.checkedBy.trim()}` : 'Checked By: .................................',
    footerRight: 'Signature: .................................',
    locked: false,
    userEdited: false,
    rows,
  };
}

export function createDefaultPersistedState(): PersistedAppState {
  const sample = createSampleProject();
  return {
    activeProjectId: sample.id,
    projects: [sample],
    forms: {},
    history: [],
    selectedVersion: 'classic',
    darkMode: false,
    liveRecalc: true,
    activeTabIdx: 0,
    scrollOffsetY: 0,
    pdfOptions: {
      pageSize: 'A4',
      orientation: 'landscape',
    },
  };
}

/** Migrate legacy JSON format (from commit 7831ffc Flutter app) cleanly without data loss */
export function normalizeLoadedProject(raw: any, fallbackId = 'imported-proj'): TraverseProjectModel {
  const base = createBlankProject(raw?.id || fallbackId);
  const angleTypes: AngleType[] = ['interior', 'exterior', 'deflection', 'bearing', 'azimuth'];
  const obsDirs: ObsDirection[] = ['clockwise', 'anticlockwise'];
  const travDirs: TraverseDirection[] = ['clockwise', 'anticlockwise'];
  const adjMethods: AdjustmentMethod[] = ['bowditch', 'transit'];

  const mapEnum = <T extends string>(val: unknown, list: T[], def: T): T => {
    if (typeof val === 'number' && val >= 0 && val < list.length) {
      return list[val];
    }
    if (typeof val === 'string' && (list as string[]).includes(val)) {
      return val as T;
    }
    return def;
  };

  const stations: StationInputModel[] = Array.isArray(raw?.stations)
    ? raw.stations.map((s: any) => ({
        stationName: String(s?.stationName ?? ''),
        angleDeg: String(s?.angleDeg ?? ''),
        angleMin: String(s?.angleMin ?? ''),
        angleSec: String(s?.angleSec ?? ''),
        angleDecimal: String(s?.angleDecimal ?? ''),
        deflectionDir: typeof s?.deflectionDir === 'number' ? s.deflectionDir : 1,
        distance: String(s?.distance ?? ''),
        elevation: String(s?.elevation ?? ''),
        remarks: String(s?.remarks ?? ''),
      }))
    : base.stations;

  return {
    ...base,
    projectName: String(raw?.projectName ?? base.projectName),
    location: String(raw?.location ?? ''),
    instrument: String(raw?.instrument ?? ''),
    computedBy: String(raw?.computedBy ?? ''),
    checkedBy: String(raw?.checkedBy ?? ''),
    computationDate: String(raw?.computationDate ?? ''),
    initBearingDeg: String(raw?.initBearingDeg ?? ''),
    initBearingMin: String(raw?.initBearingMin ?? ''),
    initBearingSec: String(raw?.initBearingSec ?? ''),
    initBearingDecimal: String(raw?.initBearingDecimal ?? ''),
    initEasting: String(raw?.initEasting ?? ''),
    initNorthing: String(raw?.initNorthing ?? ''),
    initElevation: String(raw?.initElevation ?? ''),
    hasClosingBearing: Boolean(raw?.hasClosingBearing ?? false),
    endBearingDeg: String(raw?.endBearingDeg ?? ''),
    endBearingMin: String(raw?.endBearingMin ?? ''),
    endBearingSec: String(raw?.endBearingSec ?? ''),
    endBearingDecimal: String(raw?.endBearingDecimal ?? ''),
    hasClosingCoords: Boolean(raw?.hasClosingCoords ?? false),
    endEasting: String(raw?.endEasting ?? ''),
    endNorthing: String(raw?.endNorthing ?? ''),
    maxAngularMisclosureSec: String(raw?.maxAngularMisclosureSec ?? '300'),
    toleranceConstantA: String(raw?.toleranceConstantA ?? '60'),
    minRelativePrecision: String(raw?.minRelativePrecision ?? '0'),
    traverseType: raw?.traverseType ?? 'closed_loop',
    angleType: mapEnum(raw?.angleType, angleTypes, 'interior'),
    angleInputMode: raw?.angleInputMode ?? 'dms',
    distanceUnit: raw?.distanceUnit ?? 'm',
    secondsPrecision: raw?.secondsPrecision ?? 'decimal',
    obsDirection: mapEnum(raw?.obsDirection, obsDirs, 'clockwise'),
    traverseDirection: mapEnum(raw?.traverseDirection, travDirs, 'anticlockwise'),
    adjustmentMethod: mapEnum(raw?.adjustmentMethod, adjMethods, 'bowditch'),
    decimalPlaces: Math.min(6, Math.max(3, Number(raw?.decimalPlaces ?? 3) || 3)),
    stations,
  };
}
