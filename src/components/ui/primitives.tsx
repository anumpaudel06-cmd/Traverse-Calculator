import React, { useState } from 'react';
import {
  Modal,
  Pressable,
  ScrollView,
  StyleSheet,
  Text,
  TextInput,
  TextInputProps,
  View,
  ViewStyle,
} from 'react-native';
import { ShadcnTheme } from './theme';

export function Card({
  theme,
  children,
  style,
}: {
  theme: ShadcnTheme;
  children: React.ReactNode;
  style?: ViewStyle;
}) {
  return (
    <View
      style={[
        styles.card,
        {
          backgroundColor: theme.card,
          borderColor: theme.border,
        },
        style,
      ]}>
      {children}
    </View>
  );
}

export function CardHeader({
  children,
  style,
}: {
  children: React.ReactNode;
  style?: ViewStyle;
}) {
  return <View style={[styles.cardHeader, style]}>{children}</View>;
}

export function CardTitle({
  theme,
  children,
}: {
  theme: ShadcnTheme;
  children: React.ReactNode;
}) {
  return (
    <Text style={[styles.cardTitle, { color: theme.cardForeground }]}>{children}</Text>
  );
}

export function CardDescription({
  theme,
  children,
}: {
  theme: ShadcnTheme;
  children: React.ReactNode;
}) {
  return (
    <Text style={[styles.cardDesc, { color: theme.mutedForeground }]}>{children}</Text>
  );
}

export function CardContent({
  children,
  style,
}: {
  children: React.ReactNode;
  style?: ViewStyle;
}) {
  return <View style={[styles.cardContent, style]}>{children}</View>;
}

export type ButtonVariant = 'default' | 'secondary' | 'outline' | 'destructive' | 'ghost' | 'success';

export function Button({
  theme,
  label,
  onPress,
  variant = 'default',
  size = 'md',
  disabled = false,
  style,
}: {
  theme: ShadcnTheme;
  label: string;
  onPress: () => void;
  variant?: ButtonVariant;
  size?: 'sm' | 'md';
  disabled?: boolean;
  style?: ViewStyle;
}) {
  const bg =
    variant === 'default'
      ? theme.primary
      : variant === 'secondary'
      ? theme.secondary
      : variant === 'destructive'
      ? theme.destructive
      : variant === 'success'
      ? '#16a34a'
      : 'transparent';

  const fg =
    variant === 'default'
      ? theme.primaryForeground
      : variant === 'destructive' || variant === 'success'
      ? '#ffffff'
      : variant === 'secondary'
      ? theme.secondaryForeground
      : theme.foreground;

  const borderColor = variant === 'outline' ? theme.border : 'transparent';

  return (
    <Pressable
      disabled={disabled}
      onPress={onPress}
      style={({ pressed }) => [
        styles.btn,
        size === 'sm' ? styles.btnSm : styles.btnMd,
        {
          backgroundColor: bg,
          borderColor,
          borderWidth: variant === 'outline' ? 1 : 0,
          opacity: disabled ? 0.45 : pressed ? 0.82 : 1,
        },
        style,
      ]}>
      <Text
        style={[
          styles.btnText,
          size === 'sm' ? styles.btnTextSm : styles.btnTextMd,
          { color: fg },
        ]}>
        {label}
      </Text>
    </Pressable>
  );
}

export function Badge({
  theme,
  label,
  variant = 'default',
}: {
  theme: ShadcnTheme;
  label: string;
  variant?: 'default' | 'secondary' | 'success' | 'warning' | 'destructive' | 'outline';
}) {
  const bg =
    variant === 'default'
      ? theme.primary
      : variant === 'secondary'
      ? theme.secondary
      : variant === 'success'
      ? '#16a34a'
      : variant === 'warning'
      ? '#d97706'
      : variant === 'destructive'
      ? theme.destructive
      : 'transparent';
  const fg =
    variant === 'default'
      ? theme.primaryForeground
      : variant === 'secondary' || variant === 'outline'
      ? theme.foreground
      : '#ffffff';

  return (
    <View
      style={[
        styles.badge,
        {
          backgroundColor: bg,
          borderColor: variant === 'outline' ? theme.border : 'transparent',
          borderWidth: variant === 'outline' ? 1 : 0,
        },
      ]}>
      <Text style={[styles.badgeText, { color: fg }]}>{label}</Text>
    </View>
  );
}

export function Label({
  theme,
  children,
}: {
  theme: ShadcnTheme;
  children: React.ReactNode;
}) {
  return <Text style={[styles.label, { color: theme.mutedForeground }]}>{children}</Text>;
}

