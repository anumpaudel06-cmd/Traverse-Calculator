export interface ShadcnTheme {
  dark: boolean;
  background: string;
  foreground: string;
  card: string;
  cardForeground: string;
  muted: string;
  mutedForeground: string;
  primary: string;
  primaryForeground: string;
  secondary: string;
  secondaryForeground: string;
  border: string;
  inputBg: string;
  destructive: string;
  destructiveBg: string;
  success: string;
  successBg: string;
  warning: string;
  warningBg: string;
  accent: string;
}

export const LIGHT_THEME: ShadcnTheme = {
  dark: false,
  background: '#f8fafc',
  foreground: '#09090b',
  card: '#ffffff',
  cardForeground: '#09090b',
  muted: '#f4f4f5',
  mutedForeground: '#71717a',
  primary: '#0f172a',
  primaryForeground: '#f8fafc',
  secondary: '#f1f5f9',
  secondaryForeground: '#0f172a',
  border: '#e2e8f0',
  inputBg: '#ffffff',
  destructive: '#dc2626',
  destructiveBg: '#fef2f2',
  success: '#15803d',
  successBg: '#f0fdf4',
  warning: '#b45309',
  warningBg: '#fffbeb',
  accent: '#1d4ed8',
};

export const DARK_THEME: ShadcnTheme = {
  dark: true,
  background: '#09090b',
  foreground: '#fafafa',
  card: '#111318',
  cardForeground: '#fafafa',
  muted: '#1e222b',
  mutedForeground: '#a1a1aa',
  primary: '#f8fafc',
  primaryForeground: '#09090b',
  secondary: '#1e293b',
  secondaryForeground: '#f8fafc',
  border: '#27272a',
  inputBg: '#18181b',
  destructive: '#ef4444',
  destructiveBg: '#450a0a',
  success: '#22c55e',
  successBg: '#052e16',
  warning: '#f59e0b',
  warningBg: '#451a03',
  accent: '#60a5fa',
};
