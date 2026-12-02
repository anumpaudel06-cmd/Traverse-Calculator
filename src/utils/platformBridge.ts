import { NativeModules, Platform } from 'react-native';
import { base64ToBytes, bytesToBase64 } from './encoding';

const nativeMod = NativeModules.TraverseNative as
  | {
      saveState(key: string, value: string): Promise<boolean>;
      loadState(key: string): Promise<string | null>;
      copyToClipboard(text: string): Promise<boolean>;
      pickFileBase64(): Promise<{ name: string; base64: string }>;
      saveFileBase64(fileName: string, mimeType: string, base64Data: string): Promise<string>;
      printPdfBase64(jobName: string, base64Data: string): Promise<string>;
    }
  | undefined;

export function uint8ToBase64(bytes: Uint8Array): string {
  return bytesToBase64(bytes);
}

export function base64ToUint8(base64: string): Uint8Array {
  return base64ToBytes(base64);
}

export async function persistSaveString(key: string, value: string): Promise<void> {
  if (Platform.OS === 'web' && typeof window !== 'undefined' && window.localStorage) {
    window.localStorage.setItem(key, value);
    return;
  }
  if (nativeMod) {
    await nativeMod.saveState(key, value);
  }
}

export async function persistLoadString(key: string): Promise<string | null> {
  if (Platform.OS === 'web' && typeof window !== 'undefined' && window.localStorage) {
    return window.localStorage.getItem(key);
  }
  if (nativeMod) {
    return await nativeMod.loadState(key);
  }
  return null;
}

export async function copyTextToClipboard(text: string): Promise<void> {
  if (Platform.OS === 'web' && typeof navigator !== 'undefined' && navigator.clipboard) {
    await navigator.clipboard.writeText(text);
    return;
  }
  if (nativeMod) {
    await nativeMod.copyToClipboard(text);
  }
}

export async function pickLocalFile(accept: string): Promise<{ name: string; bytes: Uint8Array } | null> {
  if (Platform.OS === 'web' && typeof document !== 'undefined') {
    return new Promise(resolve => {
      const input = document.createElement('input');
      input.type = 'file';
      input.accept = accept;
      let resolved = false;
      input.onchange = async () => {
        resolved = true;
        const file = input.files?.[0];
        if (!file) {
          resolve(null);
          return;
        }
        const buf = await file.arrayBuffer();
        resolve({ name: file.name, bytes: new Uint8Array(buf) });
      };
      window.addEventListener(
        'focus',
        () => {
          setTimeout(() => {
            if (!resolved && (!input.files || input.files.length === 0)) {
              resolve(null);
            }
          }, 400);
        },
        { once: true },
      );
      input.click();
    });
  }
  if (nativeMod) {
    try {
      const res = await nativeMod.pickFileBase64();
      return { name: res.name, bytes: base64ToUint8(res.base64) };
    } catch (e: any) {
      if (e?.code === 'CANCELLED') return null;
      throw e;
    }
  }
  throw new Error('File picker unavailable on this platform.');
}

export async function saveLocalBytes(
  fileName: string,
  mimeType: string,
  bytes: Uint8Array,
): Promise<string> {
  if (Platform.OS === 'web' && typeof document !== 'undefined') {
    const ab = bytes.slice().buffer;
    const blob = new Blob([ab], { type: mimeType });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = fileName;
    document.body.appendChild(a);
    a.click();
    document.body.removeChild(a);
    setTimeout(() => URL.revokeObjectURL(url), 1000);
    return fileName;
  }
  if (nativeMod) {
    return await nativeMod.saveFileBase64(fileName, mimeType, uint8ToBase64(bytes));
  }
  throw new Error('Save dialog unavailable on this platform.');
}

export async function printPdfDocument(jobName: string, pdfBytes: Uint8Array): Promise<string> {
  if (Platform.OS === 'web' && typeof window !== 'undefined') {
    const ab = pdfBytes.slice().buffer;
    const blob = new Blob([ab], { type: 'application/pdf' });
    const url = URL.createObjectURL(blob);
    const win = window.open(url, '_blank');
    if (win) {
      setTimeout(() => {
        try {
          win.print();
        } catch {
          // Electron/browser viewer displays print controls
        }
      }, 450);
    } else {
      await saveLocalBytes(`${jobName}.pdf`, 'application/pdf', pdfBytes);
    }
    return 'Opened Form PDF for printing';
  }
  if (nativeMod) {
    return await nativeMod.printPdfBase64(jobName, uint8ToBase64(pdfBytes));
  }
  return await saveLocalBytes(`${jobName}.pdf`, 'application/pdf', pdfBytes);
}
