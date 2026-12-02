import React, { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import {
  NativeScrollEvent,
  NativeSyntheticEvent,
  Platform,
  ScrollView,
  StatusBar,
  StyleSheet,
  Text,
  TextInput,
  View,
} from 'react-native';
import { SafeAreaProvider, SafeAreaView } from 'react-native-safe-area-context';
import { AppFooter } from './src/components/AppFooter';
import { AppHeader } from './src/components/AppHeader';
import { FormTab } from './src/components/FormTab';
import { StepsTab } from './src/components/StepsTab';
import {
  AngleAdjustmentPanel,
  BearingConverterTab,
  CoordinatesTab,
  ImportPreviewModal,
  ProjectsHistoryTab,
  SelfCheckPanel,
} from './src/components/ToolsTabs';
import { TraversePlotter } from './src/components/TraversePlotter';
import {
  Alert,
  Badge,
  Button,
  Card,
  CardContent,
  CardHeader,
  CardTitle,
  ConfirmDialog,
  Input,
  Select,
  SwitchToggle,
} from './src/components/ui/primitives';
import { DARK_THEME, LIGHT_THEME } from './src/components/ui/theme';
import { computeTraverseForVersion, decomposeDms } from './src/engine/traverseEngine';
import { utf8Decode, utf8Encode } from './src/utils/encoding';
import {
  AdjustmentMethod,
  AngleInputMode,
  AngleType,
  AppVersion,
  DistanceUnit,
  EditableForm,
  HistoryEntry,
  ObsDirection,
  PersistedAppState,
  SecondsPrecision,
  StationInputModel,
  TraverseComputationResult,
  TraverseDirection,
  TraverseProjectModel,
  TraverseType,
  buildEditableFormFromCalculation,
  createBlankProject,
  createBlankStation,
  createDefaultPersistedState,
  createSampleProject,
  createSection11TestProject,
  normalizeLoadedProject,
} from './src/types/traverse';
import {
  ImportSession,
  buildCsvBytes,
  buildFormWorkbookBytes,
  buildTemplateXlsxBytes,
  loadImportSessionFromBytes,
  previewRowsToStationInputs,
} from './src/utils/excelHandler';
import { buildFormPdfBytes } from './src/utils/pdfGenerator';
import {
  copyTextToClipboard,
  persistLoadString,
  persistSaveString,
  pickLocalFile,
  printPdfDocument,
  saveLocalBytes,
} from './src/utils/platformBridge';

const STORAGE_KEY = 'traverse_calculator_state_v1';

function nowTimestamp(): string {
  const d = new Date();
  const pad = (n: number) => String(n).padStart(2, '0');
  return `${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())} ${pad(d.getHours())}:${pad(d.getMinutes())}:${pad(d.getSeconds())}`;
}

function nowTimeLabel(): string {
  const d = new Date();
  const pad = (n: number) => String(n).padStart(2, '0');
  return `${pad(d.getHours())}:${pad(d.getMinutes())}:${pad(d.getSeconds())}`;
}

function sanitizeFileBase(name: string): string {
  const cleaned = name.replace(/[^a-zA-Z0-9_-]+/g, '_').replace(/^_+|_+$/g, '');
  return cleaned || 'Traverse';
}

function makeHistorySummary(res: TraverseComputationResult): string {
  const u = res.distanceUnit;
  const prec = res.isExactClosure
    ? 'Exact'
    : res.relativePrecisionDenom > 0
    ? `1:${res.relativePrecisionDenom.toFixed(0)}`
    : 'N/A';
  return `${res.stations.length} stns | Dist ${res.totalDistance.toFixed(2)} ${u} | Ang Misc ${
    res.theoreticalMinusObservedSec >= 0 ? '+' : ''
  }${res.theoreticalMinusObservedSec.toFixed(2)}" | Lin Misc ${res.linearMisclosure.toFixed(4)} ${u} | Prec ${prec} | Area ${res.areaSqM.toFixed(2)} ${
    u === 'm' ? 'm²' : 'sq ft'
  }`;
}

export default function App() {
  const [state, setState] = useState<PersistedAppState>(() => createDefaultPersistedState());
  const [hydrated, setHydrated] = useState(false);
  const [savedAtLabel, setSavedAtLabel] = useState('Auto-save ready');
  const [undoStack, setUndoStack] = useState<TraverseProjectModel[]>([]);
  const [redoStack, setRedoStack] = useState<TraverseProjectModel[]>([]);
  const [manualResult, setManualResult] = useState<TraverseComputationResult | null>(null);
  const [banner, setBanner] = useState<{ variant: 'default' | 'success' | 'warning' | 'destructive'; title: string; text: string } | null>(null);
  const [confirmNewOpen, setConfirmNewOpen] = useState(false);
  const [confirmDeleteProjId, setConfirmDeleteProjId] = useState<string | null>(null);
  const [importSession, setImportSession] = useState<ImportSession | null>(null);

  const mainScrollRef = useRef<any>(null);
  const restoredScrollDone = useRef(false);

  const theme = state.darkMode ? DARK_THEME : LIGHT_THEME;

  // Hydrate persisted state on launch
  useEffect(() => {
    let alive = true;
    (async () => {
      try {
        const raw = await persistLoadString(STORAGE_KEY);
        if (raw && alive) {
          const parsed = JSON.parse(raw);
          const def = createDefaultPersistedState();
          const projects: TraverseProjectModel[] =
            Array.isArray(parsed.projects) && parsed.projects.length > 0
              ? parsed.projects.map((p: any, i: number) => normalizeLoadedProject(p, `proj-${i + 1}`))
              : def.projects;
          const activeProjectId = projects.some(p => p.id === parsed.activeProjectId)
            ? parsed.activeProjectId
            : projects[0].id;
          const nextState: PersistedAppState = {
            activeProjectId,
            projects,
            forms: parsed.forms && typeof parsed.forms === 'object' ? parsed.forms : {},
            history: Array.isArray(parsed.history) ? parsed.history : [],
            selectedVersion: parsed.selectedVersion === 'advanced' ? 'advanced' : 'classic',
            darkMode: Boolean(parsed.darkMode),
            liveRecalc: parsed.liveRecalc !== undefined ? Boolean(parsed.liveRecalc) : true,
            activeTabIdx: typeof parsed.activeTabIdx === 'number' ? Math.max(0, Math.min(6, parsed.activeTabIdx)) : 0,
            scrollOffsetY: typeof parsed.scrollOffsetY === 'number' ? Math.max(0, parsed.scrollOffsetY) : 0,
            pdfOptions: parsed.pdfOptions?.pageSize
              ? parsed.pdfOptions
              : { pageSize: 'A4', orientation: 'landscape' },
          };
          setState(nextState);
          const proj = projects.find(p => p.id === activeProjectId) ?? projects[0];
          setManualResult(computeTraverseForVersion(proj, nextState.selectedVersion));
          setSavedAtLabel('Session restored');
        }
      } catch {
        // Keep default sample project if stored state was corrupt
      } finally {
        if (alive) setHydrated(true);
      }
    })();
    return () => {
      alive = false;
    };
  }, []);

  // Restore scroll position once after hydration
  useEffect(() => {
    if (hydrated && !restoredScrollDone.current) {
      restoredScrollDone.current = true;
      if (state.scrollOffsetY > 0) {
        setTimeout(() => {
          mainScrollRef.current?.scrollTo({ y: state.scrollOffsetY, animated: false });
        }, 60);
      }
    }
  }, [hydrated, state.scrollOffsetY]);

  // Continuous debounced auto-save
  useEffect(() => {
    if (!hydrated) return;
    const timer = setTimeout(() => {
      persistSaveString(STORAGE_KEY, JSON.stringify(state))
        .then(() => setSavedAtLabel(`Auto-saved ${nowTimeLabel()}`))
        .catch(() => setSavedAtLabel('Auto-save failed'));
    }, 280);
    return () => clearTimeout(timer);
  }, [state, hydrated]);

  const activeProject = useMemo(
    () => state.projects.find(p => p.id === state.activeProjectId) ?? state.projects[0],
    [state.projects, state.activeProjectId],
  );

  // Live calculation or manual result
  const liveComputed = useMemo(
    () => computeTraverseForVersion(activeProject, state.selectedVersion),
    [activeProject, state.selectedVersion],
  );

  const displayedResult: TraverseComputationResult = state.liveRecalc
    ? liveComputed
    : manualResult ?? liveComputed;

  // Resolve EditableForm: preserve user edits if present, else mirror latest calc
  const activeForm: EditableForm = useMemo(() => {
    const stored = state.forms[activeProject.id];
    if (stored && stored.userEdited) {
      return stored;
    }
    return buildEditableFormFromCalculation(activeProject, displayedResult);
  }, [state.forms, activeProject, displayedResult]);

  const showToast = useCallback(
    (variant: 'default' | 'success' | 'warning' | 'destructive', title: string, text: string) => {
      setBanner({ variant, title, text });
    },
    [],
  );

  const applyProjectChange = useCallback(
    (updater: (prev: TraverseProjectModel) => TraverseProjectModel, recordUndo = true) => {
      setState(prev => {
        const cur = prev.projects.find(p => p.id === prev.activeProjectId) ?? prev.projects[0];
        const nextProj = updater(cur);
        if (recordUndo) {
          setUndoStack(u => [...u.slice(-39), cur]);
          setRedoStack([]);
        }
        return {
          ...prev,
          projects: prev.projects.map(p => (p.id === cur.id ? nextProj : p)),
        };
      });
    },
    [],
  );

  const handleUndo = useCallback(() => {
    if (undoStack.length === 0) return;
    const target = undoStack[undoStack.length - 1];
    setUndoStack(u => u.slice(0, -1));
    setRedoStack(r => [...r, activeProject]);
    setState(prev => ({
      ...prev,
      projects: prev.projects.map(p => (p.id === prev.activeProjectId ? { ...target, id: prev.activeProjectId } : p)),
    }));
    showToast('default', 'Undo', 'Reverted last project change.');
  }, [undoStack, activeProject, showToast]);

  const handleRedo = useCallback(() => {
    if (redoStack.length === 0) return;
    const target = redoStack[redoStack.length - 1];
    setRedoStack(r => r.slice(0, -1));
    setUndoStack(u => [...u, activeProject]);
    setState(prev => ({
      ...prev,
      projects: prev.projects.map(p => (p.id === prev.activeProjectId ? { ...target, id: prev.activeProjectId } : p)),
    }));
    showToast('default', 'Redo', 'Re-applied project change.');
  }, [redoStack, activeProject, showToast]);

  const pushHistorySnapshot = useCallback(
    (proj: TraverseProjectModel, res: TraverseComputationResult, formSnap: EditableForm, customLabel?: string) => {
      if (!res.isValid) return;
      const entry: HistoryEntry = {
        id: `hist-${Date.now()}-${Math.floor(Math.random() * 10000)}`,
        timestamp: nowTimestamp(),
        projectName: customLabel || proj.projectName || 'Untitled Traverse',
        summary: makeHistorySummary(res),
        version: state.selectedVersion,
        project: JSON.parse(JSON.stringify(proj)),
        form: JSON.parse(JSON.stringify(formSnap)),
        totalDistance: res.totalDistance,
        linearMisclosure: res.linearMisclosure,
        relativePrecisionDenom: res.relativePrecisionDenom,
        angularMisclosureSec: res.theoreticalMinusObservedSec,
        areaSqUnits: res.areaSqM,
      };
      setState(prev => ({
        ...prev,
        history: [...prev.history.slice(-79), entry],
      }));
    },
    [state.selectedVersion],
  );

  const handleManualCompute = useCallback(() => {
    const res = computeTraverseForVersion(activeProject, state.selectedVersion);
    setManualResult(res);
    const freshForm = buildEditableFormFromCalculation(activeProject, res);
    if (res.isValid) {
      setState(prev => ({
        ...prev,
        forms:
          prev.forms[activeProject.id]?.userEdited
            ? prev.forms
            : { ...prev.forms, [activeProject.id]: freshForm },
      }));
      pushHistorySnapshot(activeProject, res, freshForm);
      showToast('success', 'Computation Updated', makeHistorySummary(res));
    } else {
      showToast('destructive', 'Validation Error', res.errorMessage);
    }
  }, [activeProject, state.selectedVersion, pushHistorySnapshot, showToast]);

  const handleSaveSnapshot = useCallback(() => {
    const res = state.liveRecalc ? liveComputed : manualResult ?? liveComputed;
    if (!res.isValid) {
      showToast('warning', 'Cannot Save Snapshot', res.errorMessage || 'Fix input errors first.');
      return;
    }
    pushHistorySnapshot(activeProject, res, activeForm);
    persistSaveString(STORAGE_KEY, JSON.stringify(state)).catch(() => {});
    showToast('success', 'Snapshot Saved', `Saved "${activeProject.projectName}" to calculation history.`);
  }, [state, liveComputed, manualResult, activeProject, activeForm, pushHistorySnapshot, showToast]);

  // Web keyboard shortcuts (Ctrl+Z, Ctrl+Y, Ctrl+S, Ctrl+Enter)
  useEffect(() => {
    if (Platform.OS !== 'web' || typeof window === 'undefined') return;
    const onKeyDown = (e: globalThis.KeyboardEvent) => {
      const mod = e.ctrlKey || e.metaKey;
      if (!mod) return;
      const key = e.key.toLowerCase();
      if (key === 'z' && !e.shiftKey) {
        if (undoStack.length > 0) {
          e.preventDefault();
          handleUndo();
        }
      } else if (key === 'y' || (key === 'z' && e.shiftKey)) {
        if (redoStack.length > 0) {
          e.preventDefault();
          handleRedo();
        }
      } else if (key === 's') {
        e.preventDefault();
        handleSaveSnapshot();
      } else if (key === 'enter') {
        e.preventDefault();
        handleManualCompute();
      }
    };
    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, [undoStack.length, redoStack.length, handleUndo, handleRedo, handleSaveSnapshot, handleManualCompute]);

  // Actions
  const handleCreateNewProject = () => {
    const newId = `proj-${Date.now()}`;
    const blank = createBlankProject(newId);
    blank.projectName = `New Traverse ${state.projects.length + 1}`;
    setUndoStack([]);
    setRedoStack([]);
    setState(prev => ({
      ...prev,
      activeProjectId: newId,
      projects: [...prev.projects, blank],
      activeTabIdx: 0,
    }));
    setConfirmNewOpen(false);
    showToast('success', 'New Traverse Created', `Created "${blank.projectName}". Previous projects remain saved.`);
  };

  const handleImportSpreadsheet = async () => {
    try {
      const picked = await pickLocalFile('.xlsx,.xls,.csv,.tsv');
      if (!picked) return;
      const session = loadImportSessionFromBytes(picked.name, picked.bytes);
      setImportSession(session);
    } catch (e: any) {
      showToast('destructive', 'Import Failed', e?.message || 'Could not parse spreadsheet file.');
    }
  };

  const handleApplyImport = (onlyValid: boolean) => {
    if (!importSession) return;
    const { stations, mode } = previewRowsToStationInputs(importSession, onlyValid);
    if (stations.length === 0) {
      showToast('warning', 'Nothing Imported', 'No rows selected to import.');
      return;
    }
    const baseName = importSession.fileName.replace(/\.[^.]+$/, '');
    applyProjectChange(prev => {
      const next: TraverseProjectModel = {
        ...prev,
        projectName: baseName || prev.projectName,
        angleInputMode: mode,
        initEasting: importSession.startEasting || prev.initEasting,
        initNorthing: importSession.startNorthing || prev.initNorthing,
        stations,
      };
      const res = computeTraverseForVersion(next, state.selectedVersion);
      setManualResult(res);
      if (res.isValid) {
        const freshForm = buildEditableFormFromCalculation(next, res);
        setTimeout(() => pushHistorySnapshot(next, res, freshForm), 50);
      }
      return next;
    });
    setImportSession(null);
    setState(prev => ({ ...prev, activeTabIdx: 0 }));
    showToast('success', 'Import Complete', `Imported ${stations.length} stations and updated traverse computation.`);
  };

  const handleOpenProjectJson = async () => {
    try {
      const picked = await pickLocalFile('.json');
      if (!picked) return;
      const text = utf8Decode(picked.bytes);
      const raw = JSON.parse(text);
      if (raw && Array.isArray(raw.projects)) {
        const loadedProjs = raw.projects.map((p: any, i: number) => normalizeLoadedProject(p, `rest-${i + 1}`));
        if (loadedProjs.length > 0) {
          setState(prev => ({
            ...prev,
            projects: loadedProjs,
            activeProjectId: loadedProjs.some((p: TraverseProjectModel) => p.id === raw.activeProjectId)
              ? raw.activeProjectId
              : loadedProjs[0].id,
            forms: raw.forms && typeof raw.forms === 'object' ? raw.forms : prev.forms,
            history: Array.isArray(raw.history) ? raw.history : prev.history,
          }));
          showToast('success', 'Backup Restored', `Restored ${loadedProjs.length} project(s) from ${picked.name}.`);
          return;
        }
      }
      const single = normalizeLoadedProject(raw, `imp-${Date.now()}`);
      setState(prev => ({
        ...prev,
        activeProjectId: single.id,
        projects: [...prev.projects.filter(p => p.id !== single.id), single],
        activeTabIdx: 0,
      }));
      showToast('success', 'Project Opened', `Loaded "${single.projectName}" cleanly (full legacy compatibility).`);
    } catch (e: any) {
      showToast('destructive', 'Open Failed', e?.message || 'Invalid JSON project or backup file.');
    }
  };

  const handleBackupAllJson = async () => {
    try {
      const payload = JSON.stringify(state, null, 2);
      const bytes = utf8Encode(payload);
      const loc = await saveLocalBytes('Traverse_Backup.json', 'application/json', bytes);
      showToast('success', 'JSON Backup Exported', loc);
    } catch (e: any) {
      showToast('destructive', 'Backup Failed', e?.message || 'Could not export JSON.');
    }
  };

  const handleDownloadTemplate = async () => {
    try {
      const bytes = buildTemplateXlsxBytes();
      const loc = await saveLocalBytes(
        'Traverse_Template.xlsx',
        'application/vnd.openxmlformats-officedocument.spreadsheetml.sheet',
        bytes,
      );
      showToast('success', 'Template Downloaded', loc);
    } catch (e: any) {
      showToast('destructive', 'Template Error', e?.message || 'Failed to build template.');
    }
  };

  const handleExportFormXlsx = async () => {
    try {
      const bytes = buildFormWorkbookBytes(
        activeProject,
        displayedResult.isValid ? displayedResult : null,
        activeForm,
      );
      const loc = await saveLocalBytes(
        `${sanitizeFileBase(activeForm.projectName || activeProject.projectName)}_Form.xlsx`,
        'application/vnd.openxmlformats-officedocument.spreadsheetml.sheet',
        bytes,
      );
      showToast('success', 'Form Excel Exported', loc);
    } catch (e: any) {
      showToast('destructive', 'Excel Export Failed', e?.message || 'Failed to export workbook.');
    }
  };

  const handleDownloadPdf = async () => {
    try {
      const bytes = buildFormPdfBytes(
        activeForm,
        displayedResult.isValid ? displayedResult : null,
        state.pdfOptions,
      );
      const loc = await saveLocalBytes(
        `${sanitizeFileBase(activeForm.projectName || activeProject.projectName)}_Form.pdf`,
        'application/pdf',
        bytes,
      );
      showToast('success', 'PDF Form Downloaded', loc);
    } catch (e: any) {
      showToast('destructive', 'PDF Export Failed', e?.message || 'Failed to build PDF.');
    }
  };

  const handlePrintPdf = async () => {
    try {
      const bytes = buildFormPdfBytes(
        activeForm,
        displayedResult.isValid ? displayedResult : null,
        state.pdfOptions,
      );
      const status = await printPdfDocument(`${activeForm.projectName || 'Traverse'} Form`, bytes);
      showToast('success', 'Print Job Ready', status);
    } catch (e: any) {
      showToast('destructive', 'Print Failed', e?.message || 'Could not start print dialog.');
    }
  };

  const handleExportCsv = async () => {
    if (!displayedResult.isValid) {
      showToast('warning', 'Cannot Export CSV', displayedResult.errorMessage);
      return;
    }
    try {
      const bytes = buildCsvBytes(displayedResult);
      const loc = await saveLocalBytes(
        `${sanitizeFileBase(activeProject.projectName)}_Results.csv`,
        'text/csv',
        bytes,
      );
      showToast('success', 'CSV Exported', loc);
    } catch (e: any) {
      showToast('destructive', 'CSV Export Failed', e?.message || 'Failed to export CSV.');
    }
  };

  const updateStationField = (idx: number, patch: Partial<StationInputModel>) => {
    applyProjectChange(prev => ({
      ...prev,
      stations: prev.stations.map((s, i) => (i === idx ? { ...s, ...patch } : s)),
    }));
  };

  const addStationRow = () => {
    applyProjectChange(prev => ({
      ...prev,
      stations: [...prev.stations, { ...createBlankStation(), stationName: `S${prev.stations.length + 1}` }],
    }));
  };

  const removeStationRow = (idx: number) => {
    applyProjectChange(prev => {
      if (prev.stations.length <= 2) return prev;
      return { ...prev, stations: prev.stations.filter((_, i) => i !== idx) };
    });
  };

  const handleCopy = async (text: string, label: string) => {
    try {
      await copyTextToClipboard(text);
      showToast('success', 'Copied', `${label} copied to clipboard.`);
    } catch (e: any) {
      showToast('destructive', 'Copy Failed', e?.message || 'Clipboard unavailable.');
    }
  };

  const isAdvMode = state.selectedVersion === 'advanced';
  const u = activeProject.distanceUnit;
  const isAngleBased = activeProject.angleType !== 'bearing' && activeProject.angleType !== 'azimuth';

  const onScrollEnd = (e: NativeSyntheticEvent<NativeScrollEvent>) => {
    const y = e.nativeEvent.contentOffset.y;
    setState(prev => ({ ...prev, scrollOffsetY: y }));
  };

  const Wrapper = Platform.OS === 'web' ? View : SafeAreaView;

  return (
    <SafeAreaProvider>
      <StatusBar barStyle={state.darkMode ? 'light-content' : 'dark-content'} />
      <Wrapper style={[styles.root, { backgroundColor: theme.background }]}>
        {/* App Header */}
        <AppHeader
          theme={theme}
          projectName={activeProject.projectName}
          selectedVersion={state.selectedVersion}
          onChangeVersion={(v: AppVersion) => {
            setState(prev => ({ ...prev, selectedVersion: v }));
            showToast(
              'default',
              v === 'classic' ? 'Switched to Classic (7831ffc)' : 'Switched to New / Advanced Engine',
              'All projects, edits, and history preserved without data loss.',
            );
          }}
          activeTab={state.activeTabIdx}
          onSelectTab={idx => setState(prev => ({ ...prev, activeTabIdx: idx }))}
          historyCount={state.history.length}
          liveRecalc={state.liveRecalc}
          onToggleLive={v => setState(prev => ({ ...prev, liveRecalc: v }))}
          onToggleTheme={() => setState(prev => ({ ...prev, darkMode: !prev.darkMode }))}
          canUndo={undoStack.length > 0}
          canRedo={redoStack.length > 0}
          onUndo={handleUndo}
          onRedo={handleRedo}
          onNew={() => setConfirmNewOpen(true)}
          onOpen={handleOpenProjectJson}
          onSave={handleSaveSnapshot}
          onImport={handleImportSpreadsheet}
          onTemplate={handleDownloadTemplate}
          onExportFormExcel={handleExportFormXlsx}
          onDownloadPdf={handleDownloadPdf}
          onExportCsv={handleExportCsv}
          onLoadSample={() => {
            const sample = createSampleProject(activeProject.id);
            applyProjectChange(() => sample);
            showToast('success', 'Loaded Classic Sample', 'CTEVT Closed Loop 5-station traverse loaded.');
          }}
          onLoadTest5={() => {
            const test5 = createSection11TestProject(activeProject.id);
            applyProjectChange(() => test5);
            setState(prev => ({ ...prev, selectedVersion: 'advanced' }));
            showToast(
              'success',
              'Loaded 5-Sided Verification Test',
              'Misclosure +39" (+7.8"/angle) adjusted exactly to 540° 00\' 00".',
            );
          }}
        />

        {/* Notification Banner */}
        {banner ? (
          <View style={{ paddingHorizontal: 12, paddingTop: 8 }}>
            <Alert
              theme={theme}
              variant={banner.variant}
              title={banner.title}
              description={banner.text}
              onClose={() => setBanner(null)}
            />
          </View>
        ) : null}

        {/* Main Active Tab Content */}
        <View style={{ flex: 1 }}>
          {state.activeTabIdx === 0 ? (
            <ScrollView
              ref={mainScrollRef}
              onMomentumScrollEnd={onScrollEnd}
              onScrollEndDrag={onScrollEnd}
              contentContainerStyle={styles.scrollContent}>
              {/* Project Metadata & Starting Parameters */}
              <Card theme={theme}>
                <CardHeader>
                  <View style={styles.rowBetween}>
                    <CardTitle theme={theme}>Project Metadata & Traverse Settings</CardTitle>
                    <View style={styles.rowWrap}>
                      <Button theme={theme} size="sm" variant="default" label="▶ Compute Traverse" onPress={handleManualCompute} />
                      <Badge
                        theme={theme}
                        label={state.liveRecalc ? 'LIVE RECALC ON' : 'MANUAL CALC'}
                        variant={state.liveRecalc ? 'success' : 'secondary'}
                      />
                    </View>
                  </View>
                </CardHeader>
                <CardContent>
                  <View style={styles.rowWrap}>
                    <Input
                      theme={theme}
                      label="Project Name"
                      width={210}
                      value={activeProject.projectName}
                      onChangeText={t => applyProjectChange(p => ({ ...p, projectName: t }))}
                    />
                    <Input
                      theme={theme}
                      label="Location"
                      width={160}
                      value={activeProject.location}
                      onChangeText={t => applyProjectChange(p => ({ ...p, location: t }))}
                    />
                    <Input
                      theme={theme}
                      label="Instrument"
                      width={130}
                      value={activeProject.instrument}
                      onChangeText={t => applyProjectChange(p => ({ ...p, instrument: t }))}
                    />
                    <Input
                      theme={theme}
                      label="Computed By / Surveyor"
                      width={145}
                      value={activeProject.computedBy}
                      onChangeText={t => applyProjectChange(p => ({ ...p, computedBy: t }))}
                    />
                    <Input
                      theme={theme}
                      label="Checked By"
                      width={130}
                      value={activeProject.checkedBy}
                      onChangeText={t => applyProjectChange(p => ({ ...p, checkedBy: t }))}
                    />
                    <Input
                      theme={theme}
                      label="Date"
                      width={110}
                      value={activeProject.computationDate}
                      onChangeText={t => applyProjectChange(p => ({ ...p, computationDate: t }))}
                    />
                  </View>

                  <View style={styles.rowWrap}>
                    {isAdvMode ? (
                      <Select<TraverseType>
                        theme={theme}
                        label="Traverse Type"
                        width={145}
                        value={activeProject.traverseType}
                        options={[
                          { label: 'Closed Loop', value: 'closed_loop' },
                          { label: 'Link Traverse', value: 'link' },
                          { label: 'Open Traverse', value: 'open' },
                        ]}
                        onChange={v => applyProjectChange(p => ({ ...p, traverseType: v }))}
                      />
                    ) : null}

                    <Select<AngleType>
                      theme={theme}
                      label="Angle Type"
                      width={140}
                      value={activeProject.angleType}
                      options={[
                        { label: 'Interior', value: 'interior' },
                        { label: 'Exterior', value: 'exterior' },
                        { label: 'Deflection', value: 'deflection' },
                        { label: 'Bearing (WCB)', value: 'bearing' },
                        { label: 'Azimuth', value: 'azimuth' },
                      ]}
                      onChange={v => applyProjectChange(p => ({ ...p, angleType: v }))}
                    />

                    <Select<AngleInputMode>
                      theme={theme}
                      label="Angle Format"
                      width={130}
                      value={activeProject.angleInputMode}
                      options={[
                        { label: 'DMS (° \' ")', value: 'dms' },
                        { label: 'Decimal (°)', value: 'decimal' },
                      ]}
                      onChange={v => applyProjectChange(p => ({ ...p, angleInputMode: v }))}
                    />

                    <Select<DistanceUnit>
                      theme={theme}
                      label="Distance Unit"
                      width={110}
                      value={activeProject.distanceUnit}
                      options={[
                        { label: 'Meters (m)', value: 'm' },
                        { label: 'Feet (ft)', value: 'ft' },
                      ]}
                      onChange={v => applyProjectChange(p => ({ ...p, distanceUnit: v }))}
                    />

                    {isAdvMode ? (
                      <Select<SecondsPrecision>
                        theme={theme}
                        label="Sec Adjustment"
                        width={145}
                        value={activeProject.secondsPrecision}
                        options={[
                          { label: 'Whole Seconds', value: 'whole' },
                          { label: 'Decimal Seconds', value: 'decimal' },
                        ]}
                        onChange={v => applyProjectChange(p => ({ ...p, secondsPrecision: v }))}
                      />
                    ) : null}

                    <Select<ObsDirection>
                      theme={theme}
                      label="Obs Direction"
                      width={130}
                      value={activeProject.obsDirection}
                      options={[
                        { label: 'Clockwise', value: 'clockwise' },
                        { label: 'Anticlockwise', value: 'anticlockwise' },
                      ]}
                      onChange={v => applyProjectChange(p => ({ ...p, obsDirection: v }))}
                    />

                    <Select<TraverseDirection>
                      theme={theme}
                      label="Progression"
                      width={130}
                      value={activeProject.traverseDirection}
                      options={[
                        { label: 'Anticlockwise', value: 'anticlockwise' },
                        { label: 'Clockwise', value: 'clockwise' },
                      ]}
                      onChange={v => applyProjectChange(p => ({ ...p, traverseDirection: v }))}
                    />

                    <Select<AdjustmentMethod>
                      theme={theme}
                      label="Adjustment Rule"
                      width={145}
                      value={activeProject.adjustmentMethod}
                      options={[
                        { label: 'Bowditch (Compass)', value: 'bowditch' },
                        { label: 'Transit Rule', value: 'transit' },
                      ]}
                      onChange={v => applyProjectChange(p => ({ ...p, adjustmentMethod: v }))}
                    />

                    <Select<number>
                      theme={theme}
                      label="Decimals"
                      width={92}
                      value={activeProject.decimalPlaces}
                      options={[
                        { label: '3', value: 3 },
                        { label: '4', value: 4 },
                        { label: '5', value: 5 },
                        { label: '6', value: 6 },
                      ]}
                      onChange={v => applyProjectChange(p => ({ ...p, decimalPlaces: v }))}
                    />
                  </View>

                  {/* Starting Bearing, Known Coordinates, Tolerance */}
                  <View style={styles.rowWrap}>
                    {activeProject.angleInputMode === 'dms' ? (
                      <>
                        <Input
                          theme={theme}
                          label="Start Bearing (°)"
                          width={95}
                          keyboardType="numeric"
                          value={activeProject.initBearingDeg}
                          onChangeText={t => applyProjectChange(p => ({ ...p, initBearingDeg: t }))}
                        />
                        <Input
                          theme={theme}
                          label="Min (')"
                          width={72}
                          keyboardType="numeric"
                          value={activeProject.initBearingMin}
                          onChangeText={t => applyProjectChange(p => ({ ...p, initBearingMin: t }))}
                        />
                        <Input
                          theme={theme}
                          label='Sec (")'
                          width={80}
                          keyboardType="numeric"
                          value={activeProject.initBearingSec}
                          onChangeText={t => applyProjectChange(p => ({ ...p, initBearingSec: t }))}
                        />
                      </>
                    ) : (
                      <Input
                        theme={theme}
                        label="Start Bearing (Dec °)"
                        width={150}
                        keyboardType="numeric"
                        value={activeProject.initBearingDecimal}
                        onChangeText={t => applyProjectChange(p => ({ ...p, initBearingDecimal: t }))}
                      />
                    )}

                    <Input
                      theme={theme}
                      label={`Start Easting (${u})`}
                      width={130}
                      keyboardType="numeric"
                      value={activeProject.initEasting}
                      onChangeText={t => applyProjectChange(p => ({ ...p, initEasting: t }))}
                    />
                    <Input
                      theme={theme}
                      label={`Start Northing (${u})`}
                      width={130}
                      keyboardType="numeric"
                      value={activeProject.initNorthing}
                      onChangeText={t => applyProjectChange(p => ({ ...p, initNorthing: t }))}
                    />
                    <Input
                      theme={theme}
                      label={`Start Elev (${u})`}
                      width={110}
                      keyboardType="numeric"
                      value={activeProject.initElevation}
                      onChangeText={t => applyProjectChange(p => ({ ...p, initElevation: t }))}
                    />

                    {isAdvMode ? (
                      <>
                        <Input
                          theme={theme}
                          label='Tol Constant a (a√n")'
                          width={135}
                          keyboardType="numeric"
                          value={activeProject.toleranceConstantA}
                          onChangeText={t => applyProjectChange(p => ({ ...p, toleranceConstantA: t }))}
                        />
                        <Input
                          theme={theme}
                          label="Min Precision 1:N"
                          width={125}
                          keyboardType="numeric"
                          value={activeProject.minRelativePrecision}
                          onChangeText={t => applyProjectChange(p => ({ ...p, minRelativePrecision: t }))}
                        />
                      </>
                    ) : (
                      <Input
                        theme={theme}
                        label='Max Misclosure (")'
                        width={130}
                        keyboardType="numeric"
                        value={activeProject.maxAngularMisclosureSec}
                        onChangeText={t => applyProjectChange(p => ({ ...p, maxAngularMisclosureSec: t }))}
                      />
                    )}
                  </View>

                  {/* Optional Closing Control for Link Traverse */}
                  {isAdvMode && activeProject.traverseType === 'link' ? (
                    <View style={[styles.rowWrap, { marginTop: 4, paddingTop: 8, borderTopWidth: 1, borderColor: theme.border }]}>
                      <SwitchToggle
                        theme={theme}
                        label="Closing Bearing Known"
                        value={activeProject.hasClosingBearing}
                        onValueChange={v => applyProjectChange(p => ({ ...p, hasClosingBearing: v }))}
                      />
                      {activeProject.hasClosingBearing ? (
                        activeProject.angleInputMode === 'dms' ? (
                          <>
                            <Input
                              theme={theme}
                              label="End Brg °"
                              width={82}
                              value={activeProject.endBearingDeg}
                              onChangeText={t => applyProjectChange(p => ({ ...p, endBearingDeg: t }))}
                            />
                            <Input
                              theme={theme}
                              label="'"
                              width={64}
                              value={activeProject.endBearingMin}
                              onChangeText={t => applyProjectChange(p => ({ ...p, endBearingMin: t }))}
                            />
                            <Input
                              theme={theme}
                              label='"'
                              width={72}
                              value={activeProject.endBearingSec}
                              onChangeText={t => applyProjectChange(p => ({ ...p, endBearingSec: t }))}
                            />
                          </>
                        ) : (
                          <Input
                            theme={theme}
                            label="End Bearing (Dec °)"
                            width={140}
                            value={activeProject.endBearingDecimal}
                            onChangeText={t => applyProjectChange(p => ({ ...p, endBearingDecimal: t }))}
                          />
                        )
                      ) : null}

                      <SwitchToggle
                        theme={theme}
                        label="Closing Coords Known"
                        value={activeProject.hasClosingCoords}
                        onValueChange={v => applyProjectChange(p => ({ ...p, hasClosingCoords: v }))}
                      />
                      {activeProject.hasClosingCoords ? (
                        <>
                          <Input
                            theme={theme}
                            label={`End Easting (${u})`}
                            width={125}
                            value={activeProject.endEasting}
                            onChangeText={t => applyProjectChange(p => ({ ...p, endEasting: t }))}
                          />
                          <Input
                            theme={theme}
                            label={`End Northing (${u})`}
                            width={125}
                            value={activeProject.endNorthing}
                            onChangeText={t => applyProjectChange(p => ({ ...p, endNorthing: t }))}
                          />
                        </>
                      ) : null}
                    </View>
                  ) : null}
                </CardContent>
              </Card>

              {/* Station Observations Grid */}
              <Card theme={theme}>
                <CardHeader>
                  <View style={styles.rowBetween}>
                    <CardTitle theme={theme}>Station Observations ({activeProject.stations.length} Stations)</CardTitle>
                    <View style={styles.rowWrap}>
                      <Button theme={theme} size="sm" variant="default" label="+ Add Station" onPress={addStationRow} />
                      <Button
                        theme={theme}
                        size="sm"
                        variant="outline"
                        label="↺ Sync Form"
                        onPress={() => {
                          const fresh = buildEditableFormFromCalculation(activeProject, displayedResult);
                          setState(prev => ({ ...prev, forms: { ...prev.forms, [activeProject.id]: fresh } }));
                          showToast('success', 'Form Synced', 'Form updated to match latest observations.');
                        }}
                      />
                    </View>
                  </View>
                </CardHeader>
                <CardContent>
                  <ScrollView horizontal>
                    <View style={{ borderWidth: 1, borderColor: theme.border, borderRadius: 6 }}>
                      <View style={[styles.gridHeaderRow, { backgroundColor: theme.muted, borderBottomColor: theme.border }]}>
                        <Text style={[styles.gridHdr, { color: theme.foreground, width: 40 }]}>#</Text>
                        <Text style={[styles.gridHdr, { color: theme.foreground, width: 78 }]}>Station</Text>
                        {activeProject.angleType === 'deflection' ? (
                          <Text style={[styles.gridHdr, { color: theme.foreground, width: 72 }]}>Defl</Text>
                        ) : null}
                        {activeProject.angleInputMode === 'dms' ? (
                          <>
                            <Text style={[styles.gridHdr, { color: theme.foreground, width: 68 }]}>Deg (°)</Text>
                            <Text style={[styles.gridHdr, { color: theme.foreground, width: 64 }]}>Min (')</Text>
                            <Text style={[styles.gridHdr, { color: theme.foreground, width: 76 }]}>Sec (")</Text>
                          </>
                        ) : (
                          <Text style={[styles.gridHdr, { color: theme.foreground, width: 125 }]}>Decimal (°)</Text>
                        )}
                        <Text style={[styles.gridHdr, { color: theme.foreground, width: 96 }]}>{`Distance (${u})`}</Text>
                        <Text style={[styles.gridHdr, { color: theme.foreground, width: 88 }]}>{`Elev (${u})`}</Text>
                        <Text style={[styles.gridHdr, { color: theme.foreground, width: 130 }]}>Remarks</Text>
                        <Text style={[styles.gridHdr, { color: theme.foreground, width: 58 }]}>Del</Text>
                      </View>

                      {activeProject.stations.map((st, idx) => (
                        <View key={idx} style={[styles.gridRow, { borderBottomColor: theme.border }]}>
                          <Text style={[styles.snCell, { color: theme.mutedForeground, width: 40 }]}>{idx + 1}</Text>
                          <TextInput
                            value={st.stationName}
                            onChangeText={t => updateStationField(idx, { stationName: t })}
                            style={[styles.cellInput, { width: 78, borderColor: theme.border, color: theme.foreground, backgroundColor: theme.inputBg }]}
                          />
                          {activeProject.angleType === 'deflection' ? (
                            <Button
                              theme={theme}
                              size="sm"
                              variant="outline"
                              label={st.deflectionDir >= 0 ? 'Right' : 'Left'}
                              style={{ width: 68, marginHorizontal: 2 }}
                              onPress={() => updateStationField(idx, { deflectionDir: st.deflectionDir >= 0 ? -1 : 1 })}
                            />
                          ) : null}
                          {activeProject.angleInputMode === 'dms' ? (
                            <>
                              <TextInput
                                value={st.angleDeg}
                                keyboardType="numeric"
                                onChangeText={t => updateStationField(idx, { angleDeg: t })}
                                style={[styles.cellInput, { width: 68, borderColor: theme.border, color: theme.foreground, backgroundColor: theme.inputBg }]}
                              />
                              <TextInput
                                value={st.angleMin}
                                keyboardType="numeric"
                                onChangeText={t => updateStationField(idx, { angleMin: t })}
                                style={[styles.cellInput, { width: 64, borderColor: theme.border, color: theme.foreground, backgroundColor: theme.inputBg }]}
                              />
                              <TextInput
                                value={st.angleSec}
                                keyboardType="numeric"
                                onChangeText={t => updateStationField(idx, { angleSec: t })}
                                style={[styles.cellInput, { width: 76, borderColor: theme.border, color: theme.foreground, backgroundColor: theme.inputBg }]}
                              />
                            </>
                          ) : (
                            <TextInput
                              value={st.angleDecimal}
                              keyboardType="numeric"
                              onChangeText={t => {
                                const val = parseFloat(t);
                                if (Number.isFinite(val)) {
                                  const parts = decomposeDms(val, false);
                                  updateStationField(idx, {
                                    angleDecimal: t,
                                    angleDeg: String(parts.d),
                                    angleMin: String(parts.m),
                                    angleSec: parts.s.toFixed(2),
                                  });
                                } else {
                                  updateStationField(idx, { angleDecimal: t });
                                }
                              }}
                              style={[styles.cellInput, { width: 125, borderColor: theme.border, color: theme.foreground, backgroundColor: theme.inputBg }]}
                            />
                          )}
                          <TextInput
                            value={st.distance}
                            keyboardType="numeric"
                            onChangeText={t => updateStationField(idx, { distance: t })}
                            style={[styles.cellInput, { width: 96, borderColor: theme.border, color: theme.foreground, backgroundColor: theme.inputBg }]}
                          />
                          <TextInput
                            value={st.elevation}
                            keyboardType="numeric"
                            onChangeText={t => updateStationField(idx, { elevation: t })}
                            style={[styles.cellInput, { width: 88, borderColor: theme.border, color: theme.foreground, backgroundColor: theme.inputBg }]}
                          />
                          <TextInput
                            value={st.remarks}
                            onChangeText={t => updateStationField(idx, { remarks: t })}
                            style={[styles.cellInput, { width: 130, borderColor: theme.border, color: theme.foreground, backgroundColor: theme.inputBg }]}
                          />
                          <View style={{ width: 58, alignItems: 'center' }}>
                            <Button
                              theme={theme}
                              size="sm"
                              variant="destructive"
                              label="✕"
                              disabled={activeProject.stations.length <= 2}
                              onPress={() => removeStationRow(idx)}
                            />
                          </View>
                        </View>
                      ))}
                    </View>
                  </ScrollView>
                </CardContent>
              </Card>

              {/* Validation Error / Warning & Computation Summaries */}
              {!displayedResult.isValid ? (
                <Alert
                  theme={theme}
                  variant="destructive"
                  title="Fix Input Error to Complete Traverse"
                  description={displayedResult.errorMessage}
                />
              ) : (
                <>
                  {displayedResult.warningMessage ? (
                    <View style={{ marginBottom: 12 }}>
                      <Alert
                        theme={theme}
                        variant="warning"
                        title="Accuracy / Closure Notice"
                        description={displayedResult.warningMessage}
                      />
                    </View>
                  ) : null}

                  {/* Summary Metrics */}
                  <Card theme={theme}>
                    <CardHeader>
                      <View style={styles.rowBetween}>
                        <CardTitle theme={theme}>Traverse Computation Summary</CardTitle>
                        <View style={styles.rowWrap}>
                          <Badge
                            theme={theme}
                            label={displayedResult.detectedClockwise ? 'Clockwise Geometry' : 'Anticlockwise Geometry'}
                            variant="secondary"
                          />
                          <Badge
                            theme={theme}
                            label={
                              displayedResult.isExactClosure
                                ? 'EXACT CLOSURE'
                                : `Precision 1:${displayedResult.relativePrecisionDenom.toFixed(0)}`
                            }
                            variant="success"
                          />
                        </View>
                      </View>
                    </CardHeader>
                    <CardContent>
                      <View style={styles.rowWrap}>
                        <View style={[styles.metricBox, { borderColor: theme.border, backgroundColor: theme.muted }]}>
                          <Text style={[styles.metricLbl, { color: theme.mutedForeground }]}>Perimeter (Σd)</Text>
                          <Text style={[styles.metricVal, { color: theme.foreground }]}>
                            {displayedResult.totalDistance.toFixed(displayedResult.decimalPlaces)} {u}
                          </Text>
                        </View>
                        <View style={[styles.metricBox, { borderColor: theme.border, backgroundColor: theme.muted }]}>
                          <Text style={[styles.metricLbl, { color: theme.mutedForeground }]}>Linear Misclosure</Text>
                          <Text style={[styles.metricVal, { color: theme.foreground }]}>
                            {displayedResult.linearMisclosure.toFixed(Math.max(4, displayedResult.decimalPlaces))} {u}
                          </Text>
                        </View>
                        <View style={[styles.metricBox, { borderColor: theme.border, backgroundColor: theme.muted }]}>
                          <Text style={[styles.metricLbl, { color: theme.mutedForeground }]}>Closing Line Bearing</Text>
                          <Text style={[styles.metricVal, { color: theme.foreground }]}>
                            {displayedResult.closingLineBearingDms}
                          </Text>
                        </View>
                        <View style={[styles.metricBox, { borderColor: theme.border, backgroundColor: theme.muted }]}>
                          <Text style={[styles.metricLbl, { color: theme.mutedForeground }]}>Polygon Area</Text>
                          <Text style={[styles.metricVal, { color: theme.foreground }]}>
                            {displayedResult.areaSqM.toFixed(displayedResult.decimalPlaces)} {u === 'm' ? 'm²' : 'sq ft'}
                          </Text>
                        </View>
                        <View style={[styles.metricBox, { borderColor: theme.border, backgroundColor: theme.muted }]}>
                          <Text style={[styles.metricLbl, { color: theme.mutedForeground }]}>
                            {u === 'm' ? 'Hectares' : 'Acres'}
                          </Text>
                          <Text style={[styles.metricVal, { color: theme.foreground }]}>
                            {displayedResult.areaHectares.toFixed(4)} {u === 'm' ? 'ha' : 'ac'}
                          </Text>
                        </View>
                      </View>
                    </CardContent>
                  </Card>

                  {/* Angle Adjustment Engine Output */}
                  {isAngleBased ? <AngleAdjustmentPanel theme={theme} result={displayedResult} /> : null}

                  {/* Global Accuracy & Self-Check Panel */}
                  <SelfCheckPanel theme={theme} result={displayedResult} />
                </>
              )}
            </ScrollView>
          ) : state.activeTabIdx === 1 ? (
            <FormTab
              theme={theme}
              form={activeForm}
              onChangeForm={next =>
                setState(prev => ({
                  ...prev,
                  forms: { ...prev.forms, [activeProject.id]: next },
                }))
              }
              pdfOptions={state.pdfOptions}
              onChangePdfOptions={opts => setState(prev => ({ ...prev, pdfOptions: opts }))}
              hasCalc={displayedResult.isValid}
              onSyncFromCalc={() => {
                const fresh = buildEditableFormFromCalculation(activeProject, displayedResult);
                setState(prev => ({ ...prev, forms: { ...prev.forms, [activeProject.id]: fresh } }));
                showToast('success', 'Form Synced', 'Form cells reset and synced from active calculation.');
              }}
              onDownloadPdf={handleDownloadPdf}
              onPrintPdf={handlePrintPdf}
              onExportXlsx={handleExportFormXlsx}
            />
          ) : state.activeTabIdx === 2 ? (
            displayedResult.isValid ? (
              <StepsTab theme={theme} result={displayedResult} />
            ) : (
              <View style={styles.emptyPad}>
                <Alert theme={theme} variant="destructive" title="Cannot Show Steps" description={displayedResult.errorMessage} />
              </View>
            )
          ) : state.activeTabIdx === 3 ? (
            displayedResult.isValid ? (
              <TraversePlotter theme={theme} result={displayedResult} />
            ) : (
              <View style={styles.emptyPad}>
                <Alert theme={theme} variant="destructive" title="Cannot Render Plot" description={displayedResult.errorMessage} />
              </View>
            )
          ) : state.activeTabIdx === 4 ? (
            displayedResult.isValid ? (
              <CoordinatesTab theme={theme} result={displayedResult} onCopy={handleCopy} />
            ) : (
              <View style={styles.emptyPad}>
                <Alert theme={theme} variant="destructive" title="Cannot List Coordinates" description={displayedResult.errorMessage} />
              </View>
            )
          ) : state.activeTabIdx === 5 ? (
            <BearingConverterTab theme={theme} onCopy={handleCopy} />
          ) : (
            <ProjectsHistoryTab
              theme={theme}
              projects={state.projects}
              activeProjectId={state.activeProjectId}
              history={state.history}
              onSwitchProject={id => {
                setUndoStack([]);
                setRedoStack([]);
                setState(prev => ({ ...prev, activeProjectId: id, activeTabIdx: 0 }));
              }}
              onRenameProject={(id, name) =>
                setState(prev => ({
                  ...prev,
                  projects: prev.projects.map(p => (p.id === id ? { ...p, projectName: name } : p)),
                }))
              }
              onNewProject={() => setConfirmNewOpen(true)}
              onDuplicateProject={id => {
                const src = state.projects.find(p => p.id === id);
                if (!src) return;
                const copy: TraverseProjectModel = {
                  ...JSON.parse(JSON.stringify(src)),
                  id: `proj-${Date.now()}`,
                  projectName: `${src.projectName} (Copy)`,
                };
                setState(prev => ({
                  ...prev,
                  projects: [...prev.projects, copy],
                  activeProjectId: copy.id,
                }));
                showToast('success', 'Project Duplicated', `Switched to "${copy.projectName}".`);
              }}
              onDeleteProject={id => setConfirmDeleteProjId(id)}
              onSaveSnapshot={handleSaveSnapshot}
              onOpenHistory={entry => {
                const restId = entry.project.id || `proj-${Date.now()}`;
                const restoredProj: TraverseProjectModel = {
                  ...JSON.parse(JSON.stringify(entry.project)),
                  id: restId,
                };
                setUndoStack([]);
                setRedoStack([]);
                setState(prev => {
                  const exists = prev.projects.some(p => p.id === restId);
                  return {
                    ...prev,
                    selectedVersion: entry.version,
                    activeProjectId: restId,
                    projects: exists
                      ? prev.projects.map(p => (p.id === restId ? restoredProj : p))
                      : [...prev.projects, restoredProj],
                    forms: { ...prev.forms, [restId]: JSON.parse(JSON.stringify(entry.form)) },
                    activeTabIdx: 0,
                  };
                });
                showToast('success', 'History Entry Opened', `Loaded snapshot "${entry.projectName}".`);
              }}
              onDuplicateHistory={id => {
                const src = state.history.find(h => h.id === id);
                if (!src) return;
                const copy: HistoryEntry = {
                  ...JSON.parse(JSON.stringify(src)),
                  id: `hist-${Date.now()}`,
                  projectName: `${src.projectName} (Copy)`,
                  timestamp: nowTimestamp(),
                };
                setState(prev => ({ ...prev, history: [...prev.history, copy] }));
              }}
              onRenameHistory={(id, name) =>
                setState(prev => ({
                  ...prev,
                  history: prev.history.map(h => (h.id === id ? { ...h, projectName: name } : h)),
                }))
              }
              onDeleteHistory={id =>
                setState(prev => ({
                  ...prev,
                  history: prev.history.filter(h => h.id !== id),
                }))
              }
              onBackupJson={handleBackupAllJson}
              onRestoreJson={handleOpenProjectJson}
            />
          )}
        </View>

        {/* App Footer */}
        <AppFooter
          theme={theme}
          project={activeProject}
          result={displayedResult.isValid ? displayedResult : null}
          selectedVersion={state.selectedVersion}
          savedAtLabel={savedAtLabel}
        />

        {/* Confirmation Dialogs & Import Modal */}
        <ConfirmDialog
          theme={theme}
          visible={confirmNewOpen}
          title="Create New Traverse?"
          message="This will open a new blank traverse workspace. All existing projects and saved history snapshots remain safely stored."
          confirmLabel="Create New Traverse"
          onConfirm={handleCreateNewProject}
          onCancel={() => setConfirmNewOpen(false)}
        />

        <ConfirmDialog
          theme={theme}
          visible={confirmDeleteProjId !== null}
          title="Delete Project?"
          message="Remove this project from the workspace list? Saved history snapshots referencing past computations are unaffected."
          confirmLabel="Delete Project"
          onConfirm={() => {
            if (confirmDeleteProjId && state.projects.length > 1) {
              setState(prev => {
                const remaining = prev.projects.filter(p => p.id !== confirmDeleteProjId);
                return {
                  ...prev,
                  projects: remaining,
                  activeProjectId:
                    prev.activeProjectId === confirmDeleteProjId ? remaining[0].id : prev.activeProjectId,
                };
              });
            }
            setConfirmDeleteProjId(null);
          }}
          onCancel={() => setConfirmDeleteProjId(null)}
        />

        {importSession ? (
          <ImportPreviewModal
            theme={theme}
            session={importSession}
            onChangeSession={setImportSession}
            onCancel={() => setImportSession(null)}
            onImport={handleApplyImport}
          />
        ) : null}
      </Wrapper>
    </SafeAreaProvider>
  );
}

const styles = StyleSheet.create({
  root: {
    flex: 1,
  },
  scrollContent: {
    padding: 12,
    paddingBottom: 24,
  },
  rowBetween: {
    flexDirection: 'row',
    flexWrap: 'wrap',
    justifyContent: 'space-between',
    alignItems: 'center',
    gap: 8,
  },
  rowWrap: {
    flexDirection: 'row',
    flexWrap: 'wrap',
    alignItems: 'center',
    gap: 8,
  },
  gridHeaderRow: {
    flexDirection: 'row',
    alignItems: 'center',
    borderBottomWidth: 1,
    paddingVertical: 7,
    paddingHorizontal: 4,
  },
  gridHdr: {
    fontSize: 11.5,
    fontWeight: '700',
    paddingHorizontal: 5,
  },
  gridRow: {
    flexDirection: 'row',
    alignItems: 'center',
    borderBottomWidth: 1,
    paddingVertical: 4,
    paddingHorizontal: 4,
  },
  snCell: {
    fontSize: 12,
    fontWeight: '600',
    textAlign: 'center',
  },
  cellInput: {
    borderWidth: 1,
    borderRadius: 5,
    paddingHorizontal: 6,
    paddingVertical: 5,
    marginHorizontal: 2,
    fontSize: 12.5,
    fontFamily: 'monospace',
  },
  metricBox: {
    borderWidth: 1,
    borderRadius: 8,
    paddingHorizontal: 12,
    paddingVertical: 8,
    minWidth: 145,
  },
  metricLbl: {
    fontSize: 11,
    fontWeight: '600',
    marginBottom: 2,
  },
  metricVal: {
    fontSize: 14,
    fontWeight: '800',
    fontFamily: 'monospace',
  },
  emptyPad: {
    padding: 16,
  },
});
