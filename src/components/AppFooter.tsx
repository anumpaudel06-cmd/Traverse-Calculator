import React from 'react';
import { StyleSheet, Text, View } from 'react-native';
import { AppVersion, TraverseComputationResult, TraverseProjectModel } from '../types/traverse';
import { ShadcnTheme } from './ui/theme';

export function AppFooter({
  theme,
  project,
  result,
  selectedVersion,
  savedAtLabel,
}: {
  theme: ShadcnTheme;
  project: TraverseProjectModel;
  result: TraverseComputationResult | null;
  selectedVersion: AppVersion;
  savedAtLabel: string;
}) {
  const u = result ? result.distanceUnit : project.distanceUnit;
  const prec =
    result && result.isValid
      ? result.isExactClosure
        ? 'Exact'
        : result.relativePrecisionDenom > 0
        ? `1:${result.relativePrecisionDenom.toFixed(0)}`
        : 'N/A'
      : '—';

  return (
    <View
      style={[
        styles.footerWrap,
        {
          backgroundColor: theme.card,
          borderTopColor: theme.border,
        },
      ]}>
      <View style={styles.footerLeft}>
        <Text style={[styles.footText, { color: theme.foreground, fontWeight: '600' }]}>
          {selectedVersion === 'classic' ? 'Mode: Classic (7831ffc)' : 'Mode: Advanced'} •{' '}
          {project.stations.length} Stations • Unit: {u}
        </Text>
        {result && result.isValid ? (
          <Text style={[styles.footText, { color: theme.mutedForeground }]}>
            | Ang Misc: {result.theoreticalMinusObservedSec >= 0 ? '+' : ''}
            {result.theoreticalMinusObservedSec.toFixed(2)}" | Lin Misc:{' '}
            {result.linearMisclosure.toFixed(4)} {u} | Prec: {prec} | Area:{' '}
            {result.areaSqM.toFixed(2)} {u === 'm' ? 'm²' : 'sq ft'}
          </Text>
        ) : null}
      </View>

      <View style={styles.footerRight}>
        <Text style={[styles.footText, { color: theme.success }]}>● {savedAtLabel}</Text>
        <Text style={[styles.footText, { color: theme.mutedForeground }]}>
          CTEVT Geomatics Traverse Standard • Offline React Native + shadcn UI
        </Text>
      </View>
    </View>
  );
}

const styles = StyleSheet.create({
  footerWrap: {
    borderTopWidth: 1,
    paddingHorizontal: 14,
    paddingVertical: 7,
    flexDirection: 'row',
    flexWrap: 'wrap',
    alignItems: 'center',
    justifyContent: 'space-between',
    gap: 8,
  },
  footerLeft: {
    flexDirection: 'row',
    flexWrap: 'wrap',
    alignItems: 'center',
    gap: 6,
  },
  footerRight: {
    flexDirection: 'row',
    flexWrap: 'wrap',
    alignItems: 'center',
    gap: 10,
  },
  footText: {
    fontSize: 11.5,
  },
});
