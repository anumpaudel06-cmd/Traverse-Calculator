import * as XLSX from 'xlsx';
import { decomposeDms, parseFlexibleAngleText } from '../engine/traverseEngine';
import { utf8Encode } from './encoding';
import {
  AngleInputMode,
  EditableForm,
  StationInputModel,
  TraverseComputationResult,
  TraverseProjectModel,
} from '../types/traverse';

export interface ColumnMapping {
  hasHeader: boolean;
  stationCol: number | null;
  angleCol: number | null;
  degCol: number | null;
  minCol: number | null;
  secCol: number | null;
  distanceCol: number | null;
  eastingCol: number | null;
  northingCol: number | null;
  elevationCol: number | null;
  remarksCol: number | null;
}

export interface PreviewStationRow {
  sourceRowNum: number;
  stationName: string;
  angleRaw: string;
  deg: string;
  min: string;
  sec: string;
  distance: string;
  easting: string;
  northing: string;
  elevation: string;
  remarks: string;
  include: boolean;
  error: string | null;
}

export interface ImportSession {
  fileName: string;
  sheetNames: string[];
  selectedSheet: number;
  allSheets: string[][][];
  mapping: ColumnMapping;
  previewRows: PreviewStationRow[];
  startEasting: string;
  startNorthing: string;
  detectedDecimalMode: boolean;
}

export function validatePreviewRow(row: PreviewStationRow): PreviewStationRow {
  const errs: string[] = [];
  if (!row.stationName.trim()) {
    errs.push('Missing station name');
  }

  let angleOk = false;
  if (row.angleRaw.trim()) {
    try {
      parseFlexibleAngleText(row.angleRaw);
      angleOk = true;
    } catch {
      angleOk = false;
    }
  } else if (row.deg.trim()) {
    const d = Number(row.deg.trim());
    const m = row.min.trim() ? Number(row.min.trim()) : 0;
    const s = row.sec.trim() ? Number(row.sec.trim()) : 0;
    angleOk =
      Number.isInteger(d) &&
      Number.isInteger(m) &&
      m >= 0 &&
      m < 60 &&
      Number.isFinite(s) &&
      s >= 0 &&
      s < 60;
  }
  if (!angleOk) {
    errs.push('Invalid or missing angle');
  }

  const dist = Number(row.distance.trim());
  if (!row.distance.trim() || !Number.isFinite(dist) || dist <= 0) {
    errs.push('Distance must be > 0');
  }

  return {
    ...row,
    error: errs.length > 0 ? errs.join('; ') : null,
  };
}

export function autoDetectMapping(rows: string[][]): ColumnMapping {
  const map: ColumnMapping = {
    hasHeader: false,
    stationCol: null,
    angleCol: null,
    degCol: null,
    minCol: null,
    secCol: null,
    distanceCol: null,
    eastingCol: null,
    northingCol: null,
    elevationCol: null,
    remarksCol: null,
  };
  if (rows.length === 0) return map;

  const first = rows[0].map(c => c.toLowerCase().trim());
  const looksLikeHeader = first.some(
    h =>
      h.includes('station') ||
      h.includes('stn') ||
      h.includes('point') ||
      h.includes('angle') ||
      h.includes('dist') ||
      h.includes('bearing') ||
      h.includes('easting') ||
      h.includes('northing') ||
      h.includes('deg'),
  );
  map.hasHeader = looksLikeHeader;

  if (looksLikeHeader) {
    first.forEach((h, idx) => {
      if (map.stationCol === null && (h === 'station' || h === 'stn' || h.includes('station') || h.includes('point'))) {
        map.stationCol = idx;
      } else if (map.degCol === null && (h === 'deg' || h.includes('degree'))) {
        map.degCol = idx;
      } else if (map.minCol === null && (h === 'min' || h.includes('minute'))) {
        map.minCol = idx;
      } else if (map.secCol === null && (h === 'sec' || h.includes('second'))) {
        map.secCol = idx;
      } else if (
        map.angleCol === null &&
        (h.includes('angle') || h.includes('bearing') || h.includes('azimuth') || h.includes('dms'))
      ) {
        map.angleCol = idx;
      } else if (map.distanceCol === null && (h.includes('dist') || h.includes('length') || h === 'd')) {
        map.distanceCol = idx;
      } else if (map.eastingCol === null && (h.includes('east') || h === 'e' || h === 'x')) {
        map.eastingCol = idx;
      } else if (map.northingCol === null && (h.includes('north') || h === 'n' || h === 'y')) {
        map.northingCol = idx;
      } else if (map.elevationCol === null && (h.includes('elev') || h === 'z' || h === 'rl')) {
        map.elevationCol = idx;
      } else if (map.remarksCol === null && (h.includes('remark') || h.includes('note'))) {
        map.remarksCol = idx;
      }
    });
  } else {
    const maxCols = Math.max(...rows.map(r => r.length), 0);
    if (maxCols >= 1) map.stationCol = 0;
    if (maxCols >= 2) map.angleCol = 1;
    if (maxCols >= 3) map.distanceCol = 2;
    if (maxCols >= 4) map.remarksCol = 3;
  }

  return map;
}

