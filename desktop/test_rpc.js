const assert = require('assert');
const { spawn } = require('child_process');
const fs = require('fs');
const os = require('os');
const path = require('path');

const binPath = path.join(__dirname, '..', 'build-cpp', process.platform === 'win32' ? 'traverse_backend.exe' : 'traverse_backend');
const tmpDir = fs.mkdtempSync(path.join(os.tmpdir(), 'trav-node-test-'));

const proc = spawn(binPath, ['--data-dir', tmpDir], { stdio: ['pipe', 'pipe', 'pipe'] });
let buf = '';
const queue = [];

proc.stdout.on('data', (chunk) => {
  buf += chunk.toString('utf8');
  let nl;
  while ((nl = buf.indexOf('\n')) !== -1) {
    const line = buf.slice(0, nl).trim();
    buf = buf.slice(nl + 1);
    if (queue.length) queue.shift().resolve(JSON.parse(line));
  }
});

function rpc(method, params = {}) {
  return new Promise((resolve, reject) => {
    queue.push({ resolve, reject });
    proc.stdin.write(JSON.stringify({ method, params }) + '\n');
  });
}

(async () => {
  try {
    const boot = await rpc('startupRestore', {});
    assert.strictEqual(boot.ok, true);
    assert.strictEqual(boot.result.isValid, true);
    assert.strictEqual(boot.result.validationPassed, true);
    assert.strictEqual(boot.result.validationStatus, 'PASS WITH WARNINGS');
    assert.strictEqual(boot.result.selfChecks.length, 16);
    assert.ok(boot.result.levelClosureStatus.includes('missing elevation at station C'));

    // Move known bearing to station index 2 ('C') instead of station 0 ('A')!
    const origBrgC = boot.result.stations[2].bearingDms;
    const modProj = JSON.parse(JSON.stringify(boot.project));
    modProj.hasInitBearing = false;
    modProj.stations.forEach((s) => { s.hasBearing = false; s.rawBearingText = ''; });
    modProj.stations[2].hasBearing = true;
    modProj.stations[2].rawBearingText = origBrgC;

    const comp = await rpc('compute', { project: modProj, workspace: boot.workspace, recordHistory: true });
    assert.strictEqual(comp.ok, true);
    assert.strictEqual(comp.result.isValid, true);
    assert.strictEqual(comp.result.referenceBearingIndex, 2);
    assert.strictEqual(comp.result.referenceStationName, 'C');
    assert.ok(Math.abs(comp.result.stations[0].bearingDeg - boot.result.stations[0].bearingDeg) < 1e-4);

    // Template + Parse roundtrip
    const tpl = await rpc('exportTemplateXlsx', {});
    assert.strictEqual(tpl.ok, true);
    const parsed = await rpc('parseSpreadsheet', { filename: tpl.filename, base64Bytes: tpl.base64 });
    assert.strictEqual(parsed.ok, true);
    assert.strictEqual(parsed.sheets.length, 1);

    // PDF generation
    const pdf = await rpc('exportFormPdf', {
      project: comp.project,
      headers: ['S.N', 'Station', 'Bearing', 'Distance', 'Easting', 'Northing'],
      rows: [['1', 'A', comp.result.stations[0].bearingDms, '120.000', '1000.000', '1000.000']],
      useA3: false,
      landscape: true
    });
    assert.strictEqual(pdf.ok, true);
    const pdfRaw = Buffer.from(pdf.base64, 'base64').toString('ascii', 0, 5);
    assert.strictEqual(pdfRaw, '%PDF-');

    // CSV closing row & N/A check
    const csvResp = await rpc('exportCsv', { project: comp.project });
    assert.strictEqual(csvResp.ok, true);
    const csvText = Buffer.from(csvResp.base64, 'base64').toString('utf8');
    assert.ok(csvText.includes(',N/A,No level obs'));
    assert.ok(csvText.includes('6,A,,,,,,,,,,,,,1000.000,1000.000,256.450,Closing'));

    // Hard Error blocking check
    const failProj = JSON.parse(JSON.stringify(comp.project));
    failProj.angularConstantA = 1.0;
    const failCsv = await rpc('exportCsv', { project: failProj });
    assert.strictEqual(failCsv.ok, false);
    assert.ok(failCsv.error.includes('VALIDATION FAILED'));

    console.log('NODE.JS <-> C++ BACKEND RPC TESTS PASSED!');
    proc.kill();
    fs.rmSync(tmpDir, { recursive: true, force: true });
    process.exit(0);
  } catch (err) {
    console.error(err);
    proc.kill();
    process.exit(1);
  }
})();
