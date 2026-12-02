import React from 'react';
import { ScrollView, StyleSheet, Text, TextInput, View } from 'react-native';
import { EditableForm, EditableFormRow, PdfOptions } from '../types/traverse';
import { Button, Card, CardContent, Input, Select, SwitchToggle } from './ui/primitives';
import { ShadcnTheme } from './ui/theme';

const FORM_COLS: Array<{ key: keyof EditableFormRow; label: string; width: number }> = [
  { key: 'sn', label: 'S.N', width: 46 },
  { key: 'station', label: 'Station', width: 70 },
  { key: 'observedAngle', label: 'Obs Angle', width: 112 },
  { key: 'correction', label: 'Corr', width: 74 },
  { key: 'adjustedAngle', label: 'Adj Angle', width: 112 },
  { key: 'line', label: 'Line', width: 74 },
  { key: 'bearing', label: 'Bearing (β)', width: 112 },
  { key: 'distance', label: 'Dist', width: 78 },
  { key: 'lat', label: 'Lat (ΔN)', width: 84 },
  { key: 'dep', label: 'Dep (ΔE)', width: 84 },
  { key: 'corrLat', label: 'Corr Lat', width: 78 },
  { key: 'corrDep', label: 'Corr Dep', width: 78 },
  { key: 'adjLat', label: 'Adj Lat', width: 84 },
  { key: 'adjDep', label: 'Adj Dep', width: 84 },
  { key: 'easting', label: 'Easting', width: 92 },
  { key: 'northing', label: 'Northing', width: 92 },
  { key: 'elevation', label: 'Elev (z)', width: 78 },
  { key: 'remarks', label: 'Remarks', width: 115 },
];