export function buildPreviewFromSession(
  rows: string[][],
  mapping: ColumnMapping,
): { previewRows: PreviewStationRow[]; startEasting: string; startNorthing: string; detectedDecimalMode: boolean } {
  const startIdx = mapping.hasHeader && rows.length > 0 ? 1 : 0;
  const get = (r: string[], col: number | null) => (col !== null && col < r.length ? String(r[col] ?? '').trim() : '');

  const previewRows: PreviewStationRow[] = [];
  let startEasting = '';
  let startNorthing = '';
  let detectedDecimalMode = false;

  for (let i = startIdx; i < rows.length; i++) {
    const r = rows[i];
    if (r.every(c => !String(c ?? '').trim())) continue;

    const stationName = get(r, mapping.stationCol);
    const angleRaw = get(r, mapping.angleCol);
    let deg = get(r, mapping.degCol);
    let min = get(r, mapping.minCol);
    let sec = get(r, mapping.secCol);
    const distance = get(r, mapping.distanceCol);
    const easting = get(r, mapping.eastingCol);
    const northing = get(r, mapping.northingCol);
    const elevation = get(r, mapping.elevationCol);
    const remarks = get(r, mapping.remarksCol);

    if (!startEasting && easting) startEasting = easting;
    if (!startNorthing && northing) startNorthing = northing;

    if (angleRaw && !deg) {
      try {
        const parsed = parseFlexibleAngleText(angleRaw);
        if (/^[+-]?(\d+(\.\d*)?|\.\d+)$/.test(angleRaw)) {
          detectedDecimalMode = true;
        }
        const dec = decomposeDms(Math.abs(parsed), false);
        deg = parsed < 0 ? `-${dec.d}` : String(dec.d);
        min = String(dec.m);
        sec = dec.s.toFixed(2);
      } catch {
        // leave flagged
      }
    }

    const row = validatePreviewRow({
      sourceRowNum: i + 1,
      stationName,
      angleRaw,
      deg,
      min,
      sec,
      distance,
      easting,
      northing,
      elevation,
      remarks,
      include: true,
      error: null,
    });
    if (row.error !== null) {
      row.include = false;
    }
    previewRows.push(row);
  }

  return { previewRows, startEasting, startNorthing, detectedDecimalMode };
}

export function loadImportSessionFromBytes(fileName: string, bytes: Uint8Array): ImportSession {
  const wb = XLSX.read(bytes, { type: 'array' });
  const sheetNames = wb.SheetNames;
  if (!sheetNames || sheetNames.length === 0) {
    throw new Error('Spreadsheet contains no sheets.');
  }

  const allSheets: string[][][] = sheetNames.map(name => {
    const sheet = wb.Sheets[name];
    const aoa = XLSX.utils.sheet_to_json<any[]>(sheet, { header: 1, raw: false, defval: '' });
    return aoa
      .map(r => (Array.isArray(r) ? r.map(c => String(c ?? '').trim()) : []))
      .filter(r => r.some(c => c.length > 0));
  });

  let selectedSheet = allSheets.findIndex(rows => rows.length > 0);
  if (selectedSheet < 0) selectedSheet = 0;

  const mapping = autoDetectMapping(allSheets[selectedSheet]);
  const built = buildPreviewFromSession(allSheets[selectedSheet], mapping);

  return {
    fileName,
    sheetNames,
    selectedSheet,
    allSheets,
    mapping,
    ...built,
  };
}