export function Input({
  theme,
  label,
  width,
  editable = true,
  style,
  ...rest
}: TextInputProps & {
  theme: ShadcnTheme;
  label?: string;
  width?: number;
}) {
  return (
    <View style={[width ? { width } : undefined, styles.inputWrap]}>
      {label ? <Label theme={theme}>{label}</Label> : null}
      <TextInput
        editable={editable}
        placeholderTextColor={theme.mutedForeground}
        style={[
          styles.input,
          {
            backgroundColor: editable ? theme.inputBg : theme.muted,
            borderColor: theme.border,
            color: theme.foreground,
          },
          style,
        ]}
        {...rest}
      />
    </View>
  );
}

export function Select<T extends string | number>({
  theme,
  label,
  value,
  options,
  onChange,
  width,
}: {
  theme: ShadcnTheme;
  label?: string;
  value: T;
  options: Array<{ label: string; value: T }>;
  onChange: (val: T) => void;
  width?: number;
}) {
  const [open, setOpen] = useState(false);
  const currentLabel = options.find(o => o.value === value)?.label ?? String(value);

  return (
    <View style={[width ? { width } : undefined, styles.inputWrap]}>
      {label ? <Label theme={theme}>{label}</Label> : null}
      <Pressable
        onPress={() => setOpen(true)}
        style={[
          styles.selectTrigger,
          {
            backgroundColor: theme.inputBg,
            borderColor: theme.border,
          },
        ]}>
        <Text numberOfLines={1} style={[styles.selectText, { color: theme.foreground }]}>
          {currentLabel}
        </Text>
        <Text style={{ color: theme.mutedForeground, fontSize: 11 }}>▼</Text>
      </Pressable>

      <Modal visible={open} transparent animationType="fade" onRequestClose={() => setOpen(false)}>
        <Pressable style={styles.modalBackdrop} onPress={() => setOpen(false)}>
          <Pressable
            onPress={() => {}}
            style={[
              styles.modalCard,
              {
                backgroundColor: theme.card,
                borderColor: theme.border,
              },
            ]}>
            {label ? <Text style={[styles.modalTitle, { color: theme.foreground }]}>{label}</Text> : null}
            <ScrollView style={{ maxHeight: 320 }}>
              {options.map(opt => {
                const active = opt.value === value;
                return (
                  <Pressable
                    key={String(opt.value)}
                    onPress={() => {
                      onChange(opt.value);
                      setOpen(false);
                    }}
                    style={[
                      styles.selectOption,
                      {
                        backgroundColor: active ? theme.secondary : 'transparent',
                      },
                    ]}>
                    <Text
                      style={{
                        color: theme.foreground,
                        fontWeight: active ? '700' : '400',
                        fontSize: 14,
                      }}>
                      {active ? `✓ ${opt.label}` : opt.label}
                    </Text>
                  </Pressable>
                );
              })}
            </ScrollView>
          </Pressable>
        </Pressable>
      </Modal>
    </View>
  );
}

export function Alert({
  theme,
  title,
  description,
  variant = 'default',
  onClose,
}: {
  theme: ShadcnTheme;
  title?: string;
  description: string;
  variant?: 'default' | 'destructive' | 'warning' | 'success';
  onClose?: () => void;
}) {
  const bg =
    variant === 'destructive'
      ? theme.destructiveBg
      : variant === 'warning'
      ? theme.warningBg
      : variant === 'success'
      ? theme.successBg
      : theme.muted;
  const fg =
    variant === 'destructive'
      ? theme.destructive
      : variant === 'warning'
      ? theme.warning
      : variant === 'success'
      ? theme.success
      : theme.foreground;

  return (
    <View style={[styles.alert, { backgroundColor: bg, borderColor: fg }]}>
      <View style={{ flex: 1 }}>
        {title ? <Text style={[styles.alertTitle, { color: fg }]}>{title}</Text> : null}
        <Text style={[styles.alertDesc, { color: fg }]}>{description}</Text>
      </View>
      {onClose ? (
        <Pressable onPress={onClose} style={{ padding: 4 }}>
          <Text style={{ color: fg, fontWeight: '700' }}>✕</Text>
        </Pressable>
      ) : null}
    </View>
  );
}

export function Separator({ theme }: { theme: ShadcnTheme }) {
  return <View style={{ height: 1, backgroundColor: theme.border, marginVertical: 8 }} />;
}

export function SwitchToggle({
  theme,
  label,
  value,
  onValueChange,
}: {
  theme: ShadcnTheme;
  label: string;
  value: boolean;
  onValueChange: (val: boolean) => void;
}) {
  return (
    <Pressable onPress={() => onValueChange(!value)} style={styles.switchRow}>
      <View
        style={[
          styles.switchTrack,
          {
            backgroundColor: value ? theme.accent : theme.border,
          },
        ]}>
        <View
          style={[
            styles.switchThumb,
            { transform: [{ translateX: value ? 16 : 2 }] },
          ]}
        />
      </View>
      <Text style={{ color: theme.foreground, fontSize: 12.5, fontWeight: '500' }}>{label}</Text>
    </Pressable>
  );
}