export function FormTab({
  theme,
  form,
  onChangeForm,
  pdfOptions,
  onChangePdfOptions,
  hasCalc,
  onSyncFromCalc,
  onDownloadPdf,
  onPrintPdf,
  onExportXlsx,
}: {
  theme: ShadcnTheme;
  form: EditableForm;
  onChangeForm: (next: EditableForm) => void;
  pdfOptions: PdfOptions;
  onChangePdfOptions: (next: PdfOptions) => void;
  hasCalc: boolean;
  onSyncFromCalc: () => void;
  onDownloadPdf: () => void;
  onPrintPdf: () => void;
  onExportXlsx: () => void;
}) {
  const locked = form.locked;

  const updateField = <K extends keyof EditableForm>(key: K, val: EditableForm[K]) => {
    onChangeForm({ ...form, [key]: val, userEdited: key === 'locked' ? form.userEdited : true });
  };

  const updateCell = (rowIdx: number, key: keyof EditableFormRow, val: string) => {
    const nextRows = form.rows.map((r, i) => (i === rowIdx ? { ...r, [key]: val } : r));
    onChangeForm({ ...form, rows: nextRows, userEdited: true });
  };

  const addRow = () => {
    const empty: EditableFormRow = {
      sn: String(form.rows.length + 1),
      station: '',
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
      easting: '',
      northing: '',
      elevation: '',
      remarks: '',
    };
    onChangeForm({ ...form, rows: [...form.rows, empty], userEdited: true });
  };

  const removeRow = (idx: number) => {
    if (form.rows.length <= 1) return;
    onChangeForm({
      ...form,
      rows: form.rows.filter((_, i) => i !== idx),
      userEdited: true,
    });
  };

  return (
    <ScrollView contentContainerStyle={styles.wrap}>
      {/* Form Action Bar */}
      <Card theme={theme}>
        <CardContent>
          <View style={styles.actionBar}>
            <SwitchToggle
              theme={theme}
              label="Lock Cells"
              value={form.locked}
              onValueChange={v => updateField('locked', v)}
            />
            <Button
              theme={theme}
              size="sm"
              variant="outline"
              label="↻ Sync Form from Calc"
              disabled={!hasCalc}
              onPress={onSyncFromCalc}
            />
            <Button
              theme={theme}
              size="sm"
              variant="outline"
              label="+ Add Form Row"
              disabled={locked}
              onPress={addRow}
            />
            <Select
              theme={theme}
              width={78}
              value={pdfOptions.pageSize}
              onChange={pageSize => onChangePdfOptions({ ...pdfOptions, pageSize })}
              options={[
                { label: 'A4', value: 'A4' },
                { label: 'A3', value: 'A3' },
              ]}
            />
            <Select
              theme={theme}
              width={112}
              value={pdfOptions.orientation}
              onChange={orientation => onChangePdfOptions({ ...pdfOptions, orientation })}
              options={[
                { label: 'Landscape', value: 'landscape' },
                { label: 'Portrait', value: 'portrait' },
              ]}
            />
            <Button theme={theme} size="sm" variant="destructive" label="Download PDF" onPress={onDownloadPdf} />
            <Button theme={theme} size="sm" variant="outline" label="Print" onPress={onPrintPdf} />
            <Button theme={theme} size="sm" variant="success" label="Export Form (.xlsx)" onPress={onExportXlsx} />
          </View>
        </CardContent>
      </Card>

      {/* Editable Form Document Sheet */}
      <Card theme={theme}>
        <CardContent>
          {/* Editable Form Header */}
          <View style={styles.formHeaderGrid}>
            <Input
              theme={theme}
              label="Top Note"
              width={240}
              editable={!locked}
              value={form.topNote}
              onChangeText={t => updateField('topNote', t)}
            />
            <Input
              theme={theme}
              label="Organization"
              width={320}
              editable={!locked}
              value={form.organization}
              onChangeText={t => updateField('organization', t)}
            />
            <Input
              theme={theme}
              label="Institution"
              width={260}
              editable={!locked}
              value={form.institution}
              onChangeText={t => updateField('institution', t)}
            />
            <Input
              theme={theme}
              label="Form Title"
              width={240}
              editable={!locked}
              value={form.formTitle}
              onChangeText={t => updateField('formTitle', t)}
            />
            <Input
              theme={theme}
              label="Subtitle"
              width={280}
              editable={!locked}
              value={form.subtitle}
              onChangeText={t => updateField('subtitle', t)}
            />
            <Input
              theme={theme}
              label="Project Name"
              width={240}
              editable={!locked}
              value={form.projectName}
              onChangeText={t => updateField('projectName', t)}
            />
            <Input
              theme={theme}
              label="Location"
              width={200}
              editable={!locked}
              value={form.location}
              onChangeText={t => updateField('location', t)}
            />
            <Input
              theme={theme}
              label="Surveyor / Computed By"
              width={180}
              editable={!locked}
              value={form.surveyor}
              onChangeText={t => updateField('surveyor', t)}
            />
            <Input
              theme={theme}
              label="Instrument"
              width={180}
              editable={!locked}
              value={form.instrument}
              onChangeText={t => updateField('instrument', t)}
            />
            <Input
              theme={theme}
              label="Date"
              width={130}
              editable={!locked}
              value={form.date}
              onChangeText={t => updateField('date', t)}
            />
          </View>

          {/* Editable Survey Form Table */}
          <ScrollView horizontal style={{ marginTop: 8 }}>
            <View style={{ borderWidth: 1, borderColor: theme.border, borderRadius: 6, overflow: 'hidden' }}>
              <View style={[styles.tableRow, { backgroundColor: theme.muted, borderBottomColor: theme.border }]}>
                {FORM_COLS.map(col => (
                  <View key={col.key} style={[styles.cellBox, { width: col.width, borderRightColor: theme.border }]}>
                    <Text style={[styles.headerCellText, { color: theme.foreground }]}>{col.label}</Text>
                  </View>
                ))}
                <View style={[styles.cellBox, { width: 48, borderRightColor: 'transparent' }]}>
                  <Text style={[styles.headerCellText, { color: theme.foreground }]}>Del</Text>
                </View>
              </View>

              {form.rows.map((row, ri) => (
                <View
                  key={ri}
                  style={[
                    styles.tableRow,
                    {
                      backgroundColor: ri % 2 === 1 ? theme.background : theme.card,
                      borderBottomColor: theme.border,
                    },
                  ]}>
                  {FORM_COLS.map(col => (
                    <View key={col.key} style={[styles.cellBox, { width: col.width, borderRightColor: theme.border }]}>
                      <TextInput
                        editable={!locked}
                        value={row[col.key]}
                        onChangeText={t => updateCell(ri, col.key, t)}
                        style={[
                          styles.cellInput,
                          { color: theme.foreground, backgroundColor: locked ? 'transparent' : theme.inputBg },
                        ]}
                      />
                    </View>
                  ))}
                  <View style={[styles.cellBox, { width: 48, borderRightColor: 'transparent', alignItems: 'center' }]}>
                    <Button
                      theme={theme}
                      size="sm"
                      variant="ghost"
                      label="🗑"
                      disabled={locked || form.rows.length <= 1}
                      onPress={() => removeRow(ri)}
                    />
                  </View>
                </View>
              ))}
            </View>
          </ScrollView>

          {/* Editable Form Footer */}
          <View style={[styles.formFooterRow, { borderTopColor: theme.border }]}>
            <Input
              theme={theme}
              label="Form Footer Left (Checked By)"
              width={280}
              editable={!locked}
              value={form.footerLeft}
              onChangeText={t => updateField('footerLeft', t)}
            />
            <Input
              theme={theme}
              label="Form Footer Right (Signature)"
              width={280}
              editable={!locked}
              value={form.footerRight}
              onChangeText={t => updateField('footerRight', t)}
            />
          </View>
        </CardContent>
      </Card>
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  wrap: {
    padding: 12,
    paddingBottom: 24,
  },
  actionBar: {
    flexDirection: 'row',
    flexWrap: 'wrap',
    alignItems: 'center',
    gap: 8,
  },
  formHeaderGrid: {
    flexDirection: 'row',
    flexWrap: 'wrap',
    gap: 10,
  },
  tableRow: {
    flexDirection: 'row',
    borderBottomWidth: 1,
    alignItems: 'center',
  },
  cellBox: {
    borderRightWidth: 1,
    paddingHorizontal: 4,
    paddingVertical: 4,
    justifyContent: 'center',
  },
  headerCellText: {
    fontSize: 11.5,
    fontWeight: '700',
    textAlign: 'center',
  },
  cellInput: {
    fontSize: 12,
    paddingHorizontal: 4,
    paddingVertical: 3,
    textAlign: 'center',
    borderRadius: 4,
  },
  formFooterRow: {
    marginTop: 14,
    paddingTop: 12,
    borderTopWidth: 1,
    flexDirection: 'row',
    flexWrap: 'wrap',
    justifyContent: 'space-between',
    gap: 12,
  },
});