export function previewRowsToStationInputs(
  session: ImportSession,
  onlyValid: boolean,
): { stations: StationInputModel[]; mode: AngleInputMode } {
  const out: StationInputModel[] = [];
  for (const row of session.previewRows) {
    if (!row.include) continue;
    if (onlyValid && row.error !== null) continue;

    let deg = row.deg;
    let min = row.min;
    let sec = row.sec;
    let dec = row.angleRaw;
    let deflectionDir = 1;

    if (row.angleRaw.trim()) {
      try {
        const val = parseFlexibleAngleText(row.angleRaw);
        const parts = decomposeDms(Math.abs(val), false);
        deg = String(parts.d);
        min = String(parts.m);
        sec = parts.s.toFixed(2);
        dec = val.toFixed(6);
        deflectionDir = val < 0 ? -1 : 1;
      } catch {
        // Keep raw
      }
    } else {
      const d = Number(row.deg.trim() || 0);
      const m = Number(row.min.trim() || 0);
      const s = Number(row.sec.trim() || 0);
      const decVal = Math.abs(d) + m / 60.0 + s / 3600.0;
      const signed = d < 0 ? -decVal : decVal;
      deg = String(Math.abs(d));
      min = String(m);
      sec = row.sec.trim() || '0';
      dec = signed.toFixed(6);
      deflectionDir = d < 0 ? -1 : 1;
    }

    out.push({
      stationName: row.stationName.trim(),
      angleDeg: deg,
      angleMin: min,
      angleSec: sec,
      angleDecimal: dec,
      deflectionDir,
      distance: row.distance.trim(),
      elevation: row.elevation.trim(),
      remarks: row.remarks.trim(),
    });
  }

  return {
    stations: out,
    mode: session.detectedDecimalMode ? 'decimal' : 'dms',
  };
}

export function buildTemplateXlsxBytes(): Uint8Array {
  const wb = XLSX.utils.book_new();
  const data = [
    ['Station', 'Angle (DMS or Decimal)', 'Distance', 'Easting', 'Northing', 'Elevation', 'Remarks'],
    ['A', '97°39\'25"', 120.0, 1000.0, 1000.0, 256.45, 'BM-1'],
    ['B', '112°06\'40"', 100.0, '', '', 257.12, ''],
    ['C', '125°58\'56"', 115.0, '', '', '', ''],
    ['D', '105°40\'06"', 107.73, '', '', 255.89, ''],
    ['E', '98°34\'14"', 108.165, '', '', 256.1, ''],
  ];
  const ws = XLSX.utils.aoa_to_sheet(data);
  XLSX.utils.book_append_sheet(wb, ws, 'Traverse_Template');
  return new Uint8Array(XLSX.write(wb, { type: 'array', bookType: 'xlsx' }));
}

export function buildFormWorkbookBytes(
  project: TraverseProjectModel,
  result: TraverseComputationResult | null,
  form: EditableForm,
): Uint8Array {
  const wb = XLSX.utils.book_new();

  const sheetData: any[][] = [
    ['', '', '', '', '', '', '', '', '', '', '', '', '', '', '', '', '', form.topNote],
    [form.organization],
    [form.institution],
    [form.location],
    [form.formTitle],
    [form.subtitle],
    [`Project: ${form.projectName}`, '', '', '', `Surveyor: ${form.surveyor}`, '', '', '', `Instrument: ${form.instrument}`, '', '', '', `Date: ${form.date}`],
    [],
    [
      'S.N', 'Station', 'Observed Angle', 'Correction', 'Adjusted Angle', 'Line', 'Bearing',
      'Distance', 'Latitude (ΔN)', 'Departure (ΔE)', 'Corr Lat', 'Corr Dep',
      'Adj Lat', 'Adj Dep', 'Easting', 'Northing', 'Elevation', 'Remarks',
    ],
    ...form.rows.map(r => [
      r.sn, r.station, r.observedAngle, r.correction, r.adjustedAngle, r.line, r.bearing,
      r.distance, r.lat, r.dep, r.corrLat, r.corrDep, r.adjLat, r.adjDep,
      r.easting, r.northing, r.elevation, r.remarks,
    ]),
    [],
    [form.footerLeft, '', '', '', '', '', '', '', '', '', '', '', '', '', form.footerRight],
  ];

  const ws = XLSX.utils.aoa_to_sheet(sheetData);
  ws['!merges'] = [
    { s: { r: 1, c: 0 }, e: { r: 1, c: 17 } },
    { s: { r: 2, c: 0 }, e: { r: 2, c: 17 } },
    { s: { r: 3, c: 0 }, e: { r: 3, c: 17 } },
    { s: { r: 4, c: 0 }, e: { r: 4, c: 17 } },
    { s: { r: 5, c: 0 }, e: { r: 5, c: 17 } },
  ];
  ws['!cols'] = [
    { wch: 6 }, { wch: 10 }, { wch: 16 }, { wch: 11 }, { wch: 16 }, { wch: 10 }, { wch: 16 },
    { wch: 12 }, { wch: 13 }, { wch: 13 }, { wch: 11 }, { wch: 11 }, { wch: 13 }, { wch: 13 },
    { wch: 14 }, { wch: 14 }, { wch: 12 }, { wch: 18 },
  ];
  XLSX.utils.book_append_sheet(wb, ws, 'Form');

  if (result && result.isValid) {
    const u = result.distanceUnit;
    const summaryRows: any[][] = [
      ['Traverse Computation Summary & Self-Checks'],
      ['Project', project.projectName],
      ['Version Mode', result.versionUsed === 'classic' ? 'Classic (7831ffc)' : 'New / Advanced'],
      ['Traverse Type', result.traverseType],
      ['Observed Angle Sum', result.sumObsDms],
      ['Theoretical Angle Sum', result.theoreticalSumDms],
      ['Misclosure (Theory - Obs)', `${result.misclosureDms} (${result.theoreticalMinusObservedSec >= 0 ? '+' : ''}${result.theoreticalMinusObservedSec.toFixed(2)}")`],
      ['Exact Equal Correction', `${result.exactCorrPerAngleSec >= 0 ? '+' : ''}${result.exactCorrPerAngleSec.toFixed(3)}" per angle`],
      ['Total Distance', `${result.totalDistance.toFixed(result.decimalPlaces)} ${u}`],
      ['Linear Misclosure', `${result.linearMisclosure.toFixed(4)} ${u}`],
      ['Precision Ratio', result.isExactClosure ? 'Exact' : result.relativePrecisionDenom > 0 ? `1:${result.relativePrecisionDenom.toFixed(0)}` : 'N/A'],
      ['Area', `${result.areaSqM.toFixed(4)} ${u === 'm' ? 'm²' : 'sq ft'} (${result.areaHectares.toFixed(6)} ${u === 'm' ? 'ha' : 'acres'})`],
      [],
      ['Self-Check Item', 'Status', 'Detail'],
      ...result.selfChecks.map(c => [c.label, c.status.toUpperCase(), c.detail]),
    ];
    const ws2 = XLSX.utils.aoa_to_sheet(summaryRows);
    ws2['!cols'] = [{ wch: 30 }, { wch: 14 }, { wch: 56 }];
    XLSX.utils.book_append_sheet(wb, ws2, 'Summary');
  }

  return new Uint8Array(XLSX.write(wb, { type: 'array', bookType: 'xlsx' }));
}

