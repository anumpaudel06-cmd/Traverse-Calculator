(function () {
  const { callBackend, pickTextFile, pickBinaryFile, saveTextFile, saveBinaryFile, printPage } = window.AppBridge;

  let state = {
    workspace: { activeTab: 0, themeMode: 'system', engineVersion: 1, liveRecalc: true, pdfA3: false, pdfLandscape: true, scrollPositions: {} },
    project: null,
    result: null,
    projects: [],
    history: []
  };

  let undoStack = [];
  let redoStack = [];
  let liveTimer = null;
  let saveTimer = null;
  let selectedFormCell = null; // { r, c }

  // Plot pan/zoom state
  let plotZoom = 1.0;
  let plotPan = { x: 0, y: 0 };
  let plotDrag = null;

  // Import wizard state
  let impSheets = [];
  let impParsedRows = [];

  const $ = (id) => document.getElementById(id);

  function showToast(msg, isError = false) {
    const t = $('toast');
    t.textContent = msg;
    t.style.background = isError ? '#991b1b' : '#111827';
    t.classList.remove('hidden');
    clearTimeout(t._tid);
    t._tid = setTimeout(() => t.classList.add('hidden'), 3200);
  }

  function pushUndoSnapshot() {
    if (!state.project) return;
    undoStack.push(JSON.stringify(state.project));
    if (undoStack.length > 50) undoStack.shift();
    redoStack = [];
    updateUndoButtons();
  }

  function updateUndoButtons() {
    $('btnUndo').disabled = undoStack.length === 0;
    $('btnRedo').disabled = redoStack.length === 0;
  }

  function undo() {
    if (!undoStack.length) return;
    redoStack.push(JSON.stringify(state.project));
    state.project = JSON.parse(undoStack.pop());
    updateUndoButtons();
    renderProjectInputs();
    runCompute(false);
  }

  function redo() {
    if (!redoStack.length) return;
    undoStack.push(JSON.stringify(state.project));
    state.project = JSON.parse(redoStack.pop());
    updateUndoButtons();
    renderProjectInputs();
    runCompute(false);
  }

  function applyTheme(mode) {
    document.body.setAttribute('data-theme', mode || 'system');
    $('themeSelect').value = mode || 'system';
    drawPlot();
  }

  function switchTab(idx) {
    state.workspace.activeTab = idx;
    document.querySelectorAll('.tab-btn').forEach((b, i) => b.classList.toggle('active', i === idx));
    document.querySelectorAll('.tab-pane').forEach((p, i) => p.classList.toggle('active', i === idx));
    if (idx === 3) drawPlot();
    if (idx === 4) runComparison();
    scheduleSaveState();
  }

  function updateVersionUI() {
    const isLeg = state.workspace.engineVersion === 0;
    const btn = $('btnVersionToggle');
    btn.textContent = isLeg ? 'Legacy / Classic' : 'New / Advanced';
    btn.classList.toggle('legacy', isLeg);
  }

  function scheduleSaveState() {
    clearTimeout(saveTimer);
    saveTimer = setTimeout(async () => {
      try {
        state.workspace.scrollPositions = { main: $('mainScroll').scrollTop };
        await callBackend('saveState', { project: state.project, workspace: state.workspace });
      } catch {}
    }, 300);
  }

  function scheduleCompute() {
    scheduleSaveState();
    if (!state.workspace.liveRecalc) return;
    clearTimeout(liveTimer);
    liveTimer = setTimeout(() => runCompute(false), 140);
  }

  async function runCompute(recordHistory = false) {
    if (!state.project) return;
    state.project.engineVersion = state.workspace.engineVersion;
    const resp = await callBackend('compute', {
      project: state.project,
      workspace: state.workspace,
      recordHistory
    });
    if (!resp.ok) {
      showToast(resp.error || 'Computation failed', true);
      return;
    }
    state.project = resp.project;
    state.result = resp.result;
    renderAllResults();
  }

  function bindConfigInputs() {
    const mapText = [
      ['pProjectName', 'projectName'], ['pLocation', 'location'], ['pDate', 'computationDate'],
      ['pSurveyor', 'surveyor'], ['pInstrument', 'instrument'], ['pComputedBy', 'computedBy'],
      ['pCheckedBy', 'checkedBy']
    ];
    mapText.forEach(([id, key]) => {
      $(id).addEventListener('input', () => {
        state.project[key] = $(id).value;
        scheduleCompute();
      });
    });

    const mapNum = [
      ['pInitE', 'initEasting'], ['pInitN', 'initNorthing'], ['pEndE', 'endEasting'],
      ['pEndN', 'endNorthing'], ['pAngA', 'angularConstantA'], ['pLegacyMax', 'maxAngularMisclosureSec'],
      ['pMinPrec', 'minRelativePrecision'], ['pCoordTol', 'coordClosureTol'], ['pLevelTol', 'levelClosureConstM']
    ];
    mapNum.forEach(([id, key]) => {
      $(id).addEventListener('input', () => {
        const v = parseFloat($(id).value);
        state.project[key] = Number.isFinite(v) ? v : 0;
        scheduleCompute();
      });
    });

    $('pInitZ').addEventListener('input', () => {
      const raw = $('pInitZ').value.trim();
      state.project.hasInitElevation = raw !== '';
      state.project.initElevation = raw === '' ? 0 : (parseFloat(raw) || 0);
      scheduleCompute();
    });

    const mapSelect = [
      ['pTraverseType', 'traverseType'], ['pAngleType', 'angleType'],
      ['pAngleInputMode', 'angleInputMode'], ['pAngPrecMode', 'angularPrecisionMode'],
      ['pObsDir', 'obsDirection'], ['pTravDir', 'traverseDirection'],
      ['pAdjMethod', 'adjustmentMethod'], ['pDistUnit', 'distanceUnit'],
      ['pDecimals', 'decimalPlaces']
    ];
    mapSelect.forEach(([id, key]) => {
      $(id).addEventListener('change', () => {
        pushUndoSnapshot();
        state.project[key] = parseInt($(id).value, 10);
        renderObsTable();
        runCompute(false);
      });
    });
  }

  function renderProjectInputs() {
    const p = state.project;
    if (!p) return;
    $('pProjectName').value = p.projectName || '';
    $('pLocation').value = p.location || '';
    $('pDate').value = p.computationDate || '';
    $('pSurveyor').value = p.surveyor || '';
    $('pInstrument').value = p.instrument || '';
    $('pComputedBy').value = p.computedBy || '';
    $('pCheckedBy').value = p.checkedBy || '';
    $('pTraverseType').value = String(p.traverseType ?? 0);
    $('pAngleType').value = String(p.angleType ?? 0);
    $('pAngleInputMode').value = String(p.angleInputMode ?? 0);
    $('pAngPrecMode').value = String(p.angularPrecisionMode ?? 0);
    $('pObsDir').value = String(p.obsDirection ?? 0);
    $('pTravDir').value = String(p.traverseDirection ?? 1);
    $('pAdjMethod').value = String(p.adjustmentMethod ?? 0);
    $('pDistUnit').value = String(p.distanceUnit ?? 0);
    $('pDecimals').value = String(p.decimalPlaces ?? 3);
    $('pInitE').value = p.initEasting ?? 1000;
    $('pInitN').value = p.initNorthing ?? 1000;
    $('pInitZ').value = p.hasInitElevation ? String(p.initElevation ?? '') : '';
    $('pEndE').value = p.endEasting ?? 1000;
    $('pEndN').value = p.endNorthing ?? 1000;
    $('pAngA').value = p.angularConstantA ?? 15;
    $('pLegacyMax').value = p.maxAngularMisclosureSec ?? 300;
    $('pMinPrec').value = p.minRelativePrecision ?? 0;
    $('pCoordTol').value = p.coordClosureTol ?? 0.001;
    $('pLevelTol').value = p.levelClosureConstM ?? 0.005;

    const isLink = (p.traverseType === 1);
    document.querySelectorAll('.link-only').forEach(el => el.classList.toggle('hidden', !isLink));
    renderObsTable();
  }

  function renderObsTable() {
    const p = state.project;
    const isLink = (p.traverseType === 1);
    document.querySelectorAll('.link-only').forEach(el => el.classList.toggle('hidden', !isLink));

    const isDD = (p.angleInputMode === 1);
    const isDefl = (p.angleType === 2);
    const isDirect = (p.angleType === 3 || p.angleType === 4);
    const u = (p.distanceUnit === 1) ? 'ft' : 'm';

    const hdrs = ['S.N', 'Point ID', 'Station'];
    if (isDD || isDirect) {
      hdrs.push(isDirect ? 'Bearing / Azimuth' : 'Angle (DD)');
    } else {
      hdrs.push('Deg (°)', "Min (')", 'Sec (")');
      if (isDefl) hdrs.push('Dir');
    }
    if (!isDirect) {
      hdrs.push('Bearing (Any Station)', 'Calc. Bearing');
    }
    hdrs.push(`Distance (${u})`, `Elev (${u})`, 'Remarks', '');
    $('obsHeadRow').innerHTML = hdrs.map(h => `<th>${esc(h)}</th>`).join('');

    const tbody = $('obsBody');
    tbody.innerHTML = '';

    p.stations.forEach((st, idx) => {
      const tr = document.createElement('tr');
      const resSt = (state.result && state.result.isValid && state.result.stations[idx]) ? state.result.stations[idx] : null;

      let html = `<td>${idx + 1}</td>`;
      html += `<td><input data-k="pointId" value="${escAttr(st.pointId || '')}" style="width:62px"></td>`;
      html += `<td><input data-k="stationName" value="${escAttr(st.stationName || '')}" style="width:74px"></td>`;

      if (isDD || isDirect) {
        const val = (isDirect && st.rawAngleText) ? st.rawAngleText : (st.angleDecimalDeg ?? 0);
        html += `<td><input data-k="angleFull" value="${escAttr(String(val))}" style="width:130px" placeholder="DD or DMS/QB"></td>`;
      } else {
        html += `<td><input type="number" data-k="angleDeg" value="${st.angleDeg ?? 0}" style="width:58px"></td>`;
        html += `<td><input type="number" data-k="angleMin" value="${st.angleMin ?? 0}" style="width:54px"></td>`;
        html += `<td><input type="number" step="any" data-k="angleSec" value="${st.angleSec ?? 0}" style="width:68px"></td>`;
        if (isDefl) {
          html += `<td><select data-k="deflectionDir" style="width:64px">
            <option value="1" ${st.deflectionDir >= 0 ? 'selected' : ''}>R (+)</option>
            <option value="-1" ${st.deflectionDir < 0 ? 'selected' : ''}>L (-)</option>
          </select></td>`;
        }
      }

      if (!isDirect) {
        const brgText = st.hasBearing ? (st.rawBearingText || `${st.bearingDeg || 0}° ${st.bearingMin || 0}' ${st.bearingSec || 0}"`) : '';
        html += `<td><input data-k="bearing" value="${escAttr(brgText)}" style="width:135px" placeholder="Optional (e.g. 72 15 20)"></td>`;
        let calcBadge = '<span class="muted">—</span>';
        if (resSt) {
          const refTag = resSt.isReferenceBearing ? '<span class="pill pill-info">REF</span> ' : '';
          let chkTag = '';
          if (resSt.hasKnownBearingCheck) {
            const ok = Math.abs(resSt.bearingCheckDiffSec) < 5;
            chkTag = ` <span class="pill ${ok ? 'pill-pass' : 'pill-fail'}">${resSt.bearingCheckDiffSec >= 0 ? '+' : ''}${resSt.bearingCheckDiffSec.toFixed(1)}"</span>`;
          }
          calcBadge = `<div class="brg-computed-cell">${refTag}${esc(resSt.bearingDms)}${chkTag}</div>`;
        }
        html += `<td data-calc-brg="${idx}">${calcBadge}</td>`;
      }

      html += `<td><input type="number" step="any" data-k="distance" value="${st.hasDistance !== false ? (st.distance ?? '') : ''}" style="width:88px"></td>`;
      html += `<td><input type="number" step="any" data-k="elevation" value="${st.hasElevation ? (st.elevation ?? '') : ''}" style="width:84px" placeholder="Opt."></td>`;
      html += `<td><input data-k="remarks" value="${escAttr(st.remarks || '')}" style="width:110px"></td>`;
      html += `<td><button class="btn btn-danger" data-del="${idx}" title="Remove Row">✕</button></td>`;

      tr.innerHTML = html;
      tbody.appendChild(tr);

      tr.querySelectorAll('input, select').forEach(el => {
        el.addEventListener('focus', () => { el._prevSnap = JSON.stringify(state.project); });
        el.addEventListener('change', () => {
          if (el._prevSnap) { undoStack.push(el._prevSnap); redoStack = []; updateUndoButtons(); }
        });
        el.addEventListener('input', () => {
          const k = el.getAttribute('data-k');
          const v = el.value;
          if (k === 'pointId') st.pointId = v;
          else if (k === 'stationName') st.stationName = v;
          else if (k === 'angleDeg') { st.hasAngle = true; st.angleDeg = parseInt(v, 10) || 0; }
          else if (k === 'angleMin') { st.hasAngle = true; st.angleMin = parseInt(v, 10) || 0; }
          else if (k === 'angleSec') { st.hasAngle = true; st.angleSec = parseFloat(v) || 0; }
          else if (k === 'deflectionDir') { st.deflectionDir = parseInt(v, 10) || 1; }
          else if (k === 'angleFull') {
            st.hasAngle = v.trim() !== '';
            st.rawAngleText = v;
            st.angleDecimalDeg = parseFloat(v) || 0;
          } else if (k === 'bearing') {
            const trm = v.trim();
            st.hasBearing = trm !== '';
            st.rawBearingText = trm;
            if (trm !== '' && !isNaN(Number(trm))) st.bearingDecimalDeg = Number(trm);
          } else if (k === 'distance') {
            st.hasDistance = v.trim() !== '';
            st.distance = parseFloat(v) || 0;
          } else if (k === 'elevation') {
            st.hasElevation = v.trim() !== '';
            st.elevation = parseFloat(v) || 0;
          } else if (k === 'remarks') {
            st.remarks = v;
          }
          scheduleCompute();
        });
      });

      tr.querySelector(`[data-del="${idx}"]`).addEventListener('click', () => {
        if (state.project.stations.length <= 1) return;
        pushUndoSnapshot();
        state.project.stations.splice(idx, 1);
        renderObsTable();
        runCompute(false);
      });
    });
  }

  function updateObsComputedBearingsOnly() {
    if (!state.result || !state.result.isValid) return;
    state.result.stations.forEach((resSt, idx) => {
      const cell = document.querySelector(`[data-calc-brg="${idx}"]`);
      if (!cell) return;
      const refTag = resSt.isReferenceBearing ? '<span class="pill pill-info">REF</span> ' : '';
      let chkTag = '';
      if (resSt.hasKnownBearingCheck) {
        const ok = Math.abs(resSt.bearingCheckDiffSec) < 5;
        chkTag = ` <span class="pill ${ok ? 'pill-pass' : 'pill-fail'}">${resSt.bearingCheckDiffSec >= 0 ? '+' : ''}${resSt.bearingCheckDiffSec.toFixed(1)}"</span>`;
      }
      cell.innerHTML = `<div class="brg-computed-cell">${refTag}${esc(resSt.bearingDms)}${chkTag}</div>`;
    });
  }

  function renderAllResults() {
    const r = state.result;
    const banner = $('statusBanner');
    if (!r || !r.hasComputation) {
      banner.classList.add('hidden');
      $('quickSummaryCard').classList.add('hidden');
      return;
    }

    if (!r.isValid || !r.validationPassed) {
      const errs = (r.hardErrors && r.hardErrors.length) ? r.hardErrors.join(' | ') : (r.errorMessage || 'Check failed');
      banner.textContent = 'VALIDATION FAILED: ' + errs;
      banner.className = 'banner error';
      $('quickSummaryCard').classList.add('hidden');
    } else if (r.warnings && r.warnings.length) {
      banner.textContent = 'PASS WITH WARNINGS: ' + r.warnings.join(' | ');
      banner.className = 'banner warn';
    } else if (r.warningMessage) {
      banner.textContent = 'Check Notice: ' + r.warningMessage;
      banner.className = 'banner warn';
    } else {
      banner.classList.add('hidden');
    }

    updateObsComputedBearingsOnly();

    if (r.isValid && r.validationPassed) {
      const p = r.decimalPlaces;
      const u = r.distanceUnit === 1 ? 'ft' : 'm';
      const a = r.distanceUnit === 1 ? 'ft²' : 'm²';
      const prec = r.traverseType === 2 ? 'Open' : (r.isExactClosure ? 'Exact' : `1 : ${Math.round(r.relativePrecisionDenom).toLocaleString()}`);
      $('quickSummaryCard').classList.remove('hidden');
      $('quickSummaryGrid').innerHTML = [
        ['Validation', esc(r.validationStatus || 'PASS')],
        ['Ref Bearing Stn', `${esc(r.referenceStationName || '-')} (${esc(r.stations[r.referenceBearingIndex]?.bearingDms || '')})`],
        ['Angular Misclosure', `${r.angularMisclosureSec.toFixed(2)}" (tol ±${r.angularToleranceSec.toFixed(1)}")`],
        ['Total Distance', `${r.totalDistance.toFixed(p)} ${u}`],
        ['Linear Misclosure', `${r.linearMisclosure.toFixed(4)} ${u}`],
        ['Relative Precision', prec],
        ['Coord Closure Err', `dE=${r.coordClosureErrE.toFixed(p)}, dN=${r.coordClosureErrN.toFixed(p)}`],
        ['Area (Shoelace)', `${r.areaSqM.toFixed(3)} m² (${r.areaHectares.toFixed(5)} ha)`],
        ['Level Closure', esc(r.levelClosureStatus || 'N/A')]
      ].map(([k, v]) => `<div class="metric-box"><small>${k}</small><strong>${v}</strong></div>`).join('');

      const counts = [0, 0, 0, 0];
      (r.selfChecks || []).forEach(c => { counts[c.status] = (counts[c.status] || 0) + 1; });
      $('quickCheckPills').innerHTML = `
        <span class="pill pill-pass">${counts[0]} PASS</span>
        <span class="pill pill-warn">${counts[1]} WARN</span>
        <span class="pill pill-fail">${counts[2]} FAIL</span>
        <span class="pill pill-info">${counts[3]} INFO</span>
        <button class="btn" id="btnJumpChecks" style="margin-left:auto;">Inspect All ${r.selfChecks.length} Checks →</button>
      `;
      $('btnJumpChecks').onclick = () => switchTab(4);
    }

    renderFormTab();
    renderStepsTab();
    renderCoordsTable();
    drawPlot();
    renderChecksTable();
  }

  // ==================== TAB 1: EDITABLE FORM ====================
  function getFormHeaders() {
    const u = (state.project?.distanceUnit === 1) ? 'ft' : 'm';
    return [
      'S.N', 'Station', 'Observed Angle', 'Ang. Corr.', 'Corrected Angle',
      'Line', 'Fore Bearing', `Distance (${u})`, `Lat dN (${u})`, 'Corr dN', `Adj dN (${u})`,
      `Dep dE (${u})`, 'Corr dE', `Adj dE (${u})`, `Easting (${u})`, `Northing (${u})`,
      `Elev (${u})`, 'Remarks'
    ];
  }

  function isFormCalcCol(c) {
    return [0, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 14, 15].includes(c);
  }

  function buildFormBaseRows() {
    const r = state.result;
    const p = state.project;
    if (!r || !r.isValid || !r.validationPassed) return [];
    const dec = r.decimalPlaces;
    const fs = (v) => (v >= 0 ? '+' : '') + v.toFixed(dec);
    const rows = r.stations.map(s => [
      String(s.index + 1), s.stationName, s.obsAngleDms, s.angleCorrectionText, s.corrAngleDms,
      s.lineName, s.bearingDms, s.distance.toFixed(dec),
      fs(s.deltaNRaw), fs(s.corrNRaw), fs(s.dispAdjDeltaN),
      fs(s.deltaERaw), fs(s.corrERaw), fs(s.dispAdjDeltaE),
      s.dispEasting.toFixed(dec), s.dispNorthing.toFixed(dec),
      s.hasElevation ? s.elevation.toFixed(dec) : 'N/A', s.remarks || ''
    ]);
    const first = r.stations[0];
    const closeElev = (r.traverseType === 0)
      ? (first.hasElevation ? first.elevation.toFixed(dec) : (p.hasInitElevation ? Number(p.initElevation).toFixed(dec) : 'N/A'))
      : 'N/A';
    rows.push([
      String(r.stations.length + 1),
      r.traverseType === 0 ? first.stationName : (r.traverseType === 1 ? 'END' : 'FINAL'),
      '', '', '', '', '', '', '', '', '', '', '', '',
      r.dispClosingEasting.toFixed(dec), r.dispClosingNorthing.toFixed(dec),
      closeElev,
      r.traverseType === 0 ? 'Closing' : 'End'
    ]);
    return rows;
  }

  function renderFormTab() {
    const p = state.project;
    if (!p) return;
    const r = state.result;
    const vbox = $('formValidationBox');
    const paper = $('formPaperWrap');
    if (!r || !r.isValid || !r.validationPassed) {
      paper.classList.add('hidden');
      vbox.classList.remove('hidden');
      const errs = (r && r.hardErrors && r.hardErrors.length) ? r.hardErrors : [r?.errorMessage || 'No valid computation'];
      const fixes = (r && r.hardErrorFixes && r.hardErrorFixes.length) ? r.hardErrorFixes : ['Fix input errors or tolerances and recompute.'];
      vbox.innerHTML = `<strong>VALIDATION FAILED</strong><br>Hard Errors:<br>• ${errs.map(esc).join('<br>• ')}<br><br>Required Fixes:<br>• ${fixes.map(esc).join('<br>• ')}`;
      return;
    }
    vbox.classList.add('hidden');
    paper.classList.remove('hidden');

    const fs = p.formState || (p.formState = {});
    $('fTopNote').value = fs.topRightNote || 'For Academic / Professional Surveying Use';
    $('fHeaderOrg').value = fs.headerOrg || 'SURVEYING & GEOMATICS COMPUTATION';
    $('fHeaderSub').value = fs.headerSub || 'Traverse Calculation Sheet';
    $('fFormTitle').value = fs.formTitle || 'Traverse Computation Form';
    $('fFooterLeft').value = fs.footerLeft || `Checked By: ${p.checkedBy || ''}`;
    $('fFooterRight').value = fs.footerRight || 'Signature:';
    $('chkLockCalc').checked = fs.lockCalculatedCells !== false;

    $('formMetaBar').textContent = `Project: ${p.projectName || ''}  |  Location: ${p.location || ''}  |  Date: ${p.computationDate || ''}  |  Surveyor: ${p.surveyor || ''}  |  Instrument: ${p.instrument || ''}`;

    const headers = getFormHeaders();
    $('formHeadRow').innerHTML = headers.map(h => `<th>${esc(h)}</th>`).join('');

    const baseRows = buildFormBaseRows();
    const extraRows = (fs.extraRows || []).map(row => Array.from({ length: 18 }, (_, i) => row[i] || ''));
    const allRows = [...baseRows, ...extraRows];
    const overrides = fs.cellOverrides || {};
    const lockedSet = new Set(fs.lockedCells || []);
    const lockCalc = $('chkLockCalc').checked;

    const tbody = $('formBody');
    tbody.innerHTML = '';

    allRows.forEach((row, rIdx) => {
      const tr = document.createElement('tr');
      for (let c = 0; c < 18; c++) {
        const td = document.createElement('td');
        const key = `${rIdx}:${c}`;
        const baseVal = row[c] || '';
        const dispVal = (key in overrides) ? overrides[key] : baseVal;
        const locked = (c === 0) || lockedSet.has(key) || (lockCalc && isFormCalcCol(c));

        td.textContent = dispVal;
        td.contentEditable = !locked;
        if (locked) td.classList.add('cell-locked');

        td.addEventListener('click', () => {
          document.querySelectorAll('#formBody td.cell-selected').forEach(x => x.classList.remove('cell-selected'));
          td.classList.add('cell-selected');
          selectedFormCell = { r: rIdx, c };
        });

        td.addEventListener('input', () => {
          const cur = td.textContent;
          if (rIdx < baseRows.length) {
            if (cur === baseVal) delete fs.cellOverrides[key];
            else fs.cellOverrides[key] = cur;
          } else {
            const erIdx = rIdx - baseRows.length;
            if (fs.extraRows[erIdx]) fs.extraRows[erIdx][c] = cur;
          }
          scheduleSaveState();
        });
        tr.appendChild(td);
      }
      tbody.appendChild(tr);
    });

    const u = r.distanceUnit === 1 ? 'ft' : 'm';
    const prec = r.traverseType === 2 ? 'Open' : (r.isExactClosure ? 'Exact' : `1:${Math.round(r.relativePrecisionDenom).toLocaleString()}`);
    const precRange = (r.roundedRelPrecisionDenom && Math.round(r.roundedRelPrecisionDenom) !== Math.round(r.relativePrecisionDenom))
      ? ` (1:${Math.round(r.roundedRelPrecisionDenom).toLocaleString()} using 4-dec e_L)` : '';
    const notesLines = [
      `Validation: ${r.validationStatus} | Angular Err: ${r.angularMisclosureSec >= 0 ? '+' : ''}${r.angularMisclosureSec.toFixed(2)}" | Linear Err: ${r.linearMisclosure.toFixed(4)} ${u} | Precision: ${prec}${precRange} | Area: ${r.areaSqM.toFixed(3)} m² (${r.areaHectares.toFixed(5)} ha)`,
      r.levelClosureStatus || '',
      `Note: ${r.roundingNote || 'Adjusted values computed from unrounded data; displayed components may not add exactly due to rounding.'}`
    ];
    if (r.warnings && r.warnings.length) {
      notesLines.push('Warnings: ' + r.warnings.join(' | '));
    }
    $('formNotesFooter').textContent = notesLines.filter(Boolean).join('\n');
  }

  function getCurrentFormTableData() {
    const rows = [];
    document.querySelectorAll('#formBody tr').forEach(tr => {
      const row = [];
      tr.querySelectorAll('td').forEach(td => row.push(td.textContent));
      rows.push(row);
    });
    return { headers: getFormHeaders(), rows };
  }

  // ==================== TAB 2: 18 STEPS ====================
  function renderStepsTab() {
    const r = state.result;
    const container = $('stepsContainer');
    if (!r || !r.isValid) {
      container.innerHTML = '<div class="card"><p class="muted">Compute a valid traverse to inspect all 18 calculation steps.</p></div>';
      return;
    }
    if (!r.validationPassed) {
      const errs = (r.hardErrors || []).map(esc).join('\n• ');
      container.innerHTML = `<div class="card step-card"><h3>VALIDATION FAILED — Adjusted Steps Blocked</h3><pre>Hard Errors:\n• ${errs}</pre></div>`;
      return;
    }
    const p = r.decimalPlaces;
    const u = r.distanceUnit === 1 ? 'ft' : 'm';
    const a = r.distanceUnit === 1 ? 'ft²' : 'm²';
    const stns = r.stations;
    const f = (v, d = p) => Number(v).toFixed(d);
    const fs = (v, d = p) => (v >= 0 ? '+' : '') + Number(v).toFixed(d);

    const cards = [
      ['1. Angular Sum', [
        'Observed: ' + stns.map(s => `${s.stationName}: ${s.obsAngleDms}`).join(' + '),
        `Σ Observed = ${r.sumObsAnglesDms} (${f(r.sumObsAnglesDeg, 8)}°)`
      ]],
      ['2. Angular Misclosure', [
        `Theoretical Sum = ${r.theoreticalAngleSumDms} (${f(r.theoreticalAngleSumDeg, 6)}°)`,
        `Angular Error (Obs - Theo) = ${fs(r.angularMisclosureSec, 2)}"`,
        `Total Correction (Theo - Obs) = ${fs(r.totalAngleCorrectionSec, 2)}"`,
        `Tolerance (a√n) = ±${f(r.angularToleranceSec, 2)}"`
      ]],
      ['3. Angular Correction Distribution', [
        `Mode: ${r.angularPrecisionMode === 1 ? 'Whole-Second Remainder Distribution' : 'Decimal-Second Equal Distribution'}`,
        `Equal Share = ${fs(r.totalAngleCorrectionSec, 2)}" / ${stns.length} = ${fs(r.totalAngleCorrectionSec / stns.length, 4)}"`
      ]],
      ['4. Corrected Angles', [
        ...stns.map(s => `${s.stationName.padEnd(6)}: ${s.obsAngleDms} + (${s.angleCorrectionText}) = ${s.corrAngleDms}`),
        `Check Σ Corrected Angles = ${r.sumCorrAnglesDms} (Theoretical = ${r.theoreticalAngleSumDms})`
      ]],
      ['5. Reference Station Bearing (From Table)', [
        `Reference Station: ${r.referenceStationName} (Row ${r.referenceBearingIndex + 1})`,
        `Line ${stns[r.referenceBearingIndex].lineName}: Fore Bearing = ${stns[r.referenceBearingIndex].bearingDms}, Back Bearing = ${stns[r.referenceBearingIndex].backBearingDms}`
      ]],
      ['6. Calculated Bearings (All Stations) & Loop Check', [
        ...stns.map(s => `Line ${s.lineName.padEnd(8)}: Fore = ${s.bearingDms} | Back = ${s.backBearingDms} | QB = ${s.quadrantBearing}`),
        `Loop Bearing Closure Err = ${f(r.bearingClosureErrDeg * 3600, 4)}" | Fwd/Bwd Max Diff = ${f(r.maxBearingConsistencyDiffSec, 4)}"`
      ]],
      ['7. Latitude (ΔN = d × cos β)', stns.map(s => `Line ${s.lineName.padEnd(8)}: ${f(s.distance)} × cos(${s.bearingDms}) = ${fs(s.deltaNRaw, 8)} ${u}`)],
      ['8. Departure (ΔE = d × sin β)', stns.map(s => `Line ${s.lineName.padEnd(8)}: ${f(s.distance)} × sin(${s.bearingDms}) = ${fs(s.deltaERaw, 8)} ${u}`)],
      ['9. Total Latitude', [`ΣΔN = ${fs(r.sumDeltaN, 8)} ${u}  |  Σ|ΔN| = ${f(r.sumAbsDeltaN, 8)} ${u}`]],
      ['10. Total Departure & Total Distance', [`ΣΔE = ${fs(r.sumDeltaE, 8)} ${u}  |  Σ|ΔE| = ${f(r.sumAbsDeltaE, 8)} ${u}`, `Total Distance Σd = ${f(r.totalDistance)} ${u}`]],
      ['11. Linear Misclosure & Closing Line', [
        `e_L = √((ΣΔE)² + (ΣΔN)²) = ${f(r.linearMisclosure, 6)} ${u}`,
        `Closing Line Bearing = ${r.closingLineBearingDms}, Distance = ${f(r.closingLineDistance, 6)} ${u}`
      ]],
      ['12. Relative Precision', [
        r.traverseType === 2 ? 'Open Traverse' : (r.isExactClosure ? 'Exact Closure' : `1 : ${Math.round(r.relativePrecisionDenom)}`)
      ]],
      ['13. Bowditch / Transit Corrections', [
        `Method: ${r.adjustmentMethod === 0 ? 'Bowditch (Compass) Rule' : 'Transit Rule'}`,
        ...stns.map(s => `Line ${s.lineName.padEnd(8)}: C(ΔE)=${fs(s.corrERaw, 6)} ${u}, C(ΔN)=${fs(s.corrNRaw, 6)} ${u}`)
      ]],
      ['14. Adjusted Latitude & Rounding Balance', [
        ...stns.map(s => `Line ${s.lineName.padEnd(8)}: Raw=${fs(s.adjDeltaNRaw, 6)}, Bal=${fs(s.roundingAdjN)} -> Disp=${fs(s.dispAdjDeltaN)} ${u}`),
        `Σ Displayed Adj ΔN = ${f(r.sumDispAdjDeltaN)} ${u}`
      ]],
      ['15. Adjusted Departure & Rounding Balance', [
        ...stns.map(s => `Line ${s.lineName.padEnd(8)}: Raw=${fs(s.adjDeltaERaw, 6)}, Bal=${fs(s.roundingAdjE)} -> Disp=${fs(s.dispAdjDeltaE)} ${u}`),
        `Σ Displayed Adj ΔE = ${f(r.sumDispAdjDeltaE)} ${u}`
      ]],
      ['16. Consecutive Coordinates', stns.map(s => `${s.stationName.padEnd(6)}: E=${f(s.dispEasting)}, N=${f(s.dispNorthing)} -> Next (${f(s.dispNextEasting)}, ${f(s.dispNextNorthing)})`)],
      ['17. Final Coordinate Closure', [
        `Target Closing : E=${f(r.targetClosingEasting)} ${u}, N=${f(r.targetClosingNorthing)} ${u}`,
        `Computed Closing: E=${f(r.dispClosingEasting)} ${u}, N=${f(r.dispClosingNorthing)} ${u}`,
        `Closure Error: dE=${fs(r.coordClosureErrE)} ${u}, dN=${fs(r.coordClosureErrN)} ${u}`
      ]],
      ['18. Area Cross-Check (Coordinate Shoelace vs DMD)', [
        `Shoelace Area = ${f(r.areaSqUnits, 4)} ${a} (${f(r.areaHectares, 6)} ha)`,
        `DMD Area      = ${f(r.dmdAreaSqUnits, 4)} ${a} (Diff = ${f(Math.abs(r.areaSqUnits - r.dmdAreaSqUnits), 6)} ${a})`
      ]]
    ];

    container.innerHTML = cards.map(([title, lines]) =>
      `<div class="card step-card"><h3>${esc(title)}</h3><pre>${esc(lines.join('\n'))}</pre></div>`
    ).join('');
  }

  // ==================== TAB 3: PLOT & COORDS ====================
  function drawPlot() {
    const canvas = $('plotCanvas');
    if (!canvas) return;
    const rect = canvas.getBoundingClientRect();
    const dpr = window.devicePixelRatio || 1;
    const w = Math.max(300, Math.floor(rect.width));
    const h = Math.max(260, Math.floor(rect.height));
    if (canvas.width !== w * dpr || canvas.height !== h * dpr) {
      canvas.width = w * dpr;
      canvas.height = h * dpr;
    }
    const ctx = canvas.getContext('2d');
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);

    const isDark = document.body.getAttribute('data-theme') === 'dark' ||
      (document.body.getAttribute('data-theme') === 'system' && window.matchMedia('(prefers-color-scheme: dark)').matches);

    ctx.fillStyle = isDark ? '#0f172a' : '#ffffff';
    ctx.fillRect(0, 0, w, h);

    const r = state.result;
    if (!r || !r.isValid || !r.stations.length) {
      ctx.fillStyle = isDark ? '#94a3b8' : '#64748b';
      ctx.font = '14px sans-serif';
      ctx.textAlign = 'center';
      ctx.fillText('Compute a valid traverse to view the plot.', w / 2, h / 2);
      return;
    }

    const u = r.distanceUnit === 1 ? 'ft' : 'm';
    const a = r.distanceUnit === 1 ? 'ft²' : 'm²';
    $('plotSummaryText').textContent = `Perimeter: ${r.totalDistance.toFixed(r.decimalPlaces)} ${u}  |  Area: ${r.areaSqUnits.toFixed(3)} ${a} (${r.areaHectares.toFixed(5)} ha)`;

    const stns = r.stations;
    let minE = stns[0].eastingRaw, maxE = stns[0].eastingRaw;
    let minN = stns[0].northingRaw, maxN = stns[0].northingRaw;
    stns.forEach(s => {
      minE = Math.min(minE, s.eastingRaw, s.nextEastingRaw);
      maxE = Math.max(maxE, s.eastingRaw, s.nextEastingRaw);
      minN = Math.min(minN, s.northingRaw, s.nextNorthingRaw);
      maxN = Math.max(maxN, s.northingRaw, s.nextNorthingRaw);
    });
    const spanE = Math.max(1, maxE - minE);
    const spanN = Math.max(1, maxN - minN);
    const margin = 65;
    const baseScale = Math.min((w - 2 * margin) / spanE, (h - 2 * margin) / spanN);
    const scale = baseScale * plotZoom;
    const cE = 0.5 * (minE + maxE), cN = 0.5 * (minN + maxN);

    const toScreen = (e, n) => ({
      x: w * 0.5 + (e - cE) * scale + plotPan.x,
      y: h * 0.5 - (n - cN) * scale + plotPan.y
    });

    if ($('chkPlotGrid').checked) {
      ctx.strokeStyle = isDark ? '#1e293b' : '#e2e8f0';
      ctx.lineWidth = 1;
      ctx.font = '10px sans-serif';
      ctx.fillStyle = isDark ? '#94a3b8' : '#64748b';
      for (let i = 0; i <= 6; i++) {
        const ev = minE + spanE * (i / 6), nv = minN + spanN * (i / 6);
        const px = toScreen(ev, minN).x, py = toScreen(minE, nv).y;
        ctx.beginPath(); ctx.moveTo(px, 20); ctx.lineTo(px, h - 24); ctx.stroke();
        ctx.beginPath(); ctx.moveTo(30, py); ctx.lineTo(w - 20, py); ctx.stroke();
        ctx.textAlign = 'center'; ctx.fillText('E ' + ev.toFixed(1), px, h - 8);
        ctx.textAlign = 'left'; ctx.fillText('N ' + nv.toFixed(1), 4, py - 3);
      }
    }

    if ($('chkPlotUnadj').checked && r.traverseType !== 2) {
      ctx.save();
      ctx.setLineDash([5, 4]);
      ctx.strokeStyle = '#f59e0b';
      ctx.lineWidth = 1.6;
      ctx.beginPath();
      let ue = stns[0].eastingRaw, un = stns[0].northingRaw;
      let p0 = toScreen(ue, un);
      ctx.moveTo(p0.x, p0.y);
      stns.forEach(s => { ue += s.deltaERaw; un += s.deltaNRaw; const pt = toScreen(ue, un); ctx.lineTo(pt.x, pt.y); });
      ctx.stroke();
      ctx.restore();
    }

    // Main polygon/polyline
    ctx.beginPath();
    const pStart = toScreen(stns[0].eastingRaw, stns[0].northingRaw);
    ctx.moveTo(pStart.x, pStart.y);
    stns.forEach(s => {
      const pt = toScreen(s.nextEastingRaw, s.nextNorthingRaw);
      ctx.lineTo(pt.x, pt.y);
    });
    if (r.traverseType === 0) {
      ctx.closePath();
      ctx.fillStyle = isDark ? 'rgba(59,130,246,0.14)' : 'rgba(13,71,161,0.10)';
      ctx.fill();
    }
    ctx.strokeStyle = isDark ? '#60a5fa' : '#0d47a1';
    ctx.lineWidth = 2.2;
    ctx.stroke();

    const showLabels = $('chkPlotLabels').checked;
    ctx.font = '10px sans-serif';
    stns.forEach(s => {
      const p1 = toScreen(s.eastingRaw, s.northingRaw);
      const p2 = toScreen(s.nextEastingRaw, s.nextNorthingRaw);
      const mid = { x: (p1.x + p2.x) / 2, y: (p1.y + p2.y) / 2 };
      const ang = Math.atan2(p2.y - p1.y, p2.x - p1.x);
      ctx.beginPath();
      ctx.moveTo(mid.x, mid.y);
      ctx.lineTo(mid.x - 9 * Math.cos(ang - 0.45), mid.y - 9 * Math.sin(ang - 0.45));
      ctx.moveTo(mid.x, mid.y);
      ctx.lineTo(mid.x - 9 * Math.cos(ang + 0.45), mid.y - 9 * Math.sin(ang + 0.45));
      ctx.stroke();

      if (showLabels) {
        ctx.fillStyle = isDark ? '#cbd5e1' : '#1e293b';
        ctx.textAlign = 'left';
        ctx.fillText(`${s.bearingDms}`, mid.x + 6, mid.y - 6);
        ctx.fillText(`${s.distance.toFixed(r.decimalPlaces)} ${u}`, mid.x + 6, mid.y + 6);
      }
    });

    stns.forEach(s => {
      const pt = toScreen(s.eastingRaw, s.northingRaw);
      ctx.beginPath(); ctx.arc(pt.x, pt.y, 5.5, 0, Math.PI * 2);
      ctx.fillStyle = '#dc2626'; ctx.fill();
      ctx.strokeStyle = '#ffffff'; ctx.lineWidth = 1.8; ctx.stroke();
      if (showLabels) {
        ctx.fillStyle = isDark ? '#fca5a5' : '#991b1b';
        ctx.font = 'bold 11px sans-serif';
        ctx.fillText(`${s.stationName} (${s.dispEasting.toFixed(r.decimalPlaces)}, ${s.dispNorthing.toFixed(r.decimalPlaces)})`, pt.x + 8, pt.y - 6);
      }
    });

    // North Arrow
    const nx = w - 34, ny = 50;
    ctx.strokeStyle = isDark ? '#f8fafc' : '#0f172a';
    ctx.fillStyle = isDark ? '#f8fafc' : '#0f172a';
    ctx.lineWidth = 2;
    ctx.beginPath(); ctx.moveTo(nx, ny + 18); ctx.lineTo(nx, ny - 16);
    ctx.lineTo(nx - 6, ny - 4); ctx.moveTo(nx, ny - 16); ctx.lineTo(nx + 6, ny - 4); ctx.stroke();
    ctx.font = 'bold 12px sans-serif'; ctx.textAlign = 'center';
    ctx.fillText('N', nx, ny - 22);
  }

  function renderCoordsTable() {
    const r = state.result;
    const tbody = $('coordsBody');
    if (!r || !r.isValid || !r.validationPassed) { tbody.innerHTML = ''; return; }
    const dec = r.decimalPlaces;
    let html = r.stations.map(s => `<tr>
      <td>${s.index + 1}</td><td>${esc(s.pointId)}</td><td>${esc(s.stationName)}</td><td>${esc(s.lineName)}</td>
      <td>${esc(s.bearingDms)}</td><td>${esc(s.backBearingDms)}</td><td>${esc(s.quadrantBearing)}</td>
      <td>${s.dispEasting.toFixed(dec)}</td><td>${s.dispNorthing.toFixed(dec)}</td>
      <td>${s.hasElevation ? s.elevation.toFixed(dec) : 'N/A'}</td><td>${esc(s.remarks)}</td>
    </tr>`).join('');
    const first = r.stations[0];
    html += `<tr>
      <td>${r.stations.length + 1}</td><td>${r.traverseType === 0 ? esc(first.pointId) : ''}</td>
      <td>${r.traverseType === 0 ? esc(first.stationName) : (r.traverseType === 1 ? 'END' : 'FINAL')}</td>
      <td></td><td></td><td></td><td></td>
      <td>${r.dispClosingEasting.toFixed(dec)}</td><td>${r.dispClosingNorthing.toFixed(dec)}</td>
      <td>${(r.traverseType === 0 && first.hasElevation) ? first.elevation.toFixed(dec) : 'N/A'}</td>
      <td>${r.traverseType === 0 ? 'Closing' : 'End'}</td>
    </tr>`;
    tbody.innerHTML = html;
  }

  // ==================== TAB 4: CHECKS, COMPARE & TOOLS ====================
  function renderChecksTable() {
    const r = state.result;
    const tbody = $('checksBody');
    if (!r || !r.selfChecks) { tbody.innerHTML = ''; return; }
    const labels = ['PASS', 'WARNING', 'FAIL', 'INFO'];
    const classes = ['pill-pass', 'pill-warn', 'pill-fail', 'pill-info'];
    const counts = [0, 0, 0, 0];
    tbody.innerHTML = r.selfChecks.map(c => {
      counts[c.status] = (counts[c.status] || 0) + 1;
      const detail = esc(c.explanation) + (c.suggestion ? `<br><small class="muted">Suggestion: ${esc(c.suggestion)}</small>` : '');
      return `<tr>
        <td><span class="pill ${classes[c.status]}">${labels[c.status]}</span></td>
        <td style="text-align:left; font-weight:600">${esc(c.title)}</td>
        <td>${esc(c.measuredValue)}</td>
        <td>${esc(c.limitOrExpected)}</td>
        <td style="text-align:left">${detail}</td>
      </tr>`;
    }).join('');
    $('checksBadgeSummary').innerHTML = `
      <span class="pill pill-pass">${counts[0]} PASS</span>
      <span class="pill pill-warn">${counts[1]} WARN</span>
      <span class="pill pill-fail">${counts[2]} FAIL</span>
      <span class="pill pill-info">${counts[3]} INFO</span>
    `;
  }

  async function runComparison() {
    if (!state.project) return;
    const mode = $('cmpMode').value;
    $('cmpOtherProj').classList.toggle('hidden', mode !== 'saved_proj');

    const leftP = JSON.parse(JSON.stringify(state.project));
    let rightP = JSON.parse(JSON.stringify(state.project));
    let labelA = 'A', labelB = 'B';

    if (mode === 'legacy_adv') {
      leftP.engineVersion = 0; rightP.engineVersion = 1;
      labelA = 'Legacy'; labelB = 'Advanced';
    } else if (mode === 'bow_trans') {
      leftP.adjustmentMethod = 0; rightP.adjustmentMethod = 1;
      labelA = 'Bowditch'; labelB = 'Transit';
    } else if (mode === 'whole_dec') {
      leftP.engineVersion = 1; rightP.engineVersion = 1;
      leftP.angularPrecisionMode = 1; rightP.angularPrecisionMode = 0;
      labelA = 'Whole-Second'; labelB = 'Decimal-Second';
    } else {
      const otherId = $('cmpOtherProj').value;
      const found = state.projects.find(x => x.id === otherId);
      if (found) rightP = found;
      labelA = leftP.projectName; labelB = rightP.projectName;
    }

    const resp = await callBackend('compare', { leftProject: leftP, rightProject: rightP });
    if (!resp.ok) return;
    const la = resp.leftResult, rb = resp.rightResult;
    if (!la.isValid || !rb.isValid) {
      $('cmpContainer').innerHTML = `<p class="muted" style="padding:10px">${esc(labelA)}: ${la.isValid ? 'Valid' : esc(la.errorMessage)} | ${esc(labelB)}: ${rb.isValid ? 'Valid' : esc(rb.errorMessage)}</p>`;
      return;
    }
    const d = (a, b, dec) => `${b - a >= 0 ? '+' : ''}${(b - a).toFixed(dec)}`;
    $('cmpContainer').innerHTML = `<table class="data-table">
      <thead><tr><th>Metric</th><th>${esc(labelA)}</th><th>${esc(labelB)}</th><th>Diff (B - A)</th></tr></thead>
      <tbody>
        <tr><td>Angular Misclosure (")</td><td>${la.angularMisclosureSec.toFixed(2)}</td><td>${rb.angularMisclosureSec.toFixed(2)}</td><td>${d(la.angularMisclosureSec, rb.angularMisclosureSec, 3)}</td></tr>
        <tr><td>Total Distance</td><td>${la.totalDistance.toFixed(3)}</td><td>${rb.totalDistance.toFixed(3)}</td><td>${d(la.totalDistance, rb.totalDistance, 4)}</td></tr>
        <tr><td>Linear Misclosure</td><td>${la.linearMisclosure.toFixed(5)}</td><td>${rb.linearMisclosure.toFixed(5)}</td><td>${d(la.linearMisclosure, rb.linearMisclosure, 5)}</td></tr>
        <tr><td>Area (m²)</td><td>${la.areaSqM.toFixed(4)}</td><td>${rb.areaSqM.toFixed(4)}</td><td>${d(la.areaSqM, rb.areaSqM, 4)}</td></tr>
      </tbody></table>`;
  }

  async function updateBearingTool() {
    const resp = await callBackend('convertBearing', { input: $('toolBearingIn').value });
    if (!resp.ok) { $('toolBearingOut').textContent = resp.error; return; }
    $('toolBearingOut').textContent =
      `WCB (DMS) : ${resp.wcbDms}\n` +
      `Decimal   : ${resp.wcbDd}°\n` +
      `Quadrant  : ${resp.qb}\n` +
      `Back Brg  : ${resp.backWcbDms} (${resp.backQb})\n` +
      `Rad / Gon : ${resp.rad} rad | ${resp.grad} gon`;
  }

  async function updateUnitTool() {
    const val = parseFloat($('toolUnitVal').value);
    const mode = parseInt($('toolUnitMode').value, 10);
    if (!Number.isFinite(val)) { $('toolUnitOut').textContent = 'Enter a valid number.'; return; }
    const resp = await callBackend('convertUnits', { value: val, mode });
    if (resp.ok) $('toolUnitOut').textContent = resp.text;
  }

  // ==================== MODALS: HISTORY & IMPORT ====================
  async function openHistoryModal() {
    const resp = await callBackend('listProjects', {});
    if (resp.ok) {
      state.projects = resp.projects || [];
      state.history = resp.history || [];
    }
    renderHistoryRows();
    $('historyModal').classList.remove('hidden');
  }

  function renderHistoryRows() {
    const q = $('historySearch').value.trim().toLowerCase();
    const tbody = $('historyBody');
    const types = ['Closed-Loop', 'Link', 'Open'];
    tbody.innerHTML = '';
    state.projects.forEach(p => {
      const searchStr = `${p.projectName} ${p.location} ${p.surveyor} ${p.lastSummary} ${p.updatedIso}`.toLowerCase();
      if (q && !searchStr.includes(q)) return;
      const tr = document.createElement('tr');
      tr.innerHTML = `
        <td style="text-align:left; font-weight:600">${esc(p.projectName)} ${p.id === state.project?.id ? '<span class="pill pill-info">Active</span>' : ''}</td>
        <td>${(p.stations || []).length}</td>
        <td>${types[p.traverseType || 0]}</td>
        <td>${esc(p.updatedIso || '')}</td>
        <td style="text-align:left">${esc(p.lastSummary || '')}</td>
        <td class="btn-group">
          <button class="btn btn-primary" data-open="${p.id}">Open</button>
          <button class="btn" data-dup="${p.id}">Dup</button>
          <button class="btn" data-ren="${p.id}">Rename</button>
          <button class="btn btn-danger" data-del="${p.id}">Del</button>
        </td>`;
      tbody.appendChild(tr);

      tr.querySelector('[data-open]').onclick = async () => {
        const r = await callBackend('openProject', { projectId: p.id });
        if (r.ok) {
          state.project = r.project; state.result = r.result;
          undoStack = []; redoStack = []; updateUndoButtons();
          renderProjectInputs(); renderAllResults();
          $('historyModal').classList.add('hidden');
        }
      };
      tr.querySelector('[data-dup]').onclick = async () => {
        const r = await callBackend('duplicateProject', { projectId: p.id });
        if (r.ok) { state.projects = r.projects; renderHistoryRows(); }
      };
      tr.querySelector('[data-ren]').onclick = async () => {
        const nm = prompt('Enter new project name:', p.projectName);
        if (!nm || !nm.trim()) return;
        const r = await callBackend('renameProject', { projectId: p.id, newName: nm.trim() });
        if (r.ok) {
          state.projects = r.projects;
          if (state.project && state.project.id === p.id) { state.project.projectName = nm.trim(); renderProjectInputs(); }
          renderHistoryRows();
        }
      };
      tr.querySelector('[data-del]').onclick = async () => {
        if (state.project && state.project.id === p.id) { showToast('Cannot delete active project.', true); return; }
        if (!confirm(`Delete "${p.projectName}"?`)) return;
        const r = await callBackend('deleteProject', { projectId: p.id });
        if (r.ok) { state.projects = r.projects; renderHistoryRows(); }
      };
    });
  }

  async function startImportWizard() {
    const file = await pickBinaryFile();
    if (!file) return;
    const resp = await callBackend('parseSpreadsheet', { filename: file.name, base64Bytes: file.base64 });
    if (!resp.ok) { showToast(resp.error, true); return; }
    impSheets = resp.sheets || [];
    if (!impSheets.length) { showToast('No sheets found.', true); return; }

    $('impSheetSelect').innerHTML = impSheets.map((s, i) => `<option value="${i}">${esc(s.name)}</option>`).join('');
    loadImportSheet(0);
    $('importModal').classList.remove('hidden');
  }

  const ROLES = [
    [0, '(Ignore)'], [1, 'Point ID'], [2, 'Station'], [3, 'Angle (Full DMS/DD)'],
    [4, 'Deg'], [5, 'Min'], [6, 'Sec'], [7, 'Defl Dir'], [8, 'Bearing (Any Stn)'],
    [9, 'Distance'], [10, 'Elevation'], [11, 'Remarks']
  ];

  function loadImportSheet(idx) {
    const sh = impSheets[idx];
    $('impHeaderRow').value = (sh.detectedHeaderRow || 0) + 1;
    const strip = $('impMappingRow');
    const hdrRow = sh.rows[sh.detectedHeaderRow || 0] || [];
    const maxCols = Math.max(hdrRow.length, (sh.autoMapping || []).length);
    strip.innerHTML = '';
    for (let c = 0; c < maxCols; c++) {
      const div = document.createElement('div');
      div.className = 'mapping-item';
      const title = hdrRow[c] || `Col ${c + 1}`;
      const selVal = (sh.autoMapping || [])[c] || 0;
      div.innerHTML = `<span>${esc(title)}</span><select data-col="${c}">${ROLES.map(([v, l]) => `<option value="${v}" ${v === selVal ? 'selected' : ''}>${l}</option>`).join('')}</select>`;
      div.querySelector('select').onchange = revalidateImport;
      strip.appendChild(div);
    }
    revalidateImport();
  }

  async function revalidateImport() {
    const shIdx = parseInt($('impSheetSelect').value, 10) || 0;
    const sh = impSheets[shIdx];
    const mapping = Array.from(document.querySelectorAll('#impMappingRow select')).map(s => parseInt(s.value, 10));
    const startDataRow = parseInt($('impHeaderRow').value, 10) || 0;

    const resp = await callBackend('validateImportRows', {
      sheetName: sh.name, rows: sh.rows, startDataRow, mapping, angleType: state.project.angleType
    });
    if (!resp.ok) return;
    impParsedRows = resp.rows || [];
    renderImportPreview();
  }

  function renderImportPreview() {
    const tbody = $('impPreviewBody');
    tbody.innerHTML = '';
    let validCnt = 0, invalidCnt = 0;
    impParsedRows.forEach((pr, idx) => {
      if (pr.valid) validCnt++; else invalidCnt++;
      const s = pr.station;
      const angTxt = s.rawAngleText || `${s.angleDeg}° ${s.angleMin}' ${s.angleSec}"`;
      const brgTxt = s.hasBearing ? (s.rawBearingText || `${s.bearingDeg}° ${s.bearingMin}' ${s.bearingSec}"`) : '';
      const tr = document.createElement('tr');
      if (!pr.valid) tr.className = 'invalid-row';
      tr.innerHTML = `
        <td>${pr.sourceRowIndex}</td>
        <td>${pr.valid ? '<span class="pill pill-pass">Valid</span>' : `<span class="pill pill-fail">${esc(pr.errorReason)}</span>`}</td>
        <td><input data-ik="pointId" value="${escAttr(s.pointId || '')}"></td>
        <td><input data-ik="stationName" value="${escAttr(s.stationName || '')}"></td>
        <td><input data-ik="angle" value="${escAttr(angTxt)}"></td>
        <td><input data-ik="bearing" value="${escAttr(brgTxt)}"></td>
        <td><input data-ik="distance" value="${s.hasDistance ? s.distance : ''}"></td>
        <td><input data-ik="elevation" value="${s.hasElevation ? s.elevation : ''}"></td>
        <td><input data-ik="remarks" value="${escAttr(s.remarks || '')}"></td>
      `;
      tr.querySelectorAll('input').forEach(inp => {
        inp.onchange = async () => {
          const ik = inp.getAttribute('data-ik');
          if (ik === 'pointId') s.pointId = inp.value;
          else if (ik === 'stationName') s.stationName = inp.value;
          else if (ik === 'angle') { s.rawAngleText = inp.value; }
          else if (ik === 'bearing') { s.hasBearing = inp.value.trim() !== ''; s.rawBearingText = inp.value; }
          else if (ik === 'distance') { s.distance = parseFloat(inp.value) || 0; s.hasDistance = s.distance > 0; }
          else if (ik === 'elevation') { s.hasElevation = inp.value.trim() !== ''; s.elevation = parseFloat(inp.value) || 0; }
          else if (ik === 'remarks') s.remarks = inp.value;

          // Revalidate single row via backend parser
          const vResp = await callBackend('validateImportRows', {
            sheetName: 'Edit',
            rows: [[s.pointId || '', s.stationName || '', tr.querySelector('[data-ik="angle"]').value,
                    tr.querySelector('[data-ik="bearing"]').value, tr.querySelector('[data-ik="distance"]').value,
                    tr.querySelector('[data-ik="elevation"]').value, s.remarks || '']],
            startDataRow: 0,
            mapping: [1, 2, 3, 8, 9, 10, 11],
            angleType: state.project.angleType
          });
          if (vResp.ok && vResp.rows[0]) {
            impParsedRows[idx] = { ...vResp.rows[0], sourceRowIndex: pr.sourceRowIndex };
            renderImportPreview();
          }
        };
      });
      tbody.appendChild(tr);
    });
    $('impStatus').textContent = `${impParsedRows.length} rows: ${validCnt} valid, ${invalidCnt} invalid (highlighted in red — edit inline or import only valid rows).`;
  }

  // ==================== EXPORT & ACTIONS ====================
  async function handleExportAction(action) {
    $('exportDropdown').classList.add('hidden');
    if (action === 'exportTemplateXlsx') {
      const r = await callBackend('exportTemplateXlsx', {});
      if (r.ok) { await saveBinaryFile(r.filename, r.base64, 'application/vnd.openxmlformats-officedocument.spreadsheetml.sheet'); showToast('Template exported'); }
    } else if (action === 'exportResultsXlsx') {
      const r = await callBackend('exportResultsXlsx', { project: state.project });
      if (!r.ok) { showToast(r.error, true); return; }
      await saveBinaryFile(r.filename, r.base64, 'application/vnd.openxmlformats-officedocument.spreadsheetml.sheet');
      showToast('Results XLSX exported');
    } else if (action === 'exportFormXlsx') {
      const fd = getCurrentFormTableData();
      const r = await callBackend('exportFormXlsx', { project: state.project, headers: fd.headers, rows: fd.rows });
      if (!r.ok) { showToast(r.error, true); return; }
      await saveBinaryFile(r.filename, r.base64, 'application/vnd.openxmlformats-officedocument.spreadsheetml.sheet');
      showToast('Form XLSX exported');
    } else if (action === 'exportCsv') {
      const r = await callBackend('exportCsv', { project: state.project });
      if (!r.ok) { showToast(r.error, true); return; }
      await saveBinaryFile(r.filename, r.base64, 'text/csv');
      showToast('CSV exported');
    } else if (action === 'exportFormPdf') {
      const fd = getCurrentFormTableData();
      const r = await callBackend('exportFormPdf', {
        project: state.project, headers: fd.headers, rows: fd.rows,
        useA3: $('pdfPageSize').value === 'A3', landscape: $('pdfOrient').value === 'landscape'
      });
      if (!r.ok) { showToast(r.error, true); return; }
      await saveBinaryFile(r.filename, r.base64, 'application/pdf');
      showToast('PDF exported');
    } else if (action === 'exportBackup') {
      const r = await callBackend('exportBackup', {});
      if (r.ok) { await saveTextFile('traverse_full_backup.json', r.jsonText); showToast('Backup exported'); }
    } else if (action === 'importBackup') {
      const file = await pickTextFile([{ name: 'JSON Backup', extensions: ['json'] }]);
      if (!file) return;
      const r = await callBackend('importBackup', { jsonText: file.text, replaceExisting: false });
      if (!r.ok) { showToast(r.error, true); return; }
      state.projects = r.projects || [];
      showToast('Backup validated & merged');
    }
  }

  function esc(s) {
    return String(s ?? '').replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');
  }
  function escAttr(s) {
    return esc(s).replace(/"/g, '&quot;');
  }

  // ==================== INIT & LISTENERS ====================
  async function init() {
    bindConfigInputs();

    document.querySelectorAll('.tab-btn').forEach((b, i) => b.onclick = () => switchTab(i));
    $('themeSelect').onchange = () => {
      state.workspace.themeMode = $('themeSelect').value;
      applyTheme(state.workspace.themeMode);
      scheduleSaveState();
    };
    $('btnVersionToggle').onclick = () => {
      state.workspace.engineVersion = state.workspace.engineVersion === 0 ? 1 : 0;
      updateVersionUI();
      runCompute(false);
    };
    $('chkLiveCalc').onchange = () => { state.workspace.liveRecalc = $('chkLiveCalc').checked; scheduleSaveState(); };
    $('btnAddStation').onclick = () => {
      pushUndoSnapshot();
      const idx = state.project.stations.length;
      state.project.stations.push({ pointId: `P${idx + 1}`, stationName: '', hasAngle: true, angleDeg: 0, angleMin: 0, angleSec: 0, deflectionDir: 1, hasDistance: true, distance: 0 });
      renderObsTable();
    };
    $('btnCompute').onclick = () => runCompute(true);
    $('btnUndo').onclick = undo;
    $('btnRedo').onclick = redo;

    $('btnNew').onclick = async () => {
      if (!confirm('Create a new blank project? Your current project remains saved in History.')) return;
      const r = await callBackend('newProject', { engineVersion: state.workspace.engineVersion });
      if (r.ok) {
        state.project = r.project; state.result = r.result;
        undoStack = []; redoStack = []; updateUndoButtons();
        renderProjectInputs(); renderAllResults();
      }
    };
    $('btnSample').onclick = async () => {
      const r = await callBackend('loadSample', { engineVersion: state.workspace.engineVersion });
      if (r.ok) { state.project = r.project; state.result = r.result; renderProjectInputs(); renderAllResults(); }
    };
    $('btnLoadMandatory').onclick = async () => {
      const r = await callBackend('loadMandatoryTest', { engineVersion: state.workspace.engineVersion });
      if (r.ok) { state.project = r.project; state.result = r.result; renderProjectInputs(); renderAllResults(); }
    };
    $('btnHistory').onclick = openHistoryModal;
    $('historySearch').oninput = renderHistoryRows;

    $('btnOpenJson').onclick = async () => {
      const file = await pickTextFile([{ name: 'Traverse Project', extensions: ['json', 'travproj'] }]);
      if (!file) return;
      const r = await callBackend('importProjectJson', { jsonText: file.text });
      if (!r.ok) { showToast(r.error, true); return; }
      state.project = r.project; state.result = r.result;
      renderProjectInputs(); renderAllResults(); showToast('Project loaded');
    };
    $('btnSaveJson').onclick = async () => {
      const r = await callBackend('exportProjectJson', { project: state.project });
      if (r.ok) { await saveTextFile((state.project.projectName || 'traverse').replace(/\s+/g, '_') + '.json', r.jsonText); showToast('Project saved'); }
    };

    $('btnImport').onclick = startImportWizard;
    $('impSheetSelect').onchange = () => loadImportSheet(parseInt($('impSheetSelect').value, 10) || 0);
    $('impHeaderRow').onchange = revalidateImport;
    $('btnImportValid').onclick = () => {
      const valid = impParsedRows.filter(x => x.valid).map(x => x.station);
      if (!valid.length) { showToast('No valid rows to import.', true); return; }
      pushUndoSnapshot();
      state.project.stations = valid;
      $('importModal').classList.add('hidden');
      renderObsTable();
      runCompute(true);
      showToast(`Imported ${valid.length} valid stations`);
    };

    $('btnExportMenu').onclick = (e) => {
      e.stopPropagation();
      $('exportDropdown').classList.toggle('hidden');
    };
    document.addEventListener('click', () => $('exportDropdown').classList.add('hidden'));
    $('exportDropdown').querySelectorAll('button').forEach(btn => {
      btn.onclick = () => handleExportAction(btn.getAttribute('data-action'));
    });

    // Form controls
    ['fTopNote', 'fHeaderOrg', 'fHeaderSub', 'fFormTitle', 'fFooterLeft', 'fFooterRight'].forEach(id => {
      $(id).addEventListener('input', () => {
        const fs = state.project.formState || (state.project.formState = {});
        fs.topRightNote = $('fTopNote').value;
        fs.headerOrg = $('fHeaderOrg').value;
        fs.headerSub = $('fHeaderSub').value;
        fs.formTitle = $('fFormTitle').value;
        fs.footerLeft = $('fFooterLeft').value;
        fs.footerRight = $('fFooterRight').value;
        scheduleSaveState();
      });
    });
    $('chkLockCalc').onchange = () => {
      state.project.formState.lockCalculatedCells = $('chkLockCalc').checked;
      renderFormTab(); scheduleSaveState();
    };
    $('btnFormAddRow').onclick = () => {
      const fs = state.project.formState;
      fs.extraRows = fs.extraRows || [];
      fs.extraRows.push(Array(18).fill(''));
      renderFormTab(); scheduleSaveState();
    };
    $('btnFormRemRow').onclick = () => {
      const fs = state.project.formState;
      if (fs.extraRows && fs.extraRows.length) { fs.extraRows.pop(); renderFormTab(); scheduleSaveState(); }
    };
    $('btnFormLockCell').onclick = () => {
      if (!selectedFormCell) return;
      const fs = state.project.formState;
      fs.lockedCells = fs.lockedCells || [];
      const k = `${selectedFormCell.r}:${selectedFormCell.c}`;
      const idx = fs.lockedCells.indexOf(k);
      if (idx >= 0) fs.lockedCells.splice(idx, 1); else fs.lockedCells.push(k);
      renderFormTab(); scheduleSaveState();
    };
    $('btnFormReset').onclick = () => {
      state.project.formState.cellOverrides = {};
      renderFormTab(); scheduleSaveState();
    };
    $('btnFormPdf').onclick = () => handleExportAction('exportFormPdf');
    $('btnFormXlsx').onclick = () => handleExportAction('exportFormXlsx');
    $('btnFormPrint').onclick = printPage;
    $('pdfPageSize').onchange = () => { state.workspace.pdfA3 = $('pdfPageSize').value === 'A3'; scheduleSaveState(); };
    $('pdfOrient').onchange = () => { state.workspace.pdfLandscape = $('pdfOrient').value === 'landscape'; scheduleSaveState(); };

    // Plot interactions
    const cv = $('plotCanvas');
    cv.addEventListener('wheel', (e) => {
      e.preventDefault();
      plotZoom = Math.min(20, Math.max(0.25, plotZoom * (e.deltaY < 0 ? 1.15 : 1 / 1.15)));
      drawPlot();
    });
    cv.addEventListener('pointerdown', (e) => { plotDrag = { x: e.clientX, y: e.clientY }; cv.setPointerCapture(e.pointerId); });
    cv.addEventListener('pointermove', (e) => {
      if (!plotDrag) return;
      plotPan.x += e.clientX - plotDrag.x;
      plotPan.y += e.clientY - plotDrag.y;
      plotDrag = { x: e.clientX, y: e.clientY };
      drawPlot();
    });
    cv.addEventListener('pointerup', () => { plotDrag = null; });
    $('btnZoomIn').onclick = () => { plotZoom = Math.min(20, plotZoom * 1.25); drawPlot(); };
    $('btnZoomOut').onclick = () => { plotZoom = Math.max(0.25, plotZoom * 0.8); drawPlot(); };
    $('btnPlotFit').onclick = () => { plotZoom = 1.0; plotPan = { x: 0, y: 0 }; drawPlot(); };
    $('chkPlotGrid').onchange = drawPlot;
    $('chkPlotLabels').onchange = drawPlot;
    $('chkPlotUnadj').onchange = drawPlot;
    $('btnPlotPng').onclick = () => {
      const a = document.createElement('a');
      a.href = cv.toDataURL('image/png');
      a.download = 'traverse_plot.png';
      a.click();
    };

    $('btnCopyTsv').onclick = () => copyCoords('\t');
    $('btnCopyCsv').onclick = () => copyCoords(',');

    $('cmpMode').onchange = runComparison;
    $('cmpOtherProj').onchange = runComparison;
    $('btnRunCompare').onclick = runComparison;
    $('toolBearingIn').oninput = updateBearingTool;
    $('toolUnitVal').oninput = updateUnitTool;
    $('toolUnitMode').onchange = updateUnitTool;
    $('btnConvProjFt').onclick = () => convertProjectUnits(1);
    $('btnConvProjM').onclick = () => convertProjectUnits(0);

    document.querySelectorAll('[data-close]').forEach(b => {
      b.onclick = () => $(b.getAttribute('data-close')).classList.add('hidden');
    });

    // Shortcuts
    document.addEventListener('keydown', (e) => {
      if (e.key === 'F5') { e.preventDefault(); runCompute(true); }
      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'z') {
        if (e.shiftKey) redo(); else undo();
      } else if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'y') { redo(); }
      else if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 's') { e.preventDefault(); $('btnSaveJson').click(); }
      else if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'n') { e.preventDefault(); $('btnNew').click(); }
      else if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'p') { e.preventDefault(); printPage(); }
    });

    // Startup restore
    const boot = await callBackend('startupRestore', {});
    if (boot.ok) {
      state.workspace = boot.workspace;
      state.project = boot.project;
      state.result = boot.result;
      state.projects = boot.projects || [];
      state.history = boot.history || [];

      $('cmpOtherProj').innerHTML = state.projects.map(p => `<option value="${p.id}">${esc(p.projectName)}</option>`).join('');
      applyTheme(state.workspace.themeMode);
      updateVersionUI();
      $('chkLiveCalc').checked = state.workspace.liveRecalc !== false;
      $('pdfPageSize').value = state.workspace.pdfA3 ? 'A3' : 'A4';
      $('pdfOrient').value = state.workspace.pdfLandscape ? 'landscape' : 'portrait';

      renderProjectInputs();
      renderAllResults();
      switchTab(state.workspace.activeTab || 0);
      if (boot.workspace.scrollPositions?.main) {
        $('mainScroll').scrollTop = boot.workspace.scrollPositions.main;
      }
      if (boot.recoveredFromBackup) showToast('Recovered previous state from automatic backup.');
    }
    updateBearingTool();
    updateUnitTool();
  }

  function copyCoords(sep) {
    const lines = [];
    document.querySelectorAll('#coordsTable tr').forEach(tr => {
      const cells = Array.from(tr.children).map(td => sep === ',' ? `"${td.textContent.replace(/"/g, '""')}"` : td.textContent);
      lines.push(cells.join(sep));
    });
    navigator.clipboard?.writeText(lines.join('\n'));
    showToast(`Copied coordinates (${sep === ',' ? 'CSV' : 'TSV'})`);
  }

  function convertProjectUnits(targetUnit) {
    const p = state.project;
    if (!p || p.distanceUnit === targetUnit) return;
    pushUndoSnapshot();
    const factor = (targetUnit === 1) ? (1 / 0.3048) : 0.3048;
    p.initEasting *= factor; p.initNorthing *= factor;
    p.endEasting *= factor; p.endNorthing *= factor;
    if (p.hasInitElevation) p.initElevation *= factor;
    p.stations.forEach(s => {
      if (s.hasDistance) s.distance *= factor;
      if (s.hasElevation) s.elevation *= factor;
    });
    p.distanceUnit = targetUnit;
    renderProjectInputs();
    runCompute(true);
  }

  window.addEventListener('DOMContentLoaded', init);
})();
