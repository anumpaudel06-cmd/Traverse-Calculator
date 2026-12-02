import React from 'react';
import { Pressable, ScrollView, StyleSheet, Text, View } from 'react-native';
import { AppVersion } from '../types/traverse';
import { Badge, Button, Select, SwitchToggle } from './ui/primitives';
import { ShadcnTheme } from './ui/theme';

export interface AppHeaderProps {
  theme: ShadcnTheme;
  projectName: string;
  selectedVersion: AppVersion;
  onChangeVersion: (v: AppVersion) => void;
  activeTab: number;
  onSelectTab: (idx: number) => void;
  historyCount: number;
  liveRecalc: boolean;
  onToggleLive: (v: boolean) => void;
  onToggleTheme: () => void;
  canUndo: boolean;
  canRedo: boolean;
  onUndo: () => void;
  onRedo: () => void;
  onNew: () => void;
  onOpen: () => void;
  onSave: () => void;
  onImport: () => void;
  onTemplate: () => void;
  onExportFormExcel: () => void;
  onDownloadPdf: () => void;
  onExportCsv: () => void;
  onLoadSample: () => void;
  onLoadTest5: () => void;
}

const TAB_LABELS = [
  '1. Observations',
  '2. Form',
  '3. 18 Steps',
  '4. Plot',
  '5. Coordinates',
  '6. Converter',
];

export function AppHeader(props: AppHeaderProps) {
  const { theme } = props;

  return (
    <View
      style={[
        styles.headerWrap,
        {
          backgroundColor: theme.card,
          borderBottomColor: theme.border,
        },
      ]}>
      {/* Top Brand + Version Selector Row */}
      <View style={styles.brandRow}>
        <View style={styles.brandLeft}>
          <View style={[styles.logoBox, { backgroundColor: theme.accent }]}>
            <Text style={styles.logoText}>Δ</Text>
          </View>
          <View style={{ flexShrink: 1 }}>
            <Text numberOfLines={1} style={[styles.appTitle, { color: theme.foreground }]}>
              CTEVT Traverse Computation
            </Text>
            <Text numberOfLines={1} style={[styles.appSubtitle, { color: theme.mutedForeground }]}>
              Offline Geomatics Survey Calculator • {props.projectName}
            </Text>
          </View>
        </View>

        <View style={styles.brandRight}>
          <Badge
            theme={theme}
            label={props.selectedVersion === 'classic' ? 'ACTIVE: Classic (7831ffc)' : 'ACTIVE: New / Advanced'}
            variant={props.selectedVersion === 'classic' ? 'secondary' : 'success'}
          />
          <Select
            theme={theme}
            width={175}
            value={props.selectedVersion}
            onChange={props.onChangeVersion}
            options={[
              { label: 'Classic (7831ffc)', value: 'classic' },
              { label: 'New / Advanced', value: 'advanced' },
            ]}
          />
          <Button
            theme={theme}
            size="sm"
            variant="outline"
            label={theme.dark ? '☀ Light' : '🌙 Dark'}
            onPress={props.onToggleTheme}
          />
        </View>
      </View>

      {/* Toolbar Actions Row */}
      <ScrollView horizontal showsHorizontalScrollIndicator={false} contentContainerStyle={styles.toolbarRow}>
        <Button theme={theme} size="sm" variant="outline" label="New" onPress={props.onNew} />
        <Button theme={theme} size="sm" variant="outline" label="Open" onPress={props.onOpen} />
        <Button theme={theme} size="sm" variant="outline" label="Save" onPress={props.onSave} />
        <Button
          theme={theme}
          size="sm"
          variant="outline"
          label="↶ Undo"
          disabled={!props.canUndo}
          onPress={props.onUndo}
        />
        <Button
          theme={theme}
          size="sm"
          variant="outline"
          label="↷ Redo"
          disabled={!props.canRedo}
          onPress={props.onRedo}
        />
        <Button theme={theme} size="sm" variant="secondary" label="Import XLSX/CSV" onPress={props.onImport} />
        <Button theme={theme} size="sm" variant="outline" label="Template (.xlsx)" onPress={props.onTemplate} />
        <Button theme={theme} size="sm" variant="success" label="Form (.xlsx)" onPress={props.onExportFormExcel} />
        <Button theme={theme} size="sm" variant="destructive" label="Download PDF" onPress={props.onDownloadPdf} />
        <Button theme={theme} size="sm" variant="outline" label="CSV" onPress={props.onExportCsv} />
        <Button theme={theme} size="sm" variant="secondary" label="Sample (7831ffc)" onPress={props.onLoadSample} />
        <Button theme={theme} size="sm" variant="secondary" label="5-Sided Test" onPress={props.onLoadTest5} />
        <SwitchToggle theme={theme} label="Live Calc" value={props.liveRecalc} onValueChange={props.onToggleLive} />
      </ScrollView>

      {/* shadcn Tabs Bar */}
      <ScrollView horizontal showsHorizontalScrollIndicator={false} contentContainerStyle={styles.tabsRow}>
        {[...TAB_LABELS, `7. Projects & History (${props.historyCount})`].map((title, idx) => {
          const active = props.activeTab === idx;
          return (
            <Pressable
              key={title}
              onPress={() => props.onSelectTab(idx)}
              style={[
                styles.tabTrigger,
                {
                  backgroundColor: active ? theme.primary : 'transparent',
                  borderColor: active ? theme.primary : 'transparent',
                },
              ]}>
              <Text
                style={{
                  color: active ? theme.primaryForeground : theme.mutedForeground,
                  fontWeight: active ? '700' : '500',
                  fontSize: 12.5,
                }}>
                {title}
              </Text>
            </Pressable>
          );
        })}
      </ScrollView>
    </View>
  );
}

const styles = StyleSheet.create({
  headerWrap: {
    borderBottomWidth: 1,
    paddingHorizontal: 12,
    paddingTop: 8,
    paddingBottom: 6,
    gap: 8,
  },
  brandRow: {
    flexDirection: 'row',
    flexWrap: 'wrap',
    alignItems: 'center',
    justifyContent: 'space-between',
    gap: 10,
  },
  brandLeft: {
    flexDirection: 'row',
    alignItems: 'center',
    gap: 10,
    flexShrink: 1,
  },
  logoBox: {
    width: 32,
    height: 32,
    borderRadius: 8,
    alignItems: 'center',
    justifyContent: 'center',
  },
  logoText: {
    color: '#ffffff',
    fontWeight: '800',
    fontSize: 17,
  },
  appTitle: {
    fontSize: 15.5,
    fontWeight: '800',
  },
  appSubtitle: {
    fontSize: 11.5,
  },
  brandRight: {
    flexDirection: 'row',
    flexWrap: 'wrap',
    alignItems: 'center',
    gap: 8,
  },
  toolbarRow: {
    flexDirection: 'row',
    alignItems: 'center',
    gap: 6,
    paddingVertical: 2,
  },
  tabsRow: {
    flexDirection: 'row',
    alignItems: 'center',
    gap: 4,
    paddingTop: 2,
  },
  tabTrigger: {
    paddingHorizontal: 12,
    paddingVertical: 6,
    borderRadius: 6,
    borderWidth: 1,
  },
});
