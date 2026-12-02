import React, { useRef, useState } from 'react';
import { LayoutChangeEvent, PanResponder, StyleSheet, Text, View } from 'react-native';
import { TraverseComputationResult } from '../types/traverse';
import { Button, Card } from './ui/primitives';
import { ShadcnTheme } from './ui/theme';

function LineSegment({
  x1,
  y1,
  x2,
  y2,
  color,
  thickness = 2,
}: {
  x1: number;
  y1: number;
  x2: number;
  y2: number;
  color: string;
  thickness?: number;
}) {
  const dx = x2 - x1;
  const dy = y2 - y1;
  const len = Math.hypot(dx, dy);
  if (len < 0.5) return null;
  const angleRad = Math.atan2(dy, dx);
  const cx = (x1 + x2) / 2;
  const cy = (y1 + y2) / 2;
  return (
    <View
      pointerEvents="none"
      style={{
        position: 'absolute',
        left: cx - len / 2,
        top: cy - thickness / 2,
        width: len,
        height: thickness,
        backgroundColor: color,
        transform: [{ rotate: `${angleRad}rad` }],
      }}
    />
  );
}

export function TraversePlotter({
  theme,
  result,
}: {
  theme: ShadcnTheme;
  result: TraverseComputationResult;
}) {
  const [size, setSize] = useState({ width: 700, height: 460 });
  const [zoom, setZoom] = useState(1);
  const [pan, setPan] = useState({ x: 0, y: 0 });
  const panStart = useRef({ x: 0, y: 0 });

  const responder = useRef(
    PanResponder.create({
      onStartShouldSetPanResponder: () => true,
      onPanResponderGrant: () => {
        panStart.current = { ...pan };
      },
      onPanResponderMove: (_evt, g) => {
        setPan({ x: panStart.current.x + g.dx, y: panStart.current.y + g.dy });
      },
    }),
  ).current;

  const onLayout = (e: LayoutChangeEvent) => {
    const { width, height } = e.nativeEvent.layout;
    if (width > 20 && height > 20) {
      setSize({ width, height });
    }
  };

  const stns = result.stations;
  const p = result.decimalPlaces;
  const u = result.distanceUnit;
  const au = u === 'm' ? 'm²' : 'sq ft';
  const lau = u === 'm' ? 'ha' : 'acres';
  const isClosed = result.traverseType === 'closed_loop';

  if (stns.length === 0) return null;

  let minE = stns[0].eastingRaw;
  let maxE = stns[0].eastingRaw;
  let minN = stns[0].northingRaw;
  let maxN = stns[0].northingRaw;
  for (const s of stns) {
    minE = Math.min(minE, s.eastingRaw, s.nextEastingRaw);
    maxE = Math.max(maxE, s.eastingRaw, s.nextEastingRaw);
    minN = Math.min(minN, s.northingRaw, s.nextNorthingRaw);
    maxN = Math.max(maxN, s.northingRaw, s.nextNorthingRaw);
  }

  const spanE = Math.max(1, maxE - minE);
  const spanN = Math.max(1, maxN - minN);
  const margin = 72;
  const drawW = Math.max(80, size.width - margin * 2);
  const drawH = Math.max(80, size.height - margin * 2);
  const scale = Math.min(drawW / spanE, drawH / spanN) * zoom;

  const offsetX = margin + (drawW - spanE * scale) / 2 + pan.x;
  const offsetY = size.height - margin - (drawH - spanN * scale) / 2 + pan.y;

  const toScreen = (e: number, n: number) => ({
    x: offsetX + (e - minE) * scale,
    y: offsetY - (n - minN) * scale,
  });

  const pts = stns.map(s => toScreen(s.eastingRaw, s.northingRaw));
  const gridColor = theme.dark ? '#1e293b' : '#e2e8f0';
  const lineColor = theme.dark ? '#60a5fa' : '#0d47a1';

  return (
    <View style={{ flex: 1, padding: 12 }}>
      <Card theme={theme} style={{ marginBottom: 8, padding: 10 }}>
        <View style={styles.bar}>
          <Text style={{ color: theme.foreground, fontWeight: '700', fontSize: 12.5, flex: 1 }}>
            {isClosed
              ? `Closed Traverse Plot | Perimeter: ${result.totalDistance.toFixed(p)} ${u} | Area: ${result.areaSqM.toFixed(3)} ${au} (${result.areaHectares.toFixed(4)} ${lau}) | ${result.detectedClockwise ? 'Clockwise' : 'Anticlockwise'}`
              : `${result.traverseType === 'link' ? 'Link' : 'Open'} Traverse Plot | Total Dist: ${result.totalDistance.toFixed(p)} ${u} | Closing Line: ${result.closingLineDistance.toFixed(4)} ${u} @ ${result.closingLineBearingDms}`}
          </Text>
          <View style={styles.zoomBtns}>
            <Button theme={theme} size="sm" variant="outline" label="+" onPress={() => setZoom(z => Math.min(8, z * 1.25))} />
            <Button theme={theme} size="sm" variant="outline" label="−" onPress={() => setZoom(z => Math.max(0.4, z / 1.25))} />
            <Button
              theme={theme}
              size="sm"
              variant="outline"
              label="Reset"
              onPress={() => {
                setZoom(1);
                setPan({ x: 0, y: 0 });
              }}
            />
          </View>
        </View>
      </Card>

      <View
        onLayout={onLayout}
        {...responder.panHandlers}
        style={[
          styles.canvas,
          {
            backgroundColor: theme.dark ? '#0f172a' : '#ffffff',
            borderColor: theme.border,
          },
        ]}>
        {/* Coordinate Grid */}
        {[0, 1, 2, 3, 4, 5, 6].map(idx => {
          const t = idx / 6;
          const eVal = minE + spanE * t;
          const nVal = minN + spanN * t;
          const px = toScreen(eVal, minN).x;
          const py = toScreen(minE, nVal).y;
          return (
            <React.Fragment key={idx}>
              {px >= 32 && px <= size.width - 16 ? (
                <>
                  <View style={{ position: 'absolute', left: px, top: 24, width: 1, height: size.height - 52, backgroundColor: gridColor }} />
                  <Text style={{ position: 'absolute', left: px - 22, bottom: 8, fontSize: 10, color: theme.mutedForeground }}>
                    E {eVal.toFixed(1)}
                  </Text>
                </>
              ) : null}
              {py >= 24 && py <= size.height - 28 ? (
                <>
                  <View style={{ position: 'absolute', left: 44, top: py, width: size.width - 60, height: 1, backgroundColor: gridColor }} />
                  <Text style={{ position: 'absolute', left: 4, top: py - 7, fontSize: 10, color: theme.mutedForeground }}>
                    N {nVal.toFixed(1)}
                  </Text>
                </>
              ) : null}
            </React.Fragment>
          );
        })}

        {/* Traverse Legs + Direction Arrows + Labels */}
        {stns.map((s, i) => {
          const p1 = pts[i];
          const p2 = isClosed ? pts[(i + 1) % stns.length] : toScreen(s.nextEastingRaw, s.nextNorthingRaw);
          const mid = { x: (p1.x + p2.x) / 2, y: (p1.y + p2.y) / 2 };
          const ang = Math.atan2(p2.y - p1.y, p2.x - p1.x);
          const arrowLen = 9;
          return (
            <React.Fragment key={`leg-${i}`}>
              <LineSegment x1={p1.x} y1={p1.y} x2={p2.x} y2={p2.y} color={lineColor} thickness={2.2} />
              <LineSegment
                x1={mid.x}
                y1={mid.y}
                x2={mid.x - arrowLen * Math.cos(ang - 0.45)}
                y2={mid.y - arrowLen * Math.sin(ang - 0.45)}
                color={lineColor}
                thickness={2}
              />
              <LineSegment
                x1={mid.x}
                y1={mid.y}
                x2={mid.x - arrowLen * Math.cos(ang + 0.45)}
                y2={mid.y - arrowLen * Math.sin(ang + 0.45)}
                color={lineColor}
                thickness={2}
              />
              <View
                pointerEvents="none"
                style={{
                  position: 'absolute',
                  left: mid.x + 6,
                  top: mid.y - 16,
                  backgroundColor: theme.dark ? 'rgba(15,23,42,0.85)' : 'rgba(255,255,255,0.88)',
                  paddingHorizontal: 3,
                  borderRadius: 3,
                }}>
                <Text style={{ fontSize: 10, color: theme.foreground }}>
                  {s.bearingDms}
                  {'\n'}
                  {s.distance.toFixed(p)} {u}
                </Text>
              </View>
            </React.Fragment>
          );
        })}

        {/* Station Markers */}
        {stns.map((s, i) => {
          const pt = pts[i];
          return (
            <React.Fragment key={`stn-${i}`}>
              <View
                pointerEvents="none"
                style={{
                  position: 'absolute',
                  left: pt.x - 6,
                  top: pt.y - 6,
                  width: 12,
                  height: 12,
                  borderRadius: 6,
                  backgroundColor: '#dc2626',
                  borderWidth: 2,
                  borderColor: '#ffffff',
                }}
              />
              <View
                pointerEvents="none"
                style={{
                  position: 'absolute',
                  left: pt.x + 8,
                  top: pt.y - 14,
                  backgroundColor: theme.dark ? 'rgba(15,23,42,0.88)' : 'rgba(255,255,255,0.9)',
                  paddingHorizontal: 3,
                  borderRadius: 3,
                }}>
                <Text style={{ fontSize: 11, fontWeight: '700', color: theme.dark ? '#fca5a5' : '#b91c1c' }}>
                  {s.stationName} ({s.dispEasting.toFixed(p)}, {s.dispNorthing.toFixed(p)})
                </Text>
              </View>
            </React.Fragment>
          );
        })}

        {!isClosed && stns.length > 0 ? (() => {
          const last = stns[stns.length - 1];
          const endPt = toScreen(last.nextEastingRaw, last.nextNorthingRaw);
          return (
            <React.Fragment>
              <View
                style={{
                  position: 'absolute',
                  left: endPt.x - 6,
                  top: endPt.y - 6,
                  width: 12,
                  height: 12,
                  borderRadius: 6,
                  backgroundColor: '#16a34a',
                  borderWidth: 2,
                  borderColor: '#ffffff',
                }}
              />
              <Text
                style={{
                  position: 'absolute',
                  left: endPt.x + 9,
                  top: endPt.y - 12,
                  fontSize: 11,
                  fontWeight: '700',
                  color: '#16a34a',
                }}>
                END ({result.dispClosingEasting.toFixed(p)}, {result.dispClosingNorthing.toFixed(p)})
              </Text>
            </React.Fragment>
          );
        })() : null}

        {/* North Arrow */}
        <View style={{ position: 'absolute', right: 24, top: 20, alignItems: 'center' }}>
          <Text style={{ color: theme.foreground, fontWeight: '800', fontSize: 13 }}>N</Text>
          <Text style={{ color: theme.foreground, fontWeight: '800', fontSize: 18, lineHeight: 18 }}>↑</Text>
        </View>
      </View>
    </View>
  );
}

const styles = StyleSheet.create({
  bar: {
    flexDirection: 'row',
    flexWrap: 'wrap',
    alignItems: 'center',
    justifyContent: 'space-between',
    gap: 8,
  },
  zoomBtns: {
    flexDirection: 'row',
    gap: 6,
  },
  canvas: {
    flex: 1,
    minHeight: 380,
    borderWidth: 1,
    borderRadius: 10,
    overflow: 'hidden',
    position: 'relative',
  },
});
