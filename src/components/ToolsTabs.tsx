import React, { useState } from 'react';
import { Modal, ScrollView, StyleSheet, Text, TextInput, View } from 'react-native';
import { convertBearing } from '../engine/traverseEngine';
import {
  HistoryEntry,
  SelfCheckItem,
  TraverseComputationResult,
  TraverseProjectModel,
} from '../types/traverse';
import {
  autoDetectMapping,
  buildPreviewFromSession,
  ImportSession,
  validatePreviewRow,
} from '../utils/excelHandler';
import { Badge, Button, Card, CardContent, CardHeader, CardTitle, Input, Select } from './ui/primitives';
import { ShadcnTheme } from './ui/theme';

export function SelfCheckPanel({
  theme,
  result,
}: {
  theme: ShadcnTheme;
  result: TraverseComputationResult;
}) {
  const anyFail = result.selfChecks.some(c => c.status === 'fail');
  const anyWarn = result.selfChecks.some(c => c.status === 'warn');

  return (
    <Card theme={theme}>
      <CardHeader>
        <View style={{ flexDirection: 'row', alignItems: 'center', gap: 10, flexWrap: 'wrap' }}>
          <CardTitle theme={theme}>Global Accuracy & Self-Check Panel</CardTitle>
          <Badge
            theme={theme}
            label={anyFail ? 'FAIL' : anyWarn ? 'PASS WITH WARNINGS' : 'ALL CHECKS PASS'}
            variant={anyFail ? 'destructive' : anyWarn ? 'warning' : 'success'}
          />
        </View>
      </CardHeader>
      <CardContent>
        {result.selfChecks.map((item: SelfCheckItem, idx: number) => (
          <View key={idx} style={styles.checkRow}>
            <Badge
              theme={theme}
              label={item.status.toUpperCase()}
              variant={item.status === 'pass' ? 'success' : item.status === 'warn' ? 'warning' : 'destructive'}
            />
            <Text style={{ color: theme.foreground, fontWeight: '700', fontSize: 12.5 }}>{item.label}:</Text>
            <Text style={{ color: theme.mutedForeground, fontSize: 12.5, flexShrink: 1 }}>{item.detail}</Text>
          </View>
        ))}
      </CardContent>
    </Card>
  );
}

