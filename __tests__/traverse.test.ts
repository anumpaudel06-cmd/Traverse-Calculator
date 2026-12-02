import {
  computeTraverseAdvanced,
  computeTraverseForVersion,
  computeTraverseLegacy,
  convertBearing,
  distributeWholeSeconds,
} from '../src/engine/traverseEngine';
import {
  buildEditableFormFromCalculation,
  createBlankStation,
  createSampleProject,
  createSection11TestProject,
  normalizeLoadedProject,
} from '../src/types/traverse';
import {
  buildCsvBytes,
  buildFormWorkbookBytes,
  buildTemplateXlsxBytes,
  loadImportSessionFromBytes,
  previewRowsToStationInputs,
} from '../src/utils/excelHandler';
import { buildFormPdfBytes } from '../src/utils/pdfGenerator';
import { utf8Decode } from '../src/utils/encoding';

describe('Traverse Engine - Classic (7831ffc) & Advanced Upgrades', () => {
  test('Classic 7831ffc closed loop sample (Bowditch & Transit)', () => {
    const sample = createSampleProject();
    const res = computeTraverseLegacy(sample);
    expect(res.isValid).toBe(true);
    expect(res.stations).toHaveLength(5);
    expect(res.totalDistance).toBeCloseTo(550.895, 3);
    expect(Math.abs(res.sumAdjDeltaERaw)).toBeLessThan(1e-9);
    expect(Math.abs(res.sumAdjDeltaNRaw)).toBeLessThan(1e-9);
    expect(res.sumDispAdjDeltaE).toBeCloseTo(0, 6);
    expect(res.sumDispAdjDeltaN).toBeCloseTo(0, 6);
    expect(res.areaSqM).toBeGreaterThan(10000);

    const transitSample = { ...sample, adjustmentMethod: 'transit' as const };
    const resTransit = computeTraverseLegacy(transitSample);
    expect(resTransit.isValid).toBe(true);
    expect(Math.abs(resTransit.sumAdjDeltaERaw)).toBeLessThan(1e-9);
    expect(Math.abs(resTransit.sumAdjDeltaNRaw)).toBeLessThan(1e-9);
  });

  test('Section 11 exact 5-sided test data passes both exact & whole-second checks', () => {
    const proj = createSection11TestProject();
    const res = computeTraverseAdvanced(proj);
    expect(res.isValid).toBe(true);
    expect(res.stations).toHaveLength(5);

    // Observed sum = 539° 59' 21"
    expect(res.sumObsAnglesDeg).toBeCloseTo(539 + 59 / 60 + 21 / 3600, 7);
    expect(res.sumObsDms).toBe(`539° 59' 21"`);

    // Theoretical sum = 540° 00' 00"
    expect(res.theoreticalAngleSumDeg).toBeCloseTo(540, 8);
    expect(res.theoreticalSumDms).toBe(`540° 00' 00"`);

    // Misclosure (Theory - Observed) = +39"
    expect(res.theoreticalMinusObservedSec).toBeCloseTo(39.0, 5);
    expect(res.exactCorrPerAngleSec).toBeCloseTo(7.8, 5);

    // Whole-second largest-remainder distribution sums strictly to +39
    expect(res.wholeCorrDistribution).toEqual([8, 8, 8, 8, 7]);
    expect(res.wholeCorrDistribution.reduce((a, b) => a + b, 0)).toBe(39);

    // Adjusted angles sum strictly to 540° 00' 00"
    expect(res.sumCorrWholeDms).toBe(`540° 00' 00"`);
    expect(res.sumCorrExactDms).toBe(`540° 00' 00.00"`);
    expect(res.angularPass).toBe(true);
    expect(res.selfChecks.some(c => c.status === 'fail')).toBe(false);
  });

  test('distributeWholeSeconds handles positive, negative, and zero misclosures', () => {
    expect(distributeWholeSeconds(39, 5)).toEqual([8, 8, 8, 8, 7]);
    expect(distributeWholeSeconds(-39, 5)).toEqual([-8, -8, -8, -8, -7]);
    expect(distributeWholeSeconds(0, 4)).toEqual([0, 0, 0, 0]);
  });

  test('Open and Link traverse computation in Advanced mode', () => {
    const openProj = {
      ...createSampleProject(),
      traverseType: 'open' as const,
      angleType: 'bearing' as const,
      stations: [
        { ...createBlankStation(), stationName: 'A', angleDeg: '45', angleMin: '0', angleSec: '0', distance: '100' },
        { ...createBlankStation(), stationName: 'B', angleDeg: '135', angleMin: '0', angleSec: '0', distance: '100' },
      ],
    };
    const openRes = computeTraverseForVersion(openProj, 'advanced');
    expect(openRes.isValid).toBe(true);
    expect(openRes.closingEastingRaw).toBeCloseTo(1000 + Math.SQRT2 * 100, 4);
    expect(openRes.closingNorthingRaw).toBeCloseTo(1000, 4);

    const linkProj = {
      ...openProj,
      traverseType: 'link' as const,
      hasClosingCoords: true,
      endEasting: '1141.4214',
      endNorthing: '1000.0000',
    };
    const linkRes = computeTraverseForVersion(linkProj, 'advanced');
    expect(linkRes.isValid).toBe(true);
    expect(Math.abs(linkRes.sumAdjDeltaNRaw)).toBeLessThan(1e-6);
  });

  test('Bearing converter converts quadrantal, WCB, and decimal degrees', () => {
    const conv = convertBearing(`N 72°15'20" E`);
    expect(conv.decimalDeg).toBeCloseTo(72 + 15 / 60 + 20 / 3600, 7);
    expect(conv.quadrantal).toContain('N 72°');
    expect(conv.backBearingDms).toContain('252°');
  });

  test('Legacy JSON migration from 7831ffc enum indices preserves all data', () => {
    const legacyRaw = {
      projectName: 'Old CTEVT Survey',
      angleType: 0,
      obsDirection: 0,
      traverseDirection: 1,
      adjustmentMethod: 1,
      decimalPlaces: 4,
      stations: [
        { stationName: 'A', angleDeg: '100', angleMin: '0', angleSec: '0', distance: '50' },
      ],
    };
    const migrated = normalizeLoadedProject(legacyRaw);
    expect(migrated.angleType).toBe('interior');
    expect(migrated.obsDirection).toBe('clockwise');
    expect(migrated.traverseDirection).toBe('anticlockwise');
    expect(migrated.adjustmentMethod).toBe('transit');
    expect(migrated.decimalPlaces).toBe(4);
    expect(migrated.stations[0].stationName).toBe('A');
  });

  test('Excel Template, Form export, Import preview, CSV, and PDF Form generation', () => {
    const tmpl = buildTemplateXlsxBytes();
    expect(tmpl.length).toBeGreaterThan(200);

    const session = loadImportSessionFromBytes('Traverse_Template.xlsx', tmpl);
    expect(session.previewRows.length).toBe(5);
    expect(session.previewRows.every(r => r.error === null)).toBe(true);

    const imported = previewRowsToStationInputs(session, true);
    expect(imported.stations).toHaveLength(5);

    const proj = createSection11TestProject();
    const res = computeTraverseAdvanced(proj);
    const form = buildEditableFormFromCalculation(proj, res);
    expect(form.formTitle).toBe('Traverse Computation Form');

    const wbBytes = buildFormWorkbookBytes(proj, res, form);
    expect(wbBytes.length).toBeGreaterThan(500);

    const csvBytes = buildCsvBytes(res);
    const csvText = utf8Decode(csvBytes);
    expect(csvText).toContain('STATION');
    expect(csvText).toContain('97');

    const pdfBytes = buildFormPdfBytes(form, res, { pageSize: 'A4', orientation: 'landscape' });
    const pdfText = Array.from(pdfBytes, b => String.fromCharCode(b)).join('');
    expect(pdfText.startsWith('%PDF-1.4')).toBe(true);
    expect(pdfText).toContain('Traverse Computation Form');
    expect(pdfText).not.toContain('CTEVT Form');
  });
});
