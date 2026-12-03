(function () {
  const { callBackend, pickTextFile, pickBinaryFile, saveTextFile, saveBinaryFile, printPage } = window.AppBridge;

  let state = {
    workspace: { activeTab: 0, themeMode: 'system', engineVersion: 1, liveRecalc: true, pdfA3: false, pdfLandscape: true, scrollPositions: {} },
    project: null,
    result: null,
    projects: [],
    history: [],
    inputEpoch: 0,
    computeSeq: 0,
    isDirty: false,
    isComputing: false,
    lastError: null,
    clientErrors: []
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
    if (!t) return;
    t.textContent = msg;
    t.style.background = isError ? '#991b1b' : '#111827';
    t.classList.remove('hidden');
    clearTimeout(t._tid);
    t._tid = setTimeout(() => t.classList.add('hidden'), 3200);
  }

  function safeNum(v, fallback = 0) {
    const n = Number(v);
    return Number.isFinite(n) ? n : fallback;
  }

  function fmt(v, dec = 3) {
    const n = Number(v);
    return Number.isFinite(n) ? n.toFixed(dec) : '—';
  }

  function fmtSigned(v, dec = 3) {
    const n = Number(v);
    if (!Number.isFinite(n)) return '—';
    return (n >= 0 ? '+' : '') + n.toFixed(dec);
  }

  function decomposeDmsJs(decDeg, wrap360 = false) {
    let sign = 1;
    let val = safeNum(decDeg, 0);
    if (wrap360) {
      val = ((val % 360) + 360) % 360;
    } else if (val < 0) {
      sign = -1;
      val = -val;
    }
    const totalCs = Math.round(val * 360000);
    const deg = Math.floor(totalCs / 360000);
    const rem = totalCs % 360000;
    const min = Math.floor(rem / 6000);
    const sec = Number(((rem % 6000) / 100).toFixed(2));
    return { sign, deg, min, sec };
  }

  function dmsToDecJs(deg, min, sec, sign = 1) {
    const mag = Math.abs(safeNum(deg, 0)) + Math.abs(safeNum(min, 0)) / 60 + Math.abs(safeNum(sec, 0)) / 3600;
    return sign < 0 ? -mag : mag;
  }

  function pushUndoSnapshot() {
    if (!state.project) return;
    undoStack.push(JSON.stringify(state.project));
    if (undoStack.length > 50) undoStack.shift();
    redoStack = [];
    updateUndoButtons();
  }

  function updateUndoButtons() {
    if ($('btnUndo')) $('btnUndo').disabled = undoStack.length === 0;
    if ($('btnRedo')) $('btnRedo').disabled = redoStack.length === 0;
  }

  function undo() {
    if (!undoStack.length) return;
    redoStack.push(JSON.stringify(state.project));
    state.project = JSON.parse(undoStack.pop());
    updateUndoButtons();
    renderProjectInputs();
    markProjectChanged(true);
  }

  function redo() {
    if (!redoStack.length) return;
    undoStack.push(JSON.stringify(state.project));
    state.project = JSON.parse(redoStack.pop());
    updateUndoButtons();
    renderProjectInputs();
    markProjectChanged(true);
  }

  function applyTheme(mode) {
    document.body.setAttribute('data-theme', mode || 'system');
    if ($('themeSelect')) $('themeSelect').value = mode || 'system';
    drawPlot();
  }

  function switchTab(idx) {
    state.workspace.activeTab = idx;
    document.querySelectorAll('.tab-btn').forEach((b, i) => b.classList.toggle('active', i === idx));
    document.querySelectorAll('.tab-pane').forEach((p, i) => p.classList.toggle('active', i === idx));
    if (idx === 2) { renderFormulaChecks(); renderStepsTab(); }
    if (idx === 3) { drawPlot(); renderCoordsTable(); }
    if (idx === 4) { renderChecksTable(); runComparison(); }
    scheduleSaveState();
  }

  function updateVersionUI() {
    const isLeg = state.workspace.engineVersion === 0;
    const btn = $('btnVersionToggle');
    if (!btn) return;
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
    }, 280);
  }

  function updateCalcStatusPill() {
    const pill = $('calcStatusPill');
    if (!pill) return;
    if (state.isComputing) {
      pill.className = 'pill pill-info';
      pill.textContent = 'Calculating...';
    } else if (state.clientErrors.length > 0 || state.lastError || (state.result && !state.result.isValid)) {
      pill.className = 'pill pill-fail';
      pill.textContent = 'Error — Check Inputs';
    } else if (state.isDirty) {
      pill.className = 'pill pill-warn';
      pill.textContent = state.workspace.liveRecalc ? 'Updating...' : 'Stale — Click Calculate Traverse';
    } else if (state.result && !state.result.validationPassed) {
      pill.className = 'pill pill-fail';
      pill.textContent = 'Calculated (Check Failed)';
    } else if (state.result && state.result.warnings && state.result.warnings.length) {
      pill.className = 'pill pill-warn';
      pill.textContent = 'Up to date (Warnings)';
    } else if (state.result && state.result.isValid) {
      pill.className = 'pill pill-pass';
      pill.textContent = 'Up to date';
    } else {
      pill.className = 'pill pill-info';
      pill.textContent = 'Ready';
    }
  }

  function updateObsAutoCounters() {
    const p = state.project;
    if (!p) return;
    const stns = p.stations || [];
    const u = p.distanceUnit === 1 ? 'ft' : 'm';
    const dec = p.decimalPlaces ?? 3;
    const isDirect = (p.angleType === 3 || p.angleType === 4);
    const isClosed = (p.traverseType === 0);

    let obsAnglesCnt = 0;
    let brgCnt = 0;
    let perim = 0;
    stns.forEach((st, idx) => {
      const needAng = isClosed || isDirect || idx > 0;
      if (st.hasAngle !== false && (needAng || st.angleDeg || st.angleMin || st.angleSec || st.angleDecimalDeg)) {
        obsAnglesCnt++;
      }
      if (st.hasBearing) brgCnt++;
      if (st.hasDistance !== false && Number.isFinite(Number(st.distance)) && Number(st.distance) > 0) {
        perim += Number(st.distance);
      }
    });

    if ($('autoStationCount')) $('autoStationCount').value = `${stns.length}`;
    if ($('autoAngleCount')) $('autoAngleCount').value = `${obsAnglesCnt}`;
    if ($('autoBearingCount')) $('autoBearingCount').value = `${isDirect ? obsAnglesCnt : brgCnt}`;
    if ($('autoPerimeter')) $('autoPerimeter').value = `${perim.toFixed(dec)} ${u}`;
    if ($('autoRefStation')) {
      const r = state.result;
      if (r && r.isValid && !state.isDirty && r.referenceStationName) {
        const refBrg = r.stations[r.referenceBearingIndex]?.bearingDms || '';
        $('autoRefStation').value = `${r.referenceStationName} (${refBrg})`;
      } else {
        const firstBrgIdx = stns.findIndex(s => s.hasBearing);
        $('autoRefStation').value = firstBrgIdx >= 0 ? (stns[firstBrgIdx].stationName || `Row ${firstBrgIdx + 1}`) : 'None';
      }
    }
  }

  function validateProjectInputsClient() {
    const p = state.project;
    if (!p) return [];
    const errs = [];
    const invalidInputs = [];

    const checkFinitePos = (val, label, allowZero = false) => {
      if (val === '' || val === null || val === undefined || !Number.isFinite(Number(val))) {
        errs.push(`${label} is missing or invalid.`);
        return false;
      }
      const num = Number(val);
      if (allowZero ? num < 0 : num <= 0) {
        errs.push(`${label} must be ${allowZero ? '>= 0' : '> 0'}.`);
        return false;
      }
      return true;
    };

    if (p._invalidInitE || !Number.isFinite(Number(p.initEasting))) errs.push('Starting Easting (E₀) must be a valid number.');
    if (p._invalidInitN || !Number.isFinite(Number(p.initNorthing))) errs.push('Starting Northing (N₀) must be a valid number.');
    if (p._invalidInitZ) errs.push('Starting Elevation (Z₀) must be a valid number or left blank.');
    if (p.traverseType === 1) {
      if (p._invalidEndE || !Number.isFinite(Number(p.endEasting))) errs.push('Closing End Easting must be a valid number.');
      if (p._invalidEndN || !Number.isFinite(Number(p.endNorthing))) errs.push('Closing End Northing must be a valid number.');
      if (p._invalidEndZ) errs.push('Closing End Elevation must be a valid number or left blank.');
    }

    if (p._invalidAngA || !checkFinitePos(p.angularConstantA, 'Angular Tolerance Constant (a)', false)) { /* recorded */ }
    if (p._invalidLegacyMax || !checkFinitePos(p.maxAngularMisclosureSec, 'Legacy Maximum Angular Error', false)) { /* recorded */ }
    if (p._invalidMinPrec || !checkFinitePos(p.minRelativePrecision, 'Minimum Required Precision (1:N)', true)) { /* recorded */ }
    if (p._invalidCoordTol || !checkFinitePos(p.coordClosureTol, 'Coordinate Closure Tolerance', false)) { /* recorded */ }
    if (p._invalidLevelTol || !checkFinitePos(p.levelClosureConstM, 'Levelling Tolerance Constant', false)) { /* recorded */ }

    const isDD = (p.angleInputMode === 1);
    const isDefl = (p.angleType === 2);
    const isClosed = (p.traverseType === 0);
    const isDirect = (p.angleType === 3 || p.angleType === 4);

    const seenNames = new Map();
    const seenIds = new Map();

    (p.stations || []).forEach((st, idx) => {
      const rowNum = idx + 1;
      const nm = String(st.stationName || '').trim();
      const pid = String(st.pointId || '').trim();
      const rowTag = nm ? `Station '${nm}' (Row ${rowNum})` : `Row ${rowNum}`;

      if (!nm) {
        errs.push(`Row ${rowNum}: Missing Station name.`);
        invalidInputs.push({ idx, key: 'stationName' });
      } else {
        const key = nm.toLowerCase();
        if (seenNames.has(key)) {
          errs.push(`Duplicate Station name '${nm}' (Rows ${seenNames.get(key)} and ${rowNum}).`);
          invalidInputs.push({ idx, key: 'stationName' });
        } else {
          seenNames.set(key, rowNum);
        }
      }

      if (pid) {
        const pidKey = pid.toLowerCase();
        if (seenIds.has(pidKey)) {
          errs.push(`Duplicate Point ID '${pid}' (Rows ${seenIds.get(pidKey)} and ${rowNum}).`);
          invalidInputs.push({ idx, key: 'pointId' });
        } else {
          seenIds.set(pidKey, rowNum);
        }
      }

      if (!st.hasDistance || st._invalidDist || !Number.isFinite(Number(st.distance)) || Number(st.distance) <= 0) {
        errs.push(`${rowTag}: Distance must be greater than 0.`);
        invalidInputs.push({ idx, key: 'distance' });
      }
      if (st._invalidElev) {
        errs.push(`${rowTag}: Elevation must be a valid number or blank.`);
        invalidInputs.push({ idx, key: 'elevation' });
      }

      const needAngle = isClosed || isDirect || idx > 0;
      if (!isDD && (needAngle || st._anyAngleTyped)) {
        if (st._badAngleDeg || !Number.isInteger(st.angleDeg) || st.angleDeg < 0 || (isDefl ? st.angleDeg >= 180 : st.angleDeg >= 360)) {
          errs.push(`${rowTag}: Angle Degrees must be ${isDefl ? '0–179' : '0–359'} (whole number).`);
          invalidInputs.push({ idx, key: 'angleDeg' });
        }
        if (st._badAngleMin || !Number.isInteger(st.angleMin) || st.angleMin < 0 || st.angleMin > 59) {
          errs.push(`${rowTag}: Angle Minutes must be an integer between 0 and 59.`);
          invalidInputs.push({ idx, key: 'angleMin' });
        }
        if (st._badAngleSec || !Number.isFinite(st.angleSec) || st.angleSec < 0 || st.angleSec >= 60) {
          errs.push(`${rowTag}: Angle Seconds must be between 0 and 59.999 (< 60).`);
          invalidInputs.push({ idx, key: 'angleSec' });
        }
      } else if (isDD && needAngle) {
        if (!st.hasAngle || st._badAngleFull || !Number.isFinite(Number(st.angleDecimalDeg))) {
          errs.push(`${rowTag}: Missing or invalid angle value.`);
          invalidInputs.push({ idx, key: 'angleFull' });
        }
      }

      if (!isDirect && st.hasBearing && !isDD) {
        if (st._badBrgDeg || !Number.isInteger(st.bearingDeg) || st.bearingDeg < 0 || st.bearingDeg >= 360) {
          errs.push(`${rowTag}: Bearing Degrees must be 0–359 (whole number).`);
          invalidInputs.push({ idx, key: 'brgDeg' });
        }
        if (st._badBrgMin || !Number.isInteger(st.bearingMin) || st.bearingMin < 0 || st.bearingMin > 59) {
          errs.push(`${rowTag}: Bearing Minutes must be an integer between 0 and 59.`);
          invalidInputs.push({ idx, key: 'brgMin' });
        }
        if (st._badBrgSec || !Number.isFinite(st.bearingSec) || st.bearingSec < 0 || st.bearingSec >= 60) {
          errs.push(`${rowTag}: Bearing Seconds must be between 0 and 59.999 (< 60).`);
          invalidInputs.push({ idx, key: 'brgSec' });
        }
      } else if (!isDirect && st.hasBearing && isDD) {
        if (st._badBrgDD || !Number.isFinite(Number(st.bearingDecimalDeg))) {
          errs.push(`${rowTag}: Invalid decimal bearing.`);
          invalidInputs.push({ idx, key: 'bearingDD' });
        }
      }
    });

    // Update inline error highlights in obsTable without destroying focus
    document.querySelectorAll('#obsBody input.input-invalid').forEach(el => el.classList.remove('input-invalid'));
    invalidInputs.forEach(({ idx, key }) => {
      const tr = $('obsBody')?.children[idx];
      const inp = tr?.querySelector(`[data-k="${key}"]`);
      if (inp) inp.classList.add('input-invalid');
    });

    const errBox = $('obsInlineErrors');
    if (errBox) {
      if (errs.length) {
        errBox.classList.remove('hidden');
        errBox.innerHTML = '<strong>Input Validation Error(s):</strong><br>• ' + errs.map(esc).join('<br>• ');
      } else {
        errBox.classList.add('hidden');
        errBox.innerHTML = '';
      }
    }

    state.clientErrors = errs;
    return errs;
  }

  function markStaleUI() {
    const qs = $('quickSummaryCard');
    if (qs && !qs.classList.contains('hidden')) qs.classList.add('summary-stale');
    document.querySelectorAll('#obsBody [data-calc-brg]').forEach(cell => cell.classList.add('stale-tag'));
    const banner = $('statusBanner');
    if (banner && state.isDirty && !state.workspace.liveRecalc) {
      banner.textContent = 'Inputs modified — cached results are stale. Click "Calculate Traverse" to update all results.';
      banner.className = 'banner warn';
    }
    updateCalcStatusPill();
  }

  function markProjectChanged(forceImmediate = false) {
    state.inputEpoch++;
    state.isDirty = true;
    updateObsAutoCounters();
    validateProjectInputsClient();
    scheduleSaveState();

    if (forceImmediate) {
      runCompute(false);
    } else if (state.workspace.liveRecalc) {
      markStaleUI();
      clearTimeout(liveTimer);
      liveTimer = setTimeout(() => runCompute(false), 140);
    } else {
      markStaleUI();
    }
  }

  function sanitizeProjectForBackend(proj) {
    const clone = JSON.parse(JSON.stringify(proj));
    // Strip transient UI flags
    Object.keys(clone).forEach(k => { if (k.startsWith('_')) delete clone[k]; });
    (clone.stations || []).forEach(st => {
      Object.keys(st).forEach(k => { if (k.startsWith('_')) delete st[k]; });
    });
    return clone;
  }

  async function runCompute(recordHistory = false) {
    if (!state.project) return;
    clearTimeout(liveTimer);

    const clientErrs = validateProjectInputsClient();
    if (clientErrs.length > 0) {
      state.computeSeq++; // Cancel any older in-flight computation
      state.isComputing = false;
      state.isDirty = false;
      state.result = null;
      state.lastError = clientErrs.join(' | ');
      renderAllResults();
      if (recordHistory) showToast(clientErrs[0], true);
      return;
    }

    const reqSeq = ++state.computeSeq;
    const reqEpoch = state.inputEpoch;
    state.project.engineVersion = state.workspace.engineVersion;
    const cleanProj = sanitizeProjectForBackend(state.project);

    state.isComputing = true;
    updateCalcStatusPill();

    let resp;
    try {
      resp = await callBackend('compute', {
        project: cleanProj,
        workspace: state.workspace,
        recordHistory
      });
    } catch (e) {
      if (reqSeq !== state.computeSeq) return;
      state.isComputing = false;
      state.result = null;
      state.lastError = e?.message || 'Backend communication error';
      renderAllResults();
      showToast(state.lastError, true);
      return;
    }

    if (reqSeq !== state.computeSeq) return; // Discard stale out-of-order response
    state.isComputing = false;

    if (!resp || !resp.ok) {
      state.result = null;
      state.lastError = (resp && resp.error) ? resp.error : 'Computation failed';
      renderAllResults();
      showToast(state.lastError, true);
      return;
    }

    // Never overwrite user's live-edited project fields with stale response snapshot!
    if (resp.project) {
      state.project.id = resp.project.id;
      state.project.createdIso = resp.project.createdIso;
      state.project.updatedIso = resp.project.updatedIso;
      state.project.lastSummary = resp.project.lastSummary;
    }

    state.result = resp.result;
    if (state.result) state.result._epoch = reqEpoch;
    state.lastError = null;

    if (state.inputEpoch !== reqEpoch) {
      // More edits occurred while RPC was in flight
      state.isDirty = true;
      renderAllResults();
      if (state.workspace.liveRecalc) {
        liveTimer = setTimeout(() => runCompute(false), 80);
      }
    } else {
      state.isDirty = false;
      renderAllResults();
    }
  }

  function bindConfigInputs() {
    const mapText = [
      ['pProjectName', 'projectName'], ['pLocation', 'location'], ['pDate', 'computationDate'],
      ['pSurveyor', 'surveyor'], ['pInstrument', 'instrument'], ['pComputedBy', 'computedBy'],
      ['pCheckedBy', 'checkedBy']
    ];
    mapText.forEach(([id, key]) => {
      const el = $(id);
      if (!el) return;
      el.addEventListener('focus', () => { el._prevSnap = JSON.stringify(state.project); });
      el.addEventListener('change', () => {
        if (el._prevSnap) { undoStack.push(el._prevSnap); redoStack = []; updateUndoButtons(); }
      });
      el.addEventListener('input', () => {
        state.project[key] = el.value;
        renderFormTab();
        scheduleSaveState();
      });
    });

    const mapNum = [
      ['pInitE', 'initEasting', '_invalidInitE', false],
      ['pInitN', 'initNorthing', '_invalidInitN', false],
      ['pEndE', 'endEasting', '_invalidEndE', false],
      ['pEndN', 'endNorthing', '_invalidEndN', false],
      ['pAngA', 'angularConstantA', '_invalidAngA', true],
      ['pLegacyMax', 'maxAngularMisclosureSec', '_invalidLegacyMax', true],
      ['pMinPrec', 'minRelativePrecision', '_invalidMinPrec', false],
      ['pCoordTol', 'coordClosureTol', '_invalidCoordTol', true],
      ['pLevelTol', 'levelClosureConstM', '_invalidLevelTol', true]
    ];
    mapNum.forEach(([id, key, errFlag, mustPos]) => {
      const el = $(id);
      if (!el) return;
      el.addEventListener('focus', () => { el._prevSnap = JSON.stringify(state.project); });
      el.addEventListener('change', () => {
        if (el._prevSnap) { undoStack.push(el._prevSnap); redoStack = []; updateUndoButtons(); }
      });
      el.addEventListener('input', () => {
        const raw = el.value.trim();
        const v = Number(raw);
        const bad = raw === '' || !Number.isFinite(v) || (mustPos && v <= 0) || (key === 'minRelativePrecision' && v < 0);
        state.project[errFlag] = bad;
        el.classList.toggle('input-invalid', bad);
        if (!bad) state.project[key] = v;
        syncFormulaInputsFromProject();
        markProjectChanged(false);
      });
    });

    $('pInitZ').addEventListener('focus', () => { $('pInitZ')._prevSnap = JSON.stringify(state.project); });
    $('pInitZ').addEventListener('change', () => {
      if ($('pInitZ')._prevSnap) { undoStack.push($('pInitZ')._prevSnap); redoStack = []; updateUndoButtons(); }
    });
    $('pInitZ').addEventListener('input', () => {
      const raw = $('pInitZ').value.trim();
      if (raw === '') {
        state.project.hasInitElevation = false;
        state.project.initElevation = 0;
        state.project._invalidInitZ = false;
        $('pInitZ').classList.remove('input-invalid');
      } else {
        const v = Number(raw);
        state.project._invalidInitZ = !Number.isFinite(v);
        $('pInitZ').classList.toggle('input-invalid', state.project._invalidInitZ);
        if (Number.isFinite(v)) {
          state.project.hasInitElevation = true;
          state.project.initElevation = v;
        }
      }
      markProjectChanged(false);
    });

    if ($('pEndZ')) {
      $('pEndZ').addEventListener('focus', () => { $('pEndZ')._prevSnap = JSON.stringify(state.project); });
      $('pEndZ').addEventListener('change', () => {
        if ($('pEndZ')._prevSnap) { undoStack.push($('pEndZ')._prevSnap); redoStack = []; updateUndoButtons(); }
      });
      $('pEndZ').addEventListener('input', () => {
        const raw = $('pEndZ').value.trim();
        if (raw === '') {
          state.project.hasClosingElevation = false;
          state.project.endElevation = 0;
          state.project._invalidEndZ = false;
          $('pEndZ').classList.remove('input-invalid');
        } else {
          const v = Number(raw);
          state.project._invalidEndZ = !Number.isFinite(v);
          $('pEndZ').classList.toggle('input-invalid', state.project._invalidEndZ);
          if (Number.isFinite(v)) {
            state.project.hasClosingElevation = true;
            state.project.endElevation = v;
          }
        }
        markProjectChanged(false);
      });
    }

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
        const prevVal = state.project[key];
        const nextVal = parseInt($(id).value, 10);
        state.project[key] = nextVal;

        // Preserve angle/bearing values cleanly when switching between DMS (0) and Decimal Degrees (1)
        if (key === 'angleInputMode' && prevVal !== nextVal) {
          (state.project.stations || []).forEach(st => {
            if (nextVal === 1) {
              // DMS -> DD
              st.angleDecimalDeg = dmsToDecJs(st.angleDeg, st.angleMin, st.angleSec, (state.project.angleType === 2 && st.deflectionDir < 0) ? -1 : 1);
              if (st.hasBearing) {
                st.bearingDecimalDeg = dmsToDecJs(st.bearingDeg, st.bearingMin, st.bearingSec, 1);
              }
            } else {
              // DD -> DMS
              const da = decomposeDmsJs(st.angleDecimalDeg, false);
              st.angleDeg = da.deg; st.angleMin = da.min; st.angleSec = da.sec;
              st.deflectionDir = da.sign;
              if (st.hasBearing) {
                const db = decomposeDmsJs(st.bearingDecimalDeg, true);
                st.bearingDeg = db.deg; st.bearingMin = db.min; st.bearingSec = db.sec;
                st.rawBearingText = '';
              }
            }
          });
        }

        renderObsTable();
        markProjectChanged(true);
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
    if ($('pEndZ')) $('pEndZ').value = p.hasClosingElevation ? String(p.endElevation ?? '') : '';
    $('pAngA').value = p.angularConstantA ?? 15;
    $('pLegacyMax').value = p.maxAngularMisclosureSec ?? 300;
    $('pMinPrec').value = p.minRelativePrecision ?? 0;
    $('pCoordTol').value = p.coordClosureTol ?? 0.001;
    $('pLevelTol').value = p.levelClosureConstM ?? 0.005;

    document.querySelectorAll('#tab-0 .input-invalid').forEach(el => el.classList.remove('input-invalid'));
    const isLink = (p.traverseType === 1);
    document.querySelectorAll('.link-only').forEach(el => el.classList.toggle('hidden', !isLink));
    renderObsTable();
    updateObsAutoCounters();
    syncFormulaInputsFromProject();
  }

  function renderObsTable() {
    const p = state.project;
    if (!p) return;
    const isLink = (p.traverseType === 1);
    document.querySelectorAll('.link-only').forEach(el => el.classList.toggle('hidden', !isLink));

    const isDD = (p.angleInputMode === 1);
    const isDefl = (p.angleType === 2);
    const isDirect = (p.angleType === 3 || p.angleType === 4);
    const u = (p.distanceUnit === 1) ? 'ft' : 'm';

    const hdrs = ['S.N', 'Point ID', 'Station'];
    if (isDD) {
      hdrs.push(isDirect ? 'Bearing / Azimuth (DD)' : 'Observed Angle (DD)');
    } else {
      hdrs.push(isDirect ? 'Bearing / Azimuth (Deg ° | Min ′ | Sec ″)' : 'Observed Angle (Deg ° | Min ′ | Sec ″)');
      if (isDefl) hdrs.push('Dir');
    }
    if (!isDirect) {
      hdrs.push(isDD ? 'Known Bearing (DD, Opt.)' : 'Known Bearing (Deg ° | Min ′ | Sec ″, Opt.)', 'Calc. Bearing (Auto)');
    }
    hdrs.push(`Distance (${u})`, `Elev (${u}, Opt.)`, 'Remarks', '');
    $('obsHeadRow').innerHTML = hdrs.map(h => `<th>${esc(h)}</th>`).join('');

    const tbody = $('obsBody');
    tbody.innerHTML = '';

    p.stations.forEach((st, idx) => {
      // Ensure bearing DMS fields are populated if rawBearingText came from legacy/sample
      if (st.hasBearing && !isDD && (st.bearingDeg === undefined || (st.bearingDeg === 0 && st.bearingMin === 0 && st.bearingSec === 0 && st.bearingDecimalDeg > 0))) {
        const db = decomposeDmsJs(st.bearingDecimalDeg, true);
        st.bearingDeg = db.deg; st.bearingMin = db.min; st.bearingSec = db.sec;
      }

      const tr = document.createElement('tr');
      const resSt = (state.result && state.result.isValid && !state.isDirty && state.result.stations[idx]) ? state.result.stations[idx] : null;

      let html = `<td>${idx + 1}</td>`;
      html += `<td><input data-k="pointId" value="${escAttr(st.pointId || '')}" placeholder="P${idx + 1}" style="width:62px"></td>`;
      html += `<td><input data-k="stationName" value="${escAttr(st.stationName || '')}" placeholder="Stn" style="width:74px"></td>`;

      if (isDD) {
        const val = st.hasAngle === false ? '' : String(st.angleDecimalDeg ?? '');
        html += `<td><input type="number" step="any" data-k="angleFull" value="${escAttr(val)}" style="width:120px" placeholder="e.g. 108.4042"></td>`;
      } else {
        const dVal = st._blankDeg ? '' : (st.angleDeg ?? '');
        const mVal = st._blankMin ? '' : (st.angleMin ?? '');
        const sVal = st._blankSec ? '' : (st.angleSec ?? '');
        html += `<td><div class="dms-inline">
          <input type="number" step="1" data-k="angleDeg" value="${escAttr(String(dVal))}" placeholder="0" title="Degrees (°) — blank becomes 0">
          <span class="dms-sep">°</span>
          <input type="number" min="0" max="59" step="1" data-k="angleMin" value="${escAttr(String(mVal))}" placeholder="0" title="Minutes (′) 0–59 — blank becomes 0">
          <span class="dms-sep">′</span>
          <input type="number" min="0" max="59.9999" step="any" data-k="angleSec" value="${escAttr(String(sVal))}" placeholder="0" title="Seconds (″) 0–59.99 — blank becomes 0">
          <span class="dms-sep">″</span>
        </div></td>`;
        if (isDefl) {
          html += `<td><select data-k="deflectionDir" style="width:64px">
            <option value="1" ${st.deflectionDir >= 0 ? 'selected' : ''}>R (+)</option>
            <option value="-1" ${st.deflectionDir < 0 ? 'selected' : ''}>L (-)</option>
          </select></td>`;
        }
      }

      if (!isDirect) {
        if (isDD) {
          const bVal = st.hasBearing ? String(st.bearingDecimalDeg ?? '') : '';
          html += `<td><input type="number" step="any" data-k="bearingDD" value="${escAttr(bVal)}" style="width:110px" placeholder="Opt. DD"></td>`;
        } else {
          const bdVal = st.hasBearing && !st._blankBrgDeg ? (st.bearingDeg ?? 0) : '';
          const bmVal = st.hasBearing && !st._blankBrgMin ? (st.bearingMin ?? 0) : '';
          const bsVal = st.hasBearing && !st._blankBrgSec ? (st.bearingSec ?? 0) : '';
          html += `<td><div class="dms-inline">
            <input type="number" step="1" data-k="brgDeg" value="${escAttr(String(bdVal))}" placeholder="0" title="Bearing Degrees (°) — blank becomes 0">
            <span class="dms-sep">°</span>
            <input type="number" min="0" max="59" step="1" data-k="brgMin" value="${escAttr(String(bmVal))}" placeholder="0" title="Bearing Minutes (′) 0–59 — blank becomes 0">
            <span class="dms-sep">′</span>
            <input type="number" min="0" max="59.9999" step="any" data-k="brgSec" value="${escAttr(String(bsVal))}" placeholder="0" title="Bearing Seconds (″) 0–59.99 — blank becomes 0">
            <span class="dms-sep">″</span>
          </div></td>`;
        }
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

      html += `<td><input type="number" step="any" data-k="distance" value="${st.hasDistance !== false ? (st.distance ?? '') : ''}" style="width:88px" placeholder="> 0"></td>`;
      html += `<td><input type="number" step="any" data-k="elevation" value="${st.hasElevation ? (st.elevation ?? '') : ''}" style="width:84px" placeholder="Opt."></td>`;
      html += `<td><input data-k="remarks" value="${escAttr(st.remarks || '')}" style="width:105px" placeholder="Note"></td>`;
      html += `<td><button class="btn btn-danger" data-del="${idx}" title="Remove Station Row">✕</button></td>`;

      tr.innerHTML = html;
      tbody.appendChild(tr);

      const syncBrgRow = () => {
        const dEl = tr.querySelector('[data-k="brgDeg"]');
        const mEl = tr.querySelector('[data-k="brgMin"]');
        const sEl = tr.querySelector('[data-k="brgSec"]');
        if (!dEl || !mEl || !sEl) return;
        const dr = String(dEl.value ?? '').trim(), mr = String(mEl.value ?? '').trim(), sr = String(sEl.value ?? '').trim();
        st._blankBrgDeg = (dr === '');
        st._blankBrgMin = (mr === '');
        st._blankBrgSec = (sr === '');
        if (dr === '' && mr === '' && sr === '') {
          st.hasBearing = false;
          st.bearingDeg = 0; st.bearingMin = 0; st.bearingSec = 0;
          st.bearingDecimalDeg = 0; st.rawBearingText = '';
          st._badBrgDeg = false; st._badBrgMin = false; st._badBrgSec = false;
        } else {
          st.hasBearing = true;
          const dv = dr === '' ? 0 : Number(dr);
          const mv = mr === '' ? 0 : Number(mr);
          const sv = sr === '' ? 0 : Number(sr);
          st._badBrgDeg = !Number.isInteger(dv) || dv < 0 || dv >= 360;
          st._badBrgMin = !Number.isInteger(mv) || mv < 0 || mv > 59;
          st._badBrgSec = !Number.isFinite(sv) || sv < 0 || sv >= 60;
          st.bearingDeg = Number.isInteger(dv) ? dv : 0;
          st.bearingMin = Number.isInteger(mv) ? mv : 0;
          st.bearingSec = Number.isFinite(sv) ? sv : 0;
          st.bearingDecimalDeg = dmsToDecJs(st.bearingDeg, st.bearingMin, st.bearingSec, 1);
          st.rawBearingText = ''; // Ensure C++ reads structured DMS fields directly
        }
        state.project.hasInitBearing = false;
      };

      tr.querySelectorAll('input, select').forEach(el => {
        el.addEventListener('focus', () => { el._prevSnap = JSON.stringify(state.project); });
        el.addEventListener('change', () => {
          if (el._prevSnap) { undoStack.push(el._prevSnap); redoStack = []; updateUndoButtons(); }
        });
        el.addEventListener('input', () => {
          const k = el.getAttribute('data-k');
          const v = el.value;
          const trm = v.trim();
          if (k === 'pointId') st.pointId = v;
          else if (k === 'stationName') st.stationName = v;
          else if (k === 'angleDeg') {
            st.hasAngle = true;
            st._anyAngleTyped = true;
            st._blankDeg = (trm === '');
            const dv = trm === '' ? 0 : Number(trm);
            st._badAngleDeg = !Number.isInteger(dv) || dv < 0 || (isDefl ? dv >= 180 : dv >= 360);
            st.angleDeg = Number.isInteger(dv) ? dv : 0;
            st.rawAngleText = '';
            st.angleDecimalDeg = dmsToDecJs(st.angleDeg, st.angleMin, st.angleSec, isDefl && st.deflectionDir < 0 ? -1 : 1);
          } else if (k === 'angleMin') {
            st.hasAngle = true;
            st._anyAngleTyped = true;
            st._blankMin = (trm === '');
            const mv = trm === '' ? 0 : Number(trm);
            st._badAngleMin = !Number.isInteger(mv) || mv < 0 || mv > 59;
            st.angleMin = Number.isInteger(mv) ? mv : 0;
            st.rawAngleText = '';
            st.angleDecimalDeg = dmsToDecJs(st.angleDeg, st.angleMin, st.angleSec, isDefl && st.deflectionDir < 0 ? -1 : 1);
          } else if (k === 'angleSec') {
            st.hasAngle = true;
            st._anyAngleTyped = true;
            st._blankSec = (trm === '');
            const sv = trm === '' ? 0 : Number(trm);
            st._badAngleSec = !Number.isFinite(sv) || sv < 0 || sv >= 60;
            st.angleSec = Number.isFinite(sv) ? sv : 0;
            st.rawAngleText = '';
            st.angleDecimalDeg = dmsToDecJs(st.angleDeg, st.angleMin, st.angleSec, isDefl && st.deflectionDir < 0 ? -1 : 1);
          } else if (k === 'deflectionDir') {
            st.deflectionDir = parseInt(v, 10) || 1;
            st.angleDecimalDeg = dmsToDecJs(st.angleDeg, st.angleMin, st.angleSec, st.deflectionDir < 0 ? -1 : 1);
          } else if (k === 'angleFull') {
            st.hasAngle = trm !== '';
            st.rawAngleText = '';
            const fv = Number(trm);
            st._badAngleFull = (trm !== '' && !Number.isFinite(fv));
            st.angleDecimalDeg = Number.isFinite(fv) ? fv : 0;
            const dms = decomposeDmsJs(st.angleDecimalDeg, false);
            st.angleDeg = dms.deg; st.angleMin = dms.min; st.angleSec = dms.sec; st.deflectionDir = dms.sign;
          } else if (k === 'brgDeg' || k === 'brgMin' || k === 'brgSec') {
            syncBrgRow();
          } else if (k === 'bearingDD') {
            if (trm === '') {
              st.hasBearing = false; st.bearingDecimalDeg = 0; st.rawBearingText = ''; st._badBrgDD = false;
            } else {
              const bv = Number(trm);
              st.hasBearing = true;
              st._badBrgDD = !Number.isFinite(bv);
              st.bearingDecimalDeg = Number.isFinite(bv) ? bv : 0;
              st.rawBearingText = '';
              const dms = decomposeDmsJs(st.bearingDecimalDeg, true);
              st.bearingDeg = dms.deg; st.bearingMin = dms.min; st.bearingSec = dms.sec;
            }
            state.project.hasInitBearing = false;
          } else if (k === 'distance') {
            st.hasDistance = trm !== '';
            const dv = Number(trm);
            st._invalidDist = (trm !== '' && (!Number.isFinite(dv) || dv <= 0));
            st.distance = Number.isFinite(dv) ? dv : 0;
          } else if (k === 'elevation') {
            if (trm === '') {
              st.hasElevation = false; st.elevation = 0; st._invalidElev = false;
            } else {
              const zv = Number(trm);
              st.hasElevation = true;
              st._invalidElev = !Number.isFinite(zv);
              st.elevation = Number.isFinite(zv) ? zv : 0;
            }
          } else if (k === 'remarks') {
            st.remarks = v;
          }
          markProjectChanged(false);
        });
      });

      tr.querySelector(`[data-del="${idx}"]`).addEventListener('click', () => {
        if (state.project.stations.length <= 1) {
          showToast('At least 1 station row must remain.', true);
          return;
        }
        pushUndoSnapshot();
        state.project.stations.splice(idx, 1);
        renderObsTable();
        markProjectChanged(true);
      });
    });
    updateObsAutoCounters();
    validateProjectInputsClient();
  }

  function updateObsComputedBearingsOnly() {
    const r = state.result;
    document.querySelectorAll('#obsBody [data-calc-brg]').forEach(cell => {
      cell.classList.remove('stale-tag');
      const idx = parseInt(cell.getAttribute('data-calc-brg'), 10);
      if (!r || !r.isValid || !r.stations || !r.stations[idx]) {
        cell.innerHTML = '<span class="muted">—</span>';
        return;
      }
      const resSt = r.stations[idx];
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
    const qs = $('quickSummaryCard');

    updateObsAutoCounters();
    updateObsComputedBearingsOnly();
    updateCalcStatusPill();

    if (state.clientErrors.length > 0 || state.lastError || !r || !r.hasComputation || !r.isValid) {
      const errMsg = state.clientErrors.length
        ? state.clientErrors.join(' | ')
        : (state.lastError || r?.errorMessage || 'Enter valid observations and click Calculate Traverse.');
      if (state.clientErrors.length || state.lastError || (r && !r.isValid)) {
        banner.textContent = 'CALCULATION ERROR: ' + errMsg;
        banner.className = 'banner error';
      } else {
        banner.classList.add('hidden');
      }
      qs.classList.add('hidden');
      qs.classList.remove('summary-stale');
      renderFormTab();
      renderFormulaChecks();
      renderStepsTab();
      renderCoordsTable();
      drawPlot();
      renderChecksTable();
      runComparison();
      return;
    }

    qs.classList.remove('summary-stale');
    if (!r.validationPassed) {
      const errs = (r.hardErrors && r.hardErrors.length) ? r.hardErrors.join(' | ') : (r.errorMessage || 'Check failed');
      banner.textContent = 'VALIDATION FAILED: ' + errs;
      banner.className = 'banner error';
      qs.className = 'card summary-card summary-fail';
    } else if (r.warnings && r.warnings.length) {
      banner.textContent = 'PASS WITH WARNINGS: ' + r.warnings.join(' | ');
      banner.className = 'banner warn';
      qs.className = 'card summary-card summary-warn';
    } else if (r.warningMessage) {
      banner.textContent = 'Check Notice: ' + r.warningMessage;
      banner.className = 'banner warn';
      qs.className = 'card summary-card summary-warn';
    } else {
      banner.classList.add('hidden');
      qs.className = 'card summary-card';
    }

    const p = r.decimalPlaces;
    const u = r.distanceUnit === 1 ? 'ft' : 'm';
    const prec = r.traverseType === 2 ? 'Open' : (r.isExactClosure ? 'Exact' : `1 : ${Math.round(r.relativePrecisionDenom).toLocaleString()}`);
    qs.classList.remove('hidden');
    $('quickSummaryGrid').innerHTML = [
      ['Validation Status', esc(r.validationStatus || (r.validationPassed ? 'PASS' : 'FAIL'))],
      ['Ref Bearing Stn', `${esc(r.referenceStationName || '-')} (${esc(r.stations[r.referenceBearingIndex]?.bearingDms || '')})`],
      ['Angular Misclosure', `${fmtSigned(r.angularMisclosureSec, 2)}" (tol ±${fmt(r.angularToleranceSec, 1)}")`],
      ['Total Distance (P)', `${fmt(r.totalDistance, p)} ${u}`],
      ['Linear Misclosure', `${fmt(r.linearMisclosure, 4)} ${u}`],
      ['Relative Precision', prec],
      ['Coord Closure Err', `dE=${fmt(r.coordClosureErrE, p)}, dN=${fmt(r.coordClosureErrN, p)}`],
      ['Area (Shoelace)', r.traverseType === 0 ? `${fmt(r.areaSqM, 3)} m² (${fmt(r.areaHectares, 5)} ha)` : 'N/A (Not Closed)'],
      ['Level Closure', esc(r.levelClosureStatus || 'NOT CHECKED')]
    ].map(([k, v]) => `<div class="metric-box"><small>${k}</small><strong>${v}</strong></div>`).join('');

    const counts = { pass: 0, warn: 0, fail: 0, nc: 0, info: 0 };
    (r.selfChecks || []).forEach(c => {
      if (isNotCheckedItem(c, r)) counts.nc++;
      else if (c.status === 0) counts.pass++;
      else if (c.status === 1) counts.warn++;
      else if (c.status === 2) counts.fail++;
      else counts.info++;
    });
    $('quickCheckPills').innerHTML = `
      <span class="pill pill-pass">${counts.pass} PASS</span>
      <span class="pill pill-warn">${counts.warn} WARN</span>
      <span class="pill pill-fail">${counts.fail} FAIL</span>
      <span class="pill pill-notchecked">${counts.nc} NOT CHECKED</span>
      <span class="pill pill-info">${counts.info} INFO</span>
      <button class="btn" id="btnJumpChecks" style="margin-left:auto;">Inspect All ${r.selfChecks.length} Checks →</button>
    `;
    $('btnJumpChecks').onclick = () => switchTab(4);

    renderFormTab();
    renderFormulaChecks();
    renderStepsTab();
    renderCoordsTable();
    drawPlot();
    renderChecksTable();
    runComparison();
  }

  function isNotCheckedItem(c, r) {
    if (!c) return false;
    if (c.id === 'level_closure' && r && !r.levelClosureChecked) return true;
    const mv = String(c.measuredValue || '');
    return mv.startsWith('NOT CHECKED') || mv === 'N/A';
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
    if (!r || !r.isValid || !r.stations || !r.stations.length) return [];
    const dec = r.decimalPlaces;
    const fs = (v) => (v >= 0 ? '+' : '') + Number(v).toFixed(dec);
    const rows = r.stations.map(s => [
      String(s.index + 1), s.stationName, s.obsAngleDms, s.angleCorrectionText, s.corrAngleDms,
      s.lineName, s.bearingDms, Number(s.distance).toFixed(dec),
      fs(s.deltaNRaw), fs(s.corrNRaw), fs(s.dispAdjDeltaN),
      fs(s.deltaERaw), fs(s.corrERaw), fs(s.dispAdjDeltaE),
      Number(s.dispEasting).toFixed(dec), Number(s.dispNorthing).toFixed(dec),
      s.hasElevation ? Number(s.elevation).toFixed(dec) : 'N/A', s.remarks || ''
    ]);
    const first = r.stations[0];
    const closeElev = (r.traverseType === 0)
      ? (first.hasElevation ? Number(first.elevation).toFixed(dec) : (p.hasInitElevation ? Number(p.initElevation).toFixed(dec) : 'N/A'))
      : 'N/A';
    rows.push([
      String(r.stations.length + 1),
      r.traverseType === 0 ? first.stationName : (r.traverseType === 1 ? 'END' : 'FINAL'),
      '', '', '', '', '', '', '', '', '', '', '', '',
      Number(r.dispClosingEasting).toFixed(dec), Number(r.dispClosingNorthing).toFixed(dec),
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

    if (state.clientErrors.length > 0 || state.lastError || !r || !r.isValid) {
      paper.classList.add('hidden');
      vbox.classList.remove('hidden');
      const errs = state.clientErrors.length
        ? state.clientErrors
        : (state.lastError ? [state.lastError] : ((r && r.hardErrors && r.hardErrors.length) ? r.hardErrors : [r?.errorMessage || 'No valid computation']));
      const fixes = (r && r.hardErrorFixes && r.hardErrorFixes.length) ? r.hardErrorFixes : ['Fix input errors in Observations and click Calculate Traverse.'];
      vbox.innerHTML = `<strong>CALCULATION ERROR — Form Unavailable</strong><br>Errors:<br>• ${errs.map(esc).join('<br>• ')}<br><br>Required Fixes:<br>• ${fixes.map(esc).join('<br>• ')}`;
      return;
    }

    if (!r.validationPassed) {
      vbox.classList.remove('hidden');
      const errs = (r.hardErrors && r.hardErrors.length) ? r.hardErrors : [r.errorMessage || 'Tolerance check failed'];
      const fixes = (r.hardErrorFixes && r.hardErrorFixes.length) ? r.hardErrorFixes : ['Fix input errors or tolerances and recalculate.'];
      vbox.innerHTML = `<strong>VALIDATION FAILED (Unvalidated Results Below — PDF/CSV Export Blocked Until Fixed)</strong><br>Hard Errors:<br>• ${errs.map(esc).join('<br>• ')}<br><br>Required Fixes:<br>• ${fixes.map(esc).join('<br>• ')}`;
    } else {
      vbox.classList.add('hidden');
    }
    paper.classList.remove('hidden');

    const fs = p.formState || (p.formState = {});
    $('fTopNote').value = fs.topRightNote || 'For Academic / Professional Surveying Use';
    $('fHeaderOrg').value = fs.headerOrg || 'SURVEYING & GEOMATICS COMPUTATION';
    $('fHeaderSub').value = fs.headerSub || 'Traverse Calculation Sheet';
    $('fFormTitle').value = fs.formTitle || 'Traverse Computation Form';
    $('fFooterLeft').value = fs.footerLeft || `Checked By: ${p.checkedBy || ''}`;
    $('fFooterRight').value = fs.footerRight || 'Signature:';
    $('chkLockCalc').checked = fs.lockCalculatedCells !== false;

    $('formMetaBar').textContent = `Project: ${p.projectName || ''}  |  Location: ${p.location || ''}  |  Date: ${p.computationDate || ''}  |  Surveyor: ${p.surveyor || ''}  |  Instrument: ${p.instrument || ''}  |  Computed By: ${p.computedBy || ''}`;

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
      `Validation: ${r.validationStatus} | Angular Err: ${fmtSigned(r.angularMisclosureSec, 2)}" | Linear Err: ${fmt(r.linearMisclosure, 4)} ${u} | Precision: ${prec}${precRange} | Area: ${fmt(r.areaSqM, 3)} m² (${fmt(r.areaHectares, 5)} ha)`,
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

  // ==================== TAB 2: FORMULA & VARIABLE BREAKDOWN (A-E) + 18 STEPS (F) ====================
  function statusPillHtml(status) {
    if (status === 'PASS') return '<span class="pill pill-pass">PASS</span>';
    if (status === 'FAIL') return '<span class="pill pill-fail">FAIL</span>';
    return '<span class="pill pill-notchecked">NOT CHECKED</span>';
  }

  function syncFormulaInputsFromProject() {
    const p = state.project;
    if (!p) return;
    const sync = (fid, val) => { const el = $(fid); if (el && document.activeElement !== el) el.value = val ?? ''; };
    sync('fmAngA', p.angularConstantA ?? 15);
    sync('fmLegacyMax', p.maxAngularMisclosureSec ?? 300);
    sync('fmMinPrec', p.minRelativePrecision ?? 0);
    sync('fmCoordTol', p.coordClosureTol ?? 0.001);
    sync('fmLevelTol', p.levelClosureConstM ?? 0.005);
  }

  function renderFormulaChecks() {
    const container = $('formulaChecksContainer');
    const p = state.project;
    if (!container || !p) return;
    const r = (state.result && state.result.isValid) ? state.result : null;
    const dec = r ? r.decimalPlaces : (p.decimalPlaces ?? 3);
    const u = (p.distanceUnit === 1) ? 'ft' : 'm';
    const isClosed = (p.traverseType === 0);
    const isLink = (p.traverseType === 1);
    const isOpen = (p.traverseType === 2);
    const isDirect = (p.angleType === 3 || p.angleType === 4);
    const isLegacy = (state.workspace.engineVersion === 0);
    const n = (p.stations || []).length;

    // A. Angular Closure (Advanced a * sqrt(n))
    const aConst = safeNum(p.angularConstantA, 15);
    const angChecked = !!(r && !isOpen && !isDirect && (isClosed || r.angularToleranceSec > 0));
    const advTol = isClosed ? (aConst * Math.sqrt(Math.max(1, n))) : (r ? r.angularToleranceSec : 0);
    const angErrSec = r ? r.angularMisclosureSec : 0;
    const angStatus = (!r || !angChecked) ? 'NOT CHECKED' : (Math.abs(angErrSec) <= advTol + 1e-9 ? 'PASS' : 'FAIL');

    // B. Legacy Angular Check (|e_ang| <= E_max)
    const legMax = safeNum(p.maxAngularMisclosureSec, 300);
    const legChecked = !!(r && !isOpen && !isDirect);
    const legStatus = (!r || !legChecked) ? 'NOT CHECKED' : (Math.abs(angErrSec) <= legMax + 1e-9 ? 'PASS' : 'FAIL');

    // C. Minimum Relative Precision (1:N)
    const minN = safeNum(p.minRelativePrecision, 0);
    const precChecked = !!(r && !isOpen);
    const precOk = r ? (r.isExactClosure || minN <= 0 || r.relativePrecisionDenom >= minN) : false;
    const precStatus = (!r || !precChecked) ? 'NOT CHECKED' : (precOk ? 'PASS' : 'FAIL');

    // D. Coordinate Tolerance
    const cTolM = safeNum(p.coordClosureTol, 0.001);
    const cTolUnits = (p.distanceUnit === 1) ? (cTolM / 0.3048) : cTolM;
    const coordChecked = !!(r && !isOpen);
    const coordOk = r ? (Math.abs(r.coordClosureErrE) <= cTolUnits + 1e-9 && Math.abs(r.coordClosureErrN) <= cTolUnits + 1e-9) : false;
    const coordStatus = (!r || !coordChecked) ? 'NOT CHECKED' : (coordOk ? 'PASS' : 'FAIL');

    // E. Level Tolerance (c * sqrt(K))
    const lvlConst = safeNum(p.levelClosureConstM, 0.005);
    const perimM = r ? ((p.distanceUnit === 1) ? r.totalDistance * 0.3048 : r.totalDistance) : 0;
    const distKm = perimM / 1000.0;
    const lvlStatus = (!r || !r.levelClosureChecked) ? 'NOT CHECKED' : (r.levelClosurePass ? 'PASS' : 'FAIL');

    const varRo = (title, unit, val, desc) => `
      <div class="formula-var-item">
        <label><span>${esc(title)} (${esc(unit)})</span> <span class="tag-badge tag-auto">Auto</span></label>
        <input type="text" readonly value="${escAttr(val)}" />
        <small>${esc(desc)}</small>
      </div>`;
    const varMan = (id, mainId, title, unit, val, desc) => `
      <div class="formula-var-item">
        <label><span>${esc(title)} (${esc(unit)})</span> <span class="tag-badge tag-manual">Manual</span></label>
        <input id="${id}" data-sync="${mainId}" type="number" step="any" value="${escAttr(String(val))}" />
        <small>${esc(desc)}</small>
      </div>`;

    const theoFormula = p.angleType === 0 ? '(n − 2) × 180°'
      : (p.angleType === 1 ? '(n + 2) × 180°'
      : (p.angleType === 2 ? '±360°' : 'Derived from control bearings'));

    const cardA = `
      <div class="card formula-card">
        <div class="formula-card-head">
          <h3>A. Angular Closure (Formula: T_ang = a × √n)</h3>
          ${statusPillHtml(angStatus)}
        </div>
        <div class="formula-box">Σθ_theo = ${theoFormula}  |  e_ang = (Σθ_obs − Σθ_theo) × 3600″  |  T_ang = a × √n  |  c_i = −e_ang / n</div>
        <p class="formula-explain">Checks whether the measured angles close geometrically. In Advanced mode, allowable angular error grows with <b>a × √n</b> because small random reading errors accumulate proportionally to the square root of the number of stations.</p>
        <div class="formula-vars-grid">
          ${varMan('fmAngA', 'pAngA', 'Angular tolerance constant (a)', 'arcsec', aConst, 'Survey standard constant (e.g. 15″).')}
          ${varRo('Number of observed angles (n)', 'count', r ? String(r.stations.length) : String(n), 'Automatically counted from station rows.')}
          ${varRo('Theoretical angular sum', 'DMS', r && angChecked ? r.theoreticalAngleSumDms : 'N/A', 'Geometric target sum for polygon/link.')}
          ${varRo('Observed angular sum', 'DMS', r ? r.sumObsAnglesDms : '—', 'Sum of all entered observed angles.')}
          ${varRo('Actual angular misclosure (e_ang)', 'arcsec', r && angChecked ? fmtSigned(angErrSec, 2) + '"' : 'N/A', 'Observed sum minus theoretical sum.')}
          ${varRo('Allowable angular misclosure (T_ang)', 'arcsec', angChecked ? '±' + fmt(advTol, 2) + '"' : 'N/A', 'Calculated using exact app formula a × √n.')}
          ${varRo('Angular correction per station', 'arcsec', r && angChecked ? fmtSigned(-angErrSec / Math.max(1, r.stations.length), 3) + '"' : 'N/A', 'Equal share distributed to angles.')}
          ${varRo('Corrected angles sum', 'DMS', r ? r.sumCorrAnglesDms : '—', 'Sum after applying corrections.')}
        </div>
        <div class="formula-compare">
          <div><b>Final Result:</b> ${r && angChecked ? `${fmtSigned(angErrSec, 2)}″ misclosure (corr ${fmtSigned(r.totalAngleCorrectionSec, 2)}″)` : 'NOT CHECKED'}</div>
          <div><b>Actual vs Allowable:</b> ${r && angChecked ? `|${fmt(Math.abs(angErrSec), 2)}″| vs ±${fmt(advTol, 2)}″` : 'N/A'}</div>
          <div><b>Status:</b> ${angStatus}</div>
        </div>
        <div class="formula-example">${esc(
          r && angChecked
            ? `Worked Example (Current Data): n = ${r.stations.length}, a = ${aConst}" -> T_ang = ${aConst} × √${r.stations.length} = ±${fmt(advTol, 2)}". Actual e_ang = ${r.sumObsAnglesDms} − ${r.theoreticalAngleSumDms} = ${fmtSigned(angErrSec, 2)}". Corrected angles: ${r.stations.map(s => `${s.stationName}: ${s.corrAngleDms} (${s.angleCorrectionText})`).join(' | ')}`
            : `Worked Example (5-Station Reference): n = 5, a = 15" -> Theoretical = (5−2)×180° = 540°00'00", Observed = 540°00'15", e_ang = +15.00", Allowable = 15×√5 = ±33.54" -> PASS (corr = −3.00"/stn).`
        )}</div>
      </div>`;

    const cardB = `
      <div class="card formula-card">
        <div class="formula-card-head">
          <h3>B. Legacy Angular Check (Formula: |e_ang| ≤ E_max)</h3>
          ${statusPillHtml(legStatus)}
        </div>
        <div class="formula-box">Check: |e_ang| = |(Σθ_obs − Σθ_theo) × 3600″| ≤ E_max   |   Legacy Correction c = (Σθ_theo − Σθ_obs) / n</div>
        <p class="formula-explain"><b>Difference vs Angular Tolerance (A):</b> The Legacy Angular Check compares your total angular error against a <b>fixed maximum ceiling (E_max)</b> regardless of how many stations you surveyed (default 300″). By contrast, Advanced Angular Tolerance (<b>a × √n</b>) tightens or widens the limit automatically based on the number of stations <i>n</i>. ${isLegacy ? '<b>(Legacy Engine Active)</b>' : '(Legacy comparison reference — Advanced Engine is currently active)'}</p>
        <div class="formula-vars-grid">
          ${varMan('fmLegacyMax', 'pLegacyMax', 'Maximum angular error (E_max)', 'arcsec', legMax, 'Fixed allowable ceiling used by Legacy engine.')}
          ${varRo('Actual angular error (|e_ang|)', 'arcsec', r && legChecked ? fmt(Math.abs(angErrSec), 2) + '"' : 'N/A', 'Automatically calculated from observed vs theoretical sum.')}
          ${varRo('Signed angular misclosure', 'arcsec', r && legChecked ? fmtSigned(angErrSec, 2) + '"' : 'N/A', 'Positive = observed too large; Negative = too small.')}
        </div>
        <div class="formula-compare">
          <div><b>Final Result:</b> ${r && legChecked ? `${fmt(Math.abs(angErrSec), 2)}″` : 'NOT CHECKED'}</div>
          <div><b>Actual vs Allowable:</b> ${r && legChecked ? `${fmt(Math.abs(angErrSec), 2)}″ vs ≤ ${fmt(legMax, 1)}″` : 'N/A'}</div>
          <div><b>Status:</b> ${legStatus}</div>
        </div>
        <div class="formula-example">${esc(
          r && legChecked
            ? `Worked Example (Current Data): |e_ang| = |${fmtSigned(angErrSec, 2)}"| = ${fmt(Math.abs(angErrSec), 2)}" ≤ E_max (${fmt(legMax, 1)}") -> ${legStatus}.`
            : `Worked Example: If Observed Sum = 540°00'15" and Theoretical = 540°00'00", Actual Error = |+15.00"| = 15.00" ≤ 300.0" -> PASS.`
        )}</div>
      </div>`;

    const cardC = `
      <div class="card formula-card">
        <div class="formula-card-head">
          <h3>C. Minimum Relative Precision (Formula: 1 : N = P / e_L)</h3>
          ${statusPillHtml(precStatus)}
        </div>
        <div class="formula-box">e_L = √(e_E² + e_N²)   |   Actual Precision = 1 : (P / e_L)   |   Pass if (P / e_L) ≥ N_min (when N_min &gt; 0)</div>
        <p class="formula-explain">Measures overall survey accuracy as a fraction of total perimeter distance. For example, <b>1 : 10,000</b> means an error of 1 metre over 10,000 metres walked. Setting N_min = 0 makes this advisory (warns if worse than 1:5,000).</p>
        <div class="formula-vars-grid">
          ${varMan('fmMinPrec', 'pMinPrec', 'Minimum required precision (N in 1:N)', 'ratio', minN, 'Enter e.g. 5000 for 1:5000 (0 = advisory warning < 1:5000).')}
          ${varRo('Traverse perimeter (P = Σd)', u, r ? fmt(r.totalDistance, dec) + ' ' + u : '—', 'Sum of all leg distances.')}
          ${varRo('Linear misclosure (e_L)', u, r && precChecked ? fmt(r.linearMisclosure, 4) + ' ' + u : 'N/A', 'Closing gap distance before adjustment.')}
          ${varRo('Actual relative precision', '1:N', r && precChecked ? (r.isExactClosure ? 'Exact' : '1 : ' + Math.round(r.relativePrecisionDenom).toLocaleString()) : 'N/A', 'Higher N means better accuracy.')}
        </div>
        <div class="formula-compare">
          <div><b>Final Result:</b> ${r && precChecked ? (r.isExactClosure ? 'Exact Closure' : `1 : ${Math.round(r.relativePrecisionDenom).toLocaleString()}`) : 'NOT CHECKED'}</div>
          <div><b>Actual vs Required:</b> ${r && precChecked ? `${r.isExactClosure ? 'Exact' : '1:' + Math.round(r.relativePrecisionDenom)} vs ${minN > 0 ? '≥ 1:' + Math.round(minN) : 'Advisory (warn < 1:5000)'}` : 'N/A'}</div>
          <div><b>Status:</b> ${precStatus}</div>
        </div>
        <div class="formula-example">${esc(
          r && precChecked
            ? `Worked Example (Current Data): P = ${fmt(r.totalDistance, dec)} ${u}, e_L = ${fmt(r.linearMisclosure, 6)} ${u} -> N_actual = ${fmt(r.totalDistance, dec)} / ${fmt(r.linearMisclosure, 6)} = ${r.isExactClosure ? '∞ (Exact)' : Math.round(r.relativePrecisionDenom)} (1 : ${r.isExactClosure ? 'Exact' : Math.round(r.relativePrecisionDenom).toLocaleString()}).`
            : `Worked Example (5-Station Reference): P = 550.895 m, e_L = 0.04193 m -> 550.895 / 0.04193 = 13,137 -> Precision = 1 : 13,137 (1st Order).`
        )}</div>
      </div>`;

    const cardD = `
      <div class="card formula-card">
        <div class="formula-card-head">
          <h3>D. Coordinate Tolerance (Exact Closure Verification)</h3>
          ${statusPillHtml(coordStatus)}
        </div>
        <div class="formula-box">|E_close − E_target| ≤ Tol_coord   AND   |N_close − N_target| ≤ Tol_coord   (checked on both displayed &amp; raw closing coords)</div>
        <p class="formula-explain">Verifies that after Bowditch/Transit adjustment and controlled rounding, the final computed Easting and Northing close cleanly back onto the starting (or link end) control coordinates within tolerance.</p>
        <div class="formula-vars-grid">
          ${varMan('fmCoordTol', 'pCoordTol', 'Max coordinate closure tolerance', 'm', cTolM, 'Default 0.001 m (1 mm).')}
          ${varRo('Initial Easting (E₀)', u, fmt(p.initEasting, dec) + ' ' + u, 'Starting Easting coordinate.')}
          ${varRo('Final Computed Easting', u, r ? fmt(r.dispClosingEasting, dec) + ' ' + u : '—', 'Target: ' + (r ? fmt(r.targetClosingEasting, dec) : fmt(isLink ? p.endEasting : p.initEasting, dec)) + ' ' + u)}
          ${varRo('Initial Northing (N₀)', u, fmt(p.initNorthing, dec) + ' ' + u, 'Starting Northing coordinate.')}
          ${varRo('Final Computed Northing', u, r ? fmt(r.dispClosingNorthing, dec) + ' ' + u : '—', 'Target: ' + (r ? fmt(r.targetClosingNorthing, dec) : fmt(isLink ? p.endNorthing : p.initNorthing, dec)) + ' ' + u)}
          ${varRo('Actual Coord Differences (dE, dN)', u, r && coordChecked ? `dE=${fmtSigned(r.coordClosureErrE, dec)}, dN=${fmtSigned(r.coordClosureErrN, dec)}` : 'N/A', 'Closing computed minus target coordinate.')}
        </div>
        <div class="formula-compare">
          <div><b>Final Result:</b> ${r && coordChecked ? `dE = ${fmtSigned(r.coordClosureErrE, dec)} ${u}, dN = ${fmtSigned(r.coordClosureErrN, dec)} ${u}` : 'NOT CHECKED'}</div>
          <div><b>Actual vs Allowable:</b> ${r && coordChecked ? `Max(|dE|,|dN|) = ${fmt(Math.max(Math.abs(r.coordClosureErrE), Math.abs(r.coordClosureErrN)), dec)} ${u} vs ≤ ${fmt(cTolUnits, 4)} ${u}` : 'N/A'}</div>
          <div><b>Status:</b> ${coordStatus}</div>
        </div>
        <div class="formula-example">${esc(
          r && coordChecked
            ? `Worked Example (Current Data): Target (${fmt(r.targetClosingEasting, dec)}, ${fmt(r.targetClosingNorthing, dec)}), Computed (${fmt(r.dispClosingEasting, dec)}, ${fmt(r.dispClosingNorthing, dec)}) -> dE = ${fmtSigned(r.coordClosureErrE, dec)} ${u}, dN = ${fmtSigned(r.coordClosureErrN, dec)} ${u} vs ±${fmt(cTolUnits, 4)} ${u} -> ${coordStatus}.`
            : `Worked Example: Start (1000.000, 1000.000), Closing (1000.000, 1000.000) -> |dE|=0.000 ≤ 0.001 m, |dN|=0.000 ≤ 0.001 m -> PASS.`
        )}</div>
      </div>`;

    const cardE = `
      <div class="card formula-card">
        <div class="formula-card-head">
          <h3>E. Level Tolerance (Formula: T_lvl = c_lvl × √K)</h3>
          ${statusPillHtml(lvlStatus)}
        </div>
        <div class="formula-box">K = P_meters / 1000 (km)   |   T_lvl = c_lvl × √K   |   e_Z = Z_obs,close − Z_benchmark</div>
        <p class="formula-explain">Checks vertical elevation loop closure against distance-based levelling tolerance. <b>Important:</b> If any station is missing an elevation observation (or no benchmark elevation is entered), missing cells are shown as <code>N/A</code> and this check strictly reports <b>NOT CHECKED</b>.</p>
        <div class="formula-vars-grid">
          ${varMan('fmLevelTol', 'pLevelTol', 'Levelling tolerance constant (c_lvl)', 'm/√km', lvlConst, 'Default 0.005 m/√km.')}
          ${varRo('Levelling distance (K)', 'km', r ? fmt(distKm, 6) + ' km' : '—', 'Total perimeter converted to kilometres.')}
          ${varRo('Actual elevation misclosure (e_Z)', u, r && r.levelClosureChecked ? fmtSigned(r.levelMisclosure, dec) + ' ' + u : 'NOT CHECKED', r && r.missingElevationStations ? 'Missing elev at: ' + r.missingElevationStations : 'Observed minus benchmark elevation.')}
          ${varRo('Allowable elevation misclosure (T_lvl)', u, r ? '±' + fmt(r.levelTolerance, 4) + ' ' + u : '—', 'Computed from c_lvl × √K.')}
        </div>
        <div class="formula-compare">
          <div><b>Final Result:</b> ${r ? esc(r.levelClosureStatus || 'NOT CHECKED') : 'NOT CHECKED'}</div>
          <div><b>Actual vs Allowable:</b> ${r && r.levelClosureChecked ? `|${fmt(Math.abs(r.levelMisclosure), dec)} ${u}| vs ±${fmt(r.levelTolerance, 4)} ${u}` : 'NOT CHECKED'}</div>
          <div><b>Status:</b> ${lvlStatus}</div>
        </div>
        <div class="formula-example">${esc(
          r && r.levelClosureChecked
            ? `Worked Example (Current Data): K = ${fmt(distKm, 6)} km -> T_lvl = ${lvlConst} × √${fmt(distKm, 6)} = ±${fmt(r.levelTolerance, 4)} ${u}. Actual e_Z = ${fmtSigned(r.levelMisclosure, dec)} ${u} -> ${lvlStatus}.`
            : `Worked Example: Perimeter = 550.895 m -> K = 0.550895 km -> T_lvl = 0.005 × √0.550895 = ±0.0037 m. ${r && r.missingElevationStations ? `Station ${r.missingElevationStations} lacks an elevation observation -> Status: NOT CHECKED.` : 'Enter elevations on all stations + Starting Elevation to check.'}`
        )}</div>
      </div>`;

    container.innerHTML = cardA + cardB + cardC + cardD + cardE;

    // Wire two-way sync from Formula cards manual inputs back to Tab 0 & single source of truth
    const bindSync = (fmId, mainId, key, errFlag, mustPos) => {
      const fmEl = $(fmId);
      if (!fmEl) return;
      fmEl.addEventListener('focus', () => { fmEl._prevSnap = JSON.stringify(state.project); });
      fmEl.addEventListener('change', () => {
        if (fmEl._prevSnap) { undoStack.push(fmEl._prevSnap); redoStack = []; updateUndoButtons(); }
      });
      fmEl.addEventListener('input', () => {
        const raw = fmEl.value.trim();
        const v = Number(raw);
        const bad = raw === '' || !Number.isFinite(v) || (mustPos && v <= 0) || (key === 'minRelativePrecision' && v < 0);
        state.project[errFlag] = bad;
        fmEl.classList.toggle('input-invalid', bad);
        const mainEl = $(mainId);
        if (mainEl) {
          mainEl.value = fmEl.value;
          mainEl.classList.toggle('input-invalid', bad);
        }
        if (!bad) state.project[key] = v;
        markProjectChanged(false);
      });
    };
    bindSync('fmAngA', 'pAngA', 'angularConstantA', '_invalidAngA', true);
    bindSync('fmLegacyMax', 'pLegacyMax', 'maxAngularMisclosureSec', '_invalidLegacyMax', true);
    bindSync('fmMinPrec', 'pMinPrec', 'minRelativePrecision', '_invalidMinPrec', false);
    bindSync('fmCoordTol', 'pCoordTol', 'coordClosureTol', '_invalidCoordTol', true);
    bindSync('fmLevelTol', 'pLevelTol', 'levelClosureConstM', '_invalidLevelTol', true);
  }

  function renderStepsTab() {
    const r = state.result;
    const container = $('stepsContainer');
    if (state.clientErrors.length > 0 || state.lastError || !r || !r.isValid) {
      const msg = state.clientErrors.length
        ? state.clientErrors.join('\n• ')
        : (state.lastError || r?.errorMessage || 'Enter valid traverse inputs and click Calculate Traverse.');
      container.innerHTML = `<div class="card step-card"><h3>Calculation Error — Steps Cannot Run Yet</h3><pre>• ${esc(msg)}</pre></div>`;
      return;
    }

    const p = r.decimalPlaces;
    const u = r.distanceUnit === 1 ? 'ft' : 'm';
    const a = r.distanceUnit === 1 ? 'ft²' : 'm²';
    const stns = r.stations;
    const f = (v, d = p) => fmt(v, d);
    const fs = (v, d = p) => fmtSigned(v, d);
    const s0 = stns[0];
    const isBow = (r.adjustmentMethod === 0);

    const theoFormula = r.angleType === 0 ? '(n − 2) × 180°'
      : (r.angleType === 1 ? '(n + 2) × 180°'
      : (r.angleType === 2 ? '±360° (CW +360°, CCW −360°)' : 'Not applicable'));

    const stepCard = (title, formula, explain, varsText, lines, example) => `
      <div class="card step-card">
        <h3>${esc(title)}</h3>
        <div class="formula-box">${esc(formula)}</div>
        <p class="formula-explain">${esc(explain)}</p>
        ${varsText ? `<small class="muted" style="display:block;margin-bottom:6px;"><b>Variables:</b> ${esc(varsText)}</small>` : ''}
        <pre>${esc(lines.join('\n'))}</pre>
        ${example ? `<div class="formula-example">Worked Example: ${esc(example)}</div>` : ''}
      </div>`;

    const cards = [
      stepCard(
        '1. Observed Angular Sum',
        'Σθ_obs = θ₁ + θ₂ + ... + θ_n',
        'Adds together all horizontal angles measured at each station.',
        `n = ${stns.length} angles, θ_i = observed angle at station i`,
        [
          'Observed: ' + stns.map(s => `${s.stationName}: ${s.obsAngleDms}`).join(' + '),
          `Final Result: Σθ_obs = ${r.sumObsAnglesDms} (${f(r.sumObsAnglesDeg, 8)}°)`
        ],
        `${stns.map(s => s.obsAngleDms).join(' + ')} = ${r.sumObsAnglesDms}`
      ),
      stepCard(
        '2. Theoretical Angular Sum & Angular Misclosure',
        `Σθ_theo = ${theoFormula}   |   e_ang = Σθ_obs − Σθ_theo   |   T_ang = ${r.engineVersion === 0 ? 'E_max' : 'a × √n'}`,
        'Compares the observed angle sum against the exact geometric sum for a closed shape.',
        `n = ${stns.length}, Σθ_obs = ${r.sumObsAnglesDms}, Σθ_theo = ${r.theoreticalAngleSumDms}`,
        [
          `Theoretical Sum = ${r.theoreticalAngleSumDms} (${f(r.theoreticalAngleSumDeg, 6)}°)`,
          `Actual Angular Error (Obs − Theo) = ${fs(r.angularMisclosureSec, 2)}"`,
          `Total Correction (Theo − Obs) = ${fs(r.totalAngleCorrectionSec, 2)}"`,
          `Allowable Tolerance = ±${f(r.angularToleranceSec, 2)}" (${Math.abs(r.angularMisclosureSec) <= r.angularToleranceSec + 1e-9 ? 'PASS' : 'FAIL'})`
        ],
        `(${stns.length} − 2) × 180° = ${r.theoreticalAngleSumDms}; e_ang = ${r.sumObsAnglesDms} − ${r.theoreticalAngleSumDms} = ${fs(r.angularMisclosureSec, 2)}"`
      ),
      stepCard(
        '3. Angular Correction Distribution',
        'c_i = C_ang / n = −e_ang / n   (Whole-sec mode distributes remainder ±1″ to first |r| stations)',
        'Splits the total angular correction equally across observed angles so they close to the theoretical sum.',
        `C_ang = ${fs(r.totalAngleCorrectionSec, 2)}", n = ${stns.length}`,
        [
          `Mode: ${r.angularPrecisionMode === 1 ? 'Whole-Second Remainder Distribution' : 'Decimal-Second Equal Distribution'}`,
          `Equal Share = ${fs(r.totalAngleCorrectionSec, 2)}" / ${stns.length} = ${fs(r.totalAngleCorrectionSec / stns.length, 4)}"`
        ],
        `${fs(r.totalAngleCorrectionSec, 2)}" ÷ ${stns.length} = ${fs(r.totalAngleCorrectionSec / stns.length, 2)}" per angle`
      ),
      stepCard(
        '4. Corrected Angles',
        'θ_corr,i = θ_obs,i + c_i   |   Check: Σθ_corr = Σθ_theo',
        'Adds each station’s angular correction to its field angle and verifies the sum is exact.',
        'θ_obs,i = observed angle, c_i = angular correction',
        [
          ...stns.map(s => `${s.stationName.padEnd(6)}: ${s.obsAngleDms} + (${s.angleCorrectionText}) = ${s.corrAngleDms}`),
          `Final Result: Σθ_corr = ${r.sumCorrAnglesDms} (Theoretical = ${r.theoreticalAngleSumDms})`
        ],
        `Station ${s0.stationName}: ${s0.obsAngleDms} + (${s0.angleCorrectionText}) = ${s0.corrAngleDms}`
      ),
      stepCard(
        '5. Reference Station Bearing (From Table)',
        'β_ref = Known Whole-Circle Bearing (WCB) entered at Reference Station',
        'Uses the known bearing entered on any row as the starting direction for all lines.',
        `Reference Station = ${r.referenceStationName} (Row ${r.referenceBearingIndex + 1})`,
        [
          `Line ${stns[r.referenceBearingIndex].lineName}: Fore Bearing = ${stns[r.referenceBearingIndex].bearingDms}, Back Bearing = ${stns[r.referenceBearingIndex].backBearingDms}`
        ],
        `Known Bearing on ${stns[r.referenceBearingIndex].lineName} = ${stns[r.referenceBearingIndex].bearingDms}`
      ),
      stepCard(
        '6. Fore Bearing, Back Bearing & Quadrant Bearing',
        `FB_next = (FB_prev + 180° ${r.obsDirection === 0 ? '+' : '−'} θ_corr,next) mod 360°   |   BB = (FB + 180°) mod 360°`,
        'Computes the compass direction (Fore Bearing) of every traverse line forward & backward and its reverse Back Bearing.',
        'FB = Fore Bearing (0°–360° clockwise from North), BB = Back Bearing',
        [
          ...stns.map(s => `Line ${s.lineName.padEnd(8)}: Fore = ${s.bearingDms} | Back = ${s.backBearingDms} | QB = ${s.quadrantBearing}`),
          `Loop Bearing Closure Err = ${f(r.bearingClosureErrDeg * 3600, 4)}" | Fwd/Bwd Max Diff = ${f(r.maxBearingConsistencyDiffSec, 4)}"`
        ],
        `Line ${s0.lineName}: FB = ${s0.bearingDms} -> BB = (${s0.bearingDms} + 180°) mod 360° = ${s0.backBearingDms} (${s0.quadrantBearing})`
      ),
      stepCard(
        '7. Latitude (ΔN)',
        'ΔN_i = d_i × cos(β_i)',
        'Computes how far North (+) or South (−) each traverse line travels.',
        `d_i = horizontal distance (${u}), β_i = Fore Bearing`,
        stns.map(s => `Line ${s.lineName.padEnd(8)}: ${f(s.distance)} × cos(${s.bearingDms}) = ${fs(s.deltaNRaw, 8)} ${u}`),
        `Line ${s0.lineName}: ${f(s0.distance)} × cos(${s0.bearingDms}) = ${fs(s0.deltaNRaw, 6)} ${u}`
      ),
      stepCard(
        '8. Departure (ΔE)',
        'ΔE_i = d_i × sin(β_i)',
        'Computes how far East (+) or West (−) each traverse line travels.',
        `d_i = horizontal distance (${u}), β_i = Fore Bearing`,
        stns.map(s => `Line ${s.lineName.padEnd(8)}: ${f(s.distance)} × sin(${s.bearingDms}) = ${fs(s.deltaERaw, 8)} ${u}`),
        `Line ${s0.lineName}: ${f(s0.distance)} × sin(${s0.bearingDms}) = ${fs(s0.deltaERaw, 6)} ${u}`
      ),
      stepCard(
        '9. Total Latitude (ΣΔN & Σ|ΔN|)',
        'ΣΔN = Σ(ΔN_i)   |   Σ|ΔN| = Σ|ΔN_i|',
        'Sums North/South movements. For a closed loop, ΣΔN should ideally be 0; any remainder is North-South misclosure e_N.',
        'ΣΔN = algebraic latitude sum, Σ|ΔN| = sum of magnitudes (used in Transit Rule)',
        [`ΣΔN = ${fs(r.sumDeltaN, 8)} ${u}  |  Σ|ΔN| = ${f(r.sumAbsDeltaN, 8)} ${u}`],
        `ΣΔN = ${fs(r.sumDeltaN, 6)} ${u}`
      ),
      stepCard(
        '10. Total Departure (ΣΔE) & Perimeter (P)',
        'ΣΔE = Σ(ΔE_i)   |   Σ|ΔE| = Σ|ΔE_i|   |   P = Σd_i',
        'Sums East/West movements and computes the total walked perimeter distance.',
        'ΣΔE = algebraic departure sum, P = total traverse distance',
        [`ΣΔE = ${fs(r.sumDeltaE, 8)} ${u}  |  Σ|ΔE| = ${f(r.sumAbsDeltaE, 8)} ${u}`, `Total Perimeter P = ${f(r.totalDistance)} ${u}`],
        `ΣΔE = ${fs(r.sumDeltaE, 6)} ${u}, Perimeter P = ${f(r.totalDistance)} ${u}`
      ),
      stepCard(
        '11. Linear Misclosure & Closing Line',
        'e_L = √(e_E² + e_N²)   |   β_close = atan2(−e_E, −e_N)',
        'Calculates the straight-line gap distance and direction between where the survey ended and where it should have closed.',
        `e_E = ${fs(r.sumDeltaE, 6)} ${u}, e_N = ${fs(r.sumDeltaN, 6)} ${u}`,
        [
          `e_L = √((${fs(r.sumDeltaE, 6)})² + (${fs(r.sumDeltaN, 6)})²) = ${f(r.linearMisclosure, 6)} ${u}`,
          `Closing Line Bearing = ${r.closingLineBearingDms}, Distance = ${f(r.closingLineDistance, 6)} ${u}`
        ],
        `√((${fs(r.sumDeltaE, 4)})² + (${fs(r.sumDeltaN, 4)})²) = ${f(r.linearMisclosure, 4)} ${u}`
      ),
      stepCard(
        '12. Relative Precision (1:N)',
        'N = P / e_L   ->   Relative Precision = 1 : N',
        'Expresses closing accuracy as a 1-in-N ratio of perimeter to linear misclosure.',
        `P = ${f(r.totalDistance)} ${u}, e_L = ${f(r.linearMisclosure, 6)} ${u}`,
        [
          r.traverseType === 2 ? 'Open Traverse' : (r.isExactClosure ? 'Exact Closure' : `1 : ${Math.round(r.relativePrecisionDenom).toLocaleString()}`)
        ],
        r.traverseType === 2 ? 'Open traverse' : (r.isExactClosure ? 'Exact' : `${f(r.totalDistance)} / ${f(r.linearMisclosure, 6)} = ${Math.round(r.relativePrecisionDenom)} -> 1:${Math.round(r.relativePrecisionDenom)}`)
      ),
      stepCard(
        '13. Linear Corrections (Bowditch & Transit Rules)',
        'Bowditch: C_E,i = −e_E × (d_i / Σd), C_N,i = −e_N × (d_i / Σd)   |   Transit: C_E,i = −e_E × (|ΔE_i| / Σ|ΔE|), C_N,i = −e_N × (|ΔN_i| / Σ|ΔN|)',
        `Distributes coordinate misclosure across every leg. Currently active: ${isBow ? 'Bowditch (Compass) Rule' : 'Transit Rule'}.`,
        `d_i = leg distance, Σd = ${f(r.totalDistance)} ${u}, Σ|ΔE| = ${f(r.sumAbsDeltaE, 4)}, Σ|ΔN| = ${f(r.sumAbsDeltaN, 4)}`,
        [
          `Active Rule: ${isBow ? 'Bowditch (Compass) Rule' : 'Transit Rule'}`,
          ...stns.map(s => `Line ${s.lineName.padEnd(8)}: C(ΔE)=${fs(s.corrERaw, 6)} ${u}, C(ΔN)=${fs(s.corrNRaw, 6)} ${u}`)
        ],
        isBow
          ? `Line ${s0.lineName} (Bowditch): C_E = −(${fs(r.sumDeltaE, 5)}) × (${f(s0.distance)} / ${f(r.totalDistance)}) = ${fs(s0.corrERaw, 6)} ${u}`
          : `Line ${s0.lineName} (Transit): C_E = −(${fs(r.sumDeltaE, 5)}) × (${f(Math.abs(s0.deltaERaw), 4)} / ${f(r.sumAbsDeltaE, 4)}) = ${fs(s0.corrERaw, 6)} ${u}`
      ),
      stepCard(
        '14. Adjusted Latitude & Rounding Balance',
        'ΔN_adj,i = ΔN_i + C_N,i   (Controlled rounding balances display decimals without drift)',
        'Applies North-South corrections to raw latitudes so the adjusted latitudes sum exactly to the target.',
        'ΔN_i = raw latitude, C_N,i = latitude correction',
        [
          ...stns.map(s => `Line ${s.lineName.padEnd(8)}: Raw=${fs(s.adjDeltaNRaw, 6)}, Bal=${fs(s.roundingAdjN)} -> Disp=${fs(s.dispAdjDeltaN)} ${u}`),
          `Final Result: Σ Displayed Adj ΔN = ${f(r.sumDispAdjDeltaN)} ${u}`
        ],
        `Line ${s0.lineName}: ${fs(s0.deltaNRaw, 6)} + (${fs(s0.corrNRaw, 6)}) = ${fs(s0.adjDeltaNRaw, 6)} -> Disp ${fs(s0.dispAdjDeltaN)} ${u}`
      ),
      stepCard(
        '15. Adjusted Departure & Rounding Balance',
        'ΔE_adj,i = ΔE_i + C_E,i   (Controlled rounding balances display decimals without drift)',
        'Applies East-West corrections to raw departures so the adjusted departures sum exactly to the target.',
        'ΔE_i = raw departure, C_E,i = departure correction',
        [
          ...stns.map(s => `Line ${s.lineName.padEnd(8)}: Raw=${fs(s.adjDeltaERaw, 6)}, Bal=${fs(s.roundingAdjE)} -> Disp=${fs(s.dispAdjDeltaE)} ${u}`),
          `Final Result: Σ Displayed Adj ΔE = ${f(r.sumDispAdjDeltaE)} ${u}`
        ],
        `Line ${s0.lineName}: ${fs(s0.deltaERaw, 6)} + (${fs(s0.corrERaw, 6)}) = ${fs(s0.adjDeltaERaw, 6)} -> Disp ${fs(s0.dispAdjDeltaE)} ${u}`
      ),
      stepCard(
        '16. Consecutive Coordinates (Easting & Northing)',
        'E_{i+1} = E_i + ΔE_adj,i   |   N_{i+1} = N_i + ΔN_adj,i',
        'Computes the final adjusted (E, N) coordinates of every station starting from (E₀, N₀).',
        `E₀ = ${f(s0.dispEasting)}, N₀ = ${f(s0.dispNorthing)}`,
        stns.map(s => `${s.stationName.padEnd(6)}: E=${f(s.dispEasting)}, N=${f(s.dispNorthing)} -> Next (${f(s.dispNextEasting)}, ${f(s.dispNextNorthing)})`),
        `Station 2 = (${f(s0.dispEasting)} + (${fs(s0.dispAdjDeltaE)}), ${f(s0.dispNorthing)} + (${fs(s0.dispAdjDeltaN)})) = (${f(s0.dispNextEasting)}, ${f(s0.dispNextNorthing)})`
      ),
      stepCard(
        '17. Final Coordinate Closure & Elevation Check',
        'dE = E_close − E_target, dN = N_close − N_target   |   Level: T_lvl = c_lvl × √K',
        'Verifies that closing Easting/Northing match the control coordinates and summarizes elevation observations (unadjusted field RLs; missing elevations remain N/A).',
        `Target (${f(r.targetClosingEasting)}, ${f(r.targetClosingNorthing)})`,
        [
          `Target Closing  : E=${f(r.targetClosingEasting)} ${u}, N=${f(r.targetClosingNorthing)} ${u}`,
          `Computed Closing: E=${f(r.dispClosingEasting)} ${u}, N=${f(r.dispClosingNorthing)} ${u}`,
          `Closure Residual: dE=${fs(r.coordClosureErrE)} ${u}, dN=${fs(r.coordClosureErrN)} ${u}`,
          `Elevations      : ${stns.map(s => `${s.stationName}=${s.hasElevation ? f(s.elevation) + ' ' + u : 'N/A'}`).join(' | ')}`,
          `${r.levelClosureStatus || 'Level closure: NOT CHECKED'}`
        ],
        `dE = ${f(r.dispClosingEasting)} − ${f(r.targetClosingEasting)} = ${fs(r.coordClosureErrE)} ${u}`
      ),
      stepCard(
        '18. Area Cross-Check (Shoelace Method vs DMD Method)',
        'Shoelace: A = ½ |Σ(E_i × N_{i+1}) − Σ(N_i × E_{i+1})|   |   DMD: A = ½ |Σ(DMD_i × ΔN_adj,i)|',
        'Calculates polygon area by two completely independent formulas (Coordinate Shoelace and Double Meridian Distance) to cross-check accuracy.',
        `Σ(E_i N_{i+1}) = ${f(r.sumAreaEN, 2)}, Σ(N_i E_{i+1}) = ${f(r.sumAreaNE, 2)}, DMD₀ = ΔE_adj,0, DMD_i = DMD_{i-1} + ΔE_adj,{i-1} + ΔE_adj,i`,
        [
          `Shoelace Area = ${f(r.areaSqUnits, 4)} ${a} (${f(r.areaHectares, 6)} ha)`,
          `DMD Area      = ${f(r.dmdAreaSqUnits, 4)} ${a} (Cross-Check Diff = ${f(Math.abs(r.areaSqUnits - r.dmdAreaSqUnits), 6)} ${a})`
        ],
        r.traverseType === 0
          ? `0.5 × |${f(r.sumAreaEN, 2)} − ${f(r.sumAreaNE, 2)}| = ${f(r.areaSqUnits, 4)} ${a} (DMD = ${f(r.dmdAreaSqUnits, 4)} ${a})`
          : 'Closed-Loop only (N/A for Link/Open traverse)'
      )
    ];

    container.innerHTML = cards.join('');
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
    if (state.clientErrors.length > 0 || state.lastError || !r || !r.isValid || !r.stations || !r.stations.length) {
      if ($('plotSummaryText')) $('plotSummaryText').textContent = 'Adjusted Traverse Plot — No valid calculation';
      ctx.fillStyle = isDark ? '#94a3b8' : '#64748b';
      ctx.font = '14px sans-serif';
      ctx.textAlign = 'center';
      ctx.fillText('Calculate a valid traverse to view the plot.', w / 2, h / 2);
      return;
    }

    const u = r.distanceUnit === 1 ? 'ft' : 'm';
    const a = r.distanceUnit === 1 ? 'ft²' : 'm²';
    const warnTag = !r.validationPassed ? ' [TOLERANCE FAILED]' : '';
    $('plotSummaryText').textContent = `Perimeter: ${r.totalDistance.toFixed(r.decimalPlaces)} ${u}  |  Area: ${r.areaSqUnits.toFixed(3)} ${a} (${r.areaHectares.toFixed(5)} ha)${warnTag}`;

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
    if (state.clientErrors.length > 0 || state.lastError || !r || !r.isValid || !r.stations || !r.stations.length) {
      tbody.innerHTML = '';
      return;
    }
    const dec = r.decimalPlaces;
    let html = r.stations.map(s => `<tr>
      <td>${s.index + 1}</td><td>${esc(s.pointId)}</td><td>${esc(s.stationName)}</td><td>${esc(s.lineName)}</td>
      <td>${esc(s.bearingDms)}</td><td>${esc(s.backBearingDms)}</td><td>${esc(s.quadrantBearing)}</td>
      <td>${Number(s.dispEasting).toFixed(dec)}</td><td>${Number(s.dispNorthing).toFixed(dec)}</td>
      <td>${s.hasElevation ? Number(s.elevation).toFixed(dec) : 'N/A'}</td><td>${esc(s.remarks)}</td>
    </tr>`).join('');
    const first = r.stations[0];
    html += `<tr>
      <td>${r.stations.length + 1}</td><td>${r.traverseType === 0 ? esc(first.pointId) : ''}</td>
      <td>${r.traverseType === 0 ? esc(first.stationName) : (r.traverseType === 1 ? 'END' : 'FINAL')}</td>
      <td></td><td></td><td></td><td></td>
      <td>${Number(r.dispClosingEasting).toFixed(dec)}</td><td>${Number(r.dispClosingNorthing).toFixed(dec)}</td>
      <td>${(r.traverseType === 0 && first.hasElevation) ? Number(first.elevation).toFixed(dec) : 'N/A'}</td>
      <td>${r.traverseType === 0 ? 'Closing' : 'End'}</td>
    </tr>`;
    tbody.innerHTML = html;
  }

  // ==================== TAB 4: CHECKS, COMPARE & TOOLS ====================
  function renderChecksTable() {
    const r = state.result;
    const tbody = $('checksBody');
    if (state.clientErrors.length > 0 || state.lastError) {
      const msg = state.clientErrors.length ? state.clientErrors.join('; ') : state.lastError;
      tbody.innerHTML = `<tr>
        <td><span class="pill pill-fail">FAIL</span></td>
        <td style="text-align:left; font-weight:600">Input Validation</td>
        <td>Invalid / Missing</td><td>Valid traverse inputs</td>
        <td style="text-align:left">${esc(msg)}</td>
      </tr>`;
      $('checksBadgeSummary').innerHTML = `<span class="pill pill-fail">1 FAIL</span>`;
      return;
    }
    if (!r || !r.selfChecks) {
      tbody.innerHTML = '';
      $('checksBadgeSummary').innerHTML = '';
      return;
    }
    const labels = ['PASS', 'WARNING', 'FAIL', 'INFO'];
    const classes = ['pill-pass', 'pill-warn', 'pill-fail', 'pill-info'];
    const counts = { pass: 0, warn: 0, fail: 0, nc: 0, info: 0 };
    tbody.innerHTML = r.selfChecks.map(c => {
      const nc = isNotCheckedItem(c, r);
      const badgeLabel = nc ? 'NOT CHECKED' : labels[c.status];
      const badgeClass = nc ? 'pill-notchecked' : classes[c.status];
      if (nc) counts.nc++;
      else if (c.status === 0) counts.pass++;
      else if (c.status === 1) counts.warn++;
      else if (c.status === 2) counts.fail++;
      else counts.info++;

      const detail = esc(c.explanation) + (c.suggestion ? `<br><small class="muted">Suggestion: ${esc(c.suggestion)}</small>` : '');
      return `<tr>
        <td><span class="pill ${badgeClass}">${badgeLabel}</span></td>
        <td style="text-align:left; font-weight:600">${esc(c.title)}</td>
        <td>${esc(c.measuredValue)}</td>
        <td>${esc(c.limitOrExpected)}</td>
        <td style="text-align:left">${detail}</td>
      </tr>`;
    }).join('');
    $('checksBadgeSummary').innerHTML = `
      <span class="pill pill-pass">${counts.pass} PASS</span>
      <span class="pill pill-warn">${counts.warn} WARN</span>
      <span class="pill pill-fail">${counts.fail} FAIL</span>
      <span class="pill pill-notchecked">${counts.nc} NOT CHECKED</span>
      <span class="pill pill-info">${counts.info} INFO</span>
    `;
  }

  async function runComparison() {
    if (!state.project) return;
    const mode = $('cmpMode').value;
    $('cmpOtherProj').classList.toggle('hidden', mode !== 'saved_proj');

    if (state.clientErrors.length > 0) {
      $('cmpContainer').innerHTML = `<p class="muted" style="padding:10px">Resolve input errors first to compare results.</p>`;
      return;
    }

    const leftP = sanitizeProjectForBackend(state.project);
    let rightP = sanitizeProjectForBackend(state.project);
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

  async function updateBearingToolFromBoxes() {
    const dEl = $('toolBrgDeg'), mEl = $('toolBrgMin'), sEl = $('toolBrgSec');
    if (!dEl || !mEl || !sEl) return;
    const dr = String(dEl.value ?? '').trim(), mr = String(mEl.value ?? '').trim(), sr = String(sEl.value ?? '').trim();
    const d = dr === '' ? 0 : Number(dr);
    const m = mr === '' ? 0 : Number(mr);
    const s = sr === '' ? 0 : Number(sr);

    const badD = !Number.isInteger(d) || d < 0 || d >= 360;
    const badM = !Number.isInteger(m) || m < 0 || m > 59;
    const badS = !Number.isFinite(s) || s < 0 || s >= 60;
    dEl.classList.toggle('input-invalid', badD);
    mEl.classList.toggle('input-invalid', badM);
    sEl.classList.toggle('input-invalid', badS);

    if (badD || badM || badS) {
      $('toolBearingOut').textContent = 'Invalid DMS: Degrees must be 0–359, Minutes 0–59, Seconds 0–59.999 (< 60).';
      return;
    }
    const str = `${d}° ${m}' ${s}"`;
    if (document.activeElement !== $('toolBearingIn')) $('toolBearingIn').value = str;
    await updateBearingToolText(str);
  }

  async function updateBearingToolText(valOverride = null) {
    const txt = valOverride !== null ? valOverride : $('toolBearingIn').value;
    const resp = await callBackend('convertBearing', { input: txt });
    if (!resp.ok) { $('toolBearingOut').textContent = resp.error; return; }
    if (valOverride === null) {
      const dd = parseFloat(resp.wcbDd);
      if (Number.isFinite(dd)) {
        const dms = decomposeDmsJs(dd, true);
        if ($('toolBrgDeg') && document.activeElement !== $('toolBrgDeg')) $('toolBrgDeg').value = String(dms.deg);
        if ($('toolBrgMin') && document.activeElement !== $('toolBrgMin')) $('toolBrgMin').value = String(dms.min);
        if ($('toolBrgSec') && document.activeElement !== $('toolBrgSec')) $('toolBrgSec').value = String(dms.sec);
        $('toolBrgDeg')?.classList.remove('input-invalid');
        $('toolBrgMin')?.classList.remove('input-invalid');
        $('toolBrgSec')?.classList.remove('input-invalid');
      }
    }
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
      $('cmpOtherProj').innerHTML = state.projects.map(p => `<option value="${p.id}">${esc(p.projectName)}</option>`).join('');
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
          state.isDirty = false; state.lastError = null; state.clientErrors = [];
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
          if (state.project && state.project.id === p.id) { state.project.projectName = nm.trim(); renderProjectInputs(); renderFormTab(); }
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
    const cleanProj = sanitizeProjectForBackend(state.project);
    if (action === 'exportTemplateXlsx') {
      const r = await callBackend('exportTemplateXlsx', {});
      if (r.ok) { await saveBinaryFile(r.filename, r.base64, 'application/vnd.openxmlformats-officedocument.spreadsheetml.sheet'); showToast('Template exported'); }
    } else if (action === 'exportResultsXlsx') {
      const r = await callBackend('exportResultsXlsx', { project: cleanProj });
      if (!r.ok) { showToast(r.error, true); return; }
      await saveBinaryFile(r.filename, r.base64, 'application/vnd.openxmlformats-officedocument.spreadsheetml.sheet');
      showToast('Results XLSX exported');
    } else if (action === 'exportFormXlsx') {
      const fd = getCurrentFormTableData();
      const r = await callBackend('exportFormXlsx', { project: cleanProj, headers: fd.headers, rows: fd.rows });
      if (!r.ok) { showToast(r.error, true); return; }
      await saveBinaryFile(r.filename, r.base64, 'application/vnd.openxmlformats-officedocument.spreadsheetml.sheet');
      showToast('Form XLSX exported');
    } else if (action === 'exportCsv') {
      const r = await callBackend('exportCsv', { project: cleanProj });
      if (!r.ok) { showToast(r.error, true); return; }
      await saveBinaryFile(r.filename, r.base64, 'text/csv');
      showToast('CSV exported');
    } else if (action === 'exportFormPdf') {
      const fd = getCurrentFormTableData();
      const r = await callBackend('exportFormPdf', {
        project: cleanProj, headers: fd.headers, rows: fd.rows,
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
      markProjectChanged(true);
    };
    $('chkLiveCalc').onchange = () => {
      state.workspace.liveRecalc = $('chkLiveCalc').checked;
      scheduleSaveState();
      if (state.workspace.liveRecalc && state.isDirty) runCompute(false);
      else updateCalcStatusPill();
    };
    $('btnAddStation').onclick = () => {
      pushUndoSnapshot();
      const idx = state.project.stations.length;
      state.project.stations.push({
        pointId: `P${idx + 1}`, stationName: '', hasAngle: true,
        angleDeg: 0, angleMin: 0, angleSec: 0, deflectionDir: 1, angleDecimalDeg: 0,
        _blankDeg: true, _blankMin: true, _blankSec: true,
        hasBearing: false, bearingDeg: 0, bearingMin: 0, bearingSec: 0, bearingDecimalDeg: 0,
        hasDistance: false, distance: 0, hasElevation: false, elevation: 0, remarks: ''
      });
      renderObsTable();
      markProjectChanged(false);
    };
    $('btnCompute').onclick = () => runCompute(true);
    $('btnUndo').onclick = undo;
    $('btnRedo').onclick = redo;

    $('btnNew').onclick = async () => {
      if (!confirm('Create a new blank project? Your current project remains saved in History.')) return;
      const r = await callBackend('newProject', { engineVersion: state.workspace.engineVersion });
      if (r.ok) {
        state.project = r.project; state.result = r.result;
        state.isDirty = false; state.lastError = null; state.clientErrors = [];
        undoStack = []; redoStack = []; updateUndoButtons();
        renderProjectInputs(); renderAllResults();
      }
    };
    $('btnSample').onclick = async () => {
      const r = await callBackend('loadSample', { engineVersion: state.workspace.engineVersion });
      if (r.ok) {
        state.project = r.project; state.result = r.result;
        state.isDirty = false; state.lastError = null; state.clientErrors = [];
        undoStack = []; redoStack = []; updateUndoButtons();
        renderProjectInputs(); renderAllResults();
      }
    };
    $('btnLoadMandatory').onclick = async () => {
      const r = await callBackend('loadMandatoryTest', { engineVersion: state.workspace.engineVersion });
      if (r.ok) {
        state.project = r.project; state.result = r.result;
        state.isDirty = false; state.lastError = null; state.clientErrors = [];
        undoStack = []; redoStack = []; updateUndoButtons();
        renderProjectInputs(); renderAllResults();
      }
    };
    $('btnHistory').onclick = openHistoryModal;
    $('historySearch').oninput = renderHistoryRows;

    $('btnOpenJson').onclick = async () => {
      const file = await pickTextFile([{ name: 'Traverse Project', extensions: ['json', 'travproj'] }]);
      if (!file) return;
      const r = await callBackend('importProjectJson', { jsonText: file.text });
      if (!r.ok) { showToast(r.error, true); return; }
      state.project = r.project; state.result = r.result;
      state.isDirty = false; state.lastError = null; state.clientErrors = [];
      undoStack = []; redoStack = []; updateUndoButtons();
      renderProjectInputs(); renderAllResults(); showToast('Project loaded');
    };
    $('btnSaveJson').onclick = async () => {
      const r = await callBackend('exportProjectJson', { project: sanitizeProjectForBackend(state.project) });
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
      state.project.hasInitBearing = false;
      $('importModal').classList.add('hidden');
      renderObsTable();
      markProjectChanged(true);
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
    window.addEventListener('resize', drawPlot);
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
    $('toolBearingIn').oninput = () => updateBearingToolText(null);
    ['toolBrgDeg', 'toolBrgMin', 'toolBrgSec'].forEach(id => {
      if ($(id)) $(id).oninput = updateBearingToolFromBoxes;
    });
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
        if (document.activeElement && ['INPUT', 'TEXTAREA'].includes(document.activeElement.tagName)) return;
        if (e.shiftKey) redo(); else undo();
      } else if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'y') {
        if (document.activeElement && ['INPUT', 'TEXTAREA'].includes(document.activeElement.tagName)) return;
        redo();
      } else if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 's') { e.preventDefault(); $('btnSaveJson').click(); }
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
    updateBearingToolText(null);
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
    if (p.hasClosingElevation) p.endElevation *= factor;
    p.stations.forEach(s => {
      if (s.hasDistance) s.distance *= factor;
      if (s.hasElevation) s.elevation *= factor;
    });
    p.distanceUnit = targetUnit;
    renderProjectInputs();
    markProjectChanged(true);
  }

  window.addEventListener('DOMContentLoaded', init);
})();