export function AngleAdjustmentPanel({
  theme,
  result,
}: {
  theme: ShadcnTheme;
  result: TraverseComputationResult;
}) {
  return (
    <Card theme={theme}>
      <CardHeader>
        <View style={{ flexDirection: 'row', alignItems: 'center', gap: 10, flexWrap: 'wrap' }}>
          <CardTitle theme={theme}>Angle Adjustment Engine (Exact & Whole-Second Distribution)</CardTitle>
          <Badge theme={theme} label={result.angularPass ? 'PASS' : 'FAIL'} variant={result.angularPass ? 'success' : 'destructive'} />
          <Text style={{ color: theme.mutedForeground, fontSize: 12 }}>
            Tolerance: ±{result.allowableMisclosureSec.toFixed(2)}"
          </Text>
        </View>
      </CardHeader>
      <CardContent>
        <Text style={[styles.mono, { color: theme.foreground }]}>
          Observed Sum: {result.sumObsDms}  |  Theoretical Sum: {result.theoreticalSumDms}  |  Misclosure (Theory − Obs):{' '}
          {result.misclosureDms} ({result.theoreticalMinusObservedSec >= 0 ? '+' : ''}
          {result.theoreticalMinusObservedSec.toFixed(2)}")
        </Text>
        <Text style={[styles.mono, { color: theme.foreground }]}>
          (a) Exact Equal Correction: {result.exactCorrPerAngleSec >= 0 ? '+' : ''}
          {result.exactCorrPerAngleSec.toFixed(3)}" each  |  Sum Exact = {result.sumCorrExactDms}  |  Sum Whole-Second ={' '}
          {result.sumCorrWholeDms}
        </Text>

        <ScrollView horizontal style={{ marginTop: 6 }}>
          <View style={{ borderWidth: 1, borderColor: theme.border, borderRadius: 6 }}>
            <View style={[styles.gridRow, { backgroundColor: theme.muted, borderBottomColor: theme.border }]}>
              {['Station', 'Observed', '(a) Exact Corr', '(a) Exact Adjusted', '(b) Whole Corr', '(b) Whole Adjusted'].map(h => (
                <Text key={h} style={[styles.gridHdr, { color: theme.foreground, width: 125 }]}>
                  {h}
                </Text>
              ))}
            </View>
            {result.stations.map(s => (
              <View key={s.index} style={[styles.gridRow, { borderBottomColor: theme.border }]}>
                <Text style={[styles.gridCell, { color: theme.foreground, width: 125, fontWeight: '700' }]}>{s.stationName}</Text>
                <Text style={[styles.gridCellMono, { color: theme.foreground, width: 125 }]}>{s.obsAngleDms}</Text>
                <Text style={[styles.gridCellMono, { color: theme.foreground, width: 125 }]}>
                  {s.exactAngleCorrSec >= 0 ? '+' : ''}{s.exactAngleCorrSec.toFixed(2)}"
                </Text>
                <Text style={[styles.gridCellMono, { color: theme.foreground, width: 125 }]}>{s.corrAngleExactDms}</Text>
                <Text style={[styles.gridCellMono, { color: theme.foreground, width: 125 }]}>
                  {s.wholeAngleCorrSec >= 0 ? '+' : ''}{s.wholeAngleCorrSec}"
                </Text>
                <Text style={[styles.gridCellMono, { color: theme.foreground, width: 125 }]}>{s.corrAngleWholeDms}</Text>
              </View>
            ))}
          </View>
        </ScrollView>
      </CardContent>
    </Card>
  );
}

export function CoordinatesTab({
  theme,
  result,
  onCopy,
}: {
  theme: ShadcnTheme;
  result: TraverseComputationResult;
  onCopy: (text: string, label: string) => void;
}) {
  const p = result.decimalPlaces;
  const u = result.distanceUnit;

  const copyCsv = () => {
    const header = `Station,Easting (${u}),Northing (${u}),Elevation (${u}),Remarks`;
    const rows = result.stations.map(
      s => `${s.stationName},${s.dispEasting.toFixed(p)},${s.dispNorthing.toFixed(p)},${s.elevation !== null ? s.elevation.toFixed(p) : ''},${s.remarks}`,
    );
    onCopy([header, ...rows].join('\n'), 'CSV coordinates');
  };

  const copyTsv = () => {
    const header = `Station\tEasting(${u})\tNorthing(${u})\tElevation(${u})`;
    const rows = result.stations.map(
      s => `${s.stationName}\t${s.dispEasting.toFixed(p)}\t${s.dispNorthing.toFixed(p)}\t${s.elevation !== null ? s.elevation.toFixed(p) : ''}`,
    );
    onCopy([header, ...rows].join('\n'), 'TSV coordinates');
  };

  return (
    <ScrollView contentContainerStyle={styles.wrap}>
      <Card theme={theme}>
        <CardHeader>
          <View style={styles.rowWrap}>
            <CardTitle theme={theme}>Adjusted Coordinate List ({u})</CardTitle>
            <Button theme={theme} size="sm" variant="default" label="📋 Copy CSV" onPress={copyCsv} />
            <Button theme={theme} size="sm" variant="outline" label="📋 Copy TSV" onPress={copyTsv} />
          </View>
        </CardHeader>
        <CardContent>
          <ScrollView horizontal>
            <View style={{ borderWidth: 1, borderColor: theme.border, borderRadius: 6 }}>
              <View style={[styles.gridRow, { backgroundColor: theme.muted, borderBottomColor: theme.border }]}>
                {['S.N', 'Station', `Easting (${u})`, `Northing (${u})`, `Elevation (${u})`, 'Remarks'].map((h, i) => (
                  <Text key={h} style={[styles.gridHdr, { color: theme.foreground, width: i === 0 ? 55 : 120 }]}>
                    {h}
                  </Text>
                ))}
              </View>
              {result.stations.map(s => (
                <View key={s.index} style={[styles.gridRow, { borderBottomColor: theme.border }]}>
                  <Text style={[styles.gridCell, { color: theme.foreground, width: 55 }]}>{s.index + 1}</Text>
                  <Text style={[styles.gridCell, { color: theme.foreground, width: 120, fontWeight: '700' }]}>{s.stationName}</Text>
                  <Text style={[styles.gridCellMono, { color: theme.foreground, width: 120 }]}>{s.dispEasting.toFixed(p)}</Text>
                  <Text style={[styles.gridCellMono, { color: theme.foreground, width: 120 }]}>{s.dispNorthing.toFixed(p)}</Text>
                  <Text style={[styles.gridCellMono, { color: theme.foreground, width: 120 }]}>
                    {s.elevation !== null ? s.elevation.toFixed(p) : ''}
                  </Text>
                  <Text style={[styles.gridCell, { color: theme.mutedForeground, width: 120 }]}>{s.remarks}</Text>
                </View>
              ))}
              <View style={[styles.gridRow, { borderBottomColor: 'transparent' }]}>
                <Text style={[styles.gridCell, { color: theme.foreground, width: 55 }]}>{result.stations.length + 1}</Text>
                <Text style={[styles.gridCell, { color: theme.foreground, width: 120, fontWeight: '700' }]}>
                  {result.traverseType === 'closed_loop' ? `${result.stations[0].stationName} (Close)` : 'Terminal'}
                </Text>
                <Text style={[styles.gridCellMono, { color: theme.foreground, width: 120 }]}>
                  {result.dispClosingEasting.toFixed(p)}
                </Text>
                <Text style={[styles.gridCellMono, { color: theme.foreground, width: 120 }]}>
                  {result.dispClosingNorthing.toFixed(p)}
                </Text>
                <Text style={[styles.gridCellMono, { color: theme.foreground, width: 120 }]}>
                  {result.stations[0].elevation !== null ? result.stations[0].elevation.toFixed(p) : ''}
                </Text>
                <Text style={[styles.gridCell, { color: theme.mutedForeground, width: 120 }]} />
              </View>
            </View>
          </ScrollView>
        </CardContent>
      </Card>
    </ScrollView>
  );
}

export function BearingConverterTab({
  theme,
  onCopy,
}: {
  theme: ShadcnTheme;
  onCopy: (text: string, label: string) => void;
}) {
  const [input, setInput] = useState('N 72°15\'20" E');

  let conv: ReturnType<typeof convertBearing> | null = null;
  let err = '';
  try {
    conv = convertBearing(input);
  } catch (e: any) {
    err = e?.message || 'Invalid bearing';
  }

  return (
    <ScrollView contentContainerStyle={styles.wrap}>
      <Card theme={theme}>
        <CardHeader>
          <CardTitle theme={theme}>Bearing & Angle Converter</CardTitle>
          <Text style={{ color: theme.mutedForeground, fontSize: 12.5 }}>
            Enter DMS (97°39'25"), Decimal Degrees (72.255556), Azimuth/WCB (245 12 30), or Quadrantal Bearing (N 72°15'20" E).
          </Text>
        </CardHeader>
        <CardContent>
          <View style={styles.rowWrap}>
            <Input theme={theme} width={250} value={input} onChangeText={setInput} placeholder="N 72°15'20&quot; E" />
            <Button theme={theme} size="sm" variant="outline" label="245°18'45&quot;" onPress={() => setInput('245°18\'45"')} />
            <Button theme={theme} size="sm" variant="outline" label="S 35°10'00&quot; W" onPress={() => setInput('S 35°10\'00" W')} />
          </View>
          {err ? (
            <Text style={{ color: theme.destructive, fontSize: 13 }}>{err}</Text>
          ) : conv ? (
            <View style={{ gap: 8, marginTop: 6 }}>
              {[
                ['Whole-Circle Bearing (DMS)', conv.wcbDms],
                ['Azimuth (DMS)', conv.azimuthDms],
                ['Quadrantal Bearing (RB)', conv.quadrantal],
                ['Decimal Degrees', `${conv.decimalDeg.toFixed(8)}°`],
                ['Back Bearing (DMS)', conv.backBearingDms],
              ].map(([lbl, val]) => (
                <View key={lbl} style={[styles.convRow, { borderColor: theme.border }]}>
                  <Text style={{ color: theme.mutedForeground, width: 190, fontSize: 12.5, fontWeight: '600' }}>{lbl}</Text>
                  <Text style={{ color: theme.foreground, fontFamily: 'monospace', fontSize: 13.5, flex: 1 }}>{val}</Text>
                  <Button theme={theme} size="sm" variant="outline" label="Copy" onPress={() => onCopy(val, lbl)} />
                </View>
              ))}
            </View>
          ) : null}
        </CardContent>
      </Card>
    </ScrollView>
  );
}

export function ProjectsHistoryTab({
  theme,
  projects,
  activeProjectId,
  history,
  onSwitchProject,
  onRenameProject,
  onNewProject,
  onDuplicateProject,
  onDeleteProject,
  onSaveSnapshot,
  onOpenHistory,
  onDuplicateHistory,
  onRenameHistory,
  onDeleteHistory,
  onBackupJson,
  onRestoreJson,
}: {
  theme: ShadcnTheme;
  projects: TraverseProjectModel[];
  activeProjectId: string;
  history: HistoryEntry[];
  onSwitchProject: (id: string) => void;
  onRenameProject: (id: string, name: string) => void;
  onNewProject: () => void;
  onDuplicateProject: (id: string) => void;
  onDeleteProject: (id: string) => void;
  onSaveSnapshot: () => void;
  onOpenHistory: (entry: HistoryEntry) => void;
  onDuplicateHistory: (id: string) => void;
  onRenameHistory: (id: string, name: string) => void;
  onDeleteHistory: (id: string) => void;
  onBackupJson: () => void;
  onRestoreJson: () => void;
}) {
  const [search, setSearch] = useState('');
  const [editingHistId, setEditingHistId] = useState<string | null>(null);
  const [editHistBuf, setEditHistBuf] = useState('');
  const [compareA, setCompareA] = useState<string | null>(null);
  const [compareB, setCompareB] = useState<string | null>(null);

  const q = search.trim().toLowerCase();
  const filtered = [...history]
    .reverse()
    .filter(
      h =>
        !q ||
        h.projectName.toLowerCase().includes(q) ||
        h.summary.toLowerCase().includes(q) ||
        h.timestamp.toLowerCase().includes(q),
    );

  const itemA = history.find(h => h.id === compareA);
  const itemB = history.find(h => h.id === compareB);

  return (
    <ScrollView contentContainerStyle={styles.wrap}>
      {/* Projects Card */}
      <Card theme={theme}>
        <CardHeader>
          <View style={styles.rowWrap}>
            <CardTitle theme={theme}>Projects / Workspaces</CardTitle>
            <Button theme={theme} size="sm" variant="default" label="+ New Project" onPress={onNewProject} />
            <Button theme={theme} size="sm" variant="outline" label="💾 Backup JSON" onPress={onBackupJson} />
            <Button theme={theme} size="sm" variant="outline" label="📂 Restore JSON" onPress={onRestoreJson} />
          </View>
        </CardHeader>
        <CardContent>
          {projects.map(p => {
            const active = p.id === activeProjectId;
            return (
              <View key={p.id} style={[styles.rowWrap, { borderBottomWidth: 1, borderColor: theme.border, paddingVertical: 6 }]}>
                <Button
                  theme={theme}
                  size="sm"
                  variant={active ? 'default' : 'outline'}
                  label={active ? '● Active' : 'Open'}
                  onPress={() => onSwitchProject(p.id)}
                />
                <TextInput
                  value={p.projectName}
                  onChangeText={t => onRenameProject(p.id, t)}
                  style={{
                    borderWidth: 1,
                    borderColor: theme.border,
                    backgroundColor: theme.inputBg,
                    color: theme.foreground,
                    borderRadius: 6,
                    paddingHorizontal: 8,
                    paddingVertical: 4,
                    minWidth: 200,
                    fontSize: 13,
                  }}
                />
                <Text style={{ color: theme.mutedForeground, fontSize: 12 }}>({p.stations.length} stns)</Text>
                <Button theme={theme} size="sm" variant="outline" label="Duplicate" onPress={() => onDuplicateProject(p.id)} />
                <Button
                  theme={theme}
                  size="sm"
                  variant="destructive"
                  label="Delete"
                  disabled={projects.length <= 1}
                  onPress={() => onDeleteProject(p.id)}
                />
              </View>
            );
          })}
        </CardContent>
      </Card>

      {/* History Card */}
      <Card theme={theme}>
        <CardHeader>
          <View style={styles.rowWrap}>
            <CardTitle theme={theme}>Calculation History</CardTitle>
            <Button theme={theme} size="sm" variant="secondary" label="📌 Save Snapshot" onPress={onSaveSnapshot} />
            <Input theme={theme} width={220} value={search} onChangeText={setSearch} placeholder="Search history..." />
          </View>
        </CardHeader>
        <CardContent>
          {filtered.length === 0 ? (
            <Text style={{ color: theme.mutedForeground, fontSize: 13 }}>
              No matching history entries yet. Computations and snapshots are saved automatically.
            </Text>
          ) : (
            filtered.map(entry => (
              <View
                key={entry.id}
                style={{
                  borderWidth: 1,
                  borderColor: theme.border,
                  borderRadius: 8,
                  padding: 10,
                  gap: 6,
                }}>
                <View style={styles.rowWrap}>
                  <Text style={{ color: theme.mutedForeground, fontFamily: 'monospace', fontSize: 11.5 }}>{entry.timestamp}</Text>
                  <Badge
                    theme={theme}
                    label={entry.version === 'classic' ? 'Classic' : 'Advanced'}
                    variant="secondary"
                  />
                  {editingHistId === entry.id ? (
                    <>
                      <Input theme={theme} width={190} value={editHistBuf} onChangeText={setEditHistBuf} />
                      <Button
                        theme={theme}
                        size="sm"
                        label="Save"
                        onPress={() => {
                          onRenameHistory(entry.id, editHistBuf);
                          setEditingHistId(null);
                        }}
                      />
                    </>
                  ) : (
                    <Text style={{ color: theme.foreground, fontWeight: '700', fontSize: 13.5 }}>{entry.projectName}</Text>
                  )}
                </View>
                <Text style={{ color: theme.mutedForeground, fontSize: 12 }}>{entry.summary}</Text>
                <View style={styles.rowWrap}>
                  <Button theme={theme} size="sm" variant="default" label="Open" onPress={() => onOpenHistory(entry)} />
                  <Button theme={theme} size="sm" variant="outline" label="Duplicate" onPress={() => onDuplicateHistory(entry.id)} />
                  <Button
                    theme={theme}
                    size="sm"
                    variant="outline"
                    label="Rename"
                    onPress={() => {
                      setEditingHistId(entry.id);
                      setEditHistBuf(entry.projectName);
                    }}
                  />
                  <Button theme={theme} size="sm" variant="destructive" label="Delete" onPress={() => onDeleteHistory(entry.id)} />
                  <Button
                    theme={theme}
                    size="sm"
                    variant={compareA === entry.id ? 'success' : 'outline'}
                    label="Compare A"
                    onPress={() => setCompareA(entry.id)}
                  />
                  <Button
                    theme={theme}
                    size="sm"
                    variant={compareB === entry.id ? 'success' : 'outline'}
                    label="Compare B"
                    onPress={() => setCompareB(entry.id)}
                  />
                </View>
              </View>
            ))
          )}
        </CardContent>
      </Card>

      {itemA && itemB ? (
        <Card theme={theme}>
          <CardHeader>
            <CardTitle theme={theme}>Side-by-Side Comparison</CardTitle>
          </CardHeader>
          <CardContent>
            <ScrollView horizontal>
              <View style={{ borderWidth: 1, borderColor: theme.border, borderRadius: 6 }}>
                <View style={[styles.gridRow, { backgroundColor: theme.muted, borderBottomColor: theme.border }]}>
                  <Text style={[styles.gridHdr, { color: theme.foreground, width: 160 }]}>Metric</Text>
                  <Text style={[styles.gridHdr, { color: theme.foreground, width: 170 }]}>A: {itemA.projectName}</Text>
                  <Text style={[styles.gridHdr, { color: theme.foreground, width: 170 }]}>B: {itemB.projectName}</Text>
                  <Text style={[styles.gridHdr, { color: theme.foreground, width: 120 }]}>Diff (B - A)</Text>
                </View>
                {(
                  [
                    ['Stations', itemA.project.stations.length, itemB.project.stations.length, 0],
                    ['Ang Misclosure (")', itemA.angularMisclosureSec, itemB.angularMisclosureSec, 2],
                    ['Total Distance', itemA.totalDistance, itemB.totalDistance, 3],
                    ['Linear Misclosure', itemA.linearMisclosure, itemB.linearMisclosure, 4],
                    ['Precision (1:X)', itemA.relativePrecisionDenom, itemB.relativePrecisionDenom, 0],
                    ['Area', itemA.areaSqUnits, itemB.areaSqUnits, 3],
                  ] as Array<[string, number, number, number]>
                ).map(([lbl, va, vb, dec]) => (
                  <View key={lbl} style={[styles.gridRow, { borderBottomColor: theme.border }]}>
                    <Text style={[styles.gridCell, { color: theme.foreground, width: 160, fontWeight: '700' }]}>{lbl}</Text>
                    <Text style={[styles.gridCellMono, { color: theme.foreground, width: 170 }]}>{va.toFixed(dec)}</Text>
                    <Text style={[styles.gridCellMono, { color: theme.foreground, width: 170 }]}>{vb.toFixed(dec)}</Text>
                    <Text style={[styles.gridCellMono, { color: theme.foreground, width: 120 }]}>
                      {vb - va >= 0 ? `+${(vb - va).toFixed(dec)}` : (vb - va).toFixed(dec)}
                    </Text>
                  </View>
                ))}
              </View>
            </ScrollView>
          </CardContent>
        </Card>
      ) : null}
    </ScrollView>
  );
}

export function ImportPreviewModal({
  theme,
  session,
  onChangeSession,
  onCancel,
  onImport,
}: {
  theme: ShadcnTheme;
  session: ImportSession;
  onChangeSession: (s: ImportSession) => void;
  onCancel: () => void;
  onImport: (onlyValid: boolean) => void;
}) {
  const rows = session.allSheets[session.selectedSheet] ?? [];
  const maxCols = Math.max(...rows.map(r => r.length), 0);
  const colOptions: Array<{ label: string; value: number }> = [
    { label: '(None)', value: -1 },
    ...Array.from({ length: maxCols }, (_, i) => ({
      label: `Col ${i + 1} (${rows[0]?.[i] ?? ''})`,
      value: i,
    })),
  ];

  const updateMap = (patch: Partial<ImportSession['mapping']>) => {
    const nextMap = { ...session.mapping, ...patch };
    const rebuilt = buildPreviewFromSession(rows, nextMap);
    onChangeSession({ ...session, mapping: nextMap, ...rebuilt });
  };

  const validCount = session.previewRows.filter(r => r.error === null && r.include).length;
  const errCount = session.previewRows.filter(r => r.error !== null).length;

  return (
    <Modal visible transparent animationType="fade" onRequestClose={onCancel}>
      <View style={styles.modalOverlay}>
        <View style={[styles.importCard, { backgroundColor: theme.card, borderColor: theme.border }]}>
          <Text style={{ color: theme.foreground, fontWeight: '800', fontSize: 16, marginBottom: 8 }}>
            Import Preview & Column Mapping — {session.fileName}
          </Text>

          <View style={styles.rowWrap}>
            <Select
              theme={theme}
              label="Sheet"
              width={160}
              value={session.selectedSheet}
              options={session.sheetNames.map((n, i) => ({ label: n, value: i }))}
              onChange={si => {
                const sh = session.allSheets[si] ?? [];
                const map = autoDetectMapping(sh);
                const built = buildPreviewFromSession(sh, map);
                onChangeSession({ ...session, selectedSheet: si, mapping: map, ...built });
              }}
            />
            <Select
              theme={theme}
              label="Station"
              width={130}
              value={session.mapping.stationCol ?? -1}
              options={colOptions}
              onChange={v => updateMap({ stationCol: v < 0 ? null : v })}
            />
            <Select
              theme={theme}
              label="Angle"
              width={130}
              value={session.mapping.angleCol ?? -1}
              options={colOptions}
              onChange={v => updateMap({ angleCol: v < 0 ? null : v })}
            />
            <Select
              theme={theme}
              label="Distance"
              width={130}
              value={session.mapping.distanceCol ?? -1}
              options={colOptions}
              onChange={v => updateMap({ distanceCol: v < 0 ? null : v })}
            />
            <Select
              theme={theme}
              label="Remarks"
              width={130}
              value={session.mapping.remarksCol ?? -1}
              options={colOptions}
              onChange={v => updateMap({ remarksCol: v < 0 ? null : v })}
            />
          </View>

          <Text style={{ color: theme.mutedForeground, fontSize: 12, marginVertical: 6 }}>
            Detected: {session.previewRows.length} rows | Valid selected: {validCount} | Flagged invalid: {errCount} (edit inline below)
          </Text>

          <ScrollView style={{ maxHeight: 300 }}>
            <ScrollView horizontal>
              <View style={{ borderWidth: 1, borderColor: theme.border, borderRadius: 6 }}>
                <View style={[styles.gridRow, { backgroundColor: theme.muted, borderBottomColor: theme.border }]}>
                  {['Use', 'Row', 'Station', 'Angle', 'Distance', 'Remarks', 'Status'].map((h, i) => (
                    <Text key={h} style={[styles.gridHdr, { color: theme.foreground, width: i < 2 ? 48 : 105 }]}>
                      {h}
                    </Text>
                  ))}
                </View>
                {session.previewRows.map((row, idx) => (
                  <View key={idx} style={[styles.gridRow, { borderBottomColor: theme.border }]}>
                    <View style={{ width: 48, alignItems: 'center' }}>
                      <Button
                        theme={theme}
                        size="sm"
                        variant={row.include ? 'default' : 'outline'}
                        label={row.include ? '✓' : ' '}
                        onPress={() => {
                          const next = [...session.previewRows];
                          next[idx] = { ...row, include: !row.include };
                          onChangeSession({ ...session, previewRows: next });
                        }}
                      />
                    </View>
                    <Text style={[styles.gridCell, { color: theme.foreground, width: 48 }]}>{row.sourceRowNum}</Text>
                    {(['stationName', 'angleRaw', 'distance', 'remarks'] as const).map(k => (
                      <TextInput
                        key={k}
                        value={row[k]}
                        onChangeText={t => {
                          const updated = validatePreviewRow({ ...row, [k]: t });
                          if (updated.error === null) updated.include = true;
                          const next = [...session.previewRows];
                          next[idx] = updated;
                          onChangeSession({ ...session, previewRows: next });
                        }}
                        style={{
                          width: 105,
                          borderWidth: 1,
                          borderColor: theme.border,
                          color: theme.foreground,
                          paddingHorizontal: 4,
                          paddingVertical: 3,
                          fontSize: 12,
                        }}
                      />
                    ))}
                    <Text
                      style={{
                        width: 150,
                        paddingHorizontal: 6,
                        fontSize: 11.5,
                        color: row.error ? theme.destructive : theme.success,
                        fontWeight: '600',
                      }}>
                      {row.error ?? 'OK'}
                    </Text>
                  </View>
                ))}
              </View>
            </ScrollView>
          </ScrollView>

          <View style={[styles.rowWrap, { justifyContent: 'flex-end', marginTop: 12 }]}>
            <Button theme={theme} variant="outline" label="Cancel" onPress={onCancel} />
            <Button
              theme={theme}
              variant="secondary"
              label="Import All Checked"
              onPress={() => onImport(false)}
            />
            <Button
              theme={theme}
              variant="default"
              disabled={validCount === 0}
              label={`Import Valid (${validCount}) & Compute`}
              onPress={() => onImport(true)}
            />
          </View>
        </View>
      </View>
    </Modal>
  );
}

const styles = StyleSheet.create({
  wrap: {
    padding: 12,
    paddingBottom: 24,
  },
  rowWrap: {
    flexDirection: 'row',
    flexWrap: 'wrap',
    alignItems: 'center',
    gap: 8,
  },
  checkRow: {
    flexDirection: 'row',
    flexWrap: 'wrap',
    alignItems: 'center',
    gap: 8,
  },
  mono: {
    fontFamily: 'monospace',
    fontSize: 12.2,
  },
  gridRow: {
    flexDirection: 'row',
    borderBottomWidth: 1,
    alignItems: 'center',
    paddingVertical: 5,
    paddingHorizontal: 4,
  },
  gridHdr: {
    fontSize: 11.5,
    fontWeight: '700',
    paddingHorizontal: 6,
  },
  gridCell: {
    fontSize: 12,
    paddingHorizontal: 6,
  },
  gridCellMono: {
    fontSize: 12,
    fontFamily: 'monospace',
    paddingHorizontal: 6,
  },
  convRow: {
    flexDirection: 'row',
    flexWrap: 'wrap',
    alignItems: 'center',
    borderWidth: 1,
    borderRadius: 7,
    padding: 8,
    gap: 8,
  },
  modalOverlay: {
    flex: 1,
    backgroundColor: 'rgba(0,0,0,0.55)',
    justifyContent: 'center',
    alignItems: 'center',
    padding: 16,
  },
  importCard: {
    width: '100%',
    maxWidth: 880,
    borderWidth: 1,
    borderRadius: 10,
    padding: 16,
  },
});