export function ConfirmDialog({
  theme,
  visible,
  title,
  message,
  confirmLabel,
  onConfirm,
  onCancel,
}: {
  theme: ShadcnTheme;
  visible: boolean;
  title: string;
  message: string;
  confirmLabel: string;
  onConfirm: () => void;
  onCancel: () => void;
}) {
  return (
    <Modal visible={visible} transparent animationType="fade" onRequestClose={onCancel}>
      <Pressable style={styles.modalBackdrop} onPress={onCancel}>
        <Pressable
          onPress={() => {}}
          style={[styles.dialogCard, { backgroundColor: theme.card, borderColor: theme.border }]}>
          <Text style={[styles.cardTitle, { color: theme.foreground, marginBottom: 6 }]}>{title}</Text>
          <Text style={{ color: theme.mutedForeground, fontSize: 13.5, lineHeight: 19, marginBottom: 16 }}>
            {message}
          </Text>
          <View style={{ flexDirection: 'row', justifyContent: 'flex-end', gap: 8 }}>
            <Button theme={theme} label="Cancel" variant="outline" onPress={onCancel} />
            <Button theme={theme} label={confirmLabel} variant="destructive" onPress={onConfirm} />
          </View>
        </Pressable>
      </Pressable>
    </Modal>
  );
}

const styles = StyleSheet.create({
  card: {
    borderWidth: 1,
    borderRadius: 10,
    padding: 14,
    marginBottom: 12,
    shadowColor: '#000',
    shadowOpacity: 0.04,
    shadowRadius: 4,
    shadowOffset: { width: 0, height: 1 },
    elevation: 1,
  },
  cardHeader: {
    marginBottom: 10,
  },
  cardTitle: {
    fontSize: 15.5,
    fontWeight: '700',
  },
  cardDesc: {
    fontSize: 12.5,
    marginTop: 2,
  },
  cardContent: {
    gap: 8,
  },
  btn: {
    borderRadius: 7,
    alignItems: 'center',
    justifyContent: 'center',
    flexDirection: 'row',
  },
  btnMd: {
    paddingHorizontal: 13,
    paddingVertical: 8,
  },
  btnSm: {
    paddingHorizontal: 9,
    paddingVertical: 5,
  },
  btnText: {
    fontWeight: '600',
  },
  btnTextMd: {
    fontSize: 13,
  },
  btnTextSm: {
    fontSize: 12,
  },
  badge: {
    paddingHorizontal: 8,
    paddingVertical: 3,
    borderRadius: 999,
    alignSelf: 'flex-start',
  },
  badgeText: {
    fontSize: 11,
    fontWeight: '700',
  },
  inputWrap: {
    gap: 4,
  },
  label: {
    fontSize: 11.5,
    fontWeight: '600',
  },
  input: {
    borderWidth: 1,
    borderRadius: 7,
    paddingHorizontal: 9,
    paddingVertical: 6,
    fontSize: 13,
    minHeight: 34,
  },
  selectTrigger: {
    borderWidth: 1,
    borderRadius: 7,
    paddingHorizontal: 10,
    paddingVertical: 7,
    minHeight: 34,
    flexDirection: 'row',
    alignItems: 'center',
    justifyContent: 'space-between',
    gap: 6,
  },
  selectText: {
    fontSize: 13,
    flex: 1,
  },
  modalBackdrop: {
    flex: 1,
    backgroundColor: 'rgba(0,0,0,0.45)',
    justifyContent: 'center',
    alignItems: 'center',
    padding: 20,
  },
  modalCard: {
    width: '100%',
    maxWidth: 360,
    borderWidth: 1,
    borderRadius: 10,
    padding: 12,
  },
  dialogCard: {
    width: '100%',
    maxWidth: 420,
    borderWidth: 1,
    borderRadius: 10,
    padding: 18,
  },
  modalTitle: {
    fontSize: 14,
    fontWeight: '700',
    marginBottom: 8,
  },
  selectOption: {
    paddingVertical: 10,
    paddingHorizontal: 10,
    borderRadius: 6,
  },
  alert: {
    borderWidth: 1,
    borderRadius: 8,
    paddingHorizontal: 12,
    paddingVertical: 8,
    flexDirection: 'row',
    alignItems: 'center',
    gap: 10,
    marginBottom: 8,
  },
  alertTitle: {
    fontSize: 13,
    fontWeight: '700',
  },
  alertDesc: {
    fontSize: 12.5,
  },
  switchRow: {
    flexDirection: 'row',
    alignItems: 'center',
    gap: 6,
  },
  switchTrack: {
    width: 36,
    height: 20,
    borderRadius: 999,
    justifyContent: 'center',
  },
  switchThumb: {
    width: 16,
    height: 16,
    borderRadius: 8,
    backgroundColor: '#ffffff',
  },
});
