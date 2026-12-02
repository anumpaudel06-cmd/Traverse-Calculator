import { EditableForm, PdfOptions, TraverseComputationResult } from '../types/traverse';
import { utf8Encode } from './encoding';

function pdfEsc(s: string): string {
  const mapped = s
    .replace(/Δ/g, 'd')
    .replace(/Σ/g, 'Sum ')
    .replace(/ß/g, 'B')
    .replace(/β/g, 'B')
    .replace(/α/g, 'a')
    .replace(/±/g, '+/-')
    .replace(/√/g, 'sqrt')
    .replace(/²/g, '^2')
    .replace(/³/g, '^3')
    .replace(/…/g, '...')
    .replace(/→/g, '->')
    .replace(/≈/g, '~=')
    .replace(/×/g, 'x');

  let out = '';
  for (let i = 0; i < mapped.length; i++) {
    const ch = mapped[i];
    const code = mapped.charCodeAt(i);
    if (ch === '\\' || ch === '(' || ch === ')') {
      out += '\\' + ch;
    } else if (ch === '°' || code === 0x00b0) {
      out += '\\260';
    } else if (code >= 0x20 && code <= 0x7e) {
      out += ch;
    } else {
      out += '?';
    }
  }
  return out;
}

function truncateChars(s: string, maxChars: number): string {
  if (s.length <= maxChars) return s;
  if (maxChars > 2) return s.slice(0, maxChars - 2) + '..';
  return s.slice(0, maxChars);
}