function csvEsc(v: string): string {
  if (v.includes(',') || v.includes('"') || v.includes('\n')) {
    return `"${v.replace(/"/g, '""')}"`;
  }
  return v;
}

export function buildCsvBytes(result: TraverseComputationResult): Uint8Array {
  const p = result.decimalPlaces;
  const u = result.distanceUnit;
  const lines = [
    `S.N,STATION,OBSERVED ANGLE,CORRECTION,CORRECTED ANGLES (DMS),LINE,BEARING (DMS),DISTANCE (${u}),Delta E (${u}),Corrected Delta E (${u}),Delta N (${u}),Corrected Delta N (${u}),Easting (${u}),Northing (${u}),Elevation (z),Remarks`,
  ];

  result.stations.forEach((st, i) => {
    lines.push(
      [
        String(i + 1),
        st.stationName,
        st.obsAngleDms,
        `${st.exactAngleCorrSec >= 0 ? '+' : ''}${st.exactAngleCorrSec.toFixed(2)}"`,
        st.corrAngleDms,
        st.lineName,
        st.bearingDms,
        st.distance.toFixed(p),
        st.deltaERaw.toFixed(p),
        st.dispAdjDeltaE.toFixed(p),
        st.deltaNRaw.toFixed(p),
        st.dispAdjDeltaN.toFixed(p),
        st.dispEasting.toFixed(p),
        st.dispNorthing.toFixed(p),
        st.elevation !== null ? st.elevation.toFixed(p) : '',
        st.remarks,
      ]
        .map(csvEsc)
        .join(','),
    );
  });

  if (result.stations.length > 0) {
    const first = result.stations[0];
    lines.push(
      [
        String(result.stations.length + 1),
        result.traverseType === 'closed_loop' ? first.stationName : 'END',
        '', '', '', '', '', '', '', '', '', '',
        result.dispClosingEasting.toFixed(p),
        result.dispClosingNorthing.toFixed(p),
        first.elevation !== null ? first.elevation.toFixed(p) : '',
        '',
      ]
        .map(csvEsc)
        .join(','),
    );
  }

  const body = utf8Encode(lines.join('\n') + '\n');
  const out = new Uint8Array(3 + body.length);
  out.set([0xef, 0xbb, 0xbf], 0);
  out.set(body, 3);
  return out;
}