export function buildFormPdfBytes(
  form: EditableForm,
  result: TraverseComputationResult | null,
  opts: PdfOptions,
): Uint8Array {
  const baseW = opts.pageSize === 'A4' ? 595.28 : 841.89;
  const baseH = opts.pageSize === 'A4' ? 841.89 : 1190.55;
  const pageW = opts.orientation === 'portrait' ? baseW : baseH;
  const pageH = opts.orientation === 'portrait' ? baseH : baseW;

  const margin = 24.0;
  const usableW = pageW - margin * 2.0;

  const rawWeights = [3.2, 5.8, 9.0, 5.2, 9.0, 9.0, 6.6, 6.4, 6.4, 6.0, 6.0, 6.6, 6.6, 7.6, 7.6, 8.2];
  const headers = [
    'S.N', 'Stn', 'Obs Ang', 'Corr', 'Adj Ang', 'Bearing', 'Dist', 'Lat', 'Dep',
    'cLat', 'cDep', 'AdjLat', 'AdjDep', 'Easting', 'Northing', 'Remarks',
  ];
  const weightSum = rawWeights.reduce((a, b) => a + b, 0);
  const colWidths = rawWeights.map(w => (usableW * w) / weightSum);

  const fontSize =
    opts.pageSize === 'A3' ? 8.0 : opts.orientation === 'landscape' ? 6.6 : 5.0;
  const rowH = opts.pageSize === 'A3' ? 18.0 : 15.0;
  const headerBlockH = 98.0;
  const tableHeaderH = 20.0;
  const footerBlockH = 56.0;
  const bodyTop = pageH - margin - headerBlockH;
  const bodyBottom = margin + footerBlockH;
  const rowsPerPage = Math.max(5, Math.floor((bodyTop - tableHeaderH - bodyBottom) / rowH));

  const totalRows = Math.max(1, form.rows.length);
  const pageCount = Math.ceil(totalRows / rowsPerPage);

  const pageStreams: string[] = [];
  for (let pageIdx = 0; pageIdx < pageCount; pageIdx++) {
    let s = '';
    const titleY = pageH - margin - 12.0;

    if (form.organization.trim()) {
      s += `BT /F2 9.5 Tf ${margin.toFixed(2)} ${titleY.toFixed(2)} Td (${pdfEsc(form.organization)}) Tj ET\n`;
    }
    if (form.institution.trim()) {
      s += `BT /F2 11 Tf ${margin.toFixed(2)} ${(titleY - 13).toFixed(2)} Td (${pdfEsc(form.institution)}) Tj ET\n`;
    }
    s += `BT /F2 12 Tf ${margin.toFixed(2)} ${(titleY - 27).toFixed(2)} Td (${pdfEsc(form.formTitle)}) Tj ET\n`;
    if (form.subtitle.trim()) {
      s += `BT /F1 8 Tf ${margin.toFixed(2)} ${(titleY - 39).toFixed(2)} Td (${pdfEsc(form.subtitle)}) Tj ET\n`;
    }

    const pageTag = `Page ${pageIdx + 1} / ${pageCount}`;
    s += `BT /F1 8 Tf ${(pageW - margin - 65).toFixed(2)} ${titleY.toFixed(2)} Td (${pdfEsc(pageTag)}) Tj ET\n`;

    s += `BT /F1 8 Tf ${margin.toFixed(2)} ${(titleY - 54).toFixed(2)} Td (Project: ${pdfEsc(form.projectName)}   |   Location: ${pdfEsc(form.location)}) Tj ET\n`;
    s += `BT /F1 8 Tf ${margin.toFixed(2)} ${(titleY - 66).toFixed(2)} Td (Surveyor: ${pdfEsc(form.surveyor)}   |   Instrument: ${pdfEsc(form.instrument)}   |   Date: ${pdfEsc(form.date)}) Tj ET\n`;

    if (result && result.isValid) {
      const p = result.decimalPlaces;
      const u = result.distanceUnit;
      const precTxt = result.isExactClosure
        ? 'Exact'
        : result.relativePrecisionDenom > 0
        ? `1:${result.relativePrecisionDenom.toFixed(0)}`
        : 'N/A';
      s += `BT /F1 7.6 Tf ${margin.toFixed(2)} ${(titleY - 79).toFixed(2)} Td (Dist: ${result.totalDistance.toFixed(p)} ${u} | Ang Misc: ${
        result.theoreticalMinusObservedSec >= 0 ? '+' : ''
      }${result.theoreticalMinusObservedSec.toFixed(2)}" | Lin Misc: ${result.linearMisclosure.toFixed(4)} ${u} | Precision: ${precTxt} | Area: ${result.areaSqM.toFixed(3)} ${
        u === 'm' ? 'm^2' : 'sq ft'
      }) Tj ET\n`;
    }

    const thBottom = bodyTop - tableHeaderH;
    s += `0.92 0.94 0.97 rg\n${margin.toFixed(2)} ${thBottom.toFixed(2)} ${usableW.toFixed(2)} ${tableHeaderH.toFixed(2)} re f\n`;
    s += `0 0 0 rg 0.5 w\n${margin.toFixed(2)} ${thBottom.toFixed(2)} ${usableW.toFixed(2)} ${tableHeaderH.toFixed(2)} re S\n`;

    let x = margin;
    for (let ci = 0; ci < headers.length; ci++) {
      const cw = colWidths[ci];
      s += `${x.toFixed(2)} ${thBottom.toFixed(2)} m ${x.toFixed(2)} ${bodyTop.toFixed(2)} l S\n`;
      const textY = thBottom + (tableHeaderH - fontSize) * 0.5 + 1.0;
      s += `BT /F2 ${fontSize.toFixed(1)} Tf ${(x + 2).toFixed(2)} ${textY.toFixed(2)} Td (${pdfEsc(headers[ci])}) Tj ET\n`;
      x += cw;
    }

    const startRow = pageIdx * rowsPerPage;
    const endRow = Math.min((pageIdx + 1) * rowsPerPage, form.rows.length);
    let curTop = thBottom;

    for (let ri = startRow; ri < endRow; ri++) {
      const row = form.rows[ri];
      const curBottom = curTop - rowH;
      s += `0.4 w 0.2 0.2 0.2 RG\n${margin.toFixed(2)} ${curBottom.toFixed(2)} ${usableW.toFixed(2)} ${rowH.toFixed(2)} re S\n`;
      const vals = [
        row.sn, row.station, row.observedAngle, row.correction, row.adjustedAngle, row.bearing,
        row.distance, row.lat, row.dep, row.corrLat, row.corrDep, row.adjLat, row.adjDep,
        row.easting, row.northing, row.remarks,
      ];
      let cx = margin;
      for (let ci = 0; ci < vals.length; ci++) {
        const cw = colWidths[ci];
        s += `${cx.toFixed(2)} ${curBottom.toFixed(2)} m ${cx.toFixed(2)} ${curTop.toFixed(2)} l S\n`;
        const maxChars = Math.max(3, Math.floor((cw - 3) / (fontSize * 0.52)));
        const text = truncateChars(vals[ci] || '', maxChars);
        const textY = curBottom + (rowH - fontSize) * 0.5 + 1.0;
        s += `0 0 0 rg\nBT /F1 ${fontSize.toFixed(1)} Tf ${(cx + 2).toFixed(2)} ${textY.toFixed(2)} Td (${pdfEsc(text)}) Tj ET\n`;
        cx += cw;
      }
      curTop = curBottom;
    }

    const footY = margin + 20.0;
    s += `BT /F2 8.5 Tf ${margin.toFixed(2)} ${footY.toFixed(2)} Td (${pdfEsc(form.footerLeft)}) Tj ET\n`;
    s += `BT /F2 8.5 Tf ${(pageW - margin - 160).toFixed(2)} ${footY.toFixed(2)} Td (${pdfEsc(form.footerRight)}) Tj ET\n`;

    pageStreams.push(s);
  }

  const objects: string[] = [];
  objects.push('<< /Type /Catalog /Pages 2 0 R >>');
  const kids = Array.from({ length: pageCount }, (_, i) => `${5 + 2 * i} 0 R`).join(' ');
  objects.push(`<< /Type /Pages /Kids [${kids}] /Count ${pageCount} >>`);
  objects.push('<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>');
  objects.push('<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>');

  for (let i = 0; i < pageStreams.length; i++) {
    const stream = pageStreams[i];
    const contentObjNum = 6 + 2 * i;
    objects.push(
      `<< /Type /Page /Parent 2 0 R /MediaBox [0 0 ${pageW.toFixed(2)} ${pageH.toFixed(2)}] /Resources << /Font << /F1 3 0 R /F2 4 0 R >> >> /Contents ${contentObjNum} 0 R >>`,
    );
    objects.push(`<< /Length ${stream.length} >>\nstream\n${stream}endstream`);
  }

  const chunks: Uint8Array[] = [];
  let totalLen = 0;
  const pushStr = (str: string) => {
    const b = utf8Encode(str);
    chunks.push(b);
    totalLen += b.length;
  };
  const pushRaw = (b: Uint8Array) => {
    chunks.push(b);
    totalLen += b.length;
  };

  pushStr('%PDF-1.4\n');
  pushRaw(new Uint8Array([0x25, 0xe2, 0xe3, 0xcf, 0xd3, 0x0a]));

  const offsets: number[] = [0];
  for (let i = 0; i < objects.length; i++) {
    offsets.push(totalLen);
    pushStr(`${i + 1} 0 obj\n${objects[i]}\nendobj\n`);
  }

  const xrefOffset = totalLen;
  pushStr(`xref\n0 ${objects.length + 1}\n`);
  pushStr('0000000000 65535 f \n');
  for (let i = 1; i < offsets.length; i++) {
    pushStr(`${String(offsets[i]).padStart(10, '0')} 00000 n \n`);
  }
  pushStr(`trailer\n<< /Size ${objects.length + 1} /Root 1 0 R >>\nstartxref\n${xrefOffset}\n%%EOF\n`);

  const out = new Uint8Array(totalLen);
  let pos = 0;
  for (const c of chunks) {
    out.set(c, pos);
    pos += c.length;
  }
  return out;
}
